#include "Sounds.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <ctime>
#include <random>

using namespace spritz;
using namespace spritz::analysis;

namespace
{
Audio tone (double hz, double seconds, float level = 0.5f, double from = 0)
{
    Audio audio;
    for (auto& c : audio.channels)
        for (int i = 0; i < (int) (seconds * 44100); ++i)
            c.push_back (i < from * 44100 ? 0.0f : level * (float) std::sin (2 * std::numbers::pi * hz * (i / 44100.0 - from)));
    return audio;
}

bool isSame (const std::vector<std::vector<Waveform::Column>>& a, const std::vector<std::vector<Waveform::Column>>& b)
{
    return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (auto& x, auto& y)
    {
        return std::equal (x.begin(), x.end(), y.begin(), y.end(), [] (auto& p, auto& q) { return p.low == q.low && p.mid == q.mid && p.high == q.high; });
    });
}
}

TEST_CASE ("Each band of a waveform shows its own part of the sound", "[waveform]")
{
    const auto middle = [] (double hz) { return makeWaveform (tone (hz, 2)).levels[0][400]; };
    const auto low = middle (50), mid = middle (800), high = middle (8000);

    CHECK (low.low > 230);
    CHECK (low.mid < 25);
    CHECK (low.high == 0);
    CHECK (mid.mid > 230);
    CHECK (mid.low < 25);
    CHECK (mid.high < 25);
    CHECK (high.high > 230);
    CHECK (high.mid < 25);
    CHECK (high.low == 0);
}

TEST_CASE ("A bass note is drawn as one piece and not as its single waves", "[waveform]")
{
    const auto columns = makeWaveform (tone (45, 2)).levels[0];
    const auto [lowest, highest] = std::minmax_element (columns.begin() + 100, columns.begin() + 800, [] (auto& a, auto& b) { return a.low < b.low; });
    CHECK (highest->low - lowest->low < 12);
}

TEST_CASE ("A beat is drawn where it is heard", "[waveform]")
{
    for (const double hz : { 60.0, 800.0, 9000.0 })
    {
        const auto columns = makeWaveform (tone (hz, 2, 0.5f, 1.0)).levels[0];
        const auto first = std::find_if (columns.begin(), columns.end(), [] (auto& c) { return std::max ({ c.low, c.mid, c.high }) > 40; });
        INFO (hz);
        CHECK (std::abs ((double) (first - columns.begin()) - Waveform::columnsPerSecond) <= 1.0);
    }
}

TEST_CASE ("Zooming out keeps every peak", "[waveform]")
{
    auto audio = tone (800, 60, 0.3f);
    for (auto& c : audio.channels)
        for (int i = 0; i < 40; ++i) c[(std::size_t) (44100 * 31 + i)] = 0.9f;

    const auto wave = makeWaveform (audio);
    CHECK (wave.seconds == Catch::Approx (60));
    CHECK (wave.levels[0].size() == 60 * 441);
    REQUIRE (wave.levels.size() > 3);

    const auto highest = [] (auto& level) { return std::max_element (level.begin(), level.end(), [] (auto& a, auto& b) { return a.high < b.high; }); };
    std::size_t step = 1;

    for (const auto& level : wave.levels)
    {
        CHECK (level.size() == (wave.levels[0].size() + step - 1) / step);
        CHECK (highest (level)->high == highest (wave.levels[0])->high);
        CHECK (std::abs ((double) (highest (level) - level.begin()) - 31.0 * 441 / (double) step) <= 1.0);
        step *= 4;
    }

    CHECK (wave.levels.back().size() <= 256);
}

TEST_CASE ("Quiet and loud masters of a track look the same, and silence stays flat", "[waveform]")
{
    const auto loud = makeWaveform (tone (800, 3, 0.9f)).levels[0][500], quiet = makeWaveform (tone (800, 3, 0.09f)).levels[0][500];
    CHECK (std::abs (loud.mid - quiet.mid) <= 1);

    Audio silence;
    for (auto& c : silence.channels) c.assign (44100, 0.0f);
    const auto flat = makeWaveform (silence);
    CHECK (std::all_of (flat.levels[0].begin(), flat.levels[0].end(), [] (auto& c) { return c.low + c.mid + c.high == 0; }));
    CHECK (makeWaveform (Audio {}).seconds == 0);
}

