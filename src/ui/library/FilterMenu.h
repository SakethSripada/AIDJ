#pragma once

#include "library/Library.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <span>

namespace spritz::ui
{
/** Whether a search already has a condition, such as "energy>=7". */
bool hasCondition (const juce::String& search, const juce::String& condition);

/** The search with the condition, in place of another of the same name. Without it, if it was there. */
juce::String withCondition (const juce::String& search, const juce::String& condition);

/** What plays, for filters that go by it. */
struct Heard { double bpm = 0; std::optional<Key> key; };

/** Common conditions by name. Choosing one hands back the new text of the search, where it can be seen and changed,
    so that the menu also teaches what can be typed. The genres are those of the tracks that are listed. */
juce::PopupMenu filterMenu (const juce::String& search, const Heard&, std::span<const library::Match> listed, std::function<void (juce::String)> onChosen);
}
