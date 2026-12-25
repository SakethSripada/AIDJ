#pragma once

#include <span>
#include <vector>

namespace spritz::analysis
{
/** How suddenly the sound gets louder, every quarter of a millisecond.

    At each moment the 3 ms that follow are compared with the 3 ms before, so the curve peaks where an
    attack begins and not where it is loudest. Kicks with a slow body and kicks with a click are measured
    alike that way, and two grids made from it line up without a flam. */
struct OnsetCurve
{
    static constexpr double rate = 4000;        // frame n is at n / rate seconds

    std::vector<float> all;                     // the attacks
    std::vector<float> kicks;                   // 0 to 1, how much bass begins around each moment

    static OnsetCurve of (std::span<const float> mono, double sampleRate);

    /** The highest point of a curve within `reach` seconds of a time, between frames too. */
    struct Peak { double seconds = 0; float height = 0; };
    static Peak peakNear (const std::vector<float>& curve, double seconds, double reach);
};
}
