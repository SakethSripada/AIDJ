#include "PaintMarks.h"
#include "UiFixture.h"
#include "ui/controls/ParamLink.h"
#include "ui/deck/CueMenu.h"
#include "ui/shell/MainMenu.h"
#include "ui/support/TrackDrag.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::ui;
using Fixture = test::UiFixture;
using Calls = std::vector<std::string>;

TEST_CASE ("Pads press and release the button of their mode")
{
    Fixture f;
    auto& pads = f.view->deckView (0).padGrid();

    SECTION ("hot cue")
    {
        Fixture::click (pads, pads.padArea (1).getCentre());
        CHECK (f.source.takeCalls() == Calls { "press 0 hotCue 1", "release 0 hotCue 1" });
    }
    SECTION ("jump")
    {
        pads.setMode (PadGrid::Mode::jump);
        Fixture::click (pads, pads.padArea (4).getCentre());
        CHECK (f.source.takeCalls().front().starts_with ("press 0 jumpForward 4"));
    }
    SECTION ("a loop of one beat, whose number means something else to the booth")
    {
        pads.setMode (PadGrid::Mode::loop);
        Fixture::click (pads, pads.padArea (2).getCentre());
        CHECK (f.source.snapshot().decks[0].loopBeats == 1.0);
        Fixture::click (pads, pads.padArea (4).getCentre());        // another size, or the end
        Fixture::click (pads, pads.padArea (2).getCentre());
        CHECK (f.source.deck (0).loopPower == 0);
    }
    SECTION ("a longer loop becomes one beat and stays on")
    {
        pads.setMode (PadGrid::Mode::loop);
        Fixture::click (pads, pads.padArea (4).getCentre());
        CHECK (f.source.snapshot().decks[0].loopBeats == 4.0);
        Fixture::click (pads, pads.padArea (2).getCentre());
        CHECK (f.source.snapshot().decks[0].loopBeats == 1.0);
    }
    SECTION ("a sample, of which the right decks have the second half")
    {
        pads.setMode (PadGrid::Mode::sample);
        auto& others = f.view->deckView (1).padGrid();
        others.setMode (PadGrid::Mode::sample);
        f.frame();
        f.source.takeCalls();
        Fixture::click (pads, pads.padArea (1).getCentre());
        Fixture::click (others, others.padArea (1).getCentre());
        CHECK (f.source.takeCalls() == Calls { "pressSample 1", "releaseSample 1", "pressSample 9", "releaseSample 9" });
    }
}

TEST_CASE ("Cues can be placed at the parts of a track, and brought into order")
{
    Fixture f (DemoSource::Scene::byHand);
    auto track = *f.source.deck (0).track;
    REQUIRE (track.analysis != nullptr);
    REQUIRE (track.analysis->sections.size() > 2);
    const auto hotCues = [&] { std::vector<double> at (8, -1.0); for (auto& c : f.source.deck (0).track->cues) if (c.slot >= 0) at[(std::size_t) c.slot] = c.seconds; return at; };

    track.cues.clear();
    f.source.updateTrack (track);
    ui::placeCues (f.source, 0);
    const auto placed = hotCues();
    const auto count = std::count_if (placed.begin(), placed.end(), [] (double at) { return at >= 0.0; });
    CHECK (count == std::min<std::ptrdiff_t> (8, (std::ptrdiff_t) track.analysis->sections.size()));
    CHECK (std::is_sorted (placed.begin(), placed.begin() + count));
    ui::placeCues (f.source, 0);
    CHECK (hotCues() == placed);                // all of them have one now

    // Somebody's own cues keep their pads until they are sorted.
    track.cues = { { 0, 90.0, 0, "Late" }, { 3, 10.0, 0, "Early" } };
    f.source.updateTrack (track);
    ui::sortCues (f.source, 0);
    CHECK (hotCues()[0] == 10.0);
    CHECK (hotCues()[3] == 90.0);
}

TEST_CASE ("Every menu opens, and says the key of what has one")
{
    Fixture f;
    for (auto& name : ui::menuNames())
    {
        INFO (name);
        CHECK (f.view->menu (name).getNumItems() > 2);
    }

    // The keys that menus name have to be there.
    juce::StringArray keys;
    for (auto& name : ui::menuNames())
    {
        const auto menu = f.view->menu (name);
        for (juce::PopupMenu::MenuItemIterator item (menu, true); item.next();)
            if (item.getItem().shortcutKeyDescription.isNotEmpty()) keys.add (item.getItem().shortcutKeyDescription);
    }
    CHECK (keys.size() > 15);

    const auto choose = [&] (const juce::String& menu, const juce::String& text)
    {
        const auto items = f.view->menu (menu);
        for (juce::PopupMenu::MenuItemIterator item (items, true); item.next();)
            if (item.getItem().text == text && item.getItem().action) { item.getItem().action(); return true; }
        return false;
    };
    CHECK (choose ("File", "Settings..."));
    CHECK (f.acts == 1);
    f.source.takeCalls();
    CHECK (choose ("File", "Export What Was Played..."));
    CHECK (f.source.takeCalls() == Calls { "exportHistory" });
    CHECK (choose ("View", "4 Decks"));
    CHECK (f.view->hasFourDecks());
    CHECK (choose ("View", "Pads: Samples"));
    CHECK (f.view->deckView (2).padGrid().getMode() == PadGrid::Mode::sample);
}

