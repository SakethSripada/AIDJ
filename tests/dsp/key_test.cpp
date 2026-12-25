#include "DrumLoop.h"
#include "SyntheticSong.h"
#include "dsp/analysis/KeyDetector.h"
#include <catch2/catch_test_macros.hpp>
#include <ctime>

using namespace spritz::dsp;
using namespace spritz::dsp::test;

TEST_CASE ("the key and the tuning of songs are found", "[analysis][key]")
{
    int exact = 0, near = 0, tuned = 0;
    double seconds = 0, audioSeconds = 0;

    for (unsigned n = 0; n < 200; ++n)
    {
        SyntheticSong::Settings s;
        s.seed = 1000 + n;
        s.root = (int) (n % 12);
        s.isMinor = n % 24 >= 12;
        s.tempo = 80.0 + (n * 7) % 70;
        s.tuning = n % 4 == 0 ? (double) ((int) (n * 13 % 81) - 40) : 0.0;
        s.hasDrums = n % 3 != 0;
        s.bars = 8;
        const auto song = SyntheticSong::make (s);
        const auto buffer = song.buffer();
        const auto start = std::clock();
        const auto key = detectKey (*buffer);
        seconds += (double) (std::clock() - start) / CLOCKS_PER_SEC;
        audioSeconds += (double) song.audio.size() / song.sampleRate;
        REQUIRE (key);

        const bool isRight = key->root == s.root && key->isMinor == s.isMinor;
        const int fifths = ((key->root - s.root) * 7 % 12 + 12) % 12;
        exact += isRight;
        near += isRight || (key->isMinor == s.isMinor && (fifths == 1 || fifths == 11)) || (key->isMinor != s.isMinor && (key->root - s.root + 24) % 12 == (s.isMinor ? 3 : 9));
        tuned += std::abs (key->tuning - s.tuning) < 4.0;
        if (! isRight) UNSCOPED_INFO (n << ": " << s.root << (s.isMinor ? "m" : "") << " found " << key->root << (key->isMinor ? "m" : "") << " confidence " << key->confidence);
    }

    INFO ("exact " << exact << ", exact or a close relative " << near << ", tuning " << tuned << " of 200; " << audioSeconds / seconds << " times real time");
    CHECK (exact >= 180);
    CHECK (near >= 196);
    CHECK (tuned >= 196);
}

TEST_CASE ("a drum loop has no key", "[analysis][key]")
{
    int found = 0;
    for (unsigned seed = 1; seed <= 20; ++seed)
        found += detectKey (*DrumLoop::make (seed).buffer()).has_value();
    CHECK (found == 0);
}
