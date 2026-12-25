#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/control/Lfo.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

using namespace spritz::dsp;
using Catch::Approx;

namespace
{
EnvelopeSettings pluckSettings()
{
    EnvelopeSettings s;
    s.delay = 10;
    s.attack = 20;
    s.hold = 30;
    s.decay = 100;
    s.sustain = 0.25;
    s.release = 50;
    s.attackBend = 1.5;
    return s;
}
}

TEST_CASE ("envelope stages last exactly as long as they should", "[dsp][control]")
{
    const auto settings = pluckSettings();
    Envelope envelope;
    envelope.start (settings);
    std::vector<float> y (400);
    envelope.render (y.data(), 200, settings);
    envelope.release (settings);
    envelope.render (y.data() + 200, 200, settings);

    CHECK (y[10] == 0.0f);
    CHECK (y[11] > 0.0f);
    CHECK (y[29] < 1.0f);
    CHECK (y[30] == 1.0f);
    CHECK (y[60] == 1.0f);
    CHECK (y[61] < 1.0f);
    CHECK (y[160] == Approx (0.25f));
    CHECK (y[200] == Approx (0.25f));
    CHECK (y[249] > 0.0f);
    CHECK (y[250] == 0.0f);
    CHECK (! envelope.isActive());
}

TEST_CASE ("an envelope gives the same levels however it is advanced", "[dsp][control]")
{
    const auto settings = pluckSettings();
    Envelope whole, pieces, leaps;
    std::vector<float> a (256), b (256);

    for (auto* e : { &whole, &pieces, &leaps })
        e->start (settings);

    whole.render (a.data(), 256, settings);

    for (int i = 0; i < 256; i += 7)
    {
        CHECK (leaps.level() == Approx (a[(std::size_t) i]).margin (1.0e-6));
        pieces.render (b.data() + i, std::min (7, 256 - i), settings);
        leaps.advance (7, settings);
    }

    for (std::size_t i = 0; i < 256; ++i)
        CHECK (a[i] == Approx (b[i]).margin (1.0e-6));
}

TEST_CASE ("a retriggered envelope carries on from its level", "[dsp][control]")
{
    auto settings = pluckSettings();
    settings.delay = 0;
    Envelope envelope;
    envelope.start (settings);
    envelope.advance (100, settings);
    const double level = envelope.level();
    REQUIRE (level > 0.25);
    envelope.start (settings);
    CHECK (envelope.level() == level);
    envelope.advance (20, settings);
    CHECK (envelope.level() == 1.0);

    // Shortening a release that is under way keeps the level and brings the end closer.
    settings.release = 2000;
    envelope.release (settings);
    envelope.advance (1000, settings);
    const double before = envelope.level();
    settings.release = 800;
    envelope.advance (1, settings);
    CHECK (envelope.level() < before);
    CHECK (envelope.level() > before * 0.98);
    envelope.advance (398, settings);
    CHECK (envelope.isActive());
    envelope.advance (1, settings);
    CHECK (! envelope.isActive());

    // However short the new time is, the level still moves there gradually.
    settings.attack = 48000;
    envelope.reset();
    envelope.start (settings);
    envelope.advance (4800, settings);
    settings.attack = 1;

    for (double last = envelope.level(); envelope.level() < 1.0; last = envelope.level())
    {
        envelope.next (settings);
        REQUIRE (envelope.level() - last < 0.02);
    }
}

