#include "EffectRow.h"
#include "ui/controls/HoldMark.h"
#include "ui/deck/EffectMenu.h"

namespace spritz::ui
{
namespace
{
constexpr int gap = 5;
constexpr juce::uint32 throwMs = 300;           // held longer than this, an effect goes when its name is let go
}

EffectRow::EffectRow (Source& s, int d) : source (s), deck (d)
{
    setTitle ("Effects of deck " + juce::String (d + 1));
    shown[0].fx = engine::Fx::echo;
    shown[1].fx = engine::Fx::reverb;
    shown[2].fx = engine::Fx::flanger;
    movedAt.fill (-100.0);
    lastAmounts.fill (0.5f);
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

juce::Rectangle<int> EffectRow::nameArea (int i) const      { return slotArea (i).withWidth (54); }
juce::Rectangle<int> EffectRow::settingArea (int i) const   { return slotArea (i).removeFromRight (34); }
juce::Rectangle<int> EffectRow::barArea (int i) const       { return slotArea (i).withLeft (nameArea (i).getRight() + 2).withRight (settingArea (i).getX() - 4); }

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
        slot.setting = now.value (mainSettingOf (deck, slot.fx));
        if (slot.amount > 0.05f) lastAmounts[(std::size_t) slot.fx] = slot.amount;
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
        if (isOn) drawRaised (g, nameArea (i).toFloat(), shade::onFace, size::radiusControl);
        g.setColour (isOn ? color::ink : hovered == i ? color::text : color::text2);
        drawText (g, nameFor (slot.fx), TextStyle::label, nameArea (i).reduced (3, 0), juce::Justification::centred);

        // What it is set to gives way to the hand, which says who holds it.
        if (slot.holder == Holder::hand) drawHoldMark (g, settingArea (i).toFloat().getCentre());
        else
        {
            g.setColour (hovered == i || isOn ? color::text2 : color::text3);
            drawText (g, shortSettingText (mainSettingOf (deck, slot.fx), slot.setting), TextStyle::small, settingArea (i).withTrimmedRight (4), juce::Justification::centred);
        }

        const auto bar = barArea (i).withSizeKeepingCentre (barArea (i).getWidth(), 4).toFloat();
        fillRounded (g, bar, hovered == i ? color::outline : color::line, 1.0f);
        if (isOn) fillRounded (g, bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, slot.amount)), slot.holder == Holder::agent ? color::agent : slot.holder == Holder::hand ? color::on : color::rail, 1.0f);
    }
}

void EffectRow::choose (int i)
{
    const auto put = [safe = SafePointer (this), i] (engine::Fx fx)
    {
        if (safe == nullptr) return;
        auto& slot = safe->shown[(std::size_t) i];
        for (auto& other : safe->shown) if (other.fx == fx) other.fx = slot.fx;     // they change places
        if (slot.amount > 0.0f) safe->source.set (engine::fxAmount (safe->deck, slot.fx), 0.0f);
        slot.fx = fx;
        safe->repaint();
    };
    effectMenu (source, deck, shown[(std::size_t) i].fx, put).showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withTargetScreenArea (localAreaToGlobal (slotArea (i))));
}

void EffectRow::mouseDown (const juce::MouseEvent& e)
{
    pressed = thrown = -1;
    const int i = slotAt (e.getPosition());
    if (i < 0) return;
    const auto& slot = shown[(std::size_t) i];
    const auto id = engine::fxAmount (deck, slot.fx);
    if (slot.holder == Holder::hand && (e.mods.isPopupMenu() || settingArea (i).contains (e.getPosition()))) return source.letGo (id);
    if (e.mods.isPopupMenu() || settingArea (i).contains (e.getPosition())) return choose (i);

    if (nameArea (i).contains (e.getPosition()))
    {
        if (slot.amount > 0.0f) return source.set (id, 0.0f);
        thrown = i;
        thrownAt = juce::Time::getMillisecondCounter();
        return source.set (id, lastAmounts[(std::size_t) slot.fx]);
    }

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

void EffectRow::mouseUp (const juce::MouseEvent&)
{
    pressed = -1;
    if (const int i = std::exchange (thrown, -1); i >= 0 && juce::Time::getMillisecondCounter() - thrownAt > throwMs)
        source.set (engine::fxAmount (deck, shown[(std::size_t) i].fx), 0.0f);
}

void EffectRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = slotAt (e.getPosition());
    if (i >= 0 && barArea (i).contains (e.getPosition())) source.set (engine::fxAmount (deck, shown[(std::size_t) i].fx), 0.0f);
}

void EffectRow::mouseMove (const juce::MouseEvent& e)   { if (const int i = slotAt (e.getPosition()); std::exchange (hovered, i) != i) repaint(); }

Hint EffectRow::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = slotAt (p);
    if (i < 0) return { "Effects", {} };
    const auto& slot = shown[(std::size_t) i];
    const auto name = nameFor (slot.fx);
    if (settingArea (i).contains (p) && slot.holder == Holder::hand) return { name + ", held by you", { { "Click the hand", "Give it back" } } };
    if (settingArea (i).contains (p)) return { name + " " + shortSettingText (mainSettingOf (deck, slot.fx), slot.setting), { { "Click", "Length, sound, stems, another effect" } } };
    if (nameArea (i).contains (p)) return { name + (slot.amount > 0.0f ? ", on" : ", off"), { { "Click", slot.amount > 0.0f ? "Off" : "On" }, { "Hold", "In for as long" }, { "Right click", "Settings" } } };
    Hint hint { name + " " + juce::String (juce::roundToInt (slot.amount * 100.0f)) + "%", { { "Drag", "How much" }, { "Double click", "Off" } } };
    if (slot.holder == Holder::hand) hint.actions.push_back ({ "Right click", "Held by you. Give it back" });
    return hint;
}
}
