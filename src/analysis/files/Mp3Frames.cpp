#include "Mp3Frames.h"
#include <algorithm>
#include <string_view>

namespace spritz::analysis
{
namespace
{
using Bytes = std::span<const unsigned char>;

bool hasText (Bytes bytes, std::size_t at, std::string_view text)
{
    return at <= bytes.size() && bytes.size() - at >= text.size()
        && std::equal (text.begin(), text.end(), bytes.begin() + (std::ptrdiff_t) at, [] (char a, unsigned char b) { return (unsigned char) a == b; });
}

std::uint32_t bigEndian (Bytes bytes, std::size_t at)
{
    return (std::uint32_t) bytes[at] << 24 | (std::uint32_t) bytes[at + 1] << 16 | (std::uint32_t) bytes[at + 2] << 8 | bytes[at + 3];
}

/** How many bytes at the end belong to a tag there. */
std::size_t tagAtEnd (Bytes bytes)
{
    const auto size = bytes.size();
    if (size >= 128 && hasText (bytes, size - 128, "TAG")) return size >= 355 && hasText (bytes, size - 355, "TAG+") ? 355 : 128;

    if (size >= 32 && hasText (bytes, size - 32, "APETAGEX"))
    {
        const auto length = (std::size_t) bytes[size - 20] | (std::size_t) bytes[size - 19] << 8 | (std::size_t) bytes[size - 18] << 16 | (std::size_t) bytes[size - 17] << 24;
        const bool hasHeader = (bytes[size - 9] & 0x80) != 0;
        return length <= size ? std::min (size, length + (hasHeader ? 32 : 0)) : 32;
    }

    if (size >= 15 && hasText (bytes, size - 9, "LYRICS200"))
    {
        std::size_t length = 0;
        for (std::size_t i = size - 15; i < size - 9; ++i)
            length = length * 10 + (std::size_t) std::clamp (bytes[i] - '0', 0, 9);
        return std::min (size, length + 15);
    }

    if (size >= 10 && hasText (bytes, size - 10, "3DI"))        // ID3v2 at the end
    {
        const auto* b = bytes.data() + size - 10;
        return std::min (size, (std::size_t) ((b[6] & 127) << 21 | (b[7] & 127) << 14 | (b[8] & 127) << 7 | (b[9] & 127)) + 20);
    }

    return 0;
}
}

std::optional<Mp3Header> Mp3Header::at (Bytes b)
{
    if (b.size() < 4 || b[0] != 0xff || (b[1] & 0xe0) != 0xe0) return {};

    const int version = b[1] >> 3 & 3, layerCode = b[1] >> 1 & 3, rateCode = b[2] >> 4, frequency = b[2] >> 2 & 3;
    if (version == 1 || layerCode == 0 || rateCode == 0 || rateCode == 15 || frequency == 3) return {};

    static constexpr int kilobits[2][3][15] = {
        { { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 },
          { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },
          { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 } },
        { { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 },
          { 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },
          { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 } } };
    static constexpr int rates[3] = { 44100, 48000, 32000 };
    const bool isFirstVersion = version == 3;

    Mp3Header h;
    h.layer = 4 - layerCode;
    h.channels = b[3] >> 6 == 3 ? 1 : 2;
    h.sampleRate = rates[frequency] >> (isFirstVersion ? 0 : version == 2 ? 1 : 2);
    h.samples = h.layer == 1 ? 384 : h.layer == 3 && ! isFirstVersion ? 576 : 1152;
    h.hasChecksum = (b[1] & 1) == 0;
    h.kind = (std::uint32_t) ((b[1] & 0xfe) << 8 | (b[2] & 0x0c));

    const int slot = h.layer == 1 ? 4 : 1;
    const int rate = kilobits[isFirstVersion ? 1 : 0][h.layer - 1][rateCode];
    h.bytes = (h.samples / 8 * rate * 1000 / h.sampleRate / slot + (b[2] >> 1 & 1)) * slot;
    return h;
}

std::optional<Mp3Info> Mp3Info::in (Bytes frame, const Mp3Header& header)
{
    if (header.layer != 3) return {};

    // It is where the sound would start, after what the decoder needs to know about it.
    const bool isFirstVersion = header.samples == 1152;
    const std::size_t sideInfo = isFirstVersion ? (header.channels == 1 ? 17 : 32) : (header.channels == 1 ? 9 : 17);
    auto at = 4 + sideInfo;
    if (header.hasChecksum && ! hasText (frame, at, "Xing") && ! hasText (frame, at, "Info")) at += 2;

    Mp3Info info;

    if (hasText (frame, 36, "VBRI") && frame.size() >= 54)      // Fraunhofer's
    {
        info.frames = bigEndian (frame, 50);
        return info;
    }

    if (! hasText (frame, at, "Xing") && ! hasText (frame, at, "Info")) return {};
    if (frame.size() < at + 8) return info;

    const auto fields = bigEndian (frame, at + 4);
    at += 8;
    if ((fields & 1) != 0 && frame.size() >= at + 4) info.frames = bigEndian (frame, at);
    at += ((fields & 1) != 0 ? 4 : 0) + ((fields & 2) != 0 ? 4 : 0) + ((fields & 4) != 0 ? 100 : 0) + ((fields & 8) != 0 ? 4 : 0);

    // Then the name of the encoder, if it is one that adds more, which all do since LAME did.
    if (frame.size() < at + 24 || frame[at] == 0) return info;

    // 528 samples and one more are the delay of any decoder, which the encoder doesn't count.
    constexpr int decoderDelay = 529;
    const int delay = frame[at + 21] << 4 | frame[at + 22] >> 4, padding = (frame[at + 22] & 15) << 8 | frame[at + 23];
    if (delay == 0 && padding == 0) return info;
    info.delay = delay + decoderDelay;
    info.padding = std::max (0, padding - decoderDelay);
    return info;
}

Bytes withoutTags (Bytes file)
{
    while (hasText (file, 0, "ID3") && file.size() >= 10)
    {
        const auto length = 10 + (std::size_t) ((file[6] & 127) << 21 | (file[7] & 127) << 14 | (file[8] & 127) << 7 | (file[9] & 127)) + ((file[5] & 0x10) != 0 ? 10 : 0);
        if (length >= file.size()) break;               // a damaged tag. The search for the first frame finds the way
        file = file.subspan (length);
    }

    while (const auto length = tagAtEnd (file)) file = file.first (file.size() - length);
    return file;
}
}
