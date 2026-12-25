#include "Painter.h"
#include "UiFixture.h"
#include "platform/MessageThread.h"
#include "ui/setup/DemoSetup.h"
#include "ui/setup/SettingsPanel.h"
#include <iostream>

/** spritz_ui_shots <folder> [name]     draws every state of the window at three sizes, in both densities
    spritz_ui_shots <folder> films      draws what moves, frame by frame */
namespace spritz::test
{
namespace
{
using Scene = ui::DemoSource::Scene;

struct Shot
{
    const char* name;
    Scene scene;
    std::function<void (UiFixture&)> prepare = {};
};

library::CrateId firstCrate (UiFixture& f)
{
    for (auto& c : f.source.crates()) if (c.kind == library::Crate::Kind::crate && c.trackCount > 0) return c.id;
    return 0;
}

/** Holds a track over a deck and over its lane. */
void hold (UiFixture& f, int deck, TrackId track)
{
    const juce::DragAndDropTarget::SourceDetails what (ui::TrackDrag { { track } }.write(), f.view.get(), { 200, 60 });
    f.view->deckView (deck).itemDragEnter (what);
    f.view->waves().itemDragMove ({ what.description, f.view.get(), { 500, f.view->waves().getHeight() * (deck == 0 ? 1 : 3) / 4 } });
}

const std::vector<Shot>& allShots()
{
    static const std::vector<Shot> shots {
        { "before-mix", Scene::beforeMix },
        { "in-mix", Scene::inMix },
        { "four-decks", Scene::fourDecks, [] (auto& f) { f.view->setFourDecks (true); } },
        { "third-deck-in-two", Scene::fourDecks },
        { "held", Scene::heldByHand },
        { "taken-over", Scene::takenOver, [] (auto& f) { f.source.editDeck (0); f.view->next().showPage (ui::NextPanel::Page::log); } },
        { "giving-back", Scene::givingBack },
        { "autopilot", Scene::autopilot, [] (auto& f) { f.view->next().showPage (ui::NextPanel::Page::queue); } },
        { "by-hand", Scene::byHand, [] (auto& f) { f.view->library().table().selectRow (3); f.view->deckView (0).padGrid().setMode (ui::PadGrid::Mode::loop); } },
        { "looping", Scene::looping },
        { "empty", Scene::empty },
        { "big-library", Scene::inMix, [] (auto& f) { f.view->setLibraryBig (true); f.view->library().table().selectRow (5); } },
        { "refused-and-suggested", Scene::beforeMix, [] (auto& f)
          {
              session::Proposal p;
              p.id = 3;
              p.author = "Gemini";
              p.label = "Swap Paper Tigers for Undertow";
              p.why = "Paper Tigers sings over the outro";
              f.source.editState().proposals.push_back (p);
              f.view->loadTo (0, 7);
              f.view->hintBar().show ({ "Low, Deck 2, off", { { "Drag", "Change" }, { "Double click", "0.0 dB" }, { "Right click", "Give it back" } } });
          } },
        { "pads-more", Scene::inMix, [] (auto& f) { f.view->deckView (0).padGrid().setMode (ui::PadGrid::Mode::more); f.view->deckView (1).padGrid().setMode (ui::PadGrid::Mode::jump); f.view->waves().zoomBy (4.0); } },
        { "pads-samples", Scene::inMix, [] (auto& f) { for (int d = 0; d < 2; ++d) f.view->deckView (d).padGrid().setMode (ui::PadGrid::Mode::sample); } },
        { "grid", Scene::byHand, [] (auto& f) { f.view->waves().zoomBy (3.0); f.view->editGrid (0); } },
        { "grid-four", Scene::fourDecks, [] (auto& f) { f.view->setFourDecks (true); f.view->editGrid (0); } },
        { "track-info", Scene::beforeMix, [] (auto& f) { f.view->showInfo (13); } },
        { "drop-refused", Scene::beforeMix, [] (auto& f) { hold (f, 0, 9); } },
        { "drop", Scene::byHand, [] (auto& f) { hold (f, 1, 9); } },
        { "undo", Scene::byHand, [] (auto& f) { f.view->library().crates().choose ({ ui::CrateTree::List::crate, firstCrate (f) }); f.view->library().table().selectRow (1); f.view->library().removeSelected(); } },
        { "search", Scene::byHand, [] (auto& f) { f.view->library().searchField().setText ("night", false); f.view->library().searchField().onTextChange(); } },
    };
    return shots;
}

/** What moves: `begin` sets it off, and then come the frames of a third of a second. */
const std::vector<Shot>& allFilms()
{
    static const std::vector<Shot> films {
        { "big-library", Scene::inMix, [] (auto& f) { f.view->setLibraryBig (true); } },
        { "four-decks", Scene::fourDecks, [] (auto& f) { f.view->setFourDecks (true); } },
        { "zoom", Scene::inMix, [] (auto& f) { f.view->waves().zoomBy (3.0); } },
        { "take", Scene::beforeMix, [] (auto& f) { f.source.press (1, booth::Button::play, 0); f.source.release (1, booth::Button::play, 0); } },
        { "load", Scene::byHand, [] (auto& f) { f.view->loadTo (1, 9); } },
        { "scroll", Scene::byHand, [] (auto& f) { juce::MouseWheelDetails w { 0.0f, -0.5f, false, false, false }; f.view->library().table().mouseWheelMove (UiFixture::event (f.view->library().table(), { 200, 80 }, { 200, 80 }), w); } },
    };
    return films;
}

void write (const juce::Image& image, const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
}
}
}

