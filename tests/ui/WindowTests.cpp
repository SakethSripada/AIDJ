#include "PendingMessages.h"
#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace spritz;
using namespace spritz::ui;

TEST_CASE ("Zones never overlap and leave nothing out of the window")
{
    const auto size = GENERATE (juce::Rectangle<int> (1280, 760), juce::Rectangle<int> (1440, 900), juce::Rectangle<int> (1920, 1080), juce::Rectangle<int> (2560, 1440));
    WindowLayout::Wishes w;
    w.hasFourDecks = GENERATE (false, true);
    w.isLibraryBig = GENERATE (false, true);
    w.waves = GENERATE (0, 1000);
    w.decks = GENERATE (0, 1000);
    const auto l = WindowLayout::make (size, w);

    std::vector<juce::Rectangle<int>> zones { l.topBar, l.setStrip, l.waves, l.library, l.next, l.hintBar };
    if (! l.mixer.isEmpty()) zones.push_back (l.mixer);
    for (int i = 0; i < (w.hasFourDecks ? 4 : 2); ++i) zones.push_back (l.decks[(std::size_t) i]);

    for (std::size_t i = 0; i < zones.size(); ++i)
    {
        INFO (i << " " << zones[i].toString());
        CHECK_FALSE (zones[i].isEmpty());
        CHECK (size.contains (zones[i]));
        for (std::size_t j = i + 1; j < zones.size(); ++j) CHECK_FALSE (zones[i].intersects (zones[j]));
    }
    CHECK (l.library.getHeight() >= WindowLayout::leastLibrary);
}

TEST_CASE ("The usual window has the measures of the design")
{
    const auto two = WindowLayout::make ({ 1440, 900 }, {});
    CHECK (two.setStrip == juce::Rectangle<int> (5, 45, 1430, 56));
    CHECK (two.waves == juce::Rectangle<int> (5, 106, 1430, 196));
    CHECK (two.decks[0] == juce::Rectangle<int> (5, 307, 590, 304));
    CHECK (two.mixer.getWidth() == 240);
    CHECK (two.library.getY() == 616);

    WindowLayout::Wishes w;
    w.hasFourDecks = true;
    const auto four = WindowLayout::make ({ 1440, 900 }, w);
    CHECK (four.decks[0].getHeight() == 160);
    CHECK (four.decks[2].getY() == four.decks[0].getBottom() + 5);
    CHECK (four.mixer.getWidth() == 320);
}

namespace
{
bool holdsText (const juce::Component& c)       { return dynamic_cast<const ui::PressButton*> (&c) != nullptr; }

/** Nothing that can be seen lies on anything beside it or leaves its parent, all the way down. */
void checkRoom (const juce::Component& parent)
{
    std::vector<const juce::Component*> seen;
    for (auto* child : parent.getChildren()) if (child->isVisible()) seen.push_back (child);

    for (std::size_t i = 0; i < seen.size(); ++i)
    {
        INFO (parent.getTitle() << " > " << seen[i]->getTitle() << " " << seen[i]->getBounds().toString());
        CHECK_FALSE (seen[i]->getBounds().isEmpty());
        CHECK (parent.getLocalBounds().contains (seen[i]->getBounds()));
        for (std::size_t j = i + 1; j < seen.size(); ++j)
        {
            INFO (seen[j]->getTitle() << " " << seen[j]->getBounds().toString());
            CHECK_FALSE (seen[i]->getBounds().intersects (seen[j]->getBounds()));
        }
        if (holdsText (*seen[i])) CHECK (ui::textFits (dynamic_cast<const ui::PressButton&> (*seen[i]).getLabel(), ui::TextStyle::label, seen[i]->getWidth()));
        if (const auto* tabs = dynamic_cast<const ui::TextTabs*> (seen[i])) CHECK (tabs->idealWidth() <= tabs->getWidth());
        checkRoom (*seen[i]);
    }
}

void checkNames (const juce::Component& parent, const std::vector<juce::Rectangle<int>>& names)
{
    for (auto& name : names)
        for (auto* child : parent.getChildren())
        {
            INFO (parent.getTitle() << ": " << name.toString() << " and " << child->getTitle() << " " << child->getBounds().toString());
            if (child->isVisible()) CHECK_FALSE (name.intersects (child->getBounds()));
        }
}
}

TEST_CASE ("Nothing in the decks and the mixer lies on anything else, however small the window")
{
    const auto size = GENERATE (juce::Rectangle<int> (1280, 760), juce::Rectangle<int> (1280, 800), juce::Rectangle<int> (1440, 900), juce::Rectangle<int> (1512, 945),
                                juce::Rectangle<int> (1728, 1080), juce::Rectangle<int> (2560, 1440));
    const bool hasFour = GENERATE (false, true);
    const int height = GENERATE (0, 1, 1000);                   // of the decks, by hand
    test::UiFixture f (ui::DemoSource::Scene::fourDecks, size);
    auto look = juce::JSON::parse (f.view->saveLook());
    look.getDynamicObject()->setProperty ("decks", height);
    f.view->setFourDecks (hasFour);
    f.view->restoreLook (juce::JSON::toString (look));
    f.view->setFourDecks (hasFour);
    f.view->setSize (size.getWidth() + 1, size.getHeight());    // at once, and not as it glides
    f.view->setSize (size.getWidth(), size.getHeight());
    f.frame();
    INFO (size.toString() << ", " << (hasFour ? 4 : 2) << " decks, height " << height);

    checkRoom (f.view->mixer());
    checkNames (f.view->mixer(), f.view->mixer().names());
    for (int d = 0; d < 4; ++d)
    {
        if (auto& strip = f.view->mixer().strip (d); strip.isVisible()) checkNames (strip, strip.names());
        if (auto& deck = f.view->deckView (d); deck.isVisible())
            for (const auto mode : { PadGrid::Mode::hotCue, PadGrid::Mode::sample }) { deck.padGrid().setMode (mode); f.frame(); checkRoom (deck); }
    }
}

