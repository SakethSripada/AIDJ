#include "Values.h"
#include "base/Text.h"
#include "control/script/Foreign.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <cmath>

namespace spritz::control
{
namespace
{
/** Takes a number and then one of the units, or none. */
std::optional<double> numberWith (std::string_view text, std::initializer_list<std::string_view> units)
{
    text = dsp::trimmed (text);
    if (text.starts_with ('+')) text.remove_prefix (1);
    const auto number = dsp::takeNumber (text);
    if (! number || ! std::isfinite (*number)) return {};

    const auto unit = dsp::lowerCase (dsp::trimmed (text));
    if (unit.empty()) return number;
    for (auto u : units) if (unit == u) return number;
    return {};
}
}

Result<double> readBar (std::string_view text, double bars)
{
    const auto bar = plan::parseBar (text);
    if (! bar) return bar.error();
    if (*bar < 0) return Error { shown (text) + " is too early; bars count from 1" };
    if (bars > 0 && *bar >= bars) return Error { shown (text) + " is after the end; the track has " + printBars (bars) + " bars" };
    return *bar;
}

Result<double> readBars (std::string_view text, double shortest, double longest)
{
    auto bars = numberWith (text, { "bar", "bars" });
    if (! bars)
        if (const auto beats = numberWith (text, { "beat", "beats" })) bars = *beats / 4;

    // A quarter of a bar, 1/4, is a quarter note and so a beat.
    if (const auto slash = text.find ('/'); ! bars && slash != std::string_view::npos)
        if (const auto part = numberWith (text.substr (0, slash), {}), whole = numberWith (text.substr (slash + 1), { "bar", "bars" }); part && whole && *whole > 0) bars = *part / *whole;

    if (! bars) return Error { shown (text) + " isn't a length; write bars, such as 32 or 1/4, or 2beats" };
    if (*bars < shortest || *bars > longest)
        return Error { "a length of " + printBars (*bars) + " bars isn't possible here; it can be " + printBars (shortest) + " to " + printBars (longest) };
    return *bars;
}

Result<int> readWhole (std::string_view text, int low, int high)
{
    const auto number = numberWith (text, { "st", "x" });
    if (! number || *number != std::floor (*number) || *number < low || *number > high)
        return Error { shown (text) + " isn't a whole number from " + std::to_string (low) + " to " + std::to_string (high) };
    return (int) *number;
}

Result<float> readDecibels (std::string_view text)
{
    const auto number = numberWith (text, { "db" });
    if (! number || *number < -24 || *number > 12) return Error { shown (text) + " isn't a gain from -24 to +12 dB" };
    return (float) *number;
}

Result<bool> readSwitch (std::string_view text)
{
    const auto word = dsp::lowerCase (dsp::trimmed (text));
    if (word == "on" || word == "yes" || word == "true")    return true;
    if (word == "off" || word == "no" || word == "false")   return false;
    return Error { shown (text) + " must be on or off" };
}

Result<StemMask> readStems (std::string_view text)
{
    StemMask mask = 0;

    while (! text.empty())
    {
        const auto end = text.find_first_of (" ,+");
        const auto word = dsp::lowerCase (text.substr (0, end));
        text.remove_prefix (end == std::string_view::npos ? text.size() : end + 1);
        if (word.empty()) continue;

        int found = -1;
        for (int i = 0; i < numStems; ++i) if (stemNames[(std::size_t) i] == word) found = i;
        if (word == "other") found = (int) Stem::melody;
        if (word == "vocal") found = (int) Stem::vocals;
        if (word != "all" && found < 0) return Error { shown (word) + " isn't a stem; there are drums, bass, melody and vocals" };
        mask |= word == "all" ? allStems : maskOf ((Stem) found);
    }

    if (mask == 0) return Error { "no stem is named; there are drums, bass, melody and vocals" };
    return mask;
}

Result<double> readTempoRatio (std::string_view text)
{
    const auto word = dsp::lowerCase (dsp::trimmed (text));
    if (word == "half" || word == "0.5" || word == ".5")    return 0.5;
    if (word == "normal" || word == "1")                    return 1.0;
    if (word == "double" || word == "2")                    return 2.0;
    return Error { shown (text) + " must be half, normal or double" };
}

Result<float> readAmount (std::string_view text)
{
    auto rest = dsp::trimmed (text);
    const auto number = dsp::takeNumber (rest);
    rest = dsp::trimmed (rest);
    const bool isPercent = rest == "%";
    if (! number || ! (rest.empty() || isPercent)) return Error { shown (text) + " isn't an amount; write 80%" };
    const auto value = isPercent || *number > 1 ? *number / 100 : *number;
    if (value < 0 || value > 1) return Error { shown (text) + " is too much; an amount goes from 0% to 100%" };
    return (float) value;
}

Result<std::vector<float>> readNotes (std::string_view text)
{
    std::vector<float> notes;
    std::string plain (text);
    for (auto& c : plain) if (c == ',') c = ' ';
    for (std::string_view rest = dsp::trimmed (plain); ! rest.empty(); rest = dsp::trimmed (rest))
    {
        const auto note = dsp::takeNumber (rest);
        if (! note || *note < -12 || *note > 12 || (! rest.empty() && rest.front() != ' ')) return Error { shown (text) + " isn't a melody; write semitones from -12 to 12, such as '0 3 5 7'" };
        notes.push_back ((float) *note);
    }
    if (notes.empty() || notes.size() > 64) return Error { "a melody has 1 to 64 notes" };
    return notes;
}

std::string printStems (StemMask mask)
{
    if (mask == allStems) return "all";
    std::string text;
    for (int i = 0; i < numStems; ++i)
        if ((mask & maskOf ((Stem) i)) != 0) text += (text.empty() ? "" : " ") + std::string (stemNames[(std::size_t) i]);
    return text;
}

std::string printBars (double bars)             { return dsp::printNumber (bars, 4); }
std::string printDecibels (double gain)         { return (gain > 0 ? "+" : "") + dsp::printNumber (gain, 1); }
std::string refOf (char letter, std::int64_t id){ return letter + std::to_string (id); }
}
