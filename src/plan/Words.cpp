#include "plan/Words.h"
#include "dsp/core/Math.h"
#include "dsp/core/Numbers.h"
#include "music/Stem.h"
#include <algorithm>
#include <cmath>

namespace spritz::plan
{
namespace
{
using Unit = engine::ParamInfo::Unit;

bool isLoop (const engine::ParamInfo& p)        { return p.id == "loop"; }
bool isTempo (const engine::ParamInfo& p)       { return p.id == "tempo"; }

/** Only for the filters of a deck is there a frequency that does nothing. */
bool hasOff (const engine::ParamInfo& p)        { return p.id == "highPass" || p.id == "lowPass"; }

std::string quoted (std::string_view word)      { return "'" + std::string (word.substr (0, 40)) + "'"; }

std::string example (const engine::ParamInfo& param)
{
    if (isTempo (param)) return "beats per minute such as 126";

    switch (param.unit)
    {
        case Unit::gain:        return "decibels such as -6, or off";
        case Unit::hertz:       return hasOff (param) ? "a frequency such as 400Hz or 2kHz, or off" : "a frequency such as 400Hz or 2kHz";
        case Unit::semitones:   return "semitones such as -1st";
        case Unit::beats:       return "beats such as 4 or 1/2, or off";
        case Unit::percent:     return "a percentage such as 60%";
        case Unit::bipolar:     return "a number from -1 to 1";
        case Unit::toggle:      return "on or off";
        case Unit::mask:        return "stems such as drums+vocals, all or none";
        case Unit::seconds:     return "seconds such as 1.5s";
        case Unit::number:      break;
    }

    return "a number from " + printValue (param.min, param) + " to " + printValue (param.max, param);
}

/** Takes one of the endings off, if there is one. */
bool takeEnding (std::string_view& word, std::initializer_list<std::string_view> endings)
{
    for (const auto ending : endings)
        if (word.size() > ending.size() && word.ends_with (ending))
        {
            word.remove_suffix (ending.size());
            return true;
        }

    return false;
}

std::optional<float> offValue (const engine::ParamInfo& param)
{
    if (isTempo (param)) return {};

    switch (param.unit)
    {
        case Unit::gain: case Unit::toggle: case Unit::mask:            return 0.0f;
        case Unit::semitones: case Unit::bipolar:                       return param.defaultValue;
        case Unit::hertz:                                               return hasOff (param) ? std::optional (param.defaultValue) : std::nullopt;
        case Unit::percent: case Unit::beats:                           return param.min <= 0 ? std::optional (0.0f) : std::nullopt;
        case Unit::seconds: case Unit::number:                          break;
    }

    return {};
}

std::optional<float> parseMask (std::string_view word)
{
    if (word == "all") return (float) allStems;
    int mask = 0;

    while (! word.empty())
    {
        const auto end = std::min (word.find ('+'), word.size());
        auto name = word.substr (0, end);
        if (name == "other") name = "melody";
        const auto stem = std::find (stemNames.begin(), stemNames.end(), name);
        if (stem == stemNames.end()) return {};
        mask |= 1 << (stem - stemNames.begin());
        if (end + 1 == word.size()) return {};
        word.remove_prefix (std::min (end + 1, word.size()));
    }

    return mask != 0 ? std::optional ((float) mask) : std::nullopt;
}

std::string withLeadingZero (std::string number)
{
    if (const auto point = number.find ('.'); point == 0 || (point == 1 && number[0] == '-')) number.insert (point, "0");
    return number;
}

double toShown (double value, const engine::ParamInfo& param)
{
    return param.unit == Unit::gain ? 20.0 * std::log10 (value) : param.unit == Unit::percent ? value * 100 : value;
}

float fromShown (double shown, const engine::ParamInfo& param)
{
    return (float) (param.unit == Unit::gain ? std::pow (10.0, shown / 20) : param.unit == Unit::percent ? shown / 100 : shown);
}

std::string_view unitOf (const engine::ParamInfo& param)
{
    switch (param.unit)
    {
        case Unit::hertz:       return "Hz";
        case Unit::semitones:   return "st";
        case Unit::percent:     return "%";
        case Unit::seconds:     return "s";
        default:                return "";
    }
}
}

Result<float> parseValue (std::string_view text, const engine::ParamInfo& param)
{
    const auto lower = dsp::lowerCase (dsp::trimmed (text));
    std::string_view word = lower;
    const auto wrong = [&] { return Error { quoted (text) + " isn't a value for " + std::string (param.id) + "; write " + example (param) }; };

    if (word == "off" || word == "none" || (param.unit == Unit::gain && word == "-inf"))
    {
        if (const auto off = offValue (param)) return *off;
        return Error { std::string (param.id) + " can't be off; write " + example (param) };
    }

    if (param.unit == Unit::toggle)
    {
        if (word == "on" || word == "1") return 1.0f;
        if (word == "0") return 0.0f;
        return wrong();
    }

    if (param.unit == Unit::mask)
    {
        if (const auto mask = parseMask (word)) return *mask;
        return wrong();
    }

    double scale = 1;
    bool hasPercent = false;

    if (isTempo (param))                        takeEnding (word, { "bpm" });
    else if (param.unit == Unit::gain)          takeEnding (word, { "db" });
    else if (param.unit == Unit::hertz)         { if (takeEnding (word, { "khz", "k" })) scale = 1000; else takeEnding (word, { "hz" }); }
    else if (param.unit == Unit::semitones)     takeEnding (word, { "semitones", "semitone", "st" });
    else if (param.unit == Unit::percent)       hasPercent = takeEnding (word, { "%" });
    else if (param.unit == Unit::beats)         takeEnding (word, { "beats", "beat", "b" });
    else if (param.unit == Unit::seconds)       takeEnding (word, { "s" });

    const auto number = param.unit == Unit::beats && ! isTempo (param) ? dsp::readNumber (word)
                                                                      : [&] { const auto n = dsp::takeNumber (word); return word.empty() ? n : std::nullopt; }();
    if (! number || ! std::isfinite (*number)) return wrong();

    if (param.unit == Unit::percent && ! hasPercent && *number != 0 && std::abs (*number) <= 1)
        return Error { "is " + quoted (text) + " for " + std::string (param.id) + " a part of 1 or of 100? Write it with a %" };

    const float value = fromShown (*number * scale, param);

    // A little tolerance, because the ends of a range in decibels aren't round numbers.
    const float slack = 1.0e-3f * std::max (1.0f, std::abs (param.max));
    if (value < param.min - slack || value > param.max + slack || ! std::isfinite (value))
        return Error { quoted (text) + " is out of range for " + std::string (param.id) + ", which goes from "
                       + printValue (param.min, param) + " to " + printValue (param.max, param) };

    return std::clamp (value, param.min, param.max);
}

std::string printValue (float value, const engine::ParamInfo& param)
{
    if (param.unit == Unit::toggle) return value >= 0.5f ? "on" : "off";

    if (param.unit == Unit::mask)
    {
        const int mask = (int) std::lround (value);
        if ((mask & allStems) == allStems) return "all";
        std::string text;

        for (std::size_t i = 0; i < stemNames.size(); ++i)
            if ((mask & (1 << i)) != 0)
                text += (text.empty() ? "" : "+") + std::string (stemNames[i]);

        return text.empty() ? "none" : text;
    }

    if (param.unit == Unit::gain && value <= 0) return "off";
    if (hasOff (param) && value == param.defaultValue) return "off";
    if (isLoop (param) && value <= 0) return "off";

    const double shown = toShown (value, param);
    int decimals = 0;
    while (decimals < 4 && fromShown (std::round (shown * std::pow (10.0, decimals)) / std::pow (10.0, decimals), param) != value) ++decimals;

    auto text = withLeadingZero (dsp::printNumber (shown, decimals));
    if (text == "-0") text = "0";
    return text + std::string (unitOf (param));
}
}
