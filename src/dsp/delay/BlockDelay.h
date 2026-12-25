#pragma once

#include <algorithm>
#include <array>
#include <vector>

namespace spritz::dsp
{
/** Delays a stereo signal by a fixed number of samples, a block at a time. Use it to line up
    a signal with another that went through something with latency. */
class BlockDelay
{
public:
    /** Allocates. */
    void prepare (int delaySamples, int maxBlockSize)
    {
        delay = delaySamples;

        for (auto& channel : history)
            channel.assign ((std::size_t) (delay + maxBlockSize), 0.0f);

        reset();
    }

    void reset()
    {
        lastBlock = 0;

        for (auto& channel : history)
            std::fill (channel.begin(), channel.end(), 0.0f);
    }

    /** Takes at most maxBlockSize samples. */
    void push (const float* left, const float* right, int numSamples)
    {
        const float* input[] { left, right };

        for (std::size_t c = 0; c < history.size(); ++c)
        {
            const auto start = history[c].begin();
            std::copy (start + lastBlock, start + lastBlock + delay, start);
            std::copy_n (input[c], numSamples, start + delay);
        }

        lastBlock = numSamples;
    }

    /** The last block pushed, delayed. */
    const float* delayed (std::size_t channel) const    { return history[channel].data(); }

private:
    std::array<std::vector<float>, 2> history;
    int delay = 0, lastBlock = 0;
};
}
