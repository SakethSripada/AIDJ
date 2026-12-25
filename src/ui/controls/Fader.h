#pragma once

#include "ui/controls/ValueControl.h"

namespace spritz::ui
{
/** A rail with a cap: the faders of the mixer, the crossfader and the pitch faders. Pointer and cap
    move together; clicking the rail does nothing. */
class Fader final : public ValueControl
{
public:
    enum class Direction { horizontal, vertical };

    Fader (ValueSpec, Direction);

    static constexpr int capLength = 20, capThickness = 22;       // along the rail and across it

    /** Lines beside the rail, as many as this with one at each end. */
    void setTicks (int count)                   { ticks = count; repaint(); }

    void resized() override;
    void paint (juce::Graphics&) override;
    bool dragsHorizontally() const override     { return direction == Direction::horizontal; }

private:
    Direction direction;
    int ticks = 0;
};
}
