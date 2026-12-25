#include "engine/mixer/Tone.h"

namespace spritz::engine::mix
{
void Isolator::prepare (double sampleRate)
{
    crossover.prepare (sampleRate, quantum);
    crossover.setFrequencies (std::array { lowSplit, highSplit });
    crossover.reset();
}

void Isolator::reset()      { crossover.reset(); }

void Isolator::process (StereoBlock& block, Ramp low, Ramp mid, Ramp high)
{
    crossover.process (block.channels[0].data(), block.channels[1].data(), quantum);

    for (std::size_t c = 0; c < 2; ++c)
    {
        const float* lows = crossover.band (0, c);
        const float* mids = crossover.band (1, c);
        const float* highs = crossover.band (2, c);

        for (int n = 0; n < quantum; ++n)
            block.channels[c][(std::size_t) n] = lows[n] * at (low, n) + mids[n] * at (mid, n) + highs[n] * at (high, n);
    }
}

void Sweep::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    offAt = kind == Kind::highPass ? 20.0 : 20000.0;

    // Long enough for a filter that starts at 20 Hz to settle before it is heard.
    share.prepare (sampleRate, 0.02);
    reset();
}

void Sweep::reset()
{
    for (auto& s : sections) s.reset();
    share.snap (0);
    isRunning = false;
}

Sweep::Coefficients Sweep::design (double hz, double resonance) const
{
    // Two sections in a row, with the resonances of a Butterworth filter at 0. The one that rings is
    // raised until the whole filter peaks at 6 dB.
    constexpr double gentle = 0.5412, sharp = 1.3066, most = 3.7;
    const double q = sharp * std::pow (most / sharp, resonance);
    const double g = std::tan (dsp::pi * std::min (hz, 0.49 * sampleRate) / sampleRate);
    const double high = kind == Kind::highPass ? 1 : 0;
    return { dsp::StereoSection::Coefficients::fromSvf (g, 1.0 / gentle, high, 0, 1 - high),
             dsp::StereoSection::Coefficients::fromSvf (g, 1.0 / q, high, 0, 1 - high) };
}

void Sweep::process (StereoBlock& block, Ramp hz, Ramp resonance)
{
    const auto isOff = [this] (double x) { return kind == Kind::highPass ? x <= offAt : x >= offAt; };
    const bool wanted = ! (isOff (hz.start) && isOff (hz.end));

    if (! wanted && ! isRunning)
        return;

    if (! isRunning)
    {
        for (auto& s : sections) s.reset();
        current = design (hz.start, resonance.start);
        isRunning = true;
    }

    const auto wet = share.toward (wanted ? 1.0f : 0.0f);
    const double octaves = std::log2 (hz.end / hz.start);
    const bool isMoving = hz.start != hz.end || resonance.start != resonance.end;

    for (int start = 0; start < quantum; start += stride)
    {
        const double place = (double) (start + stride) / quantum;
        const auto next = isMoving ? design (hz.start * std::exp2 (octaves * place), std::lerp (resonance.start, resonance.end, (float) place))
                                   : design (hz.end, resonance.end);
        Coefficients step;

        for (std::size_t s = 0; s < step.size(); ++s)
            step[s] = (next[s] + current[s].scaled (-1)).scaled (1.0 / stride);

        for (int n = start; n < start + stride; ++n)
        {
            auto& left = block.channels[0][(std::size_t) n];
            auto& right = block.channels[1][(std::size_t) n];
            dsp::Double2 y (left, right);

            for (std::size_t s = 0; s < sections.size(); ++s)
            {
                current[s] = current[s] + step[s];
                y = sections[s].process (y, current[s]);
            }

            const float amount = at (wet, n);
            left += amount * ((float) y.first() - left);
            right += amount * ((float) y.second() - right);
        }

        current = next;
    }

    if (! wanted && wet.end == 0)
        isRunning = false;
}

void Tone::prepare (double sampleRate)
{
    isolator.prepare (sampleRate);
    highPass.prepare (sampleRate);
    lowPass.prepare (sampleRate);
}

void Tone::reset()
{
    isolator.reset();
    highPass.reset();
    lowPass.reset();
}

void Tone::process (StereoBlock& block, const std::array<Ramp, numDeckParams>& params)
{
    const auto get = [&] (DeckParam p) { return params[(std::size_t) p]; };
    isolator.process (block, get (DeckParam::low), get (DeckParam::mid), get (DeckParam::high));
    highPass.process (block, get (DeckParam::highPass), get (DeckParam::resonance));
    lowPass.process (block, get (DeckParam::lowPass), get (DeckParam::resonance));
}
}
