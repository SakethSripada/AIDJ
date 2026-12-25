#pragma once

#include "ui/Source.h"
#include "ui/controls/Fader.h"
#include "ui/controls/Knob.h"
#include "ui/controls/Meter.h"
#include "ui/controls/ParamLink.h"
#include "ui/controls/PressButton.h"

namespace spritz::ui
{
/** A meter that is told the peaks of each block. It repaints when its bar gets longer or shorter by a pixel. */
class LevelMeter final : public juce::Component
{
public:
    explicit LevelMeter (bool vertical = true) : isVertical (vertical) { setInterceptsMouseClicks (false, false); }

    void feed (float peakGain, double seconds);
    void paint (juce::Graphics&) override;

private:
    bool isVertical;
    Ballistics ballistics;
    int drawn = 0, drawnPeak = 0;
};

/** One channel of the mixer: trim, equalizer, filter, fader, level and headphones. */
class ChannelStrip final : public juce::Component, public HintSource
{
public:
    ChannelStrip (Source&, int deck);

    const int deck;

    /** The fader on the left and the knobs on the right, for the channel on the right of two. */
    void setMirrored (bool);
    /** Where the names of the knobs are written, for tests. */
    std::vector<juce::Rectangle<int>> names() const         { std::vector<juce::Rectangle<int>> all; for (auto& r : rows) all.push_back (r.label); return all; }
    void frame (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hoveredKill = nullptr; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    struct Row
    {
        std::unique_ptr<Knob> knob;
        std::unique_ptr<ParamLink> link;
        const char* name;
        bool isHeld = false, isKilled = false;
        juce::Rectangle<int> label {};
        int band = -1;                          // 0 is low. The name of an equalizer band is the switch that cuts it
    };

    Source& source;
    std::vector<Row> rows;
    Fader fader;
    ParamLink faderLink;
    LevelMeter meter;
    PressButton headphones;
    bool isMirrored = false, isFaderHeld = false;
    float side = 0.0f;
    const Row* hoveredKill = nullptr;
    int pressedKill = -1;

    juce::Rectangle<int> numberArea() const     { return getLocalBounds().withHeight (20); }
    juce::Rectangle<int> faderMark() const;
    void openMenu();
};
}
