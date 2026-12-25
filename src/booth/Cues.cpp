#include "booth/Deck.h"
#include <algorithm>
#include <cmath>

/** The CUE button, hot cues, and hearing them as long as they are held. */
namespace spritz::booth
{
namespace
{
constexpr int numSlots = 64;
constexpr std::size_t numUndone = 32;
/** A platter that turns slower than this is being held. */
constexpr double standstill = 0.01;
}

bool Deck::pressCue (Hold& hold)
{
    const bool isHeldStill = now->isScratching && ! isReversing && std::abs (now->rate) < standstill;
    const bool cueMeansPlay = desk.settings.cueMode == Settings::CueMode::cuePlay;

    if (previewing)
    {
        preview (hold, cueSeconds);
        return true;
    }

    if (now->isMoving() && ! isHeldStill)
    {
        goToCue();
        if (cueMeansPlay) hold.release = Hold::Release::play;
        return true;
    }

    const bool isAtCue = std::abs (now->seconds - cueSeconds) * desk.link.sampleRate() <= engine::quantum;

    if (! isHeldStill && isAtEnd())
    {
        goToCue();
        return true;
    }

    if (isHeldStill || ! isAtCue) storeMainCue (now->seconds);

    if (cueMeansPlay)               hold.release = Hold::Release::play;
    else if (isAtCue && ! isHeldStill) preview (hold, cueSeconds);
    return true;
}

void Deck::storeMainCue (double seconds)
{
    endPauseInSlip();
    const double at = snapped (seconds);
    cueSeconds = at;
    if (std::abs (at - now->seconds) * desk.link.sampleRate() > 0.01) jumpExactly (at);

    editCues ([at] (std::vector<Cue>& cues)
    {
        const auto main = std::find_if (cues.begin(), cues.end(), [] (const Cue& c) { return c.slot == Cue::mainCue; });
        if (main != cues.end()) main->seconds = at;
        else
        {
            Cue cue;
            cue.seconds = at;
            cues.insert (cues.begin(), cue);
        }
    }, false);
}

/** Exactly there, and it stands. */
void Deck::goToCue()
{
    settle();
    forgetHolds();
    dropSlip();
    if (now->isScratching) playsAfterPlatter = false;
    stop();
    jumpExactly (cueSeconds);
    restoreLock();
    armSlip();
}

//==============================================================================
void Deck::preview (Hold& hold, double seconds)
{
    hold.release = Hold::Release::endPreview;
    returnSeconds = seconds;

    if (previewing)
    {
        endPreviewedLoop();
        jumpExactly (seconds);
        return;
    }

    dropSlip();
    stop();
    previewing = true;

    const bool hasReference = agreeOnTempo();
    jumpExactly (seconds);

    // Whoever listens for a place wants to hear that place, and not the closest one that is in time.
    if (now->followsTempo)
    {
        if (! hasReference) leadSet();
        setSync (true, ! hasReference && wanted == DeckStatus::Sync::beat);
    }

    now.send (engine::Play { (std::uint8_t) index }, [this] (DeckNow& n) { n.isPlaying = true; n.rate = tempo(); });
}

void Deck::endPreviewedLoop()
{
    if (std::exchange (previewsLoop, false)) loopOff();
}

/** PLAY while something is held: it plays on, and letting go does nothing. */
void Deck::latchPreview()
{
    previewing = previewsLoop = false;
    forgetHolds();
    armSlip();
}

void Deck::endPreview()
{
    previewing = false;
    settle();
    endPreviewedLoop();
    stop();
    jumpExactly (returnSeconds);
    restoreLock();
    armSlip();
}

//==============================================================================
const Cue* Deck::findCue (int slot) const
{
    if (track == nullptr) return nullptr;
    const auto found = std::find_if (track->cues.begin(), track->cues.end(), [slot] (const Cue& c) { return c.slot == slot; });
    return found != track->cues.end() ? &*found : nullptr;
}

bool Deck::pressHotCue (Hold& hold)
{
    const int slot = hold.argument;
    if (slot < 0 || slot >= numSlots) return refuse ("There is no such pad");

    const auto* found = findCue (slot);
    if (found == nullptr) return storeHotCue (slot);

    const auto cue = *found;
    if (cue.seconds >= length()) return refuse ("The cue is behind the end of the track");
    if (! take (hold.hand)) return false;
    settle();

    if (cue.loopSeconds > 0) return pressSavedLoop (hold, cue);

    if (now->isMoving() && ! previewing)
    {
        if (wantsSlip) hold.release = Hold::Release::backFromSlip;
        return jumpAsQuantizeSays (cue.seconds);
    }

    preview (hold, cue.seconds);
    return true;
}

bool Deck::pressSavedLoop (Hold& hold, const Cue& cue)
{
    const double in = beatAt (cue.seconds), beats = beatAt (cue.seconds + cue.loopSeconds) - in;
    if (! fits (in, beats)) return false;
    loop = { true, true, in, in + beats };

    if (! now->isMoving() || previewing)
    {
        // First to its start and then the loop, or the loop would pull the playhead into itself.
        loopOff();
        preview (hold, cue.seconds);
        previewsLoop = true;
        return loopOn (in, beats);
    }

    const bool isOn = now->isLooping() && std::abs (now->loopStart - in) < 1.0e-6 && std::abs (now->loopBeats - beats) < 1.0e-6;

    if (isOn)
    {
        loopOff();
        return true;
    }

    if (heard() >= cue.seconds + cue.loopSeconds)
    {
        loopOff();
        if (! jumpAsQuantizeSays (cue.seconds)) return false;
    }
    else if (now->isLooping()) loopOff();

    return loopOn (in, beats);
}

bool Deck::storeHotCue (int slot)
{
    Cue cue;
    cue.slot = slot;

    if (now->isLooping() && ! isHeld (Hold::Release::endRoll))
    {
        cue.seconds = secondsAt (now->loopStart);
        cue.loopSeconds = secondsAt (now->loopStart + now->loopBeats) - cue.seconds;
    }
    else cue.seconds = snapped (heard());

    editCues ([&] (std::vector<Cue>& cues) { cues.push_back (cue); });
    return true;
}

bool Deck::clearHotCue (int slot)
{
    if (slot < 0 || findCue (slot) == nullptr) return false;

    editCues ([slot] (std::vector<Cue>& cues) { std::erase_if (cues, [slot] (const Cue& c) { return c.slot == slot; }); });

    // The pad has nothing to do with it any more, so its release can't end what it began.
    for (auto& h : holds)
        if (h.button == Button::hotCue && h.argument == slot) h.release = Hold::Release::nothing;
    if (previewing && ! isHeld (Hold::Release::endPreview)) endPreview();
    return true;
}

void Deck::editCues (const std::function<void (std::vector<Cue>&)>& change, bool canBeUndone)
{
    if (canBeUndone)
    {
        undoneCues.push_back (track->cues);
        if (undoneCues.size() > numUndone) undoneCues.erase (undoneCues.begin());
    }

    auto changed = std::make_shared<Track> (*track);
    change (changed->cues);
    // Doubles show the same track, so all decks hear of it.
    for (auto& d : desk.decks)
        if (d->track != nullptr && d->track->id == changed->id) d->track = changed;
    if (desk.announceEdit) desk.announceEdit (track);
}

void Deck::undoCueEdit()
{
    if (track == nullptr || undoneCues.empty()) return;
    auto before = std::move (undoneCues.back());
    undoneCues.pop_back();

    // The main cue isn't one of the pads.
    std::erase_if (before, [] (const Cue& c) { return c.slot == Cue::mainCue; });
    editCues ([&] (std::vector<Cue>& cues)
    {
        std::erase_if (cues, [] (const Cue& c) { return c.slot != Cue::mainCue; });
        cues.insert (cues.end(), before.begin(), before.end());
    }, false);
}
}
