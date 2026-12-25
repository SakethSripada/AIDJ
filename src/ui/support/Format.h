#pragma once

#include <juce_core/juce_core.h>

/** Numbers as they are written everywhere in the window. */
namespace spritz::ui
{
juce::String minus();                                   // the sign, not a hyphen

juce::String timeText (double seconds);                 // "4:05", or "1:02:09"
juce::String timeLeftText (double seconds);             // with the sign before it
juce::String bpmText (double bpm);                      // "126.0", and "--" for none
juce::String percentText (double rate);                 // of a pitch fader: 1.008 is "+0.8%"
juce::String barText (double beat);                     // of a beat from 0: "17.3" for the third of bar 17
juce::String countText (int, const char* one, const char* many);
juce::String beatsText (int power);                     // the size of a loop: "4 beats", "1/2 beat"
juce::String shortBeatsText (int power);                // "4", "1/2"
/** How far away something is, in the unit that a DJ counts in: "in 3 bars", "in 2 beats", "now". */
juce::String distanceText (double beats);
}
