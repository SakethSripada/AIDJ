#pragma once

#include "engine/deck/Course.h"
#include "media/PcmAsset.h"
#include <array>
#include <vector>

namespace spritz::engine
{
inline constexpr int maxChannels = numStems * 2;

/** A buffer for each channel of each stem. */
using ChannelPointers = std::array<float*, maxChannels>;

/** Reads the tape. Where it jumps, both sides are crossfaded so that the fade ends at the seam and
    the first beat after it is whole. */
class TapeReader
{
public:
    static constexpr int longestFade = 1024;

    TapeReader();

    /** Fills two channels for each stem of the sound. False if a part of it wasn't in memory. */
    bool read (const Course&, const PcmAsset&, Frame start, int frames, const ChannelPointers& out) noexcept;

    /** Whether the sound of one frame of the tape is in memory. */
    bool isResident (const Course&, const PcmAsset&, Frame tape) noexcept;

private:
    struct Seam
    {
        const PcmAsset* asset = nullptr;
        Frame end = 0, offset = 0, nextOffset = 0;
        float likeness = 0;
    };

    float likenessAt (const PcmAsset&, const Piece&) noexcept;

    std::array<std::vector<float>, 4> scratch;
    Seam lastSeam;
};
}
