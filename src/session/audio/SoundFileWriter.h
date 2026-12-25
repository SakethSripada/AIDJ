#pragma once

#include "base/Result.h"
#include <cstdint>
#include <memory>
#include <string>

namespace spritz::session
{
/** Writes stereo sound of any length with 24 bits, as WAV or FLAC by the name's ending. A WAV becomes RF64
    where 4 GB are not enough. */
class SoundFileWriter
{
public:
    virtual ~SoundFileWriter() = default;

    /** Never replaces a file. */
    static Result<std::unique_ptr<SoundFileWriter>> create (const std::string& file, double sampleRate);

    virtual Status write (const float* left, const float* right, int frames) = 0;

    /** Makes what is on the disk so far a file that plays, in case the program doesn't get to finish(). */
    virtual Status secure() = 0;
    virtual Status finish() = 0;
};
}
