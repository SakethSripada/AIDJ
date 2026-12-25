#pragma once

#include "music/Track.h"
#include <memory>
#include <span>
#include <vector>

/** How what is known about a track is written into the database. Each kind begins with the number of its
    format. What can't be read, because it is damaged or from a newer version, counts as not there. */
namespace spritz::library
{
using Bytes = std::vector<unsigned char>;

/** About 1 KB for a usual track: energies are kept to 1/4096, the activity of stems to 1/255. */
Bytes pack (const TrackAnalysis&);
std::shared_ptr<const TrackAnalysis> unpackAnalysis (std::span<const unsigned char>);

Bytes pack (const std::vector<Cue>&);
std::vector<Cue> unpackCues (std::span<const unsigned char>);

Bytes pack (const BeatGrid&);                   // empty if no beats are known
BeatGrid unpackGrid (std::span<const unsigned char>);
}
