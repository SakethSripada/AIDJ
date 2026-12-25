#include "dsp/devices/reverb/EarlyReflections.h"

namespace spritz::dsp::reverb
{
namespace
{
/** Bit i is set where tap i is inverted. Mixed signs keep the taps from coloring the bass. */
constexpr std::array<unsigned, 2> inverted { 0x5a6, 0x96c };
}

void EarlyReflections::prepare (double rate)
{
    sampleRate = rate;
    lengths.prepare (rate, 0.1);
    double longest = 0;

    for (auto m : { Mode::room, Mode::hall, Mode::plate, Mode::ambient })
        longest = std::max (longest, spaceFor (m).lastReflection);

    for (auto& line : lines)
        line.prepare ((int) (longest * largestSize * rate) + 2 * gridSize);
}

void EarlyReflections::reset()
{
    for (auto& line : lines)
        line.reset();

    lengths.snap();
    updateGains();
    gains = goals;
}

void EarlyReflections::setSpace (Mode mode, double size)    { lengths.request (earlyLengths (mode, size, sampleRate)); }

void EarlyReflections::setDecay (const DecayTimes& times)
{
    decay = times;
    updateGains();
}

void EarlyReflections::updateGains()
{
    const auto& taps = lengths.latest().taps;

    for (std::size_t side = 0; side < 2; ++side)
    {
        const double first = std::max (1, taps[side][0]);
        double power = 0;

        for (std::size_t i = 0; i < earlyTapsPerSide; ++i)
        {
            const double gain = std::pow (first / std::max (1, taps[side][i]), 0.4);
            power += gain * gain;
            goals[side][i] = (float) (gain * decay.gainFor (taps[side][i] / sampleRate) * ((inverted[side] >> i) & 1u ? -1.0 : 1.0));
        }

        for (auto& gain : goals[side])
            gain *= (float) (1.0 / std::sqrt (power));
    }
}

void EarlyReflections::beginGrid (float coefficient)
{
    if (lengths.beginGrid())
        updateGains();

    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < earlyTapsPerSide; ++i)
            gains[side][i] += (goals[side][i] - gains[side][i]) * coefficient;
}

void EarlyReflections::process (const float* left, const float* right, float* outLeft, float* outRight, GridSpan span)
{
    lines[0].push (left, span.count);
    lines[1].push (right, span.count);
    float* outputs[] { outLeft, outRight };

    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < earlyTapsPerSide; ++i)
        {
            // Every third reflection crosses the room, so a hard-panned sound isn't stuck on one side.
            const auto& line = lines[i % 3 == 2 ? 1 - side : side];
            const float gain = gains[side][i];
            const float* a = line.run (lengths.now.taps[side][i] + span.count - 1);
            const float* b = line.run (lengths.next.taps[side][i] + span.count - 1);

            for (int n = 0; n < span.count; ++n)
                outputs[side][n] += gain * (lengths.fade.active ? a[n] + lengths.fade.weight (span.offset + n) * (b[n] - a[n]) : a[n]);
        }
}
}
