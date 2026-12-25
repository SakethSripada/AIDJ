#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <vector>

namespace spritz::ui
{
/** Everything that has a key. */
enum class Action
{
    play, cue, sync, pad, loop, loopHalve, loopDouble, loopIn, loopOut, reloop, headphones, nudgeBack, nudgeForward,       // of the deck that has the focus; pad: which one
    focusDeck, loadLeft, loadRight,
    rowUp, rowDown, extendUp, extendDown, pageUp, pageDown, selectAll, search, rename, removeRows,
    preview, trackInfo, loadFree,
    editGrid, tap, bigLibrary, fourDecks, zoomIn, zoomOut, handOver, undo, microphone, record, cancel
};

struct Shortcut
{
    Action action;
    int argument;
    juce::KeyPress key;
    const char* name;                           // for the list of keys in the settings
    bool isHeld = false;                        // the end of the press matters too
    bool repeats = false;                       // while the key stays down
};

const std::vector<Shortcut>& allShortcuts();
/** The action of a key. Letters mean the same with Caps Lock. */
const Shortcut* findShortcut (const juce::KeyPress&);
/** "Shift+Left" for hints and menus. Empty if it has none. */
juce::String shortcutText (Action, int argument = 0);
}
