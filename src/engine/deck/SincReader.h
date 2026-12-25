#pragma once

#include "engine/deck/TapeReader.h"
#include <span>

namespace spritz::engine
{
/** Reads sound between its samples, at any speed. */
namespace sinc
{
    /** The longest kernel, and so how much more is read than is asked for. */
    inline constexpr int longest = 256;

    /** Builds the shared tables, which takes some milliseconds. */
    void prepare();

    /** The kernels come in steps of a quarter of an octave of speed, up to eight times. */
    int bankFor (double rate);
    /** How far from a position a kernel reaches. */
    int reachOf (int bank);

    /** `in` starts at the frame `firstRead`. With `mixIn` the output fades from what it holds to the new. */
    void read (int bank, std::span<const double> positions, Frame firstRead, const ChannelPointers& in, int channels,
               const ChannelPointers& out, bool mixIn = false) noexcept;
}
}
