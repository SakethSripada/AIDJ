#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** Where the screen's own pixels lie under the coordinates of a view. At 125 or 150 % a line of
    one pixel would be smeared over two; everything measured with this ends on whole ones, so
    lines are equally thick everywhere. Make one per paint() and use it for all lines. */
class PixelGrid
{
public:
    explicit PixelGrid (juce::Graphics&);

    float scale() const         { return pixels; }
    /** How far, in pixels of the screen, the view's origin lies after a whole one. */
    juce::Point<float> origin() const   { return { originX, originY }; }
    /** One pixel, as a whole number of the screen's. */
    float line() const          { return thickness; }

    /** The closest place between two pixels of the screen. */
    float x (float place) const     { return (closest (place * pixels + originX) - originX) / pixels; }
    float y (float place) const     { return (closest (place * pixels + originY) - originY) / pixels; }
    juce::Rectangle<float> snapped (juce::Rectangle<float> r) const     { return juce::Rectangle<float>::leftTopRightBottom (x (r.getX()), y (r.getY()), x (r.getRight()), y (r.getBottom())); }

    /** All pixels that an area touches, which is what an opaque component there fills. */
    juce::Rectangle<float> enclosing (juce::Rectangle<float>) const;

    /** Lines, for fillRect: across below a place, and down to the right of one. */
    juce::Rectangle<float> across (float left, float top, float width) const    { return { x (left), y (top), x (left + width) - x (left), thickness }; }
    juce::Rectangle<float> down (float left, float top, float height) const     { return { x (left), y (top), thickness, y (top + height) - y (top) }; }

    /** Lengths in pixels of the screen. */
    int count (float length) const      { return juce::roundToInt (length * pixels); }

private:
    /** The origin is known in steps of a hundredth, see the constructor. */
    static constexpr float originStep = 0.01f;

    float pixels, thickness, originX = 0.0f, originY = 0.0f;

    /** At 150 % every other place is exactly between two pixels. Half a step more than a half
        sends all of those the same way, whatever the last digit of the sum. */
    static float closest (float place)  { return std::floor (place + 0.5f + originStep / 2.0f); }
};
}
