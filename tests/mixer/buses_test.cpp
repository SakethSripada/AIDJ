#include "Measure.h"
#include "../dsp/PeakMeasurement.h"
#include "engine/mixer/Crossfader.h"
#include <catch2/catch_test_macros.hpp>
#include <limits>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

namespace
{
constexpr Frame second = 44100;

/** What the all-passes of the isolator leave of the peak of a single sample. */
double peakThroughIsolator()
{
    MixerRig rig;
    rig.play (0, [] (Frame n, int, int) { return n == 5 ? 1.0f : 0.0f; });
    rig.advance (second / 10);
    return peak (rig.takeDeck (0).left());
}
}

TEST_CASE ("The parameter table is complete and in order")
{
    for (int i = 0; i < numDeckParams; ++i)
    {
        const auto& info = deckParameters()[(std::size_t) i];
        INFO (info.id);
        CHECK (info.defaultValue >= info.min);
        CHECK (info.defaultValue <= info.max);
        CHECK_FALSE (info.description.empty());
        CHECK (findDeckParam (3, info.id) == ParamId { 3, (std::uint8_t) i });
    }

    CHECK (findDeckParam (0, "echo.time") == fxSetting (0, Fx::echo, 0));
    CHECK (infoFor (masterParam (MasterParam::crossfader)).id == "crossfader");
    CHECK_FALSE (findDeckParam (0, "nothing").has_value());
}

TEST_CASE ("Untouched, a deck goes through at its own level")
{
    MixerRig rig;
    rig.play (0, noise (0.2f));
    rig.advance (second);
    const auto out = rig.takeMaster().left();
    CHECK (std::abs (db (rms (part (out, 4410, second)) / (0.2 / std::sqrt (3.0)))) < 0.1);
}

TEST_CASE ("The crossfader closes fully at its ends and keeps the power even between")
{
    for (float curve : { 0.0f, 1.0f })
    {
        for (float end : { 0.965f, 1.0f })
        {
            CHECK (mix::Crossfader::gains (end, curve, 0).left == 0);
            CHECK (mix::Crossfader::gains (end, curve, 0).right == 1);
            CHECK (mix::Crossfader::gains (-end, curve, 0).right == 0);
            CHECK (mix::Crossfader::gains (-end, curve, 0).left == 1);
        }
    }

    for (float x = -1; x <= 1; x += 0.05f)
    {
        const auto even = mix::Crossfader::gains (x, 0, 0), same = mix::Crossfader::gains (x, 0, 1);
        CHECK (std::abs (even.left * even.left + even.right * even.right - 1) < 1.0e-5);
        CHECK (std::abs (same.left + same.right - 1) < 1.0e-5);
    }

    // Halfway between a blend and a cut both sides are open in the middle, and still close evenly on the way out.
    CHECK (std::abs (mix::Crossfader::gains (0, 0.5f, 0).left - 1) < 1.0e-4);
    CHECK (std::abs (mix::Crossfader::gains (0, 0.5f, 0).right - 1) < 1.0e-4);
    for (float curve = 0; curve <= 1; curve += 0.1f)
        for (float x = -1; x < 0.95f; x += 0.05f)
        {
            CHECK (mix::Crossfader::gains (x + 0.05f, curve, 0).left <= mix::Crossfader::gains (x, curve, 0).left + 1.0e-5f);
            CHECK (mix::Crossfader::gains (x + 0.05f, curve, 0).right >= mix::Crossfader::gains (x, curve, 0).right - 1.0e-5f);
        }

    CHECK (mix::Crossfader::gains (0, 1, 0).left == 1);
    CHECK (mix::Crossfader::gains (0, 1, 0).right == 1);
}

TEST_CASE ("In the middle of the crossfader the same track on both sides is as loud as one")
{
    const auto play = [] (bool same)
    {
        MixerRig rig;
        rig.play (0, noise (0.2f, 1));
        rig.play (1, noise (0.2f, same ? 1 : 2));
        rig.snap (deckParam (0, DeckParam::crossfaderSide), -1);
        rig.snap (deckParam (1, DeckParam::crossfaderSide), 1);
        rig.advance (3 * second);
        return db (rms (part (rig.takeMaster().left(), 2 * second, 3 * second)) / (0.2 / std::sqrt (3.0)));
    };

    CHECK (std::abs (play (false)) < 0.15);
    CHECK (std::abs (play (true)) < 0.15);
}

