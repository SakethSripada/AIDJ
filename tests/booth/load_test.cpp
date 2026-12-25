#include "BoothStage.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;
using engine::DeckParam;
using engine::deckParam;
using LoadResult = Booth::LoadResult;

namespace
{
constexpr double exactly = 1.0e-6;

TrackSpec track (TrackId id)
{
    TrackSpec s;
    s.id = id;
    return s;
}

Cue cueAt (int slot, double seconds)
{
    Cue c;
    c.slot = slot;
    c.seconds = seconds;
    return c;
}

TrackSpec withSilence (TrackId id, double silence)
{
    auto s = track (id);
    s.sound = engine::test::soundOf ((Frame) (60 * rate), [=] (Frame i) { return i < (Frame) (silence * rate) ? 0.0 : 0.5 * std::cos (0.05 * (double) i); });
    s.seconds = 60;
    return s;
}
}

TEST_CASE ("Where a track starts", "[booth][load]")
{
    struct Row { std::vector<Cue> cues; bool firstCue; double start; };

    for (const auto& row : { Row { {}, true, 1.195 }, Row { { cueAt (0, 20), cueAt (3, 8) }, true, 8 }, Row { { cueAt (0, 20) }, false, 1.195 },
                             Row { { cueAt (0, 5), cueAt (Cue::mainCue, 30) }, true, 30 } })
    {
        BoothStage s;
        s.booth.setSettings ([&] { Settings x; x.startsAtFirstCue = row.firstCue; return x; }());
        auto t = withSilence (1, 1.2);
        t.cues = row.cues;
        s.load (0, t);
        CHECK (s.seconds (0) == Approx (row.start).margin (1.0 / rate));
        CHECK (s.booth.status (0).cueSeconds == Approx (row.start).margin (1.0 / rate));
        CHECK_FALSE (s.deck (0).isPlaying);
    }
}

TEST_CASE ("The analysis changes the grid and not the place", "[booth][load]")
{
    BoothStage s;
    auto t = withSilence (1, 1.2);
    t.isAnalyzed = false;
    s.load (0, t);
    CHECK_FALSE (s.booth.status (0).canQuantize);
    s.booth.seek (0, 40);
    s.tap (0, Button::play);
    s.run (1);
    const double before = s.seconds (0);
    const Frame from = s.now();

    // While it plays, nothing changes: neither the grid nor the gain, whatever is known by now.
    t.isAnalyzed = true;
    t.bpm = 98;
    auto analyzed = std::make_shared<Track> (*trackOf (t));
    auto analysis = std::make_shared<TrackAnalysis> (*analyzed->analysis);
    analysis->loudness = -2;
    analyzed->analysis = analysis;
    s.booth.updateTrack (analyzed);
    s.run (1);
    CHECK (s.seconds (0) == Approx (before + 1).margin (0.007));
    const float level = s.peakSince (0, from);

    s.tap (0, Button::play);
    s.run (0.2);
    const double stopped = s.seconds (0);
    CHECK (stopped == Approx (before + 1).margin (0.02));
    CHECK (s.booth.status (0).canQuantize);
    CHECK (s.beat (0) == Approx (stopped * 98 / 60).margin (0.001));

    s.tap (0, Button::quantize);
    s.tap (0, Button::play);
    const Frame again = s.now();
    s.run (1);
    CHECK (s.peakSince (0, again) != Approx (level).margin (0.01));
}

TEST_CASE ("A deck that is in use isn't loaded", "[booth][load]")
{
    BoothStage s;
    auto& b = s.booth;
    s.load (0, track (1));
    const auto next = s.add (track (2));

    SECTION ("playing, even with its fader down")
    {
        b.set (deckParam (0, DeckParam::fader), 0);
        s.tap (0, Button::play);
        CHECK (b.load (0, next) == LoadResult::deckIsPlaying);
        CHECK (b.load (0, next, false, Hand::agent) == LoadResult::deckIsPlaying);
        CHECK_FALSE (b.status (0).notice.empty());
        s.run (0.2);
        CHECK (s.deck (0).track == 1);
        CHECK (b.load (0, next, true) == LoadResult::started);
        s.run (0.2);
        CHECK (s.deck (0).track == 2);
        CHECK_FALSE (s.deck (0).isPlaying);
    }
    SECTION ("playing, and what comes next goes on")
    {
        b.setSettings ([] { Settings x; x.goesOnAfterLoading = true; return x; }());
        s.tap (0, Button::play);
        s.run (0.5);
        b.load (0, next, true);
        s.run (0.5);
        CHECK (s.deck (0).track == 2);
        CHECK (s.deck (0).isPlaying);
    }
    SECTION ("previewing")
    {
        b.press (0, Button::cue);
        CHECK (b.load (0, next) == LoadResult::deckIsPlaying);
        b.release (0, Button::cue);
        s.run (0.1);
        CHECK (b.load (0, next) == LoadResult::started);
    }
    SECTION ("needed by the plan")
    {
        b.beatsUntilPlanned = [] (int d) { return d == 0 ? 31.0 : 33.0; };
        CHECK (b.load (0, next) == LoadResult::deckIsPlaying);
        CHECK (b.load (1, next) == LoadResult::started);
    }
    SECTION ("started while the next track loads")
    {
        s.holdsLoads = true;
        CHECK (b.load (0, next) == LoadResult::started);
        CHECK (b.status (0).isLoading);
        s.run (0.05);
        s.tap (0, Button::play);
        s.run (0.1);
        s.waiting[0].done (s.assets[2]);
        s.run (0.3);
        CHECK (s.deck (0).track == 1);
        CHECK (s.deck (0).isPlaying);
        CHECK_FALSE (b.status (0).problem.empty());
        CHECK_FALSE (b.status (0).isLoading);
    }
}

