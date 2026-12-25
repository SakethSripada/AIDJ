#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** What the pointer can do to the thing under it, for the bar at the bottom of the window. */
struct Hint
{
    struct Action { juce::String keys, verb; };

    juce::String subject;
    std::vector<Action> actions;
};

/** A component that explains itself. Canvases answer for the object at the position. */
struct HintSource
{
    virtual ~HintSource() = default;
    virtual Hint hintAt (juce::Point<int> position, juce::ModifierKeys) = 0;
};
}
