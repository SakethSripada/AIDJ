#pragma once

#include "dsp/control/PointCurve.h"
#include "dsp/control/TempoSync.h"
#include "dsp/core/Math.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace spritz::dsp
{
/** The lengths a synced cycle can have: those of TempoSync.h, then slower ones in bars of 4/4. */
struct LfoLength
{
    static constexpr std::array<std::string_view, 5> bars { "3 bars", "4 bars", "8 bars", "16 bars", "32 bars" };
    static constexpr auto names = []
    {
        std::array<std::string_view, noteLengthNames.size() + bars.size()> all {};
        std::copy (bars.begin(), bars.end(), std::copy (noteLengthNames.begin(), noteLengthNames.end(), all.begin()));
        return all;
    }();

    /** In quarter notes. */
    static constexpr double beats (int index)
    {
        constexpr double slower[] { 12, 16, 32, 64, 128 };
        const auto numShort = (int) noteLengthNames.size();
        return index < numShort ? noteLengthBeats (index) : slower[index - numShort];
    }
};

enum class LfoShape { sine, triangle, sawUp, sawDown, square, sampleAndHold, smoothRandom, curve };

/** What restarts the cycle. */
enum class LfoMode
{
    trigger,        // each note
    free,           // nothing: every note hears the same movement
    oneShot,        // each note, stopping at the end of one cycle
    envelope        // as oneShot, but from 0 to 1 instead of -1 to 1
};

struct LfoSettings
{
    LfoShape shape = LfoShape::sine;
    LfoMode mode = LfoMode::trigger;
    double cyclesPerSample = 0;
    double startPhase = 0;                      // 0 to 1
    double delay = 0, rise = 0;                 // samples
    double smoothing = 0;                       // time constant in samples
    const PointCurve* curve = nullptr;          // one cycle of the drawn shape, from -1 to 1
};

/** A low-frequency oscillator, evaluated at control rate. The state is small and copyable:
    copy it and advance the copy to look ahead. */
class Lfo
{
public:
    void start (std::uint64_t randomSeed);
    void advance (int samples, const LfoSettings&);

    /** As advance(), without working out the value. Call settle() before using it again. */
    void skip (int samples, const LfoSettings&);

    /** Locks the cycle to a shared position. Call it before advance() in free mode. */
    void setCycles (double totalCycles)         { cycles = totalCycles; }

    /** -1 to 1, or 0 to 1 in envelope mode. */
    float value (const LfoSettings&) const;

    /** Jumps the smoothing to the current value. */
    void settle (const LfoSettings&);

    /** The shape alone, for display and for modulation at audio rate. The seed chooses the
        random shapes' values. */
    static float shapeAt (const LfoSettings&, double cycles, std::uint64_t seed);

private:
    float raw (const LfoSettings&) const;

    double cycles = 0, age = 0;
    float smoothed = 0;
    std::uint64_t seed = 0;
};
}
