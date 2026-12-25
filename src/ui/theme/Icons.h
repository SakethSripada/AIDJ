#pragma once

#include "ui/theme/Theme.h"

namespace spritz::ui
{
enum class Icon
{
    none, play, pause, record, loop, undo, search, chevronDown, chevronRight, chevronLeft, folder, waveform, mic, pencil, plus, cross, copy, music, bin,
    link, check, settings, headphones, ellipsis, list, history, sparkle, hand, lock
};

/** Draws an icon as strokes, or filled for transport symbols. Outlines are kept for each size. */
void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float> area, float size, bool filled = false);

/** For menus, which take a Drawable. */
std::unique_ptr<juce::Drawable> iconDrawable (Icon, juce::Colour);
}
