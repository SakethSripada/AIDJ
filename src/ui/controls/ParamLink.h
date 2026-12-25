#pragma once

#include "ui/Source.h"
#include "ui/controls/ValueControl.h"

namespace spritz::ui
{
/** Ties a knob or fader to one parameter of the engine. It shows what the parameter is in every frame, whoever moved
    it: nothing is eased, because the real value is the news. Touching the control takes the parameter in the same
    moment, and a right click gives it back. */
class ParamLink
{
public:
    using Read = std::function<double()>;       // in the unit of the control
    using Write = std::function<void (double)>;

    ParamLink (ValueControl&, Source&, engine::ParamId);
    /** For what isn't one parameter, such as the filter knob. */
    ParamLink (ValueControl&, Source&, std::vector<engine::ParamId>, Read, Write);

    void frame (double seconds);

    bool isHeld() const;
    void giveBack();

private:
    static constexpr double coolsDown = 0.35;       // how long it stays in the agent's color after it has stopped

    ValueControl& control;
    Source& source;
    std::vector<engine::ParamId> params;
    Read read;
    double last = 0.0, movedAt = -100.0;
    bool isFirst = true;
};

/** Ranges of the mixer's controls, whose values are gains. The middle of an equalizer's knob is no change
    and its left end is silence. */
ValueSpec equalizerSpec (const juce::String& name, float most);
ValueSpec trimSpec (const juce::String& name, float most);
ValueSpec volumeSpec (const juce::String& name);
ValueSpec partSpec (const juce::String& name);          // 0 to 1, in percent
ValueSpec filterSpec (const juce::String& name);        // -1 to 1, low-pass on the left

juce::String gainText (double gain);                    // "-3.0 dB"
}
