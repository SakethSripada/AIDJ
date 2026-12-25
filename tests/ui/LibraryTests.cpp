#include "UiFixture.h"
#include "library/Filter.h"
#include "ui/library/FilterMenu.h"
#include "ui/library/TrackInfo.h"
#include "ui/support/TrackDrag.h"
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::ui;
using Fixture = test::UiFixture;

namespace
{
library::Crate crateWithTracks (Fixture& f, int atLeast = 4)
{
    for (auto& c : f.source.crates()) if (c.kind == library::Crate::Kind::crate && c.trackCount >= atLeast) return c;
    return {};
}

std::vector<TrackId> shown (Fixture& f)
{
    std::vector<TrackId> ids;
    for (auto& m : f.view->library().table().items()) ids.push_back (m.track->id);
    return ids;
}

void type (Fixture& f, const char* text)
{
    f.view->library().searchField().setText (text, false);
    f.view->library().searchField().onTextChange();
}

juce::DragAndDropTarget::SourceDetails dragged (juce::Component& from, const juce::var& what, juce::Point<int> at)     { return { what, &from, at }; }
}

TEST_CASE ("Filters are conditions in the search, one of a kind, and choosing one again takes it out")
{
    CHECK (withCondition ("", "energy=7..10") == "energy=7..10");
    CHECK (withCondition ("deep energy=1..3", "energy=7..10") == "deep energy=7..10");
    CHECK (withCondition ("deep energy=7..10", "energy=7..10") == "deep");
    CHECK (withCondition ("energy", "energy=1..3") == "energy energy=1..3");             // the word isn't a condition
    CHECK (withCondition ("bpm~126 genre=\"Deep House\"", "genre=\"Techno\"") == "bpm~126 genre=\"Techno\"");
    CHECK (hasCondition ("a genre=\"Deep House\"", "genre=\"Deep House\""));

    Fixture f (DemoSource::Scene::byHand);
    auto& library = f.view->library();
    const auto all = shown (f).size();
    const auto menu = library.filters();
    int numChecked = 0;
    for (juce::PopupMenu::MenuItemIterator i (menu, true); i.next();)
    {
        const auto& item = i.getItem();
        if (item.subMenu != nullptr || ! item.action || ! item.isEnabled) continue;
        item.action();
        INFO (item.text);
        const auto text = library.searchField().getText().toStdString();
        if (text.empty()) continue;
        ++numChecked;
        CHECK (library::parseFilter (text).notices.empty());
        library.setSearch ({});
    }
    CHECK (numChecked > 25);
    CHECK (shown (f).size() == all);
}

TEST_CASE ("The search filters with every letter, and clearing it leads back to the place before")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& library = f.view->library();
    auto& table = library.table();
    table.selectRow (120);
    const auto place = table.memory();
    REQUIRE (place.scroll > 0.0);

    type (f, "night");
    const auto few = shown (f);
    CHECK (few.size() < 100);
    REQUIRE_FALSE (few.empty());
    type (f, "night f");
    CHECK (shown (f).size() < few.size());

    type (f, "");
    CHECK (table.items().size() == 214);
    CHECK (table.memory().scroll == place.scroll);
    CHECK (table.selected() == std::vector<TrackId> { place.current });
}

TEST_CASE ("Each list remembers its order and where somebody was in it")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& library = f.view->library();
    library.table().onSort (library::SortBy::bpm, true);
    library.table().selectRow (90);
    const auto order = shown (f);
    const auto place = library.table().memory();

    library.crates().choose ({ CrateTree::List::crate, crateWithTracks (f).id });
    CHECK (shown (f) != order);
    library.crates().choose ({});
    CHECK (shown (f) == order);
    CHECK (library.table().memory().scroll == place.scroll);
}

TEST_CASE ("A change in the library doesn't move the rows that somebody looks at")
{
    Fixture f (DemoSource::Scene::byHand);
    const auto before = shown (f);
    auto t = *f.source.track (before[100]);
    t.title = "Aaaa";
    f.source.updateTrack (t);
    f.frame();
    CHECK (shown (f) == before);
    CHECK (f.view->library().table().items()[100].track->title == "Aaaa");
}

TEST_CASE ("Rows of a crate are dragged to another place, and only in its own order")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& library = f.view->library();
    auto& table = library.table();
    const TrackDrag drag { { 1 } };
    CHECK_FALSE (table.isInterestedInDragSource (dragged (table, drag.write(), {})));

    library.crates().choose ({ CrateTree::List::crate, crateWithTracks (f).id });
    REQUIRE (table.isInterestedInDragSource (dragged (table, drag.write(), {})));
    auto expected = shown (f);
    table.selectRow (0);
    const auto to = table.rowArea (3).getPosition();
    table.itemDragMove (dragged (table, drag.write(), to));
    table.itemDropped (dragged (table, drag.write(), to));
    f.frame();
    std::rotate (expected.begin(), expected.begin() + 1, expected.begin() + 3);
    CHECK (shown (f) == expected);

    table.onSort (library::SortBy::bpm, false);
    CHECK_FALSE (table.isInterestedInDragSource (dragged (table, drag.write(), {})));
}

