#include "EngineTests.h"
#include "ReferenceDeck.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <deque>
#include <random>
#include <string>
#include <utility>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

namespace
{
constexpr int numDecks = 3;
constexpr double period = 2048, wholeTrack = 200;       // frames, beats

/** A sound that tells where it is: its two sides are the hands of a clock that turns once in a period. */
AssetRef clockAt (Frame frames)
{
    std::array<std::vector<float>, 2> x;
    for (std::size_t c = 0; c < 2; ++c)
        for (Frame i = 0; i < frames; ++i)
            x[c].push_back ((float) (0.7 * std::sin (2 * std::numbers::pi * (double) i / period + (c == 0 ? std::numbers::pi / 2 : 0))));
    return *RamPcm::make (RamPcm::Stereo { x[0], x[1] });
}

/** Three decks and what they should be doing. */
struct Table
{
    std::array<double, numDecks> bpm { 120, 126, 87 };
    std::unique_ptr<Player> player = std::make_unique<Player> (Config {});
    ReferenceClock clock;
    std::vector<ReferenceDeck> expected;
    std::array<DeckSound, maxDecks> sounds;
    ParamBlock params;
    std::string log;

    struct Past { double beat, travelled; };
    std::array<std::deque<Past>, numDecks> heard;       // since the last jump of any kind
    std::array<int, numDecks> settled {};
    std::array<ReferenceDeck::Mode, numDecks> lastMode {};

    Table()
    {
        for (int d = 0; d < numDecks; ++d)
        {
            const double tempo = bpm[(std::size_t) d];
            const auto frames = (Frame) std::ceil (wholeTrack * 60 * rate / tempo);
            player->load (d, { clockAt (frames), BeatGrid::steady (0, tempo), (std::uint64_t) d + 1, 1 });
            player->send ({ SetKeyLock { (std::uint8_t) d, false } });
            expected.emplace_back (tempo, (double) frames * tempo / 60 / rate);
        }
    }

    double framesAt (int d, double beat) const          { return beat * 60 * rate / bpm[(std::size_t) d]; }

    void run (int quanta)
    {
        for (int q = 0; q < quanta; ++q)
        {
            std::array<double, numDecks> before {};
            for (int d = 0; d < numDecks; ++d) before[(std::size_t) d] = framesAt (d, expected[(std::size_t) d].now.beat);

            player->receive (nullptr);
            MixerTime when;
            player->render (sounds, params, when, nullptr);
            for (Event e; player->nextEvent (e);) {}

            for (int i = 0; i < quantum; ++i)
            {
                clock.step();
                for (auto& deck : expected) deck.step (clock);
            }

            compare (before);
        }
    }

    void compare (const std::array<double, numDecks>& before)
    {
        auto snapshot = std::make_unique<Snapshot>();
        player->describe (*snapshot);
        CAPTURE (log);

        for (int d = 0; d < numDecks; ++d)
        {
            const auto n = (std::size_t) d;
            const auto& is = snapshot->decks[n];
            const auto& should = expected[n].now;
            CAPTURE (d, is.beat, should.beat, is.rate, should.speed.value, settled[n]);

            REQUIRE (is.isPlaying == (should.mode == ReferenceDeck::Mode::playing));
            REQUIRE (is.isScratching == (should.mode == ReferenceDeck::Mode::scratching));
            // A hand takes a deck over at the mean speed of a quantum, which adds up where nothing holds the phase.
            const double allowed = should.mode == ReferenceDeck::Mode::playing && should.follows && should.locks ? 1.5 : 0.001 * rate;
            // At a seam one of the two may already be on the other side of it.
            const double round = should.loopIsOn ? should.loopBeats : 1.0e9;
            REQUIRE (std::abs (framesAt (d, ReferenceDeck::nearest (is.beat - should.beat, round))) < allowed);
            REQUIRE (is.locksPhase == (should.follows && should.locks));
            REQUIRE (is.followsTempo == should.follows);
            if (is.locksPhase) REQUIRE (std::abs (is.phaseOffset - should.offset) < 1.0e-3);
            REQUIRE ((is.loopBeats > 0) == should.loopIsOn);
            if (should.loopIsOn) REQUIRE (std::abs (is.loopStart - should.loopStart) + std::abs (is.loopBeats - should.loopBeats) < 1.0e-6);
            REQUIRE (is.slip == expected[n].underneath.has_value());
            if (is.slip)
            {
                const auto& shadow = *expected[n].underneath;
                REQUIRE (std::abs (framesAt (d, ReferenceDeck::nearest (is.slipBeat - shadow.beat, shadow.loopIsOn ? shadow.loopBeats : 1.0e9))) < 0.002 * rate);
            }

            heard[n].push_back ({ should.beat, should.travelled });
            if (heard[n].size() > 40) heard[n].pop_front();
            listen (d, before[n], is.rate);
        }
    }

