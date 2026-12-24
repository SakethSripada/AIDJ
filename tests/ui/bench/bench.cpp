#include "Painter.h"
#include "PaintMarks.h"
#include "UiFixture.h"
#include "platform/MessageThread.h"
#include <iostream>

/** aidj_ui_bench     what a frame costs while four decks play, and what its parts cost

    JUCE's software renderer paints into an image, as it does on Linux. Copying that image to a screen is
    extra and isn't measured here. */
namespace aidj::test
{
namespace
{
template <class Work>
double milliseconds (Work&& work)
{
    const auto start = juce::Time::getHighResolutionTicks();
    work();
    return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) * 1000.0;
}

void print (const char* name, std::vector<double> times)
{
    std::sort (times.begin(), times.end());
    const auto at = [&] (double part) { return juce::String (times[(std::size_t) (part * (double) (times.size() - 1))], 2).paddedLeft (' ', 9); };
    std::cout << juce::String (name).paddedRight (' ', 44) << at (0.5) << at (0.99) << at (1.0) << "\n";
}

void measure (juce::Rectangle<int> size, float scale)
{
    constexpr int runs = 400;
    UiFixture f (ui::DemoSource::Scene::fourDecks, size);
    f.source.setRunning (true);
    f.view->setFourDecks (true);
    for (int i = 0; i < 10; ++i) f.frame();
    Painter window (*f.view, scale), waves (f.view->waves(), scale);
    for (int i = 0; i < 10; ++i) window.paint();
    std::cout << size.toString() << " at " << scale << "x" << juce::String().paddedRight (' ', 28) << "median      p99      max   (ms)\n";

    std::vector<double> update, wave, marked, whole;
    PaintMarks marks (*f.view);
    for (int i = 0; i < runs; ++i)
    {
        update.push_back (milliseconds ([&] { f.frame (1.0 / 60.0); }));
        auto dirty = marks.take();
        dirty.consolidate();
        marked.push_back (milliseconds ([&] { for (auto& r : dirty) window.paint (r); }));
        wave.push_back (milliseconds ([&] { waves.paint(); }));
        if (i % 10 == 0) whole.push_back (milliseconds ([&] { window.paint(); }));
    }
    print ("  update of all views", update);
    print ("  waves of four decks", wave);
    print ("  everything that changed in a frame", marked);
    print ("  the whole window", whole);
}
}
}

int main()
{
    const aidj::MessageThread messageThread;
    aidj::test::measure ({ 1440, 900 }, 1.0f);
    aidj::test::measure ({ 1920, 1080 }, 2.0f);
}
