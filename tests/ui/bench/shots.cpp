#include "Painter.h"
#include "UiFixture.h"
#include "platform/MessageThread.h"
#include <iostream>

/** aidj_ui_shots <folder> [name]     draws every state of the window at both usual sizes, in both densities */
namespace aidj::test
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
    };
    return shots;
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
    using namespace aidj::test;
    const aidj::MessageThread messageThread;
    if (argc < 2) { std::cerr << "aidj_ui_shots <folder> [name]\n"; return 1; }
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    folder.createDirectory();

    for (auto& shot : allShots())
    {
        if (argc > 2 && ! juce::String (shot.name).contains (argv[2])) continue;
        for (const auto size : { juce::Rectangle<int> (1440, 900), juce::Rectangle<int> (1920, 1080) })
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
