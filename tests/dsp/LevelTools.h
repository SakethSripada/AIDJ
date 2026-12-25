#pragma once

#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include <ctime>
#include <initializer_list>

/** Small helpers for testing devices that change level. */
namespace spritz::dsp::test
{
inline std::unique_ptr<Processor> preparedWith (const Factory& create, std::initializer_list<Setting> settings, Setup setup = {})
{
    auto device = create();
    for (auto& s : settings)
        set (*device, s.id, s.value);
    device->prepare (setup);
    device->reset();
    return device;
}

inline Stereo delayedBy (const Stereo& input, int samples)
{
    Stereo result (input.size());
    std::copy (input.left.begin(), input.left.end() - samples, result.left.begin() + samples);
    std::copy (input.right.begin(), input.right.end() - samples, result.right.begin() + samples);
    return result;
}

inline Stereo scaled (Stereo s, float gain)
{
    for (auto* side : { &s.left, &s.right })
        for (auto& x : *side)
            x *= gain;
    return s;
}

/** The mean level of the left channel between two times, in dB. */
inline double rmsDb (const Stereo& s, double from, double to, double rate = 48000)
{
    double sum = 0;
    const auto start = (std::size_t) (from * rate), end = (std::size_t) (to * rate);
    for (auto i = start; i < end; ++i)
        sum += (double) s.left[i] * s.left[i];
    return 10.0 * std::log10 (std::max (sum / (double) (end - start), 1.0e-20));
}

/** The time the last sample is louder than a level, in seconds; 0 if none is. */
inline double lastAbove (const Stereo& s, float db, double rate = 48000)
{
    for (auto i = s.size(); i-- > 0;)
        if (std::max (std::abs (s.left[i]), std::abs (s.right[i])) > dbToGain (db))
            return (double) i / rate;
    return 0;
}

/** Share of one core that a device takes on noise. */
inline double costOf (Processor& device, double seconds = 4)
{
    auto audio = noise (0.25f, (std::size_t) (seconds * 48000));
    const auto start = std::clock();
    run (device, audio, 512);
    return (double) (std::clock() - start) / CLOCKS_PER_SEC / seconds;
}
}
