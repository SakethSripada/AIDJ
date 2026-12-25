#include "Decoders.h"
#include "base/Text.h"
#include <algorithm>
#include <new>
#include <string_view>

namespace spritz::analysis
{
namespace
{
using Decoder = bool (*) (InputFile&, Sink&);

/** The length of the ID3 tag at `position`. Some programs put one in front of any kind of file. */
std::int64_t tagLength (InputFile& file, std::int64_t position)
{
    unsigned char head[10] {};
    if (! file.seek (position) || file.read (head, sizeof head) != sizeof head) return 0;
    if (head[0] != 'I' || head[1] != 'D' || head[2] != '3' || head[3] == 0xff) return 0;
    const bool hasFooter = (head[5] & 0x10) != 0;
    return 10 + ((head[6] & 127) << 21 | (head[7] & 127) << 14 | (head[8] & 127) << 7 | (head[9] & 127)) + (hasFooter ? 10 : 0);
}

/** Goes by the content, because names are wrong more often than one would think. */
Decoder decoderFor (InputFile& file, bool& isForSystem)
{
    const auto start = tagLength (file, 0);
    char bytes[64] {};
    if (! file.seek (start)) return nullptr;
    const std::string_view head (bytes, file.read (bytes, sizeof bytes));
    const auto has = [head] (std::string_view text, std::size_t at = 0) { return head.substr (std::min (at, head.size()), text.size()) == text; };

    if (has ("RIFF") || has ("RIFX") || has ("RF64") || has ("riff") || has ("FORM"))     return decodeWave;
    if (has ("fLaC"))                                                                     return decodeFlac;
    if (has ("OggS"))           return has ("OpusHead", 28) ? decodeOpus : decodeVorbis;

    // AAC without a container starts like MP3, but for two bits that are the layer there and 0 here.
    const bool isPlainAac = head.size() > 1 && (unsigned char) head[0] == 0xff && ((unsigned char) head[1] & 0xf6) == 0xf0;
    isForSystem = isPlainAac || has ("ftyp", 4) || has ("moov", 4) || has ("mdat", 4) || has ("caff") || has ("ADIF");
    return isForSystem ? nullptr : decodeMp3;
}

Result<Audio> decodeOpened (InputFile& file, const std::string& path, const std::function<bool (double)>& keepGoing)
{
    Audio audio;
    Sink sink (audio, keepGoing);
    bool isForSystem = false;
    const auto decoder = decoderFor (file, isForSystem);
    file.seek (0);

    if (isForSystem && ! systemCanDecode())
        return Error { quoteText (path) + " is an AAC or Apple Lossless file. To play those on Linux, Spritz DJ has to be built with FFmpeg's libraries installed." };

    const bool isKnown = isForSystem ? decodeWithSystem (file, path, sink) : decoder != nullptr && decoder (file, sink);

    if (sink.wasCancelled())        return Error { "Decoding was stopped." };
    if (! isKnown)                  return Error { quoteText (path) + " isn't a sound file that Spritz DJ can read, or it is damaged or protected." };
    if (audio.frames() == 0)        return Error { quoteText (path) + " contains no sound." };

    for (auto& c : audio.channels)
        if (c.capacity() > c.size() + c.size() / 8) c.shrink_to_fit();
    return audio;
}
}

Result<Audio> decode (const std::string& path, const std::function<bool (double)>& keepGoing)
{
    try
    {
        InputFile file (path);
        if (! file.isOpen())        return Error { quoteText (path) + " can't be opened." };
        return decodeOpened (file, path, keepGoing);
    }
    catch (const std::bad_alloc&)
    {
        return Error { "There isn't enough memory for " + quoteText (path) + "." };
    }
}
}