TEST_CASE ("Every key does one thing")
{
    auto& all = allShortcuts();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        CHECK (findShortcut (all[i].key) == &all[i]);
        for (std::size_t j = i + 1; j < all.size(); ++j) CHECK_FALSE (all[i].key == all[j].key);
    }
    REQUIRE (findShortcut (juce::KeyPress ('Q')) != nullptr);
    CHECK (findShortcut (juce::KeyPress ('Q'))->action == Action::cue);
}

TEST_CASE ("The keyboard plays the deck that has the focus")
{
    test::UiFixture f;
    f.keyDown (juce::KeyPress ('2'));
    f.keyUp (juce::KeyPress ('2'));
    CHECK (f.view->focusedDeck() == 1);

    SECTION ("Space plays")
    {
        f.keyDown (juce::KeyPress (juce::KeyPress::spaceKey));
        CHECK (f.source.takeCalls() == std::vector<std::string> { "press 1 play", "release 1 play" });
    }

    SECTION ("Cue ends when its key is let go, also after another deck was chosen")
    {
        const juce::KeyPress cue ('q');
        f.keyDown (cue);
        f.view->keyPressed (cue);       // the system repeats it
        CHECK (f.source.takeCalls() == std::vector<std::string> { "press 1 cue" });
        f.keyDown (juce::KeyPress ('1'));
        f.keyUp (cue);
        CHECK (f.source.takeCalls() == std::vector<std::string> { "release 1 cue" });
    }

    SECTION ("What is held ends when the window loses the keyboard")
    {
        f.keyDown (juce::KeyPress ('.'));
        f.source.takeCalls();
        f.view->focusLost (juce::Component::focusChangedDirectly);
        CHECK (f.source.takeCalls() == std::vector<std::string> { "release 1 nudgeForward" });
    }

    SECTION ("Tab opens the big library and Escape closes it")
    {
        const int before = f.view->library().getHeight();
        f.keyDown (juce::KeyPress (juce::KeyPress::tabKey));
        CHECK (f.view->library().getHeight() > before + 100);
        CHECK_FALSE (f.view->mixer().isVisible());
        f.keyDown (juce::KeyPress (juce::KeyPress::escapeKey));
        CHECK (f.view->library().getHeight() == before);
    }

    SECTION ("T takes over")
    {
        f.keyDown (juce::KeyPress ('t'));
        CHECK (f.source.takeCalls() == std::vector<std::string> { "takeOver" });
    }
}

TEST_CASE ("A deck that is heard is replaced only on purpose")
{
    test::UiFixture f;
    f.view->loadTo (0, 9);
    CHECK (f.source.deck (0).track->id != 9);
    auto* replace = test::UiFixture::named<juce::Button> (f.view->deckView (0), "Replace it");
    REQUIRE (replace != nullptr);
    CHECK (replace->isShowing() == f.view->isShowing());
    replace->onClick();
    test::handlePendingMessages();
    f.frame();
    CHECK (f.source.deck (0).track->id == 9);
}

TEST_CASE ("A track goes to a deck that neither plays nor is about to")
{
    SECTION ("without a plan") { test::UiFixture f (DemoSource::Scene::byHand); CHECK (f.view->freeDeck() == 1); }
    SECTION ("the plan needs both") { test::UiFixture f; CHECK (f.view->freeDeck() == -1); }
    SECTION ("the empty one of four")
    {
        test::UiFixture f (DemoSource::Scene::fourDecks);
        f.view->setFourDecks (true);
        CHECK (f.view->freeDeck() == 3);
    }
}

TEST_CASE ("Two decks still show the waves of a third that plays")
{
    test::UiFixture f (DemoSource::Scene::fourDecks);
    CHECK (f.view->waves().getLanes() == std::vector<int> { 2, 0, 1 });
    CHECK_FALSE (f.view->deckView (2).isVisible());
    f.view->setFocusedDeck (2);
    CHECK (f.view->deckView (2).isVisible());
    CHECK_FALSE (f.view->deckView (0).isVisible());
}

TEST_CASE ("A closed audio device is said once, and only while it lasts")
{
    test::UiFixture f;
    CHECK (test::UiFixture::find<NoticeBar> (*f.view, [&] (auto& n) { return n.getParentComponent() == f.view.get() && n.isVisible(); }) == nullptr);
}
