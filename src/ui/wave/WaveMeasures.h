#pragma once

#include <juce_core/juce_core.h>

/** Measures that the painting of the wave zone shares between its files. */
namespace spritz::ui::wave
{
constexpr int laneForNames = 80, moveBar = 13, handle = 9;

/** Lines are whole pixels of the screen, and one of ours or more. */
inline int lineWidth (float scale, float wanted = 1.0f)     { return juce::jmax (1, juce::roundToInt (wanted * scale)); }

/** Every how many bars there is room for a number. */
inline int barStep (double pixelsPerBar, double wanted)
{
    int step = 1;
    while (pixelsPerBar * step < wanted) step *= 2;
    return step;
}
}
