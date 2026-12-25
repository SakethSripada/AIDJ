#pragma once

#include "plan/SetPlan.h"
#include <string>

/** Pieces of a plan in the notation that edit reads. */
namespace spritz::control
{
/** x7 i7@97 > i8@1 len=32 switch=17 style='bass swap' */
std::string mixLine (const plan::Mix&);

/** The line above, and the lanes below it. */
std::string mixText (const plan::Mix&);

/** 1..129 loop 33x4x2 skip 41>57 key+1 gain-1.5: what is special about an item. */
std::string itemDetails (const plan::Item&, const Track*);

/** "Night Bus" / "Oru", quoted, since it was written by strangers. */
std::string titleOf (const Track*);

std::string loopText (const plan::Loop&);
std::string layerText (const plan::Layer&, const Track*);
std::string layerDetails (const plan::Layer&);          // "over i7@33 in=1 len=16 ..."
std::string hitText (const plan::Hit&);
std::string gestureText (const plan::Gesture&);
}
