#include "PixelGrid.h"

namespace spritz::ui
{
PixelGrid::PixelGrid (juce::Graphics& g) : pixels (g.getInternalContext().getPhysicalPixelScaleFactor())
{
    thickness = juce::jmax (1.0f, std::ceil (pixels - 0.5f)) / pixels;

    // Views lie on whole coordinates, so only a fractional density can put them between pixels.
    if (std::abs (pixels - std::round (pixels)) < 0.001f) return;

    // A context tells its density but not its origin. The clip always ends on whole pixels of
    // the screen, though, so its corner measured in very small units gives the fraction.
    constexpr float units = 4096.0f;
    const juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (1.0f / units));
    const auto corner = g.getClipBounds().getPosition().toFloat() * (pixels / units);

    // The clip decides on the last digits, and each part of a view has to be painted on the same
    // grid. Densities are whole percents, so the real fraction is a whole number of hundredths.
    const auto fraction = [] (float place) { return std::round ((std::ceil (place) - place) / originStep) * originStep; };
    originX = fraction (corner.x);
    originY = fraction (corner.y);
}

juce::Rectangle<float> PixelGrid::enclosing (juce::Rectangle<float> r) const
{
    constexpr float tolerance = 0.01f;          // a place on a whole pixel stays there
    const auto down = [&] (float place, float origin) { return (std::floor (place * pixels + origin + tolerance) - origin) / pixels; };
    const auto up = [&] (float place, float origin)   { return (std::ceil (place * pixels + origin - tolerance) - origin) / pixels; };
    return juce::Rectangle<float>::leftTopRightBottom (down (r.getX(), originX), down (r.getY(), originY), up (r.getRight(), originX), up (r.getBottom(), originY));
}
}
