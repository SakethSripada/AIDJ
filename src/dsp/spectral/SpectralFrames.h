#pragma once

#include "dsp/core/Math.h"
#include "dsp/spectral/Fft.h"
#include <array>
#include <memory>

namespace spritz::dsp
{
/** Cuts stereo audio into overlapping frames, lets a function change the spectrum of each, and
    puts them together again. Frames are faded in and out with a Hann window both before and
    after the change, so what the function does to a frame can't click at its ends. Without any
    change the output is the input, delayed by one frame. */
class SpectralFrames
{
public:
    /** Allocates. The size is a power of two. A new frame begins every size / overlap samples,
        and the overlap is 4 or 8. */
    void prepare (int frameSize, int overlap = 4)
    {
        size = frameSize;
        hop = size / overlap;
        fft = std::make_unique<Fft> (size);
        window.resize ((std::size_t) size);
        frame.resize ((std::size_t) size);

        // The squares of overlapping windows add up to 3/8 of their number.
        const double scale = std::sqrt (8.0 / (3.0 * overlap));

        for (int i = 0; i < size; ++i)
            window[(std::size_t) i] = (float) (scale * (0.5 - 0.5 * std::cos (twoPi * i / size)));

        for (auto* buffers : { &input, &output, &spectra })
            for (auto& b : *buffers)
                b.assign ((std::size_t) size, 0.0f);

        reset();
    }

    void reset()
    {
        for (auto* buffers : { &input, &output })
            for (auto& b : *buffers)
                std::fill (b.begin(), b.end(), 0.0f);

        position = 0;
    }

    int latencySamples() const                          { return size; }

    /** Calls change (float* leftSpectrum, float* rightSpectrum) for every frame that is
        complete. The spectra are ordered as Fft describes. */
    template <typename Function>
    void process (float* left, float* right, int numSamples, Function&& change)
    {
        const std::array<float*, 2> audio { left, right };

        for (int done = 0; done < numSamples;)
        {
            const int n = std::min (numSamples - done, hop - position);

            for (std::size_t c = 0; c < 2; ++c)
            {
                std::copy_n (audio[c] + done, n, input[c].begin() + size - hop + position);
                std::copy_n (output[c].begin() + position, n, audio[c] + done);
            }

            position += n;
            done += n;

            if (position == hop)
            {
                processFrame (change);
                position = 0;
            }
        }
    }

private:
    template <typename Function>
    void processFrame (Function&& change)
    {
        for (std::size_t c = 0; c < 2; ++c)
        {
            for (std::size_t i = 0; i < frame.size(); ++i)
                frame[i] = input[c][i] * window[i];

            fft->forward (frame.data(), spectra[c].data());
            std::copy (input[c].begin() + hop, input[c].end(), input[c].begin());
        }

        change (spectra[0].data(), spectra[1].data());

        for (std::size_t c = 0; c < 2; ++c)
        {
            fft->inverse (spectra[c].data(), frame.data());
            std::copy (output[c].begin() + hop, output[c].end(), output[c].begin());
            std::fill (output[c].end() - hop, output[c].end(), 0.0f);

            for (std::size_t i = 0; i < frame.size(); ++i)
                output[c][i] += frame[i] * window[i];
        }
    }

    int size = 0, hop = 0, position = 0;
    std::unique_ptr<Fft> fft;
    std::array<AlignedVector, 2> input, output, spectra;
    AlignedVector window, frame;
};
}
