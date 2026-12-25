#pragma once

#include "ui/theme/Theme.h"

namespace spritz::ui
{
enum class TextStyle
{
    number,                                     // 22, the tempo of a deck
    deck,                                       // 20, its number
    clock,                                      // 17, the top bar
    title,                                      // 15, a track on a deck, times and keys beside it
    body, strong,                               // 12, tables and names
    label,                                      // 11, buttons
    small, smallStrong                          // 10, the smallest there is
};

/** The interface typeface at one of its sizes. */
const juce::Font& fontFor (TextStyle);

float textWidth (const juce::String&, TextStyle);

/** True if drawText shows the whole text in this width, condensed if need be. */
bool textFits (const juce::String&, TextStyle, int width);

/** Draws one line in the current color. Text that is too wide is condensed, then cut with
    an ellipsis, then left out. Laid out text is kept, so repainting costs no shaping. */
void drawText (juce::Graphics&, const juce::String&, TextStyle, juce::Rectangle<int> area,
               juce::Justification = juce::Justification::centredLeft);

/** Breaks a text into lines between words. What doesn't fit in the last one is cut when drawn. */
juce::StringArray wrapText (const juce::String&, TextStyle, int width, int maxLines);

/** One decimal and a real minus sign; the bottom of the range reads as minus infinity. */
juce::String decibelText (double db);
}
