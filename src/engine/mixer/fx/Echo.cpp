#include "engine/mixer/fx/Echo.h"

namespace spritz::engine::mix
{
namespace
{
constexpr double longestSeconds = 5.0;          // four beats at 50 BPM

/** Halves a time that doesn't fit instead of cutting it to one that is out of time. */
double framesOf (double beats, double beatsPerFrame, double longest)
{
    double frames = beats / beatsPerFrame;
    while (frames > longest) frames *= 0.5;
    return std::max (frames, (double) quantum + dsp::SincDelayLine::minInterpolatedDelay);
}
}

Echo::Echo (double rate) : sampleRate (rate)
{
    for (auto& l : lines) l.prepare ((int) (longestSeconds * sampleRate) + 2 * quantum);
    change.prepare (sampleRate, 0.02);
}

void Echo::reset()
{
    for (auto& l : lines) l.reset();
    clearing.finish();
    isRunning = false;
}

void Echo::start (const FxInput& in)
{
    if (! clearing.isDone())
        reset();

    for (auto& s : saturators) s.reset();
    filter = {};
    tail.restart();
    current.beats = in.setting (time);
    current.frames = framesOf (current.beats, in.time.beatsPerFrame, longestSeconds * sampleRate);
    isChanging = false;
    isRunning = true;
}

void Echo::aim (const FxInput& in)
{
    const double longest = longestSeconds * sampleRate;

    if (! isChanging)
    {
        const double wanted = framesOf (in.setting (time), in.time.beatsPerFrame, longest);

        // The tempo never moves this far in one quantum unless it jumps.
        if (in.setting (time) != current.beats || std::abs (wanted - current.frames) > 0.01 * current.frames)
        {
            next.beats = in.setting (time);
            next.frames = wanted;
            isChanging = true;
            change.snap (0);
        }
    }

    const auto follow = [&] (Tap& tap, double goal)
    {
        tap.before = tap.frames;
        if (std::abs (goal - tap.frames) <= 0.01 * tap.frames) tap.frames = goal;
    };

    follow (current, framesOf (current.beats, in.time.beatsPerFrame, longest));
    if (isChanging) follow (next, framesOf (next.beats, in.time.beatsPerFrame, longest));
}

void Echo::process (const StereoBlock& input, StereoBlock& output, const FxInput& in)
{
    if (! isRunning)
        start (in);

    aim (in);
    const Ramp share = isChanging ? change.toward (1) : Ramp {};

    // From 80 Hz to 1.2 kHz when dark, 200 Hz to 4.4 kHz in the middle, 480 Hz to 16 kHz when bright.
    const auto coefficient = [&] (double hz) { const double g = std::tan (dsp::pi * hz / sampleRate); return g / (1.0 + g); };
    const double brightness = in.setting (tone);
    const dsp::Double2 lowShare = coefficient (80.0 * std::pow (6.0, brightness)), highShare = coefficient (1200.0 * std::pow (13.33, brightness));

    float peak = peakOf (input);

    for (int n = 0; n < quantum; ++n)
    {
        const auto i = (std::size_t) n;
        const float turn = (float) (dsp::pi * 0.5) * at (share, n);
        const float gain = isChanging ? std::cos (turn) : 1.0f, nextGain = isChanging ? std::sin (turn) : 0.0f;
        std::array<float, 2> late;

        for (std::size_t c = 0; c < 2; ++c)
        {
            late[c] = gain * lines[c].read (current.at (n) - 1.0);
            if (isChanging) late[c] += nextGain * lines[c].read (next.at (n) - 1.0);
        }

        const dsp::Double2 x (late[0], late[1]);
        const auto treble = (x - filter.high) * highShare, soft = filter.high + treble;
        filter.high = soft + treble;
        const auto rumble = (soft - filter.low) * lowShare, bottom = filter.low + rumble;
        filter.low = bottom + rumble;
        const auto y = soft - bottom;
        const std::array repeat { (float) y.first(), (float) y.second() };
        const float loop = at (in.settings[feedback], n);

        for (std::size_t c = 0; c < 2; ++c)
        {
            output.channels[c][i] += repeat[c];
            lines[c].push (input.channels[c][i] + saturators[c].process (loop * repeat[c], 0));
            peak = std::max (peak, std::abs (repeat[c]));
        }
    }

    if (isChanging && share.end == 1)
    {
        current = next;
        isChanging = false;
    }

    tail.saw (peak);

    if (tail.isOver (1.1 * std::max (current.frames, next.frames)))
    {
        isRunning = false;
        clearing.start();
    }
}
}