TEST_CASE ("Nothing gets past the limiter")
{
    // Low and high noise at far too high a level, square waves, and single huge samples.
    const std::vector<Source> sounds
    {
        noise (4), sine (60, 8), sine (11025.5, 3), sine (997, 1.2f),
        [] (Frame n, int, int c) { return (n / (50 + 13 * c)) % 2 == 0 ? 3.0f : -3.0f; },
        [] (Frame n, int, int) { return n % 3001 == 0 ? 100.0f : 0.1f * noiseAt (n, 5); }
    };

    for (std::size_t i = 0; i < sounds.size(); ++i)
    {
        MixerRig rig;
        rig.play (0, sounds[i]);
        rig.play (1, noise (1, 9));
        rig.snap (deckParam (0, DeckParam::cue), 1);
        rig.snap (masterParam (MasterParam::headphoneGain), 1);
        rig.advance (second);
        INFO (i);
        CHECK (dsp::test::truePeakDb (rig.takeMaster().left()) <= -1.0);
        CHECK (dsp::test::truePeakDb (rig.takeCue().left()) <= -1.0);
        CHECK (rig.mixer.takeLevels().limiterReduction > 0.5f);
    }
}

TEST_CASE ("Below the ceiling the limiter does nothing, and the outputs are in line")
{
    MixerRig rig;
    rig.play (0, [] (Frame n, int, int) { return n == 500 ? 0.5f : 0.0f; });
    rig.snap (deckParam (0, DeckParam::cue), 1);
    rig.snap (masterParam (MasterParam::headphoneGain), 1);
    rig.snap (masterParam (MasterParam::headphoneSplit), 1);
    rig.advance (2048);
    const auto master = rig.takeMaster(), cue = rig.takeCue(), deck = rig.takeDeck (0);
    CHECK (master.left() == deck.left());
    CHECK (rig.mixer.takeLevels().limiterReduction < 0.001f);

    const auto place = [] (const std::vector<float>& x) { return std::max_element (x.begin(), x.end()) - x.begin(); };
    CHECK (place (cue.channels[0]) == place (master.left()));
    CHECK (place (cue.channels[1]) == place (master.left()));
}

TEST_CASE ("The headphones hear a deck before its fader")
{
    MixerRig rig;
    rig.play (0, sine (440, 0.4f));
    rig.snap (deckParam (0, DeckParam::fader), 0);
    rig.snap (deckParam (0, DeckParam::cue), 1);
    rig.snap (masterParam (MasterParam::headphoneSplit), 1);
    rig.snap (masterParam (MasterParam::headphoneGain), 1);
    rig.advance (second / 2);
    auto cue = rig.takeCue();
    CHECK (std::abs (db (toneLevel (part (cue.channels[0], 5000, 20000), 440) / 0.4)) < 0.1);
    CHECK (peak (cue.channels[1]) == 0);
    CHECK (peak (rig.takeMaster().left()) == 0);

    rig.snap (masterParam (MasterParam::headphoneSplit), 0);
    rig.snap (masterParam (MasterParam::headphoneMix), 1);
    rig.advance (second / 10);
    CHECK (peak (rig.takeCue().channels[0]) == 0);
}

TEST_CASE ("The level of the master leaves headphones and booth alone")
{
    MixerRig rig;
    rig.play (0, sine (200, 0.4f));
    rig.snap (masterParam (MasterParam::headphoneGain), 1);
    rig.snap (masterParam (MasterParam::headphoneMix), 1);
    rig.advance (second / 2);

    for (float level : { 0.25f, 1.0f, 2.0f, 1.0f })
    {
        rig.set (masterParam (MasterParam::gain), level);
        rig.advance (second / 10);
        (void) rig.takeMaster();
        (void) rig.takeCue();
        (void) rig.takeBooth();
        rig.advance (3 * second);
        const auto expected = std::min (0.4f * level, 0.86f);
        CHECK (std::abs (db (toneLevel (rig.takeMaster().left(), 200) / expected)) < 0.3);

        for (const auto& out : { rig.takeCue().left(), rig.takeBooth().left() })
        {
            CHECK (std::abs (db (toneLevel (out, 200) / 0.4)) < 0.1);
            CHECK (loudestClick (out) < -90);
        }
    }

    CHECK (rig.allocations == 0);
}

TEST_CASE ("After a long silence the first sound is whole")
{
    MixerRig rig;
    rig.play (0, sine (440, 1.5f));
    rig.snap (deckParam (0, DeckParam::cue), 1);
    rig.advance (second);
    rig.stop (0);
    rig.advance (8 * second);
    (void) rig.takeMaster();
    (void) rig.takeCue();
    const Frame start = rig.frame;
    rig.play (0, [=] (Frame n, int, int) { return n == start + 5 ? 0.5f : 0.0f; });
    rig.advance (second / 10);
    CHECK (std::abs (peak (rig.takeMaster().left()) - 0.5 * peakThroughIsolator()) < 1.0e-6);
}

