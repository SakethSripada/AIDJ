#include "Halfband.h"
#include "HalfbandDesign.h"
#include <algorithm>

namespace spritz::dsp
{
void HalfbandFir::prepare (double passband, double attenuationDb, int maxInput)
{
    taps = designHalfbandFir (passband, attenuationDb);
    const auto size = taps.size() - 1 + (std::size_t) maxInput;
    scratch.assign ((std::size_t) maxInput, 0.0f);

    for (auto& c : channels)
        for (auto* buffer : { &c.up, &c.downEven, &c.downOdd })
            buffer->assign (size, 0.0f);
}

void HalfbandFir::reset()
{
    for (auto& c : channels)
        for (auto* buffer : { &c.up, &c.downEven, &c.downOdd })
            std::fill (buffer->begin(), buffer->end(), 0.0f);
}

void HalfbandFir::filter (const float* newest, float* output, int numSamples) const
{
    // Looping over samples inside the loop over taps vectorizes without reordering any
    // sum, so the result doesn't depend on the block size.
    const int count = (int) taps.size();
    std::fill_n (output, numSamples, 0.0f);

    for (int k = 0; k < count / 2; ++k)
    {
        const float tap = taps[(std::size_t) k];
        const float* a = newest - k;
        const float* b = newest - (count - 1 - k);

        for (int n = 0; n < numSamples; ++n)
            output[n] += tap * (a[n] + b[n]);
    }
}

void HalfbandFir::up (const float* const* input, float* const* output, int numInput)
{
    const auto history = taps.size() - 1;
    const auto center = taps.size() / 2 - 1;

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        auto& buffer = channels[c].up;
        float* newest = buffer.data() + history;
        std::copy_n (input[c], numInput, newest);
        filter (newest, scratch.data(), numInput);

        for (int n = 0; n < numInput; ++n)
        {
            output[c][2 * n] = scratch[(std::size_t) n];
            output[c][2 * n + 1] = newest[n - (int) center];
        }

        std::copy_n (buffer.data() + numInput, history, buffer.data());
    }
}

void HalfbandFir::down (const float* const* input, float* const* output, int numOutput)
{
    const auto history = taps.size() - 1;
    const auto center = taps.size() / 2;

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        auto& even = channels[c].downEven;
        auto& odd = channels[c].downOdd;
        float* newestEven = even.data() + history;
        float* newestOdd = odd.data() + history;

        for (int n = 0; n < numOutput; ++n)
        {
            newestEven[n] = input[c][2 * n];
            newestOdd[n] = input[c][2 * n + 1];
        }

        filter (newestEven, scratch.data(), numOutput);

        for (int n = 0; n < numOutput; ++n)
            output[c][n] = 0.5f * (scratch[(std::size_t) n] + newestOdd[n - (int) center]);

        std::copy_n (even.data() + numOutput, history, even.data());
        std::copy_n (odd.data() + numOutput, history, odd.data());
    }
}

void HalfbandIir::prepare (double passband, double attenuationDb)
{
    const auto design = designHalfbandIir (passband, attenuationDb);
    sections = design.size() / 2;
    delaySamples = 0;

    for (std::size_t s = 0; s < sections; ++s)
    {
        const auto first = (float) design[2 * s], second = (float) design[2 * s + 1];
        coefficients[s] = { first, first, second, second };
    }

    for (double a : design)
        delaySamples += (1.0 - a) / (1.0 + a);

    reset();
}

void HalfbandIir::reset()
{
    upState.fill ({});
    downState.fill ({});
}

template <std::size_t numSections>
struct HalfbandIir::Chain
{
    // Working on local copies keeps the filter state in registers.
    Chain (const HalfbandIir& filter, State& stateToUse) : state (stateToUse)
    {
        for (std::size_t s = 0; s < numSections; ++s)
            a[s] = Float4::load (filter.coefficients[s].data());

        for (std::size_t s = 0; s <= numSections; ++s)
            previous[s] = Float4::load (state[s].data());
    }

