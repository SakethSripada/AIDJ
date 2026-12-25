#include "EffectMenu.h"
#include <cmath>
#include <span>

namespace spritz::ui
{
using engine::Fx;
using Unit = engine::ParamInfo::Unit;

namespace
{
constexpr std::array names { "Echo", "Reverb", "Flanger", "Phaser", "Gate", "Crush", "Roll", "Noise" };
constexpr std::array patterns { "Every step", "Every other step", "Long, long, short", "Gallop", "Trance", "Stutter into the bar" };

/** What a menu offers for a setting. Whatever lies between them can be set by a controller or an agent. */
std::vector<float> choicesFor (std::string_view id, const engine::ParamInfo& info)
{
    if (id == "echo.time")                              return { 1 / 8.0f, 1 / 4.0f, 1 / 2.0f, 3 / 4.0f, 1, 2, 4 };
    if (id == "reverb.decay")                           return { 0.5f, 1, 2.5f, 5, 10, 20 };
    if (id == "reverb.lowCut")                          return { 20, 120, 250, 500, 1000 };
    if (id == "reverb.highCut")                         return { 2000, 4000, 8000, 14000, 20000 };
    if (id == "flanger.time" || id == "phaser.time")    return { 1, 2, 4, 8, 16, 32, 64 };
    if (id == "gate.time")                              return { 1 / 8.0f, 1 / 4.0f, 1 / 2.0f, 1, 2 };
    if (id == "gate.pattern")                           return { 0, 1, 2, 3, 4, 5 };
    if (id == "crush.rate")                             return { 1500, 3000, 5000, 7000, 12000 };
    if (id == "crush.bits")                             return { 3, 4, 6, 8, 12, 16 };
    if (id == "roll.size")                              return { 1 / 16.0f, 1 / 8.0f, 1 / 4.0f, 1 / 2.0f, 3 / 4.0f, 1, 2, 4 };
    if (id == "noise.tone")                             return { 1000, 3000, 6000, 9000, 14000 };

    std::vector<float> parts;
    for (const float p : { 0.0f, 0.25f, 0.4f, 0.55f, 0.7f, 0.85f, 1.0f }) if (p <= info.max) parts.push_back (p);
    return parts;
}

juce::String fraction (float beats)
{
    for (const int parts : { 1, 2, 4, 8, 16, 32 })
        if (const float n = beats * (float) parts; std::abs (n - std::round (n)) < 0.001f)
        {
            const int whole = juce::roundToInt (n);
            return parts == 1 ? juce::String (whole) : juce::String (whole) + "/" + juce::String (parts);
        }
    return juce::String (beats, 2);
}

juce::String longSettingText (engine::ParamId id, float value)
{
    const auto& info = engine::infoFor (id);
    const auto brief = shortSettingText (id, value);
    if (info.id == "gate.pattern")  return patterns[(std::size_t) juce::jlimit (0, 5, juce::roundToInt (value))];
    if (info.id == "crush.bits")    return brief + " bits";
    if (info.unit == Unit::beats)   return brief + (value > 1.0f ? " beats" : " beat");
    if (info.unit == Unit::hertz)   return value >= 1000.0f ? juce::String (value / 1000.0f, value < 10000.0f && std::fmod (value, 1000.0f) > 1.0f ? 1 : 0) + " kHz" : juce::String (juce::roundToInt (value)) + " Hz";
    if (info.unit == Unit::seconds) return juce::String (value, value < 10.0f ? 1 : 0) + " seconds";
    return brief;
}

/** "Echo time" without the "Echo". */
juce::String settingName (const engine::ParamInfo& info)
{
    const auto name = juce::String (info.name.data(), info.name.size()).fromFirstOccurrenceOf (" ", false, false);
    return name.substring (0, 1).toUpperCase() + name.substring (1);
}

void addChoices (juce::PopupMenu& menu, Source& source, engine::ParamId id)
{
    const auto& info = engine::infoFor (id);
    const float now = source.snapshot().value (id);
    for (const float choice : choicesFor (info.id, info))
        menu.addItem (longSettingText (id, choice), true, std::abs (now - choice) <= 0.001f * juce::jmax (1.0f, choice), [&source, id, choice] { source.set (id, choice); });
}

juce::PopupMenu stemsMenu (Source& source, engine::ParamId id)
{
    juce::PopupMenu menu;
    const int now = juce::roundToInt (source.snapshot().value (id));
    menu.addItem ("Everything", true, now == allStems, [&source, id] { source.set (id, (float) allStems); });
    menu.addSeparator();
    constexpr std::array stems { "Drums", "Bass", "Melody", "Vocals" };
    for (int s = 0; s < numStems; ++s)
    {
        // From everything, the first choice is that stem alone. After that each one joins or leaves.
        const int bit = 1 << s, next = now == allStems ? bit : now ^ bit;
        menu.addItem (stems[(std::size_t) s], true, now != allStems && (now & bit) != 0, [&source, id, next] { source.set (id, (float) (next == 0 ? (int) allStems : next)); });
    }
    return menu;
}
}

juce::String nameFor (Fx f)                             { return names[(std::size_t) f]; }

engine::ParamId mainSettingOf (int deck, Fx f)          { return engine::fxSetting (deck, f, 0); }

juce::String shortSettingText (engine::ParamId id, float value)
{
    switch (engine::infoFor (id).unit)
    {
        case Unit::beats:       return fraction (value);
        case Unit::seconds:     return juce::String (value, value < 10.0f && std::fmod (value, 1.0f) > 0.05f ? 1 : 0) + "s";
        case Unit::hertz:       return value >= 1000.0f ? juce::String (juce::roundToInt (value / 1000.0f)) + "k" : juce::String (juce::roundToInt (value));
        case Unit::percent:     return juce::String (juce::roundToInt (value * 100.0f)) + "%";
        default:                return juce::String (juce::roundToInt (value));
    }
}

juce::PopupMenu effectMenu (Source& source, int deck, Fx fx, std::function<void (Fx)> onChoose)
{
    juce::PopupMenu menu;
    const auto first = mainSettingOf (deck, fx);
    menu.addSectionHeader (nameFor (fx) + ", " + settingName (engine::infoFor (first)).toLowerCase());
    addChoices (menu, source, first);
    menu.addSeparator();

    for (int s = 1; s < engine::numFxSettings; ++s)
    {
        const auto id = engine::fxSetting (deck, fx, s);
        juce::PopupMenu choices;
        addChoices (choices, source, id);
        menu.addSubMenu (settingName (engine::infoFor (id)), choices);
    }
    if (fx != Fx::noise) menu.addSubMenu ("What it takes", stemsMenu (source, engine::fxStems (deck, fx)));

    menu.addSeparator();
    juce::PopupMenu others;
    for (int f = 0; f < engine::numFx; ++f)
        others.addItem (nameFor ((Fx) f), true, (Fx) f == fx, [onChoose, f] { onChoose ((Fx) f); });
    menu.addSubMenu ("Another effect here", others);
    return menu;
}
}
