#include "ShifterDevice.h"
#include "dsp/core/Denormals.h"
#include "dsp/core/Sine.h"
#include <utility>

namespace spritz::dsp
{
using namespace shifter;

namespace
{
constexpr double longestSeconds = 4.0;

/** The first five odd partials of the carriers. At the highest shift they stay clear of what
    twice the sample rate would fold back. The levels make each as loud as the sine. */
struct Partials { double first; std::array<double, 4> others; };
constexpr Partials ofTriangle { 1.40406, { -0.15601, 0.05616, -0.02865, 0.01733 } };
constexpr Partials ofSquare { 1.29976, { 0.43325, 0.25995, 0.18568, 0.14442 } };

// How far a sine, triangle and square carrier swing.
constexpr std::array<double, 3> carrierPeaks { 1.41422, 1.66222, 1.20696 };

double driveGain (double amount)            { return 1.0 + 9.0 * amount * amount; }

/** How much of the driven sound is heard. */
double driveShare (double amount)           { return std::min (1.0, amount * 10.0); }
}

ShifterDevice::ShifterDevice()
{
    for (std::size_t i = 0; i < table.size(); ++i)
        setParameter (i, table[i].defaultValue);
}

void ShifterDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    oversampler.prepare ({ .factor = 2, .sampleRate = sampleRate, .maxBlockSize = tickLength });

    for (auto& c : channels)
    {
        c.line.prepare ((int) (longestSeconds * sampleRate) + 32);
        c.blocker.prepare (sampleRate);
        c.pair.prepare (2.0 * sampleRate);
    }

    delayTime.prepare (sampleRate, 0.03);
    hertz.prepare (sampleRate / tickLength, 0.01);
    regeneration.prepare (sampleRate, 0.02);
    for (auto* s : { &push, &single, &opposed, &triangle, &square }) s->prepare (2.0 * sampleRate, 0.02);
    filter.prepare (sampleRate);
    dryWet.prepare (sampleRate);
    bypassFade.prepare (sampleRate, setup.maxBlockSize, latencySamples());
    reset();
}

void ShifterDevice::reset()
{
    oversampler.reset();

    for (auto& c : channels)
    {
        c.line.reset();
        c.saturator.reset();
        c.blocker.reset();
        c.pair.reset();
    }

    tube.reset();
    turns = lfoCycles = 0;
    within = 0;
    note = -1;
    isFresh = true;
    for (auto* s : { &regeneration, &push, &single, &opposed, &triangle, &square }) s->snap (s->targetValue());
    filter.reset();
    dryWet.reset();
    bypassFade.reset();
}

void ShifterDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case mode:
            single.setTarget ((Mode) (int) value == Mode::ring ? 0.0f : 1.0f);
            opposed.setTarget ((Mode) (int) value == Mode::opposite ? 1.0f : 0.0f);
            break;

        case carrier:
            triangle.setTarget ((Carrier) (int) value == Carrier::triangle ? 1.0f : 0.0f);
            square.setTarget ((Carrier) (int) value == Carrier::square ? 1.0f : 0.0f);
            break;

        case drive:         push.setTarget (value * 0.01f); break;
        case lowCut:        filter.setLowCut (value, value > lowCutOff); break;
        case highCut:       filter.setHighCut (value, value < highCutOff); break;
        case mix:           dryWet.setMixPercent (value); break;
        case output:        dryWet.setOutputDb (value); break;
        case bypass:        bypassFade.setBypassed (value >= 0.5f); break;

        case shift: case fine: case followNotes: case lfoRate: case lfoDepth:
        case sync: case delay: case division: case feedback: case numParameters:
            break;
    }

    if (index == mode || index == carrier || index == drive || index == feedback)
        regeneration.setTarget ((float) (loopGain() / mostGain()));
}

/** The most that one round can add to a quiet sound, apart from the feedback. Drive lifts what is quiet, and a
    carrier in step with the delay meets the same moments of the sound at its peak every time. */
double ShifterDevice::mostGain() const
{
    const double amount = values[drive] * 0.01;
    const double driven = std::lerp (1.0, std::sqrt (driveGain (amount)), driveShare (amount));
    return driven * ((Mode) (int) values[mode] == Mode::ring ? carrierPeaks[(std::size_t) values[carrier]] : 1.0);
}

/** What is left of a quiet sound after a round. It grows with the gain, but never reaches 1. */
double ShifterDevice::loopGain() const
{
    const double back = values[feedback] * 0.01, gain = mostGain();
    return back * gain / (1.0 + back * (gain - 1.0));
}

double ShifterDevice::wantedHertz() const
{
    const double played = values[followNotes] >= 0.5f && note >= 0 ? pitchToHz (note) : 0.0;
    return (double) values[shift] + values[fine] + played;
}

void ShifterDevice::updateDelay (const Transport& transport)
{
    lastTempo = transport.beatsPerMinute;
    double samples = values[sync] >= 0.5f ? noteLengthBeats ((int) values[division]) * samplesPerBeat (lastTempo, sampleRate)
                                          : values[delay] * 0.001 * sampleRate;
    while (samples > longestSeconds * sampleRate) samples *= 0.5;       // half a long note is still in time

    // The oversampling is part of the way round.
    const double shortest = SincDelayLine::minInterpolatedDelay + tickLength;
    const double target = std::max (shortest, std::round (samples) - latencySamples());
    if (isFresh) delayTime.snap (target);
    else         delayTime.setTarget (target);
}

