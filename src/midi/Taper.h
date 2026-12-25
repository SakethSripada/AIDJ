#pragma once

#include "engine/Parameters.h"

/** How far a knob is turned for a value. The same ways as those of the knobs in the window (ui/controls/ParamLink),
    so that a knob on the hardware points where the one on the screen does. */
namespace spritz::midi
{
/** Whether the middle of the knob is a place to come back to, such as no change of an equalizer. */
bool hasMiddle (engine::ParamId);
float toValue (engine::ParamId, float position);
float toPosition (engine::ParamId, float value);
}
