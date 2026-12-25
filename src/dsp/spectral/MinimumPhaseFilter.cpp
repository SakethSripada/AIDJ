#include "MinimumPhaseFilter.h"
#include "dsp/core/FastMath.h"
#include "dsp/core/Simd.h"

namespace spritz::dsp
{
namespace
{
/** Replaces each complex number, a pair of floats, by its exponential. Exact to about 1e-6 for
    imaginary parts up to 12, far beyond the phase of any filter made here. */
void complexExp (float* data, int numPairs)
{
    for (int i = 0; i < numPairs; ++i)
    {
        // The series for a quarter of the angle, which is then doubled twice.
        const float x = 0.25f * data[2 * i + 1], y = x * x;
        const float s = x * (1.0f + y * (-1.0f / 6 + y * (1.0f / 120 + y * (-1.0f / 5040 + y * (1.0f / 362880 - y * (1.0f / 39916800))))));
        const float c = 1.0f + y * (-0.5f + y * (1.0f / 24 + y * (-1.0f / 720 + y * (1.0f / 40320 - y * (1.0f / 3628800)))));
        const float s2 = 2.0f * s * c, c2 = c * c - s * s;
        const float size = fastExp (data[2 * i]);
        data[2 * i] = size * (c2 * c2 - s2 * s2);
        data[2 * i + 1] = size * (2.0f * s2 * c2);
    }
}

struct Pair
{
    float a, b;
};

/** The sums of x times each of two rows of taps. The count is a multiple of four. */
Pair dotBoth (const float* x, const float* tapsA, const float* tapsB, int count)
{
    Float4 a = 0.0f, b = 0.0f;

    for (int i = 0; i < count; i += 4)
    {
        const auto samples = Float4::load (x + i);
        a += samples * Float4::load (tapsA + i);
        b += samples * Float4::load (tapsB + i);
    }

    const Float4 pairs = interleaveLow (a, b) + interleaveHigh (a, b);
    float lanes[4];
    pairs.store (lanes);
    return { lanes[0] + lanes[2], lanes[1] + lanes[3] };
}
}

void MinimumPhaseFilter::prepare (int hopSize, int filterLength)
{
    hop = hopSize;
    length = filterLength;
    fft = std::make_unique<Fft> (length);
    buffer.assign ((std::size_t) length + 2, 0.0f);
    response.assign ((std::size_t) length, 0.0f);

    for (auto& head : heads)
        head.assign ((std::size_t) hop, 0.0f);

    for (auto& channel : history)
        channel.assign ((std::size_t) (2 * hop), 0.0f);

    tail.prepare (hop, length / hop - 1);
    reset();
}

void MinimumPhaseFilter::reset()
{
    for (auto& channel : history)
        std::fill (channel.begin(), channel.end(), 0.0f);

    // Every head and both kernels of the tail let the audio through.
    std::fill (response.begin(), response.end(), 0.0f);
    response[0] = 1.0f;

    for (auto& head : heads)
    {
        load (0, length / hop);
        tail.switchToLoaded (false);
        head = heads[next];
    }

    tail.reset();
    position = 0;
}

void MinimumPhaseFilter::work (int step)
{
    const int half = length / hop / 2;

    switch (step)
    {
        case 0:  findPhase(); break;
        case 1:  findResponse(); break;
        case 2:  load (0, half); break;
        default: load (half, 2 * half); break;
    }
}

/** Turns the logarithm of the gain into that of a filter with minimum phase: one whose
    cepstrum, the inverse transform of the logarithm, is zero before time zero. */
void MinimumPhaseFilter::findPhase()
{
    const int half = length / 2;
    const float nyquist = buffer[(std::size_t) half];

    for (int i = half - 1; i > 0; --i)
    {
        buffer[(std::size_t) (2 * i)] = buffer[(std::size_t) i];
        buffer[(std::size_t) (2 * i + 1)] = 0.0f;
    }

    buffer[1] = nyquist;
    fft->inverse (buffer.data(), response.data());

    for (int i = 1; i < half; ++i)
        response[(std::size_t) i] *= 2.0f;

    std::fill (response.begin() + half + 1, response.end(), 0.0f);
}

void MinimumPhaseFilter::findResponse()
{
    fft->forward (response.data(), buffer.data());
    const float zero = std::exp (buffer[0]), nyquist = std::exp (buffer[1]);
    complexExp (buffer.data() + 2, length / 2 - 1);
    buffer[0] = zero;
    buffer[1] = nyquist;
    fft->inverse (buffer.data(), response.data());
}

/** Prepares the hops of the response from `first` up to `last` for use. */
void MinimumPhaseFilter::load (int first, int last)
{
    for (int part = first; part < last; ++part)
    {
        const float* taps = response.data() + part * hop;

        if (part == 0)
        {
            std::reverse_copy (taps, taps + hop, heads[next].begin());
            continue;
        }

        tail.loadPartition (0, part - 1, taps);
        tail.copyPartition (0, 1, part - 1);
    }
}

void MinimumPhaseFilter::process (float* left, float* right, int numSamples)
{
    const std::array<float*, 2> audio { left, right };

    for (std::size_t c = 0; c < 2; ++c)
        std::copy_n (audio[c], numSamples, history[c].begin() + hop + position);

    // Must know of the next response before it gets the last sample of the hop.
    const bool isLast = position + numSamples == hop;

    if (isLast)
        tail.fadeToLoaded (false);

    tail.process (left, right, numSamples);

    for (std::size_t c = 0; c < 2; ++c)
        for (int i = 0; i < numSamples; ++i)
        {
            const int now = position + i;
            const auto [old, fresh] = dotBoth (history[c].data() + now + 1, heads[older].data(), heads[newer].data(), hop);
            audio[c][i] += old + (fresh - old) * ((float) (now + 1) / (float) hop);
        }

    position += numSamples;

    if (! isLast)
        return;

    for (auto& channel : history)
        std::copy_n (channel.begin() + hop, hop, channel.begin());

    std::rotate (heads.begin(), heads.begin() + 1, heads.end());
    position = 0;
}
}
