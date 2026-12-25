#pragma once

#include "base/Result.h"
#include <compare>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace spritz::midi
{
/** What a port sends and gets, whole messages of any kind. */
using Bytes = std::vector<std::uint8_t>;

/** What a control is known by: the status byte with its channel, and the number of the note or controller.
    Notes are always 9x. Pitch bend, which has no number, is Ex with 0. */
struct Address
{
    std::uint8_t status = 0, number = 0;

    auto operator<=> (const Address&) const = default;
    bool isNote() const                         { return (status & 0xf0) == 0x90; }
    bool isPitchBend() const                    { return (status & 0xf0) == 0xe0; }
};

/** One message from a control. A note-off, in both of its forms, is a note with the value 0. */
struct Message
{
    Address at;
    int value = 0;                              // 0 to 127, of pitch bend 0 to 16383

    /** Nothing for clocks, system messages and whatever else no control sends. */
    static bool read (const std::uint8_t* data, std::size_t size, Message& result)
    {
        if (size < 3 || data[1] > 127 || data[2] > 127) return false;

        const auto kind = data[0] & 0xf0, channel = data[0] & 0x0f;
        if (kind == 0x80)       result = { { (std::uint8_t) (0x90 | channel), data[1] }, 0 };
        else if (kind == 0xe0)  result = { { data[0], 0 }, data[1] | data[2] << 7 };
        else if (kind == 0x90 || kind == 0xb0) result = { { data[0], data[1] }, data[2] };
        else                    return false;
        return true;
    }
};

inline Bytes toBytes (Address a, int value)
{
    if (a.isPitchBend()) return { a.status, (std::uint8_t) (value & 0x7f), (std::uint8_t) (value >> 7 & 0x7f) };
    return { a.status, a.number, (std::uint8_t) value };
}

/** "90 0B", as the makers' own lists write it. 8x means the same as 9x. */
Result<Address> readAddress (std::string_view);
std::string textOf (Address);
/** "F0 00 40 05 F7": anything, in hexadecimal. */
Result<Bytes> readBytes (std::string_view);
}
