#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::app
{
/** Gives the system's title bar the color of the window below it. Does nothing where the system has no way to. */
#if JUCE_MAC
void matchTitleBar (juce::Component& window, juce::Colour);
#else
inline void matchTitleBar (juce::Component&, juce::Colour) {}
#endif
}