TEST_CASE ("The music makes room for a voice, through its pauses, and the booth doesn't hear it")
{
    MixerRig rig;
    rig.play (0, sine (440, 0.2f));
    rig.snap (masterParam (MasterParam::micGain), 1);

    // 300 ms of voice, 200 ms of pause.
    rig.mic = [] (Frame n, int, int) { return n < 4 * second && n % (second / 2) < second * 3 / 10 ? 0.2f * (float) std::sin (0.2 * (double) n) : 0.0f; };
    rig.advance (8 * second);
    CHECK (rig.allocations == 0);
    const auto booth = rig.takeBooth().left(), master = rig.takeMaster().left();
    const auto level = [&] (double from, double to) { return db (toneLevel (part (booth, from * second, to * second), 440) / 0.2); };

    CHECK (std::abs (level (2, 2.4) + 12) < 0.5);
    for (double t = 1.5; t < 4; t += 0.05) CHECK (level (t, t + 0.05) < -11);
    CHECK (std::abs (level (7.5, 8)) < 0.1);
    CHECK (toneLevel (part (booth, 2 * second, 3 * second), 0.2 * second / (2 * std::numbers::pi)) < 0.001);
    CHECK (toneLevel (part (master, 2 * second, 2.25 * second), 0.2 * second / (2 * std::numbers::pi)) > 0.1);
}

TEST_CASE ("Numbers that are none are caught, and the deck comes back")
{
    for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 1.0e20f })
    {
        MixerRig rig;
        rig.play (0, [=] (Frame n, int, int) { return n == 5000 ? bad : 0.3f * (float) std::sin (0.05 * (double) n); });
        rig.play (1, sine (300, 0.1f));
        rig.snap (fxAmount (0, Fx::echo), 1);
        rig.snap (fxAmount (0, Fx::flanger), 1);
        rig.advance (second);
        const auto out = rig.takeMaster().left();
        CHECK (std::all_of (out.begin(), out.end(), [] (float x) { return std::isfinite (x); }));
        CHECK (rig.mixer.takeLevels().badDecks == 1);
        CHECK (rms (part (out, second / 2, second)) > 0.1);
        CHECK (rig.mixer.takeLevels().badDecks == 0);
    }
}

TEST_CASE ("The meters show what is there")
{
    MixerRig rig;
    rig.play (0, [] (Frame n, int stem, int) { return stem == 1 ? 0.4f * (float) std::sin (0.05 * (double) n) : 0.0f; }, true);
    rig.snap (deckParam (0, DeckParam::fader), 0.5f);
    rig.advance (second / 10);
    (void) rig.mixer.takeLevels();
    rig.advance (4 * second);
    const auto levels = rig.mixer.takeLevels();
    CHECK (std::abs (levels.deckPeakBeforeFader[0][0] - 0.4f) < 0.03f);
    CHECK (std::abs (levels.deckPeak[0][0] - 0.2f) < 0.02f);
    CHECK (std::abs (levels.stemLevel[0][1] - 0.4f / std::sqrt (2.0f)) < 0.01f);
    CHECK (levels.stemLevel[0][0] == 0);
    CHECK (std::abs (levels.masterPeak[0] - 0.2f) < 0.02f);

    // A tone at 351 Hz on both sides: its level in dBFS, less about 0.6.
    CHECK (std::abs (levels.shortTermLoudness - (db (0.2) - 0.6)) < 0.8);
}

namespace
{
struct Tone final : PcmAsset
{
    explicit Tone (Frame n, double hz = 441) : length (n), frequency (hz) {}
    Frame frames() const override { return length; }
    int stems() const override { return 1; }

    bool read (int, Frame start, std::span<float> left, std::span<float> right) const noexcept override
    {
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const Frame n = start + (Frame) i;
            left[i] = right[i] = n < 0 || n >= length ? 0.0f : 0.3f * (float) std::sin (2 * std::numbers::pi * frequency * (double) n / second);
        }
        return true;
    }

    Frame length;
    double frequency;
};
}

