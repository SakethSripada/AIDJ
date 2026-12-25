#include "ActionList.h"

namespace spritz::ui
{
void ActionList::setRows (std::vector<Row> r)
{
    if (r == rows) return;
    const auto shape = [] (const std::vector<Row>& list)
    {
        juce::StringArray s;
        for (auto& row : list) s.addArray ({ juce::String (row.id), row.action, row.second, row.isEnabled ? "on" : "off" });
        return s;
    };
    const bool isSameShape = shape (r) == shape (rows);
    rows = std::move (r);

    // Buttons stay while only the text beside them changes, so that a click isn't lost to a new percentage.
    if (! isSameShape) makeButtons();
    repaint();
}

void ActionList::makeButtons()
{
    buttons.clear();
    for (auto& row : rows)
    {
        Buttons b;
        const auto make = [&] (std::unique_ptr<Button>& button, const juce::String& label, Button::Face face, std::function<void (const std::string&)>& target)
        {
            if (label.isEmpty()) return;
            button = std::make_unique<Button> (label + ": " + row.title, Icon::none, label, face);
            button->setEnabled (row.isEnabled);

            // Later, because what it does may replace this row.
            button->onClick = [list = SafePointer (this), id = row.id, &target]
            {
                juce::MessageManager::callAsync ([list, id, &target] { if (list != nullptr && target) target (id); });
            };
            addAndMakeVisible (*button);
        };
        make (b.action, row.action, Button::Face::solid, onAction);
        make (b.second, row.second, Button::Face::ghost, onSecond);
        buttons.push_back (std::move (b));
    }
    resized();
}

void ActionList::resized()
{
    for (int i = 0; auto& b : buttons)
    {
        auto row = getLocalBounds().withHeight (rowHeight - 1).withY (i++ * rowHeight).withTrimmedRight (10);
        if (b.action != nullptr)
        {
            const int width = juce::jmax (76, b.action->idealWidth());
            b.action->setBounds (row.removeFromRight (width).withSizeKeepingCentre (width, size::controlHeight));
            row.removeFromRight (size::gap);
        }
        if (b.second != nullptr)
        {
            const int width = b.second->idealWidth();
            b.second->setBounds (row.removeFromRight (width).withSizeKeepingCentre (width, size::controlHeight));
        }
    }
}

void ActionList::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().withHeight (idealHeight()).toFloat(), size::radiusControl, color::canvas);

    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& row = rows[(std::size_t) i];
        const auto& b = buttons[(std::size_t) i];
        auto area = getLocalBounds().withHeight (rowHeight - 1).withY (i * rowHeight);
        if (i > 0)
        {
            g.setColour (color::line);
            g.fillRect (area.withHeight (1).withY (area.getY() - 1).reduced (1, 0));
        }

        const int end = b.second != nullptr ? b.second->getX() : b.action != nullptr ? b.action->getX() : getWidth();
        area = area.withTrimmedLeft (12).withRight (end - 12);
        if (row.mark != Row::Mark::none)
            drawDot (g, { (float) area.removeFromLeft (14).getX() + 4.0f, (float) area.getY() + 15.0f }, 7.0f, row.mark == Row::Mark::on ? color::agent : color::warning);

        g.setColour (row.isEnabled || row.progress >= 0 ? color::text : color::text3);
        drawText (g, row.title, TextStyle::strong, area.withHeight (18).translated (0, 6));

        auto below = area.withHeight (16).translated (0, 24);
        if (row.progress >= 0)
        {
            const auto bar = below.removeFromLeft (120).withSizeKeepingCentre (120, 4).toFloat();
            drawPill (g, bar, color::deep);
            if (row.progress > 0) drawPill (g, bar.withWidth (juce::jmax (4.0f, bar.getWidth() * juce::jmin (1.0f, row.progress))), color::on);
            below.removeFromLeft (10);
        }
        g.setColour (row.mark == Row::Mark::warning ? color::warning : color::text3);
        drawText (g, row.note, TextStyle::label, below);
    }
}
}
