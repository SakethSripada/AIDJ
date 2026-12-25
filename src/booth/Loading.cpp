#include "booth/Deck.h"
#include "booth/Knobs.h"
#include <algorithm>
#include <cmath>

/** Putting tracks on a deck and taking them off. */
namespace spritz::booth
{
namespace
{
constexpr float audibleLevel = 0.001f;                  // -60 dB
constexpr double enoughForTail = 0.01;                  // RMS, -40 dB
constexpr double beforeFirstSound = 0.005;              // seconds, so that the attack isn't cut
/** An unknown track that comes in too loud is worse than one that is too quiet. */
constexpr float cautiousGain = 0.5f;

/** Reads the sum of all stems in blocks, until `use` returns false. */
template <typename Use>
void readThrough (const PcmAsset& asset, Frame start, Frame end, Use use)
{
    constexpr Frame most = 1024;
    std::array<float, most> left, right, sumLeft, sumRight;

    for (Frame at = start; at < end; at += most)
    {
        const auto n = (std::size_t) std::min (most, end - at);
        std::fill_n (sumLeft.begin(), n, 0.0f);
        std::fill_n (sumRight.begin(), n, 0.0f);

        for (int s = 0; s < asset.stems(); ++s)
        {
            asset.read (s, at, std::span (left).first (n), std::span (right).first (n));
            for (std::size_t i = 0; i < n; ++i) { sumLeft[i] += left[i]; sumRight[i] += right[i]; }
        }

        if (! use (at, std::span<const float> (sumLeft).first (n), std::span<const float> (sumRight).first (n))) return;
    }
}

double levelBetween (const PcmAsset& asset, Frame start, Frame end)
{
    double sum = 0;
    readThrough (asset, start, end, [&] (Frame, std::span<const float> l, std::span<const float> r)
    {
        for (std::size_t i = 0; i < l.size(); ++i) sum += 0.5 * ((double) l[i] * (double) l[i] + (double) r[i] * (double) r[i]);
        return true;
    });
    return std::sqrt (sum / (double) std::max<Frame> (1, end - start));
}
}

const BeatGrid& gridOf (const Track& t)                 { return t.analysis != nullptr && t.analysis->grid.isValid() ? t.analysis->grid : t.fileGrid; }

SoundEnds endsOf (const PcmAsset& asset, const BeatGrid& grid, double sampleRate)
{
    SoundEnds ends;

    readThrough (asset, 0, asset.frames(), [&] (Frame at, std::span<const float> l, std::span<const float> r)
    {
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            if (std::abs (l[i]) < audibleLevel && std::abs (r[i]) < audibleLevel) continue;
            ends.firstSound = (double) (at + (Frame) i) / sampleRate;
            return false;
        }
        return true;
    });

    constexpr double tailBeats = 4;
    constexpr int barsToTry = 64;
    const auto frameAt = [&] (double beat) { return (Frame) std::llround (grid.secondsAt (beat) * sampleRate); };
    double start = tailBeats * std::floor (grid.beatAt ((double) asset.frames() / sampleRate) / tailBeats) - tailBeats;

    for (int bar = 0; bar < barsToTry && frameAt (start) >= 0 && ! ends.hasTail; ++bar, start -= tailBeats)
    {
        ends.tailBeat = start;
        ends.hasTail = true;
        for (int beat = 0; beat < (int) tailBeats && ends.hasTail; ++beat)
            ends.hasTail = levelBetween (asset, frameAt (start + beat), frameAt (start + beat + 1)) > enoughForTail;
    }

    return ends;
}

void Mailbox::put (Letter letter)
{
    const std::lock_guard guard (lock);
    letters.push_back (std::move (letter));
}

std::vector<Mailbox::Letter> Mailbox::takeAll()
{
    const std::lock_guard guard (lock);
    return std::exchange (letters, {});
}

//==============================================================================
std::string Deck::protection() const
{
    constexpr double soon = 32;                         // beats
    if (now->isMoving() || previewing) return "This deck is playing";
    if (desk.beatsUntilPlanned && desk.beatsUntilPlanned (index) < soon) return "The plan needs this deck in a moment";
    return {};
}

