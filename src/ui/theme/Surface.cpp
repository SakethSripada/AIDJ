#include "Surface.h"

namespace spritz::ui
{
namespace
{
using Kind = ImageCache::Kind;

constexpr float largestCached = 6000.0f;        // square pixels; larger shapes are few and take much memory
constexpr float curveFactor = 0.45f;            // of the control points in JUCE's rounded rectangles

juce::uint32 packed (float f)       { return (juce::uint32) juce::roundToInt (f * 64.0f); }

juce::Path shapeOf (juce::Rectangle<float> r, float radius, juce::uint32 corners)
{
    juce::Path p;
    p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius,
                           (corners & topLeft) != 0, (corners & topRight) != 0, (corners & bottomLeft) != 0, (corners & bottomRight) != 0);
    return p;
}

/** The line that light or shade leaves along the inside of a shape's top. It follows the
    corners and thins out as they turn down. */
juce::Path topLine (juce::Rectangle<float> r, float radius, float thickness, juce::uint32 corners)
{
    const float left = (corners & topLeft) != 0 ? radius : 0.0f, right = (corners & topRight) != 0 ? radius : 0.0f;
    const float x1 = r.getX(), x2 = r.getRight(), y = r.getY(), inner = y + thickness;
    juce::Path p;
    p.startNewSubPath (x1, y + left);
    p.cubicTo (x1, y + left * curveFactor, x1 + left * curveFactor, y, x1 + left, y);
    p.lineTo (x2 - right, y);
    p.cubicTo (x2 - right * curveFactor, y, x2, y + right * curveFactor, x2, y + right);
    p.lineTo (x2, inner + right);
    p.cubicTo (x2, inner + right * curveFactor, x2 - right * curveFactor, inner, x2 - right, inner);
    p.lineTo (x1 + left, inner);
    p.cubicTo (x1 + left * curveFactor, inner, x1, inner + left * curveFactor, x1, inner + left);
    p.closeSubPath();
    return p;
}

/** The foot of a shape one line lower than the body that covers most of it. */
void fillBelow (juce::Graphics& g, juce::Rectangle<float> area, float radius, float line, juce::Colour c, juce::uint32 corners = allCorners)
{
    g.setColour (c);
    g.fillPath (shapeOf (area.withTop (juce::jmax (area.getY(), area.getBottom() - radius - 2.0f * line)), radius, corners & bottomCorners));
}

void setShade (juce::Graphics& g, const Shade& s, juce::Rectangle<float> area)
{
    if (s.top == s.bottom) g.setColour (s.top);
    else                   g.setGradientFill (juce::ColourGradient::vertical (s.top, area.getY(), s.bottom, area.getBottom()));
}

/** A shape too large to copy. A gradient is slow to fill but has only a few tones, so between the
    round ends each tone is a plain rectangle. */
void fillLarge (juce::Graphics& g, const PixelGrid& grid, juce::Rectangle<float> area, const Shade& s, float radius, juce::uint32 corners)
{
    const float side = (float) (int) std::ceil (radius * grid.scale() - 0.01f) / grid.scale();
    setShade (g, s, area);
    if (area.getHeight() < 6.0f * side + 1.0f) return g.fillPath (shapeOf (area, radius, corners));

    g.fillPath (shapeOf (area.withHeight (2.0f * side), radius, corners & topCorners));
    g.fillPath (shapeOf (area.withTop (area.getBottom() - 2.0f * side), radius, corners & bottomCorners));

    const auto middle = area.reduced (0.0f, side);
    const int rows = grid.count (middle.getHeight());
    const auto toneOf = [&] (int row) { return s.top.interpolatedWith (s.bottom, (side + ((float) row + 0.5f) / grid.scale()) / area.getHeight()); };

    for (int from = 0, to = 0; from < rows; from = to)
    {
        const auto tone = toneOf (from);
        while (to < rows && toneOf (to) == tone) ++to;
        g.setColour (tone);
        g.fillRect (middle.withY (middle.getY() + (float) from / grid.scale()).withHeight ((float) (to - from) / grid.scale()));
    }
}

template <class Draw>
void drawMaybeCached (juce::Graphics& g, const PixelGrid& grid, Kind kind, juce::Rectangle<float> area, const ImageCache::Look& look, Draw&& draw)
{
    if (area.isEmpty()) return;
    if (area.getWidth() * area.getHeight() <= largestCached) drawCached (g, grid, kind, area, look, draw);
    else                                                     draw (g, grid.snapped (area));
}

/** Pictures of the four corners of a shape, or of what lies outside of them. */
const ImageCache::Parts& cornersOf (juce::Graphics& target, Kind kind, juce::Colour c, float radius, int side, float scale)
{
    return ImageCache::get().find ({ kind, side, side, scale, { c.getARGB(), packed (radius) } }, [&]
    {
        auto image = ImageCache::blank (target, 2 * side, 2 * side);
        juce::Graphics g (image);
        const auto all = image.getBounds().toFloat();
        auto shape = shapeOf (all, radius, allCorners);

        if (kind == Kind::masks)
        {
            shape.addRectangle (all);
            shape.setUsingNonZeroWinding (false);
        }

        g.setColour (c);
        g.fillPath (shape);
        const auto part = [&] (int x, int y) { return image.getClippedImage ({ x, y, side, side }); };
        return ImageCache::Parts { part (0, 0), part (side, 0), part (0, side), part (side, side) };
    });
}

void copyCorners (juce::Graphics& g, const PixelGrid& grid, const ImageCache::Parts& parts, juce::Rectangle<float> r, float side, juce::uint32 corners)
{
    if ((corners & topLeft) != 0)       copyImage (g, grid, parts[0], r.getTopLeft());
    if ((corners & topRight) != 0)      copyImage (g, grid, parts[1], r.getTopRight().translated (-side, 0.0f));
    if ((corners & bottomLeft) != 0)    copyImage (g, grid, parts[2], r.getBottomLeft().translated (0.0f, -side));
    if ((corners & bottomRight) != 0)   copyImage (g, grid, parts[3], r.getBottomRight().translated (-side, -side));
}

void fillRounded (juce::Graphics& g, const PixelGrid& grid, juce::Rectangle<float> area, juce::Colour c, float wanted, juce::uint32 corners)
{
    const auto r = grid.snapped (area);
    if (r.isEmpty()) return;

    // Each corner needs whole pixels of its own, which limits the radius of the smallest shapes.
    const int most = juce::jmin (grid.count (r.getWidth()), grid.count (r.getHeight())) / 2;
    const auto radius = juce::jmin (wanted * grid.scale(), (float) most);
    const int pixels = juce::jmin (most, (int) std::ceil (radius - 0.01f));
    g.setColour (c);
    if (pixels == 0 || corners == noCorners) return g.fillRect (r);

    const float side = (float) pixels / grid.scale();
    const auto strip = [&] (float y, bool isLeftRound, bool isRightRound)
    {
        const float x = r.getX() + (isLeftRound ? side : 0.0f);
        g.fillRect (juce::Rectangle<float> (x, y, r.getRight() - (isRightRound ? side : 0.0f) - x, side));
    };

    const bool isTopRound = (corners & topCorners) != 0, isBottomRound = (corners & bottomCorners) != 0;
    if (isTopRound)     strip (r.getY(), (corners & topLeft) != 0, (corners & topRight) != 0);
    if (isBottomRound)  strip (r.getBottom() - side, (corners & bottomLeft) != 0, (corners & bottomRight) != 0);
    g.fillRect (r.withTrimmedTop (isTopRound ? side : 0.0f).withTrimmedBottom (isBottomRound ? side : 0.0f));
    copyCorners (g, grid, cornersOf (g, Kind::corners, c, radius, pixels, grid.scale()), r, side, corners);
}

void drawCornersOver (juce::Graphics& g, const PixelGrid& grid, juce::Rectangle<float> r, float radius, juce::Colour outside, juce::uint32 corners)
{
    const int pixels = (int) std::ceil (radius * grid.scale() - 0.01f);
    copyCorners (g, grid, cornersOf (g, Kind::masks, outside, radius * grid.scale(), pixels, grid.scale()), r, (float) pixels / grid.scale(), corners);
}

void drawRing (juce::Graphics& g, juce::Rectangle<float> area, float radius, float thickness, juce::Colour c)
{
    g.setColour (c);
    g.drawRoundedRectangle (area.reduced (thickness / 2.0f), juce::jmax (0.0f, radius - thickness / 2.0f), thickness);
}
}

