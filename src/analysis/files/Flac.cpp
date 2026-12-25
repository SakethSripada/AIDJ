#include "Decoders.h"
#include <FLAC/stream_decoder.h>
#include <algorithm>
#include <memory>

namespace spritz::analysis
{
namespace
{
struct FlacReader
{
    InputFile& file;
    Sink& sink;
    bool isStarted = false, isFinished = false;
    std::vector<float> samples;

    static FlacReader& from (void* reader)      { return *static_cast<FlacReader*> (reader); }

    static FLAC__StreamDecoderReadStatus read (const FLAC__StreamDecoder*, FLAC__byte* target, std::size_t* bytes, void* reader)
    {
        *bytes = from (reader).file.read (target, *bytes);
        return *bytes > 0 ? FLAC__STREAM_DECODER_READ_STATUS_CONTINUE : FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
    }

    static void describe (const FLAC__StreamDecoder*, const FLAC__StreamMetadata* facts, void* reader)
    {
        auto& self = from (reader);
        if (facts->type != FLAC__METADATA_TYPE_STREAMINFO || self.isStarted) return;
        const auto& info = facts->data.stream_info;
        self.isStarted = self.sink.start (info.sample_rate, (int) info.channels, ChannelOrder::wave, (std::int64_t) info.total_samples);
        self.isFinished = ! self.isStarted;
    }

    static FLAC__StreamDecoderWriteStatus write (const FLAC__StreamDecoder*, const FLAC__Frame* frame, const FLAC__int32* const* channels, void* reader)
    {
        auto& self = from (reader);
        const auto& header = frame->header;

        // A file that has lost its beginning, but frames say everything themselves.
        if (! self.isStarted) self.isStarted = self.sink.start (header.sample_rate, (int) header.channels, ChannelOrder::wave, 0);

        self.samples.resize ((std::size_t) header.blocksize * header.channels);
        const float scale = 1.0f / (float) (1u << (header.bits_per_sample - 1));

        for (unsigned c = 0; c < header.channels; ++c)
            for (unsigned i = 0; i < header.blocksize; ++i)
                self.samples[(std::size_t) i * header.channels + c] = (float) channels[c][i] * scale;

        self.isFinished = ! self.isStarted || ! self.sink.add (self.samples.data(), header.blocksize);
        return self.isFinished ? FLAC__STREAM_DECODER_WRITE_STATUS_ABORT : FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
    }

    /** The decoder looks for the next good frame by itself. */
    static void ignoreError (const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) {}
};
}

bool decodeFlac (InputFile& file, Sink& sink)
{
    const std::unique_ptr<FLAC__StreamDecoder, void (*) (FLAC__StreamDecoder*)> decoder (FLAC__stream_decoder_new(), FLAC__stream_decoder_delete);
    if (decoder == nullptr) return false;

    FlacReader reader { file, sink, false, false, {} };
    const auto status = FLAC__stream_decoder_init_stream (decoder.get(), FlacReader::read, nullptr, nullptr, nullptr, nullptr,
                                                          FlacReader::write, FlacReader::describe, FlacReader::ignoreError, &reader);
    if (status != FLAC__STREAM_DECODER_INIT_STATUS_OK) return false;

    FLAC__stream_decoder_process_until_end_of_stream (decoder.get());
    return reader.isStarted;
}
}