    ~Chain()
    {
        for (std::size_t s = 0; s <= numSections; ++s)
            previous[s].store (state[s].data());
    }

    Float4 operator() (Float4 x)
    {
        // Each section's previous output is the next one's previous input, so they share a slot.
        for (std::size_t s = 0; s < numSections; ++s)
        {
            const auto y = a[s] * (x - previous[s + 1]) + previous[s];
            previous[s] = x;
            x = y;
        }

        previous[numSections] = x;
        return x;
    }

    State& state;
    Float4 a[numSections], previous[numSections + 1];
};

template <std::size_t numSections>
void HalfbandIir::upWith (const float* const* input, float* const* output, int numInput)
{
    Chain<numSections> filter (*this, upState);
    int n = 0;

    for (; n + 2 <= numInput; n += 2)
    {
        const auto left = Float4::loadPair (input[0] + n), right = Float4::loadPair (input[1] + n);
        const auto frames = interleaveLow (left, right);
        const auto first = filter (lowHalves (frames, frames));
        const auto second = filter (highHalves (frames, frames));
        const auto lefts = interleaveLow (first, second), rights = interleaveHigh (first, second);
        interleaveLow (lefts, rights).store (output[0] + 2 * n);
        interleaveHigh (lefts, rights).store (output[1] + 2 * n);
    }

    if (n < numInput)
    {
        const float frame[] { input[0][n], input[1][n], input[0][n], input[1][n] };
        float result[4];
        filter (Float4::load (frame)).store (result);

        for (int c = 0; c < 2; ++c)
        {
            output[c][2 * n] = result[c];
            output[c][2 * n + 1] = result[c + 2];
        }
    }
}

template <std::size_t numSections>
void HalfbandIir::downWith (const float* const* input, float* const* output, int numOutput)
{
    Chain<numSections> filter (*this, downState);
    const auto half = Float4 (0.5f);
    int n = 0;

    for (; n + 2 <= numOutput; n += 2)
    {
        const auto left = Float4::load (input[0] + 2 * n), right = Float4::load (input[1] + 2 * n);
        const auto early = interleaveLow (left, right), late = interleaveHigh (left, right);

        // The later sample of each pair goes through the first chain.
        const auto first = filter (highHalves (early, lowHalves (early, early)));
        const auto second = filter (highHalves (late, lowHalves (late, late)));
        const auto sums = half * (lowHalves (first, second) + highHalves (first, second));
        const auto split = interleaveLow (sums, highHalves (sums, sums));
        split.storePair (output[0] + n);
        highHalves (split, split).storePair (output[1] + n);
    }

    if (n < numOutput)
    {
        const float frame[] { input[0][2 * n + 1], input[1][2 * n + 1], input[0][2 * n], input[1][2 * n] };
        float result[4];
        filter (Float4::load (frame)).store (result);

        for (int c = 0; c < 2; ++c)
            output[c][n] = 0.5f * (result[c] + result[c + 2]);
    }
}

void HalfbandIir::up (const float* const* input, float* const* output, int numInput)
{
    switch (sections)
    {
        case 1:  return upWith<1> (input, output, numInput);
        case 2:  return upWith<2> (input, output, numInput);
        case 3:  return upWith<3> (input, output, numInput);
        case 4:  return upWith<4> (input, output, numInput);
        case 5:  return upWith<5> (input, output, numInput);
        default: return upWith<maxSections> (input, output, numInput);
    }
}

void HalfbandIir::down (const float* const* input, float* const* output, int numOutput)
{
    switch (sections)
    {
        case 1:  return downWith<1> (input, output, numOutput);
        case 2:  return downWith<2> (input, output, numOutput);
        case 3:  return downWith<3> (input, output, numOutput);
        case 4:  return downWith<4> (input, output, numOutput);
        case 5:  return downWith<5> (input, output, numOutput);
        default: return downWith<maxSections> (input, output, numOutput);
    }
}
}
