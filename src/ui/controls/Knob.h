#pragma once

#include "ui/controls/ValueControl.h"
#include "ui/theme/FocusShape.h"

namespace spritz::ui
{
/** A knob with an arc that says how far from its resting place it is, and by its color who holds it. */
class Knob final : public ValueControl, public FocusShape
{
public:
    enum class Size { small = 24, medium = 28 };

    Knob (ValueSpec, Size = Size::small, bool startsInMiddle = false);

    void paint (juce::Graphics&) override;
    Shape focusShape() const override;

private:
    Size knobSize;
    bool isBipolar;
};
}