TEST_CASE ("Samples start to the frame, loop, and stop without a click")
{
    const Tone tone (second);
    MixerRig rig;
    rig.advance (quantum * 10);
    rig.mixer.playSample (3, tone, 1, false, 0, false, 0, 0, 17);
    CHECK (rig.mixer.isPlaying (3));
    (void) rig.takeMaster();
    rig.advance (second);
    const auto out = rig.takeMaster().left();
    const auto start = (std::size_t) (17 + rig.mixer.latency());
    CHECK (peak (part (out, 0, (double) start + 1)) == 0);
    CHECK (std::abs (out[start + 25] - 0.3f) < 0.001f);
    rig.advance (quantum * 2);
    CHECK_FALSE (rig.mixer.isPlaying (3));

    // Ten cycles, over and over.
    rig.mixer.playSample (0, tone, 1, true, 0, false, 0, 1000);
    rig.advance (second);
    CHECK (rig.mixer.isPlaying (0));
    (void) rig.takeMaster();

    const Tone low (10 * second, 200);
    rig.mixer.playSample (0, low, 1, false, 0, false, 0, 0);
    rig.advance (second / 4 + quantum * 3);
    (void) rig.takeMaster();
    rig.mixer.playSample (0, low, 1, false, 0, false, 0, 0);
    rig.advance (second / 4 + quantum * 5);
    rig.mixer.stopSample (0);
    CHECK_FALSE (rig.mixer.isPlaying (0));
    rig.advance (second / 4);
    CHECK (loudestClick (rig.takeMaster().left()) < -62);
}

TEST_CASE ("A sample in sync starts on a beat and takes its beats at any tempo")
{
    const Tone tone (second * 2);                       // four beats at 120
    MixerRig rig;
    rig.bpm = 126;
    rig.advanceBeats (1.3);
    rig.mixer.playSample (0, tone, 1, true, 4, true, 0, 0);
    rig.advanceBeats (0.5);
    CHECK (peak (rig.takeMaster().left()) == 0);
    const Frame begin = rig.frame;
    rig.advanceBeats (6);
    const auto out = rig.takeMaster().left();
    const double onset = 2 * rig.framesPerBeat() - (double) begin + rig.mixer.latency();
    CHECK (peak (part (out, 0, onset - 10)) < 0.001);
    CHECK (peak (part (out, onset, onset + 60)) > 0.28);
    CHECK (std::abs (toneLevel (part (out, onset + 5000, onset + 60000), 441 * 1.05) - 0.3) < 0.01);
}

TEST_CASE ("Everything at once: repeatable, without allocations, and at a reasonable cost")
{
    const auto play = []
    {
        MixerRig rig (44100, 4);
        for (int d = 0; d < 4; ++d)
        {
            rig.play (d, noise (0.1f, d), true);
            for (int f = 0; f < numFx; ++f) rig.snap (fxAmount (d, (Fx) f), 0.5f);
            rig.snap (fxStems (d, Fx::echo), 8);
            rig.snap (deckParam (d, DeckParam::highPass), 60);
            rig.snap (deckParam (d, DeckParam::lowPass), 12000);
        }

        for (int i = 0; i < 40; ++i)
        {
            rig.set (fxSetting (i % 4, Fx::roll, 0), i % 3 == 0 ? 0.25f : 1.0f);
            rig.set (fxStems (i % 4, Fx::crush), (float) (i % 16));
            rig.set (fxAmount (i % 4, (Fx) (i % numFx)), (float) (i % 5) / 4.0f);
            rig.set (deckParam ((i + 1) % 4, DeckParam::highPass), i % 2 == 0 ? 20.0f : 900.0f);
            rig.advance (3000);
        }

        CHECK (rig.allocations == 0);
        return rig.takeMaster();
    };

    const auto first = play(), second = play();
    CHECK (first.channels == second.channels);
}

TEST_CASE ("The same holds at other sample rates")
{
    for (double rate : { 48000.0, 96000.0 })
    {
        MixerRig rig (rate, 2);
        rig.play (0, sine (1000, 0.25f, rate));
        rig.snap (deckParam (0, DeckParam::low), 0);
        rig.advance ((Frame) rate / 2);
        auto out = rig.takeMaster().left();
        CHECK (std::abs (db (toneLevel (part (out, rate / 4, rate / 2), 1000, rate) / 0.25)) < 0.3);

        for (int f = 0; f < numFx; ++f) rig.set (fxAmount (0, (Fx) f), 1);
        rig.play (1, noise (2));
        rig.advance ((Frame) rate);
        out = rig.takeMaster().left();
        CHECK (dsp::test::truePeakDb (out) <= -1.0);
        CHECK (rig.allocations == 0);
    }
}
