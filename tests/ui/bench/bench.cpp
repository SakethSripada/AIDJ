#include "Painter.h"
#include "PaintMarks.h"
#include "UiFixture.h"
#include "platform/MessageThread.h"
#include <iostream>

/** spritz_ui_bench     what a frame costs while decks play, and what its parts cost. It fails if a usual frame at
                      1440x900 in double density takes longer than 4 ms.

    JUCE's software renderer paints into an image, as it does on Linux. Copying that image to a screen is
    extra and isn't measured here. */
namespace spritz::test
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

double median (std::vector<double> times)
{
    std::sort (times.begin(), times.end());
    return times[times.size() / 2];
}

void print (const char* name, std::vector<double> times)
{
    std::sort (times.begin(), times.end());
    const auto at = [&] (double part) { return juce::String (times[(std::size_t) (part * (double) (times.size() - 1))], 2).paddedLeft (' ', 9); };
    std::cout << juce::String (name).paddedRight (' ', 44) << at (0.5) << at (0.99) << at (1.0) << "\n";
}

/** The median of updating and painting one frame. */
double measure (juce::Rectangle<int> size, float scale, bool four)
{
    constexpr int runs = 400;
    UiFixture f (four ? ui::DemoSource::Scene::fourDecks : ui::DemoSource::Scene::inMix, size);
    f.source.setRunning (true);
    f.view->setFourDecks (four);
    for (int i = 0; i < 10; ++i) f.frame();
    Painter window (*f.view, scale), waves (f.view->waves(), scale);
    for (int i = 0; i < 10; ++i) window.paint();
    std::cout << size.toString() << " at " << scale << "x, " << (four ? "four" : "two ") << " decks" << juce::String().paddedRight (' ', 16) << "median      p99      max   (ms)\n";

    std::vector<double> update, wave, marked, whole, frames;
    PaintMarks marks (*f.view);
    for (int i = 0; i < runs; ++i)
    {
        update.push_back (milliseconds ([&] { f.frame (1.0 / 60.0); }));
        auto dirty = marks.take();
        dirty.consolidate();
        marked.push_back (milliseconds ([&] { for (auto& r : dirty) window.paint (r); }));
        frames.push_back (update.back() + marked.back());
        wave.push_back (milliseconds ([&] { waves.paint(); }));
        if (i % 10 == 0) whole.push_back (milliseconds ([&] { window.paint(); }));
    }
    print ("  update of all views", update);
    print ("  all waves", wave);
    print ("  everything that changed in a frame", marked);
    print ("  one frame, update and paint", frames);
    print ("  the whole window", whole);
    return median (frames);
}
}
}

int main()
{
    const spritz::MessageThread messageThread;
    using spritz::test::measure;
    measure ({ 1440, 900 }, 1.0f, false);
    const double two = measure ({ 1440, 900 }, 2.0f, false), four = measure ({ 1440, 900 }, 2.0f, true);
    measure ({ 1920, 1080 }, 2.0f, true);
    return two < 4.0 && four < 4.0 ? 0 : 1;
}
