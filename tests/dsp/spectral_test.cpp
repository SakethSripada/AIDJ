#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include "dsp/spectral/MatrixConvolver.h"
#include "dsp/spectral/SpectrumAnalyzer.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <thread>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

TEST_CASE ("the FFT finds a sine and undoes itself", "[dsp][spectral]")
{
    Fft fft (1024);
    AlignedVector time (1024), spectrum (1024), back (1024);

    for (std::size_t i = 0; i < 1024; ++i)
        time[i] = (float) std::cos (twoPi * 5 * (double) i / 1024) + 0.25f;

    fft.forward (time.data(), spectrum.data());
    CHECK (spectrum[0] == Approx (256));
    CHECK (spectrum[10] == Approx (512));
    CHECK (std::abs (spectrum[11]) < 0.001f);

    fft.inverse (spectrum.data(), back.data());
    fft.forwardUnordered (time.data(), spectrum.data());

    for (std::size_t i = 0; i < 1024; ++i)
        REQUIRE (back[i] == Approx (time[i]).margin (1.0e-6));

    fft.inverseUnordered (spectrum.data(), back.data());
    CHECK (back[100] == Approx (time[100]).margin (1.0e-6));
}

TEST_CASE ("the matrix convolver matches direct convolution", "[dsp][spectral]")
{
    constexpr int size = 64, partitions = 4, length = size * partitions;
    std::array<std::vector<float>, 4> taps;

    for (std::size_t p = 0; p < 4; ++p)
        taps[p] = noise (0.1f, length, (unsigned) p + 5).left;

    MatrixConvolver convolver;
    convolver.prepare (size, partitions);

    for (int path = 0; path < 4; ++path)
        for (int p = 0; p < partitions; ++p)
            convolver.loadPartition (path, p, taps[(std::size_t) path].data() + p * size);

    convolver.switchToLoaded (true);
    const auto input = noise (0.5f, 2000);
    auto output = input;

    for (int start = 0; start < 2000; start += 50)
        convolver.process (output.left.data() + start, output.right.data() + start, 50);

    Stereo expected (2000);

    for (int i = size; i < 2000; ++i)
        for (int t = 0; t < length && i - size - t >= 0; ++t)
        {
            const auto at = (std::size_t) (i - size - t), tap = (std::size_t) t, to = (std::size_t) i;
            expected.left[to] += input.left[at] * taps[0][tap] + input.right[at] * taps[2][tap];
            expected.right[to] += input.right[at] * taps[1][tap] + input.left[at] * taps[3][tap];
        }

    CHECK (differenceDb (output, expected) < -110);
}

TEST_CASE ("the spectrum shows a sine at its level and frequency", "[dsp][spectral]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double hz : { 50.0, 400.0, 1000.0, 5000.0 })
        {
            SpectrumAnalyzer analyzer;
            analyzer.prepare (rate, 0.0f);
            const auto audio = sine (hz, 0.5f, rate, (std::size_t) (2 * rate));
            std::vector<AudioTap::Frame> frames;

            for (float x : audio.left)
                frames.push_back ({ x, x });

            analyzer.push (frames);
            const auto levels = analyzer.levels();
            const auto highest = std::max_element (levels.begin(), levels.end());
            INFO (hz << " Hz at " << rate);
            CHECK (*highest == Approx (-6.02).margin (1.5));        // a Hann window reads up to 1.4 dB low between bins
            CHECK (std::abs (std::log2 (SpectrumAnalyzer::frequencyOf ((int) (highest - levels.begin())) / hz)) < 0.17);

            // Silence falls at the release rate rather than at once.
            const float before = *highest;
            analyzer.push (std::vector<AudioTap::Frame> ((std::size_t) (0.5 * rate)));
            CHECK (*highest < before - 40);
            CHECK (*highest > -144);
        }
}

TEST_CASE ("the audio tap keeps order between two threads", "[dsp][spectral]")
{
    AudioTap tap;
    tap.prepare (1024);
    tap.setActive (true);
    constexpr int total = 200000;

    std::thread writer ([&]
    {
        for (int i = 0; i < total;)
        {
            std::array<AudioTap::Frame, 7> frames;

            for (int k = 0; k < 7; ++k)
                frames[(std::size_t) k] = { (float) (i + k), (float) -(i + k) };

            if (tap.write (frames))
                i += 7;
            else
                std::this_thread::yield();
        }
    });

    int next = 0;
    bool inOrder = true;
    std::array<AudioTap::Frame, 100> received;

    while (next < total)
    {
        const auto count = tap.take (received);

        for (std::size_t i = 0; i < count; ++i, ++next)
            inOrder &= received[i].left == (float) next && received[i].right == (float) -next;

        if (count == 0)
            std::this_thread::yield();
    }

    writer.join();
    CHECK (inOrder);
}
