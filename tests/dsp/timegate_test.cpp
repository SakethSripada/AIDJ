#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include "dsp/devices/timegate/TimeGateDevice.h"
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <thread>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;
constexpr float halfSpeed = 1, fullSpeed = 3;

std::unique_ptr<TimeGateDevice> timeGate (std::initializer_list<std::pair<std::string_view, float>> settings = {})
{
    auto device = std::make_unique<TimeGateDevice>();
    device->prepare ({ rate, 4096 });

    for (auto [id, value] : settings)
        set (*device, id, value);

    device->reset();
    return device;
}

/** What the tracks before the effect play: the same samples at the same song position. At 120
    BPM a beat is 24000 samples. */
struct Song
{
    Stereo audio;
    double beatsPerMinute = 120;
    int beatLength = 24000;

    /** Plays from one beat to another and returns what comes out. */
    Stereo play (Processor& device, double fromBeat, double toBeat, int blockSize = 512, std::span<const NoteEvent> events = {}) const
    {
        const int start = (int) std::lround (fromBeat * beatLength), end = (int) std::lround (toBeat * beatLength);
        Stereo out ((std::size_t) (end - start));
        std::copy_n (audio.left.begin() + start, out.size(), out.left.begin());
        std::copy_n (audio.right.begin() + start, out.size(), out.right.begin());

        for (int i = start; i < end; i += blockSize)
        {
            const int n = std::min (blockSize, end - i);
            Block block { out.left.data() + (i - start), out.right.data() + (i - start), n };
            block.transport = { beatsPerMinute, (double) i / beatLength, true };
            std::vector<NoteEvent> now;

            for (auto e : events)
                if (e.sampleOffset >= i && e.sampleOffset < i + n)
                {
                    e.sampleOffset -= i;
                    now.push_back (e);
                }

            block.events = now;
            device.process (block);
        }

        return out;
    }
};

Song noiseSong (double beats, double beatsPerMinute = 120)
{
    const int beatLength = (int) std::lround (rate * 60.0 / beatsPerMinute);
    return { noise (0.5f, (std::size_t) (beats * beatLength)), beatsPerMinute, beatLength };
}

void stop (Processor& device)
{
    Stereo silence (4096);
    Block block { silence.left.data(), silence.right.data(), 4096 };
    device.process (block);
}

Stereo part (const Stereo& s, std::size_t from, std::size_t count)
{
    Stereo result (count);
    std::copy_n (s.left.begin() + (long) from, count, result.left.begin());
    std::copy_n (s.right.begin() + (long) from, count, result.right.begin());
    return result;
}

/** The part of `whole`, which starts at beat 0, that another recording from a later beat should match. */
double mismatchDb (const Stereo& whole, const Stereo& later, double fromBeat, double settleBeats, int beatLength = 24000)
{
    return differenceDb (part (whole, (std::size_t) std::lround (fromBeat * beatLength), later.size()), later, (std::size_t) (settleBeats * beatLength));
}

float roughest (const std::vector<float>& x, std::size_t from = 0)
{
    float worst = 0;
    for (std::size_t i = from + 2; i < x.size(); ++i)
        worst = std::max (worst, std::abs (x[i] - 2 * x[i - 1] + x[i - 2]));
    return worst;
}
}

TEST_CASE ("time gate passes the common checks", "[dsp][timegate]")
{
    checkCommon (TimeGateDevice::create);
    checkNoClicks (TimeGateDevice::create);
}

TEST_CASE ("a straight pattern at full speed changes nothing", "[dsp][timegate]")
{
    const auto song = noiseSong (8);
    auto device = timeGate ({ { "speed", fullSpeed } });
    const auto out = song.play (*device, 0, 8);
    CHECK (out.left == song.audio.left);
    CHECK (out.right == song.audio.right);
    CHECK (device->latencySamples() == 0);
}

