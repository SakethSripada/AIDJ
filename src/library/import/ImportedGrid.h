#pragma once

#include "music/BeatGrid.h"

namespace aidj::library
{
/** A grid from the beats that another program has marked. Marks that a steady tempo passes anyway are left out,
    because some programs write one for every beat. Beat 0 becomes the first downbeat of the file. */
BeatGrid gridFromMarks (std::vector<BeatGrid::Anchor>, int beatsPerBar);
}
