#include "dsp/devices/delay/DelayDevice.h"
#include "dsp/core/Denormals.h"
#include <limits>

namespace spritz::dsp
{
using namespace delay;

namespace
{
constexpr double longestDelaySeconds = 20.0;
constexpr double deepestModulationSeconds = 0.005;
}

std::unique_ptr<Processor> DelayDevice::create()    { return std::make_unique<DelayDevice>(); }

DelayDevice::DelayDevice()
{
    for (std::size_t i = 0; i < table.size(); ++i)
        setParameter (i, table[i].defaultValue);
}

DelayDevice::Routing DelayDevice::Routing::forMode (Mode mode)
{
    switch (mode)
    {
        // The input goes to the left line only, so echoes alternate starting on the left.
        case Mode::pingPong:    return { { 0.5f, 0.5f, 0, 0 }, {}, { 0, 1, 1, 0 } };
        case Mode::midSide:     return { { 0.5f, 0.5f, 0.5f, -0.5f }, { 1, 1, 1, -1 }, { 0.5f, 0.5f, 0.5f, -0.5f } };
        case Mode::stereo:      break;
    }

    return {};
}

DelayDevice::Routing DelayDevice::Routing::between (const Routing& from, const Routing& to, float t)
{
    const auto blend = [t] (const Matrix& x, const Matrix& y)
    {
        return Matrix { x.a + t * (y.a - x.a), x.b + t * (y.b - x.b), x.c + t * (y.c - x.c), x.d + t * (y.d - x.d) };
    };

    return { blend (from.input, to.input), blend (from.decode, to.decode), blend (from.feedback, to.feedback) };
}

void DelayDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    longestDelay = std::floor (sampleRate * longestDelaySeconds);
    dcCoefficient = onePoleCoefficient (1.0 / (twoPi * 2.0), sampleRate);

    constexpr std::array<std::array<double, 2>, 2> diffuserSeconds {{ { 0.0231, 0.0367 }, { 0.0253, 0.0341 } }};

    for (std::size_t i = 0; i < channels.size(); ++i)
    {
        channels[i].line.prepare ((int) (longestDelay + 2.0 * deepestModulationSeconds * sampleRate) + 32);
        channels[i].time.prepare (sampleRate, 0.03);
        channels[i].time.setGlideSeconds (values[glide] * 0.001);
        channels[i].diffuser.prepare (sampleRate, diffuserSeconds[i]);
    }

    filter.prepare (sampleRate);
    ducker.prepare (sampleRate);
    dryWet.prepare (sampleRate);
    bypassFade.prepare (sampleRate, setup.maxBlockSize, 0);

    for (auto* s : { &feedbackGain, &freezeAmount, &driveAmount, &widthAmount, &modulation })
        s->prepare (sampleRate, 0.02);

    routingPosition.prepare (sampleRate, 0.01);
    reset();
}

void DelayDevice::reset()
{
    for (auto& c : channels)
    {
        c.line.reset();
        c.diffuser.reset();
        c.saturator.reset();
        c.dcState = 0;
    }

    filter.reset();
    ducker.reset();
    dryWet.reset();
    bypassFade.reset();

    for (auto* s : { &feedbackGain, &freezeAmount, &driveAmount, &widthAmount, &modulation })
        s->snap (s->targetValue());

    routing = routingFrom = routingTo = Routing::forMode ((Mode) (int) values[mode]);
    routingPosition.snap (1.0f);
    modPhase = 0;
    jumpToTimes = true;
}

void DelayDevice::applyFilter()
{
    filter.setLowCut (values[lowCut], values[lowCut] > lowCutOff);
    filter.setHighCut (values[highCut], values[highCut] < highCutOff);
}

void DelayDevice::setParameter (std::size_t index, float value)
{
    const bool changed = values[index] != value;
    values[index] = value;

    switch ((Parameter) index)
    {
        case glide:
            for (auto& c : channels)
                c.time.setGlideSeconds (value * 0.001);
            break;

        case changeMode:
            for (auto& c : channels)
                c.time.setChange (value < 0.5f ? DelayTime::Change::glide : DelayTime::Change::crossfade);
            break;

        case mode:
            if (changed)
            {
                routingFrom = routing;
                routingTo = Routing::forMode ((Mode) (int) value);
                routingPosition.snap (0.0f);
                routingPosition.setTarget (1.0f);
            }
            break;

        case diffusion:
            for (auto& c : channels)
                c.diffuser.setAmount (value * 0.01f);
            break;

        // The squares give fine control of small amounts.
        case modulationDepth:      modulation.setTarget (value * value * 1.0e-4f); break;
        case resonance:     filter.setQ (0.70710678f + 4.0f * value * value * 1.0e-4f); break;

        case lowCut:
        case highCut:       applyFilter(); break;
        case feedback:      feedbackGain.setTarget (value * 0.01f); break;
        case freeze:        freezeAmount.setTarget (value); break;
        case drive:         driveAmount.setTarget (value * 0.01f); break;
        case width:         widthAmount.setTarget (value * 0.01f); break;
        case duck:          ducker.setDepthDb (value); break;
        case duckRelease:   ducker.setReleaseMilliseconds (value); break;
        case mix:           dryWet.setMixPercent (value); break;
        case output:        dryWet.setOutputDb (value); break;
        case bypass:        bypassFade.setBypassed (value >= 0.5f); break;

        case sync: case leftTime: case rightTime: case leftNote: case rightNote:
        case offset: case modulationRate: case numParameters:
            break;
    }
}

