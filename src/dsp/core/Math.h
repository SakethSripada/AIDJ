#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace spritz::dsp
{
inline constexpr double pi = std::numbers::pi;
inline constexpr double twoPi = 2.0 * std::numbers::pi;

inline float dbToGain (float db)        { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float gain, float floorDb = -144.0f)
{
    return gain > 0.0f ? std::max (floorDb, 20.0f * std::log10 (gain)) : floorDb;
}

inline double pitchToHz (double semitones)      { return 440.0 * std::exp2 ((semitones - 69.0) / 12.0); }

/** The per-sample coefficient of a one-pole filter that covers 63% of a step in the given time. */
inline double onePoleCoefficient (double seconds, double sampleRate)
{
    return seconds > 0.0 ? 1.0 - std::exp (-1.0 / (seconds * sampleRate)) : 1.0;
}

inline bool isUsable (float x)                  { return std::isfinite (x) && std::abs (x) < 1.0e6f; }
}
