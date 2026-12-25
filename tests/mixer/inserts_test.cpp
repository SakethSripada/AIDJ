#include "Measure.h"
#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

namespace
{
constexpr Frame second = 44100;
constexpr std::array inserts { Fx::flanger, Fx::phaser, Fx::gate, Fx::crush, Fx::roll };

/** Its frame number, as a sound. */
Source counter()    { return [] (Frame n, int, int) { return (float) (n % 100000) * 1.0e-6f; }; }
}

TEST_CASE ("Effects can be switched at any moment without a click")
{
    for (auto effect : { Fx::echo, Fx::reverb, Fx::flanger, Fx::phaser, Fx::roll })
    {
        MixerRig rig;
        rig.play (0, sine (200, 0.3f));
        rig.advance (second / 4);
        (void) rig.takeDeck (0);

        for (int i = 0; i < 12; ++i)
        {
            rig.set (fxAmount (0, effect), i % 2 == 0 ? 1.0f : 0.0f);
            rig.advance (3000 + 1711 * i);
        }

        INFO (nameOf (effect));
        CHECK (loudestClick (rig.takeDeck (0).left()) < -62);
    }

    // These two make sounds of their own above 6 kHz: the steps of the gate, and the crushing.
    for (auto effect : { Fx::gate, Fx::crush })
    {
        MixerRig rig;
        rig.play (0, sine (200, 0.3f));
        rig.snap (fxSetting (0, Fx::gate, 2), 1);
        rig.snap (fxSetting (0, Fx::crush, 0), 24000);
        rig.snap (fxSetting (0, Fx::crush, 1), 16);
        rig.advance (second / 4);
        (void) rig.takeDeck (0);

        for (int i = 0; i < 12; ++i)
        {
            rig.set (fxAmount (0, effect), i % 2 == 0 ? 1.0f : 0.0f);
            rig.advance (3000 + 1711 * i);
        }

        INFO (nameOf (effect));
        CHECK (loudestClick (rig.takeDeck (0).left()) < -62);
    }
}

TEST_CASE ("At amount 0 an effect leaves nothing behind")
{
    for (auto effect : inserts)
    {
        const auto play = [&] (bool wasUsed)
        {
            MixerRig rig;
            rig.play (0, noise (0.2f));
            if (wasUsed) rig.set (fxAmount (0, effect), 1);
            rig.advance (second / 2);
            rig.set (fxAmount (0, effect), 0);
            rig.advance (second / 4);
            (void) rig.takeDeck (0);
            rig.advance (second / 10);
            return rig.takeDeck (0).left();
        };

        INFO (nameOf (effect));
        CHECK (play (true) == play (false));
    }
}

TEST_CASE ("An effect takes only the stems it is told to")
{
    // One tone for each stem.
    const std::array<double, 4> tones { 300, 700, 1100, 1900 };
    const Source stems = [&] (Frame n, int stem, int) { return 0.1f * (float) std::sin (2 * std::numbers::pi * std::fmod (tones[(std::size_t) stem] * (double) n / second, 1.0)); };

    for (bool alsoAll : { false, true })
    {
        MixerRig rig;
        rig.play (0, stems, true);
        rig.snap (fxAmount (0, Fx::gate), 1);
        rig.snap (fxStems (0, Fx::gate), 8);
        rig.snap (fxSetting (0, Fx::gate, 0), 4);
        rig.snap (fxSetting (0, Fx::gate, 2), 0.5f);

        // Another one on the whole track mustn't bring the others under the gate.
        if (alsoAll) rig.snap (fxAmount (0, Fx::flanger), 0.01f);

        rig.advanceBeats (4);
        const auto out = rig.takeDeck (0).left();
        const auto open = part (out, 0.5 * second, 0.9 * second), shut = part (out, 1.2 * second, 1.6 * second);

        for (std::size_t s = 0; s < 4; ++s)
        {
            INFO (s << " " << alsoAll);
            CHECK (std::abs (db (toneLevel (open, tones[s]) / 0.1)) < 0.5);
            if (s == 3) CHECK (db (toneLevel (shut, tones[s]) / 0.1) < -60);
            else        CHECK (std::abs (db (toneLevel (shut, tones[s]) / 0.1)) < 0.5);
        }
    }
}

