#pragma once

#include "dsp/core/Simd.h"
#include <array>
#include <vector>

/** Stereo 2x resampling of whole blocks. In both, the output of up() followed by down() is the input
    delayed by delay() samples at the lower rate. */
namespace spritz::dsp
{
class HalfbandFir
{
public:
    /** maxInput is the largest number of low-rate samples per call. */
    void prepare (double passband, double attenuationDb, int maxInput);
    void reset();

    void up (const float* const* input, float* const* output, int numInput);
    void down (const float* const* input, float* const* output, int numOutput);

    double delay() const        { return (double) taps.size() - 1.0; }

private:
    void filter (const float* newest, float* output, int numSamples) const;

    struct Channel
    {
        std::vector<float> up, downEven, downOdd;       // history followed by the current block
    };

    std::vector<float> taps, scratch;
    std::array<Channel, 2> channels;
};

class HalfbandIir
{
public:
    void prepare (double passband, double attenuationDb);
    void reset();

    void up (const float* const* input, float* const* output, int numInput);
    void down (const float* const* input, float* const* output, int numOutput);

    /** At low frequencies. The phase isn't linear, so it rises toward the passband edge. */
    double delay() const        { return delaySamples; }

    /** That of down() alone. Output time is that of the earlier sample of each input pair. */
    double downDelay() const    { return 0.5 * delaySamples - 0.25; }

private:
    static constexpr std::size_t maxSections = 6;
    using State = std::array<std::array<float, 4>, maxSections + 1>;

    template <std::size_t numSections>
    struct Chain;

    template <std::size_t numSections>
    void upWith (const float* const* input, float* const* output, int numInput);

    template <std::size_t numSections>
    void downWith (const float* const* input, float* const* output, int numOutput);

    // Lanes hold the left and right channels in the first chain, then both in the second.
    std::array<std::array<float, 4>, maxSections> coefficients {};
    State upState {}, downState {};
    std::size_t sections = 0;
    double delaySamples = 0;
};
}
