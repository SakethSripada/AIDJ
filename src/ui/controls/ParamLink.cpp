#include "ParamLink.h"
#include "ui/support/Format.h"
#include <cmath>

namespace spritz::ui
{
ParamLink::ParamLink (ValueControl& c, Source& s, engine::ParamId p)
    : ParamLink (c, s, { p }, [&s, p] { return (double) s.snapshot().value (p); }, [&s, p] (double v) { s.set (p, (float) v); }) {}

ParamLink::ParamLink (ValueControl& c, Source& s, std::vector<engine::ParamId> p, Read r, Write w)
    : control (c), source (s), params (std::move (p)), read (std::move (r))
{
    control.onBegin = [this, w] { w (control.getValue()); };
    control.onChange = w;
    control.onMenu = [this] { if (isHeld()) giveBack(); else control.showEditor(); };
}

bool ParamLink::isHeld() const
{
    return std::any_of (params.begin(), params.end(), [&] (auto p) { return source.snapshot().isHeld (p); });
}

void ParamLink::giveBack()      { for (const auto p : params) source.letGo (p); }

void ParamLink::frame (double seconds)
{
    const double now = read();
    if (! std::exchange (isFirst, false) && std::abs (now - last) > 1.0e-4) movedAt = seconds;
    last = now;
    control.setValue (now);
    control.setHolder (isHeld() ? Holder::hand : seconds - movedAt < coolsDown ? Holder::agent : Holder::nobody);
}

//==============================================================================
namespace
{
double toDecibels (double gain)     { return gain > 1.0e-5 ? 20.0 * std::log10 (gain) : -100.0; }
double toGain (double db)           { return std::pow (10.0, db / 20.0); }

std::optional<double> readGain (const juce::String& text)
{
    if (text.containsIgnoreCase ("off")) return 0.0;
    if (! text.containsAnyOf ("0123456789")) return {};
    return toGain (text.retainCharacters ("0123456789.-").getDoubleValue());
}
}

juce::String gainText (double gain)     { return gain <= 1.0e-4 ? juce::String ("off") : decibelText (toDecibels (gain)) + " dB"; }

ValueSpec equalizerSpec (const juce::String& name, float most)
{
    ValueSpec s;
    s.name = name;
    const double top = juce::jmax (1.0, (double) most);

    // Down from the middle it is fine at first and then quick, as on the isolators that DJs know.
    s.range = { 0.0, top,
                [top] (double, double, double f)    { return f <= 0.5 ? std::pow (2.0 * f, 2.5) : std::pow (top, 2.0 * f - 1.0); },
                [top] (double, double, double g)    { return g <= 1.0 ? std::pow (juce::jmax (0.0, g), 0.4) / 2.0 : top > 1.0 ? 0.5 + 0.5 * std::log (g) / std::log (top) : 0.5; } };
    s.initial = 1.0;
    s.other = 0.0;
    s.otherName = "Kill";
    s.print = gainText;
    s.read = readGain;
    s.detent = 1.0;
    return s;
}

ValueSpec trimSpec (const juce::String& name, float most)
{
    ValueSpec s;
    s.name = name;
    const double top = toDecibels (juce::jmax (1.05, (double) most));
    s.range = { toGain (-top), toGain (top),
                [top] (double, double, double f)    { return toGain (top * (2.0 * f - 1.0)); },
                [top] (double, double, double g)    { return juce::jlimit (0.0, 1.0, 0.5 + toDecibels (g) / top / 2.0); } };
    s.initial = 1.0;
    s.print = gainText;
    s.read = readGain;
    s.detent = 1.0;
    return s;
}

ValueSpec volumeSpec (const juce::String& name)
{
    ValueSpec s;
    s.name = name;
    s.range = { 0.0, 1.0,
                [] (double, double, double f)       { return f * f; },
                [] (double, double, double g)       { return std::sqrt (juce::jlimit (0.0, 1.0, g)); } };
    s.initial = 1.0;
    s.other = 0.0;
    s.otherName = "Close";
    s.print = gainText;
    s.read = readGain;
    return s;
}

ValueSpec partSpec (const juce::String& name)
{
    ValueSpec s;
    s.name = name;
    s.print = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
    s.read = [] (const juce::String& t) -> std::optional<double> { return t.containsAnyOf ("0123456789") ? std::optional (t.getDoubleValue() / 100.0) : std::nullopt; };
    return s;
}

ValueSpec filterSpec (const juce::String& name)
{
    ValueSpec s;
    s.name = name;
    s.range = { -1.0, 1.0 };
    s.detent = 0.0;
    s.print = [] (double v)
    {
        if (std::abs (v) < 0.005) return juce::String ("off");
        return juce::String (v < 0 ? "low-pass " : "high-pass ") + juce::String (juce::roundToInt (std::abs (v) * 100.0)) + "%";
    };
    s.read = [] (const juce::String& t) -> std::optional<double> { return t.containsAnyOf ("0123456789") ? std::optional (t.retainCharacters ("0123456789.-").getDoubleValue() / 100.0) : std::nullopt; };
    return s;
}
}
