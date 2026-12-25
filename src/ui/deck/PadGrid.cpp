#include "PadGrid.h"
#include "ui/deck/CueMenu.h"
#include "ui/support/Format.h"

namespace spritz::ui
{
using Action = booth::Button;

namespace
{
constexpr int tabsHeight = 20, padGap = 4;
constexpr std::array jumps { 1, 2, 4, 8, 16, 32 };      // beats; two rows of four take back and forward
constexpr int firstLoop = -2, firstRoll = -3;           // powers of two

struct MoreButton { Action button; const char *name, *hint; };
constexpr std::array<MoreButton, PadGrid::count> more {{ { Action::slip, "Slip", "Slip: the track goes on silently under loops and scratches" }, { Action::keyLock, "Key lock", "Key lock: tempo changes leave the pitch alone" },
                                                         { Action::quantize, "Quantize", "Quantize: cues and loops land on the beat" }, { Action::keySync, "Key sync", "Key sync: shift the key to fit what is playing" },
                                                         { Action::reverse, "Reverse", "Reverse, as long as it is held" }, { Action::brake, "Brake", "Brake: stop like a turntable" },
                                                         { Action::keyDown, "Key \xe2\x88\x92", "Key down a semitone" }, { Action::keyUp, "Key +", "Key up a semitone" } }};

/** For the booth, 0 means the size that is set, and one beat has a number of its own. */
int argumentFor (int power) { return power == 0 ? booth::oneBeat : power; }

/** The size of jump on a pad: the upper row goes back, the lower forward. */
int jumpOf (int pad)        { return jumps[(std::size_t) (pad % 4) + 2]; }
}

PadGrid::PadGrid (Source& s, int d) : source (s), deck (d)
{
    setTitle ("Pads of deck " + juce::String (d + 1));
    addAndMakeVisible (tabs);
    tabs.setGap (10);
    tabs.onChange = [this] (int i) { mode = (Mode) i; frame(); };
}

void PadGrid::setMode (Mode m)      { tabs.setSelected ((int) m); mode = m; frame(); }

void PadGrid::setCompact (bool c)
{
    isCompact = c;
    tabs.setVisible (! c);
    if (c) setMode (Mode::hotCue);
    resized();
}

void PadGrid::resized()             { tabs.setBounds (getLocalBounds().removeFromTop (tabsHeight)); }

juce::Rectangle<int> PadGrid::padArea (int i) const
{
    const auto area = isCompact ? getLocalBounds() : getLocalBounds().withTrimmedTop (tabsHeight + 6);
    const int columns = isCompact ? count : count / 2, rows = count / columns;
    const auto edge = [] (int whole, int parts, int n) { return (whole + padGap) * n / parts; };
    const int column = i % columns, row = i / columns;
    return juce::Rectangle<int>::leftTopRightBottom (area.getX() + edge (area.getWidth(), columns, column), area.getY() + edge (area.getHeight(), rows, row),
                                                     area.getX() + edge (area.getWidth(), columns, column + 1) - padGap, area.getY() + edge (area.getHeight(), rows, row + 1) - padGap);
}

int PadGrid::padAt (juce::Point<int> p) const
{
    for (int i = 0; i < count; ++i) if (padArea (i).contains (p)) return i;
    return -1;
}

PadGrid::Pad PadGrid::read (int i) const
{
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    const auto& status = source.deck (deck);
    Pad pad;
    if (status.track == nullptr)
    {
        if (mode == Mode::hotCue) pad.mark = letterOf (i);
        return pad;
    }

    switch (mode)
    {
        case Mode::hotCue:
            pad.mark = letterOf (i);
            if (const auto* cue = cueIn (status.track, i))
            {
                pad.isSet = true;
                pad.edge = colorOf (*cue);
                pad.name = cue->name.empty() ? timeText (cue->seconds) : juce::String (cue->name);
            }
            break;

        case Mode::loop:
        case Mode::roll:
        {
            const int power = i + (mode == Mode::loop ? firstLoop : firstRoll);
            pad.mark = shortBeatsText (power);
            pad.name = power > 0 ? "beats" : "beat";
            pad.isSet = true;
            pad.isOn = state.loopBeats > 0.0 && std::abs (state.loopBeats - booth::beatsOf (power)) < 0.01 && (mode == Mode::loop || held == i);
            break;
        }

        case Mode::jump:
            pad.mark = (i < 4 ? minus() : juce::String ("+")) + juce::String (jumpOf (i));
            pad.name = "beats";
            pad.isSet = true;
            break;

        case Mode::more:
            pad.name = more[(std::size_t) i].name;
            pad.isSet = true;
            pad.isOn = (i == 0 && state.slip) || (i == 1 && state.keyLock) || (i == 2 && status.quantize);
            break;
    }

    return pad;
}

void PadGrid::frame()
{
    for (int i = 0; i < count; ++i)
        if (auto now = read (i); now != pads[(std::size_t) i])
        {
            pads[(std::size_t) i] = std::move (now);
            repaint (padArea (i));
        }
}

void PadGrid::paint (juce::Graphics& g)
{
    for (int i = 0; i < count; ++i)
    {
        const auto& pad = pads[(std::size_t) i];
        const auto area = padArea (i);
        const bool isHeld = held == i, isHovered = hovered == i;

        if (pad.isOn)                                       drawRaised (g, area.toFloat(), shade::onFace, size::radiusControl);
        else if (isHeld && ! pad.edge.isTransparent())      drawRaised (g, area.toFloat(), shade::of (pad.edge), size::radiusControl);
        else if (isHeld)                                    drawSunk (g, area.toFloat(), size::radiusControl, shade::facePress.top);
        else if (pad.isSet)                                 drawRaised (g, area.toFloat(), isHovered ? shade::faceHover : shade::face, size::radiusControl);
        else                                                fillRounded (g, area.toFloat(), isHovered ? color::rowHover : color::canvas, size::radiusControl);

        const bool isDark = pad.isOn || (isHeld && ! pad.edge.isTransparent());
        if (! pad.edge.isTransparent() && ! isHeld) fillRounded (g, area.toFloat().withWidth (3.0f).withTrimmedBottom (1.0f), pad.edge, size::radiusControl, leftCorners);

        auto text = area.withTrimmedLeft (8).withTrimmedRight (4);
        g.setColour (isDark ? color::ink : pad.isSet ? color::text : color::textOff);

        if (isCompact || area.getHeight() < 34)
        {
            drawText (g, pad.mark.isEmpty() ? pad.name : pad.mark, TextStyle::label, area, juce::Justification::centred);
            continue;
        }

        if (pad.mark.isEmpty()) { drawText (g, pad.name, TextStyle::label, area, juce::Justification::centred); continue; }
        drawText (g, pad.mark, TextStyle::label, text.removeFromTop (juce::jmin (20, area.getHeight() / 2)));
        g.setColour (isDark ? color::ink : color::text2);
        drawText (g, pad.name, TextStyle::small, text.removeFromBottom (juce::jmin (19, area.getHeight() / 2)));
    }
}

//==============================================================================
void PadGrid::press (int i)
{
    held = i;
    repaint();

    switch (mode)
    {
        case Mode::hotCue:  source.press (deck, Action::hotCue, i); break;
        case Mode::loop:    source.press (deck, Action::loop, argumentFor (i + firstLoop)); break;
        case Mode::roll:    source.press (deck, Action::roll, argumentFor (i + firstRoll)); break;
        case Mode::jump:    source.press (deck, i < 4 ? Action::jumpBack : Action::jumpForward, jumpOf (i)); break;
        case Mode::more:    source.press (deck, more[(std::size_t) i].button); break;
    }
}

void PadGrid::release (int i)
{
    if (held != i) return;
    held = -1;
    repaint();

    switch (mode)
    {
        case Mode::hotCue:  source.release (deck, Action::hotCue, i); break;
        case Mode::loop:    source.release (deck, Action::loop, argumentFor (i + firstLoop)); break;
        case Mode::roll:    source.release (deck, Action::roll, argumentFor (i + firstRoll)); break;
        case Mode::jump:    source.release (deck, i < 4 ? Action::jumpBack : Action::jumpForward, jumpOf (i)); break;
        case Mode::more:    source.release (deck, more[(std::size_t) i].button); break;
    }
}

void PadGrid::mouseDown (const juce::MouseEvent& e)
{
    const int i = padAt (e.getPosition());
    if (i < 0) return;
    if (! e.mods.isPopupMenu())                                                     press (i);
    else if (mode == Mode::hotCue && cueIn (source.deck (deck).track, i) != nullptr) openCueMenu (*this, source, deck, i, localAreaToGlobal (padArea (i)));
}

void PadGrid::mouseUp (const juce::MouseEvent&)             { if (held >= 0) release (held); }
void PadGrid::mouseMove (const juce::MouseEvent& e)         { if (const int i = padAt (e.getPosition()); std::exchange (hovered, i) != i) repaint(); }

Hint PadGrid::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = padAt (p);
    if (i < 0) return { "Pads", {} };
    const auto& pad = pads[(std::size_t) i];

    switch (mode)
    {
        case Mode::hotCue:
            if (! pad.isSet) return { "Cue " + pad.mark + ", empty", { { "Click", "Set it here" } } };
            return { "Cue " + pad.mark + ", " + pad.name, { { "Click", "Jump there" }, { "Right click", "Name, color, delete" } } };
        case Mode::loop:    return { "Loop " + beatsText (i + firstLoop), { { "Click", pad.isOn ? "Leave the loop" : "Loop" } } };
        case Mode::roll:    return { "Roll " + beatsText (i + firstRoll), { { "Hold", "Repeat, then go on where the track would be" } } };
        case Mode::jump:    return { "Jump " + juce::String (jumpOf (i)) + (i < 4 ? " beats back" : " beats forward"), {} };
        case Mode::more:    return { more[(std::size_t) i].hint, {} };
    }
    return {};
}
}
