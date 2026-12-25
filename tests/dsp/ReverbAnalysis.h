#pragma once

#include "DeviceTests.h"

/** Measurements on the impulse response of a reverb. */
namespace spritz::dsp::test
{
/** Seconds to fall by 60 dB in the octave around a frequency, from the slope between -5 and
    -35 dB of the backward-integrated energy. */
double reverbTime (const std::vector<float>& response, double centerHz, double sampleRate);

/** Abel and Huang's echo density around each millisecond: near 0 for a few separate echoes
    and 1 for a response as dense as noise. Returns the first time in seconds that it
    reaches `density`. */
double timeToEchoDensity (const std::vector<float>& response, double density, double sampleRate);

/** The most any one frequency between 100 Hz and 10 kHz sticks out above the average of the
    third of an octave around it, in dB. Perfect noise gives about 8 dB by chance. The spectra
    of the two channels are averaged: a resonance shows in both, while a chance peak doesn't.
    The length must be a power of two. */
double strongestResonanceDb (std::span<const float> left, std::span<const float> right, double sampleRate);

double rms (std::span<const float>);
double correlation (std::span<const float> a, std::span<const float> b);
}
