#include "Sounds.h"
#include "media/PcmAsset.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace spritz;
using namespace spritz::analysis;

TEST_CASE ("Converting the rate moves nothing in time and adds nothing", "[resample]")
{
    const auto [from, to] = GENERATE (std::pair { 48000.0, 44100.0 }, std::pair { 44100.0, 48000.0 }, std::pair { 96000.0, 44100.0 },
                                      std::pair { 22050.0, 48000.0 }, std::pair { 44100.0, 44099.0 });
    INFO (from << " to " << to);
    const int frames = (int) (from * 0.8);
    const auto result = resample (sweepAt (from, frames), to);
    CHECK (result.sampleRate == to);
    CHECK (result.frames() == (std::size_t) std::ceil (frames * to / from));

    // A shift of a hundredth of a frame would already leave an error of about -60 dB.
    CHECK (errorAt (result, 0, 0) < -110);
    CHECK (errorAt (result, 1, 0) < -110);
}

TEST_CASE ("Converting the rate removes what the new one can't hold", "[resample]")
{
    Audio high;
    high.sampleRate = 96000;
    for (auto& c : high.channels)
        for (int i = 0; i < 96000; ++i) c.push_back ((float) std::sin (2 * std::numbers::pi * 23000 * i / 96000));

    const auto result = resample (high, 44100);
    double peak = 0;
    for (std::size_t i = 2000; i < 42000; ++i) peak = std::max (peak, (double) std::abs (result.channels[0][i]));
    CHECK (peak < 1e-6);
}

TEST_CASE ("Converting nothing, or to the same rate, changes nothing", "[resample]")
{
    CHECK (resample (Audio {}, 48000).frames() == 0);
    const auto audio = sweepAt (44100, 1000);
    CHECK ((resample (audio, 44100).channels == audio.channels));
}

TEST_CASE ("A track in memory is what was decoded", "[asset]")
{
    Audio audio = sweepAt (44100, 20000);
    for (auto& c : audio.channels)
        for (auto& x : c) x = std::round (x * 32768.0f) / 32768.0f;

    const auto asset = makeAsset (audio, 44100);
    REQUIRE (asset != nullptr);
    REQUIRE (asset->frames() == 20000);
    CHECK (asset->stems() == 1);

    std::vector<float> left (20000), right (20000);
    REQUIRE (asset->read (0, 0, left, right));
    CHECK ((left == audio.channels[0]));
    CHECK ((right == audio.channels[1]));
}

TEST_CASE ("Stems in memory add up to the track, at another rate and with one a little short", "[asset]")
{
    Stems stems;
    const auto whole = sweepAt (48000, 40000);
    for (std::size_t s = 0; s < stems.size(); ++s)
    {
        stems[s] = whole;
        for (auto& c : stems[s].channels)
            for (auto& x : c) x *= s == 0 ? 1.75f : -0.25f;       // the first is louder than full scale would be
    }
    for (auto& c : stems[2].channels) c.resize (39990);

    const auto asset = makeAsset (whole, 44100, &stems);
    REQUIRE (asset != nullptr);
    CHECK (asset->stems() == numStems);

    Audio sum;
    for (auto& c : sum.channels) c.resize ((std::size_t) asset->frames());
    std::vector<float> left (sum.frames()), right (sum.frames());

    for (int s = 0; s < numStems; ++s)
    {
        REQUIRE (asset->read (s, 0, left, right));
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            sum.channels[0][i] += left[i];
            sum.channels[1][i] += right[i];
        }
    }

    CHECK (errorAt (sum, 0, 0) < -75);
    CHECK (errorAt (sum, 1, 0) < -75);
}
