#pragma once

#include "analysis/Analyzer.h"
#include "music/Track.h"
#include <juce_graphics/juce_graphics.h>
#include <vector>

/** A record collection that doesn't exist, with everything that a real one would have been analyzed to. */
namespace spritz::ui::demo
{
std::vector<std::shared_ptr<Track>> makeCollection (int count);
analysis::Waveform makeWave (const Track&);
juce::Image makeArtwork (TrackId, int size);
}