float cornerRadius (float width, float height, float wanted)
{
    const auto side = juce::jmin (width, height);
    return side < 12.0f ? juce::jmin (wanted, side / 4.0f) : wanted;
}

//==============================================================================
void drawRaised (juce::Graphics& g, juce::Rectangle<float> area, const Shade& s, float wanted, Corners corners)
{
    const PixelGrid grid (g);
    const auto radius = cornerRadius (area.getWidth(), area.getHeight(), wanted);

    drawMaybeCached (g, grid, Kind::raised, area, { s.top.getARGB(), s.bottom.getARGB(), packed (radius), corners }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        const auto line = grid.line();
        const bool endsHere = (corners & bottomCorners) != 0;
        const auto body = r.withTrimmedBottom (endsHere ? line : 0.0f);
        if (endsHere) fillBelow (to, r, radius, line, color::shadeUnder, corners);
        fillLarge (to, grid, body, s, radius, corners);
        to.setColour (color::lightEdge);
        to.fillPath (topLine (body, radius, line, corners));
    });
}

void drawSunk (juce::Graphics& g, juce::Rectangle<float> area, float wanted, juce::Colour fill)
{
    const PixelGrid grid (g);
    const auto radius = cornerRadius (area.getWidth(), area.getHeight(), wanted);

    drawMaybeCached (g, grid, Kind::sunk, area, { fill.getARGB(), packed (radius) }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        const auto line = grid.line();
        const auto body = r.withTrimmedBottom (line);

        // Only the line itself, because a see-through fill would show anything under it.
        auto lip = topLine (r, radius, line, allCorners);
        lip.applyTransform (juce::AffineTransform::verticalFlip (r.getY() + r.getBottom()));
        to.setColour (color::sinkLip);
        to.fillPath (lip);
        to.setColour (fill);
        to.fillPath (shapeOf (body, radius, allCorners));
        to.setColour (color::sinkEdge);
        to.fillPath (topLine (body, radius, line, allCorners));
    });
}

