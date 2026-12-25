#include "StagedConvolver.h"
#include <algorithm>
#include <cmath>

namespace spritz::dsp
{
namespace
{
constexpr std::array<std::size_t, 4> sourceOf { 0, 1, 1, 0 };       // the input channel of each path

constexpr int idle = 4;                                             // a step with nothing left to do

/** A transform's cost compared with multiplying one partition. */
double transformCost (int size)
{
    return 0.5 * std::log2 (2.0 * size);
}

int numPathsPerOutput (const ConvolutionKernel* kernel)
{
    return kernel != nullptr && kernel->hasCrossPaths() ? 2 : 1;
}
}

void StagedConvolver::prepare (int longestResponse)
{
    for (std::size_t s = 0; s < stages.size(); ++s)
        prepareStage (stages[s], s, longestResponse);

    for (auto& h : headHistory)
        h.assign ((std::size_t) (Layout::numHeadTaps - 1 + tick), 0.0f);

    reset();
}

void StagedConvolver::prepareStage (Stage& stage, std::size_t index, int longestResponse)
{
    stage.index = index;
    stage.size = Layout::stages[index].size;
    stage.partitions = Layout::numPartitions (index, longestResponse);
    const bool isUsed = stage.partitions > 0;
    const auto size = (std::size_t) (isUsed ? stage.size : 0);
    stage.fft = isUsed ? std::make_unique<Fft> (2 * stage.size) : nullptr;

    for (std::size_t c = 0; c < 2; ++c)
    {
        stage.input[c].assign (2 * size, 0.0f);
        stage.transforming[c].assign (2 * size, 0.0f);
        stage.history[c].assign (2 * size * (std::size_t) stage.partitions, 0.0f);
        stage.playing[c].assign (size, 0.0f);
        stage.next[c].assign (size, 0.0f);
    }

    stage.sum.assign (2 * size, 0.0f);
    stage.result.assign (2 * size, 0.0f);
}

void StagedConvolver::reset()
{
    handoff.update();
    current = handoff.latest();
    incoming.reset();
    isChanging = false;
    now = 0;

    for (auto& stage : stages)
    {
        for (auto* buffers : { &stage.input, &stage.transforming, &stage.history, &stage.playing, &stage.next })
            for (auto& b : *buffers)
                std::fill (b.begin(), b.end(), 0.0f);

        stage.newest = 0;
        stage.sources = {};
        stage.step = idle;
    }

    for (auto& h : headHistory)
        std::fill (h.begin(), h.end(), 0.0f);
}

/** The newest response takes over once every stage has had time to work with it. */
void StagedConvolver::lookForKernel()
{
    if (isChanging && now >= fadeStart + fadeLength)
    {
        current = std::move (incoming);
        isChanging = false;
    }

    if (isChanging || ! handoff.update())
        return;

    incoming = handoff.latest();
    isChanging = true;
    int slowest = tick;

    for (const auto& stage : stages)
        if (stage.partitions > 0)
            slowest = stage.size;

    fadeStart = (now / slowest + 2) * slowest;
}

float StagedConvolver::fadeAt (std::int64_t time) const
{
    return std::clamp ((float) (time - fadeStart) / (float) fadeLength, 0.0f, 1.0f);
}

StagedConvolver::Sources StagedConvolver::sourcesFor (std::int64_t start, int length) const
{
    if (! isChanging || start + length <= fadeStart)
        return { { current.get(), nullptr }, 1, start };

    if (start >= fadeStart + fadeLength)
        return { { incoming.get(), nullptr }, 1, start };

    return { { current.get(), incoming.get() }, 2, start };
}

void StagedConvolver::process (float* left, float* right, int numSamples)
{
    lookForKernel();

    for (int done = 0; done < numSamples;)
    {
        const int n = std::min (numSamples - done, tick - (int) (now % tick));
        float* audio[] { left + done, right + done };

        for (auto& stage : stages)
            for (std::size_t c = 0; c < 2 && stage.partitions > 0; ++c)
                std::copy_n (audio[c], n, stage.input[c].begin() + stage.size + now % stage.size);

        processHead (audio, audio, n);

        for (auto& stage : stages)
            for (std::size_t c = 0; c < 2 && stage.partitions > 0; ++c)
            {
                const float* tail = stage.playing[c].data() + now % stage.size;

                for (int i = 0; i < n; ++i)
                    audio[c][i] += tail[i];
            }

        now += n;
        done += n;

        if (now % tick == 0)
            for (auto& stage : stages)
                if (stage.partitions > 0)
                    advance (stage);
    }
}

void StagedConvolver::processHead (const float* const* input, float* const* output, int numSamples)
{
    constexpr int taps = Layout::numHeadTaps, before = taps - 1;

    for (std::size_t c = 0; c < 2; ++c)
        std::copy_n (input[c], numSamples, headHistory[c].begin() + before);

    const auto sources = sourcesFor (now, numSamples);
    std::array<std::array<float, tick>, 2> sums {};

    for (int s = 0; s < sources.count; ++s)
    {
        const auto* kernel = sources.kernels[(std::size_t) s];

        if (kernel == nullptr && sources.count == 1)
            break;

        for (std::size_t c = 0; c < 2; ++c)
            for (int i = 0; i < numSamples; ++i)
            {
                float sum[4] {};

                for (int p = 0; kernel != nullptr && p < numPathsPerOutput (kernel); ++p)
                {
                    const auto path = c + 2 * (std::size_t) p;
                    const float* x = headHistory[sourceOf[path]].data() + i;
                    const float* h = kernel->head (path);

                    for (int t = 0; t < taps; t += 4)
                        for (int j = 0; j < 4; ++j)
                            sum[j] += x[t + j] * h[t + j];
                }

                const float y = (sum[0] + sum[1]) + (sum[2] + sum[3]);
                float& out = sums[c][(std::size_t) i];
                out = s == 0 ? y : out + (y - out) * fadeAt (now + i);
            }
    }

    for (std::size_t c = 0; c < 2; ++c)
    {
        std::copy_n (sums[c].begin(), numSamples, output[c]);
        std::copy_n (headHistory[c].begin() + numSamples, before, headHistory[c].begin());
    }
}

/** Called once a tick, after the input up to `now` has arrived. */
void StagedConvolver::advance (Stage& stage)
{
    const bool isWorkDueNow = Layout::stages[stage.index].timeToSpare() == 0;
    const int along = (int) (now % stage.size);

    if (along == 0 && ! isWorkDueNow)
        std::swap (stage.playing, stage.next);

    if (along == 0)
        begin (stage);

    work (stage, isWorkDueNow ? 1.0 : (double) (along + tick) / stage.size);

    if (isWorkDueNow)
        std::swap (stage.playing, stage.next);
}

void StagedConvolver::begin (Stage& stage)
{
    stage.newest = (stage.newest + stage.partitions - 1) % stage.partitions;

    for (std::size_t c = 0; c < 2; ++c)
    {
        std::swap (stage.input[c], stage.transforming[c]);
        std::copy_n (stage.transforming[c].begin() + stage.size, stage.size, stage.input[c].begin());
    }

    stage.sources = sourcesFor (now + Layout::stages[stage.index].timeToSpare(), stage.size);
    stage.step = 0;
    stage.partition = 0;
    stage.workDone = 0;
    stage.allWork = 2 * transformCost (stage.size);

    for (int s = 0; s < stage.sources.count; ++s)
        if (const auto* kernel = stage.sources.kernels[(std::size_t) s])
            stage.allWork += 2 * (transformCost (stage.size)
                                    + numPathsPerOutput (kernel) * std::min (stage.partitions, kernel->numPartitions (stage.index)));
}

/** Does the work up to a share of the whole, from 0 to 1. */
void StagedConvolver::work (Stage& stage, double share)
{
    while (share >= 1.0 || stage.workDone < share * stage.allWork)
        if (! workOneStep (stage))
            break;
}

/** Transforms an input channel, or multiplies one partition, or completes an output channel.
    Returns false when there is nothing left to do. */
bool StagedConvolver::workOneStep (Stage& stage)
{
    const int block = 2 * stage.size;

    if (stage.step < 2)
    {
        const auto c = (std::size_t) stage.step++;
        stage.fft->forwardUnordered (stage.transforming[c].data(), stage.history[c].data() + block * stage.newest);
        stage.workDone += transformCost (stage.size);
        return true;
    }

    const int source = (stage.step - 2) / 2;
    const auto channel = (std::size_t) (stage.step % 2);

    if (source >= stage.sources.count)
        return false;

    const auto* kernel = stage.sources.kernels[(std::size_t) source];
    const int partitions = kernel != nullptr ? std::min (stage.partitions, kernel->numPartitions (stage.index)) : 0;

    if (stage.partition == 0)
        std::fill (stage.sum.begin(), stage.sum.end(), 0.0f);

    if (stage.partition < partitions * numPathsPerOutput (kernel))
    {
        const int p = stage.partition % partitions;
        const auto path = channel + 2 * (std::size_t) (stage.partition / partitions);
        stage.fft->multiplyAdd (stage.history[sourceOf[path]].data() + block * ((stage.newest + p) % stage.partitions),
                                kernel->spectrum (stage.index, path, p), stage.sum.data());
        ++stage.partition;
        stage.workDone += 1;
        return true;
    }

    if (partitions > 0)
        stage.fft->inverseUnordered (stage.sum.data(), stage.result.data());
    else
        std::fill (stage.result.begin(), stage.result.end(), 0.0f);

    finishOutput (stage, source, channel);
    stage.partition = 0;
    ++stage.step;
    stage.workDone += transformCost (stage.size);
    return true;
}

void StagedConvolver::finishOutput (Stage& stage, int source, std::size_t channel)
{
    const float* valid = stage.result.data() + stage.size;      // the rest has wrapped round
    float* output = stage.next[channel].data();

    if (source == 0)
        std::copy_n (valid, stage.size, output);
    else
        for (int i = 0; i < stage.size; ++i)
            output[i] += (valid[i] - output[i]) * fadeAt (stage.sources.start + i);
}
}