TEST_CASE ("A hand on a knob holds it, and a right click gives it back")
{
    Fixture f;
    auto* knob = Fixture::find<ValueControl> (f.view->mixer(), [] (auto& c) { return c.getTitle().startsWithIgnoreCase ("Low"); });
    REQUIRE (knob != nullptr);
    CHECK (knob->getHolder() != Holder::hand);

    Fixture::drag (*knob, { 12, 12 }, { 12, 40 });
    f.frame();
    CHECK (knob->getHolder() == Holder::hand);

    Fixture::click (*knob, { 12, 12 }, juce::ModifierKeys::rightButtonModifier);
    f.frame();
    CHECK (knob->getHolder() != Holder::hand);
}

TEST_CASE ("Escape puts a control back to where it was")
{
    Fixture f;
    auto* knob = Fixture::find<ValueControl> (f.view->mixer(), [] (auto& c) { return c.getTitle().startsWithIgnoreCase ("High"); });
    REQUIRE (knob != nullptr);
    const double before = knob->getValue();
    Fixture::drag (*knob, { 12, 12 }, { 12, 60 }, juce::ModifierKeys::leftButtonModifier, false);
    CHECK (knob->getValue() != before);
    f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
    CHECK (knob->getValue() == Catch::Approx (before));
}

TEST_CASE ("The table sorts, selects and loads")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& table = f.view->library().table();
    REQUIRE (table.items().size() == 214);
    for (std::size_t i = 1; i < table.items().size(); ++i) CHECK (juce::String (table.items()[i - 1].track->title).compareIgnoreCase (table.items()[i].track->title) <= 0);

    SECTION ("arrows move the selection and Shift extends it")
    {
        table.selectRow (2);
        f.keyDown (juce::KeyPress (juce::KeyPress::downKey));
        CHECK (table.selectedRows() == std::vector<int> { 3 });
        table.moveSelection (2, true);
        CHECK (table.selectedRows() == std::vector<int> { 3, 4, 5 });
        table.moveSelection (-1, true);
        CHECK (table.selectedRows() == std::vector<int> { 3, 4 });
    }
    SECTION ("a double click loads the free deck")
    {
        const auto id = table.items()[1].track->id;
        table.mouseDoubleClick (Fixture::event (table, table.rowArea (1).getCentre(), table.rowArea (1).getCentre(), juce::ModifierKeys::leftButtonModifier, 2));
        CHECK (f.source.takeCalls() == Calls { "load 1 " + std::to_string (id) });
    }
    SECTION ("a click on a header sorts, and a second one turns it around")
    {
        const auto at = table.columns().placeOf (ColumnId::bpm);
        REQUIRE (at);
        const juce::Point<int> header { at->left + at->width / 2, size::tableRow / 2 };
        Fixture::click (table, header);
        const auto low = table.items().front().track->analysis->grid.bpm();
        Fixture::click (table, header);
        CHECK (table.items().front().track->analysis->grid.bpm() > low);
    }
    SECTION ("the last rows can be reached")
    {
        table.selectRow (0);
        table.moveSelection (10000, false);
        f.frame();
        CHECK (table.selectedRows() == std::vector<int> { 213 });
        CHECK (table.getLocalBounds().contains (table.rowArea (213)));
    }
}

TEST_CASE ("Cells can be written over, and nonsense changes nothing")
{
    Track t;
    t.title = "Salt";
    t.year = 2011;
    CHECK (withCellText (t, ColumnId::title, " Pepper ").title == "Pepper");
    CHECK (withCellText (t, ColumnId::title, "  ").title == "Salt");
    CHECK (cellText (withCellText (t, ColumnId::artist, "Mara"), ColumnId::artist) == "Mara");
}

TEST_CASE ("Columns share the width and never leave a gap")
{
    ColumnLayout layout;
    for (const int width : { 500, 940, 1700 })
    {
        layout.setWidth (width);
        int at = layout.places().front().left;
        for (auto& p : layout.places()) { CHECK (p.left == at); CHECK (p.width > 0); at += p.width; }
        if (width >= 940) CHECK (std::abs (at - width) <= 1);
    }
}

TEST_CASE ("What is asked of the set becomes a change of its plan")
{
    Fixture f;
    auto& library = f.view->library();

    SECTION ("play next")
    {
        library.onAddToSet ({ 7, 9 }, true);
        const auto calls = f.source.takeCalls();
        REQUIRE_FALSE (calls.empty());
        CHECK (calls.front().find ("a0 = add(t7, after=i") != std::string::npos);
        CHECK (calls.front().find ("a1 = add(t9, after=a0)") != std::string::npos);
    }
    SECTION ("at the end")
    {
        library.onAddToSet ({ 7 }, false);
        CHECK (f.source.takeCalls().front().find ("a0 = add(t7)") != std::string::npos);
    }
}

TEST_CASE ("Take Over is one click, and so is giving back")
{
    Fixture f;
    Fixture::click (*Fixture::named<juce::Button> (f.view->bar(), "Take Over"));
    f.view->bar().agent().hand();
    CHECK_FALSE (f.source.takeCalls().empty());
}

TEST_CASE ("Waves can be dragged to nudge a deck that plays")
{
    Fixture f (DemoSource::Scene::byHand);
    Fixture::drag (f.view->waves(), { 700, 40 }, { 710, 40 });
    const auto calls = f.source.takeCalls();
    CHECK (std::any_of (calls.begin(), calls.end(), [] (auto& c) { return c.starts_with ("nudge 0") || c.starts_with ("scratch 0"); }));
}

TEST_CASE ("A still window paints nothing")
{
    Fixture f (DemoSource::Scene::empty);
    for (int i = 0; i < 5; ++i) f.frame();
    test::PaintMarks marks (*f.view);
    f.frame (1.0 / 60.0);
    for (auto& r : marks.take()) FAIL_CHECK (r.toString());
}