std::optional<LoadRequest> Deck::beginLoading (LoadRequest request)
{
    problem.clear();
    notice.clear();
    if (! mayPlay (request.hand)) return std::nullopt;

    if (! request.evenIfPlaying)
    {
        if (auto why = protection(); ! why.empty())
        {
            say (std::move (why));
            return std::nullopt;
        }
    }

    request.number = ++lastLoad;
    isLoading = true;
    return request;
}

void Deck::finishLoading (const LoadRequest& request, const Loaded& loaded)
{
    if (request.number != lastLoad) return;
    isLoading = false;

    if (loaded.asset == nullptr)
    {
        problem = loaded.problem.empty() ? "This track can't be played" : loaded.problem;
        return;
    }

    // Somebody may have started the old track in the meantime.
    if (! mayPlay (request.hand)) return;
    if (auto why = protection(); ! why.empty() && ! request.evenIfPlaying)
    {
        problem = "Not loaded: " + why;
        say (std::move (why));
        return;
    }

    put (request, loaded);
}

void Deck::put (const LoadRequest& request, const Loaded& loaded)
{
    const bool wasPlaying = now->isPlaying && ! previewing;
    if (! now->isTaken && desk.link.planIsRunning() && desk.announceTaken) desk.announceTaken (index);
    takenBy = request.hand;

    adopt (request.track);
    trackInEngine = (std::uint64_t) track->id;
    asset = loaded.asset;
    ends = loaded.ends;
    cueSeconds = usualStart();
    wantsSlip = false;

    sendToEngine();
    ratio = ratioFor (desk.link.bpm());
    setSync (wanted != DeckStatus::Sync::off && grid.isValid(), wanted == DeckStatus::Sync::beat);
    ownRate = 1;
    now.send (engine::SetRate { (std::uint8_t) index, 1 });
    jumpExactly (std::clamp (request.startSeconds.value_or (cueSeconds), 0.0, length()));
    isFresh = true;
    desk.knobs->trackLoaded (index);

    if (request.doubleOf >= 0)
    {
        auto& other = *desk.decks[(std::size_t) request.doubleOf];
        if (other.track != nullptr && other.track->id == track->id) continueLike (other);
    }
    else if (wasPlaying && desk.settings.goesOnAfterLoading) startPlaying();
}

/** The engine gets the track with the grid and the gain that are known by now, and stands at its beginning. */
void Deck::sendToEngine()
{
    grid = gridOf (*track);
    needsNewGrid = false;
    desk.link.engine.load (index, { asset, grid, (std::uint64_t) track->id, track->analysis != nullptr ? matchingGain (*track->analysis) : cautiousGain });

    now.send (engine::SetKeyLock { (std::uint8_t) index, keyLock }, [this] (DeckNow& n)
    {
        const bool follows = n.followsTempo, locks = n.locksPhase;
        n = {};
        n.track = (std::uint64_t) track->id;
        n.isLoaded = n.isTaken = true;
        n.keyLock = keyLock;
        n.followsTempo = follows && grid.isValid();
        n.locksPhase = locks && grid.isValid();
    });
    bendAsHeld();
}

/** Forgets everything that belonged to the track before. */
void Deck::adopt (const TrackRef& t)
{
    track = t;
    grid = t != nullptr ? gridOf (*t) : BeatGrid {};
    asset = nullptr;
    ends = {};
    loop = {};
    undoneCues.clear();
    forgetHolds();
    previewing = previewsLoop = isReversing = isPausedInSlip = playsAfterPlatter = false;
    isFresh = needsNewGrid = repeatsItsEnd = false;
    loopUnderSlip = 0;
    cueSeconds = t != nullptr ? usualStart() : 0;
}

double Deck::usualStart() const
{
    if (const auto* main = findCue (Cue::mainCue)) return main->seconds;

    if (desk.settings.startsAtFirstCue)
    {
        const auto first = std::min_element (track->cues.begin(), track->cues.end(), [] (const Cue& a, const Cue& b) { return a.seconds < b.seconds; });
        if (first != track->cues.end()) return first->seconds;
    }

    const double sound = track->analysis != nullptr && track->analysis->audibleStart > 0 ? track->analysis->audibleStart : ends.firstSound;
    return std::max (0.0, sound - beforeFirstSound);
}

