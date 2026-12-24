#pragma once

#include "music/Track.h"
#include <string>

namespace aidj::plan
{
/** The same for every version of a song: its artist and title without "(Extended Mix)", "- Instrumental" and
    the like. Nothing if there is no title. */
std::string songOf (const Track&);
}
