#include "TrackDrag.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
void TrackDrag::begin (juce::Component& from, const juce::MouseEvent& e, const juce::String& title, const juce::String& tempo) const
{
    auto* container = juce::DragAndDropContainer::findParentDragContainerFor (&from);
    if (container == nullptr || container->isDragAndDropActive() || tracks.empty()) return;

    constexpr int height = 22, density = 2;
    const int width = juce::jlimit (90, 260, juce::roundToInt (textWidth (title, TextStyle::strong) + textWidth (tempo, TextStyle::body)) + 34);
    const juce::Rectangle<int> area (width, height);
    juce::Image picture (juce::Image::ARGB, width * density, height * density, true);
    juce::Graphics g (picture);
    g.addTransform (juce::AffineTransform::scale ((float) density));
    fillRounded (g, area.toFloat(), color::row.withAlpha (0.92f), size::radiusControl);
    g.setColour (color::text);
    drawText (g, title, TextStyle::strong, area.withTrimmedLeft (8).withTrimmedRight (tempo.isEmpty() ? 8 : 50));
    drawText (g, tempo, TextStyle::body, area.withTrimmedRight (8), juce::Justification::centredRight);

    const juce::Point<int> besidePointer (12, 4);
    container->startDragging (write(), &from, juce::ScaledImage (picture, (double) density), true, &besidePointer, &e.source);
}
}
