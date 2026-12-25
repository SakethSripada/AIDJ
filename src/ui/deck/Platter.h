#pragma once

#include "ui/Source.h"
#include "ui/support/Hint.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** Turns while the deck plays, once every 1.8 s of the track, as a record does. It is there to nudge and to scratch,
    and it counts: the outer ring is how far the track has come, the inner one the four beats of the bar, and in the
    middle are bar and beat, the section, and how many bars are left of it. */
class Platter final : public juce::Component, public HintSource
{
public:
    Platter (Source&, int deck);

    void frame (double sinceLast);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    /** All that is written and drawn, so that a frame without a change paints nothing. */
    struct Shown
    {
        juce::String place, section, next;
        float angle = 0.0f, progress = 0.0f;
        int beat = -1;                          // of the bar, or of the loop
        int parts = 4;
        bool isLoaded = false, isPlaying = false, isNear = false, isLooping = false;
        bool operator== (const Shown&) const = default;
    };

    Source& source;
    const int deck;
    Shown shown;
    bool isScratching = false, isNudging = false;
    double lastAngle = 0.0, turned = 0.0;

    Shown read() const;
    juce::Rectangle<float> disc() const;
    double angleOf (juce::Point<float>) const;
};
}
