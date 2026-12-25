#pragma once

#include "DeviceTests.h"
#include <complex>

/** Finer measurements of effects than the checks every device shares. */
namespace spritz::dsp::test
{
struct Preset
{
    std::string_view parameterId;
    float value;
};

/** A factory for the same device with other default values, so the common checks can be run
    on a mode that isn't the default. */
Factory withDefaults (Factory, std::vector<Preset>);

/** The complex gain of the left channel at each frequency, from an impulse in both channels.
    The device must be linear at its present settings and quiet after the given time. */
std::vector<std::complex<double>> transferFunction (Processor&, std::span<const double> frequencies,
                                                    double sampleRate, double seconds = 1.0);

double decibels (std::complex<double>);

/** Frequencies spaced evenly in pitch, both ends included. */
std::vector<double> logSpaced (double lowest, double highest, int count);

/** Everything in a steady sine's output except the sine itself, relative to it, in dB.
    The frequency must complete a whole number of cycles in the buffer. */
double distortionAndNoiseDb (const std::vector<float>&, double hz, double sampleRate);

/** Percent of one core used for stereo audio at 48 kHz: the fastest of several runs. */
double cpuPercent (Processor&);
}
