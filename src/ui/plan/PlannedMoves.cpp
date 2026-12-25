#include "PlannedMoves.h"
#include "plan/Moves.h"
#include "plan/Notation.h"
#include "ui/support/Format.h"
#include <algorithm>
#include <cmath>

namespace spritz::ui
{
using engine::DeckParam;

namespace
{
constexpr int lastSoundParam = (int) DeckParam::high;       // what the picture of a wave can show

bool isGain (engine::ParamId p)     { return p.index <= lastSoundParam; }

juce::String lengthText (double beats)
{
    if (beats < 4.0) return countText (juce::roundToInt (beats), "beat", "beats");
    return countText (juce::roundToInt (beats / 4.0), "bar", "bars");
}

/** "Bass out", "Vocals in", "Echo to 60%". */
juce::String wordsFor (engine::ParamId p, float from, float to)
{
    const auto word = wordFor (p);

    if (isGain (p))
    {
        if (to <= 0.02f)                    return word + " out";
        if (from <= 0.02f)                  return word + " in";
        return word + (to < from ? " down" : " up");
    }

    if (p.index == (int) DeckParam::highPass || p.index == (int) DeckParam::lowPass)
    {
        const bool opens = p.index == (int) DeckParam::highPass ? to <= 25.0f : to >= 18000.0f;
        return opens ? word + " opens" : word + " to " + (to >= 1000.0f ? juce::String (to / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (to)) + " Hz");
    }

    if (p.index >= (int) DeckParam::fx && (p.index - (int) DeckParam::fx) % (2 + engine::numFxSettings) == 0)
        return to <= 0.0f ? word + " off" : word + " to " + juce::String (juce::roundToInt (to * 100.0f)) + "%";

    return word + " to " + juce::String (to, 1);
}
}

juce::String wordFor (engine::ParamId p)
{
    switch ((DeckParam) p.index)
    {
        case DeckParam::trim:           return "Trim";
        case DeckParam::fader:          return "Fader";
        case DeckParam::drums:          return "Drums";
        case DeckParam::bass:           return "Bass stem";
        case DeckParam::melody:         return "Melody";
        case DeckParam::vocals:         return "Vocals";
        case DeckParam::low:            return "Bass";
        case DeckParam::mid:            return "Mids";
        case DeckParam::high:           return "Highs";
        case DeckParam::highPass:       return "High-pass";
        case DeckParam::lowPass:        return "Low-pass";
        case DeckParam::resonance:      return "Resonance";
        case DeckParam::semitones:      return "Pitch";
        case DeckParam::crossfaderSide: return "Crossfader side";
        case DeckParam::cue:            return "Headphones";
        case DeckParam::fx:             break;
    }

    const int offset = p.index - (int) DeckParam::fx, size = 2 + engine::numFxSettings;
    const auto name = engine::nameOf ((engine::Fx) (offset / size));
    return juce::String (std::string (name)).substring (0, 1).toUpperCase() + juce::String (std::string (name)).substring (1);
}

juce::String describe (const plan::Mix& m)
{
    auto name = m.style.empty() ? juce::String ("Mix") : juce::String (m.style);
    name = name.substring (0, 1).toUpperCase() + name.substring (1);
    return m.bars <= 0.0 ? name : name + ", " + lengthText (m.bars * 4.0);
}

bool PlannedMoves::update (std::shared_ptr<const session::State> state, const std::function<TrackRef (TrackId)>& tracks)
{
    if (state == current) return false;
    const auto before = std::move (current);
    current = std::move (state);
    if (before != nullptr && current != nullptr && before->plan == current->plan && before->timeline == current->timeline) return false;

    moves.clear();
    spans.clear();
    if (current == nullptr || current->plan == nullptr || current->timeline == nullptr) return true;

    const auto& plan = *current->plan;
    const auto& timeline = *current->timeline;

    for (auto& place : timeline.places)
    {
        const auto* item = plan.item (place.id);
        const auto track = tracks (place.track);
        PlannedMove start;
        start.kind = PlannedMove::Kind::start;
        start.deck = place.deck;
        start.startBeat = start.endBeat = place.startBeat;
        start.item = place.id;

        const double inBeat = place.path.empty() ? 0.0 : place.path.front().trackBeat;
        start.label = "Start at " + barText (inBeat);
        if (track != nullptr && track->analysis != nullptr)
            for (auto& cue : track->cues)
                if (cue.slot >= 0 && std::abs (track->analysis->grid.beatAt (cue.seconds) - inBeat) < 0.25)
                    start.label = "Start at Cue " + juce::String::charToString ((juce::juce_wchar) ('A' + cue.slot));
        moves.push_back (start);

        auto end = start;
        end.kind = PlannedMove::Kind::end;
        end.startBeat = end.endBeat = place.endBeat;
        end.label = "End";
        moves.push_back (end);

        // A scratch or a chop jumps about, and says so itself.
        const auto isInGesture = [&] (double setBeat)
        {
            return std::any_of (plan.gestures.begin(), plan.gestures.end(), [&] (auto& g)
            {
                if (g.over != place.id || item == nullptr) return false;
                const auto after = plan::barsAfterEntry (*item, g.atBar);
                return after && setBeat > place.startBeat + *after * 4.0 - 0.01 && setBeat < place.startBeat + (*after + g.bars) * 4.0 + 0.01;
            });
        };

        // Jumps have two points at one beat of the set. Back is a round of a loop, forward leaves something out.
        for (std::size_t i = 1; i < place.path.size(); ++i)
        {
            const auto &a = place.path[i - 1], &b = place.path[i];
            if (b.setBeat > a.setBeat || std::abs (b.trackBeat - a.trackBeat) < 0.01 || isInGesture (a.setBeat)) continue;
            auto move = start;
            move.startBeat = move.endBeat = a.setBeat;
            move.kind = b.trackBeat < a.trackBeat ? PlannedMove::Kind::loop : PlannedMove::Kind::skip;
            move.label = move.kind == PlannedMove::Kind::loop ? "Loop " + lengthText (a.trackBeat - b.trackBeat) : "Skip to " + barText (b.trackBeat);
            moves.push_back (move);
        }

        if (item != nullptr) addLanes (item->lanes, item->id, 0, place.deck, place.startBeat, place.endBeat);
    }

    for (auto& mix : plan.mixes)
    {
        const auto* place = timeline.findMix (mix.id);
        const auto *out = timeline.find (mix.from), *in = timeline.find (mix.to);
        if (place == nullptr || out == nullptr || in == nullptr) continue;
        addLanes (mix.outLanes, mix.from, mix.id, out->deck, place->startBeat, place->endBeat);
        addLanes (mix.inLanes, mix.to, mix.id, in->deck, place->startBeat, place->endBeat);
    }

    addGestures();
    std::stable_sort (moves.begin(), moves.end(), [] (auto& a, auto& b) { return a.startBeat < b.startBeat; });
    return true;
}

void PlannedMoves::addGestures()
{
    for (auto& g : current->plan->gestures)
    {
        const auto* place = current->timeline->find (g.over);
        const auto* item = current->plan->item (g.over);
        const auto after = place != nullptr && item != nullptr ? plan::barsAfterEntry (*item, g.atBar) : std::nullopt;
        if (! after) continue;

        PlannedMove move;
        move.kind = PlannedMove::Kind::gesture;
        move.deck = place->deck;
        move.startBeat = place->startBeat + *after * 4.0;
        move.endBeat = move.startBeat + g.bars * 4.0;
        const juce::String name (g.move);
        move.label = name.substring (0, 1).toUpperCase() + name.substring (1) + ", " + lengthText (g.bars * 4.0);
        move.item = g.over;
        move.gesture = g.id;
        moves.push_back (move);
    }
}

void PlannedMoves::addLanes (const std::vector<plan::Lane>& lanes, int item, int mix, int deck, double startBeat, double endBeat)
{
    for (auto& lane : lanes)
    {
        auto param = plan::findParam (lane.param);
        if (! param) continue;
        param->scope = (std::uint8_t) deck;
        spans[item].push_back ({ startBeat, endBeat, param->index, lane.curve });

        float value = lane.curve.first;
        for (int i = 0; i < (int) lane.curve.steps.size(); ++i)
        {
            const auto& step = lane.curve.steps[(std::size_t) i];
            const float before = std::exchange (value, step.value);
            if (before == step.value) continue;

            PlannedMove move;
            move.kind = step.endBar > step.startBar ? PlannedMove::Kind::glide : PlannedMove::Kind::jump;
            move.deck = deck;
            move.startBeat = startBeat + step.startBar * 4.0;
            move.endBeat = startBeat + step.endBar * 4.0;
            move.label = wordsFor (*param, before, step.value);
            if (! move.isPoint()) move.label += ", " + lengthText (move.endBeat - move.startBeat);
            move.mix = mix;
            move.item = item;
            move.param = param;
            move.from = before;
            move.to = step.value;
            move.step = i;
            moves.push_back (move);
        }
    }
}

std::optional<float> PlannedMoves::valueAt (int item, std::uint8_t param, double setBeat) const
{
    const auto known = spans.find (item);
    if (known == spans.end()) return {};

    // The lane that began last decides, and keeps its last value after its end.
    const Span* best = nullptr;
    for (auto& s : known->second)
        if (s.param == param && s.start <= setBeat && (best == nullptr || s.start >= best->start)) best = &s;

    if (best == nullptr) return {};
    return best->curve.valueAt ((std::min (setBeat, best->end) - best->start) / 4.0, engine::infoFor (engine::ParamId { 0, param }).unit);
}

bool PlannedMoves::changesSound (int item) const
{
    const auto known = spans.find (item);
    return known != spans.end() && std::any_of (known->second.begin(), known->second.end(), [] (auto& s) { return s.param > (int) DeckParam::fader && s.param <= lastSoundParam; });
}

SoundGains PlannedMoves::soundAt (int item, double setBeat, const SoundGains& now) const
{
    auto gains = now;
    const auto take = [&] (float& gain, DeckParam p) { if (const auto v = valueAt (item, (std::uint8_t) p, setBeat)) gain = *v; };
    take (gains.low, DeckParam::low);
    take (gains.mid, DeckParam::mid);
    take (gains.high, DeckParam::high);
    for (int s = 0; s < numStems; ++s) take (gains.stems[(std::size_t) s], (DeckParam) ((int) DeckParam::drums + s));
    return gains;
}

//==============================================================================
const plan::Lane* PlannedMoves::laneOf (const PlannedMove& move) const
{
    if (current == nullptr || current->plan == nullptr || ! move.param || move.step < 0) return nullptr;
    const auto* mix = current->plan->mix (move.mix);
    const auto* item = current->plan->item (move.item);
    if (item == nullptr) return nullptr;
    const auto& lanes = mix == nullptr ? item->lanes : mix->from == move.item ? mix->outLanes : mix->inLanes;
    for (auto& lane : lanes)
        if (const auto param = plan::findParam (lane.param); param && param->index == move.param->index && move.step < (int) lane.curve.steps.size()) return &lane;
    return nullptr;
}

std::string PlannedMoves::scriptFor (const PlannedMove& move, const plan::Lane& lane) const
{
    const auto* mix = current->plan->mix (move.mix);
    const auto place = mix == nullptr ? "i" + std::to_string (move.item) + "." : "x" + std::to_string (mix->id) + (mix->from == move.item ? ".out." : ".in.");
    return place + plan::print (lane);
}

std::string PlannedMoves::moveScript (const PlannedMove& move, double beats, double nowBeat) const
{
    if (beats == 0.0 || move.startBeat < nowBeat + lockedBeats || move.startBeat + beats < nowBeat + lockedBeats) return {};

    // The start of a track moves with the mix into it.
    if (move.kind == PlannedMove::Kind::start)
    {
        const auto* mix = current != nullptr && current->plan != nullptr ? current->plan->mixInto (move.item) : nullptr;
        if (mix == nullptr) return {};
        return "x" + std::to_string (mix->id) + ".at " + (beats > 0 ? "+= " : "-= ") + juce::String (std::abs (beats) / 4.0).toStdString();
    }

    if (move.gesture != 0)
    {
        for (auto& g : current->plan->gestures)
            if (g.id == move.gesture && g.atBar * 4.0 + beats >= 0.0) return "m" + std::to_string (g.id) + ".at = " + plan::printBar (g.atBar + beats / 4.0);
        return {};
    }

    const auto* before = laneOf (move);
    if (before == nullptr) return {};
    auto lane = *before;
    auto& steps = lane.curve.steps;
    const auto i = (std::size_t) move.step;

    // It stays between the moves before and after it.
    const auto* mix = current->plan->mix (move.mix);
    const double first = i > 0 ? steps[i - 1].endBar : 0.0;
    const double last = i + 1 < steps.size() ? steps[i + 1].startBar : mix != nullptr ? mix->bars : 1.0e6;
    const double bars = std::clamp (beats / 4.0, first - steps[i].startBar, std::max (first - steps[i].startBar, last - steps[i].endBar));
    if (bars == 0.0) return {};
    steps[i].startBar += bars;
    steps[i].endBar += bars;
    return scriptFor (move, lane);
}

std::string PlannedMoves::removeScript (const PlannedMove& move, double nowBeat) const
{
    if (move.startBeat < nowBeat + lockedBeats) return {};
    if (move.gesture != 0) return "remove(m" + std::to_string (move.gesture) + ")";
    const auto* before = laneOf (move);
    if (before == nullptr) return {};
    auto lane = *before;
    lane.curve.steps.erase (lane.curve.steps.begin() + move.step);
    return scriptFor (move, lane);
}

std::string PlannedMoves::addScript (int deck, double setBeat, std::string_view move, double nowBeat) const
{
    if (current == nullptr || current->timeline == nullptr || setBeat < nowBeat + lockedBeats) return {};
    for (auto& place : current->timeline->places)
        if (! place.isLayer && place.deck == deck && place.startBeat <= setBeat && setBeat < place.endBeat)
        {
            const double bar = std::round (place.trackBeatAt (setBeat) / 4.0);
            return "perform('" + std::string (move) + "', over=i" + std::to_string (place.id) + ", at=" + plan::printBar (std::max (0.0, bar)) + ")";
        }
    return {};
}
}
