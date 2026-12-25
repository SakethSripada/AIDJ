#pragma once

#include "ui/theme/Icons.h"

namespace spritz::ui
{
/** The small hand beside a control that a person holds against the plan. */
inline void drawHoldMark (juce::Graphics& g, juce::Point<float> center)
{
    g.setColour (color::on);
    drawIcon (g, Icon::hand, juce::Rectangle<float> (10.0f, 10.0f).withCentre (center), 10.0f);
}
}
