#include "Measure.h"
#include <catch2/catch_test_macros.hpp>

using namespace aidj;
using namespace aidj::engine;
using namespace aidj::engine::test;

namespace
{
constexpr Frame second = 44100;

/** 5 ms of a 1 kHz tone at the start of a beat. */
Source blip (Frame at, float level = 0.5f)
{
    return [=] (Frame n, int, int)
    {
        const auto t = (double) (n - at);
        if (t < 0 || t >= 220) return 0.0f;
        return level * (float) (std::sin (2 * std::numbers::pi * 1000 * t / second) * std::sin (std::numbers::pi * t / 220));
    };
}

double levelAt (const std::vector<float>& x, double frame)    { return db (peak (part (x, frame, frame + 400))); }
}

TEST_CASE ("Echoes come in time and lose what the feedback says, also behind a closed fader")
{
    MixerRig rig;
    rig.play (0, blip (22050));
    rig.snap (fxAmount (0, Fx::echo), 1);
    rig.snap (fxSetting (0, Fx::echo, 0), 0.5f);
    rig.snap (fxSetting (0, Fx::echo, 1), 0.6f);
    rig.advanceBeats (1.25);
    rig.set (deckParam (0, DeckParam::fader), 0);
    rig.advanceBeats (4);

    const auto out = rig.takeMaster().left();
    const double beat = rig.framesPerBeat(), late = beat + rig.mixer.latency();
    CHECK (std::abs (levelAt (out, late + 0.5 * beat) - levelAt (out, late)) < 1);

    for (int repeat = 1; repeat < 6; ++repeat)
    {
        INFO (repeat);
        const double start = late + 0.5 * beat * repeat;
        CHECK (std::abs (levelAt (out, start + 0.5 * beat) - levelAt (out, start) + 4.8) < 0.6);      // 4.4 dB, and a little by the tone
        CHECK (levelAt (out, start - 500) < levelAt (out, start) - 40);
    }
}

TEST_CASE ("At amount 0 nothing new goes into the echo and the repeats ring on")
{
    MixerRig rig;
    rig.play (0, blip (22050));
    rig.snap (fxAmount (0, Fx::echo), 1);
    rig.advanceBeats (1.5);
    rig.set (fxAmount (0, Fx::echo), 0);
    rig.advanceBeats (0.1);
    rig.play (0, blip (rig.frame + 100, 0.3f));
    (void) rig.takeMaster();
    const double start = rig.beat;
    rig.advanceBeats (3);

    const auto out = rig.takeMaster().left();
    const double beat = rig.framesPerBeat(), late = rig.mixer.latency();
    CHECK (levelAt (out, late + (1.75 - start) * beat) > -8);
    CHECK (levelAt (out, late + 100 + 0.75 * beat) < -60);          // the second blip has no echo
}

TEST_CASE ("Tails outlive the track, its stems and the fader")
{
    const std::vector<std::function<void (MixerRig&)>> endings
    {
        [] (MixerRig& r) { r.stop (0); },
        [] (MixerRig& r) { r.set (deckParam (0, DeckParam::fader), 0); },
        [] (MixerRig& r) { r.set (masterParam (MasterParam::crossfader), 1); },
        [] (MixerRig& r) { r.set (stemGain (0, Stem::vocals), 0); },
        [] (MixerRig& r) { r.set (fxStems (0, Fx::echo), 1); r.set (fxStems (0, Fx::reverb), 1); }
    };

    for (auto effect : { Fx::echo, Fx::reverb })
        for (std::size_t i = 0; i < endings.size(); ++i)
        {
            INFO (nameOf (effect) << " " << i);
            MixerRig rig;

            // Only the vocals make a sound.
            rig.play (0, [] (Frame n, int stem, int) { return stem == (int) Stem::vocals ? 0.3f * (float) std::sin (0.1 * (double) n) : 0.0f; }, true);
            rig.snap (fxAmount (0, effect), 1);
            rig.snap (fxStems (0, effect), 8);
            rig.snap (deckParam (0, DeckParam::crossfaderSide), -1);
            rig.snap (masterParam (MasterParam::crossfader), -1);
            rig.advance (second);
            endings[i] (rig);
            rig.advance (second / 5);
            (void) rig.takeDeck (0);
            rig.advance (second / 5);
            const auto out = rig.takeDeck (0).left();
            CHECK (db (rms (out)) > -32);
            if (i > 0) CHECK (loudestClick (out) < -70);           // a track that stops dead is a click itself
        }
}

TEST_CASE ("A tail ends, and then costs nothing")
{
    for (auto effect : { Fx::echo, Fx::reverb })
    {
        MixerRig rig;
        rig.play (0, noise (0.3f));
        rig.snap (fxAmount (0, effect), 1);
        rig.advance (second / 2);
        rig.stop (0);
        rig.set (fxAmount (0, effect), 0);
        rig.advance (15 * second);
        (void) rig.takeDeck (0);
        rig.advance (second / 10);
        INFO (nameOf (effect));
        CHECK (peak (rig.takeDeck (0).left()) == 0);
    }
}

