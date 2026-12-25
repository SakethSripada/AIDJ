#include "LookAndFeel.h"
#include "ui/theme/FocusShape.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
namespace
{
constexpr float ringGap = 1.5f, ringWidth = 1.5f;

/** Buttons, dropdowns and fields, whose last line is the light or shade under them. */
FocusShape::Shape focusShapeOf (const juce::Component& c)
{
    if (const auto* shaped = dynamic_cast<const FocusShape*> (&c)) return shaped->focusShape();
    return { c.getLocalBounds().withTrimmedBottom (1), size::radiusControl };
}

/** A ring around a control, drawn by a component that lies over it, because a control can't draw
    outside of itself. */
struct FocusRing final : juce::FocusOutline::OutlineWindowProperties
{
    juce::Rectangle<int> getOutlineBounds (juce::Component& c) override
    {
        const auto ring = focusRingAround (c);
        radius = ring.radius;
        return c.localAreaToGlobal (ring.area - c.getPosition());
    }

    void drawOutline (juce::Graphics& g, int width, int height) override
    {
        drawSolidRing (g, juce::Rectangle<int> (width, height).toFloat(), radius, color::on);
    }

    float radius = 0.0f;
};
}

FocusShape::Shape focusRingAround (const juce::Component& c)
{
    const auto shape = focusShapeOf (c);
    const auto area = shape.area + c.getPosition();
    int room = (int) (ringGap + ringWidth);

    if (const auto* parent = c.getParentComponent())
        room = juce::jlimit (0, room, std::min ({ area.getX(), area.getY(), parent->getWidth() - area.getRight(), parent->getHeight() - area.getBottom() }));

    return { area.expanded (room), shape.radius + (float) room };
}

LookAndFeel::LookAndFeel()
{
    ImageCache::get().clear();
    setColourScheme ({ color::panel, color::canvas, color::raised, color::outline, color::text, color::control, color::ink, color::on, color::text });

    setColour (juce::TextEditor::backgroundColourId, color::well);
    setColour (juce::TextEditor::textColourId, color::text);
    setColour (juce::TextEditor::highlightColourId, color::on);
    setColour (juce::TextEditor::highlightedTextColourId, color::ink);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, color::on);
    setColour (juce::CaretComponent::caretColourId, color::text);
    // A window that JUCE takes for opaque can't have round corners. drawFloating paints the body.
    setColour (juce::PopupMenu::backgroundColourId, color::menu.withAlpha (0.99f));
    setColour (juce::TextButton::buttonColourId, color::control);
    setColour (juce::TextButton::textColourOffId, color::text);
    setColour (juce::ComboBox::backgroundColourId, color::well);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ListBox::backgroundColourId, color::canvas);
    setColour (juce::AlertWindow::backgroundColourId, color::menu);
    setColour (juce::AlertWindow::outlineColourId, color::ground);
    setColour (juce::ResizableWindow::backgroundColourId, color::ground);
    setDefaultLookAndFeel (this);
}

LookAndFeel::~LookAndFeel()     { setDefaultLookAndFeel (nullptr); }

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& font)
{
    // Anything that asks for the default font gets the interface's own.
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return fontFor (font.isBold() ? TextStyle::strong : TextStyle::body).getTypefacePtr();

    return LookAndFeel_V4::getTypefaceForFont (font);
}

//==============================================================================
juce::Font LookAndFeel::getPopupMenuFont()      { return fontFor (TextStyle::body); }

void LookAndFeel::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int width, int height, const juce::PopupMenu::Options& options)
{
    // Without transparent windows the corners would be black.
    const bool canBeRound = options.getParentComponent() != nullptr || juce::Desktop::canUseSemiTransparentWindows();
    drawFloating (g, juce::Rectangle<int> (width, height).toFloat(), color::menu, canBeRound ? size::radiusMenu : 0.0f);
}

void LookAndFeel::drawCallOutBoxBackground (juce::CallOutBox& box, juce::Graphics& g, const juce::Path& outline, juce::Image& shadow)
{
    if (shadow.isNull())
    {
        shadow = { juce::Image::ARGB, box.getWidth(), box.getHeight(), true };
        juce::Graphics inner (shadow);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 10, { 0, 3 }).drawForPath (inner, outline);
    }

    g.setColour (juce::Colours::black);
    g.drawImageAt (shadow, 0, 0);
    g.setColour (color::ground);
    g.strokePath (outline, juce::PathStrokeType (2.0f));
    g.setColour (color::menu);
    g.fillPath (outline);
}

void LookAndFeel::getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight, int& width, int& height, const juce::PopupMenu::Options&)
{
    height = isSeparator ? 9 : standardHeight > 0 ? standardHeight : 24;
    width = isSeparator ? 50 : juce::jmax (120, juce::roundToInt (textWidth (text, TextStyle::body)) + 60);
}

