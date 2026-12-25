#include "BoothStage.h"
#include "ClickDetector.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;
using engine::DeckParam;
using engine::deckParam;

namespace
{
float value (const BoothStage& s, engine::ParamId p)    { return s.engine.snapshot().value (p); }
float stem (const BoothStage& s, int i)                 { return value (s, engine::stemGain (0, (Stem) i)); }

TrackSpec separated()
{
    TrackSpec t;
    t.sound = engine::test::musicAt (120, (Frame) (30 * rate), numStems);
    t.seconds = 30;
    return t;
}
}

TEST_CASE ("Mutes and solos lie over the levels of the stems", "[booth][stems]")
{
    BoothStage s;
    auto& b = s.booth;
    s.load (0, separated());
    b.set (engine::stemGain (0, Stem::bass), 0.4f);

    s.tap (0, Button::muteStem, 1);
    s.run (0.1);
    CHECK (stem (s, 1) == 0);
    CHECK (b.status (0).isMuted[1]);
    b.set (engine::stemGain (0, Stem::bass), 0.6f);     // the knob moves underneath
    s.run (0.1);
    CHECK (stem (s, 1) == 0);

    s.tap (0, Button::soloStem, 1);                     // a solo is heard, muted or not
    s.run (0.1);
    CHECK (stem (s, 1) == 0.6f);
    CHECK (stem (s, 0) == 0);
    CHECK (stem (s, 3) == 0);
    s.tap (0, Button::soloStem, 3);
    s.run (0.1);
    CHECK (stem (s, 3) == 1);
    s.tap (0, Button::soloStem, 1);
    s.tap (0, Button::soloStem, 3);
    s.run (0.1);
    CHECK (stem (s, 0) == 1);
    CHECK (stem (s, 1) == 0);
    s.tap (0, Button::muteStem, 1);
    s.run (0.1);
    CHECK (stem (s, 1) == 0.6f);

    // Held, it is only for as long.
    b.press (0, Button::muteStem, 2);
    s.run (0.5);
    CHECK (stem (s, 2) == 0);
    b.release (0, Button::muteStem, 2);
    s.run (0.1);
    CHECK (stem (s, 2) == 1);

    CHECK_FALSE (b.press (0, Button::muteStem, 4));
    CHECK_FALSE (b.press (0, Button::muteStem, -1));
}

TEST_CASE ("Kills let the knob be", "[booth][mixer]")
{
    BoothStage s;
    const auto low = deckParam (0, DeckParam::low);
    s.tap (0, Button::killLow);
    s.run (0.1);
    CHECK (value (s, low) == 0);
    CHECK (s.booth.status (0).isKilled[0]);
    s.booth.set (low, 0.5f);
    s.run (0.1);
    CHECK (value (s, low) == 0);
    s.tap (0, Button::killLow);
    s.run (0.1);
    CHECK (value (s, low) == 0.5f);

    // Letting go of everything opens it too.
    s.tap (0, Button::killHigh);
    s.booth.letGoOfAll();
    s.run (1);
    CHECK (value (s, deckParam (0, DeckParam::high)) == 1);
    CHECK (value (s, low) == 1);
    CHECK_FALSE (s.booth.status (0).isKilled[2]);
}

TEST_CASE ("What a DJ sets up isn't held against the plan, and stays when everything is given back", "[booth][mixer]")
{
    BoothStage s;
    const auto side = deckParam (0, DeckParam::crossfaderSide), cue = deckParam (0, DeckParam::cue), low = deckParam (0, DeckParam::low);
    const auto phones = engine::masterParam (engine::MasterParam::headphoneGain), crossfader = engine::masterParam (engine::MasterParam::crossfader);
    for (const auto& [id, to] : { std::pair (side, -1.0f), std::pair (cue, 1.0f), std::pair (phones, 0.3f), std::pair (low, 0.5f), std::pair (crossfader, 1.0f) }) CHECK (s.booth.set (id, to));
    s.run (0.1);
    CHECK (s.engine.snapshot().isHeld (low));
    CHECK (s.engine.snapshot().isHeld (crossfader));
    for (const auto id : { side, cue, phones }) CHECK_FALSE (s.engine.snapshot().isHeld (id));

    s.booth.letGoOfAll();
    s.run (1);
    CHECK (value (s, side) == -1);
    CHECK (value (s, cue) == 1);
    CHECK (value (s, phones) == 0.3f);
    CHECK (value (s, low) == 1);
    CHECK (value (s, crossfader) == 0);
}

TEST_CASE ("The filter knob", "[booth][mixer]")
{
    struct Row { float position, low, high; };
    const float center = 0.03f, half = center + (1 - center) / 2;

    for (const auto& row : { Row { 0, 20000, 20 }, Row { 0.02f, 20000, 20 }, Row { -0.03f, 20000, 20 }, Row { -1, 40, 20 }, Row { 1, 20000, 10000 },
                             Row { -half, std::sqrt (20000.0f * 40), 20 }, Row { half, 20000, std::sqrt (20.0f * 10000) } })
    {
        CAPTURE (row.position);
        BoothStage s;
        CHECK (s.booth.setFilter (0, row.position));
        s.run (0.1);
        CHECK (value (s, deckParam (0, DeckParam::lowPass)) == Approx (row.low).epsilon (0.001));
        CHECK (value (s, deckParam (0, DeckParam::highPass)) == Approx (row.high).epsilon (0.001));
        CHECK (s.booth.filter (0) == row.position);
        if (std::abs (row.position) > center)
        {
            // Moved elsewhere, the knob is told by the two filters.
            s.booth.set (deckParam (0, DeckParam::lowPass), row.low);
            CHECK (s.booth.filter (0) == Approx (row.position).margin (0.002));
        }
    }
}