TEST_CASE ("An effect moves to other stems without a click")
{
    for (auto effect : { Fx::flanger, Fx::phaser, Fx::roll, Fx::echo, Fx::reverb })
    {
        MixerRig rig;
        rig.play (0, [] (Frame n, int stem, int) { return 0.1f * (float) std::sin (0.01 * (stem + 1) * (double) n); }, true);
        rig.snap (fxAmount (0, effect), 1);
        rig.advance (second / 2);
        (void) rig.takeDeck (0);

        for (float mask : { 1.0f, 8.0f, 5.0f, 0.0f, 15.0f })
        {
            rig.set (fxStems (0, effect), mask);
            rig.advance (9000);
        }

        INFO (nameOf (effect));
        CHECK (loudestClick (rig.takeDeck (0).left()) < -62);
    }
}

TEST_CASE ("The gate opens on the beat of the set, whenever it is switched on")
{
    for (Frame pressed : { 0, 7000, 12345 })
    {
        MixerRig rig;
        rig.play (0, sine (8000, 0.25f));
        rig.advance (pressed);
        rig.set (fxAmount (0, Fx::gate), 1);
        rig.set (fxSetting (0, Fx::gate, 0), 1);
        rig.advanceBeats (4);
        const auto out = rig.takeDeck (0).left();
        const double beat = rig.framesPerBeat(), late = rig.mixer.latency();

        // Halfway through the attack, which is over on the beat.
        for (int b = 1; b <= 3; ++b)
        {
            auto n = (std::size_t) (late + (b - 0.25) * beat);
            const auto levelFrom = [&] (std::size_t from) { return peak (part (out, (double) from, (double) from + 12)); };
            while (levelFrom (n) < 0.125) ++n;
            INFO (pressed << " beat " << b);
            CHECK (std::abs ((double) n - late - b * beat) < quantum);
            CHECK (levelFrom ((std::size_t) (late + b * beat) + 4) > 0.24);
        }
    }
}

TEST_CASE ("A roll repeats its slice exactly on the grid, whether it starts on time or late")
{
    for (double pressed : { 3.9985, 4.0, 4.2 })       // in the quantum with the beat in it, just after, and late
    {
        MixerRig rig;
        rig.play (0, noise (0.3f));
        rig.snap (fxSetting (0, Fx::roll, 0), 0.5f);
        rig.advanceBeats (pressed);
        rig.set (fxAmount (0, Fx::roll), 1);
        rig.advanceBeats (4);
        const auto out = rig.takeDeck (0).left();
        const auto beat = (std::size_t) rig.framesPerBeat(), half = beat / 2, start = 4 * beat + (std::size_t) rig.mixer.latency();

        // The first round is the track itself, and so are the later ones. Its last 3 ms are the fade.
        for (std::size_t round = 1; round < 6; ++round)
        {
            INFO (pressed << " round " << round);

            // The equalizer needs a few milliseconds to forget what came before the seam.
            double late = 0;
            for (std::size_t n = 600; n < half - 160; ++n)
                late = std::max (late, (double) std::abs (out[start + round * half + n] - out[start + n]));
            CHECK (db (late) < -80);
        }
    }
}

