#include "engine/time/Automation.h"
#include "engine/time/LaneCurve.h"
#include <algorithm>
#include <cmath>

namespace spritz::engine
{
Automation::Automation (double rate) : sampleRate (rate)
{
    const auto prepare = [this] (ParamId id, const ParamInfo& info)
    {
        auto& slot = slots[indexOf (id)];
        slot.defaultValue = slot.last = info.defaultValue;
        slot.min = info.min;
        slot.max = info.max;
        slot.glideFrames = info.glideSeconds * (float) sampleRate;
    };

    for (int deck = 0; deck < maxDecks; ++deck)
        for (int i = 0; i < numDeckParams; ++i)
            prepare ({ (std::uint8_t) deck, (std::uint8_t) i }, deckParameters()[(std::size_t) i]);

    for (int i = 0; i < numMasterParams; ++i)
        prepare ({ ParamId::masterScope, (std::uint8_t) i }, masterParameters()[(std::size_t) i]);
}

float Automation::target (const Slot& slot, double frame)
{
    if (slot.isHeld) return slot.hand;
    return slot.lane != nullptr ? valueOf (*slot.lane, frame, slot.glideFrames) : slot.defaultValue;
}

void Automation::glideFrom (Slot& slot, float value, double frames) const
{
    // Steps are steps, whoever makes them.
    if (slot.glideFrames == 0) return;
    slot.correction.jumpTo ((double) value - (double) target (slot, planFrame));
    slot.correction.glideTo (0, std::max (frames, (double) slot.glideFrames));
}

void Automation::planSwitched (const PlanView& view)
{
    for (auto& slot : slots) slot.lane = nullptr;

    if (const auto* const plan = view.currentRef().plan())
        for (const auto& lane : plan->lanes)
            if (exists (lane.id) && ! lane.points.empty())
                slots[indexOf (lane.id)].lane = &lane;

    // Usually the new plan has the same value here. If it doesn't, the way there is short.
    for (auto& slot : slots)
    {
        const double wanted = (double) target (slot, planFrame) + slot.correction.value;
        if (! isFresh && ! slot.isHeld && std::abs (wanted - (double) slot.last) > 1.0e-6)
            glideFrom (slot, slot.last, 0);
    }
}

void Automation::set (ParamId id, float value, double glideSeconds)
{
    if (! exists (id) || ! std::isfinite (value)) return;
    auto& slot = slots[indexOf (id)];
    slot.hand = std::clamp (value, slot.min, slot.max);
    slot.isHeld = true;
    glideFrom (slot, slot.last, glideSeconds * sampleRate);
}

void Automation::release (ParamId id, double glideSeconds)
{
    if (! exists (id) || ! isHeld (id)) return;
    auto& slot = slots[indexOf (id)];
    slot.isHeld = false;
    glideFrom (slot, slot.last, glideSeconds * sampleRate);
}

void Automation::render (double planStart, double planEnd, ParamBlock& block) noexcept
{
    const auto next = [&] (Slot& slot) -> ParamBlock::Ramp
    {
        if (slot.glideFrames == 0)
        {
            slot.last = target (slot, planStart);
            return { slot.last, slot.last };
        }

        if (isFresh) slot.correction.jumpTo (0);
        const float start = isFresh ? target (slot, planStart) : slot.last;
        if (slot.correction.isMoving()) slot.correction.advance (quantum);
        slot.last = target (slot, planEnd) + (float) slot.correction.value;
        return { start, slot.last };
    };

    std::size_t i = 0;
    for (auto& deck : block.decks)
        for (auto& ramp : deck)
            ramp = next (slots[i++]);
    for (auto& ramp : block.master)
        ramp = next (slots[i++]);

    isFresh = false;
    planFrame = planEnd;
}

float Automation::valueAt (ParamId id, const PlanView& view, double frame) const
{
    const auto& slot = slots[indexOf (id)];
    if (slot.isHeld || view.at (frame) == nullptr) return target (slot, frame);
    if (view.at (frame) == view.currentRef().plan()) return target (slot, frame);

    for (const auto& lane : view.at (frame)->lanes)
        if (lane.id == id && ! lane.points.empty())
            return valueOf (lane, frame, slot.glideFrames);

    return slot.defaultValue;
}
}
