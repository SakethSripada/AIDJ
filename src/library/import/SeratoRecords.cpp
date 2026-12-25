#include "SeratoRecords.h"
#include "library/Folding.h"
#include <algorithm>
#include <cctype>

namespace spritz::library
{
std::uint32_t bigEndian32 (std::string_view bytes)
{
    if (bytes.size() < 4) return 0;
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) value = value << 8 | (unsigned char) bytes[i];
    return value;
}

std::string SeratoRecord::text() const          { return fromUtf16BigEndian (content); }

std::uint32_t SeratoRecord::number() const
{
    std::uint32_t value = 0;
    for (const auto c : content.substr (0, 4)) value = value << 8 | (unsigned char) c;
    return value;
}

bool forEachRecord (std::string_view data, std::string_view restart, const std::function<void (const SeratoRecord&)>& found)
{
    auto isInOrder = true;

    for (std::size_t at = 0; at < data.size();)
    {
        const auto tag = data.substr (at, 4);
        const auto length = (std::size_t) bigEndian32 (data.substr (std::min (at + 4, data.size())));
        const auto isRecord = at + 8 <= data.size() && length <= data.size() - at - 8
                           && std::all_of (tag.begin(), tag.end(), [] (unsigned char c) { return std::isalnum (c) != 0; });
        if (isRecord)
        {
            found ({ tag, data.substr (at + 8, length) });
            at += 8 + length;
            continue;
        }

        isInOrder = false;
        if (restart.empty()) return false;
        at = std::min (data.find (restart, at + 1), data.size());
    }

    return isInOrder;
}

std::string fromBase64 (std::string_view text)
{
    std::string result;
    std::uint32_t bits = 0;
    int numBits = 0;

    for (const auto c : text)
    {
        if (c == '\n' || c == '\r') continue;
        const auto value = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
                         : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (value < 0) break;

        bits = bits << 6 | (std::uint32_t) value;
        if ((numBits += 6) >= 8)
        {
            numBits -= 8;
            result += (char) (bits >> numBits & 0xff);
        }
    }

    return result;
}
}