TEST_CASE ("an envelope read one sample at a time agrees with a rendered one", "[dsp][control]")
{
    const auto settings = EnvelopeSettings::from ({ .attack = 0.01, .hold = 0.02, .decay = 0.1, .release = 0.05 }, 0.5, 48000);
    Envelope stepped, rendered;
    stepped.start (settings);
    rendered.start (settings);
    std::vector<float> y (12001);
    rendered.render (y.data(), 8000, settings);
    rendered.release (settings);
    rendered.render (y.data() + 8000, 4001, settings);

    for (std::size_t i = 1; i <= 8000; ++i)
        REQUIRE (stepped.next (settings) == Approx (y[i]).margin (1.0e-6));

    CHECK (stepped.stage() == Envelope::Stage::sustain);
    stepped.release (settings);

    for (std::size_t i = 8001; i <= 12000; ++i)
        REQUIRE (stepped.next (settings) == Approx (y[i]).margin (1.0e-6));

    CHECK (y[480] == 1.0f);
    CHECK (y[1440] == 1.0f);
    CHECK (y[1441] < 1.0f);
    CHECK (y[6240] == 0.5f);
    CHECK (y[10399] > 0.0f);
    CHECK (y[10400] == 0.0f);
}

TEST_CASE ("an envelope knows when nothing more will come", "[dsp][control]")
{
    auto settings = EnvelopeSettings::from ({ .attack = 0.001, .decay = 0.01, .release = 0.01 }, 0.0, 48000);
    Envelope envelope;
    CHECK (envelope.hasEnded (settings));
    envelope.start (settings);
    CHECK (! envelope.hasEnded (settings));
    envelope.advance (48 + 479, settings);
    CHECK (! envelope.hasEnded (settings));
    envelope.advance (1, settings);
    CHECK (envelope.hasEnded (settings));
    settings.sustain = 0.5;
    CHECK (! envelope.hasEnded (settings));
}

TEST_CASE ("a glide arrives on the exact sample", "[dsp][control]")
{
    for (double curve : { -1.0, 0.0, 0.6 })
    {
        Glide glide;
        glide.jumpTo (48);
        glide.glideTo (60, 1000, curve);
        glide.advance (999);
        CHECK (glide.value() < 60.0);
        CHECK (glide.valueAfter (1) == 60.0);
        glide.advance (1);
        CHECK (glide.value() == 60.0);
        CHECK (glide.samplesLeft() == 0);
    }

    Glide glide;
    glide.jumpTo (48);
    glide.glideTo (60, 1000, 0);
    glide.advance (500);
    CHECK (glide.value() == Approx (54.0));
    glide.glideTo (48, 100, 0);
    CHECK (glide.value() == Approx (54.0));
}

TEST_CASE ("LFO shapes, modes, delay and rise", "[dsp][control]")
{
    LfoSettings settings;
    settings.cyclesPerSample = 0.001;
    const auto after = [&settings] (int samples)
    {
        Lfo lfo;
        lfo.start (1);
        lfo.advance (samples, settings);
        return lfo.value (settings);
    };

    CHECK (after (250) == Approx (1.0f));
    CHECK (after (1250) == Approx (1.0f));

    settings.startPhase = 0.25;
    CHECK (after (250) == Approx (0.0f).margin (1.0e-6));
    settings.startPhase = 0;

    settings.delay = 100;
    CHECK (after (99) == 0.0f);
    CHECK (after (350) == Approx (1.0f));
    settings.rise = 500;
    CHECK (after (350) == Approx (0.5f));
    settings.delay = settings.rise = 0;

    settings.shape = LfoShape::sawUp;
    settings.mode = LfoMode::oneShot;
    CHECK (after (5000) == Approx (1.0f));
    settings.mode = LfoMode::envelope;
    CHECK (after (500) == Approx (0.5f));
    settings.mode = LfoMode::trigger;

    const auto drawn = PointCurve::parse ("0=1_ .25=-1_ 1/2=.5 1=0").curve;
    settings.curve = &drawn;
    settings.shape = LfoShape::curve;
    CHECK (after (300) == -1.0f);
    CHECK (after (500) == Approx (0.5f));
    CHECK (after (750) == Approx (0.25f));

    settings.shape = LfoShape::sampleAndHold;
    CHECK (after (100) == after (900));
    CHECK (after (100) != after (1100));
}