int main (int argc, char* argv[])
{
    using namespace spritz::test;
    const spritz::MessageThread messageThread;
    if (argc < 2) { std::cerr << "spritz_ui_shots <folder> [name]\n"; return 1; }
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    folder.createDirectory();

    for (auto& film : allFilms())
    {
        if (argc < 3 || juce::String (argv[2]) != "films") break;
        UiFixture f (film.scene);
        f.source.setRunning (true);
        for (int i = 0; i < 20; ++i) f.frame (1.0 / 60.0);
        spritz::ui::motion::isReduced = false;
        film.prepare (f);
        Painter painter (*f.view, 1.0f);
        for (int i = 0; i < 10; ++i)
        {
            f.frame (1.0 / 30.0);
            painter.paint();
            write (painter.image, folder.getChildFile ("film-" + juce::String (film.name) + "-" + juce::String (i).paddedLeft ('0', 2) + ".png"));
        }
        std::cout << film.name << "\n";
    }

    if (argc < 3 || juce::String (argv[2]) == "settings")
    {
        spritz::ui::DemoSetup setup;
        spritz::ui::SettingsPanel panel (setup);
        using Tab = spritz::ui::SettingsPanel::Tab;
        for (const auto& [name, tab] : { std::pair ("audio", Tab::audio), std::pair ("playing", Tab::playing), std::pair ("library", Tab::library), std::pair ("keys", Tab::keys),
                                         std::pair ("agents", Tab::agents), std::pair ("recording", Tab::recording), std::pair ("stems", Tab::stems), std::pair ("about", Tab::about) })
        {
            panel.show (tab);
            write (panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f), folder.getChildFile ("settings-" + juce::String (name) + ".png"));
        }
        std::cout << "settings\n";
    }

    for (auto& shot : allShots())
    {
        if (argc > 2 && ! juce::String (shot.name).contains (argv[2])) continue;
        for (const auto size : { juce::Rectangle<int> (1280, 800), juce::Rectangle<int> (1440, 900), juce::Rectangle<int> (1920, 1080) })
        {
            UiFixture f (shot.scene, size);
            if (shot.prepare) shot.prepare (f);
            f.source.setRunning (true);
            for (int i = 0; i < 30; ++i) f.frame (1.0 / 60.0);
            for (const float scale : { 1.0f, 2.0f })
            {
                Painter painter (*f.view, scale);
                for (int i = 0; i < 8; ++i) painter.paint();        // previews come a few at a time
                write (painter.image, folder.getChildFile (juce::String (shot.name) + "-" + juce::String (size.getWidth()) + "x" + juce::String (size.getHeight()) + (scale > 1.0f ? "@2x.png" : ".png")));
            }
        }
        std::cout << shot.name << "\n";
    }
}
