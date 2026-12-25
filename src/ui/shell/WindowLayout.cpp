#include "WindowLayout.h"

namespace spritz::ui
{
WindowLayout WindowLayout::make (juce::Rectangle<int> window, const Wishes& wishes)
{
    WindowLayout l;
    const bool isTall = window.getHeight() >= 1000, isLarge = window.getWidth() >= 1700;
    auto area = window;
    l.topBar = area.removeFromTop (size::topBar);
    if (wishes.hasNotice) l.notice = area.removeFromTop (size::noticeBar);
    l.hintBar = area.removeFromBottom (size::hintBar);
    area.removeFromTop (size::gutter);
    area.reduce (size::gutter, 0);
    area.removeFromBottom (size::gutter);

    int strip = size::setStrip;
    int waves = wishes.waves > 0 ? juce::jlimit (leastWaves, mostWaves, wishes.waves) : wishes.hasFourDecks || isTall ? 218 : 196;
    const int leastDecks = wishes.hasFourDecks ? 2 * 122 + size::gutter : 214;
    int decks = wishes.isLibraryBig ? miniDeck
              : wishes.decks > 0    ? juce::jlimit (leastDecks, 460, wishes.decks)
              : wishes.hasFourDecks ? (isTall ? 357 : 301) : (isTall ? 300 : 272);

    // Everything that a taller window has goes to the library, and what a lower one lacks is taken in this order.
    int lacking = strip + waves + decks + 3 * size::gutter + leastLibrary - area.getHeight();
    const auto take = [&lacking] (int& from, int least)
    {
        const int by = juce::jlimit (0, juce::jmax (0, from - least), lacking);
        from -= by;
        lacking -= by;
    };

    const bool isCramped = window.getHeight() < 860;
    if (! wishes.isLibraryBig && ! wishes.hasFourDecks && isCramped && lacking > -lowestRow * 2)
    {
        l.showsLowestRow = false;
        decks -= lowestRow;
        lacking -= lowestRow;
    }
    if (lacking > 0)
    {
        lacking -= strip - size::setStripLow;
        strip = size::setStripLow;
    }
    take (waves, leastWaves);
    if (! wishes.isLibraryBig) take (decks, leastDecks);

    l.setStrip = area.removeFromTop (strip);
    area.removeFromTop (size::gutter);
    l.waves = area.removeFromTop (waves);
    area.removeFromTop (size::gutter);
    auto middle = area.removeFromTop (decks);
    area.removeFromTop (size::gutter);

    if (wishes.isLibraryBig)
    {
        const int count = wishes.hasFourDecks ? 4 : 2;
        const auto edge = [&] (int i) { return middle.getX() + (middle.getWidth() + size::gutter) * i / count; };

        // Side by side in the order of the mixer.
        constexpr std::array order { 2, 0, 1, 3 };
        for (int i = 0; i < count; ++i)
            l.decks[(std::size_t) (count == 2 ? i : order[(std::size_t) i])] = { edge (i), middle.getY(), edge (i + 1) - size::gutter - edge (i), middle.getHeight() };
    }
    else
    {
        const int mixer = wishes.hasFourDecks || isLarge ? 300 : 240;
        const int side = (middle.getWidth() - mixer - 2 * size::gutter) / 2;
        auto left = middle.removeFromLeft (side), right = middle.removeFromRight (side);
        l.mixer = middle.reduced (size::gutter, 0);
        if (wishes.hasFourDecks)
        {
            const int upper = (decks - size::gutter) / 2;
            l.decks[0] = left.removeFromTop (upper);
            l.decks[1] = right.removeFromTop (upper);
            l.decks[2] = left.withTrimmedTop (size::gutter);
            l.decks[3] = right.withTrimmedTop (size::gutter);
        }
        else
        {
            l.decks[0] = left;
            l.decks[1] = right;
        }
    }

    l.treeWidth = isLarge ? 220 : 180;
    if (wishes.showsNext)
    {
        l.next = area.removeFromRight (window.getWidth() >= 2560 ? 400 : isLarge ? 340 : 300);
        area.removeFromRight (size::gutter);
    }
    l.library = area;
    return l;
}
}
