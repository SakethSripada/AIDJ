#include "dsp/delay/Diffuser.h"

namespace spritz::dsp
{
namespace
{
/** Bit i is set where lane i changes sign in that step. Any irregular choice works; without
    flips the first echoes of every step would all add up in the same lane. */
constexpr std::array<unsigned, Diffuser::numSteps> flips { 0x9a56, 0x65c9, 0x3b1a, 0xc72d };
}

void Diffuser::prepare (const std::array<int, numSteps>& longest)
{
    for (std::size_t s = 0; s < numSteps; ++s)
        for (auto& line : lines[s])
            line.prepare (longest[s] + gridSize);
}

void Diffuser::restart()
{
    gains = gainGoals;
    angle = angleGoal;
    updateMix();
}

void Diffuser::updateMix()
{
    tangent = std::tan (angle);
    mixGain = std::pow (std::cos (angle), 4.0f);
}

void Diffuser::setAmount (float amount)     { angleGoal = amount * (float) (pi / 4.0); }

void Diffuser::setLosses (const DecayTimes& decay, const Lengths& lengths, double sampleRate)
{
    for (std::size_t s = 0; s < numSteps; ++s)
        for (std::size_t i = 0; i < numLanes; ++i)
            gainGoals[s][i] = (float) decay.gainFor (lengths[s][i] / sampleRate) * ((flips[s] >> i) & 1u ? -1.0f : 1.0f);
}

void Diffuser::glide (float coefficient)
{
    for (std::size_t s = 0; s < numSteps; ++s)
        for (std::size_t i = 0; i < numLanes; ++i)
            gains[s][i] += (gainGoals[s][i] - gains[s][i]) * coefficient;

    if (angle != angleGoal)
    {
        angle += (angleGoal - angle) * coefficient;

        if (std::abs (angle - angleGoal) < 1.0e-5f)
            angle = angleGoal;

        updateMix();
    }
}

void Diffuser::process (LaneBlock& block, GridSpan span, const Lengths& now, const Lengths& next, const LengthFade& fade)
{
    for (std::size_t s = 0; s < numSteps; ++s)
    {
        for (std::size_t i = 0; i < numLanes; ++i)
        {
            auto& line = lines[s][i];
            auto& lane = block[i];
            line.push (lane.data(), span.count);

            const float gain = gains[s][i] * mixGain;
            const float* a = line.run (now[s][i] + span.count - 1);

            if (fade.active)
            {
                const float* b = line.run (next[s][i] + span.count - 1);

                for (int n = 0; n < span.count; ++n)
                    lane[(std::size_t) n] = gain * (a[n] + fade.weight (span.offset + n) * (b[n] - a[n]));
            }
            else
            {
                for (int n = 0; n < span.count; ++n)
                    lane[(std::size_t) n] = gain * a[n];
            }
        }

        rotateLanes (block, span.count, tangent);
    }
}
}