TEST_CASE ("The filter is out of the way in the middle, and crossing it doesn't click", "[booth][mixer]")
{
    BoothStage dry, wet;
    TrackSpec t;
    t.sound = engine::test::sineAt (1000, 0.5, (Frame) (20 * rate));
    for (auto* s : { &dry, &wet })
    {
        s->load (0, t);
        s->tap (0, Button::play);
    }
    wet.booth.setFilter (0, 0.02f);
    dry.run (0.5);
    wet.run (0.5);
    CHECK (dry.sound (0) == wet.sound (0));

    wet.booth.setFilter (0, -1);
    wet.run (0.5);
    const auto from = (std::size_t) wet.now();
    wet.booth.setFilter (0, 0);
    wet.runFrames (blockFrames);
    wet.booth.setFilter (0, 1);
    wet.run (0.3);
    CHECK (engine::test::loudestClick (wet.sound (0), from, wet.sound (0).size() - 100).level < -50);
}

TEST_CASE ("Headphones", "[booth][mixer]")
{
    BoothStage s;
    const auto on = [&] (int d) { return value (s, deckParam (d, DeckParam::cue)) == 1; };
    s.tap (0, Button::headphones);
    s.tap (1, Button::headphones);
    s.run (0.1);
    CHECK ((on (0) && on (1)));
    s.tap (2, Button::headphones, 1);
    s.run (0.1);
    CHECK ((! on (0) && ! on (1) && on (2)));
    s.tap (2, Button::headphones);
    s.run (0.1);
    CHECK_FALSE (on (2));
}

namespace
{
struct KeyRow { const char *mine, *other; double tempo; bool otherKeyLock; double cents; std::optional<float> shift; };

TrackSpec inKey (BoothStage& s, int deck, const char* key, double cents)
{
    TrackSpec t;
    t.id = deck + 1;
    auto track = std::make_shared<Track> (*s.add (t));
    auto analysis = std::make_shared<TrackAnalysis> (*track->analysis);
    analysis->key = Key::parse (key);
    analysis->tuningCents = (float) cents;
    track->analysis = analysis;
    s.tracks[t.id] = track;
    s.booth.load (deck, track);
    s.run (0.05);
    return t;
}
}

TEST_CASE ("Key sync goes by what is heard", "[booth][key]")
{
    for (const auto& row : { KeyRow { "3A", "8A", 1, true, 0, -1.0f }, KeyRow { "9A", "8A", 1, true, 0, 0.0f }, KeyRow { "8B", "8A", 1, true, 0, 0.0f },
                             KeyRow { "8A", "8A", 1, true, 30, 0.3f }, KeyRow { "8A", "8A", 1, true, 8, 0.0f },
                             KeyRow { "8A", "8A", std::exp2 (1.0 / 12), false, 0, 1.0f }, KeyRow { "8A", "8A", std::exp2 (1.0 / 12), true, 0, 0.0f } })
    {
        CAPTURE (row.mine, row.other, row.tempo, row.otherKeyLock, row.cents);
        BoothStage s;
        inKey (s, 0, row.mine, 0);
        CHECK_FALSE (s.booth.press (0, Button::keySync));       // nothing plays
        inKey (s, 1, row.other, row.cents);
        if (! row.otherKeyLock) s.tap (1, Button::keyLock);
        s.tap (1, Button::sync);
        s.booth.setTempo (1, row.tempo);
        s.tap (1, Button::play);
        s.run (0.1);

        CHECK (s.booth.press (0, Button::keySync));
        s.run (0.1);
        CHECK (value (s, deckParam (0, DeckParam::semitones)) == Approx (*row.shift).margin (0.001));
        CHECK (s.booth.press (0, Button::keySync));
        s.run (0.1);
        CHECK (value (s, deckParam (0, DeckParam::semitones)) == 0);
    }

    // A tritone away isn't near, and an unknown key isn't guessed.
    BoothStage s;
    inKey (s, 0, "2A", 0);
    inKey (s, 1, "8A", 0);
    s.load (2, [] { TrackSpec t; t.id = 3; return t; }());
    s.tap (1, Button::play);
    s.run (0.1);
    const bool isFar = ! shiftToMatch (*Key::parse ("2A"), *Key::parse ("8A")).has_value();
    CHECK (s.booth.press (0, Button::keySync) != isFar);
    CHECK_FALSE (s.booth.press (2, Button::keySync));
    CHECK_FALSE (s.booth.status (2).notice.empty());

    for (int i = 0; i < 12; ++i) CHECK (s.booth.press (2, Button::keyUp));
    CHECK_FALSE (s.booth.press (2, Button::keyUp));
    CHECK (s.booth.press (2, Button::keyReset));
    CHECK (s.booth.press (2, Button::keyDown));
    s.run (0.1);
    CHECK (value (s, deckParam (2, DeckParam::semitones)) == -1);
}
