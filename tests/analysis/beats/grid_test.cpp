#include "Songs.h"
#include "analysis/beats/GridFinder.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <optional>

using namespace spritz;
using namespace spritz::analysis;
using Catch::Approx;

namespace
{
/** What the model would say if it heard some beats, each a moment late, at one frame or between two. */
BeatOdds oddsFor (const Song& song, int beatsPerBar = 4)
{
    const auto frames = (std::size_t) (song.audio.frames() / song.audio.sampleRate * MelSpectrogram::framesPerSecond) + 1;
    BeatOdds odds { std::vector<float> (frames, -6.0f), std::vector<float> (frames, -6.0f) };

    const auto mark = [&] (std::vector<float>& curve, double seconds, float height)
    {
        const double place = (seconds + BeatModel::lag) * MelSpectrogram::framesPerSecond;
        for (auto i = (std::size_t) std::max (0.0, place - 1); i < std::min (frames, (std::size_t) (place + 2)); ++i)
            curve[i] = std::max (curve[i], height - 4 * (float) std::abs ((double) i - place));
    };

    for (std::size_t i = 0; i + 1 < song.beats.size(); ++i)
    {
        if (i % 37 == 5) continue;                              // one it doesn't hear
        mark (odds.beat, song.beats[i], 4);
        if (i % 41 == 7) mark (odds.beat, (song.beats[i] + song.beats[i + 1]) / 2, 2);      // and one too many
        if (i % (std::size_t) beatsPerBar == 0) mark (odds.downbeat, song.beats[i], 3);
    }

    return odds;
}

GridEstimate gridOf (const Song& song, const BeatOdds* odds = nullptr)
{
    const auto& mono = song.audio.channels[0];
    const auto sound = dsp::SampleBuffer::create (mono, {}, song.audio.sampleRate);
    const auto audible = [] (float x) { return std::abs (x) > 0.001f; };
    const double start = (double) (std::find_if (mono.begin(), mono.end(), audible) - mono.begin()) / song.audio.sampleRate;
    return findGrid ({ *sound, OnsetCurve::of (mono, song.audio.sampleRate), MelSpectrogram::of (*sound), odds, start, (double) mono.size() / song.audio.sampleRate });
}

/** The largest distance in ms between the beats and the grid, beat 0 being the song's first downbeat. */
double worstError (const Song& song, const BeatGrid& grid)
{
    double worst = 0;
    for (std::size_t i = 0; i + 1 < song.beats.size(); ++i) worst = std::max (worst, std::abs (grid.secondsAt ((double) i) - song.beats[i]) * 1000);
    return worst;
}
}

TEST_CASE ("A steady track gets its exact tempo and beats that are right to half a millisecond", "[beats]")
{
    const double bpm = GENERATE (92.0, 118.0, 124.5, 128.0, 140.0);
    const bool hasModel = GENERATE (false, true);
    const Song song ({ .bpm = bpm, .start = 0.31 });
    const auto odds = oddsFor (song);
    const auto found = gridOf (song, hasModel ? &odds : nullptr);

    INFO (bpm << " BPM, " << (hasModel ? "with" : "without") << " the model");
    REQUIRE (found.grid.isSteady());
    CHECK (found.grid.bpm() == Approx (bpm).epsilon (1.0e-9));
    CHECK (worstError (song, found.grid) < 0.5);
    CHECK (found.confidence > 0.75f);
}

TEST_CASE ("A tempo that isn't round is measured", "[beats]")
{
    const Song song ({ .bpm = 126.37, .bars = 64 });
    const auto found = gridOf (song);
    CHECK (found.grid.bpm() == Approx (126.37).margin (0.002));
    CHECK (worstError (song, found.grid) < 1);
}

TEST_CASE ("Drum and bass is counted fast, with the snare on every second beat", "[beats]")
{
    const Song song ({ .bpm = 174, .start = 0.2, .bars = 64, .drums = Song::Drums::breakbeat });
    const auto odds = oddsFor (song);

    for (const auto* o : { (const BeatOdds*) nullptr, &odds })
    {
        const auto found = gridOf (song, o);
        CHECK (found.grid.bpm() == Approx (174).epsilon (1.0e-9));
        CHECK (worstError (song, found.grid) < 1);
    }
}

TEST_CASE ("The grid starts at the first downbeat, whatever comes before", "[beats]")
{
    SECTION ("a track that starts on its first sample")
    {
        const Song song ({ .start = 0 });
        CHECK (worstError (song, gridOf (song).grid) < 0.5);
    }

    SECTION ("silence")
    {
        const Song song ({ .start = 7.2 });
        CHECK (worstError (song, gridOf (song).grid) < 0.5);
    }

    SECTION ("a pickup")
    {
        Song song ({ .start = 1.5 });
        song.addPickup (1.5);
        const auto odds = oddsFor (song);
        CHECK (worstError (song, gridOf (song, &odds).grid) < 0.5);
    }
}

TEST_CASE ("A change of tempo gets an anchor where it happens", "[beats]")
{
    const Song song ({ .bpm = 100, .start = 0.25, .bars = 80 }, 32, 128);
    const auto odds = oddsFor (song);
    const auto found = gridOf (song, &odds);

    CHECK (found.kind == TempoPath::Kind::stepped);
    CHECK (found.grid.points().size() == 3);
    CHECK (worstError (song, found.grid) < 1);
}

TEST_CASE ("A drummer without a click is followed", "[beats]")
{
    const Song song ({ .bpm = 112, .start = 0.4, .bars = 64, .looseness = 9 });
    const auto odds = oddsFor (song);
    const auto found = gridOf (song, &odds);

    CHECK (found.kind == TempoPath::Kind::played);
    CHECK (worstError (song, found.grid) < 8);
    CHECK (found.confidence < gridOf (Song ({ .bpm = 112, .start = 0.4 })).confidence);
}

TEST_CASE ("The sample rate makes no difference to the grid", "[beats]")
{
    const Song low ({ .bpm = 126, .start = 0.1, .sampleRate = 44100 }), high ({ .bpm = 126, .start = 0.1, .sampleRate = 96000 });
    const auto a = gridOf (low).grid, b = gridOf (high).grid;
    CHECK (a.bpm() == Approx (b.bpm()).epsilon (1.0e-9));
    CHECK (std::abs (a.secondsAt (0) - b.secondsAt (0)) < 0.0003);
}

TEST_CASE ("Sound without a pulse gives no grid to rely on", "[beats]")
{
    std::mt19937 random (3);
    std::uniform_real_distribution<float> noise (-0.2f, 0.2f);
    std::vector<float> mono (44100 * 40);
    const bool isSilent = GENERATE (true, false);
    if (! isSilent) for (auto& x : mono) x = noise (random);

    const auto sound = dsp::SampleBuffer::create (mono, {}, 44100);
    const auto found = findGrid ({ *sound, OnsetCurve::of (mono, 44100), MelSpectrogram::of (*sound), nullptr, 0, 40 });
    CHECK ((! found.grid.isValid() || found.confidence < 0.6f));
}
