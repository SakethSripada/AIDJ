#pragma once

#include "dsp/core/Math.h"
#include "dsp/filter/StereoSection.h"
#include "engine/mixer/Blocks.h"

namespace spritz::engine::mix
{
/** The microphone, and how far the music steps back for it. It stays back through the pauses between
    words, or the music would pump. */
class Talkover
{
public:
    void prepare (double sampleRate)
    {
        shape = dsp::StereoSection::Coefficients::fromSvf (std::tan (dsp::pi * rumbleHz / sampleRate), std::sqrt (2.0), 1, 0, 0);
        attack = (float) dsp::onePoleCoefficient (0.05, sampleRate / quantum);
        release = (float) dsp::onePoleCoefficient (0.5, sampleRate / quantum);
        holdLength = (int) (0.5 * sampleRate / quantum);
        reset();
    }

    void reset()                                { rumble.reset(); hold = 0; share = 0; }

    /** Writes the voice, and returns the gain for the music. The second channel may be null. */
    Ramp process (const std::array<const float*, 2>& input, Ramp gain, float depth, StereoBlock& voice)
    {
        const float* right = input[1] != nullptr ? input[1] : input[0];

        for (int n = 0; n < quantum; ++n)
        {
            const auto usable = [] (float x) { return dsp::isUsable (x) ? x : 0.0f; };
            const auto y = rumble.process (dsp::Double2 (usable (input[0][n]), usable (right[n])), shape);
            voice.channels[0][(std::size_t) n] = at (gain, n) * (float) y.first();
            voice.channels[1][(std::size_t) n] = at (gain, n) * (float) y.second();
        }

        hold = peakOf (voice) > threshold ? holdLength : std::max (0, hold - 1);

        const auto gainNow = [&] { return dsp::dbToGain (-mostDb * depth * share); };
        const float before = lastGain;
        share += hold > 0 ? attack * (1.0f - share) : -release * share;
        lastGain = gainNow();
        return { before, lastGain };
    }

private:
    static constexpr float threshold = 0.0316f, mostDb = 24, rumbleHz = 80;     // -30 dBFS

    dsp::StereoSection rumble;
    dsp::StereoSection::Coefficients shape;
    float attack = 1, release = 1, share = 0, lastGain = 1;
    int hold = 0, holdLength = 0;
};
}