void drawValue (juce::Graphics& g, juce::Rectangle<float> area, float width, juce::Colour c, float wanted)
{
    const PixelGrid grid (g);
    const auto r = grid.snapped (area).withTrimmedBottom (grid.line());
    const float end = juce::jmin (grid.x (area.getX() + width), r.getRight());
    if (end <= r.getX() || r.isEmpty()) return;

    const auto radius = cornerRadius (area.getWidth(), area.getHeight(), wanted) * grid.scale();
    const int pixels = (int) std::ceil (radius - 0.01f);
    const float side = (float) pixels / grid.scale(), right = r.getRight() - side;
    g.setColour (c);
    g.fillRect (r.reduced (0.0f, side).withRight (end));
    for (float y : { r.getY(), r.getBottom() - side })
        if (end > r.getX() + side) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (r.getX() + side, y, juce::jmin (end, right), y + side));

    // The pictures of the corners are cut where the value ends.
    const auto& parts = cornersOf (g, Kind::corners, c, radius, pixels, grid.scale());
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        const juce::Point<float> corner { i % 2 == 0 ? r.getX() : right, i < 2 ? r.getY() : r.getBottom() - side };
        if (const int shown = juce::jmin (pixels, grid.count (end - corner.x)); shown > 0)
            copyImage (g, grid, shown == pixels ? parts[i] : parts[i].getClippedImage ({ 0, 0, shown, pixels }), corner);
    }
}

void finishWell (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour outside, float radius)
{
    const PixelGrid grid (g);
    const auto r = grid.snapped (area), body = r.withTrimmedBottom (grid.line()), below = r.withTop (body.getBottom());
    g.setColour (outside);
    g.fillRect (below);
    g.setColour (color::sinkLip);
    g.fillRect (below.reduced (radius, 0.0f));
    drawCornersOver (g, grid, body, radius, outside, allCorners);
    g.setColour (color::sinkEdge);
    g.fillPath (topLine (body, radius, grid.line(), allCorners));
}

namespace
{
bool areCornersTouched (juce::Graphics& g, juce::Rectangle<float> area, float radius, juce::uint32 corners)
{
    const auto isTouched = [&] (juce::uint32 corner, float x, float y)
    {
        return (corners & corner) != 0 && g.clipRegionIntersects (juce::Rectangle<float> (x, y, radius, radius).getSmallestIntegerContainer());
    };

    const auto right = area.getRight() - radius, bottom = area.getBottom() - radius;
    return isTouched (topLeft, area.getX(), area.getY()) || isTouched (topRight, right, area.getY())
        || isTouched (bottomLeft, area.getX(), bottom) || isTouched (bottomRight, right, bottom);
}
}

void drawCornersOver (juce::Graphics& g, juce::Rectangle<float> area, float radius, juce::Colour outside, Corners corners)
{
    if (! areCornersTouched (g, area, radius, corners)) return;
    const PixelGrid grid (g);
    drawCornersOver (g, grid, grid.snapped (area), radius, outside, corners);
}

