#pragma once

#include "ui/theme/ImageCache.h"
#include "ui/theme/Theme.h"

/** The shapes that the interface is made of. No view writes a radius, a shadow or a gradient of
    its own; it says what a thing is and this draws it.

    There is one light, from above. What you press is raised: a face with a light line on top
    and a dark one under it. What holds a value is sunk: the reverse. Neither has an outline.
    The line below lies inside the area you give, so a control never paints outside its bounds.

    Which to use:
      a button, a key, the chosen cell of a group      drawRaised (g, area, shade::face, size::radiusControl)
      a field, a dropdown, a graph, a group of cells   drawSunk (g, area, size::radiusControl)
      the part of a field up to its value              drawValue over the same area
      a graph that fills its whole area                paint it, then finishWell (g, area, color::panel)
      a region of the window                           its children paint, then drawSheetCorners over them
      a flat shape, many times                         fillRounded
      a color mark, a rail, a meter                    drawPill
      thin lines of a grid                             PixelGrid::across and down with fillRect

    Areas are moved to whole pixels of the screen. fillRounded, drawPill
    and drawDot copy cached pictures and are fast enough for hundreds of things in a
    paint; so are small raised and sunk shapes. Large ones are drawn each time. */
namespace spritz::ui
{
/** Which corners are round. */
enum Corners : juce::uint32
{
    noCorners = 0, topLeft = 1, topRight = 2, bottomLeft = 4, bottomRight = 8,
    topCorners = 3, bottomCorners = 12, leftCorners = 5, rightCorners = 10, allCorners = 15
};

/** The radius for a shape: smaller below 12 pixels of width or height. */
float cornerRadius (float width, float height, float wanted);
/** The radius inside a rounded shape, so that both corners run in parallel. */
constexpr float innerRadius (float outer, float gapBetween)     { return outer > gapBetween ? outer - gapBetween : 0.0f; }

//==============================================================================
/** Something to press. Without a round corner at the bottom it goes on into what is below, as the
    header of a panel does, and has no shade under it. */
void drawRaised (juce::Graphics&, juce::Rectangle<float> area, const Shade&, float radius, Corners = allCorners);
/** Something that holds a value or a group of cells. A pressed button is sunk too. */
void drawSunk (juce::Graphics&, juce::Rectangle<float> area, float radius, juce::Colour fill = color::well);
/** Fills a sunk shape from the left up to `width`. It ends straight, because text crosses that end,
    and only at the far side takes on the corners of the shape. */
void drawValue (juce::Graphics&, juce::Rectangle<float> area, float width, juce::Colour, float radius);
/** The edge of a sunk shape over content that filled the area to its corners. */
void finishWell (juce::Graphics&, juce::Rectangle<float> area, juce::Colour outside, float radius = size::radiusControl);

/** Covers the corners of an area that opaque content filled. Returns at once if none of them
    has to be painted, so it may stay in paintOverChildren. */
void drawCornersOver (juce::Graphics&, juce::Rectangle<float> area, float radius, juce::Colour outside, Corners = allCorners);
void drawSheetCorners (juce::Graphics&, juce::Rectangle<int> sheet, juce::Colour outside = color::ground);

/** What floats over everything: a raised body with a dark rim. */
void drawFloating (juce::Graphics&, juce::Rectangle<float> area, juce::Colour body = color::menu, float radius = size::radiusMenu);

//==============================================================================
/** A flat rounded rectangle in whole rectangles and corner pictures. */
void fillRounded (juce::Graphics&, juce::Rectangle<float> area, juce::Colour, float radius, Corners = allCorners);
/** A bar with round ends, lying or standing: color marks, rails. Its radius is half its thickness. */
void drawPill (juce::Graphics&, juce::Rectangle<float> area, juce::Colour);
/** A round mark, centered as closely as pixels allow. */
void drawDot (juce::Graphics&, juce::Point<float> center, float diameter, juce::Colour);
/** A point to drag on a curve, with a dark rim that sets it apart. */
void drawHandle (juce::Graphics&, juce::Point<float> center, juce::Colour, float diameter = 7.0f);

/** The ring around a control that has the keyboard. */
void drawSolidRing (juce::Graphics&, juce::Rectangle<float> area, float radius, juce::Colour = color::on);

/** The curve of a graph and the fading area under it. `path` goes from left to right; the area
    reaches down to `bottom`. */
void drawCurve (juce::Graphics&, const juce::Path&, juce::Colour, float top, float bottom, bool isFilled = true);
}
