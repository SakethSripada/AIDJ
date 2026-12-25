#include "Knob.h"

namespace spritz::ui
{
namespace
{
constexpr float sweep = juce::MathConstants<float>::pi * 130.0f / 180.0f;     // to either side of twelve o'clock

float angleOf (double fraction)     { return sweep * (float) (2.0 * juce::jlimit (0.0, 1.0, fraction) - 1.0); }

/** The measures of a knob of a given diameter. */
struct Measures
{
    explicit Measures (float d) : isSmall (d < 26.0f), stroke (isSmall ? 2.1f : d > 40.0f ? 3.4f : 2.6f), radius (d / 2.0f - stroke / 2.0f), body (radius - stroke / 2.0f - (isSmall ? 1.9f : 2.6f)) {}
    bool isSmall;
    float stroke, radius, body;
};

void strokeArc (juce::Graphics& g, juce::Point<float> center, float radius, float from, float to, float width)
{
    // One path is reused, because knobs are redrawn on every step of a drag.
    static thread_local juce::Path path;
    path.clear();
    path.addCentredArc (center.x, center.y, radius, radius, 0.0f, from, to, true);
    g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Rectangle<float> circle (juce::Point<float> center, float radius)     { return juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (center); }

/** Everything that stays while the value moves: the track, a soft contact shade and the lit body. */
void drawBody (juce::Graphics& g, juce::Rectangle<float> area, const Measures& m, bool isHovered, bool isEnabled)
{
    const auto center = area.getCentre();
    if (! isEnabled) g.beginTransparencyLayer (0.75f);

    g.setColour (color::deep);
    strokeArc (g, center, m.radius, -sweep, sweep, m.stroke);
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillEllipse (circle (center.translated (0.0f, 1.6f), m.body + 0.5f));
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillEllipse (circle (center.translated (0.0f, 0.8f), m.body + 0.4f));

    const auto lit = [&] (juce::uint32 c) { return juce::Colour (c).interpolatedWith (juce::Colours::white, isHovered ? 0.07f : 0.0f); };
    const auto top = lit (isEnabled ? 0xff4a4e53 : 0xff33363a), bottom = lit (isEnabled ? 0xff34373b : 0xff2c2f32);
    g.setGradientFill (juce::ColourGradient::vertical (top, center.y - m.body, bottom, center.y + m.body));
    g.fillEllipse (circle (center, m.body));
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.13f), center.y - m.body, juce::Colours::white.withAlpha (0.02f), center.y + m.body));
    g.drawEllipse (circle (center, m.body - 0.5f), 1.0f);

    if (! isEnabled) g.endTransparencyLayer();
}
}

Knob::Knob (ValueSpec s, Size sz, bool middle) : ValueControl (std::move (s)), knobSize (sz), isBipolar (middle)   { setHasFocusOutline (true); }

FocusShape::Shape Knob::focusShape() const
{
    const int diameter = (int) knobSize;
    return { getLocalBounds().withSizeKeepingCentre (diameter, diameter), (float) diameter / 2.0f };
}

void Knob::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto diameter = (float) knobSize;
    const auto area = grid.snapped (getLocalBounds().toFloat().withSizeKeepingCentre (diameter, diameter));
    const Measures m (diameter);
    const bool isLit = isMouseOverOrDragging(), isOn = isEnabled();

    drawCached (g, grid, ImageCache::Kind::knob, area, { isLit, isOn }, [&] (juce::Graphics& to, juce::Rectangle<float> r) { drawBody (to, r, m, isLit, isOn); });

    const auto center = area.getCentre();
    const auto rest = isBipolar ? 0.5 : 0.0, now = fraction();
    const auto from = angleOf (rest), angle = angleOf (now);

    if (std::abs (now - rest) > 0.001)
    {
        g.setColour (! isOn ? color::textOff : getHolder() == Holder::agent ? color::agent : getHolder() == Holder::hand ? color::on : color::rail);
        strokeArc (g, center, m.radius, juce::jmin (from, angle), juce::jmax (from, angle), m.stroke);
    }

    static thread_local juce::Path pointer;
    pointer.clear();
    pointer.startNewSubPath (center.getPointOnCircumference (m.body * 0.30f, angle));
    pointer.lineTo (center.getPointOnCircumference (m.body - 1.6f, angle));
    g.setColour (isOn ? color::text : color::text3);
    g.strokePath (pointer, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}
