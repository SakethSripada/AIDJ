#include "PressButton.h"

namespace spritz::ui
{
PressButton::PressButton (juce::String name, juce::String l, TextStyle s) : label (std::move (l)), style (s)
{
    setName (name);
    setTitle (name);
    setMouseClickGrabsKeyboardFocus (false);
}

void PressButton::setLabel (const juce::String& l)      { if (label != l) { label = l; repaint(); } }
void PressButton::setLit (bool l)                       { if (std::exchange (lit, l) != l) repaint(); }

void PressButton::setIcon (Icon i, bool filled)
{
    icon = i;
    isFilled = filled;
    repaint();
}

void PressButton::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const bool isOver = isMouseOver() && isEnabled();

    if (lit)                    drawRaised (g, area, isEnabled() ? shade::onFace : Shade (color::onButOff (color::on)), size::radiusControl);
    else if (isHeld)            drawSunk (g, area, size::radiusControl, shade::facePress.top);
    else if (! isEnabled())     fillRounded (g, area.withTrimmedBottom (1.0f), shade::faceOff.top, size::radiusControl);
    else if (isQuiet)           drawSunk (g, area, size::radiusControl, isOver ? color::wellHover : color::well);
    else                        drawRaised (g, area, isOver ? shade::faceHover : shade::face, size::radiusControl);

    g.setColour (lit ? color::ink : isEnabled() ? (isQuiet && ! isOver ? color::text2 : color::text) : color::textOff);
    if (icon != Icon::none) drawIcon (g, icon, area, 14.0f, isFilled);
    else                    drawText (g, label, style, getLocalBounds(), juce::Justification::centred);
}

void PressButton::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;

    if (e.mods.isPopupMenu())
    {
        if (onMenu) onMenu();
        return;
    }

    isHeld = true;
    repaint();
    if (onPress) onPress();
}

void PressButton::mouseUp (const juce::MouseEvent&)
{
    if (! std::exchange (isHeld, false)) return;
    repaint();
    if (onRelease) onRelease();
}

Hint PressButton::hintAt (juce::Point<int>, juce::ModifierKeys)     { return { hint.isEmpty() ? getName() : hint, {} }; }
}
