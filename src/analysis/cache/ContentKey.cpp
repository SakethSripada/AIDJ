#include "ContentKey.h"
#include "analysis/files/InputFile.h"
#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>

#define XXH_INLINE_ALL
#include <xxhash.h>

namespace spritz::analysis
{
namespace
{
/** Bigger parts are read in pieces, evenly spread. Two versions of a song that differ in a single word are usually
    small enough to be read as a whole. */
constexpr std::int64_t mostBytes = 64 << 20, pieceSize = 1 << 20;

struct Part { std::int64_t start = 0, end = 0; };

class Scanner
{
public:
    explicit Scanner (InputFile& f) : file (f) {}

    /** Where the sound is in the file, or all of it if that isn't clear. */
    Part sound()
    {
        const Part whole { 0, file.size() };
        const auto start = afterId3 (0);
        const auto head = text (start, 12);

        if (head.starts_with ("fLaC"))                                  return { afterFlacHeader (start + 4), file.size() };
        if (head.starts_with ("RIFF") && head.substr (8) == "WAVE")     return chunk (start + 12, "data", false).value_or (whole);
        if (head.starts_with ("FORM"))                                  return chunk (start + 12, "SSND", true).value_or (whole);
        if (head.substr (4, 4) == "ftyp")                               return atom().value_or (whole);
        if (head.size() > 1 && (unsigned char) head[0] == 0xff)         return { start, beforeTags (start) };
        return whole;
    }

private:
    std::string text (std::int64_t at, std::size_t length)
    {
        std::string bytes (length, 0);
        bytes.resize (file.seek (at) ? file.read (bytes.data(), length) : 0);
        return bytes;
    }

    static std::int64_t number (std::string_view bytes, bool isBigEndian = true)
    {
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            value = value << 8 | (unsigned char) bytes[isBigEndian ? i : bytes.size() - 1 - i];
        return (std::int64_t) (value & 0x7fff'ffff'ffff'ffff);
    }

    std::int64_t afterId3 (std::int64_t at)
    {
        const auto head = text (at, 10);
        if (head.size() < 10 || ! head.starts_with ("ID3")) return at;
        std::int64_t length = 0;
        for (std::size_t i = 6; i < 10; ++i) length = length << 7 | (head[i] & 127);
        const auto end = at + 10 + length + ((head[5] & 0x10) != 0 ? 10 : 0);
        return end < file.size() ? end : at;
    }

    std::int64_t afterFlacHeader (std::int64_t at)
    {
        for (;;)
        {
            const auto head = text (at, 4);
            if (head.size() < 4) return 0;
            at += 4 + number (std::string_view (head).substr (1));
            if (((unsigned char) head[0] & 0x80) != 0) return std::min (at, file.size());
        }
    }

    std::optional<Part> chunk (std::int64_t at, std::string_view name, bool isBigEndian)
    {
        for (int i = 0; i < 1000; ++i)
        {
            const auto head = text (at, 8);
            if (head.size() < 8) break;
            const auto length = number (std::string_view (head).substr (4), isBigEndian);
            if (head.starts_with (name)) return Part { at + 8, std::min (file.size(), at + 8 + length) };
            at += 8 + length + length % 2;
        }

        return {};
    }

    /** The biggest "mdat" of an MP4 file. */
    std::optional<Part> atom()
    {
        std::optional<Part> best;
        std::int64_t at = 0;

        for (int i = 0; i < 1000; ++i)
        {
            const auto head = text (at, 16);
            if (head.size() < 8) break;
            auto length = number (std::string_view (head).substr (0, 4));
            if (length == 1 && head.size() == 16) length = number (std::string_view (head).substr (8));
            if (length == 0 || length > file.size() - at) length = file.size() - at;
            if (length < 8) break;
            if (head.substr (4, 4) == "mdat" && (! best || length > best->end - best->start)) best = Part { at + 8, at + length };
            at += length;
        }

        return best;
    }

    std::int64_t beforeTags (std::int64_t start)
    {
        auto end = file.size();
        if (end - start > 128 && text (end - 128, 3) == "TAG") end -= 128;

        if (const auto foot = end - start > 32 ? text (end - 32, 32) : std::string(); foot.starts_with ("APETAGEX"))
        {
            const auto length = number (std::string_view (foot).substr (12, 4), false) + ((foot[23] & 0x80) != 0 ? 32 : 0);
            if (length < end - start) end -= length;
        }

        return end;
    }

    InputFile& file;
};
}

std::string contentKey (const std::string& name)
{
    InputFile file (name);
    if (! file.isOpen() || file.size() == 0) return {};

    auto part = Scanner (file).sound();
    if (part.end <= part.start) part = { 0, file.size() };
    const auto length = part.end - part.start;
    const auto pieces = std::min (mostBytes, length + pieceSize - 1) / pieceSize;

    const std::unique_ptr<XXH3_state_t, XXH_errorcode (*) (XXH3_state_t*)> hash (XXH3_createState(), XXH3_freeState);
    if (hash == nullptr) return {};
    XXH3_128bits_reset_withSeed (hash.get(), (XXH64_hash_t) length);

    std::vector<unsigned char> bytes ((std::size_t) pieceSize);

    for (std::int64_t i = 0; i < pieces; ++i)
    {
        const auto at = length <= mostBytes ? i * pieceSize : (length - pieceSize) / (pieces - 1) * i;
        const auto wanted = std::min (pieceSize, length - at);
        if (! file.seek (part.start + at) || (std::int64_t) file.read (bytes.data(), (std::size_t) wanted) != wanted) return {};
        XXH3_128bits_update (hash.get(), bytes.data(), (std::size_t) wanted);
    }

    XXH128_canonical_t digest;
    XXH128_canonicalFromHash (&digest, XXH3_128bits_digest (hash.get()));
    std::string key;

    for (const auto byte : digest.digest)
    {
        key += "0123456789abcdef"[byte >> 4];
        key += "0123456789abcdef"[byte & 15];
    }

    return key;
}
}