TEST_CASE ("half-time drops a tone by exactly an octave and stays clean", "[dsp][timegate]")
{
    Song song { sine (1000, 0.5f, rate, 48000 * 16) };
    auto device = timeGate ({ { "length", 5 } });
    const auto out = song.play (*device, 0, 32);

    // From inside the first pass over the eight bars, away from any jump.
    const std::vector<float> steady (out.left.begin() + 48000, out.left.begin() + 48000 * 11);
    CHECK (levelAt (steady, 500, rate) == Approx (20 * std::log10 (0.5)).margin (0.01));

    // Subtracting the ideal tone leaves everything that shouldn't be there. A pitch error of
    // even 0.01% would drift by a quarter of a turn over these ten seconds.
    double residue = 0;
    for (std::size_t i = 0; i < steady.size(); ++i)
        residue = std::max (residue, std::abs (steady[i] - 0.5 * std::sin (twoPi * 500.0 * (double) (i + 48000) / rate)));
    CHECK (20 * std::log10 (residue / 0.5) < -90.0);
}

TEST_CASE ("half-time plays the first half of every window at half speed", "[dsp][timegate]")
{
    const auto song = noiseSong (16);
    auto device = timeGate();
    const auto out = song.play (*device, 0, 16);

    // Every other sample falls exactly on one of the original's.
    for (int window = 0; window < 4; ++window)
        for (int i = 480; i < 96000; i += 2)
            REQUIRE (out.left[(std::size_t) (window * 96000 + i)] == Approx (song.audio.left[(std::size_t) (window * 96000 + i / 2)]).margin (0.002));
}

TEST_CASE ("every pattern repeats exactly after loops, seeks and restarts", "[dsp][timegate]")
{
    const auto song = noiseSong (24, 480);
    const auto mismatch = [&] (const Stereo& whole, const Stereo& later, double from, double settle)
    {
        return mismatchDb (whole, later, from, settle, song.beatLength);
    };

    // Longer than any crossfade or volume ramp.
    constexpr double settle = 0.05;

    for (std::size_t slot = 0; slot < timegate::numSlots; ++slot)
    {
        const std::pair<std::string_view, float> settings[] { { "pattern", (float) slot + 1 }, { "speed", slot % 2 == 0 ? halfSpeed : fullSpeed } };
        const auto create = [&] { return timeGate ({ settings[0], settings[1] }); };
        INFO (timegate::factoryPatterns()[slot]->name);

        auto device = create();
        const auto whole = song.play (*device, 0, 24);

        // A render is a fresh device with other block sizes.
        for (int size : { 1, 100, 4096 })
            CHECK (mismatch (whole, song.play (*create(), 0, 24, size), 0, 0) < -120.0);

        // Playing again on the same device, with no reset in between.
        stop (*device);
        CHECK (mismatch (whole, song.play (*device, 0, 24), 0, 0) < -120.0);

        // A loop inside the song, starting on and off a window.
        for (auto [from, to] : { std::pair { 8.0, 12.0 }, { 5.0, 9.5 } })
        {
            auto looped = create();
            song.play (*looped, 0, to);

            for (int pass = 0; pass < 3; ++pass)
                CHECK (mismatch (whole, song.play (*looped, from, to), from, settle) < -120.0);
        }

        // Starting later in the song. A pattern can reach back two of its own lengths.
        auto late = create();
        CHECK (mismatch (whole, song.play (*late, 4, 24), 4, 8) < -120.0);

        // Skipping forward past a gap, then playing on until the gap is out of reach.
        auto skipping = create();
        song.play (*skipping, 0, 3);
        CHECK (mismatch (whole, song.play (*skipping, 8, 24), 8, 8) < -120.0);
    }
}

TEST_CASE ("starting on a window needs no time to settle", "[dsp][timegate]")
{
    const auto song = noiseSong (72);
    const auto whole = song.play (*timeGate(), 0, 72);
    const auto late = song.play (*timeGate(), 64, 72);

    // After the crossfade out of bar 16, which a start at bar 17 doesn't have.
    CHECK (mismatchDb (whole, late, 64, 0.02) < -120.0);
    CHECK (late.left[0] == song.audio.left[64 * 24000]);
}

