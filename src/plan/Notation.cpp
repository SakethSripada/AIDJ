#include "plan/Notation.h"
#include "dsp/core/Numbers.h"
#include "plan/Words.h"
#include <algorithm>
#include <cmath>

namespace spritz::plan
{
namespace
{
using Unit = engine::ParamInfo::Unit;
using Shape = Curve::Shape;

constexpr std::size_t mostSteps = 500;
constexpr double lastBar = 100000;
constexpr double tiny = 1.0e-9;

bool isSpace (char c)       { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ','; }

std::string_view nextWord (std::string_view& text)
{
    while (! text.empty() && isSpace (text.front())) text.remove_prefix (1);
    std::size_t length = 0;
    while (length < text.size() && ! isSpace (text[length])) ++length;
    const auto word = text.substr (0, length);
    text.remove_prefix (length);
    return word;
}

std::string quoted (std::string_view word)      { return "'" + std::string (word.substr (0, 40)) + "'"; }

Result<Shape> takeShape (std::string_view& word)
{
    const auto at = word.find ('~');
    if (at == std::string_view::npos) return Shape::glide;

    const auto name = dsp::lowerCase (word.substr (at + 1));
    if (name != "s" && name != "smooth" && name != "exp")
        return Error { "no bend " + quoted (word.substr (at)) + "; there are ~s, slow at both ends, and ~exp, slow at the start" };

    word = word.substr (0, at);
    return name == "exp" ? Shape::exponential : Shape::smooth;
}

Result<Curve::Step> parseStep (std::string_view word, const engine::ParamInfo& param, double notBefore)
{
    const auto whole = word;
    const auto colon = word.find (':');
    if (colon == std::string_view::npos)
        return Error { quoted (whole) + " says no bar; write 17:" + std::string (word) + " to jump there at bar 17, or 9-17:" + std::string (word) + " to glide" };

    auto value = word.substr (colon + 1);
    const auto bars = word.substr (0, colon);
    const bool isBent = value.find ('~') != std::string_view::npos;
    const auto shape = takeShape (value);
    if (! shape) return Error { shape.error().message + " (at bar " + std::string (bars) + ")" };
    if (value.empty()) return Error { "no value after " + quoted (word.substr (0, colon + 1)) + "; write it without a space" };

    const auto reached = parseValue (value, param);
    if (! reached) return Error { "at bar " + std::string (bars.substr (0, 40)) + ": " + reached.error().message };

    const auto dash = bars.find ('-', 1);
    const auto start = parseBar (bars.substr (0, dash));
    const auto end = dash == std::string_view::npos ? start : parseBar (bars.substr (dash + 1));
    if (! start) return Error { start.error().message + " in " + quoted (whole) };
    if (! end) return Error { end.error().message + " in " + quoted (whole) };

    if (*start < 0) return Error { "bars count from 1, so " + quoted (whole) + " is too early" };
    if (*end < *start) return Error { "the glide " + quoted (whole) + " ends before it begins" };
    if (*start < notBefore - tiny)
        return Error { quoted (whole) + " begins before bar " + printBar (notBefore) + ", where the step before it ends; write the steps in order" };

    const bool isJump = *end - *start < tiny;
    if (isJump && isBent) return Error { quoted (whole) + " is a jump, which can't bend; write 9-17: for a glide" };
    if (! isJump && (param.id == "loop" || param.id == "shift" || param.unit == Unit::mask || param.unit == Unit::toggle))
        return Error { std::string (param.id) + " can only jump, so write " + std::string (bars.substr (0, dash)) + ":" + std::string (value) };

    return Curve::Step { *start, isJump ? *start : *end, *reached, isJump ? Shape::jump : *shape };
}

/** Whether "filter" means the low-pass here: whoever writes 20kHz or 5kHz thinks of taking the highs away. */
bool speaksForLowPass (std::string_view curve)
{
    const engine::ParamInfo any { "highPass", "Filter", 0, 1.0e6f, 0, Unit::hertz };
    const auto read = parseCurve (curve, any);
    if (! read) return false;
    return read->first > 2000 || std::any_of (read->steps.begin(), read->steps.end(), [] (auto& s) { return s.value > 2000; });
}
}

Result<double> parseBar (std::string_view text)
{
    const auto word = dsp::trimmed (text);
    const auto wrong = [&] { return Error { quoted (word) + " isn't a bar; write 17, or 17.3 for its third beat" }; };
    const auto point = word.find ('.');

    auto digits = word.substr (0, point);
    const auto bar = dsp::takeNumber (digits);
    if (! bar || ! digits.empty()) return wrong();
    if (std::abs (*bar) > lastBar) return Error { quoted (word) + " is too far away for a bar" };
    if (point == std::string_view::npos) return *bar - 1;

    auto rest = word.substr (point + 1);
    if (rest.empty() || rest.front() == '-' || rest.front() == '+') return wrong();
    const auto beat = dsp::takeNumber (rest);
    if (! beat || ! rest.empty()) return wrong();
    if (*beat < 1 || *beat >= 5) return Error { quoted (word) + " isn't in the bar, whose beats are " + std::string (word.substr (0, point)) + ".1 to " + std::string (word.substr (0, point)) + ".4" };
    return *bar - 1 + (*beat - 1) / 4;
}

std::string printBar (double bar)
{
    // To a thousandth of a beat, which is well under a millisecond.
    const auto thousandths = std::llround (bar * 4000);
    const auto whole = thousandths >= 0 ? thousandths / 4000 : -((-thousandths + 3999) / 4000);
    const auto rest = thousandths - whole * 4000;
    auto text = std::to_string (whole + 1);
    if (rest != 0) text += "." + dsp::printNumber (1.0 + (double) rest / 1000, 3);
    return text;
}

Result<Curve> parseCurve (std::string_view text, const engine::ParamInfo& param)
{
    auto word = nextWord (text);
    if (word.empty()) return Error { "nothing says what " + std::string (param.id) + " does; begin with its first value, such as " + printValue (param.defaultValue, param) };
    if (word.find (':') != std::string_view::npos)
        return Error { "begin with the value that " + std::string (param.id) + " has before " + quoted (word) + ", such as "
                       + printValue (param.defaultValue, param) + " " + std::string (word.substr (0, 40)) };

    const auto first = parseValue (word, param);
    if (! first) return first.error();
    Curve curve { *first, {} };

    for (word = nextWord (text); ! word.empty(); word = nextWord (text))
    {
        if (curve.steps.size() == mostSteps) return Error { "more than " + std::to_string (mostSteps) + " steps in one lane" };
        const auto step = parseStep (word, param, curve.steps.empty() ? 0.0 : curve.steps.back().endBar);
        if (! step) return step.error();
        curve.steps.push_back (*step);
    }

    return curve;
}

std::string print (const Curve& curve, const engine::ParamInfo& param)
{
    auto text = printValue (curve.first, param);

    for (const auto& step : curve.steps)
    {
        const auto start = printBar (step.startBar), end = printBar (step.endBar);
        const bool isJump = step.shape == Shape::jump || start == end;
        text += " " + (isJump ? end : start + "-" + end) + ":" + printValue (step.value, param);
        if (! isJump && step.shape == Shape::smooth)        text += "~s";
        if (! isJump && step.shape == Shape::exponential)   text += "~exp";
    }

    return text;
}

Result<Lane> parseLane (std::string_view name, std::string_view text)
{
    const auto* info = findLaneInfo (name);

    if (info == nullptr)
    {
        const auto nearest = nearestLaneName (name);
        return Error { "no lane " + quoted (dsp::trimmed (name)) + "; " + (nearest.empty() ? "there are vol drums bass melody vocals low mid high filter echo reverb and more"
                                                                                          : "did you mean " + nearest + "?") };
    }

    auto printed = printedLaneName (name);

    if (dsp::lowerCase (dsp::trimmed (name)) == "filter" && speaksForLowPass (text))
    {
        const auto lowPass = engine::deckParam (0, engine::DeckParam::lowPass);
        info = &engine::infoFor (lowPass);
        printed = printedName (lowPass);
    }

    auto curve = parseCurve (text, *info);
    if (! curve) return curve.error();
    return Lane { std::string (printed), std::move (*curve), false };
}

std::string print (const Lane& lane)
{
    const auto* info = findLaneInfo (lane.param);
    return std::string (printedLaneName (lane.param)) + " = " + (info != nullptr ? print (lane.curve, *info) : "?");
}
}
