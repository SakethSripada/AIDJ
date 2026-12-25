#include "Format.h"

namespace spritz::ui
{
juce::String minus()    { return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")); }

juce::String timeText (double seconds)
{
    const int whole = (int) std::max (0.0, seconds), hours = whole / 3600, minutes = whole / 60 % 60;
    const auto rest = juce::String (whole % 60).paddedLeft ('0', 2);
    return hours > 0 ? juce::String (hours) + ":" + juce::String (minutes).paddedLeft ('0', 2) + ":" + rest
                     : juce::String (minutes) + ":" + rest;
}

juce::String timeLeftText (double seconds)      { return minus() + timeText (std::ceil (seconds - 0.001)); }
juce::String bpmText (double bpm)               { return bpm > 0.0 ? juce::String (bpm, 1) : juce::String ("--"); }

juce::String percentText (double rate)
{
    const auto percent = std::round ((rate - 1.0) * 1000.0) / 10.0;
    return (percent < 0.0 ? minus() : percent > 0.0 ? juce::String ("+") : juce::String()) + juce::String (std::abs (percent), 1) + "%";
}

juce::String barText (double beat)
{
    const auto whole = (juce::int64) std::floor (beat + 1.0e-6);
    const auto bar = (juce::int64) std::floor ((double) whole / 4.0);
    const auto shown = bar >= 0 ? juce::String (bar + 1) : minus() + juce::String (-bar);      // there is no bar 0
    return shown + "." + juce::String (whole - bar * 4 + 1);
}

juce::String countText (int n, const char* one, const char* many)      { return juce::String (n) + " " + (n == 1 ? one : many); }
juce::String shortBeatsText (int power)         { return power >= 0 ? juce::String (1 << power) : "1/" + juce::String (1 << -power); }
juce::String beatsText (int power)              { return shortBeatsText (power) + (power > 0 ? " beats" : " beat"); }

juce::String distanceText (double beats)
{
    if (beats < 0.5) return "now";
    if (beats < 4.0) return "in " + countText (juce::roundToInt (std::ceil (beats - 0.01)), "beat", "beats");
    return "in " + countText (juce::roundToInt (beats / 4.0), "bar", "bars");
}
}
