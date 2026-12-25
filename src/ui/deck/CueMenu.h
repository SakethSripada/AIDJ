#pragma once

#include "ui/Source.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** The hot cue in a slot of a track, or null. */
const Cue* cueIn (const TrackRef&, int slot);
juce::Colour colorOf (const Cue&);
juce::String letterOf (int slot);               // "A" for 0

/** Names, colors and deletes a hot cue, from its pad or its flag in the waves. */
void openCueMenu (juce::Component& owner, Source&, int deck, int slot, juce::Rectangle<int> besideOnScreen);

/** Puts a named cue at the start of each part of the track that has none yet, as far as there are free pads: the drops
    and breaks first, because those are what somebody jumps to. The cues that are there stay as they are. */
void placeCues (Source&, int deck);
/** Gives the pads to the cues in the order in which they come. */
void sortCues (Source&, int deck);

/** Changes one cue of the track on a deck. */
void changeCue (Source&, int deck, int slot, const std::function<void (Cue&)>&);
}
