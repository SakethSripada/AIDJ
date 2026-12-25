#pragma once

#include "ui/support/Hint.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
/** A push button or toggle with an icon, a word or both. Active toggles turn bone. */
class Button : public juce::Button, public HintSource
{
public:
    enum class Face { solid, ghost };           // ghost shows its face only under the pointer

    Button (juce::String name, Icon, juce::String label = {}, Face = Face::ghost);

    void setLabel (juce::String l)          { label = std::move (l); setTitle (label); repaint(); }
    void setIcon (Icon i)                   { if (std::exchange (icon, i) != i) repaint(); }
    void setIconSize (float s)              { iconSize = s; repaint(); }
    void setIconAfterLabel (bool a)         { isIconLast = a; repaint(); }     // for a chevron that says a menu opens
    void setFilledIcon (bool f)             { filled = f; repaint(); }
    void setIconColor (juce::Colour c)      { iconColor = c; repaint(); }
    void setOnColor (juce::Colour c)        { onColor = c; repaint(); }

    /** Why the button can't be used, shown in the hint bar while it is disabled. */
    void setReasonWhenDisabled (juce::String r)     { reason = std::move (r); }

    /** A sentence for the hint bar, where the name of the button doesn't say enough. */
    void setHint (juce::String h)                   { hint = std::move (h); }

    int idealWidth() const;

    void paintButton (juce::Graphics&, bool isOver, bool isDown) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Icon icon;
    juce::String label, reason, hint;
    Face face;
    float iconSize = 14.0f;
    bool filled = false, isIconLast = false;
    juce::Colour iconColor, onColor = color::on;
};

/** The ring that marks keyboard focus, for controls that draw it inside their own area. Mouse
    clicks don't show it. Buttons, dropdowns and knobs have theirs around them, from
    LookAndFeel; a component asks for that with setHasFocusOutline (true). */
void drawFocusRing (juce::Graphics&, const juce::Component&, juce::Rectangle<float> around, float radius = size::radiusControl);
}
