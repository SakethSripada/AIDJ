#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::test
{
/** Draws a component into an image at the density of a screen, whole or only what was marked. */
struct Painter
{
    Painter (juce::Component& c, float pixels)
        : component (c), scale (pixels), image (juce::Image::ARGB, juce::roundToInt ((float) c.getWidth() * scale), juce::roundToInt ((float) c.getHeight() * scale), true, juce::SoftwareImageType()) {}

    void paint (juce::Rectangle<int> area)
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (scale));
        g.reduceClipRegion (area);
        component.paintEntireComponent (g, true);
    }

    void paint()                                { paint (component.getLocalBounds()); }

    juce::Component& component;
    float scale;
    juce::Image image;
};
}
