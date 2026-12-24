#include "Measure.h"
#include "engine/mixer/Tone.h"
#include <catch2/catch_test_macros.hpp>

using namespace aidj;
using namespace aidj::engine;
using namespace aidj::engine::test;

namespace
{
constexpr Frame second = 44100;

/** Level of a tone after the isolator, against what went in. */
double through (double hz, float low, float mid, float high)
{
    MixerRig rig;
    rig.play (0, sine (hz, 0.25f));
    rig.snap (deckParam (0, DeckParam::low), low);
    rig.snap (deckParam (0, DeckParam::mid), mid);
    rig.snap (deckParam (0, DeckParam::high), high);
    rig.advance (second);
    return db (toneLevel (part (rig.takeMaster().left(), second / 4, second), hz) / 0.25);
}
}

TEST_CASE ("The isolator is flat while its bands stand at 0 dB")
{
    for (double hz : { 25.0, 60.0, 150.0, 246.0, 400.0, 1000.0, 2484.0, 5000.0, 12000.0, 18000.0 })
    {
        INFO (hz);
        CHECK (std::abs (through (hz, 1, 1, 1)) < 0.05);
    }
}

TEST_CASE ("A killed band is gone, and the others stay")
{
    CHECK (through (60, 0, 1, 1) < -45);
    CHECK (through (40, 0, 1, 1) < -60);
    CHECK (std::abs (through (1000, 0, 1, 1)) < 0.3);
    CHECK (through (800, 1, 0, 1) < -14);           // the middle is only three octaves wide
    CHECK (through (10000, 1, 1, 0) < -45);
    CHECK (std::abs (through (60, 2, 1, 1) - 6.02) < 0.1);

    MixerRig rig;
    rig.play (0, noise (0.5f));
    for (auto band : { DeckParam::low, DeckParam::mid, DeckParam::high }) rig.snap (deckParam (0, band), 0);
    rig.advance (second / 10);
    CHECK (peak (rig.takeMaster().left()) == 0);
}

TEST_CASE ("Gains, kills and filters move without a click")
{
    // The whole path of a 200 Hz tone. What is left above 6 kHz can only be clicks and zipper noise.
    const auto worst = [] (const std::function<void (MixerRig&)>& move)
    {
        MixerRig rig;
        rig.play (0, sine (200, 0.5f));
        rig.advance (second / 4);
        (void) rig.takeMaster();
        move (rig);
        rig.advance (second / 4);
        return loudestClick (rig.takeMaster().left());
    };

    const double still = worst ([] (MixerRig&) {});
    CHECK (still < -100);

    // An ideal ramp of 5 ms has a corner at each end, and is where the bar is.
    CHECK (worst ([] (MixerRig& r) { r.set (deckParam (0, DeckParam::low), 0); }) < -62);
    CHECK (worst ([] (MixerRig& r) { r.set (deckParam (0, DeckParam::fader), 0); }) < -62);
    CHECK (worst ([] (MixerRig& r) { r.set (deckParam (0, DeckParam::crossfaderSide), -1); r.set (masterParam (MasterParam::crossfader), 1); }) < -62);
    CHECK (worst ([] (MixerRig& r) { r.set (deckParam (0, DeckParam::highPass), 100); }) < -80);
    CHECK (worst ([] (MixerRig& r) { r.set (deckParam (0, DeckParam::highPass), 2000, 2); r.advance (2 * second); }) < -95);
    CHECK (worst ([] (MixerRig& r) { r.set (deckParam (0, DeckParam::lowPass), 100, 2); r.advance (2 * second); r.set (deckParam (0, DeckParam::lowPass), 20000, 1); r.advance (second); }) < -95);

    // On, hardly heard, and off again.
    CHECK (worst ([] (MixerRig& r)
    {
        r.set (deckParam (0, DeckParam::highPass), 25);
        r.advance (second / 5);
        r.set (deckParam (0, DeckParam::highPass), 20);
    }) < -80);
}

TEST_CASE ("The filters cut where they say, and resonance stays within 6 dB")
{
    const auto level = [] (DeckParam filter, float cutoff, float resonance, double hz)
    {
        MixerRig rig;
        rig.play (0, sine (hz, 0.1f));
        rig.snap (deckParam (0, filter), cutoff);
        rig.snap (deckParam (0, DeckParam::resonance), resonance);
        rig.advance (second);
        return db (toneLevel (part (rig.takeMaster().left(), second / 2, second), hz) / 0.1);
    };

    CHECK (std::abs (level (DeckParam::highPass, 1000, 0, 1000) + 3) < 0.1);
    CHECK (std::abs (level (DeckParam::highPass, 1000, 0, 250) + 48) < 1);
    CHECK (std::abs (level (DeckParam::lowPass, 1000, 0, 4000) + 48) < 2);
    CHECK (std::abs (level (DeckParam::lowPass, 1000, 0.25f, 200)) < 0.2);

    double highest = -100;
    for (double hz = 600; hz < 1600; hz *= 1.04) highest = std::max (highest, level (DeckParam::lowPass, 1000, 1, hz));
    CHECK (highest > 5);
    CHECK (highest < 6.5);

    highest = -100;
    for (double hz = 600; hz < 1600; hz *= 1.04) highest = std::max (highest, level (DeckParam::lowPass, 1000, 0.25f, hz));
    CHECK (highest < 1);
}

TEST_CASE ("A filter that is off changes nothing")
{
    const auto play = [] (bool wasUsed)
    {
        MixerRig rig;
        rig.play (0, noise (0.2f));
        if (wasUsed) rig.set (deckParam (0, DeckParam::highPass), 500);
        rig.advance (second / 4);
        rig.set (deckParam (0, DeckParam::highPass), 20);
        rig.advance (second / 10);
        (void) rig.takeMaster();
        rig.advance (second / 10);
        return rig.takeMaster();
    };

    CHECK (play (true).left() == play (false).left());
}
