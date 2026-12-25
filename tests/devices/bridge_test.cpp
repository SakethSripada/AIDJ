#include "devices/ClockBridge.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <numbers>
#include <random>

namespace spritz::test
{
namespace
{
struct Run { std::vector<float> left; double drift = 0; int interruptions = 0; };

/** Two cards whose clocks are off by `ppm`, and whose threads wake up to `jitter` seconds late. */
Run simulate (double writeRate, int writeBlock, double readRate, int readBlock, double ppm, double jitter, double seconds, double pauseAt = -1)
{
    devices::ClockBridge bridge;
    bridge.prepare (writeRate, writeBlock, readRate, readBlock);

    Run run;
    std::mt19937 random (3);
    std::uniform_real_distribution<double> late (0.0, jitter);
    std::vector<float> in ((std::size_t) writeBlock), left ((std::size_t) readBlock), right ((std::size_t) readBlock);
    std::int64_t written = 0, writes = 0, reads = 0;
    const double writePeriod = writeBlock / (writeRate * (1.0 + ppm * 1.0e-6)), readPeriod = readBlock / readRate;
    double nextWrite = late (random), nextRead = late (random);

    while (true)
    {
        const double now = std::min (nextWrite, nextRead);
        if (now > seconds) break;
        const auto stamp = (std::uint64_t) (now * 1.0e9) + 1000000000u;

        if (nextWrite <= nextRead)
        {
            for (int i = 0; i < writeBlock; ++i) in[(std::size_t) i] = (float) std::sin (2.0 * std::numbers::pi * 1000.0 / writeRate * (double) (written + i));
            written += writeBlock;
            if (pauseAt < 0 || now < pauseAt || now > pauseAt + 0.5) bridge.write (in.data(), in.data(), writeBlock, stamp);
            nextWrite = (double) ++writes * writePeriod + late (random);
        }
        else
        {
            bridge.read (left.data(), right.data(), readBlock, stamp);
            run.left.insert (run.left.end(), left.begin(), left.end());
            nextRead = (double) ++reads * readPeriod + late (random);
        }
    }

    run.drift = bridge.drift();
    run.interruptions = bridge.interruptions();
    return run;
}

/** What is left of the sound after the best fitting sine is taken away, against that sine, in decibels. The
    frequency is searched, because a little of it is what the bridge may change. */
double residual (const std::vector<float>& x, std::size_t from, std::size_t count, double rate)
{
    double best = 0;
    for (double ppm = -600; ppm <= 600; ppm += 5)
    {
        const double w = 2.0 * std::numbers::pi * 1000.0 * (1.0 + ppm * 1.0e-6) / rate;
        double s = 0, c = 0, ss = 0, cc = 0, sc = 0, energy = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const double v = x[from + i];
            const double sine = std::sin (w * (double) i), cosine = std::cos (w * (double) i);
            s += v * sine;
            c += v * cosine;
            ss += sine * sine;
            cc += cosine * cosine;
            sc += sine * cosine;
            energy += v * v;
        }
        // Least squares, since a sine and a cosine aren't independent over a part of a period.
        const double explained = (s * s * cc - 2.0 * s * c * sc + c * c * ss) / (ss * cc - sc * sc);
        best = std::min (best, 10.0 * std::log10 (std::max (1.0e-12, (energy - explained) / energy)));
    }
    return best;
}
}

TEST_CASE ("Sound crosses from one clock to another without a gap", "[devices]")
{
    struct Case { double write; int writeBlock; double read; int readBlock; double ppm; };
    const auto c = GENERATE (Case { 48000, 256, 48000, 512, 200 }, Case { 48000, 512, 48000, 512, -300 },
                             Case { 44100, 128, 48000, 480, 80 }, Case { 48000, 480, 44100, 512, -50 }, Case { 96000, 512, 44100, 441, 150 });
    const auto run = simulate (c.write, c.writeBlock, c.read, c.readBlock, c.ppm, 0.001, 60);
    INFO (c.write << "/" << c.writeBlock << " to " << c.read << "/" << c.readBlock << ", " << c.ppm << " ppm");

    CHECK (run.interruptions == 0);
    CHECK (std::abs (run.drift - c.ppm) < 25);

    // Continuous once it has begun: a sine never steps by more than its slope.
    const auto begin = (std::size_t) (0.2 * c.read);
    float steepest = 0;
    for (std::size_t i = begin; i < run.left.size(); ++i) steepest = std::max (steepest, std::abs (run.left[i] - run.left[i - 1]));
    CHECK (steepest < 2.0 * std::numbers::pi * 1000.0 / c.read * 1.01);

    // A steady tone stays one, short enough for the slow correction not to count as noise.
    CHECK (residual (run.left, (std::size_t) (50 * c.read), 4096, c.read) < -60);
}

TEST_CASE ("The bridge starts again softly after the first card has paused", "[devices]")
{
    const auto run = simulate (48000, 256, 48000, 256, 50, 0.0005, 12, 5.0);
    CHECK (run.interruptions == 1);

    // Silence while nothing comes, instead of the last sound again and again, and no step on the way there.
    for (std::size_t i = (std::size_t) (5.1 * 48000); i < (std::size_t) (5.5 * 48000); ++i) REQUIRE (run.left[i] == 0.0f);
    float steepest = 0;
    for (std::size_t i = 48000; i < run.left.size(); ++i) steepest = std::max (steepest, std::abs (run.left[i] - run.left[i - 1]));
    CHECK (steepest < 0.2f);

    float after = 0;
    for (std::size_t i = 7 * 48000; i < 8 * 48000; ++i) after = std::max (after, std::abs (run.left[i]));
    CHECK (after > 0.99f);
    CHECK (after < 1.01f);
}
}
