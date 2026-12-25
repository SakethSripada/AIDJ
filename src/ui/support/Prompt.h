#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** Asks for a name or another line of text in a small box under the pointer, or in the middle of the owner. Escape and
    clicking elsewhere leave things as they were. */
void askForText (juce::Component& owner, const juce::String& title, const juce::String& current, std::function<void (juce::String)> done, int width = 240);
}
