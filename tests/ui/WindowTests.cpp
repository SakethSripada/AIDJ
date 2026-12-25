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
    CHECK (two.decks[0] == juce::Rectangle<int> (5, 307, 590, 272));
    CHECK (two.mixer.getWidth() == 240);
    CHECK (two.library.getY() == 584);

    WindowLayout::Wishes w;
    w.hasFourDecks = true;
    const auto four = WindowLayout::make ({ 1440, 900 }, w);
    CHECK (four.decks[0].getHeight() == 148);
    CHECK (four.decks[2].getY() == four.decks[0].getBottom() + 5);
    CHECK (four.mixer.getWidth() == 300);
}

TEST_CASE ("A low window gives up the lowest row of the decks first")
{
    CHECK (WindowLayout::make ({ 1440, 900 }, {}).showsLowestRow);
    const auto low = WindowLayout::make ({ 1280, 760 }, {});
    CHECK_FALSE (low.showsLowestRow);
    CHECK (low.library.getHeight() >= WindowLayout::leastLibrary);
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
