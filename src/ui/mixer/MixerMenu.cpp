#include "MixerMenu.h"
#include "ui/theme/Text.h"
#include <cmath>

namespace spritz::ui
{
using engine::DeckParam;
using engine::MasterParam;

namespace
{
float now (Source& s, MasterParam p)            { return s.snapshot().value (engine::masterParam (p)); }

/** An entry that sets one value, ticked while it is that. */
void addValue (juce::PopupMenu& menu, Source& s, const juce::String& name, MasterParam p, float value)
{
    menu.addItem (name, true, std::abs (now (s, p) - value) < 0.01f, [&s, p, value] { s.set (engine::masterParam (p), value); });
}

void resetMixer (Source& s)
{
    for (int d = 0; d < 4; ++d)
    {
        for (const auto p : { DeckParam::trim, DeckParam::low, DeckParam::mid, DeckParam::high })
            s.set (engine::deckParam (d, p), engine::infoFor (engine::deckParam (d, p)).defaultValue);
        for (int f = 0; f < engine::numFx; ++f) s.set (engine::fxAmount (d, (engine::Fx) f), 0.0f);
        for (int stem = 0; stem < numStems; ++stem) s.set (engine::stemGain (d, (Stem) stem), 1.0f);
        s.setFilter (d, 0.0f);
    }
}
}

void switchMicrophone (Source& s, bool on)
{
    // Its level is remembered for as long as the program runs.
    static float level = 1.0f;
    const float gain = now (s, MasterParam::micGain);
    if (gain > 0.0f) level = gain;
    s.set (engine::masterParam (MasterParam::micGain), on ? level : 0.0f);
}

juce::PopupMenu microphoneMenu (Source& s)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Microphone");
    addValue (menu, s, "Off", MasterParam::micGain, 0.0f);
    for (const int db : { -6, 0, 6, 12, 18 }) addValue (menu, s, "On, " + decibelText (db) + " dB", MasterParam::micGain, juce::Decibels::decibelsToGain ((float) db));
    menu.addSectionHeader ("The music, while somebody speaks");
    addValue (menu, s, "Stays as it is", MasterParam::micDuck, 0.0f);
    for (const auto& [name, value] : { std::pair ("6 dB quieter", 0.25f), std::pair ("12 dB quieter", 0.5f), std::pair ("18 dB quieter", 0.75f), std::pair ("24 dB quieter", 1.0f) })
        addValue (menu, s, name, MasterParam::micDuck, value);
    return menu;
}

juce::PopupMenu mixerMenu (Source& s)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Crossfader");
    addValue (menu, s, "Even, as loud in the middle as at the ends", MasterParam::crossfaderCurve, 0.0f);
    addValue (menu, s, "Open, both decks full in the middle", MasterParam::crossfaderCurve, 0.5f);
    addValue (menu, s, "Sharp, for cuts and scratching", MasterParam::crossfaderCurve, 1.0f);
    menu.addSeparator();

    // What each deck is assigned to is what a click on its number changes too.
    const auto side = [&s] (int d) { return s.snapshot().value (engine::deckParam (d, DeckParam::crossfaderSide)); };
    const auto assign = [&] (const char* name, std::array<float, 4> sides)
    {
        bool isSo = true;
        for (int d = 0; d < 4; ++d) isSo = isSo && side (d) == sides[(std::size_t) d];
        menu.addItem (name, true, isSo, [&s, sides] { for (int d = 0; d < 4; ++d) s.set (engine::deckParam (d, DeckParam::crossfaderSide), sides[(std::size_t) d]); });
    };
    assign ("Left decks to right decks", { -1.0f, 1.0f, -1.0f, 1.0f });
    assign ("The other way around", { 1.0f, -1.0f, 1.0f, -1.0f });
    assign ("Off, every deck always open", { 0.0f, 0.0f, 0.0f, 0.0f });

    menu.addSectionHeader ("Headphones");
    const auto split = engine::masterParam (MasterParam::headphoneSplit);
    const bool isSplit = s.snapshot().value (split) > 0.5f;
    menu.addItem ("Cue in the left ear, main in the right", true, isSplit, [&s, split, isSplit] { s.set (split, isSplit ? 0.0f : 1.0f); });
    menu.addSeparator();
    menu.addSubMenu ("Microphone", microphoneMenu (s));
    menu.addItem ("Equalizers, filters, stems and effects to rest", [&s] { resetMixer (s); });
    return menu;
}
}
