#include "Sounds.h"
#include "analysis/files/Mp4Trim.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <bit>
#include <cstring>

using namespace spritz;
using namespace spritz::analysis;

namespace
{
Audio decoded (const std::string& path)
{
    auto audio = decode (path);
    INFO (path << ": " << (audio ? "" : audio.error().message));
    REQUIRE (audio);
    return *std::move (audio);
}

struct Expected { const char* file; double rate; int frames, tolerance; double error; };
}

TEST_CASE ("Compressed files start at the sample at which they were made to start", "[decode]")
{
    const auto e = GENERATE (Expected { "lame_cbr.mp3", 44100, sweepFrames, 0, -20 },
                             Expected { "lame_vbr.mp3", 44100, sweepFrames, 0, -20 },
                             Expected { "mono_22k.mp3", 22050, sweepFrames / 2, 30, -100 },
                             Expected { "vorbis.ogg", 44100, sweepFrames, 0, -20 },
                             Expected { "opus.opus", 48000, (int) (sweepFrames * 48.0 / 44.1), 1, -20 },
                             Expected { "sixteen.flac", 44100, sweepFrames, 0, -80 });
    const auto audio = decoded (dataFile (e.file));
    INFO (e.file << ", error " << errorAt (audio, 0, 0) << " and " << errorAt (audio, 1, 0));

    CHECK (audio.sampleRate == e.rate);
    CHECK (std::abs ((int) audio.frames() - e.frames) <= e.tolerance);

    if (e.error > -100)
    {
        CHECK (lagOf (audio) == 0);
        CHECK (errorAt (audio, 0, 0) < e.error);
        CHECK (errorAt (audio, 1, 0) < e.error);
    }
    else
    {
        CHECK ((audio.channels[0] == audio.channels[1]));
    }
}

TEST_CASE ("AAC and Apple Lossless files start where they should", "[decode]")
{
    const auto e = GENERATE (Expected { "edit_list.m4a", 44100, sweepFrames, 1024, -20 },        // some keep the padding at the end
                             Expected { "itunes.m4a", 44100, sweepFrames, 1024, -20 },
                             Expected { "lossless.m4a", 44100, sweepFrames, 0, -80 });
    const auto audio = decode (dataFile (e.file));

    if (! audio && audio.error().message.find ("FFmpeg") != std::string::npos) SKIP ("built without FFmpeg");
    INFO (e.file << (audio ? "" : ": " + audio.error().message));
    REQUIRE (audio);
    INFO ("frames " << audio->frames() << ", error " << errorAt (*audio, 0, 0));
    CHECK (audio->sampleRate == e.rate);
    CHECK (std::abs ((int) audio->frames() - e.frames) <= e.tolerance);
    CHECK (lagOf (*audio) == 0);
    CHECK (errorAt (*audio, 0, 0) < e.error);
    CHECK (errorAt (*audio, 1, 0) < e.error);
}

TEST_CASE ("MP4 files say how much their encoder put in front", "[decode]")
{
    const auto trimOf = [] (const char* name)
    {
        InputFile file (dataFile (name));
        return Mp4Trim::of (file);
    };

    CHECK (std::lround (trimOf ("edit_list.m4a").delay * 44100) == 1024);
    CHECK (std::lround (trimOf ("itunes.m4a").delay * 44100) == 1024);
    CHECK (trimOf ("itunes.m4a").frames == sweepFrames);
    CHECK (trimOf ("lossless.m4a").delay == 0);
    CHECK (trimOf ("vorbis.ogg").delay == 0);
}

TEST_CASE ("AAC without a container can be read", "[decode]")
{
    const auto audio = decode (dataFile ("plain.aac"));
    if (! audio && audio.error().message.find ("FFmpeg") != std::string::npos) SKIP ("built without FFmpeg");
    REQUIRE (audio);

    // Nothing in it says how long the delay of the encoder is.
    const int lag = lagOf (*audio);
    INFO ("lag " << lag);
    CHECK (lag >= 0);
    CHECK (lag <= 2112);
    CHECK (errorAt (*audio, 0, lag) < -20);
}

TEST_CASE ("An MP3 without a header keeps the delay of its encoder, as nothing says how long it is", "[decode]")
{
    const auto audio = decoded (dataFile ("no_header.mp3"));
    CHECK (audio.frames() % 1152 == 0);
    CHECK (lagOf (audio) == 1105);
}