TEST_CASE ("Halving a roll keeps its beginning, and ending it goes back to the track")
{
    MixerRig rig;
    rig.play (0, counter());
    rig.snap (fxSetting (0, Fx::roll, 0), 1);
    rig.advanceBeats (4);
    rig.set (fxAmount (0, Fx::roll), 1);
    rig.advanceBeats (2);
    (void) rig.takeDeck (0);

    for (float size : { 0.5f, 0.25f, 0.125f })
    {
        const Frame begin = rig.frame;
        rig.set (fxSetting (0, Fx::roll, 0), size);
        rig.advanceBeats (1);
        const auto out = rig.takeDeck (0).left();
        const double beat = rig.framesPerBeat(), late = rig.mixer.latency();

        // The place in the slice is what the counter says, once the equalizer has settled.
        for (double b = size * 0.75; b < 1; b += size)
        {
            const double heard = out[(std::size_t) (late + b * beat)] * 1.0e6;
            const double expected = 4 * beat + std::fmod ((double) begin - 4 * beat + b * beat, size * beat);
            INFO (size << " at " << b);
            CHECK (std::abs (heard - expected) < 0.05 * beat);
        }
    }

    rig.set (fxAmount (0, Fx::roll), 0);
    rig.advance (second / 5);
    (void) rig.takeDeck (0);
    const Frame begin = rig.frame;
    rig.advance (quantum * 4);

    // The equalizer turns the phase of the lowest sounds by some 2 ms.
    CHECK (std::abs (rig.takeDeck (0).left()[200] * 1.0e6 - (double) ((begin + 200 - rig.mixer.latency()) % 100000)) < 100);
}

TEST_CASE ("Flanger and phaser sweep in time with the set and leave the bass alone")
{
    for (auto effect : { Fx::flanger, Fx::phaser })
    {
        MixerRig rig;
        rig.play (0, noise (0.2f));
        rig.snap (fxAmount (0, effect), 1);
        rig.snap (fxSetting (0, effect, 0), 4);
        rig.advanceBeats (4 + 4 + 4);
        const auto out = rig.takeDeck (0).left();
        MixerRig plain;
        plain.play (0, noise (0.2f));
        plain.advanceBeats (12);
        const auto dry = plain.takeDeck (0).left();
        const double change = db (rms (part (out, second, out.size())) / rms (part (dry, second, dry.size())));
        INFO (nameOf (effect) << " changes the level by " << change << " dB");
        CHECK (std::abs (change) < 2);

        MixerRig bass;
        bass.play (0, sine (45, 0.3f));
        bass.snap (fxAmount (0, effect), 1);
        bass.advanceBeats (8);
        const auto low = bass.takeDeck (0).left();

        for (int i = 2; i < 8; ++i)
            CHECK (std::abs (db (rms (part (low, i * 22050, (i + 1) * 22050)) * std::numbers::sqrt2 / 0.3)) < 2.0);

        // The flanger's comb is deepest where the copy is half a cycle late.
        double least = 0, most = -100;
        for (int i = 8; i < 60; ++i)
        {
            const double level = db (toneLevel (part (out, second + i * 1500, second + i * 1500 + 3000), 1800));
            least = std::min (least, level);
            most = std::max (most, level);
        }
        CHECK (most - least > 15);
    }
}

TEST_CASE ("The noise rises, gets brighter, and is the same wherever a render begins")
{
    const auto level = [] (float amount)
    {
        MixerRig rig;
        rig.snap (fxAmount (0, Fx::noise), amount);
        rig.snap (fxSetting (0, Fx::noise, 2), 0);
        rig.advance (second);
        const auto out = rig.takeDeck (0).left();
        double crossings = 0;
        for (std::size_t n = 10000; n < out.size(); ++n) crossings += (out[n] > 0) != (out[n - 1] > 0);
        return std::pair { db (rms (part (out, 10000, out.size()))), crossings / (double) (out.size() - 10000) * second / 2 };
    };

    const auto quiet = level (0.25f), half = level (0.5f), full = level (1);
    INFO ("noise at 1: " << full.first << " dBFS around " << full.second << " Hz; at 0.5: " << half.first << " around " << half.second);
    CHECK (std::abs (full.first + 21) < 1.5);
    CHECK (std::abs (full.first - half.first - 6) < 1);
    CHECK (half.second < 0.6 * full.second);
    CHECK (quiet.second < 0.8 * half.second);

    MixerRig whole, late;
    for (auto* rig : { &whole, &late }) rig->snap (fxAmount (0, Fx::noise), 0.6f);
    whole.advance (quantum * 1000);
    late.frame = quantum * 700;
    late.beat = (double) late.frame / late.framesPerBeat();
    late.advance (quantum * 300);
    const auto a = whole.takeDeck (0).left(), b = late.takeDeck (0).left();
    double worst = 0;
    for (std::size_t n = quantum * 150; n < b.size(); ++n) worst = std::max (worst, (double) std::abs (a[n + quantum * 700] - b[n]));
    CHECK (db (worst) < -90);
}

