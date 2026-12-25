#include "ui/live/HeardSnapshots.h"
#include "ui/live/PreviewPlayer.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using Catch::Approx;

namespace
{
constexpr double rate = 44100, blockSeconds = 512 / rate;

/** An engine that plays one track at its own tempo, 512 frames at a time. */
engine::Snapshot after (int blocks)
{
    engine::Snapshot s;
    s.frame = blocks * 512;
    s.hostTimeNs = (std::uint64_t) ((100.0 + (blocks - 1) * blockSeconds) * 1.0e9);
    s.bpm = 120;
    s.beat = (double) s.frame / rate * 2.0;
    auto& d = s.decks[0];
    d.isLoaded = d.isPlaying = true;
    d.track = 7;
    d.rate = 1;
    d.sourceSeconds = 30 + (double) s.frame / rate;
    d.beat = d.sourceSeconds * 2;
    return s;
}

struct Tone final : PcmAsset
{
    Frame frames() const override               { return 44100; }
    int stems() const override                  { return 1; }
    bool read (int, Frame start, std::span<float> left, std::span<float> right) const noexcept override
    {
        for (std::size_t i = 0; i < left.size(); ++i) left[i] = right[i] = start + (Frame) i < frames() && start + (Frame) i >= 0 ? 0.5f : 0.0f;
        return true;
    }
};
}

TEST_CASE ("the window shows what is heard, evenly between the reports", "[live]")
{
    constexpr double latency = 0.030;           // from the time of a block until its last frame is heard
    ui::HeardSnapshots heard;
    const auto grid = std::make_shared<Track>();
    grid->fileGrid = BeatGrid::steady (0, 120);
    const auto tracks = [&] (TrackId) -> TrackRef { return grid; };

    double worst = 0;
    int blocks = 0;
    for (int frame = 0; frame < 300; ++frame)
    {
        const double now = 100.5 + frame / 60.0;
        while (100.0 + blocks * blockSeconds <= now) ++blocks;
        heard.add (after (blocks), latency, rate);

        // The frame that is heard now went out so much earlier.
        const double expected = 30 + now - 100.0 + blockSeconds - latency;
        const auto s = heard.at (now, tracks);
        if (frame < 5) continue;
        worst = std::max (worst, std::abs (s.decks[0].sourceSeconds - expected));
        CHECK (s.decks[0].beat == Approx (s.decks[0].sourceSeconds * 2).margin (1e-9));
    }
    CHECK (worst < 0.0002);
}

TEST_CASE ("times that shake don't shake the picture", "[live]")
{
    ui::HeardSnapshots heard;
    double last = 0, worst = 0;
    int blocks = 0;
    for (int frame = 0; frame < 300; ++frame)
    {
        const double now = 100.5 + frame / 60.0;
        while (100.0 + blocks * blockSeconds <= now) ++blocks;
        auto s = after (blocks);
        s.hostTimeNs += (std::uint64_t) (blocks * 7919 % 2000) * 1000;      // up to 2 ms late
        heard.add (s, 0.03, rate);
        const double at = heard.at (now, {}).decks[0].sourceSeconds;
        if (frame > 60) worst = std::max (worst, std::abs (at - last - 1.0 / 60.0));
        last = at;
    }
    CHECK (worst < 0.0003);
}

TEST_CASE ("without news everything stands still soon", "[live]")
{
    ui::HeardSnapshots heard;
    heard.add (after (10), 0.03, rate);
    CHECK (heard.at (200, {}).decks[0].sourceSeconds == Approx (heard.at (300, {}).decks[0].sourceSeconds));
    CHECK (heard.at (200, {}).decks[0].sourceSeconds < after (10).decks[0].sourceSeconds + 0.3);
}

TEST_CASE ("a preview plays in the headphones and ends by itself", "[live]")
{
    ui::PreviewPlayer player;
    player.prepare (48000, 256);
    player.setVolume (0.5f);
    player.play (std::make_shared<Tone>(), 0.5, 44100, 1.0f);
    std::vector<float> left (256), right (256);
    float loudest = 0;
    int blocks = 0;
    for (; blocks < 1000 && player.isPlaying(); ++blocks)
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        player.addTo (left.data(), right.data(), 256);
        for (const float x : left) loudest = std::max (loudest, x);
    }
    CHECK (blocks * 256 / 48000.0 == Approx (0.5).margin (0.02));
    CHECK (loudest == Approx (0.25f).margin (0.04));
    player.stop();
    for (int i = 0; i < 10; ++i) player.addTo (left.data(), right.data(), 256);
    std::fill (left.begin(), left.end(), 0.0f);
    player.addTo (left.data(), right.data(), 256);
    CHECK (*std::max_element (left.begin(), left.end()) == 0.0f);
}
