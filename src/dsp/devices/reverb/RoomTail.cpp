#include "dsp/devices/reverb/RoomTail.h"

namespace spritz::dsp::reverb
{
void RoomTail::prepare (double rate)
{
    sampleRate = rate;
    lengths.prepare (rate, 0.1);
    TailLengths longest;

    for (auto m : { Mode::room, Mode::hall, Mode::ambient })
    {
        const auto candidate = tailLengths (m, largestSize, 30.0, rate);

        for (std::size_t i = 0; i < numLanes; ++i)
        {
            longest.loop[i] = std::max (longest.loop[i], candidate.loop[i]);

            for (std::size_t s = 0; s < Diffuser::numSteps; ++s)
                longest.diffuser[s][i] = std::max (longest.diffuser[s][i], candidate.diffuser[s][i]);
        }
    }

    std::array<int, Diffuser::numSteps> steps;

    for (std::size_t s = 0; s < Diffuser::numSteps; ++s)
        steps[s] = longest.diffuser[s].back();

    diffuser.prepare (steps);

    // The modulation lengthens a line by up to 2.8 ms.
    for (auto& length : longest.loop)
        length += (int) (0.004 * rate);

    network.prepare (rate, longest.loop);
}

void RoomTail::restart()
{
    lengths.snap();
    updateDecay();
    updateModulation();
    diffuser.restart();
    network.restart();
}

void RoomTail::setSpace (Mode mode, double size, double decaySeconds)
{
    lengths.request (tailLengths (mode, size, decaySeconds, sampleRate));
}

void RoomTail::setDecay (const DecayTimes& times, bool frozen)
{
    decay = times;
    isFrozen = frozen;
    updateDecay();
}

void RoomTail::setModulation (double hz, double depthSamples, double depthRadians)
{
    modulationHz = hz;
    modulationDepth = depthSamples;
    modulationTurn = depthRadians;
    updateModulation();
}

void RoomTail::updateModulation()
{
    // The lines of a tiny room are only a few milliseconds long and can't move as far.
    network.setModulation (modulationHz, std::min (modulationDepth, 0.25 * lengths.latest().loop[0]), modulationTurn);
}

void RoomTail::updateDecay()
{
    diffuser.setLosses (decay, lengths.latest().diffuser, sampleRate);

    if (isFrozen)
        network.setLossless();
    else
        network.setDecay (decay, lengths.latest().loop);
}

void RoomTail::beginGrid (float coefficient)
{
    if (lengths.beginGrid())
    {
        updateDecay();
        updateModulation();
    }

    diffuser.glide (coefficient);
    network.beginGrid (coefficient);
}

void RoomTail::process (const float* left, const float* right, float* outLeft, float* outRight, GridSpan span)
{
    LaneBlock lanes;
    spreadToLanes (left, right, lanes, span.count);
    diffuser.process (lanes, span, lengths.now.diffuser, lengths.next.diffuser, lengths.fade);
    LaneBlock tail = lanes;
    network.process (tail, span, lengths.now.loop, lengths.next.loop, lengths.fade);

    // The diffused sound is heard on its way in as well, which fills the time until the
    // shortest line first comes round.
    for (std::size_t i = 0; i < numLanes; ++i)
        for (std::size_t n = 0; n < (std::size_t) span.count; ++n)
            lanes[i][n] += tail[i][n];

    collectLanes (lanes, outLeft, outRight, span.count);
}
}
