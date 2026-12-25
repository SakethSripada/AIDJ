#include "Decoders.h"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <opusfile.h>
#include <utility>

#define OV_EXCLUDE_STATIC_CALLBACKS
#include <vorbis/vorbisfile.h>

namespace spritz::analysis
{
namespace
{
int seekTo (InputFile& file, std::int64_t offset, int origin)
{
    const auto from = origin == SEEK_SET ? 0 : origin == SEEK_CUR ? file.position() : file.size();
    return file.seek (from + offset) ? 0 : -1;
}

InputFile& fileFrom (void* source)      { return *static_cast<InputFile*> (source); }
}

bool decodeVorbis (InputFile& file, Sink& sink)
{
    const ov_callbacks callbacks {
        [] (void* target, std::size_t size, std::size_t count, void* source) { return fileFrom (source).read (target, size * count) / std::max<std::size_t> (1, size); },
        [] (void* source, ogg_int64_t offset, int origin) { return seekTo (fileFrom (source), offset, origin); },
        nullptr,
        [] (void* source) { return (long) fileFrom (source).position(); } };

    OggVorbis_File vorbis {};
    if (ov_open_callbacks (&file, &vorbis, nullptr, 0, callbacks) != 0) return false;
    const std::unique_ptr<OggVorbis_File, int (*) (OggVorbis_File*)> closer (&vorbis, ov_clear);

    std::vector<float> samples;
    int part = -1;                              // several recordings can be chained in one file
    bool canStart = false;

    for (;;)
    {
        float** channels = nullptr;
        int current = 0;
        const auto count = ov_read_float (&vorbis, &channels, 4096, &current);
        if (count == OV_HOLE) continue;         // damaged data was skipped
        if (count <= 0) break;

        const auto* info = ov_info (&vorbis, current);
        if (info == nullptr) break;

        if (std::exchange (part, current) != current)
        {
            canStart = sink.start ((double) info->rate, info->channels, ChannelOrder::vorbis, ov_pcm_total (&vorbis, -1));
            if (! canStart) break;
        }

        const auto numChannels = (std::size_t) info->channels;
        samples.resize ((std::size_t) count * numChannels);
        for (std::size_t c = 0; c < numChannels; ++c)
            for (std::size_t i = 0; i < (std::size_t) count; ++i) samples[i * numChannels + c] = channels[c][i];

        if (! sink.add (samples.data(), (std::size_t) count)) break;
    }

    return canStart || sink.frames() > 0;
}

bool decodeOpus (InputFile& file, Sink& sink)
{
    const OpusFileCallbacks callbacks {
        [] (void* source, unsigned char* target, int bytes) { return (int) fileFrom (source).read (target, (std::size_t) bytes); },
        [] (void* source, opus_int64 offset, int origin) { return seekTo (fileFrom (source), offset, origin); },
        [] (void* source) -> opus_int64 { return fileFrom (source).position(); },
        nullptr };

    const std::unique_ptr<OggOpusFile, void (*) (OggOpusFile*)> opus (op_open_callbacks (&file, &callbacks, nullptr, 0, nullptr), op_free);
    if (opus == nullptr || ! sink.start (48000, 2, ChannelOrder::wave, op_pcm_total (opus.get(), -1))) return false;

    std::vector<float> samples (2 * 5760);      // the longest packet there can be

    for (;;)
    {
        const int count = op_read_float_stereo (opus.get(), samples.data(), (int) samples.size());
        if (count == OP_HOLE) continue;
        if (count <= 0 || ! sink.add (samples.data(), (std::size_t) count)) break;
    }

    return true;
}
}
