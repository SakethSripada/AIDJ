#pragma once

#include "dsp/core/MusicalScale.h"
#include "dsp/core/Random.h"
#include "dsp/grain/Grains.h"

namespace spritz::dsp
{
/** A stream of grains, each with a start, pitch, place and direction of its own drawn from
    the settings when it begins. The same seed gives the same sound. */
template <typename Source>
class GrainCloud
{
public:
    struct Settings
    {
        double position = 0;                            // in the source, at the start of the next block
        double advance = 1;                             // frames it moves on for each sample. Of a LiveRecording, 1
                                                        // keeps a constant delay and 0 holds a frozen moment
        double growth = 0;                              // 1 while the source is being recorded, 0 otherwise

        double grainsPerSecond = 25, lengthSeconds = 0.08;
        float irregularity = 0;                         // of the time between grains. 1 is like rain
        double spraySeconds = 0;                        // how much earlier in the source a grain may start
        double speed = 1;                               // of a grain without any shift
        float pitch = 0, pitchSpread = 0;               // semitones; the spread goes both ways
        const MusicalScale* scale = nullptr;            // for the spread, measured from the root; null is free
        float reverseShare = 0;                         // how many play backward, 0 to 1
        float width = 0;                                // 0 to 1
        GrainWindow window;
    };

    /** Allocates. */
    void prepare (double newSampleRate, int maxGrains)
    {
        sampleRate = newSampleRate;
        grains.prepare (maxGrains);
        reset (1);
    }

    void reset (std::uint64_t seed)
    {
        grains.reset();
        random = Random (seed);
        waited = interval = 0;
    }

    int numActive() const                               { return grains.numActive(); }

    /** Adds to the outputs. With a LiveRecording, write the block's input into it first. */
    void process (const Source& source, const Settings& s, float* left, float* right, int numSamples)
    {
        if (s.growth != growth)
            grains.follow (source, s.growth, numSamples);

        growth = s.growth;
        const double perSample = std::clamp (s.grainsPerSecond, 0.0, sampleRate) / sampleRate;

        for (int offset = 0; perSample > 0.0;)
        {
            // Counted in grains rather than samples, so that a new density counts at once. The
            // small share keeps rounding from moving a grain by a sample.
            const int due = offset + (int) std::max (0.0, std::ceil (std::min (1.0e9, (interval - waited) / perSample - 1.0e-6)));

            if (due >= numSamples)
            {
                waited += perSample * (numSamples - offset);
                break;
            }

            waited += perSample * (due - offset) - interval;
            offset = due;
            start (source, s, offset, numSamples);
        }

        grains.process (source, left, right, numSamples);
    }

private:
    void start (const Source& source, const Settings& s, int offset, int numSamples)
    {
        // Always draws the same count of numbers, so one setting doesn't change what the others give.
        const float wait = random.unipolar(), spray = random.unipolar(), bend = random.bipolar();
        const float turn = random.unipolar(), place = random.bipolar();

        interval = 1.0 + s.irregularity * (-std::log (1.0 - (double) wait) - 1.0);

        float shift = bend * s.pitchSpread;
        if (s.scale != nullptr)
            shift = (float) s.scale->nearest ((int) std::lround (shift), 0);

        const double speed = s.speed * std::exp2 ((s.pitch + shift) / 12.0);
        const bool isReversed = turn < s.reverseShare;

        Grain grain;
        grain.speed = isReversed ? -speed : speed;
        const double closing = std::max (1.0e-9, std::abs (grain.speed - s.growth));
        const double longest = std::min (30.0 * sampleRate, source.longestGrain (grain.speed, s.growth) - LiveRecording::fade / closing);
        const double length = std::floor (std::clamp (s.lengthSeconds * sampleRate, 2.0, longest));
        grain.length = (int) length;
        grain.delay = offset;
        grain.window = s.window;

        const double from = s.position + s.advance * offset - spray * s.spraySeconds * sampleRate * s.speed + (isReversed ? speed * length : 0.0);
        const auto limited = [&] (double position) { return source.limitStart (position, grain.speed, s.growth, length, numSamples - offset); };
        grain.position = std::min (limited (from), limited (1.0e15) - LiveRecording::fade);

        const float level = levelFor (s), side = std::clamp (place * s.width, -1.0f, 1.0f);
        grain.left = level * std::sqrt (1.0f - side);
        grain.right = level * std::sqrt (1.0f + side);
        grains.add (grain);
    }

    /** Keeps the loudness while the number of grains at a time changes. Grains that repeat the
        same sound in step add up in level, and those that differ add up in power. */
    static float levelFor (const Settings& s)
    {
        const double together = s.grainsPerSecond * s.lengthSeconds;
        const double inStep = 1.0 / std::max (1.0, together * s.window.mean());
        const double apart = 1.0 / std::sqrt (std::max (1.0, together * s.window.meanSquare()));
        const double difference = s.spraySeconds / 0.005 + std::abs (s.pitch) / 0.1 + s.pitchSpread / 0.1 + s.reverseShare * 10.0;
        return (float) (inStep + std::min (1.0, difference) * (apart - inStep));
    }

    double sampleRate = 48000;
    double growth = 0;                                  // of the last block
    double waited = 0, interval = 0;                    // since the last grain and until the next, in mean intervals
    Random random;
    Grains<Source> grains;
};
}
