#pragma once

#include "ui/theme/Text.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** A line to type into that says what it looks for until something is typed, also while it has the keyboard:
    it has that from the start where a list opens to be searched. */
class SearchField final : public juce::TextEditor
{
public:
    SearchField (const juce::String& name, juce::String whenEmpty) : prompt (std::move (whenEmpty))
    {
        setTitle (name);
        setFont (fontFor (TextStyle::body));
        setJustification (juce::Justification::centredLeft);
        setIndents (7, 0);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        juce::TextEditor::paintOverChildren (g);
        if (! isEmpty()) return;
        g.setColour (color::text3);
        drawText (g, prompt, TextStyle::body, getLocalBounds().withTrimmedLeft (getLeftIndent() + 1).withTrimmedRight (4));
    }

private:
    const juce::String prompt;
};
}
