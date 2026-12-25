#include "Decoders.h"
#include <algorithm>

#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include <dr_wav.h>

namespace spritz::analysis
{
namespace
{
std::size_t readBytes (void* file, void* target, std::size_t bytes)
{
    return static_cast<InputFile*> (file)->read (target, bytes);
}

drwav_bool32 seekTo (void* file, int offset, drwav_seek_origin origin)
{
    auto& input = *static_cast<InputFile*> (file);
    const auto from = origin == DRWAV_SEEK_SET ? 0 : origin == DRWAV_SEEK_CUR ? input.position() : input.size();
    return input.seek (from + offset);
}

drwav_bool32 tellPosition (void* file, drwav_int64* position)
{
    *position = static_cast<InputFile*> (file)->position();
    return DRWAV_TRUE;
}
}

bool decodeWave (InputFile& file, Sink& sink)
{
    drwav wave;

    // MP3 can be wrapped as WAV, too.
    if (! drwav_init (&wave, readBytes, seekTo, tellPosition, &file, nullptr))
        return file.seek (0) && decodeMp3 (file, sink);

    const bool canStart = sink.start (wave.sampleRate, wave.channels, ChannelOrder::wave,
                                      (std::int64_t) std::min<std::uint64_t> (wave.totalPCMFrameCount, (std::uint64_t) file.size()));

    if (canStart)
    {
        constexpr std::size_t framesAtOnce = 8192;
        std::vector<float> samples (framesAtOnce * wave.channels);
        while (const auto count = drwav_read_pcm_frames_f32 (&wave, framesAtOnce, samples.data()))
            if (! sink.add (samples.data(), (std::size_t) count)) break;
    }

    drwav_uninit (&wave);
    return canStart;
}
}
