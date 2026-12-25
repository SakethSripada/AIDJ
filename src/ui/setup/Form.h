#pragma once

#include "ui/theme/Text.h"

namespace spritz::ui
{
/** Rows of settings: a label, a control, and under it a note where the choice needs one. */
class Form : public juce::Component
{
public:
    static constexpr int labelWidth = 116, rowGap = 10, noteHeight = 16, maxNoteLines = 3;

    /** Returns the row's index. A width of 0 fills the row. */
    int addRow (const juce::String& label, juce::Component& control, int width = 0, int height = size::controlHeight)
    {
        rows.push_back ({ label, {}, &control, width, height });
        if (control.getTitle().isEmpty()) control.setTitle (label);
        addAndMakeVisible (control);
        return (int) rows.size() - 1;
    }

    /** Breaks between words. As a warning it has another color. */
    void setNote (int row, const juce::String& text, bool isWarning = false)
    {
        auto& r = rows[(std::size_t) row];
        if (r.note == text && r.isWarning == isWarning) return;
        r.note = text;
        r.isWarning = isWarning;
        resized();
        repaint();
    }

    void setRowVisible (int row, bool isVisible)
    {
        auto& r = rows[(std::size_t) row];
        if (std::exchange (r.isShown, isVisible) == isVisible) return;
        r.control->setVisible (isVisible);
        resized();
        repaint();
    }

    void setRowHeight (int row, int height)
    {
        if (std::exchange (rows[(std::size_t) row].height, height) != height) resized();
    }

    void paint (juce::Graphics& g) override
    {
        for (int y = 0; auto& row : rows)
        {
            if (! row.isShown) continue;
            g.setColour (color::text2);
            drawText (g, row.label, TextStyle::body, { 0, y, labelWidth - size::inset, juce::jmin (row.height, size::controlHeight) });

            g.setColour (row.isWarning ? color::warning : color::text3);
            for (auto area = getLocalBounds().withTop (y + row.height + 3).withLeft (labelWidth); auto& line : linesOf (row))
                drawText (g, line, TextStyle::label, area.removeFromTop (noteHeight));

            y += heightOf (row) + rowGap;
        }
    }

    void resized() override
    {
        for (int y = 0; auto& row : rows)
        {
            if (! row.isShown) continue;
            row.control->setBounds (labelWidth, y, row.width > 0 ? row.width : getWidth() - labelWidth, row.height);
            y += heightOf (row) + rowGap;
        }
    }

private:
    struct Row
    {
        juce::String label, note;
        juce::Component* control;
        int width, height;
        bool isWarning = false, isShown = true;
    };

    std::vector<Row> rows;

    juce::StringArray linesOf (const Row& row) const    { return row.note.isEmpty() ? juce::StringArray() : wrapText (row.note, TextStyle::label, juce::jmax (100, getWidth() - labelWidth), maxNoteLines); }
    int heightOf (const Row& row) const                 { const int lines = linesOf (row).size(); return row.height + (lines > 0 ? 3 + noteHeight * lines : 0); }
};
}
