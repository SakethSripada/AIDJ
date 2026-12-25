#include "Sounds.h"
#include "analysis/files/Mp4Trim.h"
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace spritz;
using namespace spritz::analysis;

/** Whatever is wrong with a file, the program goes on. Run with sanitizers to get the most out of it. */
TEST_CASE ("Damaged files never crash a decoder", "[decode][damage]")
{
    const TemporaryFolder folder;
    std::mt19937 random (7);
    const auto below = [&] (std::size_t n) { return (std::size_t) (random() % n); };

    std::vector<std::vector<unsigned char>> originals;
    for (const auto* name : { "lame_cbr.mp3", "lame_vbr.mp3", "sixteen.flac", "vorbis.ogg", "opus.opus", "edit_list.m4a", "lossless.m4a", "plain.aac" })
        originals.push_back (bytesOf (dataFile (name)));

    Bytes samples;
    for (int i = 0; i < 8000; ++i) samples.little (random(), 2);
    originals.push_back (waveFile (1, 16, 2, 44100, samples).data);
    originals.push_back (waveFile (2, 4, 2, 44100, samples).data);

    int readable = 0;

    for (int round = 0; round < 60; ++round)
        for (const auto& original : originals)
        {
            auto bytes = original;

            // Mostly near the start, where the numbers are that decoders trust.
            for (auto n = 1 + below (12); n > 0; --n) bytes[below (below (2) == 0 ? 200 : bytes.size())] = (unsigned char) random();
            if (below (4) == 0) bytes.resize (1 + below (bytes.size()));
            if (below (6) == 0) bytes.insert (bytes.begin() + (std::ptrdiff_t) below (bytes.size()), below (5000), (unsigned char) random());

            const auto path = folder.write ("damaged", bytes);
            const auto audio = decode (path);
            InputFile file (path);
            (void) Mp4Trim::of (file);
            if (! audio)
            {
                CHECK_FALSE (audio.error().message.empty());
                continue;
            }

            ++readable;
            CHECK (audio->frames() > 0);
            CHECK (audio->channels[0].size() == audio->channels[1].size());
            for (const auto x : audio->channels[0])
                if (! (std::abs (x) <= 64)) FAIL ("not a sample: " << x);
            (void) readTags (path);
            (void) Cache::keyOf (path);
        }

    CHECK (readable > 200);
}
