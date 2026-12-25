#include "UiFixture.h"
#include "bench/Painter.h"
#include "ui/deck/CueMenu.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::ui;
using Catch::Approx;
using Fixture = test::UiFixture;

namespace
{
/** Where cues, loops and moves are is known once they were painted. */
void paint (Fixture& f)     { f.frame(); test::Painter (*f.view, 1.0f).paint(); }

juce::Point<int> besides (juce::Point<int> p, int by)   { return p.translated (by, 0); }

std::string lastEdit (Fixture& f)
{
    std::string found;
    for (auto& c : f.source.takeCalls()) if (c.starts_with ("edit ")) found = c.substr (5);
    return found;
}
}

TEST_CASE ("The end of a loop is dragged to a beat, and Escape brings the old one back")
{
    Fixture f (DemoSource::Scene::looping);
    paint (f);
    auto& waves = f.view->waves();
    int deck = 0;
    while (deck < 4 && f.source.snapshot().decks[(std::size_t) deck].loopBeats <= 0.0) ++deck;
    REQUIRE (deck < 4);
    const auto before = f.source.snapshot().decks[(std::size_t) deck];
    const auto bar = waves.loopBarOf (deck);
    REQUIRE_FALSE (bar.isEmpty());
    const juce::Point<int> end (bar.getRight() - 1, bar.getCentreY());
    const int beat = bar.getWidth() / juce::roundToInt (before.loopBeats);

    SECTION ("dragged")
    {
        Fixture::drag (waves, end, besides (end, 2 * beat + 3));
        CHECK (f.source.snapshot().decks[(std::size_t) deck].loopBeats == Approx (before.loopBeats + 2.0));
        CHECK (f.source.snapshot().decks[(std::size_t) deck].loopStart == Approx (before.loopStart));
    }
    SECTION ("the bar moves it as a whole")
    {
        Fixture::drag (waves, bar.getCentre(), besides (bar.getCentre(), -beat));
        CHECK (f.source.snapshot().decks[(std::size_t) deck].loopBeats == Approx (before.loopBeats));
        CHECK (f.source.snapshot().decks[(std::size_t) deck].loopStart == Approx (before.loopStart - 1.0));
    }
    SECTION ("Escape")
    {
        Fixture::drag (waves, end, besides (end, 3 * beat), juce::ModifierKeys::leftButtonModifier, false);
        CHECK (f.source.snapshot().decks[(std::size_t) deck].loopBeats != before.loopBeats);
        f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
        CHECK (f.source.snapshot().decks[(std::size_t) deck].loopBeats == Approx (before.loopBeats));
    }
}

TEST_CASE ("A cue is dragged by its flag to a beat, and a click jumps to it")
{
    Fixture f (DemoSource::Scene::byHand);
    const auto track = f.source.deck (0).track;
    REQUIRE (cueIn (track, 1) != nullptr);
    f.source.seek (0, cueIn (track, 1)->seconds - 1.0);
    paint (f);
    auto& waves = f.view->waves();
    const auto flag = waves.flagOf (0, 1);
    REQUIRE_FALSE (flag.isEmpty());
    const double before = cueIn (track, 1)->seconds;
    f.source.takeCalls();

    SECTION ("dragged")
    {
        Fixture::drag (waves, flag.getCentre(), besides (flag.getCentre(), 90));
        const double after = cueIn (f.source.deck (0).track, 1)->seconds;
        CHECK (after > before);
        const double beat = track->analysis->grid.beatAt (after);
        CHECK (beat == Approx (std::round (beat)).margin (1.0e-6));
    }
    SECTION ("clicked")
    {
        Fixture::click (waves, flag.getCentre());
        const auto calls = f.source.takeCalls();
        CHECK (std::find (calls.begin(), calls.end(), "press 0 hotCue 1") != calls.end());
        CHECK (cueIn (f.source.deck (0).track, 1)->seconds == before);
    }
    SECTION ("Escape leaves it")
    {
        Fixture::drag (waves, flag.getCentre(), besides (flag.getCentre(), 90), juce::ModifierKeys::leftButtonModifier, false);
        f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
        waves.mouseUp (Fixture::event (waves, besides (flag.getCentre(), 90), flag.getCentre()));
        CHECK (cueIn (f.source.deck (0).track, 1)->seconds == before);
    }
}

