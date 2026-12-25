#include "Folding.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <utf8proc.h>

namespace spritz::library
{
namespace
{
bool isAscii (std::string_view text)
{
    return std::all_of (text.begin(), text.end(), [] (unsigned char c) { return c < 0x80; });
}

std::string mapped (std::string_view text, int options)
{
    utf8proc_uint8_t* made = nullptr;
    const auto size = utf8proc_map ((const utf8proc_uint8_t*) text.data(), (utf8proc_ssize_t) text.size(), &made, (utf8proc_option_t) options);
    std::string result = size >= 0 ? std::string ((const char*) made, (std::size_t) size) : std::string (text);
    std::free (made);
    return result;
}

void append (std::string& text, std::int32_t codepoint)
{
    std::array<utf8proc_uint8_t, 4> bytes {};
    if (! utf8proc_codepoint_valid (codepoint)) codepoint = 0xfffd;
    text.append ((const char*) bytes.data(), (std::size_t) utf8proc_encode_char (codepoint, bytes.data()));
}
}

std::string folded (std::string_view text)
{
    auto result = isAscii (text) ? std::string (text)
                                 : mapped (text, UTF8PROC_STABLE | UTF8PROC_COMPAT | UTF8PROC_DECOMPOSE | UTF8PROC_CASEFOLD | UTF8PROC_STRIPMARK);
    std::size_t length = 0;

    for (std::size_t i = 0; i < result.size(); ++i)
    {
        const auto c = result[i];
        if (c == '\'' || c == '`') continue;
        if (result.compare (i, 3, "\xe2\x80\x99") == 0 || result.compare (i, 3, "\xe2\x80\x98") == 0) { i += 2; continue; }
        result[length++] = c >= 'A' && c <= 'Z' ? (char) (c + 32) : c;
    }

    result.resize (length);
    return result;
}

std::string composed (std::string_view text)
{
    return isAscii (text) ? std::string (text) : mapped (text, UTF8PROC_STABLE | UTF8PROC_COMPOSE);
}

bool isUtf8 (std::string_view text)
{
    for (std::size_t at = 0; at < text.size();)
    {
        utf8proc_int32_t codepoint = 0;
        const auto length = utf8proc_iterate ((const utf8proc_uint8_t*) text.data() + at, (utf8proc_ssize_t) (text.size() - at), &codepoint);
        if (length <= 0) return false;
        at += (std::size_t) length;
    }

    return true;
}

std::string fromLatin1 (std::string_view text)
{
    // Windows-1252 differs from Latin 1 between 0x80 and 0x9f.
    constexpr std::array<std::uint16_t, 32> special { 0x20ac, 0xfffd, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
                                                      0x2039, 0x0152, 0xfffd, 0x017d, 0xfffd, 0xfffd, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
                                                      0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0xfffd, 0x017e, 0x0178 };
    std::string result;
    for (const auto c : text)
    {
        const auto byte = (unsigned char) c;
        append (result, byte >= 0x80 && byte < 0xa0 ? special[byte - 0x80] : byte);
    }
    return result;
}

std::string fromUtf16BigEndian (std::string_view bytes)
{
    std::string result;
    const auto unit = [&] (std::size_t at) { return (std::int32_t) (((unsigned char) bytes[at] << 8) | (unsigned char) bytes[at + 1]); };

    for (std::size_t at = 0; at + 1 < bytes.size(); at += 2)
    {
        auto codepoint = unit (at);
        if (codepoint >= 0xd800 && codepoint < 0xdc00 && at + 3 < bytes.size())
            if (const auto low = unit (at + 2); low >= 0xdc00 && low < 0xe000)
            {
                codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (low - 0xdc00);
                at += 2;
            }

        if (codepoint == 0) break;
        append (result, codepoint);
    }

    return result;
}
}