TEST_CASE ("windows start on the exact sample for 1000 bars", "[dsp][timegate]")
{
    // A single sample shortly after each bar line must come back at the same distance from each
    // 1/8 of the bar, unchanged. The tempos make 1/8 a whole number of samples.
    const auto device = timeGate ({ { "pattern", 12 }, { "speed", fullSpeed }, { "fade", 0.2f } });
    constexpr int distance = 100;
    int wrong = 0;

    for (int bar = 0; bar < 1000; ++bar)
    {
        const double tempo = std::array { 480.0, 600.0, 720.0, 450.0 }[(std::size_t) (bar / 7 % 4)];
        const int slice = (int) std::lround (rate * 60.0 / tempo / 2.0);
        std::vector<float> left ((std::size_t) (slice * 8)), right (left.size());
        left[distance] = right[distance] = 0.5f;

        for (int start = 0; start < (int) left.size(); start += 512)
        {
            Block block { left.data() + start, right.data() + start, std::min (512, (int) left.size() - start) };
            block.transport = { tempo, bar * 4.0 + (double) start / (slice * 2.0), true };
            device->process (block);
        }

        for (int i = 0; i < (int) left.size(); ++i)
            wrong += std::abs (left[(std::size_t) i] - (i % slice == distance ? 0.5f : 0.0f)) > 1.0e-5f ? 1 : 0;
    }

    CHECK (wrong == 0);
}

TEST_CASE ("repeats line up with the beat while the tempo changes", "[dsp][timegate]")
{
    // A click at the start of every bar must come back at each 1/8 of the pattern. Clicks are
    // smooth bumps, so that their center can be measured to a fraction of a sample.
    auto device = timeGate ({ { "pattern", 12 }, { "speed", fullSpeed } });
    const auto tempoAt = [] (double beat) { return beat < 64 ? 100.0 : beat < 128 ? 100.0 + (beat - 64) : 164.0; };
    constexpr double offset = 0.1, width = 0.004;       // beats
    double beat = 0, worst = 0;
    int found = 0;

    double weight = 0, moment = 0;
    std::vector<float> left (128), right (128);

    while (beat < 160.0)
    {
        const double perSample = tempoAt (beat) / 60.0 / rate;

        for (int i = 0; i < 128; ++i)
        {
            const double inBar = std::fmod (beat + i * perSample, 4.0) - offset;
            left[(std::size_t) i] = right[(std::size_t) i] = (float) std::exp (-(inBar / width) * (inBar / width));
        }

        Block block { left.data(), right.data(), 128 };
        block.transport = { tempoAt (beat), beat, true };
        device->process (block);

        for (int i = 0; i < 128; ++i)
        {
            const double position = std::fmod (beat + i * perSample, 0.5) - offset;

            if (std::abs (position) < 0.05)
            {
                weight += left[(std::size_t) i];
                moment += left[(std::size_t) i] * position;
            }
            else if (weight > 0)
            {
                worst = std::max (worst, std::abs (moment / weight) / perSample);
                ++found;
                weight = moment = 0;
            }
        }

        beat += 128 * perSample;
    }

    INFO ("worst " << worst << " samples");
    CHECK (found == 320);
    CHECK (worst < 1.0);
}

TEST_CASE ("no pattern clicks", "[dsp][timegate]")
{
    Song song { sine (200, 0.25f, rate, 48000 * 8) };

    for (std::size_t slot = 0; slot < timegate::numSlots; ++slot)
        for (float speed : { halfSpeed, fullSpeed })
        {
            auto device = timeGate ({ { "pattern", (float) slot + 1 }, { "speed", speed } });
            const auto out = song.play (*device, 0, 16);
            INFO (timegate::factoryPatterns()[slot]->name << " at speed " << speed);

            // Where the speed changes at once the tone has a corner: up to its own slope for a
            // stop, and twice that where it turns round to play backward. A missing fade
            // would be a step of up to 0.5.
            const float slope = 0.25f * (float) (twoPi * 200.0 / rate);
            const bool turns = timegate::factoryPatterns()[slot]->name.find ("Reverse") != std::string::npos;
            const float limit = slope * (turns ? 2.1f : 1.1f);
            CHECK (roughest (out.left) < limit);

            // Looping back into the middle of a window.
            const auto again = song.play (*device, 9, 16);
            CHECK (roughest (again.left) < limit);
        }
}

