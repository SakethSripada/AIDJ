#include "../beats/Songs.h"
#include "analysis/key/KeyFinder.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::analysis;
using Catch::Approx;

TEST_CASE ("A tone is loudest in the bin of its pitch, with the magnitude the key model expects", "[key]")
{
    // The 45th quarter tone above the lowest.
    const double hz = NoteSpectrum::lowestHz * std::exp2 (45.0 / NoteSpectrum::binsPerOctave);

    for (double rate : { 44100.0, 48000.0 })
    {
        std::vector<float> tone ((std::size_t) (rate * 4));
        for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = (float) (0.5 * std::sin (2 * std::numbers::pi * hz * (double) i / rate));

        const auto notes = NoteSpectrum::of (*dsp::SampleBuffer::create (tone, {}, rate));
        REQUIRE (notes.frames == 21);
        std::size_t loudest = 0;
        for (std::size_t b = 0; b < NoteSpectrum::numBins; ++b) if (notes.values[b * notes.frames + 10] > notes.values[loudest * notes.frames + 10]) loudest = b;
        CHECK (loudest == 45);

        // Half the amplitude, times the root of the length of the window.
        const double cycles = 1 / (std::exp2 (2.0 / 24) - 1) * (std::exp2 (2.0 / 24) + 1);
        CHECK (std::expm1 (notes.values[45 * notes.frames + 10]) == Approx (0.25 * std::sqrt (cycles * 44100 / hz)).epsilon (0.01));
    }
}

TEST_CASE ("The key of a song is found", "[key]")
{
    const Song song ({ .bpm = 120, .bars = 16 });
    const auto found = findKey (*dsp::SampleBuffer::create (song.audio.channels[0], {}, 44100), nullptr);
    REQUIRE (found.key);
    INFO (found.key->name());
    CHECK ((*found.key == Key { 9, true } || *found.key == Key { 0, false }));       // the same notes
    CHECK (std::abs (found.tuningCents) < 8);
    CHECK (found.confidence > 0);
    CHECK (found.confidence <= 1);
}

TEST_CASE ("A detuned song has the same key and says by how much it is off", "[key]")
{
    // Played 30 cents faster than it was made.
    const Song song ({ .bpm = 120, .bars = 16 });
    const auto found = findKey (*dsp::SampleBuffer::create (song.audio.channels[0], {}, 44100 * std::exp2 (30.0 / 1200)), nullptr);
    REQUIRE (found.key);
    CHECK ((*found.key == Key { 9, true } || *found.key == Key { 0, false }));
    CHECK (found.tuningCents == Approx (30).margin (8));
}

TEST_CASE ("Drums have no key to rely on", "[key]")
{
    std::mt19937 random (5);
    std::uniform_real_distribution<float> noise (-1, 1);
    std::vector<float> drums (44100 * 20);
    for (std::size_t i = 0; i < drums.size(); ++i) drums[i] = 0.5f * noise (random) * std::exp (-(float) (i % 11025) / 3000);
    CHECK (findKey (*dsp::SampleBuffer::create (drums, {}, 44100), nullptr).confidence < 0.2f);
}

TEST_CASE ("Silence has no key", "[key]")
{
    const auto found = findKey (*dsp::SampleBuffer::create (std::vector<float> (44100 * 10), {}, 44100), nullptr);
    CHECK (! found.key);
    CHECK (found.confidence == 0);
}
