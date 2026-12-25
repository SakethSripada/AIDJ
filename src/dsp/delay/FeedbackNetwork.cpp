#include "dsp/delay/FeedbackNetwork.h"

namespace spritz::dsp
{
void FeedbackNetwork::prepare (double rate, const LaneLengths& longest)
{
    sampleRate = rate;

    for (std::size_t i = 0; i < numLanes; ++i)
        lines[i].prepare (longest[i] + 2 * gridSize);
}

void FeedbackNetwork::restart()
{
    filters.reset();
    depth = depthGoal;

    for (std::size_t i = 0; i < numLanes; ++i)
    {
        wander[i].lfo.reset ((std::uint32_t) i + 1);
        wander[i].start = i % 2 == 0 ? depth * wander[i].lfo.value() : 0.0;
        wander[i].step = 0;
    }

    turn = turnGoal;

    for (std::size_t i = 0; i < rotations.size(); ++i)
    {
        auto& r = rotations[i];
        r.lfo.reset ((std::uint32_t) i + 51);
        r.cosine = (float) std::cos (turn * r.lfo.value());
        r.sine = (float) std::sin (turn * r.lfo.value());
        r.cosineStep = r.sineStep = 0;
    }
}

void FeedbackNetwork::setModulation (double hz, double depthSamples, double depthRadians)
{
    cyclesPerGrid = (float) (hz * gridSize / sampleRate);
    depthGoal = depthSamples;
    turnGoal = depthRadians;
}

void FeedbackNetwork::beginGrid (float glideCoefficient)
{
    filters.glide (glideCoefficient);

    // A tenth of the speed of the other changes, because this one bends the pitch.
    depth += (depthGoal - depth) * glideCoefficient * 0.1;

    if (std::abs (depthGoal - depth) < 1.0e-3)
        depth = depthGoal;

    for (std::size_t i = 0; i < numLanes; i += 2)
    {
        auto& w = wander[i];
        w.start += w.step * gridSize;
        w.step = (depth * w.lfo.advance (cyclesPerGrid) - w.start) / gridSize;

        if (depth == 0.0 && std::abs (w.start) < 1.0e-6)
            w.start = w.step = 0;
    }

    beginRotations (glideCoefficient);
}

void FeedbackNetwork::beginRotations (float glideCoefficient)
{
    turn += (turnGoal - turn) * glideCoefficient * 0.1;

    for (auto& r : rotations)
    {
        r.cosine += r.cosineStep * gridSize;
        r.sine += r.sineStep * gridSize;
        const double angle = turn * r.lfo.advance (cyclesPerGrid);
        r.cosineStep = ((float) std::cos (angle) - r.cosine) / gridSize;
        r.sineStep = ((float) std::sin (angle) - r.sine) / gridSize;
    }
}

void FeedbackNetwork::rotatePairs (LaneBlock& block, GridSpan span) const
{
    for (std::size_t pair = 0; pair < rotations.size(); ++pair)
    {
        const auto& r = rotations[pair];
        float* a = block[2 * pair].data();
        float* b = block[2 * pair + 1].data();

        for (int n = 0; n < span.count; ++n)
        {
            const float position = (float) (span.offset + n);
            const float c = r.cosine + r.cosineStep * position, s = r.sine + r.sineStep * position;
            const float x = a[n], y = b[n];
            a[n] = c * x - s * y;
            b[n] = s * x + c * y;
        }
    }
}

void FeedbackNetwork::read (std::size_t lane, float* destination, GridSpan span, int length) const
{
    const auto& line = lines[lane];
    const auto& w = wander[lane];

    // The newest sample in the line is already one sample old.
    if (w.start == 0.0 && w.step == 0.0)
    {
        std::copy_n (line.run (length - 1), span.count, destination);
        return;
    }

    for (int n = 0; n < span.count; ++n)
        destination[n] = line.read (std::max (SincDelayLine::minInterpolatedDelay, length - 1 - n + w.start + w.step * (span.offset + n)));
}

void FeedbackNetwork::process (LaneBlock& block, GridSpan span, const LaneLengths& now, const LaneLengths& next, const LengthFade& fade)
{
    LaneBlock tail;

    for (std::size_t i = 0; i < numLanes; ++i)
    {
        read (i, tail[i].data(), span, now[i]);

        if (fade.active)
        {
            float other[gridSize];
            read (i, other, span, next[i]);

            for (int n = 0; n < span.count; ++n)
                tail[i][(std::size_t) n] += fade.weight (span.offset + n) * (other[n] - tail[i][(std::size_t) n]);
        }
    }

    for (std::size_t n = 0; n < (std::size_t) span.count; ++n)
    {
        alignas (32) std::array<float, numLanes> x;

        for (std::size_t i = 0; i < numLanes; ++i)
            x[i] = tail[i][n];

        filters.process (x);

        for (std::size_t i = 0; i < numLanes; ++i)
            tail[i][n] = x[i];
    }

    rotatePairs (tail, span);
    std::array<float, gridSize> shared {};

    for (std::size_t i = 0; i < numLanes; ++i)
        for (std::size_t n = 0; n < (std::size_t) span.count; ++n)
            shared[n] += tail[i][n] * (2.0f / (float) numLanes);

    for (std::size_t i = 0; i < numLanes; ++i)
    {
        for (std::size_t n = 0; n < (std::size_t) span.count; ++n)
            block[i][n] += tail[i][n] - shared[n];

        lines[i].push (block[i].data(), span.count);
    }

    block = tail;
}
}
