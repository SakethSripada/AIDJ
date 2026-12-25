#include "Room.h"
#include "engine/Engine.h"
#include "session/AudioLoop.h"
#include "session/audio/RateConverter.h"
#include "session/audio/Recorder.h"
#include <Allocations.h>
#include <cmath>
#include <fstream>
#include <numbers>
#include <thread>

using namespace spritz;
using namespace spritz::session;
using namespace spritz::session::test;

namespace
{
/** An engine with a track that plays on deck A, as if by hand. */
struct Playing
{
    engine::Engine engine;
    Playing()
    {
        engine::DeckMedia media;
        media.asset = groove (120, 20, 440);
        media.grid = BeatGrid::steady (0, 120);
        media.track = 1;
        engine.load (0, media);
        engine.send ({ engine::Play { 0 } });
    }
};

std::vector<float> renderedInBlocksOf (int frames, int total, double deviceRate = 44100)
{
    Playing p;
    AudioLoop loop (p.engine);
    loop.prepare (deviceRate, frames);
    std::vector<float> left ((std::size_t) (total + frames)), right (left.size());
    for (int at = 0; at < total; at += frames)
    {
        AudioLoop::Buses buses;
        buses.master = { left.data() + at, right.data() + at };
        loop.process (buses, frames, 0);
    }
    left.resize ((std::size_t) total);
    return left;
}
}

TEST_CASE ("the size of device blocks makes no difference to the sound")
{
    Playing direct;
    std::vector<float> wanted (44096), right (wanted.size());
    for (std::size_t at = 0; at + engine::quantum <= wanted.size(); at += engine::quantum)
    {
        engine::Output out;
        out.master = { wanted.data() + at, right.data() + at };
        direct.engine.render (out);
    }

    for (const int block : { 64, 1, 37, 480, 512, 1000 })
    {
        const auto got = renderedInBlocksOf (block, 44096);
        INFO ("blocks of " << block);
        CHECK (got == wanted);
    }
}

TEST_CASE ("a card with another rate gets the same music at its own rate")
{
    for (const double rate : { 48000.0, 96000.0 })
    {
        const auto a = renderedInBlocksOf (512, (int) (2 * rate), rate);
        const auto b = renderedInBlocksOf (512, 88200);
        // The tone of the track, measured in both.
        const auto toneIn = [] (const std::vector<float>& s, double sampleRate)
        {
            double re = 0, im = 0;
            const auto from = (std::size_t) (0.5 * sampleRate), n = (std::size_t) sampleRate;
            for (std::size_t i = 0; i < n; ++i)
            {
                const double phase = 2 * std::numbers::pi * 440 * (double) i / sampleRate;
                re += s[from + i] * std::cos (phase);
                im += s[from + i] * std::sin (phase);
            }
            return 2 * std::hypot (re, im) / (double) n;
        };
        CHECK (std::abs (toneIn (a, rate) / toneIn (b, 44100) - 1) < 0.01);
    }
}

TEST_CASE ("converting a rate leaves nothing audible besides the tone")
{
    RateConverter converter;
    converter.prepare (44100, 48000, 512);
    std::vector<float> in (512), out (4096), all;
    double phase = 0;
    while (all.size() < 60000)
    {
        for (auto& x : in) { x = (float) (0.5 * std::sin (phase)); phase += 2 * std::numbers::pi * 1000 / 44100; }
        converter.put (in.data(), in.data(), (int) in.size());
        const int n = std::min (converter.available(), (int) out.size());
        std::vector<float> other ((std::size_t) n);
        converter.take (out.data(), other.data(), n);
        all.insert (all.end(), out.begin(), out.begin() + n);
    }

    // What is left when the best fitting tone is taken away.
    double re = 0, im = 0, rest = 0, sum = 0;
    const std::size_t from = 4800, n = 48000;
    for (std::size_t i = 0; i < n; ++i) { const double p = 2 * std::numbers::pi * 1000 * (double) i / 48000; re += all[from + i] * std::cos (p); im += all[from + i] * std::sin (p); }
    re *= 2.0 / (double) n; im *= 2.0 / (double) n;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double p = 2 * std::numbers::pi * 1000 * (double) i / 48000, tone = re * std::cos (p) + im * std::sin (p);
        rest += (all[from + i] - tone) * (all[from + i] - tone);
        sum += tone * tone;
    }
    CHECK (std::abs (std::hypot (re, im) - 0.5) < 0.001);
    CHECK (10 * std::log10 (rest / sum) < -90);
}

TEST_CASE ("the audio callback allocates nothing")
{
    Playing p;
    AudioLoop loop (p.engine);
    loop.prepare (48000, 512);
    std::vector<float> a (512), b (512), c (512), d (512);
    AudioLoop::Buses buses;
    buses.master = { a.data(), b.data() };
    buses.cue = { c.data(), d.data() };
    for (int i = 0; i < 50; ++i) loop.process (buses, 512, 0);
    CHECK (spritz::test::allocationsIn ([&] { for (int i = 0; i < 500; ++i) loop.process (buses, 512, 0); }) == 0);
}

TEST_CASE ("a recording is what was heard")
{
    Folder folder;
    const auto file = folder / "take.wav";
    Playing p;
    AudioLoop loop (p.engine);
    loop.prepare (44100, 441);
    REQUIRE (loop.startRecording (file));
    CHECK (loop.isRecording());
    CHECK (! loop.startRecording (folder / "other.wav"));

    std::vector<float> heard, left (441), right (441);
    for (int i = 0; i < 200; ++i)
    {
        AudioLoop::Buses buses;
        buses.master = { left.data(), right.data() };
        loop.process (buses, 441, 0);
        heard.insert (heard.end(), left.begin(), left.end());
        std::this_thread::sleep_for (std::chrono::microseconds (200));
    }
    REQUIRE (loop.stopRecording());
    CHECK (loop.droppedFrames() == 0);

    const auto audio = analysis::decode (file);
    REQUIRE (audio);
    REQUIRE (audio->frames() >= heard.size() - 441);
    // It may begin a quantum later than the device block it was asked for in.
    float worst = 1;
    for (std::size_t shift = 0; shift <= 64 && worst > 1.0e-5f; ++shift)
    {
        worst = 0;
        for (std::size_t i = 0; i + shift < heard.size() - 1000 && worst < 0.01f; ++i) worst = std::max (worst, std::abs (audio->channels[0][i] - heard[i + shift]));
    }
    CHECK (worst < 1.0e-5f);
    // An existing file is never replaced.
    CHECK (! loop.startRecording (file));
}