TEST_CASE ("Loads that finish out of order end with the last one", "[booth][load]")
{
    BoothStage s;
    s.holdsLoads = true;
    for (TrackId id = 1; id <= 20; ++id)
    {
        auto t = track (id);
        t.seconds = 5;
        CHECK (s.booth.load (0, s.add (t)) == LoadResult::started);
        s.runFrames (blockFrames);
    }

    REQUIRE (s.waiting.size() == 20);
    s.waiting[19].done (s.assets[20]);
    s.runFrames (blockFrames);
    for (std::size_t i = 0; i < 19; ++i)
    {
        s.waiting[i].done (i % 5 == 0 ? Result<AssetRef> (Error { "gone" }) : Result<AssetRef> (s.assets[(TrackId) i + 1]));
        s.runFrames (blockFrames);
        CHECK (s.deck (0).track == 20);
    }
    CHECK (s.booth.status (0).problem.empty());

    // Nobody holds the sound of the others any more.
    s.waiting.clear();
    s.engine.collect();
    for (TrackId id = 1; id < 20; ++id) CHECK (s.assets[id].use_count() == 1);
}

TEST_CASE ("A file that can't be read leaves the old track", "[booth][load]")
{
    BoothStage s;
    s.load (0, track (1));
    s.booth.seek (0, 12);
    CHECK (s.booth.load (0, trackOf (track (7))) == LoadResult::started);
    s.run (0.1);
    CHECK (s.booth.status (0).problem == "The file is missing");
    CHECK (s.booth.status (0).track->id == 1);
    CHECK (s.seconds (0) == Approx (12).margin (exactly));
    CHECK (s.booth.load (0, nullptr) == LoadResult::notFound);
}

TEST_CASE ("What a new track resets, and what stays", "[booth][load]")
{
    BoothStage s;
    auto& b = s.booth;
    auto first = track (1);
    first.sound = engine::test::musicAt (120, (Frame) (60 * rate), numStems);
    s.load (0, first);

    // Of the track.
    b.set (deckParam (0, DeckParam::trim), 0.5f);
    b.set (deckParam (0, DeckParam::semitones), 2);
    b.set (engine::stemGain (0, Stem::bass), 0.3f);
    s.tap (0, Button::muteStem, 0);
    s.tap (0, Button::slip);
    b.setLoop (0, 8, 2);
    // Of the deck.
    s.tap (0, Button::quantize);
    s.tap (0, Button::keyLock);
    s.tap (0, Button::sync);
    b.setTempoRange (0, 0.16f);
    b.set (deckParam (0, DeckParam::low), 0.2f);
    b.set (deckParam (0, DeckParam::fader), 0.7f);
    b.set (deckParam (0, DeckParam::cue), 1);
    b.setFilter (0, -0.4f);
    s.tap (0, Button::loopDouble);
    s.run (0.1);
    const int power = b.status (0).loopPower;

    s.load (0, track (2));
    s.run (0.2);
    const auto snapshot = s.engine.snapshot();
    const auto value = [&] (DeckParam p) { return snapshot.value (deckParam (0, p)); };
    const auto status = b.status (0);

    CHECK (value (DeckParam::trim) == 1);
    CHECK (value (DeckParam::semitones) == 0);
    for (int stem = 0; stem < numStems; ++stem) CHECK (snapshot.value (engine::stemGain (0, (Stem) stem)) == 1);
    CHECK_FALSE (status.isMuted[0]);
    CHECK_FALSE (s.deck (0).slip);
    CHECK (s.deck (0).loopBeats == 0);
    CHECK (status.loopInSeconds == -1);
    CHECK (status.tempo == 1);

    CHECK_FALSE (status.quantize);
    CHECK_FALSE (s.deck (0).keyLock);
    CHECK (status.sync == DeckStatus::Sync::off);
    CHECK (status.tempoRange == 0.16f);
    CHECK (status.loopPower == power);
    CHECK (value (DeckParam::low) == 0.2f);
    CHECK (value (DeckParam::fader) == 0.7f);
    CHECK (value (DeckParam::cue) == 1);
    CHECK (b.filter (0) == Approx (-0.4f));

    b.setSettings ([] { Settings x; x.resetsMixerOnLoad = true; return x; }());
    s.load (0, track (3));
    s.run (0.2);
    CHECK (s.engine.snapshot().value (deckParam (0, DeckParam::low)) == 1);
    CHECK (b.filter (0) == 0);
}