    /** Whether the sound comes from there too, once every fade is over. */
    void listen (int d, double from, double rateNow)
    {
        const auto n = (std::size_t) d;
        const auto& should = expected[n].now;
        const double end = framesAt (d, should.loopStart + should.loopBeats), start = framesAt (d, should.loopStart);
        const bool isInFade = should.loopIsOn && (std::abs (from - end) < 1200 || std::abs (from - start) < 1200);

        // A brake or the end of a track stops a deck long after the command.
        if (std::exchange (lastMode[n], should.mode) != should.mode) settled[n] = 0;
        if (++settled[n] < 12 || isInFade || from < 600 || from > framesAt (d, wholeTrack) - 3000) return;
        if (should.mode == ReferenceDeck::Mode::stopped) { REQUIRE (sounds[n].isSilent); return; }
        if (std::abs (rateNow) < 0.05 || should.mode == ReferenceDeck::Mode::braking) return;

        const double left = sounds[n].stems[0].channels[0][0], right = sounds[n].stems[0].channels[1][0];
        const double at = std::atan2 (right, left) / (2 * std::numbers::pi) * period;
        const double level = std::hypot (left, right);
        CAPTURE (from, at, level);
        REQUIRE (std::abs (ReferenceDeck::nearest (at - from, period)) < 4 + 0.0005 * rate);
        REQUIRE (std::abs (level - 0.7) < 0.02);
    }

