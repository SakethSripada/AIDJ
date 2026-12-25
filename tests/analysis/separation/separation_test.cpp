#include "analysis/models/ModelFiles.h"
#include "analysis/separation/FrameTransform.h"
#include "analysis/separation/Separator.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace spritz;
using namespace spritz::analysis;

namespace
{
/** Kicks on the left more than on the right, a plucked bass line, a chord and noise at the end. */
Audio someMusic (double sampleRate, double seconds)
{
    Audio audio;
    audio.sampleRate = sampleRate;
    std::uint32_t seed = 7;

    for (std::size_t n = 0; n < (std::size_t) (seconds * sampleRate); ++n)
    {
        const double t = (double) n / sampleRate, beat = std::fmod (t, 0.5);
        const double kick = 0.5 * std::exp (-beat * 12) * std::sin (330 * beat), note = std::fmod (t, 0.25);
        const double hz = 55 * std::pow (2.0, ((int) (t / 0.5) % 4) * 3 / 12.0);
        double bass = 0;
        for (int k = 1; k <= 8; ++k) bass += 0.25 / k * std::exp (-note * (1 + k)) * std::min (note * 200, 1.0) * std::sin (2 * 3.14159265 * hz * k * note);
        const double chord = 0.06 * (std::sin (2 * 3.14159265 * 440 * t) + std::sin (2 * 3.14159265 * 554.4 * t) + std::sin (2 * 3.14159265 * 659.3 * t));
        seed = seed * 1664525 + 1013904223;
        const double noise = t > seconds * 0.8 ? 0.05 * (seed / 2147483648.0 - 1) : 0;
        audio.channels[0].push_back ((float) (kick + bass + chord + noise));
        audio.channels[1].push_back ((float) (0.7 * kick + bass + chord - noise));
    }

    return audio;
}

/** The largest sample of what the stems lack or have too much. */
float worstSum (const Audio& sound, const Stems& stems)
{
    float worst = 0;

    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t n = 0; n < sound.frames(); ++n)
        {
            float sum = 0;
            for (const auto& stem : stems) sum += stem.channels[c][n];
            worst = std::max (worst, std::abs (sum - sound.channels[c][n]));
        }

    return worst;
}

/** Gives the drums half of the sound, and the melody something that is wrong. */
struct Halves : Separator
{
    Status separate (const Audio& sound, Stems& stems, const Progress& progress) override
    {
        CHECK (sound.sampleRate == 44100);
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t n = 0; n < sound.frames(); ++n)
            {
                stems[(std::size_t) Stem::drums].channels[c][n] = 0.5f * sound.channels[c][n];
                stems[(std::size_t) Stem::melody].channels[c][n] = 1;
            }
        if (progress && ! progress (0.5)) return stopped;
        return Ok {};
    }
};

/** A folder with the models; tools/models makes them. */
std::string modelFolder()
{
    const auto* folder = std::getenv ("SPRITZ_TEST_MODELS");
    if (folder == nullptr || ! hasModels (folder, ModelSet::spleeter)) SKIP ("SPRITZ_TEST_MODELS isn't set to a folder with the models");
    return folder;
}
}

TEST_CASE ("The transform of the separators gives back the sound, also over its ends")
{
    const auto sound = someMusic (44100, 0.7).channels[0];
    std::vector<float> back (sound.size());
    FrameTransform transform;
    std::vector<std::complex<float>> bins (FrameTransform::numBins);

    for (std::int64_t start = FrameTransform::hop - FrameTransform::length; start < (std::int64_t) sound.size(); start += FrameTransform::hop)
    {
        transform.forward (sound, start, bins.data());
        transform.addInverse (bins.data(), back, start);
    }

    float worst = 0;
    for (std::size_t n = 0; n < sound.size(); ++n) worst = std::max (worst, std::abs (back[n] - sound[n]));
    CHECK (worst < 1.0e-5f);
}

