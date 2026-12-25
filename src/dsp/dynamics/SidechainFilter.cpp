#include "SidechainFilter.h"
#include <utility>

namespace spritz::dsp
{
void SidechainFilter::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    for (auto* s : { &highPassHz, &lowPassHz, &bellHz })
        s->prepare (sampleRate, 0.03);

    for (auto* s : { &bellDb, &bellQ })
        s->prepare (sampleRate, 0.02);
}

void SidechainFilter::reset()
{
    for (auto* s : { &highPassHz, &lowPassHz, &bellHz })
        s->snap (s->targetValue());

    for (auto* s : { &bellDb, &bellQ })
        s->snap (s->targetValue());

    filters = {};
    isHighPassOn = isBellOn = isLowPassOn = false;
}

void SidechainFilter::setSettings (const Settings& s)
{
    highPassHz.setTarget (s.highPassHz);
    lowPassHz.setTarget (s.lowPassHz);
    bellHz.setTarget (s.bellHz);
    bellDb.setTarget (s.bellDb);
    bellQ.setTarget (s.bellQ);
}

void SidechainFilter::updateHighPass (float hz)
{
    // The two halves of a fourth-order Butterworth filter.
    highPass[0] = Svf::Coefficients::highPass (hz, 0.541196, sampleRate);
    highPass[1] = Svf::Coefficients::highPass (hz, 1.306563, sampleRate);
}

void SidechainFilter::updateBell()
{
    const double gain = std::pow (10.0, bellDb.next() / 40.0);
    const auto c = Svf::Coefficients::design (bellHz.next(), bellQ.next() * gain, sampleRate);
    bell = c.mix (1.0, c.k * gain * gain, 1.0);
}

void SidechainFilter::updateLowPass (float hz)
{
    lowPass = Svf::Coefficients::lowPass (hz, std::sqrt (0.5), sampleRate);
}

void SidechainFilter::process (float* const* channels, int numSamples)
{
    // A high-pass or bell whose state is zero starts out passing its input, so switching one
    // on is seamless. Coefficients are only worked out again while something is moving.
    if (highPassHz.isMoving() || highPassHz.targetValue() > highPassOff)
    {
        if (! std::exchange (isHighPassOn, true))
        {
            for (auto& f : filters)
                f.highPass[0] = f.highPass[1] = {};

            updateHighPass (highPassHz.next());
        }

        for (int n = 0; n < numSamples; ++n)
        {
            if (highPassHz.isMoving())
                updateHighPass (highPassHz.next());

            for (std::size_t c = 0; c < 2; ++c)
                channels[c][n] = (float) filters[c].highPass[1].process (filters[c].highPass[0].process (channels[c][n], highPass[0]), highPass[1]);
        }
    }
    else
    {
        isHighPassOn = false;
    }

    if (bellDb.isMoving() || bellDb.targetValue() != 0.0f)
    {
        if (! std::exchange (isBellOn, true))
        {
            for (auto& f : filters)
                f.bell = {};

            updateBell();
        }

        for (int n = 0; n < numSamples; ++n)
        {
            if (bellHz.isMoving() || bellDb.isMoving() || bellQ.isMoving())
                updateBell();

            for (std::size_t c = 0; c < 2; ++c)
                channels[c][n] = (float) filters[c].bell.process (channels[c][n], bell);
        }
    }
    else
    {
        isBellOn = false;
        bellHz.snap (bellHz.targetValue());
        bellQ.snap (bellQ.targetValue());
    }

    if (lowPassHz.isMoving() || lowPassHz.targetValue() < lowPassOff)
    {
        if (! std::exchange (isLowPassOn, true))
        {
            for (auto& f : filters)
                f.lowPass = {};

            updateLowPass (lowPassHz.next());
        }

        for (int n = 0; n < numSamples; ++n)
        {
            if (lowPassHz.isMoving())
                updateLowPass (lowPassHz.next());

            for (std::size_t c = 0; c < 2; ++c)
                channels[c][n] = (float) filters[c].lowPass.process (channels[c][n], lowPass);
        }
    }
    else
    {
        isLowPassOn = false;
    }
}
}
