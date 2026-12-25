#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace spritz::analysis
{
/** What the four bytes at the start of an MPEG audio frame say. */
struct Mp3Header
{
    int layer = 3, channels = 2, sampleRate = 44100;
    int samples = 1152;                             // in the frame, for each channel
    int bytes = 0;                                  // of the whole frame
    bool hasChecksum = false;
    std::uint32_t kind = 0;                         // the same in all frames of a file

    /** Not for frames in "free format", at a rate that isn't in the standard's table. No encoder makes them
        unless told to, and few programs play them. */
    static std::optional<Mp3Header> at (std::span<const unsigned char>);
};

/** From the first frame of most files, which holds facts instead of sound. */
struct Mp3Info
{
    std::int64_t frames = 0;                        // 0 if it doesn't say
    int delay = 0, padding = 0;                     // samples to leave out at the start and at the end

    /** Nothing if the frame is an ordinary one. */
    static std::optional<Mp3Info> in (std::span<const unsigned char> frame, const Mp3Header&);
};

/** The part between the tags in front and behind. */
std::span<const unsigned char> withoutTags (std::span<const unsigned char> file);
}
