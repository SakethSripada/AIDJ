#include "Decoders.h"
#include "Mp3Frames.h"
#include <algorithm>
#include <cstdlib>
#include <memory>

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_FLOAT_OUTPUT
#define DR_MP3_NO_STDIO
#include <dr_mp3.h>

/** dr_mp3 turns frames into sound. Finding them is done here, because it decides at which sample a track starts:
    cues and grids are worth nothing if that isn't the same always and everywhere. */
namespace spritz::analysis
{
namespace
{
using Bytes = std::span<const unsigned char>;

/** Whether what looks like a frame is one, which the frames after it show. */
bool isFollowed (Bytes bytes, std::size_t at, int times)
{
    const auto first = Mp3Header::at (bytes.subspan (at));

    for (auto h = first; times > 0; --times)
    {
        at += (std::size_t) h->bytes;
        if (at >= bytes.size()) return at == bytes.size();
        h = Mp3Header::at (bytes.subspan (at));
        if (! h || h->kind != first->kind) return false;
    }

    return true;
}

/** The position of the next frame, or the end. */
std::size_t findFrame (Bytes bytes, std::size_t at, const Mp3Header* like)
{
    for (; at + 4 <= bytes.size(); ++at)
    {
        if (bytes[at] != 0xff) continue;
        const auto h = Mp3Header::at (bytes.subspan (at));
        if (h && (like == nullptr || h->kind == like->kind) && isFollowed (bytes, at, like == nullptr ? 4 : 2)) return at;
    }

    return bytes.size();
}

class Mp3Decoder
{
public:
    Mp3Decoder (Bytes b, Sink& s) : bytes (b), sink (s)     { drmp3dec_init (decoder.get()); }

    bool run()
    {
        at = findFrame (bytes, 0, nullptr);
        if (at == bytes.size()) return false;

        first = *Mp3Header::at (bytes.subspan (at));
        const auto frameBytes = (std::size_t) first.bytes;
        const auto info = Mp3Info::in (bytes.subspan (at, std::min (frameBytes, bytes.size() - at)), first);
        const auto facts = info.value_or (Mp3Info {});
        if (info) at += frameBytes;
        delay = (std::size_t) facts.delay;

        const auto guess = facts.frames > 0 ? facts.frames : (std::int64_t) ((bytes.size() - std::min (at, bytes.size())) / frameBytes);
        if (! sink.start (first.sampleRate, 2, ChannelOrder::wave, guess * first.samples)) return false;

        while (at < bytes.size() && next()) {}

        // The padding is only there if the file still ends where the encoder ended it. Some count the first
        // frame, too.
        if (facts.frames > 0 && std::abs (facts.frames - frames) <= 1)
            sink.cutTo ((std::size_t) std::max<std::int64_t> (0, std::min (facts.frames, frames) * first.samples - facts.delay - facts.padding));

        return true;
    }

private:
    /** Decodes the frame at the position and moves on. Returns false when it is time to stop. */
    bool next()
    {
        const auto h = Mp3Header::at (bytes.subspan (at));

        if (! h || h->kind != first.kind)
        {
            skipTo (findFrame (bytes, at + 1, &first));
            return true;
        }

        const auto length = (std::size_t) h->bytes;
        if (length > bytes.size() - at) return false;                   // cut off

        if (! isFollowed (bytes, at, 1))
        {
            // With more music further on, there is a hole in this frame, which would be heard as noise.
            if (const auto following = findFrame (bytes, at + 1, &first); following < bytes.size() && following != at + length)
            {
                skipTo (following);
                return finish (*h, 0);
            }
        }

        drmp3dec_frame_info info {};
        const auto count = drmp3dec_decode_frame (decoder.get(), bytes.data() + at, h->bytes, samples.data(), &info);
        at += length;

        if (count > 0 && info.channels == 1)
            for (auto i = (std::size_t) count; i-- > 0;) samples[2 * i] = samples[2 * i + 1] = samples[i];

        return finish (*h, count);
    }

    /** What comes after a gap can't lean on what was before it. */
    void skipTo (std::size_t position)
    {
        at = position;
        drmp3dec_init (decoder.get());
    }

    /** A frame that couldn't be decoded, because it needs the one before a cut, still takes its time. */
    bool finish (const Mp3Header& h, int count)
    {
        if (count == 0) samples.fill (0.0f);
        ++frames;
        const auto length = (std::size_t) h.samples, skipped = std::min (delay, length);
        delay -= skipped;
        return sink.add (samples.data() + 2 * skipped, length - skipped);
    }

    Bytes bytes;
    Sink& sink;
    std::unique_ptr<drmp3dec> decoder = std::make_unique<drmp3dec>();
    std::array<float, DRMP3_MAX_SAMPLES_PER_FRAME> samples {};
    Mp3Header first;
    std::size_t at = 0, delay = 0;
    std::int64_t frames = 0;
};
}

bool decodeMp3 (InputFile& file, Sink& sink)
{
    const auto bytes = file.readAll();
    return Mp3Decoder (withoutTags (bytes), sink).run();
}
}
