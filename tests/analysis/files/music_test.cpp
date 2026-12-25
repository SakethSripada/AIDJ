#include "Sounds.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <ctime>

using namespace spritz;
using namespace spritz::analysis;

namespace
{
/** Made with tools/music. */
std::filesystem::path musicFolder()
{
    const auto* folder = std::getenv ("SPRITZ_TEST_MUSIC");
    if (folder == nullptr) SKIP ("SPRITZ_TEST_MUSIC isn't set");
    return folder;
}

double secondsFor (const auto& work)
{
    const auto start = std::clock();            // of the processor, as others may be using it, too
    work();
    return (double) (std::clock() - start) / CLOCKS_PER_SEC;
}

struct Match { int lag = 0; double error = 0; };

/** By how much one sound comes later than the other, and how much is left if that is taken away. */
Match compare (const std::vector<float>& sound, const std::vector<float>& original, std::size_t at)
{
    Match best { 0, 1e9 };
    constexpr std::size_t length = 16384;

    for (int lag = -2500; lag <= 2500; ++lag)
    {
        double error = 0, sum = 0;
        for (std::size_t i = at; i < at + length; ++i)
        {
            const double difference = sound[(std::size_t) ((int) i + lag)] - original[i];
            error += difference * difference;
            sum += original[i] * original[i];
        }
        if (const double result = 10 * std::log10 (error / sum + 1e-20); result < best.error) best = { lag, result };
    }

    return best;
}
}

TEST_CASE ("Every format gives back the track it was made from", "[decode][music]")
{
    const auto folder = musicFolder();

    for (const auto& entry : std::filesystem::directory_iterator (folder / "formats"))
    {
        const auto name = entry.path().filename().string();
        if (! entry.is_regular_file() || name.ends_with (".json")) continue;

        const auto audio = decode (entry.path().string());
        INFO (name << (audio ? "" : ": " + audio.error().message));
        REQUIRE (audio);

        auto original = decode ((folder / "generated" / name.substr (0, name.find ('.')) / "mix.wav").string());
        REQUIRE (original);
        const bool isMono = name.find ("mono") != std::string::npos;
        if (isMono)
            for (std::size_t i = 0; i < original->frames(); ++i) original->channels[0][i] = (original->channels[0][i] + original->channels[1][i]) / 2;
        *original = resample (*original, audio->sampleRate);

        const auto match = compare (audio->channels[0], original->channels[0], (std::size_t) (audio->sampleRate * 40));
        const auto seconds = (double) audio->frames() / audio->sampleRate;
        WARN (name << ": " << audio->frames() << " frames, " << seconds << " s, lag " << match.lag << ", error " << match.error << " dB");

        CHECK (match.lag == (name.find ("noheader") != std::string::npos ? 1105 : 0));
        const bool isLossless = name.ends_with ("wav") || name.ends_with ("flac") || name.ends_with ("aiff") || name.find ("alac") != std::string::npos;
        const bool wasConverted = audio->sampleRate != 44100;          // by FFmpeg, whose filter begins lower than ours
        CHECK (match.error < (isLossless ? wasConverted ? -45 : -80 : -20));
    }
}

TEST_CASE ("Damaged music is read as far as it goes", "[decode][music]")
{
    for (const auto& entry : std::filesystem::directory_iterator (musicFolder() / "formats" / "broken"))
    {
        const auto name = entry.path().filename().string();
        const auto audio = decode (entry.path().string());
        WARN (name << ": " << (audio ? std::to_string (audio->frames()) + " frames" : audio.error().message));
        CHECK ((bool) audio == (name != "empty.wav" && name != "text.mp3" && name != "header_only.wav"));
    }
}

TEST_CASE ("A track is ready in little time", "[music][speed]")
{
    const auto folder = musicFolder();
    Audio audio, converted;
    Waveform wave;
    AssetRef asset;
    std::string key;
    const auto file = (folder / "formats" / "house_am_124.cbr320.mp3").string();

    const double keyTime = secondsFor ([&] { key = Cache::keyOf (file); });
    const double decoding = secondsFor ([&] { audio = *decode (file); });
    const double converting = secondsFor ([&] { converted = resample (audio, 48000); });
    const double drawing = secondsFor ([&] { wave = makeWaveform (audio); });
    const double storing = secondsFor ([&] { asset = makeAsset (audio, audio.sampleRate); });
    const auto packed = pack (wave);

    WARN ("key " << keyTime << " s, decoding " << decoding << " s, converting " << converting << " s, waveform " << drawing << " s, asset " << storing
                 << " s, waveform of " << packed.size() / 1000 << " kB");
    CHECK (decoding + converting + drawing < 4);
}
