#include "plan/Moves.h"
#include "dsp/core/Numbers.h"
#include "plan/Curve.h"
#include "plan/Notation.h"
#include "plan/compile/Route.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace spritz::plan
{
namespace
{
using Shape = Curve::Shape;

/** What a move does, in bars from its start. Values are as the engine has them: 0 is silence for a gain. */
class Hands
{
public:
    Hands (const Gesture& g, float key) : bars (g.bars), amount (g.amount), notes (g.notes), semitones (key) {}

    struct Step { std::string_view lane; double start, end; std::optional<float> value; Shape shape; };

    void at (std::string_view lane, double bar, float value)                    { steps.push_back ({ lane, bar, bar, value, Shape::jump }); }
    void glide (std::string_view lane, double from, double to, float value, Shape shape = Shape::glide)     { steps.push_back ({ lane, from, to, value, shape }); }
    /** To what it would be there without the move. That happens at the end of each lane by itself. */
    void back (std::string_view lane, double bar)                               { steps.push_back ({ lane, bar, bar, {}, Shape::jump }); }

    /** A frequency on the way from where a filter does nothing, as far as the amount says. */
    float hertz (float open, float most) const                                  { return open * std::pow (most / open, amount); }

    const double bars;
    const float amount;
    const std::vector<float>& notes;
    const float semitones;
    std::vector<Step> steps;
};

constexpr double beat = 0.25;

/** The parts of a build: half of the time, a quarter, an eighth, and so on. Each with its start and length in bars. */
template <class Then>
void inEverShorterParts (double bars, int parts, Then then)
{
    double start = 0;
    for (int i = 0; i < parts; ++i)
    {
        const double length = i + 1 < parts ? (bars - start) / 2 : bars - start;
        then (i, start, length);
        start += length;
    }
}

/** The next power of two below, between two limits. */
float evenBeats (double beats, double least, double most)
{
    return (float) std::clamp (std::exp2 (std::floor (std::log2 (beats) + 1.0e-6)), least, most);
}

// Builds --------------------------------------------------------------------------------------------
void rollBuild (Hands& h)
{
    h.at ("roll", 0, 1);
    inEverShorterParts (h.bars, 5, [&] (int i, double start, double length) { h.at ("roll.size", start, evenBeats (length * (i < 4 ? 1 : 0.5), 1.0 / 16, 4)); });
    h.glide ("highpass", 0, h.bars, h.hertz (20, 900));
    h.glide ("reverb", h.bars / 2, h.bars, 0.4f * h.amount);
}

void filterBuild (Hands& h)
{
    h.at ("resonance", 0, 0.3f);
    h.glide ("highpass", 0, h.bars, h.hertz (20, 2200));
    h.glide ("reverb", h.bars / 2, h.bars, 0.4f * h.amount);
}

void noiseBuild (Hands& h)
{
    h.glide ("noise", 0, h.bars, 0.8f * h.amount);
    h.glide ("highpass", 0, h.bars, h.hertz (20, 350));
}

void gateBuild (Hands& h)
{
    inEverShorterParts (h.bars, 3, [&] (int i, double start, double) { h.at ("gate.time", start, (float) std::exp2 (-1 - i)); });
    h.glide ("gate", 0, h.bars / 2, h.amount);
    h.glide ("highpass", 0, h.bars, h.hertz (20, 400));
}

void washOut (Hands& h)
{
    h.at ("reverb.decay", 0, 6);
    h.glide ("reverb", 0, h.bars, 0.9f * h.amount);
    h.glide ("highpass", 0, h.bars, h.hertz (20, 700));
    // The tail is gone when the beat comes back, instead of lying over it.
    h.at ("reverb.decay", h.bars, 0.4f);
    h.back ("reverb.decay", h.bars + 1);
}

// Leaving things out --------------------------------------------------------------------------------
void gap (Hands& h)             { h.at ("vol", 0, 0); }
void bassOut (Hands& h)         { h.at ("low", 0, 0); }

void leaveOnly (Hands& h, std::string_view stem)
{
    for (const std::string_view name : { "drums", "bass", "melody", "vocals" }) if (name != stem) h.at (name, 0, 0);
}

void voiceAlone (Hands& h)      { leaveOnly (h, "vocals"); }
void drumsAlone (Hands& h)      { leaveOnly (h, "drums"); }

void breakdown (Hands& h)
{
    for (const std::string_view name : { "drums", "bass" }) h.at (name, 0, 0);
    h.at ("reverb", 0, 0.25f * h.amount);
    if (h.bars >= 2) h.at ("vol", h.bars - beat, 0);
}

// Effects -------------------------------------------------------------------------------------------
void echoThrow (Hands& h)       { h.at ("echo", 0, 0.8f * h.amount); }

void echoFreeze (Hands& h)
{
    const double caught = std::min (2 * beat, h.bars / 2);
    // The feedback takes 9 dB over the whole freeze, or a little more in a long one. The filters in the echo take about as
    // much again, so nothing longer than four bars would last.
    const double repeats = (h.bars - caught) / (beat / 2);
    h.at ("echo.time", 0, 0.5f);
    h.at ("echo.feedback", 0, (float) std::min (0.95, std::pow (10.0, -9.0 / 20 / repeats)));
    h.at ("echo", 0, 1);
    h.at ("vol", caught, 0);
    h.at ("echo", caught, 0);
    h.glide ("highpass", caught, h.bars, h.hertz (20, 900));
    h.at ("echo.feedback", h.bars, 0);
    h.back ("echo.feedback", h.bars + 1);
    h.back ("echo.time", h.bars + 1);
}

void wobble (Hands& h)
{
    const float closed = h.hertz (20000, 280);
    h.at ("resonance", 0, 0.35f);
    for (double at = 0; at < h.bars - 1.0e-6;)
    {
        const double length = std::min (at < h.bars / 2 ? 2 * beat : beat, h.bars - at);
        h.at ("lowpass", at, closed);
        h.glide ("lowpass", at, at + length / 2, 20000);
        h.glide ("lowpass", at + length / 2, at + length, closed);
        at += length;
    }
}

// The hand on the fader and on the record -------------------------------------------------------------
void transform (Hands& h)
{
    // Sixteenths, and in the last quarter twice as fast.
    for (double at = 0; at < h.bars - 1.0e-6;)
    {
        const double step = std::min (at < h.bars * 0.75 - 1.0e-6 ? beat / 2 : beat / 4, h.bars - at);
        h.back ("vol", at);
        h.at ("vol", at + step / 2, 0);
        at += step;
    }
}

/** Forward and back in the rhythm of a hand. Each stroke ends where it began. */
template <class Then>
void strokes (Hands& h, Then then)
{
    constexpr std::array lengths { 2, 2, 1, 1, 2 };                                 // in quarters of a beat: a bar has two of these
    h.at ("platter", 0, 0);
    std::size_t i = 0;
    for (double at = 0; at < h.bars - 1.0e-6;)
    {
        const double length = std::min (lengths[i++ % lengths.size()] * beat / 4, h.bars - at);
        h.glide ("platter", at, at + length / 4, 2.4f);
        h.glide ("platter", at + length / 4, at + length * 3 / 4, -2.4f);
        h.glide ("platter", at + length * 3 / 4, at + length, 0);
        then (at, length);
        at += length;
    }
}

void scratch (Hands& h)         { strokes (h, [] (double, double) {}); }

void chirp (Hands& h)
{
    // Closed where the record turns, so that only the two strokes are heard.
    strokes (h, [&h] (double at, double length)
    {
        h.at ("vol", at + length * 0.38, 0);
        h.back ("vol", at + length * 0.62);
    });
}

void tapeStop (Hands& h)        { h.glide ("platter", 0, h.bars, 0, Shape::exponential); }

void rewind (Hands& h)
{
    h.at ("lowpass", 0, 6000);
    h.at ("platter", 0, -3.5f);
    h.glide ("platter", 0, h.bars, -0.5f);
}

// Jumping about in the track --------------------------------------------------------------------------
void chop (Hands& h)
{
    // Half beats of the first bar. Whatever falls on a beat comes from one, so the groove holds.
    constexpr std::array<std::array<int, 8>, 4> orders {{ { 0, 1, 0, 1, 4, 5, 2, 3 }, { 0, 1, 2, 1, 0, 0, 6, 7 }, { 0, 0, 2, 3, 4, 1, 2, 2 }, { 0, 1, 4, 4, 6, 6, 6, 6 } }};
    const int slices = (int) std::lround (h.bars * 8);
    for (int i = 0; i < slices; ++i)
    {
        const bool isLastBar = i / 8 == (slices - 1) / 8 && slices > 8;
        const int from = orders[isLastBar ? 3 : (std::size_t) (i / 8 % 3)][(std::size_t) (i % 8)];
        h.at ("shift", i * beat / 2, (float) (from - i) / 2);
    }
}

void stutter (Hands& h)
{
    // The first half beat again and again, and in the last half only its beginning.
    for (double at = 0; at < h.bars - 1.0e-6; at += at < h.bars / 2 - 1.0e-6 ? beat / 2 : beat / 4) h.at ("shift", at, (float) (-at * 4));
}

void tonePlay (Hands& h)
{
    constexpr std::array usual { 0.0f, 0.0f, 3.0f, 0.0f, 5.0f, 3.0f, 7.0f, 5.0f };
    const auto notes = h.notes.empty() ? std::span<const float> (usual) : std::span<const float> (h.notes);
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        const double at = h.bars * (double) i / (double) notes.size();
        h.at ("shift", at, (float) (-at * 4));
        h.at ("semitones", at, std::clamp (h.semitones + notes[i], -12.0f, 12.0f));
    }
}

using Writer = void (Hands&);
struct Entry { Move move; Writer* write; };

constexpr std::array table {
    Entry { { "roll build", "Repeats that halve from a bar to a sixteenth, thinner and thinner. Into a drop, or in place of a weak build", 8, 1, 32, false }, rollBuild },
    Entry { { "filter build", "Everything thins out from below until the drop brings it back at once. The least risky build", 8, 1, 32, false }, filterBuild },
    Entry { { "noise build", "Noise that rises over the music. Over a build that lacks tension, or before a drop without one", 8, 1, 32, false }, noiseBuild },
    Entry { { "gate build", "Chops the sound, faster and faster. For pads and long chords", 8, 1, 32, false }, gateBuild },
    Entry { { "wash out", "Drowns the track in its own reverb, and the next beat comes in dry", 4, 1, 16, false }, washOut },
    Entry { { "gap", "Silence, usually for the last beat before a drop. The cheapest trick there is, and it always works", 0.25, 0.125, 2, false }, gap },
    Entry { { "bass out", "Takes the lows away and gives them back on the one. Every 16 or 32 bars, to keep a groove alive", 4, 0.25, 32, false }, bassOut },
    Entry { { "voice alone", "Only the voice, for a line that everybody sings", 8, 0.5, 32, true }, voiceAlone },
    Entry { { "drums alone", "Only the drums: a rest for the ears, or room for another melody", 8, 0.5, 32, true }, drumsAlone },
    Entry { { "breakdown", "Takes out drums and bass, with a beat of silence at its end. Makes a break where the track has none", 8, 1, 32, true }, breakdown },
    Entry { { "echo throw", "The last word or beat flies off in an echo while the track goes on", 0.25, 0.125, 2, false }, echoThrow },
    Entry { { "echo freeze", "Two beats keep repeating while the track is silent, until it comes back on the one", 4, 1, 4, false }, echoFreeze },
    Entry { { "wobble", "A low-pass that opens and closes on every other beat, then on every beat", 4, 0.5, 16, false }, wobble },
    Entry { { "transform", "Cuts the sound with the fader, in sixteenths and faster at the end. Over a long note or a voice", 1, 0.25, 4, false }, transform },
    Entry { { "scratch", "Forward and back over the first beat. Begin it on a voice, a horn or a snare, not on a pad", 1, 0.25, 4, false }, scratch },
    Entry { { "chirp", "A scratch with the fader closed where the record turns: two short notes to a stroke", 1, 0.25, 4, false }, chirp },
    Entry { { "tape stop", "The record slows down to a stop, and is back in time afterwards. Before a drop or at the end of a line", 1, 0.25, 4, false }, tapeStop },
    Entry { { "rewind", "The record is pulled back, and goes on as if nothing had happened. Once or twice a night", 1, 0.25, 2, false }, rewind },
    Entry { { "chop", "Plays the half beats of one bar in another order, as with cue pads. Over drums or a riff", 4, 1, 16, false }, chop },
    Entry { { "stutter", "The first half beat over and over, then its beginning twice as fast. Begin it on a word", 1, 0.25, 4, false }, stutter },
    Entry { { "tone play", "One sound as a melody: it starts anew for each note, in another key. Begin it on a long note or a stab. notes='0 3 5 7' in semitones", 2, 0.5, 8, false }, tonePlay },
};

constexpr auto justMoves = [] { std::array<Move, table.size()> list {}; for (std::size_t i = 0; i < list.size(); ++i) list[i] = table[i].move; return list; }();

const Entry& entryOf (const Move& m)
{
    return *std::find_if (table.begin(), table.end(), [&] (auto& e) { return e.move.name == m.name; });
}

std::vector<Hands::Step> stepsOf (const Move& move, const Gesture& gesture, float semitones)
{
    Hands h (gesture, semitones);
    entryOf (move).write (h);

    // Every lane that is still away at the end comes back there.
    std::vector<std::string_view> names;
    for (auto& s : h.steps) if (std::find (names.begin(), names.end(), s.lane) == names.end()) names.push_back (s.lane);
    for (const auto name : names)
    {
        const auto last = std::find_if (h.steps.rbegin(), h.steps.rend(), [name] (auto& s) { return s.lane == name; });
        if (last->value) h.back (name, std::max (last->end, h.bars));
    }
    return h.steps;
}
}

