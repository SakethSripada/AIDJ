#include "SoundFileWriter.h"
#include "dsp/core/Numbers.h"
#include <FLAC/stream_encoder.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace spritz::session
{
namespace
{
namespace fs = std::filesystem;

constexpr float fullScale = 8388607.0f;

std::int32_t to24Bits (float x)     { return (std::int32_t) std::lrint (std::clamp (x, -1.0f, 1.0f) * fullScale); }
Error diskError()                   { return { "the file can't be written; is the disk full?" }; }

class WavWriter final : public SoundFileWriter
{
public:
    WavWriter (std::fstream f, double sampleRate) : file (std::move (f)), rate ((std::uint32_t) std::lround (sampleRate)) {}
    ~WavWriter() override                               { (void) finish(); }

    Status begin()                                      { writeHeader(); return state(); }

    Status write (const float* left, const float* right, int frames) override
    {
        bytes.resize ((std::size_t) frames * frameBytes);
        auto* b = bytes.data();

        for (int i = 0; i < frames; ++i)
            for (const float x : { left[i], right[i] })
            {
                const auto v = to24Bits (x);
                *b++ = (char) (v & 0xff);
                *b++ = (char) ((v >> 8) & 0xff);
                *b++ = (char) ((v >> 16) & 0xff);
            }

        file.write (bytes.data(), (std::streamsize) bytes.size());
        dataBytes += bytes.size();
        return state();
    }

    Status secure() override
    {
        const auto end = file.tellp();
        file.seekp (0);
        writeHeader();
        file.seekp (end);
        file.flush();
        return state();
    }

    Status finish() override
    {
        if (! file.is_open()) return Ok {};
        const auto status = secure();
        file.close();
        return status;
    }

private:
    static constexpr std::size_t frameBytes = 6;

    Status state() const                                { return file ? Status (Ok {}) : Status (diskError()); }

    void number (std::uint64_t value, int size)         { for (int i = 0; i < size; ++i) file.put ((char) (value >> (8 * i) & 0xff)); }

    void writeHeader()
    {
        // Room for the 64-bit sizes is kept from the start, so that a long recording can become RF64.
        constexpr std::uint64_t headerBytes = 12 + 36 + 24 + 8;
        const std::uint64_t riffBytes = headerBytes - 8 + dataBytes;
        const bool isLong = riffBytes > 0xfffffff0u;
        const auto size32 = [isLong] (std::uint64_t n) { return isLong ? 0xffffffffu : n; };

        file.write (isLong ? "RF64" : "RIFF", 4);
        number (size32 (riffBytes), 4);
        file.write ("WAVE", 4);

        file.write (isLong ? "ds64" : "JUNK", 4);
        number (28, 4);
        number (isLong ? riffBytes : 0, 8);
        number (isLong ? dataBytes : 0, 8);
        number (isLong ? dataBytes / frameBytes : 0, 8);
        number (0, 4);

        file.write ("fmt ", 4);
        number (16, 4);
        number (1, 2);
        number (2, 2);
        number (rate, 4);
        number (rate * frameBytes, 4);
        number (frameBytes, 2);
        number (24, 2);

        file.write ("data", 4);
        number (size32 (dataBytes), 4);
    }

    std::fstream file;
    std::uint32_t rate;
    std::uint64_t dataBytes = 0;
    std::vector<char> bytes;
};

class FlacWriter final : public SoundFileWriter
{
public:
    FlacWriter (std::fstream f, double sampleRate) : file (std::move (f)), encoder (FLAC__stream_encoder_new())
    {
        if (encoder == nullptr) return;
        FLAC__stream_encoder_set_channels (encoder, 2);
        FLAC__stream_encoder_set_bits_per_sample (encoder, 24);
        FLAC__stream_encoder_set_sample_rate (encoder, (std::uint32_t) std::lround (sampleRate));
        FLAC__stream_encoder_set_compression_level (encoder, 5);
    }

    ~FlacWriter() override
    {
        (void) finish();
        if (encoder != nullptr) FLAC__stream_encoder_delete (encoder);
    }

    Status begin()
    {
        if (encoder == nullptr) return Error { "there isn't enough memory to write FLAC" };
        isOpen = FLAC__stream_encoder_init_stream (encoder, writeBytes, seek, tell, nullptr, this) == FLAC__STREAM_ENCODER_INIT_STATUS_OK;
        if (! isOpen) return Error { "FLAC can't be written at this sample rate" };
        return Ok {};
    }

    Status write (const float* left, const float* right, int frames) override
    {
        samples.resize ((std::size_t) frames * 2);
        for (int i = 0; i < frames; ++i)
        {
            samples[(std::size_t) i * 2] = to24Bits (left[i]);
            samples[(std::size_t) i * 2 + 1] = to24Bits (right[i]);
        }

        if (! isOpen || ! FLAC__stream_encoder_process_interleaved (encoder, samples.data(), (std::uint32_t) frames)) return diskError();
        return Ok {};
    }

    /** Players read FLAC frame by frame and don't need the length in its header. */
    Status secure() override                            { file.flush(); return file ? Status (Ok {}) : Status (diskError()); }

    Status finish() override
    {
        if (! isOpen) return Ok {};
        isOpen = false;
        const bool worked = FLAC__stream_encoder_finish (encoder) != 0 && (bool) file.flush();
        file.close();
        return worked ? Status (Ok {}) : Status (diskError());
    }

private:
    static FLAC__StreamEncoderWriteStatus writeBytes (const FLAC__StreamEncoder*, const FLAC__byte* data, std::size_t size, std::uint32_t, std::uint32_t, void* self)
    {
        auto& f = static_cast<FlacWriter*> (self)->file;
        return f.write (reinterpret_cast<const char*> (data), (std::streamsize) size) ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    }

    static FLAC__StreamEncoderSeekStatus seek (const FLAC__StreamEncoder*, FLAC__uint64 offset, void* self)
    {
        return static_cast<FlacWriter*> (self)->file.seekp ((std::streamoff) offset) ? FLAC__STREAM_ENCODER_SEEK_STATUS_OK : FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
    }

    static FLAC__StreamEncoderTellStatus tell (const FLAC__StreamEncoder*, FLAC__uint64* offset, void* self)
    {
        const auto place = static_cast<FlacWriter*> (self)->file.tellp();
        *offset = (FLAC__uint64) place;
        return place < 0 ? FLAC__STREAM_ENCODER_TELL_STATUS_ERROR : FLAC__STREAM_ENCODER_TELL_STATUS_OK;
    }

    std::fstream file;
    FLAC__StreamEncoder* encoder;
    bool isOpen = false;
    std::vector<FLAC__int32> samples;
};

template <class Writer>
Result<std::unique_ptr<SoundFileWriter>> begin (std::fstream file, double sampleRate)
{
    auto writer = std::make_unique<Writer> (std::move (file), sampleRate);
    if (const auto s = writer->begin(); ! s) return s.error();
    return std::unique_ptr<SoundFileWriter> (std::move (writer));
}
}

Result<std::unique_ptr<SoundFileWriter>> SoundFileWriter::create (const std::string& name, double sampleRate)
{
    const fs::path path (std::u8string (name.begin(), name.end()));
    const auto ending = path.extension().u8string();
    const auto kind = dsp::lowerCase (std::string (ending.begin(), ending.end()));
    if (kind != ".wav" && kind != ".flac") return Error { "the name of a sound file has to end in .wav or .flac" };

    std::error_code problem;
    if (fs::exists (path, problem)) return Error { name + " exists already; choose another name" };
    if (path.has_parent_path() && ! fs::is_directory (path.parent_path(), problem)) return Error { "there is no folder for " + name };

    std::fstream file (path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (! file) return Error { name + " can't be written" };
    return kind == ".wav" ? begin<WavWriter> (std::move (file), sampleRate) : begin<FlacWriter> (std::move (file), sampleRate);
}
}