    void press (std::mt19937& random);
};

void Table::press (std::mt19937& random)
{
    const auto any = [&] (double low, double high) { return low + (high - low) * (double) random() / 4294967296.0; };
    const auto coin = [&] { return random() % 2 == 0; };
    const int d = (int) (random() % (unsigned) numDecks);
    const auto n = (std::size_t) d;
    const auto deck = (std::uint8_t) d;
    auto& e = expected[n];
    const double beatNow = e.now.beat;
    const auto modeNow = e.now.mode;
    bool isSeen = true;                                 // the hand has seen what the deck does now

    const auto send = [&] (Command::What what, const char* name)
    {
        player->send ({ what });
        log += std::string (name) + std::to_string (d) + ' ';
        settled[n] = 0;
    };

    switch (random() % 16)
    {
        case 0:
        {
            const bool isAlone = std::none_of (expected.begin(), expected.end(), [] (const auto& x) { return x.isMoving() || (x.underneath && x.underneath->mode != ReferenceDeck::Mode::stopped); });
            send (Play { deck }, "play");
            e.play (clock, isAlone);
            break;
        }
        case 1:
        {
            const double brake = coin() ? 0 : any (0.05, 0.5);
            send (Stop { deck, (float) brake }, "stop");
            e.stop ((double) (float) brake, clock);
            break;
        }
        case 2:
        {
            const double to = std::floor (any (0, 4 * wholeTrack)) / 4;
            send (Jump { deck, to, 0, 0 }, "jump");
            e.jump (to, 0, 0, 0, clock);
            break;
        }
        case 3:
        {
            // In a loop that is shorter than the delay nobody can tell how much time has passed.
            if (heard[n].empty() || (e.now.loopIsOn && e.now.loopBeats < 0.5)) break;
            const auto pressed = heard[n][random() % heard[n].size()];
            const double to = std::floor (any (0, wholeTrack)), sinceThen = e.now.travelled - pressed.travelled;
            if (sinceThen < 0) break;
            send (Jump { deck, to, 1, pressed.beat }, "cue");
            e.jump (to, 1, pressed.beat, sinceThen, clock);
            break;
        }
        case 4:
        {
            const double by = std::floor (any (-16, 17));
            send (JumpBy { deck, by }, "skip");
            e.jumpBy (by);
            break;
        }
        case 5: case 6:
        {
            const bool follows = random() % 4 != 0, locks = follows && coin();
            const double ratio = std::exp2 ((double) (random() % 3) - 1);
            send (SetSync { deck, follows, locks, (float) ratio }, "sync");
            e.onBoth ([&] (auto& p) { e.setSync (p, follows, locks, ratio, clock); });
            break;
        }
        case 7:
        {
            const double to = any (-1.5, 2);
            send (SetRate { deck, to }, "rate");
            e.onBoth ([&] (auto& p) { e.setRate (p, to); });
            break;
        }
        case 8:
        {
            const auto by = (float) any (-0.3, 0.3);
            send (Nudge { deck, by }, "nudge");
            e.onBoth ([&] (auto& p) { if (p.mode == ReferenceDeck::Mode::playing) p.nudgeLeft += (double) by; });
            break;
        }
        case 9:
        {
            const auto by = coin() ? 0.0f : (float) any (-0.08, 0.08);
            send (Bend { deck, by }, "bend");
            e.onBoth ([&] (auto& p) { p.bend.to ((double) by, 0.05); });
            break;
        }
        case 10: case 11:
        {
            const double beats = std::exp2 (std::floor (any (-5, 5))), start = std::floor (e.now.beat) + std::floor (any (-4, 3));
            send (SetLoop { deck, start, beats, true }, "loop");
            e.setLoop (true, start, beats, clock);
            break;
        }
        case 12:
            send (SetLoop { deck, 0, 0, false }, "loopOff");
            e.setLoop (false, 0, 0, clock);
            break;
        case 13:
        {
            const bool on = coin();
            send (SetSlip { deck, on }, on ? "slip" : "slipOff");
            e.setSlip (on, clock);
            break;
        }
        case 14:
        {
            const auto speed = (float) any (-3, 3);
            const int turns = 1 + (int) (random() % 4);
            for (int i = 0; i < turns; ++i)
            {
                send (Scratch { deck, speed / (float) (i + 1) }, "scratch");
                e.scratch ((double) (speed / (float) (i + 1)), clock);
                run (1 + (int) (random() % 20));
            }
            if (coin()) break;
            send (EndScratch { deck }, "release");
            e.endScratch (clock);
            isSeen = false;
            break;
        }
        default:
        {
            const double to = any (100, 150), glide = (double) (float) any (0, 1);
            player->send ({ SetTempo { to, (float) glide } });
            log += "tempo ";
            clock.targetBpm = to;
            clock.glideLeft = std::floor (glide * rate);
            break;
        }
    }

    if (! isSeen || e.now.beat != beatNow || e.now.mode != modeNow) heard[n].clear();
}
}

TEST_CASE ("Decks do what the descriptions of the commands say, whatever is pressed", "[engine][live]")
{
    const auto part = GENERATE (0u, 1u, 2u, 3u);
    for (std::uint32_t seed = 1 + part * 15; seed <= 15 + part * 15; ++seed)
    {
        CAPTURE (seed);
        std::mt19937 random (seed);
        Table table;
        table.run (1);

        for (int i = 0; i < 80; ++i)
        {
            table.press (random);
            table.run (1 + (int) (random() % (i % 5 == 0 ? 400 : 60)));
        }
    }
}
