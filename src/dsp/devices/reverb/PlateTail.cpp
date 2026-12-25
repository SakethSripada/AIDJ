#include "dsp/devices/reverb/PlateTail.h"
#include "dsp/devices/reverb/ReverbSpaces.h"

namespace spritz::dsp::reverb
{
namespace
{
// All lengths are from the paper, in samples at its 29761 Hz.
constexpr double paperRate = 29761.0;
constexpr std::array<std::array<double, 4>, 2> loopLengths {{ { 672, 4453, 1800, 3720 }, { 908, 4217, 2656, 3163 } }};

/** Milliseconds. Different on each side, so the two never line up. */
constexpr std::array<std::array<double, 8>, 2> inputLengths
{{
    { 0.83, 1.37, 2.11, 3.13, 4.07, 5.51, 7.43, 10.1 },
    { 0.97, 1.27, 2.29, 2.87, 4.37, 5.17, 7.79, 9.61 },
}};

constexpr float tapLevel = 0.6f;

/** Where an output listens: which half and delay of the loop, and how far along it. */
struct Tap { std::size_t half, stage; double position; float sign; };

constexpr std::array<std::array<Tap, 7>, 2> tapPositions
{{
    {{ { 1, 1, 266, 1 }, { 1, 1, 2974, 1 }, { 1, 2, 1913, -1 }, { 1, 3, 1996, 1 }, { 0, 1, 1990, -1 }, { 0, 2, 187, -1 }, { 0, 3, 1066, -1 } }},
    {{ { 0, 1, 353, 1 }, { 0, 1, 3627, 1 }, { 0, 2, 1228, -1 }, { 0, 3, 2673, 1 }, { 1, 1, 2111, -1 }, { 1, 2, 335, -1 }, { 1, 3, 121, -1 } }},
}};
}

PlateTail::Lengths PlateTail::lengthsFor (double size) const
{
    const auto scaled = [&] (double length) { return (int) std::lround (length * size * sampleRate / paperRate); };
    Lengths result;


    for (std::size_t side = 0; side < 2; ++side)
    {
        for (std::size_t i = 0; i < numInputs; ++i)
            result.input[side][i] = primeFrom ((int) (inputLengths[side][i] * 0.001 * size * sampleRate));

        for (std::size_t i = 0; i < numStages; ++i)
            result.loop[side][i] = primeFrom (scaled (loopLengths[side][i]));

        for (std::size_t i = 0; i < numTaps; ++i)
            result.taps[side][i] = scaled (tapPositions[side][i].position);
    }

    return result;
}

void PlateTail::prepare (double rate)
{
    sampleRate = rate;
    lengths.prepare (rate, 0.1);
    const auto longest = lengthsFor (largestSize);

    for (std::size_t side = 0; side < 2; ++side)
    {
        for (std::size_t i = 0; i < numInputs; ++i)
            halves[side].inputLines[i].prepare (longest.input[side][i] + gridSize);

        for (std::size_t i = 0; i < numStages; ++i)
            halves[side].lines[i].prepare (longest.loop[side][i] + (int) (0.002 * rate));
    }
}

void PlateTail::restart()
{
    lengths.snap();
    updateDecay();
    filters.reset();
    tapGains = tapGoals;
    diffusion = diffusionGoal;
    depth = depthGoal;

    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& half = halves[side];
        half.inputGains = half.inputGoals;
        half.gains = half.gainGoals;
        half.firstOutput = half.secondOutput = 0;
        half.lfo.reset ((std::uint32_t) side + 101);
        half.extraStart = depth * half.lfo.value();
        half.extraStep = 0;
    }
}

void PlateTail::setSize (double size)       { lengths.request (lengthsFor (size)); }

void PlateTail::setDecay (const DecayTimes& times, bool frozen)
{
    decay = times;
    isFrozen = frozen;
    updateDecay();
}

void PlateTail::setModulation (double hz, double depthSamples)
{
    cyclesPerGrid = (float) (hz * gridSize / sampleRate);
    depthGoal = depthSamples;
}

void PlateTail::updateDecay()
{
    const auto& set = lengths.latest();
    const auto gainOver = [&] (int samples) { return isFrozen ? 1.0f : (float) decay.gainFor (samples / sampleRate); };
    std::array<int, 4> filtered {};

    for (std::size_t side = 0; side < 2; ++side)
    {
        for (std::size_t i = 0; i < numInputs; ++i)
            halves[side].inputGoals[i] = (float) decay.gainFor (set.input[side][i] / sampleRate);

        for (std::size_t i = 0; i < numStages; ++i)
        {
            filtered[2 * side + i / 2] += set.loop[side][i];
            halves[side].gainGoals[i] = gainOver (set.loop[side][i]);
        }

        for (std::size_t i = 0; i < numTaps; ++i)
            tapGoals[side][i] = tapPositions[side][i].sign * gainOver (set.taps[side][i]);
    }

    if (isFrozen)
    {
        filters.setLossless();
        return;
    }

    // The delays take care of the middle of the spectrum, so the filters only add the
    // difference for lows and highs, each for one delay and the all-pass before it.
    filters.setDecay (decay, filtered, {}, sampleRate);
}

