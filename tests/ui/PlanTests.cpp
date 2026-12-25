#include "UiFixture.h"
#include "plan/Notation.h"
#include "ui/agent/AgentLine.h"
#include "ui/agent/AgentStatus.h"
#include "ui/agent/PanelRows.h"
#include "ui/support/Format.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::ui;
using Fixture = test::UiFixture;

namespace
{
struct Planned
{
    explicit Planned (DemoSource::Scene scene) : source (scene)
    {
        source.setRunning (false);
        source.advance (1.0);
        moves.update (source.state(), [this] (TrackId id) { return source.track (id); });
    }
    AgentLine line() const      { return agentLine (moves, source.snapshot(), 0); }

    DemoSource source;
    PlannedMoves moves;
};
}

TEST_CASE ("Moves of the plan stand in the order in which they happen")
{
    Planned p (DemoSource::Scene::beforeMix);
    auto& all = p.moves.all();
    REQUIRE (all.size() > 5);
    CHECK (std::is_sorted (all.begin(), all.end(), [] (auto& a, auto& b) { return a.startBeat < b.startBeat; }));
    for (auto& m : all) { CHECK (m.label.isNotEmpty()); CHECK (m.endBeat >= m.startBeat); }
    CHECK_FALSE (p.moves.update (p.source.state(), [&] (TrackId id) { return p.source.track (id); }));
}

TEST_CASE ("The bass is gone from the picture where the plan has taken it out")
{
    Planned p (DemoSource::Scene::beforeMix);
    const auto bassOut = std::find_if (p.moves.all().begin(), p.moves.all().end(), [] (auto& m) { return m.label.startsWith ("Bass out"); });
    REQUIRE (bassOut != p.moves.all().end());
    CHECK (p.moves.changesSound (bassOut->item));
    CHECK (p.moves.soundAt (bassOut->item, bassOut->startBeat - 0.1, {}).low == Catch::Approx (1.0f));
    CHECK (p.moves.soundAt (bassOut->item, bassOut->endBeat, {}).low < 0.05f);
}

TEST_CASE ("Scratches and builds stand in the waves, and can be put there, moved and taken out")
{
    Planned p (DemoSource::Scene::beforeMix);
    const double now = p.source.snapshot().beat;
    const auto places = p.source.state()->timeline->places;
    const auto playing = std::find_if (places.begin(), places.end(), [now] (auto& s) { return s.startBeat <= now && now < s.endBeat; });
    REQUIRE (playing != places.end());
    const auto& first = *playing;
    const double bar = std::ceil ((first.trackBeatAt (now) + 12) / 4);
    const double beat = now + bar * 4 - first.trackBeatAt (now);

    const auto script = p.moves.addScript (first.deck, beat + 1, "scratch", now);
    CHECK (script == "perform('scratch', over=i" + std::to_string (first.id) + ", at=" + plan::printBar (bar) + ")");
    CHECK (p.moves.addScript (first.deck, now + 1, "scratch", now).empty());

    auto state = std::make_shared<session::State> (*p.source.state());
    auto plan = std::make_shared<plan::SetPlan> (*state->plan);
    plan::Gesture g;
    g.id = 900; g.over = first.id; g.atBar = bar; g.move = "scratch"; g.bars = 1;
    plan->gestures.push_back (g);
    state->plan = plan;
    REQUIRE (p.moves.update (state, [&] (TrackId id) { return p.source.track (id); }));

    const auto& all = p.moves.all();
    const auto found = std::find_if (all.begin(), all.end(), [] (auto& m) { return m.gesture == 900; });
    REQUIRE (found != all.end());
    CHECK (found->label == "Scratch, 1 bar");
    CHECK (found->startBeat == Catch::Approx (beat).margin (0.01));
    CHECK (p.moves.moveScript (*found, 4, now) == "m900.at = " + plan::printBar (bar + 1));
    CHECK (p.moves.removeScript (*found, now) == "remove(m900)");

    // The jumps a move is made of aren't listed beside it. Others are.
    const auto skips = [&] (double from)
    {
        auto timeline = std::make_shared<std::decay_t<decltype (*state->timeline)>> (*state->timeline);
        for (auto& place : timeline->places)
        {
            if (place.id != first.id) continue;
            const double track = place.trackBeatAt (from);
            const auto after = std::find_if (place.path.begin(), place.path.end(), [from] (auto& point) { return point.setBeat > from; });
            place.path.insert (after, { { from, track }, { from, track + 4 }, { from + 0.5, track + 4.5 }, { from + 0.5, track + 0.5 } });
        }
        auto jumping = std::make_shared<session::State> (*state);
        jumping->timeline = timeline;
        p.moves.update (jumping, [&] (TrackId id) { return p.source.track (id); });
        return std::count_if (all.begin(), all.end(), [from] (auto& m)
        {
            return (m.kind == PlannedMove::Kind::skip || m.kind == PlannedMove::Kind::loop) && m.startBeat > from - 0.01 && m.startBeat < from + 1;
        });
    };
    CHECK (skips (beat + 1) == 0);
    CHECK (skips (beat - 3) == 2);
}

