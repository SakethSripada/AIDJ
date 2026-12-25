#pragma once

#include "ui/Source.h"

namespace spritz::ui
{
/** Opens the microphone, or closes it. */
void switchMicrophone (Source&, bool on);

/** What belongs to no knob of the mixer: how the crossfader cuts, what the headphones hear, the microphone, and
    putting everything back. For the mixer and for the menu of the window. */
juce::PopupMenu mixerMenu (Source&);
juce::PopupMenu microphoneMenu (Source&);
}
