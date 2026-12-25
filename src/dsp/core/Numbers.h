#pragma once

#include <optional>
#include <string>
#include <string_view>

/** Numbers in the texts of devices. They always have a decimal point, whatever the user's language. */
namespace spritz::dsp
{
/** Takes a number off the front, such as "-.5" from "-.5dB". Nothing if there is none. */
std::optional<double> takeNumber (std::string_view& text);

/** The whole text as a number, which can also be a fraction such as 3/16. */
std::optional<double> readNumber (std::string_view text);

/** Rounded to a number of decimals, without needless zeros: ".5", "-2", "1.25". */
std::string printNumber (double value, int decimals);

std::string_view trimmed (std::string_view text);
std::string lowerCase (std::string_view text);
}