double DelayDevice::targetSamples (Parameter milliseconds, Parameter note, double beatsPerMinute) const
{
    double samples = isOn (sync) ? noteLengthBeats ((int) values[note]) * samplesPerBeat (beatsPerMinute, sampleRate)
                                 : values[milliseconds] * 0.001 * sampleRate;
    samples *= 1.0 + values[offset] * 0.01;

    // At very slow tempos a long note doesn't fit in memory. Half of it is still in time.
    while (samples > longestDelay)
        samples *= 0.5;

    return std::max (std::round (samples), SincDelayLine::minInterpolatedDelay + 1.0);
}

void DelayDevice::updateTimes (double beatsPerMinute)
{
    lastTempo = beatsPerMinute;
    const double targets[] { targetSamples (leftTime, leftNote, beatsPerMinute),
                             targetSamples (rightTime, rightNote, beatsPerMinute) };

    for (std::size_t i = 0; i < channels.size(); ++i)
    {
        if (jumpToTimes)
            channels[i].time.snap (targets[i]);
        else
            channels[i].time.setTarget (targets[i]);
    }

    jumpToTimes = false;
}

float DelayDevice::readChannel (Channel& channel, double extraDelay)
{
    const auto taps = channel.time.next();
    const int cutoff = channel.line.cutoffFor (taps.speed);

    // Reading happens before this sample is written, so the newest sample is already one old.
    // The modulation only lengthens the delay, which keeps it clear of the write position.
    const auto readAt = [&] (double delay)
    {
        return channel.line.read (std::max (SincDelayLine::minInterpolatedDelay, delay - 1.0 + extraDelay), cutoff);
    };

    float y = taps.currentGain * readAt (taps.current);

    if (taps.nextGain > 0.0f)
        y += taps.nextGain * readAt (taps.next);

    return y;
}

DelayDevice::Pair DelayDevice::read (float frozen)
{
    const double depth = modulation.next() * (1.0 - frozen) * deepestModulationSeconds * sampleRate;
    double left = 0, right = 0;

    if (depth > 0.0)
    {
        left = depth * (0.5 + 0.5 * std::sin (twoPi * modPhase));
        right = depth * (0.5 + 0.5 * std::cos (twoPi * modPhase));
    }

    modPhase += values[modulationRate] / sampleRate;
    modPhase -= std::floor (modPhase);
    return { readChannel (channels[0], left), readChannel (channels[1], right) };
}

DelayDevice::Pair DelayDevice::recirculate (Pair raw, float frozen)
{
    auto x = raw;
    filter.process (x.left, x.right);
    x.left = channels[0].diffuser.process (x.left);
    x.right = channels[1].diffuser.process (x.right);
    x = routing.decode (x);

    const float driven = driveAmount.next();
    const auto finish = [&] (Channel& c, float input)
    {
        const float y = c.saturator.process (input, driven);
        c.dcState += (y - c.dcState) * dcCoefficient;
        return y - (float) c.dcState;
    };

    x = { finish (channels[0], x.left), finish (channels[1], x.right) };

    // A frozen loop must repeat exactly, so it goes round everything above.
    if (frozen > 0.0f)
    {
        const auto held = routing.decode (raw);

        if (frozen == 1.0f)
            return held;

        x.left += frozen * (held.left - x.left);
        x.right += frozen * (held.right - x.right);
    }

    return x;
}

void DelayDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    updateTimes (block.transport.beatsPerMinute);

    for (auto* channel : { block.left, block.right })
        for (int i = 0; i < block.numSamples; ++i)
            channel[i] = isUsable (channel[i]) ? channel[i] : 0.0f;

    bypassFade.capture (block.left, block.right, block.numSamples);

    for (int i = 0; i < block.numSamples; ++i)
    {
        const Pair dry { block.left[i], block.right[i] };

        if (routingPosition.isMoving())
            routing = Routing::between (routingFrom, routingTo, routingPosition.next());

        const float frozen = freezeAmount.next();
        auto echo = recirculate (read (frozen), frozen);

        const float open = 1.0f - frozen;
        const auto in = routing.input ({ dry.left * open, dry.right * open });
        const auto repeat = routing.feedback (echo);
        const float amount = feedbackGain.next() * open + frozen;
        channels[0].line.push (in.left + amount * repeat.left);
        channels[1].line.push (in.right + amount * repeat.right);

        const float mid = 0.5f * (echo.left + echo.right);
        const float side = 0.5f * (echo.left - echo.right) * widthAmount.next();
        const float level = ducker.next (dry.left, dry.right);
        echo = { (mid + side) * level, (mid - side) * level };

        dryWet.process (dry.left, dry.right, echo.left, echo.right);
        block.left[i] = echo.left;
        block.right[i] = echo.right;
    }

    bypassFade.apply (block.left, block.right, block.numSamples);
}

double DelayDevice::tailSeconds() const
{
    const double gain = values[feedback] * 0.01;

    if (gain >= 1.0 || isOn (freeze))
        return std::numeric_limits<double>::infinity();

    const double longest = std::max (targetSamples (leftTime, leftNote, lastTempo),
                                     targetSamples (rightTime, rightNote, lastTempo)) / sampleRate;
    return longest * (1.0 + (gain > 0.0 ? std::log (0.001) / std::log (gain) : 0.0));
}
}