/** Instant doubles: everything of the track, and nothing of the channel. */
void Deck::continueLike (Deck& other)
{
    keyLock = other.now->keyLock;
    now.send (engine::SetKeyLock { (std::uint8_t) index, keyLock }, [this] (DeckNow& n) { n.keyLock = keyLock; });

    wanted = other.now->isTaken ? other.wanted : DeckStatus::Sync::beat;
    ratio = other.now->isTaken ? other.ratio : ratioFor (desk.link.bpm() / std::max (0.1, other.now->rate));
    ownRate = other.ownRate;
    loop = other.loop;
    loopPower = other.loopPower;
    cueSeconds = other.cueSeconds;
    isFresh = false;

    now.send (engine::CopyDeck { (std::uint8_t) index, (std::uint8_t) other.index }, [&] (DeckNow& n)
    {
        const auto& o = *other.now;
        n.seconds = o.seconds;
        n.rate = o.rate;
        n.isPlaying = o.isPlaying;
        n.isBraking = o.isBraking;
        n.loopStart = o.loopStart;
        n.loopBeats = o.loopBeats;
        n.followsTempo = o.followsTempo;
        n.locksPhase = o.locksPhase;
        n.phaseOffset = o.phaseOffset;
    });

    if (other.previewing)
    {
        stop();
        jumpExactly (other.returnSeconds);
    }

    desk.knobs->copyTrackSettings (other.index, index);
}

//==============================================================================
void Deck::eject (Hand hand)
{
    notice.clear();
    problem.clear();
    if (track == nullptr || ! mayPlay (hand)) return;

    if (now->isMoving() || previewing)
    {
        say ("This deck is playing");
        return;
    }

    LoadRequest again;
    again.track = track;
    again.startSeconds = now->seconds;
    ejected = std::move (again);

    ++lastLoad;
    isLoading = false;
    wantsSlip = false;
    takenBy = Hand::agent;                              // an empty deck is anybody's
    adopt (nullptr);
    trackInEngine = 0;
    desk.link.engine.load (index, {});
    now.send (engine::SetSlip { (std::uint8_t) index, false }, [] (DeckNow& n) { n = {}; n.isTaken = true; });
}

void Deck::updateTrack (const TrackRef& t)
{
    if (track == nullptr || t == nullptr || t->id != track->id) return;

    const auto mainOf = [] (const Track& x) -> std::optional<double>
    {
        for (const auto& c : x.cues)
            if (c.slot == Cue::mainCue) return c.seconds;
        return std::nullopt;
    };

    const auto before = std::exchange (track, t);
    if (const auto main = mainOf (*t); main && main != mainOf (*before)) cueSeconds = *main;

    const bool isLouder = (before->analysis == nullptr) != (t->analysis == nullptr)
        || (t->analysis != nullptr && matchingGain (*before->analysis) != matchingGain (*t->analysis));
    needsNewGrid = needsNewGrid || isLouder || ! (gridOf (*t) == grid);
}

/** The engine takes a new grid only with the track, so the deck is loaded again and nothing moves. */
void Deck::applyNewGrid()
{
    if (isPausedInSlip) return;
    if (asset == nullptr || ! now->isTaken)
    {
        needsNewGrid = false;
        return;
    }

    const double here = now->seconds, in = secondsAt (loop.in), out = secondsAt (loop.out), tempoBefore = tempo();
    const bool followed = now->followsTempo, wasLooping = now->isLooping();
    ends = endsOf (*asset, gridOf (*track), desk.link.sampleRate());

    sendToEngine();
    ratio = ratioFor (desk.link.bpm());
    setSync (wanted != DeckStatus::Sync::off && grid.isValid(), wanted == DeckStatus::Sync::beat);
    if (! followed) ownRate = tempoBefore;
    now.send (engine::SetRate { (std::uint8_t) index, ownRate });
    jumpExactly (here);

    // Loops stay where they are in time, however the lines move.
    loop.in = beatAt (in);
    loop.out = beatAt (out);
    if (wasLooping && loop.hasOut) loopOn (loop.in, loop.out - loop.in);
    armSlip();
}

void Deck::replaceSound (const AssetRef& better)
{
    // Of a deck that the plan plays, only the engine has the sound.
    if (better != nullptr) asset = better;
}
}
