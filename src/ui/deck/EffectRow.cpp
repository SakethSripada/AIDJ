#include "EffectRow.h"
#include "ui/controls/HoldMark.h"

namespace spritz::ui
{
namespace
{
constexpr int gap = 5;
constexpr std::array names { "Echo", "Reverb", "Flanger", "Phaser", "Gate", "Crush", "Roll", "Noise" };
}

EffectRow::EffectRow (Source& s, int d) : source (s), deck (d)
{
    setTitle ("Effects of deck " + juce::String (d + 1));
    shown[0].fx = engine::Fx::echo;
    shown[1].fx = engine::Fx::reverb;
    shown[2].fx = engine::Fx::flanger;
    movedAt.fill (-100.0);
}

juce::Rectangle<int> EffectRow::slotArea (int i) const
{
    const auto edge = [&] (int n) { return (getWidth() + gap) * n / slots; };
    return { edge (i), 0, edge (i + 1) - gap - edge (i), getHeight() };
}

int EffectRow::slotAt (juce::Point<int> p) const
{
    for (int i = 0; i < slots; ++i) if (slotArea (i).contains (p)) return i;
    return -1;
}

juce::Rectangle<int> EffectRow::barArea (int i) const   { return slotArea (i).withTrimmedLeft (56).withTrimmedRight (8); }

void EffectRow::frame (double seconds)
{
    const auto& now = source.snapshot();

    // An effect that is heard but not shown takes the place of one that is silent.
    for (int f = 0; f < engine::numFx; ++f)
    {
        const auto fx = (engine::Fx) f;
        if (now.value (engine::fxAmount (deck, fx)) <= 0.0f || std::any_of (shown.begin(), shown.end(), [&] (auto& s) { return s.fx == fx; })) continue;
        for (int i = slots; --i >= 0;)
            if (shown[(std::size_t) i].amount <= 0.0f) { shown[(std::size_t) i].fx = fx; repaint(); break; }
    }

    for (std::size_t i = 0; i < shown.size(); ++i)
    {
        auto slot = shown[i];
        const auto id = engine::fxAmount (deck, slot.fx);
        slot.amount = now.value (id);
        if (slot.amount != shown[i].amount && ! now.isHeld (id)) movedAt[i] = seconds;
        slot.holder = now.isHeld (id) ? Holder::hand : seconds - movedAt[i] < 0.35 && seconds > 1.0 ? Holder::agent : Holder::nobody;
        if (std::exchange (shown[i], slot) != slot) repaint (slotArea ((int) i));
    }
}

void EffectRow::paint (juce::Graphics& g)
{
    for (int i = 0; i < slots; ++i)
    {
        const auto& slot = shown[(std::size_t) i];
        const auto area = slotArea (i);
        const bool isOn = slot.amount > 0.0f;
        drawSunk (g, area.toFloat(), size::radiusControl, hovered == i ? color::wellHover : color::well);
        g.setColour (isOn ? color::text : color::text3);
        drawText (g, names[(std::size_t) slot.fx], TextStyle::label, area.withTrimmedLeft (8).withRight (barArea (i).getX() - 2));

        const auto bar = barArea (i).withSizeKeepingCentre (barArea (i).getWidth() - (slot.holder == Holder::hand ? 12 : 0), 4).withX (barArea (i).getX()).toFloat();
        fillRounded (g, bar, hovered == i ? color::outline : color::line, 1.0f);
        if (isOn) fillRounded (g, bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, slot.amount)), slot.holder == Holder::agent ? color::agent : slot.holder == Holder::hand ? color::on : color::rail, 1.0f);
        if (slot.holder == Holder::hand) drawHoldMark (g, { (float) area.getRight() - 11.0f, (float) area.getCentreY() });
    }
}

void EffectRow::choose (int i)
{
    juce::PopupMenu menu;
    for (int f = 0; f < engine::numFx; ++f)
        menu.addItem (names[(std::size_t) f], true, shown[(std::size_t) i].fx == (engine::Fx) f, [safe = SafePointer (this), i, f]
        {
            if (safe == nullptr) return;
            auto& slot = safe->shown[(std::size_t) i];
            for (auto& other : safe->shown) if (other.fx == (engine::Fx) f) other.fx = slot.fx;     // they change places
            if (slot.amount > 0.0f) safe->source.set (engine::fxAmount (safe->deck, slot.fx), 0.0f);
            slot.fx = (engine::Fx) f;
            safe->repaint();
        });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (slotArea (i))));
}

void EffectRow::mouseDown (const juce::MouseEvent& e)
{
    pressed = -1;
    const int i = slotAt (e.getPosition());
    if (i < 0) return;
    const auto id = engine::fxAmount (deck, shown[(std::size_t) i].fx);
    if (e.mods.isPopupMenu() && shown[(std::size_t) i].holder == Holder::hand) return source.letGo (id);
    if (e.mods.isPopupMenu() || e.x < barArea (i).getX() - 2) return choose (i);

    // The bar goes to the pointer, because an effect is thrown in and not dialed.
    pressed = i;
    const double part = juce::jlimit (0.0, 1.0, (double) (e.x - barArea (i).getX()) / barArea (i).getWidth());
    drag.begin (part);
    source.set (id, (float) part);
}

void EffectRow::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed < 0) return;
    const double part = drag.move ((e.position.x - e.mouseDownPosition.x) / (double) barArea (pressed).getWidth(), e.mods.isShiftDown());
    source.set (engine::fxAmount (deck, shown[(std::size_t) pressed].fx), (float) part);
}

void EffectRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = slotAt (e.getPosition());
    if (i >= 0 && e.x >= barArea (i).getX()) source.set (engine::fxAmount (deck, shown[(std::size_t) i].fx), 0.0f);
}

void EffectRow::mouseMove (const juce::MouseEvent& e)   { if (const int i = slotAt (e.getPosition()); std::exchange (hovered, i) != i) repaint(); }

Hint EffectRow::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = slotAt (p);
    if (i < 0) return { "Effects", {} };
    const auto& slot = shown[(std::size_t) i];
    if (p.x < barArea (i).getX() - 2) return { juce::String (names[(std::size_t) slot.fx]), { { "Click", "Another effect" } } };
    Hint hint { juce::String (names[(std::size_t) slot.fx]) + " " + juce::String (juce::roundToInt (slot.amount * 100.0f)) + "%", { { "Drag", "How much" }, { "Double click", "Off" } } };
    if (slot.holder == Holder::hand) hint.actions.push_back ({ "Right click", "Held by you. Give it back" });
    return hint;
}
}