TEST_CASE ("What is planned can be moved and taken out in the waves")
{
    Fixture f;
    auto& waves = f.view->waves();
    waves.zoomBy (0.1);
    paint (f);

    PlannedMoves moves;
    moves.update (f.source.state(), [&] (TrackId id) { return f.source.track (id); });
    const double now = f.source.snapshot().beat;
    std::optional<PlannedMove> move;
    for (auto& m : moves.all()) if (! move && m.param && ! moves.moveScript (m, 4.0, now).empty() && ! waves.areaOf (m).isEmpty()) move = m;
    REQUIRE (move);
    const auto at = waves.areaOf (*move).withWidth (6).getCentre();

    SECTION ("Delete takes out what was clicked")
    {
        Fixture::click (waves, at);
        REQUIRE (waves.chosenMove());
        f.source.takeCalls();
        f.keyDown (juce::KeyPress (juce::KeyPress::deleteKey));
        const auto script = lastEdit (f);
        CHECK (script == moves.removeScript (*move, now));
        CHECK (script.starts_with ("x"));
        CHECK_FALSE (waves.chosenMove());
    }
    SECTION ("a drag moves it")
    {
        Fixture::drag (waves, at, besides (at, 60));
        CHECK (lastEdit (f).starts_with ("x"));
    }
    SECTION ("Escape leaves the plan alone")
    {
        Fixture::drag (waves, at, besides (at, 60), juce::ModifierKeys::leftButtonModifier, false);
        f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
        CHECK (lastEdit (f).empty());
    }
}

TEST_CASE ("What begins within two bars can't be changed any more")
{
    Fixture f;
    PlannedMoves moves;
    moves.update (f.source.state(), [&] (TrackId id) { return f.source.track (id); });
    REQUIRE_FALSE (moves.all().empty());
    for (auto& m : moves.all())
    {
        CHECK (moves.moveScript (m, 4.0, m.startBeat - 4.0).empty());
        CHECK (moves.removeScript (m, m.startBeat).empty());
    }
}

TEST_CASE ("The beat grid is edited on the deck")
{
    Fixture f (DemoSource::Scene::byHand);
    const auto before = f.source.deck (0).track->analysis->grid;
    f.keyDown (juce::KeyPress ('g'));
    f.keyUp (juce::KeyPress ('g'));
    auto& panel = f.view->deckView (0).gridPanel();
    REQUIRE (panel.isOpen());
    CHECK (panel.isVisible());
    const auto press = [&] (const char* name) { Fixture::click (*Fixture::named<PressButton> (panel, name)); };
    const auto saved = [&] { return f.source.deck (0).track->analysis->grid; };

    SECTION ("lines move at once, and are saved with Enter")
    {
        press ("Lines 10 ms later");
        CHECK (panel.edit()->grid().secondsAt (0.0) == Approx (before.secondsAt (0.0) + 0.010));
        CHECK (saved() == before);
        f.keyDown (juce::KeyPress (juce::KeyPress::returnKey));
        CHECK_FALSE (panel.isOpen());
        CHECK_FALSE (panel.isVisible());
        CHECK (saved().secondsAt (0.0) == Approx (before.secondsAt (0.0) + 0.010));
        CHECK (f.source.deck (0).track->gridIsLocked);
    }
    SECTION ("Escape leaves it as it was")
    {
        press ("Double the tempo");
        CHECK (panel.edit()->grid().bpm() == Approx (before.bpm() * 2.0));
        f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
        CHECK_FALSE (panel.isOpen());
        CHECK (saved() == before);
    }
    SECTION ("a drag in the waves moves the lines and not the track, and is one step to undo")
    {
        f.source.takeCalls();
        Fixture::drag (f.view->waves(), { 700, 40 }, { 720, 40 });
        CHECK (panel.edit()->grid().secondsAt (0.0) > before.secondsAt (0.0));
        CHECK (f.source.takeCalls().empty());
        f.frame();
        press ("Undo the last step");
        CHECK (panel.edit()->grid() == before);
    }
    SECTION ("it closes when another track comes onto the deck")
    {
        f.source.load (0, 30, true);
        f.frame();
        CHECK_FALSE (panel.isOpen());
    }
}

TEST_CASE ("Taps find the tempo and the beat")
{
    GridEdit edit (BeatGrid::steady (0.3, 100.0));
    // Somebody taps along with 128 BPM from 4 seconds on, a few milliseconds off each time.
    constexpr double off[] { 0.004, -0.006, 0.003, 0.0, -0.004, 0.005, -0.002, 0.002 };
    for (int i = 0; i < 8; ++i) edit.tap (100.0 + i * 60.0 / 128.0 + off[i], 4.0 + i * 60.0 / 128.0 + off[i], 1.0);
    CHECK (edit.grid().bpm() == Approx (128.0).margin (0.6));
    const double beat = edit.grid().beatAt (4.0 + 7 * 60.0 / 128.0);
    CHECK (std::abs (beat - std::round (beat)) < 0.03);
}

TEST_CASE ("Beat here and bar here")
{
    GridEdit edit (BeatGrid::steady (0.5, 120.0));
    edit.beatHere (10.1);
    CHECK (edit.grid().beatAt (10.1) == Approx (std::round (edit.grid().beatAt (10.1))).margin (1.0e-6));
    CHECK (edit.grid().bpm() == Approx (120.0));
    edit.downbeatHere (10.6);
    const double bar = edit.grid().beatAt (10.6) / 4.0;
    CHECK (bar == Approx (std::round (bar)).margin (1.0e-6));
}
