#pragma once

#include "dsp/core/Handoff.h"
#include "dsp/spectral/ConvolutionKernel.h"
#include <cstdint>

namespace spritz::dsp
{
/** Convolves stereo audio with a response of up to many seconds, without any delay and with
    the work spread evenly over time. A new response takes over with a crossfade, and the sound
    already in the room rings on in the new one.

    For short filters that change all the time see MatrixConvolver. */
class StagedConvolver
{
public:
    /** Allocates. Longer responses are cut off. */
    void prepare (int longestResponse);

    /** Forgets past audio and moves to the newest response at once. */
    void reset();

    /** Message thread. The response is heard within a tenth of a second. Null gives silence. */
    void setKernel (std::shared_ptr<const ConvolutionKernel> kernel)    { handoff.publish (std::move (kernel)); }

    /** Message thread. Frees responses that are no longer in use, as the next setKernel() would. */
    void collect()                                      { handoff.collect(); }

    /** Audio thread. Replaces the audio with what the response makes of it. */
    void process (float* left, float* right, int numSamples);

private:
    using Layout = ConvolutionLayout;
    static constexpr int tick = Layout::stages[0].size;         // how often work is done
    static constexpr int fadeLength = 2048;

    /** What the outputs of a stretch of time are made from. */
    struct Sources
    {
        std::array<const ConvolutionKernel*, 2> kernels {};     // the second fades in over the first
        int count = 1;
        std::int64_t start = 0;
    };

    struct Stage
    {
        std::size_t index = 0;
        int size = 0, partitions = 0, newest = 0;
        std::unique_ptr<Fft> fft;
        std::array<AlignedVector, 2> input, transforming, history;
        std::array<AlignedVector, 2> playing, next;
        AlignedVector sum, result;

        // The work on the next partition, done in small steps.
        Sources sources;
        int step = 0, partition = 0;
        double workDone = 0, allWork = 0;
    };

    void prepareStage (Stage&, std::size_t index, int longestResponse);
    void lookForKernel();
    Sources sourcesFor (std::int64_t start, int length) const;
    float fadeAt (std::int64_t time) const;
    void processHead (const float* const* input, float* const* output, int numSamples);
    void advance (Stage&);
    void begin (Stage&);
    void work (Stage&, double share);
    bool workOneStep (Stage&);
    void finishOutput (Stage&, int source, std::size_t channel);

    std::array<Stage, Layout::stages.size()> stages;
    std::array<AlignedVector, 2> headHistory;

    Handoff<ConvolutionKernel> handoff;
    Handoff<ConvolutionKernel>::Ref current, incoming;
    bool isChanging = false;
    std::int64_t now = 0, fadeStart = 0;
};
}
