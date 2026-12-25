#include "dsp/core/Numbers.h"
#include <cmath>

namespace spritz::dsp
{
namespace
{
bool isDigit (char c)       { return c >= '0' && c <= '9'; }
bool isSpace (char c)       { return c == ' ' || c == '\t'; }
}

std::optional<double> takeNumber (std::string_view& text)
{
    // Written without from_chars for doubles, which some standard libraries still lack.
    std::size_t i = 0;
    const bool isNegative = text.starts_with ('-');
    if (isNegative || text.starts_with ('+')) ++i;

    double value = 0, place = 1;
    bool hasDigits = false, isFraction = false;

    for (; i < text.size() && (isDigit (text[i]) || (text[i] == '.' && ! isFraction)); ++i)
    {
        if (text[i] == '.')     { isFraction = true; continue; }
        hasDigits = true;
        if (isFraction)         value += (text[i] - '0') * (place /= 10);
        else                    value = value * 10 + (text[i] - '0');
    }

    if (! hasDigits) return {};
    text.remove_prefix (i);
    return isNegative ? -value : value;
}

std::optional<double> readNumber (std::string_view text)
{
    const auto value = takeNumber (text);
    if (! value || text.empty()) return value;
    if (text.front() != '/') return {};

    text.remove_prefix (1);
    const auto divisor = takeNumber (text);
    if (! divisor || ! text.empty() || *divisor == 0) return {};
    return *value / *divisor;
}

std::string printNumber (double value, int decimals)
{
    const double scale = std::pow (10.0, decimals);
    const auto rounded = std::llround (std::abs (value) * scale), whole = std::llround (scale);
    auto text = rounded >= whole ? std::to_string (rounded / whole) : std::string();

    if (const auto rest = rounded % whole; rest != 0)
    {
        auto digits = std::to_string (rest);
        digits.insert (0, (std::size_t) decimals - digits.size(), '0');
        while (digits.back() == '0') digits.pop_back();
        text += "." + digits;
    }

    if (text.empty()) return "0";
    return value < 0 ? "-" + text : text;
}

std::string_view trimmed (std::string_view text)
{
    while (! text.empty() && isSpace (text.front())) text.remove_prefix (1);
    while (! text.empty() && isSpace (text.back())) text.remove_suffix (1);
    return text;
}

std::string lowerCase (std::string_view text)
{
    std::string result (text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    return result;
}
}
