#pragma once

#include "session/Session.h"
#include <vector>

namespace spritz::ui::demo
{
/** A set of five mixed tracks with an agent at work on it. The plan and its timeline are written by hand here,
    so that the window can be drawn without the compiler of plans. */
std::shared_ptr<session::State> makeSet (const std::vector<std::shared_ptr<Track>>&, bool usesFourDecks);

inline constexpr double bpm = 126.0;
/** The beat at which the next mix begins, and the deck that it goes to. */
inline constexpr double mixBeat = 208 * 4.0;
}
