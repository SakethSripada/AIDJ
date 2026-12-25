#pragma once

#include "ui/controls/PressButton.h"
#include "ui/mixer/ChannelStrip.h"

namespace spritz::ui
{
/** The mixer between the decks: two channels or four, in the order 3 1 2 4 so that neighbors on the decks are neighbors
    here, and what belongs to no channel in the middle. */
class MixerView final : public juce::Component, public HintSource
{
public:
    explicit MixerView (Source&);

    void setFourDecks (bool);
    ChannelStrip& strip (int deck)              { return *strips[(std::size_t) deck]; }
    /** Where the names of the knobs in the middle are written, for tests. */
    std::vector<juce::Rectangle<int>> names() const         { std::vector<juce::Rectangle<int>> all; for (auto& m : masters) all.push_back (m.label); return all; }
    void frame (double seconds);

    static constexpr int widthForTwo = 240, widthForFour = 320;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override   { return { "Mixer", {} }; }

private:
    struct Master { std::unique_ptr<Knob> knob; std::unique_ptr<ParamLink> link; const char* name; bool isHeld = false; juce::Rectangle<int> label; };

    Source& source;
    std::vector<std::unique_ptr<ChannelStrip>> strips;      // by deck
    std::vector<Master> masters;
    Fader crossfader;
    ParamLink crossfaderLink;
    PressButton microphone { "Microphone", {} }, more { "More of the mixer", {} };
    bool hasFour = false;
};
}
