#pragma once

#include "ui/wave/BandColumns.h"
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace spritz::ui
{
/** The colors of a wave for each of its pixels across. */
struct WaveColors
{
    struct Set { juce::uint32 low = 0, mid = 0, high = 0; };
    std::vector<juce::uint32> low, mid, high;

    void resize (std::size_t width)             { for (auto* band : { &low, &mid, &high }) band->resize (width); }
    void fill (int first, int count, const Set&);
};

/** Writes pixels straight into an image. All lanes are drawn again in each frame, so this is what the smoothness of
    the window depends on: waves are written row by row, which is eight times as fast as column by column. */
class PixelCanvas
{
public:
    explicit PixelCanvas (juce::Image& image) : pixels (image, juce::Image::BitmapData::writeOnly), bounds (image.getBounds()) {}

    juce::Rectangle<int> area() const           { return bounds; }

    static juce::uint32 packed (juce::Colour c) { return c.withAlpha (1.0f).getPixelARGB().getNativeARGB(); }

    void fill (juce::Rectangle<int>, juce::Colour);
    /** Mixes a color into what is there. */
    void tint (juce::Rectangle<int>, juce::Colour, float amount);

    /** A wave around the middle of an area, whose top row shows the background from `behind`, one color for each
        pixel across. The arrays begin at the left edge of the image. */
    void wave (juce::Rectangle<int> area, const BandColumns&, const WaveColors&, const std::vector<juce::uint32>& behind);
    /** The upper half only, standing on the bottom of the area. */
    void halfWave (juce::Rectangle<int> area, const BandColumns&, const WaveColors&, juce::uint32 behind);

private:
    juce::Image::BitmapData pixels;
    juce::Rectangle<int> bounds;

    juce::uint32* row (int y) const             { return reinterpret_cast<juce::uint32*> (pixels.getLinePointer (y)); }
    void waveRow (int y, int left, int right, float distance, const BandColumns&, const WaveColors&, const juce::uint32* behind) const;
};
}
