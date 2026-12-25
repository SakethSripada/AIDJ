#include "Message.h"
#include <algorithm>
#include <charconv>

namespace spritz::midi
{
namespace
{
constexpr std::string_view digits = "0123456789ABCDEF";
}

Result<Bytes> readBytes (std::string_view text)
{
    Bytes result;

    for (std::size_t i = 0; i < text.size();)
    {
        if (text[i] == ' ')
        {
            ++i;
            continue;
        }

        const auto end = std::min (text.find (' ', i), text.size());
        unsigned value = 0;
        const auto read = std::from_chars (text.data() + i, text.data() + end, value, 16);
        if (read.ec != std::errc() || read.ptr != text.data() + end || value > 255)
            return Error { "\"" + std::string (text) + "\" isn't MIDI. Write bytes in hexadecimal with spaces between them, such as \"90 0B\"." };

        result.push_back ((std::uint8_t) value);
        i = end;
    }

    return result;
}

Result<Address> readAddress (std::string_view text)
{
    auto bytes = readBytes (text);
    if (! bytes) return bytes.error();

    const auto kind = bytes->empty() ? 0 : (*bytes)[0] & 0xf0;
    const auto channel = bytes->empty() ? 0 : (*bytes)[0] & 0x0f;
    if (bytes->size() == 1 && kind == 0xe0) return Address { (*bytes)[0], 0 };

    if (bytes->size() != 2 || (*bytes)[1] > 127 || (kind != 0x80 && kind != 0x90 && kind != 0xb0))
        return Error { "\"" + std::string (text) + "\" isn't a control. Notes are \"90 0B\", controllers \"B0 1F\", both in hexadecimal, and pitch bend is \"E0\"." };

    return Address { (std::uint8_t) (kind == 0xb0 ? (*bytes)[0] : 0x90 | channel), (*bytes)[1] };
}

std::string textOf (Address a)
{
    std::string text { digits[a.status >> 4], digits[a.status & 15] };
    if (! a.isPitchBend()) text += { ' ', digits[a.number >> 4], digits[a.number & 15] };
    return text;
}
}