TEST_CASE ("The time of the echo can be moved without clicks or a change of pitch")
{
    MixerRig rig;
    rig.play (0, sine (200, 0.2f));
    rig.snap (fxAmount (0, Fx::echo), 0.7f);
    rig.advanceBeats (4);
    (void) rig.takeDeck (0);

    for (float beats : { 0.5f, 0.375f, 0.25f, 0.125f, 1.0f, 0.0625f, 2.0f })
    {
        rig.set (fxSetting (0, Fx::echo, 0), beats);
        rig.advanceBeats (1);
    }

    CHECK (loudestClick (rig.takeDeck (0).left()) < -80);

    // A lane that moves it all the time goes from one to the next as fast as the fades allow.
    rig.set (fxSetting (0, Fx::echo, 0), 0.25f, 2);
    rig.advance (2 * second);
    CHECK (loudestClick (rig.takeDeck (0).left()) < -80);

    // The tempo glides by 10 % over eight beats.
    for (int i = 0; i < 400; ++i) { rig.bpm = 120 + 12.0 * i / 400; rig.advanceBeats (0.02); }
    CHECK (loudestClick (rig.takeDeck (0).left()) < -80);
}

TEST_CASE ("The echo stays in bounds at full feedback")
{
    MixerRig rig;
    rig.play (0, noise (0.5f));
    rig.snap (fxAmount (0, Fx::echo), 1);
    rig.snap (fxSetting (0, Fx::echo, 1), 0.95f);
    rig.advanceBeats (60);
    CHECK (peak (rig.takeDeck (0).left()) < 4);
}

TEST_CASE ("The reverb takes as long as it says and keeps out of the bass")
{
    const auto play = [] (float decay)
    {
        MixerRig rig;
        rig.play (0, [] (Frame n, int, int c) { return n < 2000 ? noiseAt (n, c) : 0.0f; });
        rig.snap (deckParam (0, DeckParam::low), 0);
        rig.snap (deckParam (0, DeckParam::high), 0);
        rig.snap (fxAmount (0, Fx::reverb), 1);
        rig.snap (fxSetting (0, Fx::reverb, 0), decay);
        rig.advance ((Frame) (second * decay * 1.2));
        return rig.takeDeck (0).left();
    };

    for (float decay : { 1.0f, 2.5f, 6.0f })
    {
        const auto out = play (decay);
        const double early = db (rms (part (out, 0.15 * decay * second, 0.25 * decay * second)));
        const double later = db (rms (part (out, 0.65 * decay * second, 0.75 * decay * second)));
        INFO (decay << " s: " << early - later << " dB in half of it");
        CHECK (std::abs (early - later - 30) < 4);
    }

    const auto wet = [] (double hz)
    {
        MixerRig rig;
        rig.play (0, sine (hz, 0.2f));
        rig.snap (fxAmount (0, Fx::reverb), 1);
        rig.advance (2 * second);
        rig.stop (0);
        rig.advance (second / 10);
        (void) rig.takeDeck (0);
        rig.advance (second / 4);
        return db (rms (rig.takeDeck (0).left()));
    };

    CHECK (wet (50) < wet (1000) - 15);
}

TEST_CASE ("Effects with tails are about as loud as the track at full amount", "[levels]")
{
    // Shaped like music: falling by 3 dB per octave.
    const auto pink = []() -> Source
    {
        auto state = std::make_shared<std::array<std::array<double, 3>, 2>>();
        return [state] (Frame n, int, int c)
        {
            auto& s = (*state)[(std::size_t) c];
            const double w = noiseAt (n, c);
            s[0] = 0.99765 * s[0] + w * 0.0990460;
            s[1] = 0.96300 * s[1] + w * 0.2965164;
            s[2] = 0.57000 * s[2] + w * 1.0526913;
            return (float) (0.1 * (s[0] + s[1] + s[2] + w * 0.1848));
        };
    };

    for (auto effect : { Fx::echo, Fx::reverb })
    {
        const auto level = [&] (float amount)
        {
            MixerRig rig;
            rig.play (0, pink());
            rig.snap (fxAmount (0, effect), amount);
            rig.advance (6 * second);
            return db (rms (part (rig.takeDeck (0).left(), 3 * second, 6 * second)));
        };

        const double rise = level (1) - level (0), half = level (0.5f) - level (0);
        INFO (nameOf (effect) << " adds " << rise << " dB at full and " << half << " dB at half amount");
        CHECK (rise > 1.0);
        CHECK (rise < 3.5);
    }
}