TEST_CASE ("Silence after a sound takes no longer to draw than sound", "[waveform]")
{
    const auto timeFor = [] (const Audio& audio)
    {
        const auto start = std::clock();
        (void) makeWaveform (audio);
        return (double) (std::clock() - start) / CLOCKS_PER_SEC;
    };

    // Filters that ring out reach numbers that processors handle a hundred times slower.
    auto fading = tone (100, 60);
    for (auto& c : fading.channels) std::fill (c.begin() + 44100, c.end(), 0.0f);
    CHECK (timeFor (fading) < 3 * timeFor (tone (100, 60)) + 0.05);
}

TEST_CASE ("Stems are drawn at the scale of the whole", "[waveform]")
{
    Stems stems { tone (50, 2, 0.6f), tone (100, 2, 0.0f), tone (800, 2, 0.2f), tone (8000, 2, 0.0f) };
    stems[3].channels[0].resize (44100);
    stems[3].channels[1].resize (44100);
    auto whole = stems[0];
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < whole.frames(); ++i) whole.channels[c][i] += stems[2].channels[c][i];

    const auto wave = makeWaveform (whole, &stems);
    for (const auto& s : wave.stems)
    {
        REQUIRE (s.size() == wave.levels.size());
        CHECK (s[0].size() == wave.levels[0].size());
    }
    CHECK (std::abs (wave.stems[0][0][400].low - wave.levels[0][400].low) < 8);
    CHECK (std::abs (wave.stems[2][0][400].mid - wave.levels[0][400].mid) < 12);
    CHECK (wave.stems[1][0][400].low == 0);
}

TEST_CASE ("A waveform survives being stored", "[waveform]")
{
    std::mt19937 random (3);
    Waveform wave = makeWaveform (sweepAt (44100, 90000));
    CHECK (pack (wave).size() < wave.levels[0].size() * 3 * 3 / 4);

    // The worst there can be, which is noise, and jumps from one end to the other.
    for (auto& c : wave.levels[0]) c = { (std::uint8_t) random(), (std::uint8_t) (random() % 2 * 255), (std::uint8_t) (random() % 90 == 0 ? 255 : 0) };

    const auto once = unpackWaveform (pack (wave));
    REQUIRE (once);
    CHECK (isSame ({ once->levels[0] }, { wave.levels[0] }));
    CHECK (once->seconds == Catch::Approx (wave.seconds).margin (0.0001));
    CHECK (once->stems[0].empty());

    Stems stems;
    stems.fill (sweepAt (44100, 90000));
    const auto withStems = makeWaveform (sweepAt (44100, 90000), &stems);
    const auto again = unpackWaveform (pack (withStems));
    REQUIRE (again);
    CHECK (isSame (again->levels, withStems.levels));
    for (std::size_t s = 0; s < stems.size(); ++s) CHECK (isSame (again->stems[s], withStems.stems[s]));

    CHECK (unpackWaveform (pack (Waveform {})).has_value() == false);
}

TEST_CASE ("A damaged stored waveform is noticed or read, but never a crash", "[waveform]")
{
    std::mt19937 random (5);
    const auto bytes = pack (makeWaveform (sweepAt (44100, 60000)));

    for (std::size_t length = 0; length < bytes.size(); length += 7)
        CHECK_FALSE (unpackWaveform (std::span (bytes).first (length)));

    for (int i = 0; i < 2000; ++i)
    {
        auto damaged = bytes;
        for (int n = 0; n < 3; ++n) damaged[random() % (n == 0 ? 16 : damaged.size())] = (unsigned char) random();
        (void) unpackWaveform (damaged);
    }
}
