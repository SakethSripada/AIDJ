#pragma once

#include <array>
#include <string_view>

namespace spritz::dsp
{
/** Text assembled at compile time, so the table needs no storage of its own to manage. */
struct LabelText
{
    std::array<char, 32> characters {};
    std::size_t length = 0;

    constexpr LabelText& add (std::string_view s)
    {
        for (char c : s)
            characters[length++] = c;

        return *this;
    }

    constexpr LabelText& add (int number)
    {
        if (number >= 10)
            characters[length++] = (char) ('0' + number / 10);

        characters[length++] = (char) ('0' + number % 10);
        return *this;
    }

    constexpr std::string_view view() const     { return { characters.data(), length }; }
};
}
