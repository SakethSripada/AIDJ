#pragma once

#include "analysis/Analyzer.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <string>
#include <vector>

namespace spritz::analysis
{
inline constexpr int sweepFrames = 30000;

/** Sweeps up on the left and down on the right, so that any shift in time and any swapped channel shows.
    make_data.py makes the files in data/ from the same. */
inline double sweep (double seconds, int channel)
{
    const double start = channel == 0 ? 200 : 5000, speed = channel == 0 ? 6000 : -4000;
    return 0.4 * std::sin (2 * std::numbers::pi * (start + speed * seconds) * seconds);
}

inline Audio sweepAt (double sampleRate, int frames)
{
    Audio audio;
    audio.sampleRate = sampleRate;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < frames; ++i) audio.channels[(std::size_t) c].push_back ((float) sweep (i / sampleRate, c));
    return audio;
}

/** How much of the sound isn't the sweep if that started `lag` frames later, in dB below the sweep. */
inline double errorAt (const Audio& audio, int channel, int lag, int sweepChannel = -1, double gain = 1)
{
    double error = 0, sum = 0;

    for (int i = 4000; i < std::min (20000, (int) audio.frames() - 1000); ++i)
    {
        const double wanted = gain * sweep ((i - lag) / audio.sampleRate, sweepChannel < 0 ? channel : sweepChannel);
        const double difference = audio.channels[(std::size_t) channel][(std::size_t) i] - wanted;
        error += difference * difference;
        sum += wanted * wanted;
    }

    return 10 * std::log10 (error / sum + 1e-20);
}

/** By how many frames the sound comes too late, or a number out of range if it isn't there at all. */
inline int lagOf (const Audio& audio)
{
    double best = -3;
    int found = 99999;

    for (int lag = -3000; lag <= 3000; ++lag)
        if (const auto error = errorAt (audio, 0, lag); error < best)
        {
            best = error;
            found = lag;
        }

    return found;
}

/** A folder that is gone afterwards. Its name has an accent and a space, as those of music often do. */
class TemporaryFolder
{
public:
    TemporaryFolder()
    {
        static int count = 0;
        path = std::filesystem::temp_directory_path() / std::filesystem::path (u8"spritz t\u00e9st " + toText (std::to_string (std::chrono::system_clock::now().time_since_epoch().count()) + "-" + std::to_string (count++)));
        std::filesystem::create_directories (path);
    }

    ~TemporaryFolder()
    {
        std::error_code ignored;
        std::filesystem::remove_all (path, ignored);
    }

    TemporaryFolder (const TemporaryFolder&) = delete;
    TemporaryFolder& operator= (const TemporaryFolder&) = delete;

    std::string file (const std::string& name) const
    {
        const auto text = (path / std::filesystem::path (toText (name))).u8string();
        return { text.begin(), text.end() };
    }

    std::string write (const std::string& name, const std::vector<unsigned char>& bytes) const
    {
        std::ofstream (path / std::filesystem::path (toText (name)), std::ios::binary).write (reinterpret_cast<const char*> (bytes.data()), (std::streamsize) bytes.size());
        return file (name);
    }

    std::filesystem::path path;

private:
    static std::u8string toText (const std::string& utf8)   { return { utf8.begin(), utf8.end() }; }
};

inline std::string dataFile (const std::string& name)       { return std::string (SPRITZ_TEST_DATA) + "/" + name; }

inline std::vector<unsigned char> bytesOf (const std::string& path)
{
    std::ifstream file (path, std::ios::binary);
    return { std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>() };
}

/** Builds the headers of files by hand. */
struct Bytes
{
    std::vector<unsigned char> data;

    Bytes& text (const std::string& t)                  { data.insert (data.end(), t.begin(), t.end()); return *this; }
    Bytes& little (std::uint64_t value, int bytes)      { for (int i = 0; i < bytes; ++i) data.push_back ((unsigned char) (value >> (8 * i))); return *this; }
    Bytes& big (std::uint64_t value, int bytes)         { for (int i = bytes; i-- > 0;) data.push_back ((unsigned char) (value >> (8 * i))); return *this; }
    Bytes& append (const Bytes& other)                  { data.insert (data.end(), other.data.begin(), other.data.end()); return *this; }
};

/** Samples are given as they are to be stored. Format 1 is whole numbers and 3 floating point. */
inline Bytes waveFile (int format, int bits, int channels, int rate, const Bytes& samples)
{
    Bytes wave;
    wave.text ("RIFF").little (36 + samples.data.size(), 4).text ("WAVEfmt ").little (16, 4).little ((std::uint64_t) format, 2).little ((std::uint64_t) channels, 2);
    wave.little ((std::uint64_t) rate, 4).little ((std::uint64_t) (rate * channels * bits / 8), 4).little ((std::uint64_t) (channels * bits / 8), 2).little ((std::uint64_t) bits, 2);
    return wave.text ("data").little (samples.data.size(), 4).append (samples);
}
}