std::span<const Move> moves()   { return justMoves; }

const Move* findMove (std::string_view name)
{
    auto wanted = dsp::lowerCase (dsp::trimmed (name));
    for (auto& c : wanted) if (c == '-' || c == '_') c = ' ';
    if (wanted.empty()) return nullptr;
    const Move* found = nullptr;
    for (auto& m : justMoves)
    {
        if (m.name == wanted) return &m;
        if (m.name.find (wanted) == std::string_view::npos) continue;
        if (found != nullptr) return nullptr;
        found = &m;
    }
    return found;
}

std::vector<std::string> lanesOf (const Move& move)
{
    std::vector<std::string> names;
    Gesture gesture;
    gesture.bars = move.usualBars;
    for (auto& s : stepsOf (move, gesture, 0)) if (std::find (names.begin(), names.end(), s.lane) == names.end()) names.emplace_back (s.lane);
    return names;
}

void writeMove (std::vector<Lane>& lanes, const Gesture& gesture, double atBar, const std::function<float (std::string_view)>& usual, float semitones)
{
    const auto* move = findMove (gesture.move);
    if (move == nullptr) return;
    auto steps = stepsOf (*move, gesture, semitones);

    while (! steps.empty())
    {
        const auto name = steps.front().lane;
        const auto rest = std::stable_partition (steps.begin(), steps.end(), [name] (auto& s) { return s.lane == name; });
        const std::vector<Hands::Step> mine (steps.begin(), rest);
        steps.erase (steps.begin(), rest);

        const auto printed = printedLaneName (name);
        const auto& info = *findLaneInfo (name);
        auto lane = std::find_if (lanes.begin(), lanes.end(), [&] (auto& l) { return printedLaneName (l.param) == printed; });
        if (lane == lanes.end()) lane = lanes.insert (lanes.end(), Lane { std::string (name), { usual (name), {} }, false });

        const auto old = lane->curve;
        const double start = atBar + mine.front().start, end = atBar + mine.back().end;
        Curve fresh { old.first, {} };
        for (auto& s : old.steps)
        {
            if (s.endBar <= start) fresh.steps.push_back (s);
            else if (s.startBar < start) fresh.steps.push_back ({ s.startBar, start, old.valueAt (start, info.unit), s.shape });
        }
        for (auto& s : mine)
        {
            const float value = s.value ? std::clamp (*s.value, info.min, info.max) : old.valueAt (atBar + s.end, info.unit);
            fresh.steps.push_back ({ atBar + s.start, atBar + s.end, value, s.shape });
        }
        for (auto& s : old.steps)
        {
            if (s.endBar <= end) continue;
            fresh.steps.push_back (s);
            fresh.steps.back().startBar = std::max (s.startBar, end);
        }
        lane->curve = std::move (fresh);
    }
}

