#include "Sounds.h"
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <chrono>
#include <thread>

using namespace spritz;
using namespace spritz::analysis;

namespace
{
const std::string keyA (32, 'a'), keyB = std::string (31, 'b') + "0", keyC (32, 'c');

Stems someStems (float level = 1)
{
    Stems stems;
    for (std::size_t s = 0; s < stems.size(); ++s)
    {
        stems[s] = sweepAt (44100, 50000);
        for (auto& c : stems[s].channels)
            for (auto& x : c) x *= level * (1.0f + (float) s);     // 1.6 at the loudest, which 16 bits can't hold as they are
    }
    return stems;
}
}

TEST_CASE ("The key of a file stays when it moves and its tags change", "[cache]")
{
    const TemporaryFolder folder;

    for (const auto* name : { "lame_vbr.mp3", "sixteen.flac", "itunes.m4a", "vorbis.ogg" })
    {
        INFO (name);
        const auto bytes = bytesOf (dataFile (name));
        const auto key = Cache::keyOf (dataFile (name));
        CHECK (key.size() == 32);
        CHECK (Cache::keyOf (folder.write ("elsewhere", bytes)) == key);

        auto other = bytes;
        other[other.size() / 2] ^= 1;
        CHECK (Cache::keyOf (folder.write ("other", other)) != key);
    }

    // Another title, and none.
    auto tagged = bytesOf (dataFile ("lame_vbr.mp3"));
    const auto key = Cache::keyOf (dataFile ("lame_vbr.mp3"));
    tagged[25] ^= 1;
    CHECK (Cache::keyOf (folder.write ("retagged.mp3", tagged)) == key);
    tagged.insert (tagged.end(), 128, 0);
    std::copy_n ("TAG", 3, tagged.end() - 128);
    CHECK (Cache::keyOf (folder.write ("retagged.mp3", tagged)) == key);

    CHECK (Cache::keyOf (folder.file ("missing")).empty());
    CHECK (Cache::keyOf (folder.write ("empty", {})).empty());
}

TEST_CASE ("The key of a WAV file is about its sound", "[cache]")
{
    const TemporaryFolder folder;
    Bytes samples;
    for (int i = 0; i < 1000; ++i) samples.little ((std::uint64_t) i, 2);
    auto wave = waveFile (1, 16, 2, 44100, samples);
    const auto key = Cache::keyOf (folder.write ("a.wav", wave.data));
    wave.text ("LIST").little (4, 4).text ("INFO");
    CHECK (Cache::keyOf (folder.write ("b.wav", wave.data)) == key);
}

TEST_CASE ("Stems come back as they were", "[cache]")
{
    const TemporaryFolder folder;
    Cache cache (folder.file ("cache"));
    CHECK_FALSE (cache.hasStems (keyA));
    CHECK_FALSE (cache.loadStems (keyA));

    for (const float level : { 0.2f, 1.0f, 0.5f })                  // again replaces what was there
    {
        const auto stems = someStems (level);
        REQUIRE (cache.saveStems (keyA, stems));
        CHECK (cache.hasStems (keyA));

        const auto loaded = Cache (folder.file ("cache")).loadStems (keyA);
        REQUIRE (loaded);
        for (std::size_t s = 0; s < stems.size(); ++s)
        {
            const double gain = level * (1.0 + (double) s);
            CHECK ((*loaded)[s].frames() == 50000);
            CHECK ((*loaded)[s].sampleRate == 44100);
            CHECK (errorAt ((*loaded)[s], 0, 0, 0, gain) < -65);
            CHECK (errorAt ((*loaded)[s], 1, 0, 1, gain) < -65);
        }
    }

    CHECK_FALSE (cache.saveStems (keyB, Stems {}));
    CHECK_FALSE (cache.saveStems ("../../somewhere", someStems()));
    CHECK_FALSE (cache.hasStems ("../.."));
}

TEST_CASE ("Damaged stems count as none", "[cache]")
{
    const TemporaryFolder folder;
    Cache cache (folder.file ("cache"));
    REQUIRE (cache.saveStems (keyA, someStems()));
    const auto bass = folder.path / "cache" / "aa" / keyA / "stems" / "bass.flac";
    REQUIRE (std::filesystem::exists (bass));
    std::filesystem::resize_file (bass, std::filesystem::file_size (bass) / 2);
    CHECK_FALSE (cache.loadStems (keyA));
}

TEST_CASE ("Waveforms and artwork are kept", "[cache]")
{
    const TemporaryFolder folder;
    const auto wave = makeWaveform (sweepAt (44100, 50000));
    {
        Cache cache (folder.file ("cache"));
        CHECK (cache.waveform (keyA) == nullptr);
        CHECK (cache.artwork (keyA).empty());
        REQUIRE (cache.saveWaveform (keyA, wave));
        REQUIRE (cache.saveArtwork (keyA, { 1, 2, 3 }));
        CHECK (cache.waveform (keyA) == cache.waveform (keyA));     // the same one, from memory
    }
    Cache cache (folder.file ("cache"));
    const auto loaded = cache.waveform (keyA);
    REQUIRE (loaded != nullptr);
    CHECK (loaded->levels[0].size() == wave.levels[0].size());
    CHECK (cache.artwork (keyA) == std::vector<unsigned char> { 1, 2, 3 });
    CHECK_FALSE (cache.saveWaveform ("", wave));
}

TEST_CASE ("Trimming forgets the stems that weren't used for longest, and nothing else", "[cache]")
{
    using namespace std::chrono_literals;
    const TemporaryFolder folder;
    Cache cache (folder.file ("cache"));
    const auto wave = makeWaveform (sweepAt (44100, 50000));

    for (const auto& key : { keyA, keyB, keyC })
    {
        REQUIRE (cache.saveStems (key, someStems()));
        REQUIRE (cache.saveWaveform (key, wave));
        std::this_thread::sleep_for (30ms);
    }

    REQUIRE (cache.loadStems (keyA));
    const auto all = cache.bytes();
    REQUIRE (all > 100'000);
    cache.trimTo (all);
    CHECK (cache.hasStems (keyB));

    cache.trimTo (all - 1);
    CHECK (cache.hasStems (keyA));
    CHECK_FALSE (cache.hasStems (keyB));
    CHECK (cache.hasStems (keyC));
    CHECK (cache.bytes() < all * 3 / 4);

    cache.trimTo (0);
    CHECK_FALSE (cache.hasStems (keyA));
    CHECK_FALSE (cache.hasStems (keyC));
    CHECK (cache.waveform (keyB) != nullptr);
}

TEST_CASE ("Several threads can use the cache", "[cache]")
{
    const TemporaryFolder folder;
    Cache cache (folder.file ("cache"));
    REQUIRE (cache.saveStems (keyA, someStems()));
    const auto wave = makeWaveform (sweepAt (44100, 50000));

    std::atomic<int> failures { 0 };
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
        threads.emplace_back ([&, t]
        {
            for (int i = 0; i < 6; ++i)
            {
                if (t == 0)         { if (! cache.saveStems (keyA, someStems())) ++failures; }
                else if (t == 1)    { if (! cache.saveWaveform (keyB, wave) || cache.waveform (keyB) == nullptr) ++failures; }
                else                { if (! cache.loadStems (keyA)) ++failures; }
            }
        });
    for (auto& t : threads) t.join();
    CHECK (failures == 0);
}
