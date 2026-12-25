#pragma once

#include "ui/Source.h"

namespace spritz::ui
{
/** The setting of an effect that is changed most while playing: a length for most, a decay for the reverb. */
engine::ParamId mainSettingOf (int deck, engine::Fx);

/** A setting as it is written on a button: "3/4", "2.5s", "7k". */
juce::String shortSettingText (engine::ParamId, float value);

juce::String nameFor (engine::Fx);

/** Everything that an effect of a deck can be set to: its main setting at once, the others and the stems that it
    takes in menus of their own, and at the end another effect in its place. */
juce::PopupMenu effectMenu (Source&, int deck, engine::Fx, std::function<void (engine::Fx)> onChoose);
}
