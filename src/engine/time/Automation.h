#pragma once

#include "engine/core/Ramp.h"
#include "engine/mixer/Mixer.h"
#include "engine/time/PlanView.h"

namespace spritz::engine
{
/** What every parameter is: the plan's lanes, or a hand that holds it. Whatever changes from one to
    the other glides. */
class Automation
{
public:
    explicit Automation (double sampleRate);

    /** After the view has changed its current plan. */
    void planSwitched (const PlanView&);
    /** Forgets every glide, for a start somewhere else. */
    void restart()                                      { isFresh = true; }

    void set (ParamId, float value, double glideSeconds);
    void release (ParamId, double glideSeconds);

    /** The way of every parameter through a quantum between two frames of the plan. */
    void render (double planStart, double planEnd, ParamBlock&) noexcept;

    /** What it will be then, as far as is known now. */
    float valueAt (ParamId, const PlanView&, double planFrame) const;

    float current (ParamId p) const                     { return slots[indexOf (p)].last; }
    bool isHeld (ParamId p) const                       { return slots[indexOf (p)].isHeld; }

private:
    static constexpr std::size_t numSlots = (std::size_t) (maxDecks * numDeckParams + numMasterParams);

    struct Slot
    {
        const Lane* lane = nullptr;
        float defaultValue = 0, min = 0, max = 1, glideFrames = 0;
        float hand = 0, last = 0;
        bool isHeld = false;
        Ramp correction;                                // from where it came to where it belongs
    };

    static std::size_t indexOf (ParamId p)
    {
        return p.isMaster() ? (std::size_t) (maxDecks * numDeckParams) + p.index : (std::size_t) p.scope * (std::size_t) numDeckParams + p.index;
    }

    static bool exists (ParamId p)                      { return p.isMaster() ? p.index < numMasterParams : p.scope < maxDecks && p.index < numDeckParams; }
    static float target (const Slot&, double planFrame);
    void glideFrom (Slot&, float value, double frames) const;

    std::array<Slot, numSlots> slots;
    double sampleRate, planFrame = 0;
    bool isFresh = true;
};
}
