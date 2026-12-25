#if ! defined (__APPLE__) && ! defined (_WIN32)
#include "Decoders.h"

#if SPRITZ_WITH_FFMPEG
#include <cstdio>
#include <memory>
#include <string_view>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

namespace spritz::analysis
{
namespace
{
template <auto release>
struct Releaser
{
    template <class T> void operator() (T* thing) const     { release (&thing); }
};

void releaseInput (AVIOContext** input)
{
    av_freep (&(*input)->buffer);
    avio_context_free (input);
}

int readBytes (void* file, std::uint8_t* target, int bytes)
{
    const auto count = static_cast<InputFile*> (file)->read (target, (std::size_t) bytes);
    return count > 0 ? (int) count : AVERROR_EOF;
}

std::int64_t seekTo (void* file, std::int64_t offset, int origin)
{
    auto& input = *static_cast<InputFile*> (file);
    if (origin == AVSEEK_SIZE) return input.size();
    const auto from = origin == SEEK_SET ? 0 : origin == SEEK_CUR ? input.position() : input.size();
    return input.seek (from + offset) ? input.position() : -1;
}

/** Only these, because FFmpeg knows formats that open further files. */
const AVInputFormat* formatOf (InputFile& file)
{
    char bytes[8] {};
    file.seek (0);
    const std::string_view head (bytes, file.read (bytes, sizeof bytes));
    file.seek (0);
    return av_find_input_format (head.starts_with ("caff") ? "caf" : head.substr (4).empty() || (unsigned char) head[0] == 0xff || head.starts_with ("ID3") ? "aac" : "mov");
}

float sampleAt (const AVFrame& frame, int channel, int index)
{
    const auto format = (AVSampleFormat) frame.format;
    const bool isPlanar = av_sample_fmt_is_planar (format) != 0;
    const auto* data = frame.extended_data[isPlanar ? channel : 0];
    const auto at = isPlanar ? index : index * frame.ch_layout.nb_channels + channel;

    switch (av_get_packed_sample_fmt (format))
    {
        case AV_SAMPLE_FMT_FLT:     return reinterpret_cast<const float*> (data)[at];
        case AV_SAMPLE_FMT_DBL:     return (float) reinterpret_cast<const double*> (data)[at];
        case AV_SAMPLE_FMT_S16:     return (float) reinterpret_cast<const std::int16_t*> (data)[at] * (1.0f / 32768.0f);
        case AV_SAMPLE_FMT_S32:     return (float) reinterpret_cast<const std::int32_t*> (data)[at] * (1.0f / 2147483648.0f);
        case AV_SAMPLE_FMT_U8:      return (float) (data[at] - 128) * (1.0f / 128.0f);
        default:                    return 0;
    }
}

class SystemDecoder
{
public:
    explicit SystemDecoder (Sink& s) : sink (s) {}

    bool run (InputFile& file)
    {
        constexpr int bufferSize = 1 << 16;
        input.reset (avio_alloc_context (static_cast<unsigned char*> (av_malloc (bufferSize)), bufferSize, 0, &file, readBytes, nullptr, seekTo));
        auto* opened = avformat_alloc_context();
        opened->pb = input.get();
        if (avformat_open_input (&opened, nullptr, formatOf (file), nullptr) < 0) return false;     // frees it, too
        format.reset (opened);
        if (avformat_find_stream_info (format.get(), nullptr) < 0) return false;

        const AVCodec* codec = nullptr;
        const int track = av_find_best_stream (format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (track < 0 || codec == nullptr) return false;

        const auto* stream = format->streams[track];
        context.reset (avcodec_alloc_context3 (codec));
        if (avcodec_parameters_to_context (context.get(), stream->codecpar) < 0) return false;
        context->pkt_timebase = stream->time_base;
        if (avcodec_open2 (context.get(), codec, nullptr) < 0) return false;

        if (format->duration > 0) seconds = (double) format->duration / AV_TIME_BASE;

        const std::unique_ptr<AVPacket, Releaser<av_packet_free>> packet (av_packet_alloc());
        const std::unique_ptr<AVFrame, Releaser<av_frame_free>> frame (av_frame_alloc());

        while (av_read_frame (format.get(), packet.get()) >= 0)
        {
            const bool isOurs = packet->stream_index == track;
            if (isOurs) avcodec_send_packet (context.get(), packet.get());      // of a damaged one, nothing comes back
            av_packet_unref (packet.get());
            if (isOurs && ! receive (*frame)) return isStarted;
        }

        avcodec_send_packet (context.get(), nullptr);
        receive (*frame);
        return isStarted;
    }

private:
    bool receive (AVFrame& frame)
    {
        while (avcodec_receive_frame (context.get(), &frame) >= 0)
        {
            const int channels = frame.ch_layout.nb_channels;

            if (! isStarted || channels != numChannels)
            {
                numChannels = channels;
                isStarted = sink.start (frame.sample_rate, channels, ChannelOrder::wave, (std::int64_t) (seconds * frame.sample_rate));
                if (! isStarted) return false;
            }

            samples.resize ((std::size_t) (frame.nb_samples * channels));
            for (int i = 0; i < frame.nb_samples; ++i)
                for (int c = 0; c < channels; ++c) samples[(std::size_t) (i * channels + c)] = sampleAt (frame, c, i);

            if (! sink.add (samples.data(), (std::size_t) frame.nb_samples)) return false;
        }

        return true;
    }

    Sink& sink;
    std::unique_ptr<AVIOContext, Releaser<releaseInput>> input;
    std::unique_ptr<AVFormatContext, Releaser<avformat_close_input>> format;
    std::unique_ptr<AVCodecContext, Releaser<avcodec_free_context>> context;
    std::vector<float> samples;
    double seconds = 0;
    int numChannels = 0;
    bool isStarted = false;
};
}

bool systemCanDecode()      { return true; }

bool decodeWithSystem (InputFile& file, const std::string&, Sink& sink)
{
    av_log_set_level (AV_LOG_QUIET);
    return SystemDecoder (sink).run (file);
}
}

#else

namespace spritz::analysis
{
bool systemCanDecode()                                                  { return false; }
bool decodeWithSystem (InputFile&, const std::string&, Sink&)           { return false; }
}

#endif
#endif