TEST_CASE ("Stems add up to the sound at any sample rate, whatever the separator does")
{
    for (const double rate : { 44100.0, 48000.0, 22050.0 })
    {
        const auto sound = someMusic (rate, 0.8);
        Halves separator;
        const auto stems = separateWith (separator, sound, {});
        REQUIRE (stems);
        for (const auto& stem : *stems)
        {
            CHECK (stem.sampleRate == rate);
            CHECK (stem.frames() == sound.frames());
        }
        CHECK (worstSum (sound, *stems) < 1.0e-6f);
    }

    Halves separator;
    const auto nothing = separateWith (separator, {}, {});
    REQUIRE (nothing);
    CHECK ((*nothing)[0].frames() == 0);
}

TEST_CASE ("A separation can be stopped, and says so when the models are missing")
{
    Halves separator;
    const auto stopped = separateWith (separator, someMusic (44100, 0.2), [] (double) { return false; });
    REQUIRE_FALSE (stopped);
    CHECK (stopped.error().message == Separator::stopped.message);

    const auto missing = separate (someMusic (44100, 0.2), { "/nowhere" }, {});
    REQUIRE_FALSE (missing);
    CHECK_FALSE (missing.error().message.empty());
    CHECK_FALSE (Models { "/nowhere" }.canSeparate());
}

TEST_CASE ("Models are known by name and size, and damaged ones by their hash")
{
    const auto folder = std::filesystem::temp_directory_path() / "spritz-model-test";
    std::filesystem::create_directories (folder);
    const auto offered = std::ranges::count_if (modelFiles(), &ModelFile::isOffered);
    CHECK (missingModels (folder.string()).size() == (std::size_t) offered);

    for (const auto& model : modelFiles())
    {
        CHECK_FALSE (model.license.empty());
        CHECK_FALSE (model.source.empty());
        if (model.isOffered) CHECK (model.sha256.size() == 64);
    }

    const auto file = (folder / "abc.onnx").string();
    std::ofstream (file, std::ios::binary) << "abc";
    ModelFile model { ModelSet::beats, "abc.onnx", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "", "", "", true };
    CHECK (isPresent (folder.string(), model));
    CHECK (verify (file, model));

    std::ofstream (file, std::ios::binary) << "abd";
    CHECK (isPresent (folder.string(), model));
    CHECK_FALSE (verify (file, model));

    std::ofstream (file, std::ios::binary) << "ab";
    CHECK_FALSE (isPresent (folder.string(), model));
    CHECK_FALSE (verify (file, model));
    CHECK_FALSE (verify ((folder / "none.onnx").string(), model));
    std::filesystem::remove_all (folder);
}

TEST_CASE ("Spleeter tells the instruments apart without clicks between its windows")
{
    const Models models { modelFolder() };
    CHECK (models.canSeparate());

    // Longer than one window of 11.9 s.
    const auto sound = someMusic (44100, 20);
    double last = 0;
    const auto stems = separate (sound, models, [&] (double done)
    {
        CHECK (done >= last);
        CHECK (done <= 1);
        last = done;
        return true;
    });
    REQUIRE (stems);
    CHECK (last > 0.9);
    CHECK (worstSum (sound, *stems) < 1.0e-6f);

    // In the steady bass, a click would be a jump that is far larger than all others.
    const auto& bass = (*stems)[(std::size_t) Stem::bass].channels[0];
    double energy = 0;
    for (const float x : bass) energy += x * x;
    CHECK (std::sqrt (energy / (double) bass.size()) > 0.07);

    float largest = 0;
    for (std::size_t n = 44100; n + 1 < bass.size() * 3 / 4; ++n) largest = std::max (largest, std::abs (bass[n + 1] - bass[n]));
    CHECK (largest < 0.05f);

    CHECK_FALSE (separate (sound, models, [] (double done) { return done < 0.3; }));
}
