#include "Meter.h"
#include "ui/controls/LevelScale.h"
#include "ui/theme/Surface.h"

namespace spritz::ui
{
namespace
{
constexpr double fallPerSecond = 24.0, peakHold = 1.5;

/** The meter leaves out the part of the fader's travel below -60 dB. */
float place (float db)
{
    constexpr auto floor = LevelScale::fractionOf (-60.0);
    return (float) juce::jlimit (0.0, 1.0, (LevelScale::fractionOf (db) - floor) / (1.0 - floor));
}

juce::Colour colorAt (float db)     { return db >= 0.0f ? color::meterHigh : db > -6.0f ? color::meterMid : color::meterLow; }
}

void Ballistics::update (float newLevel, double seconds)
{
    const auto elapsed = juce::jlimit (0.0, 0.5, seconds - lastTime);
    lastTime = seconds;
    level = juce::jmax (newLevel, level - (float) (elapsed * fallPerSecond));

    if (level >= peak)
    {
        peak = level;
        peakTime = seconds;
    }
    else if (seconds - peakTime > peakHold)
    {
        peak = juce::jmax (level, peak - (float) (elapsed * fallPerSecond));
    }

    if (level < -60.0f) level = -100.0f;
    if (peak < -60.0f) peak = -100.0f;
}

int meterPixels (float db, int length)      { return juce::roundToInt (place (db) * (float) length); }

void drawMeterBar (juce::Graphics& g, juce::Rectangle<float> area, float level, float peak, bool isVertical)
{
    const auto length = isVertical ? area.getHeight() : area.getWidth();
    const auto radius = juce::jmin (1.5f, (isVertical ? area.getWidth() : area.getHeight()) / 2.0f);
    fillRounded (g, area, color::deep, radius);

    // Only the ends of the bar are round. The level itself ends straight, so that a view can
    // repaint just the pixels it moved over.
    const auto fill = [&] (float from, float to, juce::Colour c)
    {
        const auto a = std::round (from * length), b = std::round (to * length);
        if (b <= a) return;
        const auto first = isVertical ? bottomCorners : leftCorners, last = isVertical ? topCorners : rightCorners;
        fillRounded (g, isVertical ? area.withTop (area.getBottom() - b).withHeight (b - a) : area.withX (area.getX() + a).withWidth (b - a), c, radius,
                     (Corners) ((a <= 0.0f ? first : noCorners) | (b >= length ? last : noCorners)));
    };

    fill (0.0f, place (juce::jmin (level, -6.0f)), color::meterLow);
    if (level > -6.0f) fill (place (-6.0f), place (juce::jmin (level, 0.0f)), color::meterMid);
    if (level > 0.0f)  fill (place (0.0f), place (level), color::meterHigh);

    if (peak > -60.0f)
    {
        const auto line = 1.0f / juce::jmax (1.0f, length);
        fill (juce::jmax (0.0f, place (peak) - line), juce::jmax (line, place (peak)), colorAt (peak));
    }
}
}
