#include "Button.h"

namespace spritz::ui
{
Button::Button (juce::String name, Icon i, juce::String l, Face f)
    : juce::Button (name), icon (i), label (std::move (l)), face (f)
{
    setTitle (name);
    if (label.isEmpty()) setTooltip (name);
    setMouseClickGrabsKeyboardFocus (false);
    setHasFocusOutline (true);
}

int Button::idealWidth() const
{
    if (label.isEmpty()) return 24;
    return 16 + juce::roundToInt (textWidth (label, TextStyle::label)) + (icon != Icon::none ? juce::roundToInt (iconSize) + 5 : 0);
}

void Button::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    const auto area = getLocalBounds().toFloat();
    const bool isLit = getToggleState();
    const float radius = size::radiusControl;

    if (isLit && ! isEnabled())
        fillRounded (g, area.withTrimmedBottom (1.0f), color::onButOff (onColor), radius);
    else if (isLit)
        drawRaised (g, area, onColor == color::on ? shade::onFace : shade::of (onColor), radius);
    else if (face == Face::solid)
    {
        if (! isEnabled())  fillRounded (g, area.withTrimmedBottom (1.0f), shade::faceOff.top, size::radiusControl);
        else if (isDown)    drawSunk (g, area, size::radiusControl, shade::facePress.top);
        else                drawRaised (g, area, isOver ? shade::faceHover : shade::face, size::radiusControl);
    }
    else if (isEnabled() && isDown)
        drawSunk (g, area, radius, shade::facePress.top);
    else if (isEnabled() && isOver)
        fillRounded (g, area.withTrimmedBottom (1.0f), color::control, radius);

    const auto textColor = isLit ? color::ink
                          : ! isEnabled() ? color::textOff
                          : face == Face::solid || isOver || isDown ? color::text : color::text2;
    auto content = getLocalBounds();

    if (icon != Icon::none)
    {
        g.setColour (iconColor.isTransparent() || isLit || ! isEnabled() ? textColor : iconColor);
        const int width = 8 + juce::roundToInt (iconSize);
        const auto place = label.isEmpty() ? content : isIconLast ? content.removeFromRight (width).withTrimmedRight (8) : content.removeFromLeft (width).withTrimmedLeft (8);
        drawIcon (g, icon, place.toFloat(), iconSize, filled);
        if (label.isNotEmpty()) isIconLast ? content.removeFromRight (5) : content.removeFromLeft (5);
    }

    if (label.isNotEmpty())
    {
        g.setColour (textColor);
        drawText (g, label, TextStyle::label, icon == Icon::none ? content : isIconLast ? content.withTrimmedLeft (6) : content.withTrimmedRight (6),
                  icon == Icon::none ? juce::Justification::centred : isIconLast && face != Face::solid ? juce::Justification::centredRight : juce::Justification::centredLeft);
    }
}

Hint Button::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    if (! isEnabled() && reason.isNotEmpty()) return { getName() + ": " + reason, {} };
    if (hint.isNotEmpty()) return { hint, {} };
    if (! isToggleable() && ! getClickingTogglesState()) return { getName(), {} };      // the name says it all
    return { getName(), { { "Click", "Switch" } } };
}

void drawFocusRing (juce::Graphics& g, const juce::Component& c, juce::Rectangle<float> around, float radius)
{
    if (! c.hasKeyboardFocus (false)) return;
    drawSolidRing (g, around, radius, color::on);
}
}
