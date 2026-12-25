#include "SessionImpl.h"
#include "control/script/MixPlaces.h"
#include "control/script/Values.h"
#include "session/plan/Cuts.h"
#include "session/plan/Merge.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

/** From the plan to a person's hands, and back to the plan at a phrase of what they play. */
namespace spritz::session
{
using control::refOf;

namespace
{
constexpr double beatsPerPhrase = 16;
constexpr float audible = 0.003f;
constexpr double shortestStay = 8;                          // bars before the plan mixes out of what it was given
}

std::optional<int> Session::Impl::audibleDeck() const
{
    const auto s = engine.snapshot();
    std::optional<int> loudest;
    float level = audible;
    for (int d = 0; d < engine.config().decks; ++d)
    {
        const auto& deck = s.decks[(std::size_t) d];
        const float peak = std::max (deck.peak[0], deck.peak[1]);
        // What nobody has in their hands is the end of a set that fades out.
        if (deck.isTaken && deck.isPlaying && deck.track != 0 && deck.rate > 0 && peak > level) { loudest = d; level = peak; }
    }
    return loudest;
}

void Session::Impl::takeOver()
{
    const Change change (*this);
    if (now.mode == Mode::idle || (now.mode == Mode::handsOn && ! joinIsDue && ! handover)) return;

    launchIsDue = joinIsDue = false;
    handover.reset();
    now.giveBackBeat = -1;
    if (now.mode == Mode::paused && stage.isRunning()) engine.send ({ engine::Pause { false } });

    stage.freeze();
    const auto s = engine.snapshot();
    for (int d = 0; d < engine.config().decks; ++d) if (s.decks[(std::size_t) d].isLoaded) booth->takeDeck (d);

    now.mode = Mode::handsOn;
    log (Kind::taken, "you", "everything");
}

void Session::Impl::giveBack()
{
    const Change change (*this);

    if (now.mode == Mode::handsOn)
    {
        joinIsDue = ! handover;
        touch();
        return;
    }

    // Single decks go back to where the plan is by now.
    const auto s = engine.snapshot();
    for (int d = 0; d < engine.config().decks; ++d) if (s.decks[(std::size_t) d].isTaken) booth->giveBack (d);
    booth->letGoOfAll();
    if (now.mode == Mode::playing) log (Kind::givenBack, "you", "all decks");
}

/** An error if it has to be tried again a little later. */
Status Session::Impl::tryJoin()
{
    const auto s = engine.snapshot();
    const auto deck = audibleDeck();
    const auto* left = stage.isRunning() ? placeAt (stage.now()) : nullptr;     // where the plan was when it was taken

    if (! deck)
    {
        // Silence in the room: the plan begins again where it was, at once.
        if (left != nullptr && now.plan->item (left->id) != nullptr)
        {
            const double beat = stage.beatAt (stage.now()), bar = std::floor (left->trackBeatAt (beat) / 4);
            auto rest = restOf (*now.plan, left->id, bar, (beat - left->startBeat) / 4);
            tidy (rest, stage.tracks());
            now.plan = std::make_shared<const plan::SetPlan> (std::move (rest));
        }
        joinIsDue = false;
        now.mode = Mode::playing;
        booth->letGoOfAll();
        launchIsDue = true;
        log (Kind::givenBack, "you", "the set");
        return Ok {};
    }

    const auto& playing = s.decks[(std::size_t) *deck];
    const auto track = library->find ((TrackId) playing.track);
    if (track == nullptr) return Error { "what plays isn't in the library" };
    const auto grid = track->analysis != nullptr ? track->analysis->grid : track->fileGrid;
    const double rate = engine.config().sampleRate;
    const double trackBpm = grid.isValid() ? grid.bpmAt (playing.beat) : 120;
    const double beatsPerSecond = playing.rate * trackBpm / 60;

    // How far the track goes until the plan has it: to a phrase, or out of the loop it is in.
    const double soon = (double) (stage.soonest() - s.frame) / rate + 0.5;
    double from = 0, beats = 0;                             // of the track: where the plan enters, and how far that is from here
    if (playing.loopBeats > 0)
    {
        from = playing.loopStart + playing.loopBeats;
        beats = from - playing.beat;
        while (beats < soon * beatsPerSecond) beats += playing.loopBeats;
    }
    else
    {
        const double earliest = playing.beat + soon * beatsPerSecond;
        const auto phrase = control::phraseFrom (*track, earliest / 4);
        from = phrase && *phrase * 4 - earliest <= 2 * beatsPerPhrase ? *phrase * 4 : std::ceil (earliest / 4) * 4;
        beats = from - playing.beat;
    }

    // The clock counts frames of the plan, which aren't those of the room while somebody holds the tempo.
    const double setBeatsPerSecond = std::max (s.bpm, 1.0) / 60;
    const double setBeats = beats / beatsPerSecond * setBeatsPerSecond;
    const double plannedBeat = stage.isRunning() ? s.beat + setBeats : 0;
    const Frame at = stage.isRunning() ? s.frame + (Frame) std::llround (setBeats * 60 * rate / std::max (s.bpm, 1.0)) : s.frame + (Frame) std::llround (beats / beatsPerSecond * rate);
    const auto rounded = (Frame) std::llround ((double) at / engine::quantum) * engine::quantum;

    // The track becomes an item, unless it is one of the plan that hasn't been played.
    auto plan = *now.plan;
    const double bar = from / 4;
    auto item = plan.items.begin();
    if (left != nullptr) while (item != plan.items.end() && item->id != left->id) ++item;
    const auto there = std::find_if (item, plan.items.end(), [&] (auto& i) { return i.track == track->id; });

    if (there != plan.items.end())
    {
        const auto* place = now.timeline->find (there->id);
        const double heard = left != nullptr && there->id == left->id && place != nullptr ? (stage.beatAt (stage.now()) - place->startBeat) / 4 : 0;
        plan = restOf (plan, there->id, bar, std::max (0.0, heard));
    }
    else
    {
        plan::Item mine;
        mine.id = plan.nextId++;
        mine.track = track->id;
        mine.inBar = bar;
        mine.author = "you";
        if (left != nullptr && item != plan.items.end()) ++item;
        plan.items.erase (plan.items.begin(), item);
        plan.items.insert (plan.items.begin(), mine);
    }

    tidy (plan, *library);
    if (const auto* out = plan.items.empty() ? nullptr : plan.mixOutOf (plan.items.front().id); out != nullptr && out->atBar < bar + shortestStay)
    {
        auto& mix = *plan.mix (out->id);
        const double end = control::endBarOf (plan.items.front(), *track);
        const auto phrase = control::phraseFrom (*track, bar + shortestStay);
        mix.atBar = std::clamp (phrase.value_or (std::ceil (bar + shortestStay)), bar, std::max (bar, end - 1));
        mix.bars = std::clamp (mix.bars, 0.0, std::max (0.0, end - mix.atBar));
        mix.switchBar = std::min (mix.switchBar, mix.bars);
        if (! plan::applyStyle (mix, plan, *library)) mix.style.clear();
    }

    const double ratio = plan.items.front().tempoRatio;
    const auto compiled = stage.launch (plan, rounded, Stage::Continuation { *deck, beatsPerSecond * 60 * ratio });
    if (! compiled) return compiled.error();

    joinIsDue = false;
    begun = { plan.items.front().id };
    handover = Handover { *deck, rounded };
    now.giveBackBeat = plannedBeat;
    Revision r;
    r.author = "you";
    r.label = "Go on from " + trackName (*library, track->id);
    adopt (std::move (plan), *compiled, std::move (r));
    return Ok {};
}

void Session::Impl::finishHandover()
{
    // From then on the plan plays the same on that deck, so it does no harm if this comes a moment later.
    if (! handover || stage.now() < handover->at) return;

    const auto s = engine.snapshot();
    for (int d = 0; d < engine.config().decks; ++d) if (s.decks[(std::size_t) d].isTaken) booth->giveBack (d);
    booth->letGoOfAll();
    handover.reset();
    now.giveBackBeat = -1;
    now.mode = Mode::playing;
    log (Kind::givenBack, "you", "the set");
}
}
