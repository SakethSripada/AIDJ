#pragma once

#include "InputFile.h"

namespace spritz::analysis
{
/** Every AAC encoder puts a thousand samples or more in front of the music. An MP4 file says how many, in an edit
    list or in a comment that iTunes invented. Media Foundation plays them all the same. */
struct Mp4Trim
{
    double delay = 0;               // seconds to leave out at the start
    std::int64_t frames = 0;        // how long the music is, 0 if it isn't said

    static Mp4Trim of (InputFile&);
};
}