TEST_CASE ("Tags around an MP3 don't change where it starts or ends", "[decode]")
{
    const TemporaryFolder folder;
    const auto plain = bytesOf (dataFile ("lame_cbr.mp3"));
    const auto expected = decoded (dataFile ("lame_cbr.mp3"));

    Bytes front, back;
    front.text ("ID3").big (0x0300, 2).big (0, 1).big (0x0110, 4).data.resize (10 + 144, 0xff);      // looks like the start of frames
    back.text ("APETAGEX").little (2000, 4).little (32 + 10, 4).little (1, 4).little (0xa0000000, 4).little (0, 8);
    back.data.resize (32 + 10, 'x');
    back.text ("APETAGEX").little (2000, 4).little (32 + 10, 4).little (1, 4).little (0x80000000, 4).little (0, 8);
    back.text ("TAG").data.resize (back.data.size() + 125, 0);

    Bytes file;
    file.append (front).data.insert (file.data.end(), plain.begin(), plain.end());
    file.append (back);
    const auto audio = decoded (folder.write ("tagged.mp3", file.data));
    CHECK (audio.frames() == expected.frames());
    CHECK ((audio.channels == expected.channels));
}

TEST_CASE ("The last frame of an MP3 is heard when something else follows it", "[decode]")
{
    const TemporaryFolder folder;
    auto bytes = bytesOf (dataFile ("no_header.mp3"));
    const auto expected = decoded (dataFile ("no_header.mp3"));
    bytes.insert (bytes.end(), 1000, 0);
    CHECK ((decoded (folder.write ("zeros.mp3", bytes)).channels == expected.channels));
}

TEST_CASE ("WAV and AIFF of any depth are read exactly", "[decode]")
{
    const TemporaryFolder folder;
    const std::array values { 0, 1, -1, 1000, -32768, 32767 };

    Bytes sixteen, twentyFour, bigEndian, floats;
    for (const int v : values)
        for (int c = 0; c < 2; ++c)
        {
            const int x = c == 0 ? v : v / 2;
            sixteen.little ((std::uint32_t) x & 0xffff, 2);
            twentyFour.little ((std::uint32_t) (x * 256) & 0xffffff, 3);
            bigEndian.big ((std::uint32_t) x & 0xffff, 2);
            floats.little (std::bit_cast<std::uint32_t> ((float) x / 32768.0f), 4);
        }

    // 44100 as an 80-bit number.
    const auto aiff = [&] (const std::string& kind, const Bytes& samples)
    {
        const bool isCompressed = kind != "AIFF";
        Bytes file;
        file.text ("FORM").big (4 + (isCompressed ? 32 : 26) + 16 + samples.data.size(), 4).text (isCompressed ? "AIFC" : "AIFF");
        if (isCompressed) file.text ("FVER").big (4, 4).big (0xa2805140, 4);
        file.text ("COMM").big (isCompressed ? 24 : 18, 4).big (2, 2).big (values.size(), 4).big (16, 2).big (0x400eac44, 4).big (0, 6);
        if (isCompressed) file.text (kind).big (0, 2);
        return file.text ("SSND").big (samples.data.size() + 8, 4).big (0, 8).append (samples);
    };

    const std::vector<std::pair<std::string, std::vector<unsigned char>>> files {
        { "16.wav", waveFile (1, 16, 2, 44100, sixteen).data }, { "24.wav", waveFile (1, 24, 2, 44100, twentyFour).data },
        { "float.wav", waveFile (3, 32, 2, 44100, floats).data }, { "a.aiff", aiff ("AIFF", bigEndian).data },
        { "sowt.aifc", aiff ("sowt", sixteen).data }, { "none.aifc", aiff ("NONE", bigEndian).data } };

    for (const auto& [name, bytes] : files)
    {
        INFO (name);
        const auto audio = decoded (folder.write (name, bytes));
        REQUIRE (audio.frames() == values.size());
        CHECK (audio.sampleRate == 44100);
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            CHECK (audio.channels[0][i] == (float) values[i] / 32768.0f);
            CHECK (audio.channels[1][i] == (float) (values[i] / 2) / 32768.0f);
        }
    }
}