void drawSheetCorners (juce::Graphics& g, juce::Rectangle<int> sheet, juce::Colour outside)
{
    if (! areCornersTouched (g, sheet.toFloat(), size::radiusSheet, allCorners)) return;
    const PixelGrid grid (g);
    drawCornersOver (g, grid, grid.enclosing (sheet.toFloat()), size::radiusSheet, outside, allCorners);
}

void drawFloating (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour body, float radius)
{
    const PixelGrid grid (g);
    const auto r = grid.snapped (area), inside = r.reduced (grid.line());
    g.setColour (color::ground);
    g.fillPath (shapeOf (r, radius, allCorners));
    g.setColour (body);
    g.fillPath (shapeOf (inside, innerRadius (radius, grid.line()), allCorners));
    g.setColour (color::lightEdge);
    g.fillPath (topLine (inside, innerRadius (radius, grid.line()), grid.line(), allCorners));
}

//==============================================================================
void fillRounded (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour c, float radius, Corners corners)
{
    fillRounded (g, PixelGrid (g), area, c, cornerRadius (area.getWidth(), area.getHeight(), radius), corners);
}

void drawPill (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour c)
{
    const PixelGrid grid (g);
    const auto r = grid.snapped (area);
    const bool isLying = r.getWidth() >= r.getHeight();
    const int across = grid.count (isLying ? r.getHeight() : r.getWidth()), along = grid.count (isLying ? r.getWidth() : r.getHeight());
    const int half = (across + 1) / 2;
    if (across <= 1 || along < 2 * half) return fillRounded (g, grid, area, c, (float) across / 2.0f / grid.scale(), allCorners);

    const auto& caps = ImageCache::get().find ({ Kind::caps, across, half, grid.scale(), { c.getARGB(), isLying } }, [&]
    {
        auto image = ImageCache::blank (g, across, across);
        juce::Graphics to (image);
        to.setColour (c);
        to.fillEllipse (image.getBounds().toFloat());
        const auto whole = image.getBounds();
        return isLying ? ImageCache::Parts { image.getClippedImage (whole.withWidth (half)), image.getClippedImage (whole.withLeft (across - half)) }
                       : ImageCache::Parts { image.getClippedImage (whole.withHeight (half)), image.getClippedImage (whole.withTop (across - half)) };
    });

    const float cap = (float) half / grid.scale();
    g.setColour (c);
    g.fillRect (isLying ? r.reduced (cap, 0.0f) : r.reduced (0.0f, cap));
    copyImage (g, grid, caps[0], r.getTopLeft());
    copyImage (g, grid, caps[1], isLying ? r.getTopRight().translated (-cap, 0.0f) : r.getBottomLeft().translated (0.0f, -cap));
}

void drawDot (juce::Graphics& g, juce::Point<float> center, float diameter, juce::Colour c)
{
    // An even number of pixels, so that dots of different sizes on one point share their center.
    const PixelGrid grid (g);
    const float side = (float) (2 * ((int) std::ceil (diameter * grid.scale() / 2.0f) + 1)) / grid.scale();
    drawCached (g, grid, Kind::dot, juce::Rectangle<float> (side, side).withCentre (center), { c.getARGB(), packed (diameter) }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        to.setColour (c);
        to.fillEllipse (juce::Rectangle<float> (diameter, diameter).withCentre (r.getCentre()));
    });
}

void drawHandle (juce::Graphics& g, juce::Point<float> center, juce::Colour c, float diameter)
{
    drawDot (g, center, diameter + 2.4f, color::deep);
    drawDot (g, center, diameter, c);
}

void drawSolidRing (juce::Graphics& g, juce::Rectangle<float> area, float wanted, juce::Colour c)
{
    const PixelGrid grid (g);
    drawRing (g, grid.snapped (area), cornerRadius (area.getWidth(), area.getHeight(), wanted), 1.5f, c);
}

//==============================================================================
void drawCurve (juce::Graphics& g, const juce::Path& path, juce::Colour c, float top, float bottom, bool isFilled)
{
    if (path.isEmpty()) return;

    if (isFilled)
    {
        auto area = path;
        const auto bounds = path.getBounds();
        area.lineTo (path.getCurrentPosition().x, bottom);
        area.lineTo (bounds.getX(), bottom);
        area.closeSubPath();
        g.setGradientFill (juce::ColourGradient::vertical (c.withAlpha (0.40f), top, c.withAlpha (0.08f), bottom));
        g.fillPath (area);
    }

    g.setColour (c.interpolatedWith (juce::Colours::white, 0.25f));
    g.strokePath (path, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}
