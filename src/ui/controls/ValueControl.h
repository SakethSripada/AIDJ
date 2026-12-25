#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** What a control edits: its range and how it is written. */
struct ValueSpec
{
    juce::String name;
    juce::NormalisableRange<double> range { 0.0, 1.0 };
    double initial = 0.0;                                               // a double click returns to it
    std::optional<double> other;                                        // where Alt+click goes, such as silence
    juce::String otherName;                                             // what the hint bar calls that
    std::function<juce::String (double)> print = [] (double v)          { return juce::String (v, 2); };
    std::function<std::optional<double> (const juce::String&)> read;    // for typing; plain numbers when empty
    double travel = 200.0;                                              // pixels of drag for the whole range
    std::optional<double> detent;                                       // a value that a drag rests at for a few pixels
};

/** Turns pointer movement into a value. Holding Shift is ten times finer and can change
    during the drag without a jump. */
struct FineDrag
{
    void begin (double startFraction)       { fraction = startFraction; last = 0.0; }

    double move (double distance, bool isFine)
    {
        fraction += (distance - last) * (isFine ? 0.1 : 1.0);
        last = distance;
        return juce::jlimit (0.0, 1.0, fraction);
    }

private:
    double fraction = 0.0, last = 0.0;
};

/** Who has a control. At rest it is nobody's; while the plan moves it, it has the agent's color; a hand
    that touched it keeps it until it is given back. */
enum class Holder { nobody, agent, hand };

/** The behavior that knobs, faders and number fields share: relative drag, wheel, typing,
    reset and arrow keys. Subclasses only draw.

    Every move is reported as begin, some changes, then end. */
class ValueControl : public juce::Component, public HintSource, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit ValueControl (ValueSpec);
    ~ValueControl() override;

    std::function<void()> onBegin;
    std::function<void (double)> onChange;
    std::function<void (bool shouldKeep)> onEnd;
    std::function<void()> onMenu;           // right click

    double getValue() const                 { return value; }
    void setValue (double);                 // for showing what it is now; reports nothing
    const ValueSpec& spec() const           { return details; }
    void rename (const juce::String&);      // what it is called in hints and for screen readers
    void setHolder (Holder h)               { if (std::exchange (holder, h) != h) repaint(); }
    Holder getHolder() const                { return holder; }
    juce::String text() const               { return details.print (value); }
    void showEditor();

    /** A turn of the wheel stays open for a moment. */
    static void finishWheelEdit()           { if (wheelOwner != nullptr) wheelOwner->finishWheel(); }

    /** Takes back the drag that is going on, for Escape. False if there is none. */
    static bool cancelDrag();

    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override         { repaint(); }
    void focusLost (FocusChangeType) override           { repaint(); }
    void enablementChanged() override                   { repaint(); }

protected:
    double fraction() const                 { return details.range.convertTo0to1 (value); }
    double initialFraction() const          { return details.range.convertTo0to1 (details.initial); }
    bool isDragging() const                 { return dragging; }
    void setTravel (int pixels)             { details.travel = pixels; }
    virtual bool dragsHorizontally() const  { return false; }
    virtual juce::Rectangle<int> editorBounds() const   { return getLocalBounds(); }
    virtual TextStyle editorStyle() const               { return TextStyle::body; }

private:
    ValueSpec details;
    double value, valueBeforeDrag = 0.0;
    bool dragging = false, wheeling = false;
    Holder holder = Holder::nobody;
    static inline ValueControl* wheelOwner = nullptr;
    static inline ValueControl* dragOwner = nullptr;
    juce::uint32 enteredAt = 0;
    FineDrag drag;
    std::unique_ptr<juce::TextEditor> editor;
    juce::Component::SafePointer<juce::Component> focusedBefore;

    void change (double);
    void changeOnce (double);
    void step (double fractionBy);
    void finishDrag (bool shouldKeep);
    void finishWheel();
    void timerCallback() override           { finishWheel(); }
    void closeEditor (bool shouldKeep);
};
}