void ShifterDevice::beginTick()
{
    const double wanted = wantedHertz() + values[lfoDepth] * sineOfTurns (lfoCycles);
    if (std::exchange (isFresh, false)) hertz.snap (wanted);
    hertz.setTarget (wanted);
    step = hertz.next() / (2.0 * sampleRate);
    lfoCycles += values[lfoRate] * tickLength / sampleRate;
    lfoCycles -= std::floor (lfoCycles);
}

void ShifterDevice::shiftSamples (const Oversampler::Buffer& audio)
{
    const Double2 stepped (std::cos (twoPi * step), std::sin (twoPi * step));
    double cosine = sineOfTurns (turns + 0.25), sine = sineOfTurns (turns);

    for (int n = 0; n < audio.numSamples; ++n)
    {
        const double driven = push.next(), gain = driveGain (driven);
        const Double2 clean (audio.left[n], audio.right[n]);

        // Quiet sound keeps its level up to half of the gain in dB, so that drive adds body.
        const Double2 dense = tube.process (clean * gain) * (1.0 / std::sqrt (gain));
        const Double2 x = blend (clean, dense, (float) driveShare (driven));

        const auto left = channels[0].pair.process ((float) x.first()), right = channels[1].pair.process ((float) x.second());
        const double alone = single.next(), turned = 1.0 - 2.0 * opposed.next();
        const Double2 shifted (rotatePair (left, cosine, sine), rotatePair (right, cosine, turned * sine));

        // sin 3t, sin 5t and so on follow from sin t by a recurrence.
        const double ramps = triangle.next(), jumps = square.next();
        double tone = std::lerp (std::lerp (1.41421356, ofTriangle.first, ramps), ofSquare.first, jumps) * sine;
        const double twice = 2.0 * (1.0 - 2.0 * sine * sine);
        double before = -sine, now = sine;

        for (std::size_t i = 0; i < 4; ++i)
        {
            const double next = twice * now - before;
            before = now;
            now = next;
            tone += now * (ramps * ofTriangle.others[i] + jumps * ofSquare.others[i]);
        }

        const Double2 y = shifted * alone + x * (tone * (1.0 - alone));
        audio.left[n] = (float) y.first();
        audio.right[n] = (float) y.second();

        const double nextCosine = cosine * stepped.first() - sine * stepped.second();
        sine = sine * stepped.first() + cosine * stepped.second();
        cosine = nextCosine;
    }

    turns += step * audio.numSamples;
    turns -= std::floor (turns);
}

void ShifterDevice::processChunk (float* left, float* right, int numSamples)
{
    std::array<std::array<float, tickLength>, 2> loop {};

    for (int n = 0; n < numSamples; ++n)
    {
        const auto taps = delayTime.next();
        const float again = regeneration.next();

        for (std::size_t c = 0; c < channels.size(); ++c)
        {
            // The line's newest sample is as old as this one is into the chunk, and one more.
            const auto& line = channels[c].line;
            const auto readAt = [&] (double samples) { return line.read (samples - n - 1.0); };
            float y = taps.currentGain * readAt (taps.current);
            if (taps.nextGain > 0) y += taps.nextGain * readAt (taps.next);
            loop[c][(std::size_t) n] = (c == 0 ? left : right)[n] + again * y;
        }
    }

    shiftSamples (oversampler.up (loop[0].data(), loop[1].data(), numSamples));
    oversampler.down (left, right, numSamples);

    for (int n = 0; n < numSamples; ++n)
    {
        filter.process (left[n], right[n]);

        // A tone moved by its own frequency stands still, and that is no sound.
        left[n] = (float) channels[0].blocker.process (left[n]);
        right[n] = (float) channels[1].blocker.process (right[n]);
        channels[0].line.push (channels[0].saturator.process (left[n], 0.0f));
        channels[1].line.push (channels[1].saturator.process (right[n], 0.0f));
    }
}

void ShifterDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    for (auto* side : { block.left, block.right })
        for (int n = 0; n < block.numSamples; ++n)
            side[n] = isUsable (side[n]) ? side[n] : 0.0f;

    bypassFade.capture (block.left, block.right, block.numSamples);
    updateDelay (block.transport);
    auto event = block.events.begin();
    const auto takeEventsUpTo = [&] (int offset)
    {
        for (; event != block.events.end() && event->sampleOffset <= offset; ++event)
            if (event->type == NoteEvent::Type::on || event->type == NoteEvent::Type::slide)
                note = event->pitch;
    };

    for (int done = 0; done < block.numSamples;)
    {
        if (within == 0)
        {
            takeEventsUpTo (done);
            beginTick();
        }

        const int count = std::min (tickLength - within, block.numSamples - done);
        processChunk (block.left + done, block.right + done, count);
        within = (within + count) % tickLength;
        done += count;
    }

    takeEventsUpTo (block.numSamples);

    for (int n = 0; n < block.numSamples; ++n)
        dryWet.process (bypassFade.dry (0)[n], bypassFade.dry (1)[n], block.left[n], block.right[n]);

    bypassFade.apply (block.left, block.right, block.numSamples);
}

double ShifterDevice::tailSeconds() const
{
    const double back = loopGain();
    if (back <= 0) return 0.05;
    const double round = values[sync] >= 0.5f ? noteLengthBeats ((int) values[division]) * samplesPerBeat (lastTempo, 1.0) : values[delay] * 0.001;
    return 0.05 + round * (1.0 + std::log (0.001) / std::log (back));
}
}