TEST_CASE ("Tracks that were taken out of a crate come back with one click")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& library = f.view->library();
    library.crates().choose ({ CrateTree::List::crate, crateWithTracks (f).id });
    const auto before = shown (f);
    library.table().selectRow (1);
    f.keyDown (juce::KeyPress (juce::KeyPress::deleteKey));
    f.frame();
    CHECK (shown (f).size() == before.size() - 1);
    auto* undo = Fixture::find<juce::Button> (library, [] (auto& b) { return b.getName() == "Undo"; });
    REQUIRE (undo != nullptr);
    CHECK (undo->isVisible());
    undo->onClick();
    f.frame();
    CHECK (shown (f) == before);
}

TEST_CASE ("Crates are dragged into folders, and never into themselves")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& tree = f.view->library().crates();
    library::Crate folder, crate;
    for (auto& c : f.source.crates()) if (c.kind == library::Crate::Kind::folder) folder = c;
    for (auto& c : f.source.crates()) if (c.kind == library::Crate::Kind::crate && c.parent != folder.id) crate = c;
    REQUIRE (folder.id != 0);
    REQUIRE (crate.id != 0);
    const auto parentOf = [&] (library::CrateId id) { for (auto& c : f.source.crates()) if (c.id == id) return c.parent; return library::CrateId (-1); };
    const auto middle = tree.rowArea (tree.rowOf ({ CrateTree::List::crate, folder.id })).getCentre();

    tree.itemDropped (dragged (tree, "spritz-crate:" + juce::String (crate.id), middle));
    CHECK (parentOf (crate.id) == folder.id);

    const auto inside = tree.rowArea (tree.rowOf ({ CrateTree::List::crate, crate.id })).getCentre();
    tree.itemDropped (dragged (tree, "spritz-crate:" + juce::String (folder.id), inside));
    CHECK (parentOf (folder.id) == folder.parent);
}

TEST_CASE ("No row is cut in half at the bottom")
{
    for (const int height : { 760, 800, 837, 900, 1080 })
    {
        Fixture f (DemoSource::Scene::byHand, { 1280, height });
        auto& table = f.view->library().table();
        table.selectRow (0);
        table.moveSelection (10000, false);
        f.frame();
        CHECK (table.rowArea (213).getBottom() <= table.getHeight());
        CHECK ((table.rowArea (213).getY() - size::tableRow) % size::tableRow == 0);
    }
}

TEST_CASE ("The headphones follow the selection while something is heard in them")
{
    Fixture f (DemoSource::Scene::byHand);
    auto& table = f.view->library().table();
    table.selectRow (3);
    f.frame();
    CHECK (f.source.previewed().track == 0);
    f.keyDown (juce::KeyPress ('p'));
    f.keyUp (juce::KeyPress ('p'));
    f.frame();
    CHECK (f.source.previewed().track == table.items()[3].track->id);
    f.keyDown (juce::KeyPress (juce::KeyPress::downKey));
    CHECK (f.source.previewed().track == table.items()[4].track->id);
    f.keyDown (juce::KeyPress ('p'));
    CHECK (f.source.previewed().track == 0);
}

TEST_CASE ("Track info saves what was typed, and nothing on Escape")
{
    Fixture f (DemoSource::Scene::byHand);
    f.view->showInfo (9);
    auto* info = Fixture::find<TrackInfo> (*f.view, [] (auto&) { return true; });
    REQUIRE (info != nullptr);
    CHECK (info->isVisible());
    CHECK_FALSE (f.view->next().isVisible());
    info->field (TrackInfo::Field::title).setText ("Second Attempt");
    info->field (TrackInfo::Field::tags).setText ("warm, opener,, ");

    SECTION ("saved")
    {
        info->close (true);
        CHECK (f.source.track (9)->title == "Second Attempt");
        CHECK (f.source.track (9)->tags == std::vector<std::string> { "warm", "opener" });
        CHECK (f.view->next().isVisible());
    }
    SECTION ("left")
    {
        f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
        CHECK (f.source.track (9)->title != "Second Attempt");
        CHECK (f.view->next().isVisible());
    }
}

TEST_CASE ("Columns come back from a settings file")
{
    ColumnLayout a, b;
    a.setWidth (1200);
    b.setWidth (1200);
    a.setShown (ColumnId::genre, true);
    a.setShown (ColumnId::artist, false);
    a.resize (ColumnId::key, 70);
    b.restore (a.save());
    CHECK (b.isShown (ColumnId::genre));
    CHECK_FALSE (b.isShown (ColumnId::artist));
    CHECK (b.placeOf (ColumnId::key)->width == 70);
    b.restore ("Title=-5 nonsense =3");
    CHECK (b.isShown (ColumnId::title));
}

TEST_CASE ("A deck answers what a drop would do")
{
    Fixture f (DemoSource::Scene::byHand);
    const auto track = TrackDrag { { 9 } }.write();
    CHECK_FALSE (f.view->dropAnswer (0, track).isAllowed);
    CHECK (f.view->dropAnswer (1, track).isAllowed);

    f.view->drop (1, track, {});
    CHECK (f.source.deck (1).track->id == 9);

    // From deck to deck it comes at the same place.
    const auto playing = f.source.deck (0).track->id;
    f.view->drop (1, TrackDrag { { playing }, 0 }.write(), {});
    CHECK (f.source.deck (1).track->id == playing);
    CHECK (std::abs (f.source.snapshot().decks[1].sourceSeconds - f.source.snapshot().decks[0].sourceSeconds) < 0.5);
}