TEST_CASE ("a pattern can be replaced while playing", "[dsp][timegate]")
{
    auto device = timeGate ({ { "speed", fullSpeed } });
    const auto closed = timegate::Pattern::make ("Closed", {}, { { 0, 0 } });
    device->setPattern (0, closed);
    CHECK (device->patterns()[0] == closed);

    const auto song = noiseSong (4);
    const auto out = song.play (*device, 0, 4);
    CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float x) { return x == 0.0f; }));

    // Many edits while another thread plays: nothing may be freed under it.
    std::atomic<bool> done { false };
    std::thread audio ([&]
    {
        while (! done)
            song.play (*device, 0, 4, 64);
    });

    for (int i = 0; i < 2000; ++i)
        device->setPattern (0, timegate::Pattern::make ("Edit", { { 0, 0 }, { 1, 0.001 * (i % 500) } }, {}));

    done = true;
    audio.join();
}

TEST_CASE ("curves accept any points", "[dsp][timegate]")
{
    using timegate::Curve;
    CHECK (Curve ({}, 0, 1).at (0.5).value == 0.0);
    CHECK (Curve ({ { 0.5, 0.7 } }, 0, 1).at (0.1).value == 0.7);

    const Curve jumping ({ { 1, 1 }, { 0, 0 }, { 0.5, 0.25 }, { 0.5, 5 } }, 0, 1);
    CHECK (jumping.at (0.25).value == Approx (0.125));
    CHECK (jumping.at (0.5).value == 1.0);
    CHECK (jumping.at (0.5).piece == 1);
    CHECK (jumping.nextJump (0.2) == 0.5);
    CHECK (jumping.nextJump (0.5) == 1.0);

    const Curve nearlyVertical ({ { 0, 0 }, { 0.3, 0 }, { 0.3 + 1.0e-12, 1 } }, 0, 1);
    CHECK (nearlyVertical.nextJump (0.0) == 0.3);

    const Curve broken ({ { NAN, NAN, NAN }, { -3, INFINITY, 9 } }, 0, 1);
    CHECK (std::isfinite (broken.at (0.3).value));

    const Curve bent ({ { 0, 0, 0.5 }, { 1, 1 } }, 0, 1);
    CHECK (bent.at (0.5).value < 0.2);
    CHECK (bent.at (1.0).value == 1.0);
}

TEST_CASE ("notes and quantize choose patterns in time", "[dsp][timegate]")
{
    const auto song = noiseSong (12);
    auto device = timeGate ({ { "speed", fullSpeed } });
    device->setPattern (5, timegate::Pattern::make ("Closed", {}, { { 0, 0 } }));

    SECTION ("a held note")
    {
        set (*device, "noteControl", 1);
        const NoteEvent events[] { { NoteEvent::Type::on, 30000, 1, 41 }, { NoteEvent::Type::off, 60000, 1, 41 } };
        const auto out = song.play (*device, 0, 4, 512, events);
        CHECK (out.left[29999] == song.audio.left[29999]);
        CHECK (out.left[31000] == 0.0f);
        CHECK (out.left[59999] == 0.0f);
        CHECK (out.left[61000] == song.audio.left[61000]);
    }

    SECTION ("a change waits for the bar")
    {
        set (*device, "quantize", 5);
        song.play (*device, 0, 5);
        set (*device, "pattern", 6);
        const auto out = song.play (*device, 5, 12);
        CHECK (out.left[3 * 24000 - 1] == song.audio.left[8 * 24000 - 1]);
        CHECK (out.left[3 * 24000 + 480] == 0.0f);
    }
}
