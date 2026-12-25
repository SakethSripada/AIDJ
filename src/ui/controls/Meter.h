#pragma once

#include "ui/theme/Theme.h"

namespace spritz::ui
{
/** How a level falls and how long its peak stays, worked out from time and not from frames. */
struct Ballistics
{
    float level = -100.0f, peak = -100.0f;

    /** Gives the loudest sample since the last call, in decibels. */
    void update (float newLevel, double seconds);
    bool isSilent() const               { return level <= -99.0f && peak <= -99.0f; }

private:
    double lastTime = 0.0, peakTime = 0.0;
};

/** Fills a bar up to a level in the three ranges of the meter, with a line at the peak. */
void drawMeterBar (juce::Graphics&, juce::Rectangle<float> area, float level, float peak, bool isVertical);

/** The pixels from the quiet end that a bar covers; two bars that agree here look the same. */
int meterPixels (float db, int length);
}
