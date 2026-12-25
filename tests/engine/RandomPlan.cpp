#include "RandomPlan.h"
#include <algorithm>

namespace spritz::engine::test
{
namespace
{
/** Made once for all plans. */
const std::array<AssetRef, 4>& someTracks()
{
    static const std::array<AssetRef, 4> tracks { musicAt (124, 3000000), musicAt (128, 3000000, 4), musicAt (120, 3000000, 4), musicAt (140, 3000000) };
    return tracks;
}

constexpr std::array trackTempos { 124.0, 128.0, 120.0, 140.0 };

std::vector<TapeSpan> randomTape (Dice& dice, double perBeat, double beats)
{
    std::vector<TapeSpan> tape;
    double at = 0;

    while (at < beats * perBeat)
    {
        TapeSpan span;
        span.tapeStart = at;
        span.sourceStart = perBeat * dice.below (60);
        const bool loops = dice.oneIn (3);
        span.length = perBeat * (loops ? std::exp2 (dice.below (5) - 2) : 1 + dice.below (32));
        span.repeats = loops ? 1 + dice.below (12) : 1;
        tape.push_back (span);
        at = span.tapeEnd();
    }

    return tape;
}

Lane randomLane (Dice& dice, ParamId id, double frames)
{
    const auto& info = infoFor (id);
    const int numPoints = 1 + dice.below (6);
    Lane lane { id, {} };

    for (int i = 0; i < numPoints; ++i)
        lane.points.push_back ({ (Frame) (frames * (i + dice.between (0, 0.9)) / numPoints), (float) dice.between ((double) info.min, (double) info.max),
                                 (LanePoint::Curve) dice.below (6) });

    // A track that nobody hears tests nothing.
    if (info.id == "trim" || info.id == "fader")
        for (auto& p : lane.points) p.value = std::clamp (p.value, 0.3f, 1.0f);

    return lane;
}
}

std::shared_ptr<CompiledPlan> RandomPlan::make (std::uint32_t seed) const
{
    Dice dice (seed);
    std::vector<TempoMap::Point> tempo;
    for (double beat = 0; beat < beats; beat += 4 + dice.below (32)) tempo.push_back ({ beat, dice.between (116, 134), dice.oneIn (2) });

    std::vector<PlannedTrack> tracks;
    std::uint64_t id = 1;

    for (int deck = 0; deck < decks; ++deck)
    {
        double beat = deck == 0 ? 0 : dice.below (16);

        while (beat < beats)
        {
            const auto which = (std::size_t) dice.below (4);
            PlannedTrack t { .deck = deck, .asset = someTracks()[which], .trackBpm = trackTempos[which], .startBeat = beat };
            t.endBeat = std::min (beats, beat + 4 + dice.below (40));
            t.trackBeat = dice.below (40);
            t.pitch = withStretch && ! dice.oneIn (3) ? Pitch::keyLocked : Pitch::vinyl;
            t.id = id++;
            if (dice.oneIn (3)) t.tape = randomTape (dice, 60 * rate / t.trackBpm, t.endBeat - beat);
            beat = t.endBeat + (dice.oneIn (2) ? 0 : dice.below (8));
            tracks.push_back (std::move (t));
        }
    }

    auto plan = planOf (std::move (tracks), std::move (tempo));
    const double frames = plan->tempo.frameAt (beats);
    plan->plannedUntil = (Frame) frames;

    for (int deck = 0; deck < decks; ++deck)
        for (int p = 0; p < numDeckParams; ++p)
        {
            const bool isEffect = p >= (int) DeckParam::fx, isTranspose = p == (int) DeckParam::semitones;
            if ((isTranspose && ! withStretch) || dice.between (0, 1) > (isEffect ? 0.3 * effects : 0.3)) continue;
            plan->lanes.push_back (randomLane (dice, { (std::uint8_t) deck, (std::uint8_t) p }, frames));
        }

    return plan;
}

Command::What randomTouch (Dice& dice, int decks)
{
    const auto deck = (std::uint8_t) dice.below (decks);

    switch (dice.below (24))
    {
        case 0: case 1: case 2:
        {
            const ParamId id = deckParam (deck, (DeckParam) dice.below (numDeckParams));
            const auto& info = infoFor (id);
            return SetParam { id, (float) dice.between ((double) info.min, (double) info.max), (float) dice.between (0, 0.2) };
        }
        case 3: case 4:  return ReleaseParam { deckParam (deck, (DeckParam) dice.below (numDeckParams)), (float) dice.between (0, 1) };
        case 5: case 6:  return TakeDeck { deck };
        case 7: case 8:  return ReturnDeck { deck, (float) dice.between (0, 0.5) };
        case 9:          return Play { deck };
        case 10:         return Stop { deck, dice.oneIn (2) ? 0.0f : (float) dice.between (0.1, 1), dice.oneIn (3) ? -3.0f : 0.0f };
        case 11:         return Jump { deck, (double) dice.below (100), dice.oneIn (2) ? 1.0 : 0.0, dice.between (0, 100) };
        case 12:         return JumpBy { deck, (double) dice.below (17) - 8 };
        case 13:         return SetSync { deck, ! dice.oneIn (3), ! dice.oneIn (3), 1 };
        case 14:         return SetRate { deck, dice.between (0.85, 1.15) };
        case 15:         return Nudge { deck, (float) dice.between (-0.1, 0.1) };
        case 16:         return Bend { deck, dice.oneIn (2) ? 0.0f : (float) dice.between (-0.08, 0.08) };
        case 17:         return SetKeyLock { deck, ! dice.oneIn (3) };
        case 18:         return SetLoop { deck, (double) dice.below (80), std::exp2 (dice.below (8) - 4), true };
        case 19:         return SetLoop { deck, 0, 0, false };
        case 20:         return SetSlip { deck, dice.oneIn (2) };
        case 21:         return Scratch { deck, (float) dice.between (-4, 4) };
        case 22:         return EndScratch { deck };
        default:         if (dice.oneIn (2)) return ReleaseTempo {};
                         return SetTempo { dice.between (110, 140), (float) dice.between (0, 1) };
    }
}

void Device::run (int quanta)
{
    for (int i = 0; i < quanta; ++i)
    {
        engine.render (out);
        heard.insert (heard.end(), block.channels[0].begin(), block.channels[0].end());
    }
    engine.publishSnapshot (1, 0.1f);
}

void Device::runTo (Frame position)
{
    run ((int) ((position - engine.position()) / quantum));
}

std::vector<Event> Device::takeEvents()
{
    std::vector<Event> events;
    for (Event e; engine.nextEvent (e);) events.push_back (e);
    return events;
}
}
