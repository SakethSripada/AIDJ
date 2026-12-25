#pragma once

#include "ui/Source.h"
#include "ui/controls/PressButton.h"

namespace spritz::ui
{
/** The row of small buttons of a deck: loops at the left, and at the right its key and a push against the beat. Where
    there is room, slip, quantize and key lock stand between them; they are always on the pads and in the menu too. */
class ControlRow final : public juce::Component
{
public:
    ControlRow (Source&, int deck);

    std::function<void()> onFocus;

    /** Only the size of the loop and its switch, for a small deck. */
    void setCompact (bool);
    /** How wide the compact row is. */
    static constexpr int compactWidth = 126;

    void frame();
    void resized() override;

private:
    Source& source;
    const int deck;
    PressButton loopIn, loopOut, halve, length, twice, loop, reloop;
    PressButton slip, quantize, keyLock;
    PressButton keyDown, key, keyUp;
    PressButton bendDown, bendUp;
    bool isCompact = false;

    std::array<PressButton*, 15> all();
    void openSizes();
    void openKeys();
    void press (booth::Button);
};
}
