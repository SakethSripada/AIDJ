#include "DemoSet.h"
#include <juce_core/juce_core.h>

namespace spritz::ui::demo
{
namespace
{
using Step = plan::Curve::Step;
using Shape = plan::Curve::Shape;

plan::Lane lane (const char* param, float first, std::vector<Step> steps)       { return { param, { first, std::move (steps) }, true }; }
Step jump (double bar, float value)                                             { return { bar, bar, value, Shape::jump }; }
Step glide (double from, double to, float value)                                { return { from, to, value, Shape::glide }; }

plan::Mix mix (int id, int from, int to, double atBar, double inBar, double bars, double switchBar, const char* style)
{
    plan::Mix m;
    m.id = id;
    m.from = from;
    m.to = to;
    m.atBar = atBar;
    m.inBar = inBar;
    m.bars = bars;
    m.switchBar = switchBar;
    m.style = style;
    return m;
}

plan::Mix bassSwap (int id, int from, int to, double atBar, double inBar)
{
    auto m = mix (id, from, to, atBar, inBar, 16, 8, "bass swap");
    m.outLanes = { lane ("low", 1.0f, { glide (6, 8, 0.0f) }), lane ("high", 1.0f, { glide (8, 14, 0.35f) }), lane ("echo", 0.0f, { glide (13, 15, 0.45f) }), lane ("fader", 1.0f, { glide (12, 16, 0.0f) }) };
    m.inLanes = { lane ("fader", 0.0f, { glide (0, 2, 1.0f) }), lane ("low", 0.0f, { glide (6, 8, 1.0f) }) };
    m.author = "Claude";
    m.why = "Both in 8A, and the outro has no vocal";
    return m;
}

plan::Mix vocalOver (int id, int from, int to, double atBar, double inBar)
{
    auto m = mix (id, from, to, atBar, inBar, 32, 16, "vocal over instrumental");
    m.outLanes = { lane ("drums", 1.0f, { jump (16, 0.0f) }), lane ("bass", 1.0f, { jump (8, 0.0f) }), lane ("vocals", 1.0f, { glide (28, 32, 0.0f) }), lane ("reverb", 0.0f, { glide (24, 30, 0.4f) }) };
    m.inLanes = { lane ("fader", 0.0f, { glide (0, 8, 1.0f) }), lane ("low", 0.0f, { jump (8, 1.0f) }) };
    m.author = "Claude";
    m.why = "Its hook sits well over the second drop";
    return m;
}

void place (plan::Timeline& t, int item, TrackId track, int deck, double startBar, double bars, double inBar, bool isLayer = false)
{
    plan::Timeline::Place p { item, track, deck, isLayer, startBar * 4.0, (startBar + bars) * 4.0, 0, 0, {} };
    const double framesPerBeat = 44100.0 * 60.0 / bpm;
    p.start = (Frame) (p.startBeat * framesPerBeat);
    p.end = (Frame) (p.endBeat * framesPerBeat);
    p.path = { { p.startBeat, inBar * 4.0 }, { p.endBeat, (inBar + bars) * 4.0 } };
    t.places.push_back (std::move (p));
}

void placeMix (plan::Timeline& t, int id, double startBar, double switchBar, double bars)
{
    const double framesPerBeat = 44100.0 * 60.0 / bpm;
    const auto frame = [&] (double bar) { return (Frame) (bar * 4.0 * framesPerBeat); };
    t.mixes.push_back ({ id, startBar * 4.0, (startBar + switchBar) * 4.0, (startBar + bars) * 4.0, frame (startBar), frame (startBar + switchBar), frame (startBar + bars) });
}
}

std::shared_ptr<session::State> makeSet (const std::vector<std::shared_ptr<Track>>& tracks, bool usesFourDecks)
{
    auto state = std::make_shared<session::State>();
    auto plan = std::make_shared<plan::SetPlan>();
    auto timeline = std::make_shared<plan::Timeline>();
    const auto item = [&] (int id, std::size_t track, double inBar, bool isAutomatic, const char* why)
    {
        plan::Item i;
        i.id = id;
        i.track = tracks[track]->id;
        i.inBar = inBar;
        i.isAutomatic = isAutomatic;
        i.author = isAutomatic ? "autopilot" : "Claude";
        i.why = why;
        plan->items.push_back (i);
        return i.track;
    };

    plan->startBpm = bpm;
    plan->goal = "Warm house, builds until midnight";
    place (*timeline, 1, item (1, 4, 0, false, "Opens calm, with a long intro"), 1, 0, 112, 0);
    place (*timeline, 2, item (2, 0, 0, false, "Same key, one step more energy"), 0, 96, 128, 0);
    place (*timeline, 3, item (3, 5, 0, false, "Both in 8A, energy 7"), 1, 208, 136, 0);
    place (*timeline, 4, item (4, 12, 16, false, "The vocal answers the last one"), usesFourDecks ? 2 : 0, 312, 112, 16);
    place (*timeline, 5, item (5, 21, 0, true, "Fits best of what hasn't been played"), 1, 408, 144, 0);

    plan->mixes = { bassSwap (11, 1, 2, 96, 0), bassSwap (12, 2, 3, 112, 0), vocalOver (13, 3, 4, 104, 16), bassSwap (14, 4, 5, 112, 0) };
    plan->mixes.back().author = "autopilot";
    placeMix (*timeline, 11, 96, 8, 16);
    placeMix (*timeline, 12, 208, 8, 16);
    placeMix (*timeline, 13, 312, 16, 32);
    placeMix (*timeline, 14, 408, 8, 16);

    if (usesFourDecks)
    {
        plan::Layer layer;
        layer.id = 21;
        layer.over = 2;
        layer.track = tracks[7]->id;
        layer.stems = maskOf (Stem::vocals);
        layer.author = "Claude";
        layer.why = "Its hook over the bare drop";
        plan->layers.push_back (layer);
        place (*timeline, 21, layer.track, 2, 200, 16, 16, true);
    }

    const TempoMap::Point point { 0, bpm, false };
    if (auto map = TempoMap::make (std::span (&point, 1), 44100.0)) timeline->tempo = *map;
    timeline->endBeat = 552 * 4.0;
    timeline->end = (Frame) (timeline->endBeat * 44100.0 * 60.0 / bpm);

    state->revision = 41;
    state->mode = session::Mode::playing;
    state->plan = std::move (plan);
    state->timeline = std::move (timeline);
    state->goal = "Warm house, builds until midnight";
    state->agents.push_back ({ 1, "Claude", "Claude Code", session::Permission::perform, false, true, "Listening to the mix into Afterimage", 0 });

    const auto now = juce::Time::currentTimeMillis();
    const auto revision = [&] (int number, const char* author, const char* label, const char* why, int minutesAgo, int undoes = 0)
    { state->history.push_back ({ number, author, label, why, {}, now - minutesAgo * 60000, undoes }); };
    revision (35, "Claude", "Plan the first four tracks", "Start calm, one key for the first half hour", 22);
    revision (36, "Claude", "Swap the bass at the phrase, not before", "The low ends overlapped for 2 bars", 19);
    revision (37, "you", "Remove Red Eye", "", 14);
    revision (38, "Claude", "Put Afterimage in its place", "Both in 8A, energy 7", 13);
    revision (39, "Claude", "Echo out of Glass Harbor", "Covers the gap after the vocal", 9);
    revision (40, "autopilot", "Add a track to the end", "Less than 10 minutes were planned", 6);
    revision (41, "Claude", "Let the hook of Northbound start earlier", "It answers the last line", 2);

    critic::Report report;
    report.mix = 12;
    report.score = 91;
    critic::Finding clash;
    clash.id = "key clash";
    clash.text = "keys agree, 8A and 8A";
    report.findings.push_back (clash);
    state->reports.emplace (12, report);
    return state;
}
}
