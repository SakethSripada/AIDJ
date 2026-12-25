#pragma once

#include "library/Library.h"

namespace spritz::library
{
/** Reads "database V2" and the crates in a folder that is called _Serato_. Serato 4 still writes them, each time
    it is closed. Cues aren't in there but in the audio files, see SeratoTags.h. */
Result<Collection> readSeratoFolder (const std::string& folder);

/** Reads master.sqlite or root.sqlite of Serato 4, from a copy, because even reading can leave files next to it. */
Result<Collection> readSeratoSqlite (const std::string& file);

/** "06:22.93" or "1:06:22" in seconds. */
double secondsFromClock (std::string_view);
}
