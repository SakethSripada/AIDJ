#include "ClickDetector.h"
#include "EngineTests.h"
#include <catch2/catch_test_macros.hpp>
#include <random>
#include <string>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

namespace
{
/** Presses anything, in no order that makes sense. */
struct Hands
{
    std::mt19937 random;
    std::string log;

    double any (double from, double to)                 { return from + (to - from) * (double) random() / 4294967296.0; }
    bool coin()                                         { return random() % 2 == 0; }

    Command::What next()
    {
        const auto named = [this] (const char* name, Command::What what) { log += name; log += ' '; return what; };

        switch (random() % 17)
        {
            case 0:     return named ("play", Play { 0 });
            case 1:     return named ("stop", Stop { 0, coin() ? 0.0f : (float) any (0.1, 0.5) });
            case 2:     return named ("jump", Jump { 0, any (0, 60), 0, 0 });
            case 3:     return named ("jumpInPhase", Jump { 0, any (0, 60), 1, any (0, 60) });
            case 4:     return named ("jumpBy", JumpBy { 0, std::round (any (-8, 8)) });
            case 5:     return named ("sync", SetSync { 0, true, coin(), 1 });
            case 6:     return named ("free", SetSync { 0, false, false, 1 });
            case 7:     return named ("rate", SetRate { 0, any (0.8, 1.2) });
            case 8:     return named ("nudge", Nudge { 0, (float) any (-0.2, 0.2) });
            case 9:     return named ("bend", Bend { 0, coin() ? 0.0f : (float) any (-0.08, 0.08) });
            case 10:    return named ("loop", SetLoop { 0, std::floor (any (0, 50)), std::exp2 (std::floor (any (-4, 4))), true });
            case 11:    return named ("loopOff", SetLoop { 0, 0, 0, false });
            case 12:    return named ("slip", SetSlip { 0, coin() });
            case 13:    return named ("scratch", Scratch { 0, (float) any (-3, 3) });
            case 14:    return named ("tempo", SetTempo { any (110, 135), (float) any (0, 0.5) });
            case 15:    return named ("keyLock", SetKeyLock { 0, coin() });
            default:    return named ("release", EndScratch { 0 });
        }
    }
};
}

TEST_CASE ("Whatever hands do, nothing clicks and a playing deck is heard", "[engine][live]")
{
    // An even low tone: any jump of the waveform stands out, and so does a gap.
    const auto tone = sineAt (300, 0.5, (Frame) (60 * rate));

    for (std::uint32_t seed = 1; seed <= 40; ++seed)
    {
        Hands hands { std::mt19937 (seed), {} };
        Stage stage;
        stage.player.load (0, { tone, BeatGrid::steady (0.1, 120), 1, 1 });
        stage.send (Play { 0 });
        stage.run (64 * 20);

        for (int i = 0; i < 25; ++i)
        {
            stage.send (hands.next());
            const auto before = stage.left (0).size();
            stage.run (64 * (Frame) (1 + hands.random() % 60));
            const auto& x = stage.left (0);

            CAPTURE (seed, hands.log);
            REQUIRE (loudestClick (x, before > 100 ? before - 100 : 0, x.size()).level < -42);
        }

        // Let go of everything. After that it plays, at an even level.
        stage.send (EndScratch { 0 });
        stage.send (SetLoop { 0, 0, 0, false });
        stage.send (SetSlip { 0, false });
        stage.send (Jump { 0, 4, 0, 0 });
        stage.send (Play { 0 });
        stage.send (SetKeyLock { 0, seed % 2 == 0 });
        stage.run (64 * 150);
        const auto from = stage.left (0).size();
        stage.run (64 * 300);

        CAPTURE (seed, hands.log);
        REQUIRE (stage.state (0).isPlaying);
        const auto& x = stage.left (0);
        for (std::size_t i = from; i + 882 < x.size(); i += 882) REQUIRE (std::abs (levelOf (x, i, i + 882) + 9.03) < 1.5);
    }
}
