#pragma once

#include "ui/theme/Theme.h"

namespace spritz::ui
{
/** For a control whose focus ring should follow something other than its bounds, such as the
    circle of a knob. Others get a ring with the corners of a button. */
struct FocusShape
{
    struct Shape { juce::Rectangle<int> area; float radius; };

    virtual ~FocusShape() = default;
    virtual Shape focusShape() const = 0;
};

/** Where the ring around a control goes, in the coordinates of its parent. It lies just outside,
    but the parent can't show more than its own area: where a control fills that, the ring moves
    inward as a whole and keeps its shape. */
FocusShape::Shape focusRingAround (const juce::Component&);
}