std::optional<double> barsAfterEntry (const Item& item, double trackBar)
{
    Route route (item.loops, item.skips, item.tempoRatio, 1.0e6);
    route.enter (0, item.inBar * 4);
    const auto beat = route.lastHeardAt (trackBar * 4);
    return beat ? std::optional (*beat / 4) : std::nullopt;
}

namespace
{
/** Whose lanes decide where a gesture begins, and for how long. */
struct Stage { std::optional<double> start; const Mix *in = nullptr, *out = nullptr; double origin = 0, left = 1.0e9; };

Stage stageOf (const SetPlan& plan, const Gesture& g)
{
    Stage s;
    const auto* item = plan.item (g.over);
    if (item == nullptr || ! (s.start = barsAfterEntry (*item, g.atBar))) return s;
    constexpr double tiny = 1.0e-6;

    if (const auto* into = plan.mixInto (item->id); into != nullptr && *s.start < into->bars - tiny)
    {
        s.in = into;
        s.left = into->bars - *s.start;
        return s;
    }

    const auto* next = plan.mixOutOf (item->id);
    const auto leaves = next != nullptr ? barsAfterEntry (*item, next->atBar) : std::nullopt;
    if (! leaves) return s;
    if (*s.start < *leaves - tiny) { s.left = *leaves - *s.start; return s; }
    if (*s.start >= *leaves + next->bars - tiny) { s.start.reset(); return s; }
    s.out = next;
    s.origin = *leaves;
    s.left = *leaves + next->bars - *s.start;
    return s;
}
}