TEST_CASE ("One channel goes to both sides, and six are folded down", "[decode]")
{
    const TemporaryFolder folder;
    Bytes mono, surround;
    for (int i = 0; i < 100; ++i)
    {
        mono.little ((std::uint64_t) i * 100, 2);
        for (const int level : { 8192, 0, 0, 30000, 0, 0 }) surround.little ((std::uint64_t) level, 2);     // front left and the subwoofer's
    }

    const auto one = decoded (folder.write ("mono.wav", waveFile (1, 16, 1, 48000, mono).data));
    CHECK ((one.channels[0] == one.channels[1]));
    CHECK (one.channels[0][50] == 5000 / 32768.0f);

    const auto six = decoded (folder.write ("six.wav", waveFile (1, 16, 6, 48000, surround).data));
    CHECK (std::abs (six.channels[0][50] - 0.25f / (1.0f + std::numbers::sqrt2_v<float>)) < 1e-6f);
    CHECK (six.channels[1][50] == 0);

    // Vorbis has another order: left, center, right and so on, which here are the two sweeps in turn.
    const auto vorbis = decoded (dataFile ("six_channels.ogg"));
    const double unit = 1 / (1 + std::numbers::sqrt2);
    INFO (errorAt (vorbis, 0, 0));
    CHECK (vorbis.frames() == sweepFrames);
    CHECK (lagOf (vorbis) != 99999);
    CHECK (std::abs (vorbis.channels[0][5000]) <= (float) (0.4 * (1 + unit)));
}

TEST_CASE ("The content decides what a file is, not its name", "[decode]")
{
    const TemporaryFolder folder;
    CHECK (decoded (folder.write ("really.wav", bytesOf (dataFile ("lame_cbr.mp3")))).frames() == sweepFrames);
    CHECK (decoded (folder.write ("song", bytesOf (dataFile ("sixteen.flac")))).frames() == sweepFrames);
    CHECK (decoded (folder.write (reinterpret_cast<const char*> (u8"\u97f3\u697d.mp3"), bytesOf (dataFile ("vorbis.ogg")))).frames() == sweepFrames);
}

TEST_CASE ("What can't be read is refused with a reason", "[decode]")
{
    const TemporaryFolder folder;
    const auto messageFor = [] (const std::string& path)
    {
        const auto audio = decode (path);
        return audio ? std::string() : audio.error().message;
    };

    CHECK (messageFor (folder.file ("missing.mp3")).find ("can't be opened") != std::string::npos);
    CHECK (messageFor (folder.file ("")).find ("can't be opened") != std::string::npos);
    CHECK_FALSE (messageFor (folder.write ("empty.wav", {})).empty());
    CHECK_FALSE (messageFor (folder.write ("silent.wav", waveFile (1, 16, 2, 44100, {}).data)).empty());
    CHECK_FALSE (messageFor (folder.write ("text.mp3", Bytes().text (std::string (5000, 'x')).data)).empty());
    CHECK_FALSE (messageFor (folder.write ("rate.wav", waveFile (1, 16, 2, 1, Bytes().little (0, 8)).data)).empty());
}

TEST_CASE ("Files that were cut off or have a hole are read as far as they go", "[decode]")
{
    const TemporaryFolder folder;
    const auto name = GENERATE (as<std::string>(), "lame_cbr.mp3", "sixteen.flac", "vorbis.ogg", "opus.opus");
    const auto bytes = bytesOf (dataFile (name));
    INFO (name);

    const auto half = decoded (folder.write ("half", { bytes.begin(), bytes.begin() + (std::ptrdiff_t) bytes.size() * 3 / 4 }));
    CHECK (half.frames() > sweepFrames / 2);
    CHECK (half.frames() < sweepFrames);
    CHECK (lagOf (half) == 0);

    auto damaged = bytes;
    std::fill_n (damaged.begin() + (std::ptrdiff_t) damaged.size() * 8 / 10, 300, (unsigned char) 0);
    CHECK (decoded (folder.write ("hole", damaged)).frames() > sweepFrames / 2);
}

TEST_CASE ("Values that aren't numbers become silence", "[decode]")
{
    const TemporaryFolder folder;
    Bytes samples;
    for (const float x : { NAN, INFINITY, 1e30f, 1.5f }) samples.little (std::bit_cast<std::uint32_t> (x), 4);
    const auto audio = decoded (folder.write ("bad.wav", waveFile (3, 32, 1, 44100, samples).data));
    CHECK (audio.channels[0] == std::vector<float> { 0, 0, 16, 1.5f });
}

TEST_CASE ("Decoding can be stopped, and tells how far it is", "[decode]")
{
    const TemporaryFolder folder;
    Bytes samples;
    samples.data.resize (4'000'000);
    const auto path = folder.write ("long.wav", waveFile (1, 16, 2, 44100, samples).data);

    std::vector<double> reports;
    REQUIRE (decode (path, [&] (double done) { reports.push_back (done); return true; }));
    CHECK (reports.size() > 4);
    CHECK (std::is_sorted (reports.begin(), reports.end()));
    CHECK (reports.back() > 0.8);
    CHECK (reports.back() <= 1);
    CHECK_FALSE (decode (path, [] (double) { return false; }));
}
