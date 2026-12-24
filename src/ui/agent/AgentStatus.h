#pragma once

#include "ui/Source.h"
#include "ui/agent/AgentLine.h"
#include "ui/controls/Button.h"

namespace aidj::ui
{
/** Who plays, what they do now, and the button that hands everything over, one way or the other. */
class AgentStatus final : public juce::Component, public HintSource
{
public:
    AgentStatus (Source&, const PlannedMoves&);

    void frame (double seconds);
    /** What the button does: takes over, gives back, or calls off giving back. */
    void hand();

    void paint (juce::Graphics&) override;
    void resized() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int idealWidth = 380 + 4 + 84;

private:
    Source& source;
    const PlannedMoves& moves;
    AgentLine line;
    int held = 0;
    double changedAt = -10.0;
    Button takeOver { "Take Over", Icon::none, "Take Over", Button::Face::solid };
    Button letGo { "Held controls", Icon::hand, "3 held", Button::Face::ghost };

    juce::Rectangle<int> field() const          { return getLocalBounds().withTrimmedRight (takeOver.isVisible() ? 88 : 0); }
};
}