std::optional<double> barsUntilMixDecides (const SetPlan& plan, const Gesture& g)
{
    const auto stage = stageOf (plan, g);
    return stage.start && stage.left < g.bars - 1.0e-6 ? std::optional (stage.left) : std::nullopt;
}

SetPlan performMoves (const SetPlan& document, const TrackSource& tracks, std::vector<std::string>& notices)
{
    auto plan = document;
    auto gestures = document.gestures;
    std::stable_sort (gestures.begin(), gestures.end(), [] (auto& a, auto& b) { return a.atBar < b.atBar; });

    for (auto& g : gestures)
    {
        const auto name = "m" + std::to_string (g.id);
        const auto stage = stageOf (document, g);
        const auto* move = findMove (g.move);
        if (move == nullptr) { notices.push_back (name + ": there is no move '" + g.move + "'"); continue; }
        if (! stage.start) { notices.push_back (name + " isn't heard: that part of i" + std::to_string (g.over) + " isn't in the set"); continue; }
        if (stage.left < g.bars - 1.0e-6)
        {
            if (stage.left < move->shortestBars - 1.0e-6) { notices.push_back (name + " isn't heard: a mix begins or ends too soon after it"); continue; }
            notices.push_back (name + " is cut off after " + dsp::printNumber (stage.left, 2) + " bars, where the lanes of a mix take over");
            g.bars = stage.left;
        }

        auto& item = *plan.item (g.over);
        const auto track = tracks.find (item.track);
        if (move->needsStems && (track == nullptr || ! track->hasStems)) { notices.push_back (name + " isn't heard: '" + g.move + "' needs the stems of i" + std::to_string (g.over)); continue; }

        const auto valueIn = [] (const std::vector<Lane>& lanes, std::string_view lane, double bar) -> std::optional<float>
        {
            for (auto& l : lanes) if (printedLaneName (l.param) == printedLaneName (lane)) return l.curve.valueAt (bar, findLaneInfo (lane)->unit);
            return {};
        };
        const auto key = (float) item.semitones;
        // A lane that begins here goes on from what was so far: the last value of a mix stays until somebody says something else.
        const auto usual = [&] (std::string_view lane)
        {
            if (stage.out != nullptr) if (const auto v = valueIn (item.lanes, lane, stage.origin)) return *v;
            if (const auto* into = plan.mixInto (item.id); stage.in == nullptr && into != nullptr) if (const auto v = valueIn (into->inLanes, lane, into->bars)) return *v;
            return printedLaneName (lane) == "key" ? key : findLaneInfo (lane)->defaultValue;
        };

        auto& lanes = stage.in != nullptr ? plan.mix (stage.in->id)->inLanes : stage.out != nullptr ? plan.mix (stage.out->id)->outLanes : item.lanes;
        writeMove (lanes, g, *stage.start - stage.origin, usual, key);
    }
    return plan;
}
}