TEST_CASE ("Instant doubles are the same sound", "[booth][doubles]")
{
    for (const bool isPlaying : { true, false })
    {
        BoothStage s;
        auto t = track (1);
        t.sound = engine::test::musicAt (120, (Frame) (60 * rate), numStems);
        s.load (0, t);
        s.tap (0, Button::keyLock);
        s.booth.seek (0, 7.123);
        if (isPlaying) s.tap (0, Button::play);
        s.booth.set (deckParam (0, DeckParam::fader), 1);
        s.tap (0, Button::muteStem, 1);
        s.booth.setLoop (0, 14, 8);
        s.run (1.234);

        s.booth.copyDeck (0, 1);
        const Frame from = s.now() + 2048;
        s.run (0.1);
        CHECK (s.deck (1).track == 1);
        CHECK (s.deck (1).isPlaying == isPlaying);
        CHECK (s.deck (1).loopBeats == 8);
        CHECK_FALSE (s.deck (1).keyLock);
        CHECK (s.booth.status (1).isMuted[1]);
        CHECK (s.seconds (1) == Approx (s.seconds (0)).margin (1.0e-9));
        s.run (6);

        double difference = 0, sum = 0;
        for (auto i = (std::size_t) from; i < s.sound (0).size(); ++i)
        {
            difference = std::max (difference, (double) std::abs (s.sound (0)[i] - s.sound (1)[i]));
            sum = std::max (sum, (double) std::abs (s.sound (0)[i]));
        }
        CHECK (difference < 1.0e-4);
        CHECK ((sum > 0.05) == isPlaying);
    }
}

TEST_CASE ("Eject, and eject again", "[booth][load]")
{
    BoothStage s;
    s.load (0, track (1));
    s.booth.seek (0, 17.5);
    s.tap (0, Button::play);
    s.booth.eject (0);
    s.run (0.1);
    CHECK (s.deck (0).track == 1);
    CHECK (s.deck (0).isPlaying);
    CHECK_FALSE (s.booth.status (0).notice.empty());

    s.tap (0, Button::play);
    s.run (0.1);
    const double at = s.seconds (0);
    s.booth.eject (0);
    s.run (0.1);
    CHECK (s.booth.status (0).track == nullptr);
    CHECK (s.deck (0).track == 0);
    s.booth.eject (0);
    s.run (0.1);
    CHECK (s.deck (0).track == 1);
    CHECK (s.seconds (0) == Approx (at).margin (exactly));
    CHECK_FALSE (s.deck (0).isPlaying);
}

TEST_CASE ("Stems arrive under a track that plays", "[booth][load]")
{
    BoothStage s;
    auto t = track (1);
    t.sound = engine::test::musicAt (120, (Frame) (30 * rate), 1);
    s.load (0, t);
    CHECK_FALSE (s.booth.press (0, Button::muteStem, 0));
    CHECK_FALSE (s.booth.status (0).notice.empty());
    s.tap (0, Button::play);
    s.run (1);
    const double before = s.seconds (0);

    s.booth.replaceSound (1, engine::test::musicAt (120, (Frame) (30 * rate), numStems));
    s.run (0.5);
    CHECK (s.seconds (0) == Approx (before + 0.5).margin (0.006));
    for (int stem = 0; stem < numStems; ++stem)
    {
        s.booth.press (0, Button::muteStem, stem);
        s.booth.release (0, Button::muteStem, stem);
    }
    s.run (0.2);
    const Frame from = s.now();
    s.run (1);
    CHECK (s.peakSince (0, from) < 1.0e-3f);
}
