#include "Fader.h"

namespace spritz::ui
{
namespace
{
/** A light block with a dark waist, which reads as something to push from any distance. */
void drawCap (juce::Graphics& g, juce::Rectangle<float> cap, bool isVertical, bool isLit, bool isEnabled, juce::Colour line)
{
    const auto lit = [&] (juce::uint32 c) { return juce::Colour (c).interpolatedWith (isEnabled ? juce::Colours::white : color::panel, isEnabled ? (isLit ? 0.15f : 0.0f) : 0.6f); };
    const float radius = 2.5f;

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (cap.translated (0.0f, 1.0f), radius);

    const auto end = isVertical ? cap.getBottomLeft() : cap.getTopRight();
    juce::ColourGradient halves (lit (0xffb4b5b2), cap.getTopLeft(), lit (0xff9a9c9a), end, false);
    halves.addColour (0.499, lit (0xff8f9190));
    halves.addColour (0.501, lit (0xff858786));
    g.setGradientFill (halves);
    g.fillRoundedRectangle (cap, radius);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillRect (cap.getX() + radius, cap.getY(), cap.getWidth() - 2.0f * radius, 1.0f);
    g.setColour (line);
    g.fillRect (isVertical ? cap.withSizeKeepingCentre (cap.getWidth(), 2.0f) : cap.withSizeKeepingCentre (2.0f, cap.getHeight()));
}
}

Fader::Fader (ValueSpec s, Direction d) : ValueControl (std::move (s)), direction (d) {}

void Fader::resized()
{
    // One pixel of drag is one pixel of cap.
    setTravel (juce::jmax (1, (direction == Direction::vertical ? getHeight() : getWidth()) - capLength));
}

void Fader::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const bool isVertical = direction == Direction::vertical;
    const auto area = getLocalBounds().toFloat();
    const auto length = (isVertical ? area.getHeight() : area.getWidth()) - (float) capLength;
    const auto half = (float) capLength / 2.0f, middle = isVertical ? area.getCentreX() : area.getCentreY();

    g.setColour (color::textOff);
    for (int i = 0; i < ticks; ++i)
    {
        const float place = half + length * (float) i / (float) (ticks - 1);
        const bool isMiddle = 2 * i == ticks - 1;
        g.fillRect (isVertical ? grid.across (middle - (isMiddle ? 13.0f : 11.0f), place, isMiddle ? 9.0f : 6.0f) : grid.down (place, middle + 6.0f, isMiddle ? 6.0f : 4.0f));
    }

    const auto rail = isVertical ? juce::Rectangle<float> (middle - 1.5f, half - 4.0f, 3.0f, length + 8.0f) : juce::Rectangle<float> (half - 4.0f, middle - 1.5f, length + 8.0f, 3.0f);
    drawPill (g, rail, color::deep);

    const auto place = half + (float) (isVertical ? 1.0 - fraction() : fraction()) * length;
    const auto cap = (isVertical ? juce::Rectangle<float> ((float) capThickness, (float) capLength).withCentre ({ middle, place })
                                 : juce::Rectangle<float> ((float) capLength, (float) capThickness).withCentre ({ place, middle }));
    const auto line = getHolder() == Holder::agent ? color::agent : color::ink;
    const bool isLit = isMouseOverOrDragging();

    drawCached (g, grid, ImageCache::Kind::faderCap, cap.withTrimmedBottom (-2.0f), { isLit, isEnabled(), line.getARGB(), isVertical },
                [&] (juce::Graphics& to, juce::Rectangle<float> r) { drawCap (to, r.withTrimmedBottom (2.0f), isVertical, isLit, isEnabled(), line); });
    drawFocusRing (g, *this, cap.expanded (3.0f), size::radiusItem + 3.0f);
}
}