TEST_CASE ("The crusher keeps the level and adds the grit")
{
    MixerRig rig;
    rig.play (0, sine (300, 0.5f));
    rig.snap (fxAmount (0, Fx::crush), 1);
    rig.advance (second);
    const auto out = rig.takeDeck (0).left();
    const auto settled = part (out, second / 2, second);
    CHECK (std::abs (db (toneLevel (settled, 300) / 0.5)) < 0.5);
    CHECK (db (toneLevel (settled, 6700)) > -40);           // the first mirror image, below the rate of 7 kHz
}

TEST_CASE ("Driving the crusher and sweeping the phaser leave music as loud as it was")
{
    const auto level = [] (Fx effect, float amount, int setting, float value)
    {
        MixerRig rig;
        rig.play (0, pink (0.09f));
        rig.snap (deckParam (0, DeckParam::low), 0);       // where neither does much
        rig.snap (fxAmount (0, effect), amount);
        rig.snap (fxSetting (0, effect, setting), value);
        rig.advanceBeats (24);
        return db (rms (part (rig.takeDeck (0).left(), second, 11 * second)));
    };

    const double plain = level (Fx::crush, 0, 0, 7000);

    for (float drive : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const double change = level (Fx::crush, 1, 2, drive) - plain;
        INFO ("drive " << drive << ": " << change << " dB");
        CHECK (std::abs (change) < 1.5);
    }

    for (float feedback : { 0.0f, 0.4f, 0.8f })
    {
        const double change = level (Fx::phaser, 1, 2, feedback) - plain;
        INFO ("feedback " << feedback << ": " << change << " dB");
        CHECK (std::abs (change) < 2);
    }
}

TEST_CASE ("The gate plays its patterns")
{
    MixerRig rig;
    rig.play (0, sine (3000, 0.25f));
    rig.snap (fxAmount (0, Fx::gate), 1);
    rig.snap (fxSetting (0, Fx::gate, 1), 2);
    rig.advanceBeats (4);
    const auto out = rig.takeDeck (0).left();
    const double step = rig.framesPerBeat() / 4;
    std::string steps;

    // The middle of the open half of every sixteenth.
    for (int s = 0; s < 16; ++s)
        steps += peak (part (out, rig.mixer.latency() + (s + 0.2) * step, rig.mixer.latency() + (s + 0.3) * step)) > 0.2 ? 'x' : '.';

    CHECK (steps == "x..x..x.x..x..x.");
}

TEST_CASE ("Stems that arrive under a playing track don't make a seam")
{
    // The sum is the same, whether it comes as one or as four.
    const auto play = [] (bool stemsArrive, float vocals)
    {
        MixerRig rig;
        const Source whole = [] (Frame n, int, int) { return 0.4f * (float) std::sin (0.03 * (double) n); };
        const Source parts = [] (Frame n, int, int) { return 0.1f * (float) std::sin (0.03 * (double) n); };
        rig.snap (stemGain (0, Stem::vocals), vocals);
        rig.play (0, whole);
        rig.advance (second / 4);
        if (stemsArrive) rig.play (0, parts, true);
        rig.advance (second / 4);
        return rig.takeDeck (0).left();
    };

    const auto plain = play (false, 1), split = play (true, 1);
    double worst = 0;
    for (std::size_t n = 0; n < plain.size(); ++n) worst = std::max (worst, (double) std::abs (plain[n] - split[n]));
    CHECK (db (worst) < -110);

    const auto muted = play (true, 0);
    CHECK (loudestClick (muted) < -70);
    CHECK (std::abs (db (rms (part (muted, 0.4 * second, 0.5 * second)) * std::numbers::sqrt2 / 0.3)) < 0.1);
}
