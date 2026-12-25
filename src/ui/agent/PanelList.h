#pragma once

#include "ui/agent/PanelRows.h"
#include "ui/support/Hint.h"

namespace spritz::ui
{
/** Rows of the panel with their reasons under them, as high as their text needs. */
class PanelList final : public juce::Component, public HintSource
{
public:
    PanelList();

    void show (std::vector<PanelRow>, const juce::String& whenEmpty);
    const std::vector<PanelRow>& all() const    { return rows; }
    void select (int mix);                      // marks its rows and brings the first into view
    void setLeadWidth (int w)                   { leadWidth = w; }

    std::function<void (const PanelRow&)> onClick;

    void paint (juce::Graphics&) override;
    void resized() override                     { layOut(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { hovered = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<PanelRow> rows;
    std::vector<juce::StringArray> details;     // broken into lines
    std::vector<int> tops;                      // one more than rows
    juce::String emptyText;
    float wheelRest = 0.0f;
    int first = 0;                              // the first row in view
    int hovered = -1, offset = 0, selectedMix = 0, leadWidth = 58;

    void layOut();
    void scrollTo (int row);
    int rowAt (int y) const;
};
}
