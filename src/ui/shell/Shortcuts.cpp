#include "Shortcuts.h"

namespace spritz::ui
{
const std::vector<Shortcut>& allShortcuts()
{
    using Key = juce::KeyPress;
    const auto shift = juce::ModifierKeys (juce::ModifierKeys::shiftModifier), command = juce::ModifierKeys (juce::ModifierKeys::commandModifier);

    static const auto shortcuts = [&]
    {
        std::vector<Shortcut> all {
            { Action::play, 0, Key (Key::spaceKey), "Play or pause" },
            { Action::play, 1, Key ('w'), "Play or pause" },
            { Action::cue, 0, Key ('q'), "Cue", true },
            { Action::sync, 0, Key ('e'), "Sync" },
            { Action::loop, 0, Key ('l'), "Loop" },
            { Action::loopHalve, 0, Key ('['), "Half the loop" },
            { Action::loopDouble, 0, Key (']'), "Double the loop" },
            { Action::loopIn, 0, Key ('i'), "Loop in" },
            { Action::loopOut, 0, Key ('o'), "Loop out" },
            { Action::reloop, 0, Key ('u'), "Reloop" },
            { Action::headphones, 0, Key ('h'), "Headphones" },
            { Action::nudgeBack, 0, Key (','), "Nudge back", true },
            { Action::nudgeForward, 0, Key ('.'), "Nudge forward", true },
            { Action::loadLeft, 0, Key (Key::leftKey, shift, 0), "Load on the left" },
            { Action::loadRight, 0, Key (Key::rightKey, shift, 0), "Load on the right" },
            { Action::rowUp, 0, Key (Key::upKey), "Track above", false, true },
            { Action::rowDown, 0, Key (Key::downKey), "Track below", false, true },
            { Action::extendUp, 0, Key (Key::upKey, shift, 0), "Select upward", false, true },
            { Action::extendDown, 0, Key (Key::downKey, shift, 0), "Select downward", false, true },
            { Action::pageUp, 0, Key (Key::pageUpKey), "Page up", false, true },
            { Action::pageDown, 0, Key (Key::pageDownKey), "Page down", false, true },
            { Action::selectAll, 0, Key ('a', command, 0), "Select all tracks" },
            { Action::search, 0, Key ('f', command, 0), "Search" },
            { Action::rename, 0, Key (Key::F2Key), "Rename" },
            { Action::removeRows, 0, Key (Key::deleteKey), "Take out of the crate" },
            { Action::removeRows, 1, Key (Key::backspaceKey), "Take out of the crate" },
            { Action::loadFree, 0, Key (Key::returnKey), "Load where it is free" },
            { Action::preview, 0, Key ('p'), "Listen to the track in the headphones" },
            { Action::trackInfo, 0, Key ('i', command, 0), "Track info" },
            { Action::editGrid, 0, Key ('g'), "Edit the beat grid" },
            { Action::tap, 0, Key ('b'), "Tap the beat" },
            { Action::bigLibrary, 0, Key (Key::tabKey), "Big library" },
            { Action::fourDecks, 0, Key ('4', command, 0), "Two or four decks" },
            { Action::zoomOut, 0, Key ('-'), "Zoom out", false, true },
            { Action::zoomIn, 0, Key ('='), "Zoom in", false, true },
            { Action::handOver, 0, Key ('t'), "Take over or give back" },
            { Action::undo, 0, Key ('z', command, 0), "Undo the last change of the set" },
            { Action::microphone, 0, Key ('m'), "Microphone" },
            { Action::record, 0, Key ('r', command, 0), "Record" },
            { Action::cancel, 0, Key (Key::escapeKey), "Cancel" },
        };

        for (int d = 0; d < 4; ++d) all.push_back ({ Action::focusDeck, d, Key ('1' + d), "Choose the deck", false });
        constexpr const char* pads = "asdfzxcv";
        for (int i = 0; i < 8; ++i) all.push_back ({ Action::pad, i, Key (pads[i]), "Pad", true });
        return all;
    }();

    return shortcuts;
}

const Shortcut* findShortcut (const juce::KeyPress& key)
{
    const auto lower = [] (int code) { return code >= 'A' && code <= 'Z' ? code + 32 : code; };
    const auto mods = key.getModifiers().withoutMouseButtons();

    // The plus sign is on the key of the equals sign on most keyboards, with or without Shift.
    if (key.getTextCharacter() == '+' && ! mods.isCommandDown()) return findShortcut (juce::KeyPress ('='));
    for (auto& s : allShortcuts())
        if (lower (s.key.getKeyCode()) == lower (key.getKeyCode()) && s.key.getModifiers() == mods) return &s;
    return nullptr;
}

juce::String shortcutText (Action a, int argument)
{
    for (auto& s : allShortcuts())
        if (s.action == a && s.argument == argument)
        {
            const auto text = s.key.getTextDescription();
            return text.substring (0, 1).toUpperCase() + text.substring (1);
        }
    return {};
}
}
