#include "DeviceTests.h"
#include "dsp/spectral/SpectralFrames.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

TEST_CASE ("spectral frames left alone give the input back", "[dsp][spectral]")
{
    for (const int overlap : { 4, 8 })
        for (const std::size_t blockSize : { 1u, 300u, 512u, 5000u })
        {
            SpectralFrames frames;
            frames.prepare (2048, overlap);
            const auto input = noise (0.5f, 20000);
            auto output = input;

            for (std::size_t i = 0; i < output.size(); i += blockSize)
                frames.process (output.left.data() + i, output.right.data() + i,
                                (int) std::min (blockSize, output.size() - i), [] (float*, float*) {});

            Stereo expected (input.size());
            const auto delay = (std::size_t) frames.latencySamples();
            std::copy (input.left.begin(), input.left.end() - (long) delay, expected.left.begin() + (long) delay);
            std::copy (input.right.begin(), input.right.end() - (long) delay, expected.right.begin() + (long) delay);
            CHECK (differenceDb (output, expected) < -110);
        }
}

TEST_CASE ("spectral frames can take away part of the spectrum", "[dsp][spectral]")
{
    SpectralFrames frames;
    frames.prepare (2048);
    const auto low = sine (300, 0.25f, 48000, 48000), high = sine (6000, 0.25f, 48000, 48000);
    Stereo audio (48000);

    for (std::size_t i = 0; i < audio.size(); ++i)
        audio.left[i] = audio.right[i] = low.left[i] + high.left[i];

    frames.process (audio.left.data(), audio.right.data(), 48000, [] (float* left, float*)
    {
        std::fill (left + 256, left + 2048, 0.0f);              // above 3 kHz, on the left only
    });

    const std::vector<float> left (audio.left.begin() + 8000, audio.left.end()), right (audio.right.begin() + 8000, audio.right.end());
    CHECK (levelAt (left, 300, 48000) == Approx (-12.04).margin (0.02));
    CHECK (levelAt (left, 6000, 48000) < -90);
    CHECK (levelAt (right, 6000, 48000) == Approx (-12.04).margin (0.02));
}
