#include "FlacWriter.h"
#include <FLAC/stream_encoder.h>
#include <algorithm>
#include <fstream>
#include <memory>
#include <vector>

namespace spritz::analysis
{
namespace
{
std::ofstream& fileFrom (void* file)        { return *static_cast<std::ofstream*> (file); }

FLAC__StreamEncoderWriteStatus writeBytes (const FLAC__StreamEncoder*, const FLAC__byte* bytes, std::size_t count, std::uint32_t, std::uint32_t, void* file)
{
    fileFrom (file).write (reinterpret_cast<const char*> (bytes), (std::streamsize) count);
    return fileFrom (file) ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

/** The encoder goes back at the end to put the length into the header. */
FLAC__StreamEncoderSeekStatus seekTo (const FLAC__StreamEncoder*, FLAC__uint64 position, void* file)
{
    return fileFrom (file).seekp ((std::streamoff) position) ? FLAC__STREAM_ENCODER_SEEK_STATUS_OK : FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
}

FLAC__StreamEncoderTellStatus tellPosition (const FLAC__StreamEncoder*, FLAC__uint64* position, void* file)
{
    *position = (FLAC__uint64) fileFrom (file).tellp();
    return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
}
}

Status writeFlac (const std::filesystem::path& path, std::span<const std::int16_t> left, std::span<const std::int16_t> right, unsigned sampleRate)
{
    const Error failed { "The disk is full or can't be written to, so the stems weren't stored." };
    std::ofstream file (path, std::ios::binary);
    const std::unique_ptr<FLAC__StreamEncoder, void (*) (FLAC__StreamEncoder*)> encoder (FLAC__stream_encoder_new(), FLAC__stream_encoder_delete);
    if (! file || encoder == nullptr || left.size() != right.size()) return failed;

    // Higher levels take several times as long for one or two percent.
    FLAC__stream_encoder_set_compression_level (encoder.get(), 3);
    FLAC__stream_encoder_set_channels (encoder.get(), 2);
    FLAC__stream_encoder_set_bits_per_sample (encoder.get(), 16);
    FLAC__stream_encoder_set_sample_rate (encoder.get(), sampleRate);
    FLAC__stream_encoder_set_total_samples_estimate (encoder.get(), left.size());
    if (FLAC__stream_encoder_init_stream (encoder.get(), writeBytes, seekTo, tellPosition, nullptr, &file) != FLAC__STREAM_ENCODER_INIT_STATUS_OK) return failed;

    constexpr std::size_t framesAtOnce = 4096;
    std::vector<FLAC__int32> samples (2 * framesAtOnce);
    bool isFine = true;

    for (std::size_t start = 0; start < left.size() && isFine; start += framesAtOnce)
    {
        const auto count = std::min (framesAtOnce, left.size() - start);

        for (std::size_t i = 0; i < count; ++i)
        {
            samples[2 * i] = left[start + i];
            samples[2 * i + 1] = right[start + i];
        }

        isFine = FLAC__stream_encoder_process_interleaved (encoder.get(), samples.data(), (std::uint32_t) count) != 0;
    }

    isFine = FLAC__stream_encoder_finish (encoder.get()) != 0 && isFine;
    file.close();
    if (! isFine || ! file) return failed;
    return Ok {};
}
}
