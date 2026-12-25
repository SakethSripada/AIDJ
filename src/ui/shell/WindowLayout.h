#pragma once

#include "ui/theme/Theme.h"

namespace spritz::ui
{
/** Where the zones of the window are. Only numbers, so that its rules can be tested. */
struct WindowLayout
{
    struct Wishes
    {
        bool hasFourDecks = false, isLibraryBig = false, hasNotice = false, showsNext = true;
        int waves = 0, decks = 0;               // heights by hand, 0 for the usual ones
    };

    juce::Rectangle<int> topBar, notice, setStrip, waves, mixer, library, next, hintBar;
    std::array<juce::Rectangle<int>, 4> decks;  // in the two-deck layout the first two are the slots
    int treeWidth = 180;

    static WindowLayout make (juce::Rectangle<int> window, const Wishes&);

    static constexpr int minWidth = 1280, minHeight = 760;
    static constexpr int leastWaves = 140, mostWaves = 420, miniDeck = 120;
    /** Lower than this, the names of the knobs in the mixer would lie on the knobs below them. */
    static constexpr int leastDecks = 280, mostDecks = 460;
    static constexpr int leastLibrary = 30 + size::tableRow * 6;        // search, header and 5 rows
};
}
