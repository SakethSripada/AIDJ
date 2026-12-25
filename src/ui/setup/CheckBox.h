#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
inline constexpr float checkBoxSize = 13.0f;

/** The box alone, for lists that draw their own rows. */
inline void drawCheckBox (juce::Graphics& g, juce::Rectangle<float> area, bool isOn, bool isOver, juce::Colour fill = color::on)
{
    const auto box = area.withSizeKeepingCentre (checkBoxSize, checkBoxSize);

    if (isOn)
    {
        drawRaised (g, box, fill == color::on ? shade::onFace : shade::of (fill), 2.0f);
        g.setColour (color::ink);
        drawIcon (g, Icon::check, box, checkBoxSize - 2.0f);
    }
    else
    {
        // An empty box would be lost on a sheet without its ring.
        drawSunk (g, box, 2.0f);
        g.setColour (isOver ? color::text2 : color::outlineHover);
        g.drawRoundedRectangle (box.withTrimmedBottom (1.0f).reduced (0.5f), 2.0f - 0.5f, 1.0f);
    }
}

/** A choice between on and off, with a sentence that says what on means. */
class CheckBox final : public juce::Button
{
public:
    explicit CheckBox (const juce::String& sentence) : juce::Button (sentence)     { setClickingTogglesState (true); }

    int idealWidth() const      { return (int) checkBoxSize + 8 + (int) std::ceil (textWidth (getButtonText(), TextStyle::body)) + 2; }

    void paintButton (juce::Graphics& g, bool isOver, bool) override
    {
        auto area = getLocalBounds();
        const auto box = area.removeFromLeft ((int) checkBoxSize).toFloat();
        drawCheckBox (g, box, getToggleState(), isOver, isEnabled() ? color::on : color::textOff);
        g.setColour (isEnabled() ? color::text : color::textOff);
        drawText (g, getButtonText(), TextStyle::body, area.withTrimmedLeft (8));
        if (hasKeyboardFocus (false)) drawFocusRing (g, *this, box.withSizeKeepingCentre (checkBoxSize, checkBoxSize), 2.0f);
    }
};
}
