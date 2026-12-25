#include "ValueControl.h"

namespace spritz::ui
{
ValueControl::ValueControl (ValueSpec s) : details (std::move (s)), value (details.initial)
{
    setTitle (details.name);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void ValueControl::rename (const juce::String& name)
{
    details.name = name;
    setTitle (name);
}

ValueControl::~ValueControl()
{
    if (dragOwner == this) dragOwner = nullptr;
    if (wheelOwner == this) wheelOwner = nullptr;
}

bool ValueControl::cancelDrag()
{
    if (dragOwner == nullptr) return false;
    dragOwner->finishDrag (false);
    return true;
}

void ValueControl::setValue (double v)
{
    if (dragging || wheeling || v == value) return;
    value = v;
    repaint();
}

void ValueControl::change (double v)
{
    v = details.range.snapToLegalValue (v);
    if (v == value) return;
    value = v;
    repaint();
    if (onChange) onChange (v);
}

void ValueControl::changeOnce (double v)
{
    finishWheel();
    if (onBegin) onBegin();
    change (v);
    if (onEnd) onEnd (true);
}

void ValueControl::step (double by)
{
    changeOnce (details.range.convertFrom0to1 (juce::jlimit (0.0, 1.0, fraction() + by)));
}

//==============================================================================
void ValueControl::mouseEnter (const juce::MouseEvent&)
{
    enteredAt = juce::Time::getMillisecondCounter();
    repaint();
}

void ValueControl::mouseExit (const juce::MouseEvent&)
{
    finishWheel();
    repaint();
}

void ValueControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        finishWheel();
        if (onMenu) onMenu();
        return;
    }

    if (! isEnabled() || ! e.mods.isLeftButtonDown()) return;
    finishWheel();
    if (e.mods.isAltDown()) return changeOnce (details.other.value_or (details.initial));

    dragging = true;
    dragOwner = this;
    valueBeforeDrag = value;
    drag.begin (fraction());
    if (onBegin) onBegin();
    repaint();
}

void ValueControl::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;

    // The pointer hides and comes back to where it was, so a long drag never runs out of screen.
    e.source.enableUnboundedMouseMovement (true);
    const double distance = dragsHorizontally() ? e.position.x - e.mouseDownPosition.x : e.mouseDownPosition.y - e.position.y;
    const double wanted = drag.move (distance / details.travel, e.mods.isShiftDown());
    const bool rests = details.detent && ! e.mods.isShiftDown() && std::abs (wanted - details.range.convertTo0to1 (*details.detent)) * details.travel < 4.0;
    change (rests ? *details.detent : details.range.convertFrom0to1 (wanted));
}

void ValueControl::mouseUp (const juce::MouseEvent&)            { finishDrag (true); }
void ValueControl::mouseDoubleClick (const juce::MouseEvent& e) { if (isEnabled() && ! e.mods.isAnyModifierKeyDown()) changeOnce (details.initial); }

void ValueControl::finishDrag (bool shouldKeep)
{
    if (! dragging) return;
    dragging = false;
    dragOwner = nullptr;
    if (! shouldKeep) value = valueBeforeDrag;
    repaint();
    if (onEnd) onEnd (shouldKeep);
}

void ValueControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Scrolling a panel must not change the values that pass under the pointer.
    if (! isEnabled() || dragging || juce::Time::getMillisecondCounter() - enteredAt < 150)
        return juce::Component::mouseWheelMove (e, wheel);

    if (! wheeling)
    {
        finishWheelEdit();
        wheeling = true;
        wheelOwner = this;
        if (onBegin) onBegin();
    }

    const double notches = (wheel.isReversed ? -1.0 : 1.0) * (std::abs (wheel.deltaY) > std::abs (wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * 4.0;
    const double by = juce::jmax (0.01, details.range.interval / (details.range.end - details.range.start)) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    change (details.range.convertFrom0to1 (juce::jlimit (0.0, 1.0, fraction() + notches * by)));
    startTimer (400);       // one turn of the wheel is one move
}

void ValueControl::finishWheel()
{
    stopTimer();
    if (wheelOwner == this) wheelOwner = nullptr;
    if (std::exchange (wheeling, false) && onEnd) onEnd (true);
}

bool ValueControl::keyPressed (const juce::KeyPress& key)
{
    if (dragging && key == juce::KeyPress::escapeKey)   { finishDrag (false); return true; }
    if (! hasKeyboardFocus (false) || ! isEnabled())    return false;

    const double by = key.getModifiers().isShiftDown() ? 0.001 : 0.01;
    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey)      step (by);
    else if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey) step (-by);
    else if (code == juce::KeyPress::homeKey)                                   changeOnce (details.range.start);
    else if (code == juce::KeyPress::endKey)                                    changeOnce (details.range.end);
    else if (code == juce::KeyPress::returnKey)                                 showEditor();
    else return false;
    return true;
}

//==============================================================================
void ValueControl::showEditor()
{
    finishDrag (true);
    focusedBefore = juce::Component::getCurrentlyFocusedComponent();
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (fontFor (editorStyle()));
    editor->setJustification (juce::Justification::centred);
    editor->setText (text(), false);
    editor->selectAll();
    editor->onReturnKey = [this] { closeEditor (true); };
    editor->onEscapeKey = [this] { closeEditor (false); };
    editor->onFocusLost = [this] { closeEditor (true); };

    // A small knob has no room for text, so the field may be wider than the control.
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    auto place = editorBounds() + getPosition();
    place = place.withSizeKeepingCentre (juce::jmax (56, place.getWidth()), size::fieldHeight).constrainedWithin (parent->getLocalBounds());
    parent->addAndMakeVisible (*editor);
    editor->setBounds (place);
    editor->grabKeyboardFocus();
}

void ValueControl::closeEditor (bool shouldKeep)
{
    if (editor == nullptr) return;
    const auto typed = editor->getText().replace (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")), "-");

    if (shouldKeep)
    {
        std::optional<double> v;
        if (details.read) v = details.read (typed);
        else if (typed.containsAnyOf ("0123456789")) v = typed.getDoubleValue();
        if (typed.containsIgnoreCase ("inf") || typed.containsChar (0x221e)) v = details.range.start;

        if (! v)
        {
            editor->setColour (juce::TextEditor::focusedOutlineColourId, color::record);
            editor->repaint();
            if (editor->hasKeyboardFocus (false)) return;
        }
        else
        {
            changeOnce (juce::jlimit (details.range.start, details.range.end, *v));
        }
    }

    // The editor is still on the stack when it reports that focus has gone.
    juce::MessageManager::callAsync ([old = std::shared_ptr<juce::TextEditor> (std::move (editor)), before = focusedBefore]() mutable
    {
        const bool hadFocus = old->hasKeyboardFocus (false);
        if (hadFocus && before != nullptr) before->grabKeyboardFocus();
        old.reset();
    });
}

Hint ValueControl::hintAt (juce::Point<int>, juce::ModifierKeys mods)
{
    Hint hint { details.name + ", " + text(), { { "Drag", mods.isShiftDown() ? "Fine" : "Change" } } };
    if (! mods.isShiftDown()) hint.actions.push_back ({ "Shift drag", "Fine" });
    hint.actions.push_back ({ "Double click", "Reset" });
    if (details.other) hint.actions.push_back ({ "Alt click", details.otherName });
    if (holder == Holder::hand) hint.actions.push_back ({ "Right click", "Held by you. Give it back" });
    return hint;
}
}