void PlateTail::beginGrid (float coefficient)
{
    if (lengths.beginGrid())
        updateDecay();

    filters.glide (coefficient);
    diffusion += (diffusionGoal - diffusion) * coefficient;
    depth += (depthGoal - depth) * coefficient * 0.1;

    if (std::abs (depthGoal - depth) < 1.0e-3)
        depth = depthGoal;

    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& half = halves[side];

        for (std::size_t i = 0; i < numStages; ++i)
        {
            half.gains[i] += (half.gainGoals[i] - half.gains[i]) * coefficient;

            if (std::abs (half.gains[i] - half.gainGoals[i]) < 1.0e-6f)
                half.gains[i] = half.gainGoals[i];
        }

        for (std::size_t i = 0; i < numInputs; ++i)
            half.inputGains[i] += (half.inputGoals[i] - half.inputGains[i]) * coefficient;

        for (std::size_t i = 0; i < numTaps; ++i)
            tapGains[side][i] += (tapGoals[side][i] - tapGains[side][i]) * coefficient;

        half.extraStart += half.extraStep * gridSize;
        half.extraStep = (depth * half.lfo.advance (cyclesPerGrid) - half.extraStart) / gridSize;

        if (depth == 0.0 && std::abs (half.extraStart) < 1.0e-6)
            half.extraStart = half.extraStep = 0;
    }
}

float PlateTail::read (const SincDelayLine& line, int now, int next, float weight) const
{
    const float a = line.read (now - 1);
    return weight == 0.0f ? a : a + weight * (line.read (next - 1) - a);
}

float PlateTail::allPass (SincDelayLine& line, float delayed, float input, float g) const
{
    const float fed = input - g * delayed;
    line.push (fed);
    return delayed + g * fed;
}

float PlateTail::smear (std::size_t index, float x, float weight)
{
    auto& half = halves[index];

    // 0.62 at the default 80%, where the paper uses 0.75 for two filters and 0.625 for two.
    const float g = 0.78f * diffusion;

    for (std::size_t i = 0; i < numInputs; ++i)
        x = allPass (half.inputLines[i], half.inputGains[i] * read (half.inputLines[i], lengths.now.input[index][i], lengths.next.input[index][i], weight), x, g);

    return x;
}

void PlateTail::readDelays (float weight)
{
    std::array<float, 4> x;

    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i : { firstDelay, secondDelay })
            x[2 * side + i / 2] = halves[side].gains[i] * read (halves[side].lines[i], lengths.now.loop[side][i], lengths.next.loop[side][i], weight);

    filters.process (x);

    for (std::size_t side = 0; side < 2; ++side)
    {
        halves[side].firstOutput = x[2 * side];
        halves[side].secondOutput = x[2 * side + 1];
    }
}

void PlateTail::feedHalf (std::size_t index, float input, int gridPosition, float weight)
{
    auto& half = halves[index];
    const auto& now = lengths.now.loop[index];
    const auto& next = lengths.next.loop[index];
    const double extra = half.extraStart + half.extraStep * gridPosition;

    const auto wandering = [&] (int length)
    {
        return extra == 0.0 ? half.lines[wanderingAllPass].read (length - 1) : half.lines[wanderingAllPass].read (length - 1 + extra);
    };

    float delayed = wandering (now[wanderingAllPass]);

    if (weight > 0.0f)
        delayed += weight * (wandering (next[wanderingAllPass]) - delayed);

    // The paper uses 0.7 and 0.5; those are the values at the default 80%.
    half.lines[firstDelay].push (allPass (half.lines[wanderingAllPass], half.gains[wanderingAllPass] * delayed, input, -0.875f * diffusion));

    delayed = half.gains[secondAllPass] * read (half.lines[secondAllPass], now[secondAllPass], next[secondAllPass], weight);
    half.lines[secondDelay].push (allPass (half.lines[secondAllPass], delayed, half.firstOutput, 0.625f * diffusion));
}

float PlateTail::tap (std::size_t side, std::size_t index, float weight) const
{
    const auto& position = tapPositions[side][index];
    const auto& line = halves[position.half].lines[position.stage];
    return tapGains[side][index] * read (line, lengths.now.taps[side][index], lengths.next.taps[side][index], weight);
}

void PlateTail::process (const float* left, const float* right, float* outLeft, float* outRight, GridSpan span)
{
    for (int n = 0; n < span.count; ++n)
    {
        const int gridPosition = span.offset + n;
        const float weight = lengths.fade.active ? lengths.fade.weight (gridPosition) : 0.0f;
        const float smearedLeft = smear (0, left[n], weight), smearedRight = smear (1, right[n], weight);

        readDelays (weight);
        feedHalf (0, smearedLeft + halves[1].secondOutput, gridPosition, weight);
        feedHalf (1, smearedRight + halves[0].secondOutput, gridPosition, weight);

        outLeft[n] = smearedLeft;
        outRight[n] = smearedRight;

        for (std::size_t i = 0; i < numTaps; ++i)
        {
            outLeft[n] += tapLevel * tap (0, i, weight);
            outRight[n] += tapLevel * tap (1, i, weight);
        }
    }
}
}
