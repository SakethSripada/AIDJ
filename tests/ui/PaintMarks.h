#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::test
{
/** Notes which parts of a view were marked for repainting, as its window would. */
class PaintMarks
{
public:
    explicit PaintMarks (juce::Component& c) : view (c)
    {
        view.setVisible (true);         // only then does it pass on what its parts mark
        view.setCachedComponentImage (new Recorder (*this));
        take();
    }

    ~PaintMarks()                                           { view.setCachedComponentImage (nullptr); }

    /** What was marked since the last call. */
    juce::RectangleList<int> take()                         { return std::exchange (area, {}); }
    bool isEmpty() const                                    { return area.isEmpty(); }

private:
    struct Recorder final : juce::CachedComponentImage
    {
        explicit Recorder (PaintMarks& m) : marks (m) {}
        void paint (juce::Graphics& g) override             { marks.view.paintEntireComponent (g, false); }
        bool invalidateAll() override                       { return invalidate (marks.view.getLocalBounds()); }
        void releaseResources() override {}

        bool invalidate (const juce::Rectangle<int>& r) override
        {
            marks.area.add (r.getIntersection (marks.view.getLocalBounds()));
            return true;
        }

        PaintMarks& marks;
    };

    juce::Component& view;
    juce::RectangleList<int> area;
};
}