void LookAndFeel::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool isHighlighted, const juce::PopupMenu::Item& menuItem, const juce::PopupMenu::Options&)
{
    if (menuItem.isSeparator)
    {
        const PixelGrid grid (g);
        g.setColour (color::separator);
        g.fillRect (grid.across ((float) area.getX() + 9.0f, (float) area.getCentreY(), (float) area.getWidth() - 18.0f));
        return;
    }

    const bool isLit = isHighlighted && menuItem.isEnabled;

    if (isLit) drawRaised (g, area.toFloat(), shade::onFace, size::radiusItem);
    auto content = area.reduced (9, 0);
    const auto text = ! menuItem.isEnabled ? color::textOff : isLit ? color::ink : color::text;
    const auto iconArea = content.removeFromLeft (14).withSizeKeepingCentre (14, 14).toFloat();
    content.removeFromLeft (8);

    if (menuItem.image != nullptr)
        menuItem.image->drawAt (g, iconArea.getX(), iconArea.getY(), menuItem.isEnabled ? 1.0f : 0.4f);
    else if (menuItem.isTicked)
    {
        g.setColour (text);
        drawIcon (g, Icon::check, iconArea, 14.0f);
    }

    if (menuItem.subMenu != nullptr)
    {
        g.setColour (isLit ? color::ink : color::text3);
        drawIcon (g, Icon::chevronRight, content.removeFromRight (12).toFloat(), 12.0f);
    }

    if (menuItem.shortcutKeyDescription.isNotEmpty())
    {
        g.setColour (isLit ? color::ink : color::text3);
        drawText (g, menuItem.shortcutKeyDescription, TextStyle::body, content, juce::Justification::centredRight);
    }

    g.setColour (menuItem.colour.isTransparent() || isLit || ! menuItem.isEnabled ? text : menuItem.colour);
    drawText (g, menuItem.text, TextStyle::body, content);
}

//==============================================================================
void LookAndFeel::drawMenuBarBackground (juce::Graphics& g, int, int, bool, juce::MenuBarComponent&)   { g.fillAll (color::ground); }
juce::Font LookAndFeel::getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&)            { return fontFor (TextStyle::body); }
int LookAndFeel::getMenuBarItemWidth (juce::MenuBarComponent&, int, const juce::String& text)         { return juce::roundToInt (textWidth (text, TextStyle::body)) + 16; }

void LookAndFeel::drawMenuBarItem (juce::Graphics& g, int width, int height, int, const juce::String& text, bool isOver, bool isOpen, bool, juce::MenuBarComponent&)
{
    if (isOpen || isOver)
    {
        const auto area = juce::Rectangle<int> (width, height).reduced (0, 3).toFloat();
        if (isOpen) drawRaised (g, area, shade::onFace, size::radiusItem);
        else        fillRounded (g, area, color::control, size::radiusItem);
    }

    g.setColour (isOpen ? color::ink : isOver ? color::text : color::text2);
    drawText (g, text, TextStyle::body, { width, height }, juce::Justification::centred);
}

//==============================================================================
namespace
{
/** "Name<tab>Shortcut<newline>Explanation"; the last two are optional. */
struct TooltipText
{
    juce::String name, shortcut, explanation;

    explicit TooltipText (const juce::String& tip)
    {
        const auto first = tip.upToFirstOccurrenceOf ("\n", false, false);
        name = first.upToFirstOccurrenceOf ("\t", false, false);
        shortcut = first.fromFirstOccurrenceOf ("\t", false, false);
        explanation = tip.fromFirstOccurrenceOf ("\n", false, false);
    }
};
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> pointer, juce::Rectangle<int> parent)
{
    const TooltipText t (tip);
    const auto first = textWidth (t.name, TextStyle::strong) + (t.shortcut.isEmpty() ? 0.0f : 6.0f + textWidth (t.shortcut, TextStyle::body));
    const int width = juce::roundToInt (juce::jmax (first, textWidth (t.explanation, TextStyle::body))) + 17;
    const int height = t.explanation.isEmpty() ? 22 : 38;
    return juce::Rectangle<int> (pointer.x - width / 2, pointer.y + 18, width, height).constrainedWithin (parent);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& tip, int width, int height)
{
    const TooltipText t (tip);
    fillRounded (g, juce::Rectangle<int> (width, height).toFloat(), color::on, size::radiusControl);
    auto area = juce::Rectangle<int> (width, height).reduced (8, 3);
    auto line = area.removeFromTop (16);
    g.setColour (color::ink);
    drawText (g, t.name, TextStyle::strong, line);
    line.removeFromLeft (juce::roundToInt (textWidth (t.name, TextStyle::strong)) + 6);
    drawText (g, t.explanation, TextStyle::body, area);
    g.setColour (color::ink.withAlpha (0.6f));
    drawText (g, t.shortcut, TextStyle::body, line);
}

//==============================================================================
void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    drawSunk (g, juce::Rectangle<int> (width, height).toFloat(), size::radiusControl, e.findColour (juce::TextEditor::backgroundColourId));
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    if (e.hasKeyboardFocus (true))
        drawSolidRing (g, juce::Rectangle<int> (width, height).toFloat(), size::radiusControl, e.findColour (juce::TextEditor::focusedOutlineColourId));
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool isVertical, int thumbStart, int thumbSize, bool isOver, bool isDown)
{
    if (thumbSize <= 0) return;
    const int thickness = isOver || isDown ? 10 : 6;
    const auto thumb = isVertical ? juce::Rectangle<int> (x + width - thickness - 2, thumbStart, thickness, thumbSize)
                                  : juce::Rectangle<int> (thumbStart, y + height - thickness - 2, thumbSize, thickness);
    drawPill (g, thumb.toFloat(), isDown ? color::outlineHover : color::thumb);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool isOver, bool isDown)
{
    const auto area = b.getLocalBounds().toFloat();
    if (isDown) drawSunk (g, area, size::radiusControl, shade::facePress.top);
    else        drawRaised (g, area, isOver ? shade::faceHover : shade::face, size::radiusControl);
}

std::unique_ptr<juce::FocusOutline> LookAndFeel::createFocusOutlineForComponent (juce::Component&)
{
    return std::make_unique<juce::FocusOutline> (std::make_unique<FocusRing>());
}

//==============================================================================
juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int)     { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&)              { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getLabelFont (juce::Label&)                    { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getAlertWindowTitleFont()                      { return fontFor (TextStyle::title); }
juce::Font LookAndFeel::getAlertWindowMessageFont()                    { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getAlertWindowFont()                           { return fontFor (TextStyle::body); }
}