TEST_CASE ("The top bar says who plays")
{
    using Who = AgentLine::Who;
    CHECK (Planned (DemoSource::Scene::beforeMix).line().who == Who::agent);
    CHECK (Planned (DemoSource::Scene::beforeMix).line().text.contains ("Deck 2"));
    CHECK (Planned (DemoSource::Scene::takenOver).line().who == Who::person);
    CHECK (Planned (DemoSource::Scene::autopilot).line().who == Who::autopilot);
    CHECK (Planned (DemoSource::Scene::empty).line().who == Who::nobody);
}

TEST_CASE ("A set that hasn't begun can be started, paused and ended")
{
    DemoSource source (DemoSource::Scene::beforeMix);
    source.setRunning (false);
    source.endSet();
    PlannedMoves moves;
    AgentStatus status (source, moves);
    status.setSize (AgentStatus::idealWidth, 24);
    double now = 0;
    const auto look = [&]
    {
        source.advance (1.0);
        moves.update (source.state(), [&] (TrackId id) { return source.track (id); });
        status.frame (now += 2.0);
    };

    look();
    CHECK (agentLine (moves, source.snapshot(), 0).text.startsWith ("The set is ready: "));
    CHECK (nextRows (moves, source.snapshot()).front().title == "Ready to start");
    (void) source.takeCalls();
    Fixture::click (*Fixture::named<juce::Button> (status, "Start Set"));
    CHECK (source.takeCalls() == std::vector<std::string> { "startSet" });

    look();
    CHECK (Fixture::named<juce::Button> (status, "Take Over")->isVisible());
    source.pauseSet (true);
    look();
    (void) source.takeCalls();
    Fixture::click (*Fixture::named<juce::Button> (status, "Resume"));
    CHECK (source.takeCalls() == std::vector<std::string> { "resumeSet" });
}

TEST_CASE ("What an agent says is read at once, and stays in the log")
{
    session::State state;
    state.agents.push_back ({ 1, "Nova", "", session::Permission::perform });
    state.sayings.push_back ({ 0, 100000, session::LogEntry::Kind::said, "Nova", "The next one is for the back row" });
    PlannedMoves moves;
    moves.update (std::make_shared<const session::State> (state), [] (TrackId) { return TrackRef(); });
    CHECK (agentLine (moves, {}, 101000).text == "The next one is for the back row");
    CHECK (agentLine (moves, {}, 200000).text != "The next one is for the back row");
    const auto rows = logRows (&state, 200000);
    REQUIRE (rows.size() == 1);
    CHECK (rows.front().detail == "Nova");
}

TEST_CASE ("Next begins with now and explains each mix once")
{
    Planned p (DemoSource::Scene::beforeMix);
    const auto rows = nextRows (p.moves, p.source.snapshot());
    REQUIRE (rows.size() > 3);
    CHECK (rows.front().lead == "Now");
    for (std::size_t i = 2; i < rows.size(); ++i) CHECK (rows[i].beat >= rows[i - 1].beat);
    std::map<int, int> reasons;
    for (auto& r : rows) if (r.mix != 0 && r.lead != "Now" && r.detail.isNotEmpty()) CHECK (++reasons[r.mix] == 1);
}

TEST_CASE ("Numbers are written as DJs read them")
{
    CHECK (barText (0.0) == "1.1");
    CHECK (barText (66.0) == "17.3");
    CHECK (timeText (245.4) == "4:05");
    CHECK (bpmText (0.0) == "--");
    CHECK (percentText (1.008) == "+0.8%");
    CHECK (beatsText (-1) == "1/2 beat");
    CHECK (beatsText (0) == "1 beat");
    CHECK (beatsText (2) == "4 beats");
}

TEST_CASE ("All digits are equally wide, so that numbers don't tremble")
{
    for (const auto style : { TextStyle::clock, TextStyle::body, TextStyle::label, TextStyle::small })
        for (char c = '0'; c <= '9'; ++c)
            CHECK (textWidth (juce::String::repeatedString (juce::String::charToString (c), 8), style) == Catch::Approx (textWidth ("00000000", style)).margin (0.01));
}

TEST_CASE ("The picture of a wave doesn't shimmer while it moves")
{
    analysis::Waveform wave;
    wave.seconds = 10.0;
    wave.levels.emplace_back ((std::size_t) (10 * analysis::Waveform::columnsPerSecond));
    for (std::size_t i = 0; i < wave.levels[0].size(); ++i) wave.levels[0][i].low = (std::uint8_t) (i * 37 % 251);

    const double pixel = 4.0 / analysis::Waveform::columnsPerSecond;
    BandColumns a, b;
    a.clear (200);
    b.clear (200);
    a.add (wave, 0, 200, 2.001, pixel, {});
    b.add (wave, 0, 200, 2.001 + 10 * pixel, pixel, {});
    for (std::size_t i = 0; i < 180; ++i) CHECK (a.low[i + 10] == b.low[i]);
}
