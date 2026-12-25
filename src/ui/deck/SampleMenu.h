#pragma once

#include "ui/Source.h"

namespace spritz::ui
{
/** Asks for a sound on the disk and calls back with its path, unless it is cancelled. */
using ChooseSound = std::function<void (std::function<void (std::string)>)>;

/** What a pad of the sampler plays and how, and what can be laid on it. */
void openSampleMenu (juce::Component& owner, Source&, int deck, int slot, const ChooseSound&, juce::Rectangle<int> beside);

/** Lays a file on a pad, named after it. */
void putFile (Source&, int slot, const std::string& path);
}
