#include "ControlRow.h"
#include "ui/support/Format.h"

namespace spritz::ui
{
using Action = booth::Button;

namespace
{
constexpr int groupGap = 14;
constexpr int toggleWidth = 34;

/** Places a group of buttons side by side and takes their room from the left of the row. */
void place (juce::Rectangle<int>& row, std::initializer_list<std::pair<PressButton*, int>> buttons)
{
    for (auto& [button, width] : buttons)
    {
        button->setBounds (row.removeFromLeft (width));
        row.removeFromLeft (size::gap);
    }
    row.removeFromLeft (groupGap - size::gap);
}
}

ControlRow::ControlRow (Source& s, int d)
    : source (s), deck (d),
      loopIn ("Loop in", "In"), loopOut ("Loop out", "Out"), halve ("Half the loop", juce::String (juce::CharPointer_UTF8 ("\xc2\xbd"))), length ("Size of the loop", "4 beats"), twice ("Double the loop", juce::String (juce::CharPointer_UTF8 ("2\xc3\x97"))),
      loop ("Loop", "Loop"), reloop ("Reloop", "Reloop"), slip ("Slip", "Slip"), quantize ("Quantize", "Quant"), keyLock ("Key lock", "Lock"),
      keyDown ("Key down", minus()), key ("Key", "Key"), keyUp ("Key up", "+"), bendDown ("Slower for a moment", {}), bendUp ("Faster for a moment", {})
{
    setTitle ("Loops of deck " + juce::String (d + 1));
    setInterceptsMouseClicks (false, true);
    for (auto* b : all()) addAndMakeVisible (*b);

    const auto wire = [this] (PressButton& b, Action what, const char* hint)
    {
        b.onPress = [this, what] { if (onFocus) onFocus(); source.press (deck, what); };
        b.onRelease = [this, what] { source.release (deck, what); };
        b.setHint (hint);
    };

    wire (loopIn, Action::loopIn, "Loop in: where a loop of your own begins");
    wire (loopOut, Action::loopOut, "Loop out: where it ends, and it repeats from here on");
    wire (halve, Action::loopHalve, "Half the loop");
    wire (twice, Action::loopDouble, "Double the loop");
    wire (loop, Action::loop, "Loop from the last beat, or go on");
    wire (reloop, Action::reloop, "Reloop: back into the last loop, or out of it");
    wire (slip, Action::slip, "Slip: the track goes on silently under loops and scratches");
    wire (quantize, Action::quantize, "Quantize: cues and loops land on the beat");
    wire (keyLock, Action::keyLock, "Key lock: tempo changes leave the pitch alone");
    wire (keyDown, Action::keyDown, "Key down a semitone");
    wire (keyUp, Action::keyUp, "Key up a semitone");
    wire (bendDown, Action::bendDown, "Slower as long as it is held, to line up the beats by ear");
    wire (bendUp, Action::bendUp, "Faster as long as it is held, to line up the beats by ear");

    length.setQuiet (true);
    length.onPress = [this] { openSizes(); };
    length.setHint ("Size of the loop. Click for a list");
    key.setQuiet (true);
    key.onPress = key.onMenu = [this] { openKeys(); };
    key.setHint ("Key shift in semitones. Click to match what plays, or for its own key");
    bendDown.setIcon (Icon::chevronLeft);
    bendUp.setIcon (Icon::chevronRight);
}

std::array<PressButton*, 15> ControlRow::all()
{
    return { &loopIn, &loopOut, &halve, &length, &twice, &loop, &reloop, &slip, &quantize, &keyLock, &keyDown, &key, &keyUp, &bendDown, &bendUp };
}

void ControlRow::setCompact (bool c)
{
    if (std::exchange (isCompact, c) != c) resized();
}

void ControlRow::frame()
{
    const auto& now = source.snapshot();
    const auto& state = now.decks[(std::size_t) deck];
    const auto& status = source.deck (deck);

    loop.setLit (state.loopBeats > 0.0);
    length.setLabel (isCompact ? shortBeatsText (status.loopPower) : beatsText (status.loopPower));
    if (isCompact) return;

    loopIn.setLit (status.loopInSeconds >= 0.0 && status.loopOutSeconds < 0.0 && state.loopBeats <= 0.0);     // it waits for its end
    slip.setLit (state.slip);
    quantize.setLit (status.quantize);
    keyLock.setLit (state.keyLock);

    const int semitones = juce::roundToInt (now.value (engine::deckParam (deck, engine::DeckParam::semitones)));
    key.setLabel (semitones == 0 ? juce::String ("Key") : (semitones > 0 ? juce::String ("+") : minus()) + juce::String (std::abs (semitones)));
}

void ControlRow::resized()
{
    auto row = getLocalBounds();
    for (auto* b : all()) b->setVisible (! isCompact);

    if (isCompact)
    {
        for (auto* b : { &halve, &length, &twice, &loop }) b->setVisible (true);
        loop.setBounds (row.removeFromRight (42));
        row.removeFromRight (size::gap);
        halve.setBounds (row.removeFromLeft (20));
        twice.setBounds (row.removeFromRight (20));
        length.setBounds (row.reduced (2, 0));
        return;
    }

    // From the right, so that the loops get what is left over in a wide window.
    constexpr int keyWidth = 24 + 38 + 24 + 2 * size::gap, bendWidth = 2 * 26 + size::gap;
    auto keys = row.removeFromRight (keyWidth);
    row.removeFromRight (groupGap);
    auto bends = row.removeFromRight (bendWidth);
    row.removeFromRight (groupGap);
    place (keys, { { &keyDown, 24 }, { &key, 38 }, { &keyUp, 24 } });
    place (bends, { { &bendDown, 26 }, { &bendUp, 26 } });

    constexpr int loopWidth = 28 + 30 + 22 + 50 + 22 + 42 + 48 + 6 * size::gap;
    constexpr int togglesWidth = 3 * toggleWidth + 6 + 2 * size::gap;
    const bool hasToggles = row.getWidth() >= loopWidth + groupGap + togglesWidth;
    for (auto* b : { &slip, &quantize, &keyLock }) b->setVisible (hasToggles);
    if (hasToggles)
    {
        auto toggles = row.removeFromRight (togglesWidth);
        row.removeFromRight (groupGap);
        place (toggles, { { &slip, toggleWidth }, { &quantize, toggleWidth + 6 }, { &keyLock, toggleWidth } });
    }

    const int more = juce::jlimit (0, 60, row.getWidth() - loopWidth) / 6;
    place (row, { { &loopIn, 28 + more }, { &loopOut, 30 + more }, { &halve, 22 }, { &length, 50 + 2 * more }, { &twice, 22 }, { &loop, 42 + more }, { &reloop, 48 + more } });
}

void ControlRow::press (Action b)
{
    source.press (deck, b);
    source.release (deck, b);
}

void ControlRow::openSizes()
{
    juce::PopupMenu menu;
    const int now = source.deck (deck).loopPower;
    for (int power = -5; power <= 5; ++power)
        menu.addItem (beatsText (power), true, power == now, [safe = SafePointer (this), power]
        {
            // The booth steps by halves and doubles, so that a loop that is on changes with its length.
            for (int at = safe ? safe->source.deck (safe->deck).loopPower : power; safe && at != power; at += power > at ? 1 : -1)
                safe->press (power > at ? Action::loopDouble : Action::loopHalve);
        });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (length));
}

void ControlRow::openKeys()
{
    juce::PopupMenu menu;
    const auto item = [&] (const char* name, Action b) { menu.addItem (name, [safe = SafePointer (this), b] { if (safe) safe->press (b); }); };
    item ("Match what is playing", Action::keySync);
    item ("Its own key", Action::keyReset);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (key));
}
}
