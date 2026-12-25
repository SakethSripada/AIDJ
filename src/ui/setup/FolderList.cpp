#include "FolderList.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
FolderList::FolderList (const juce::String& whenEmpty) : emptyText (whenEmpty)
{
    addAndMakeVisible (view);
    addAndMakeVisible (addButton);
    view.setViewedComponent (&rows, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    addButton.onClick = [this] { if (onAdd) onAdd(); };
}

void FolderList::setFolders (std::vector<std::string> folders)
{
    if (folders == list) return;
    list = std::move (folders);
    update();
}

void FolderList::add (const std::string& folder)
{
    if (std::find (list.begin(), list.end(), folder) != list.end()) return;
    list.push_back (folder);
    update();
    if (onChange) onChange();
}

void FolderList::update()
{
    rows.setSize (view.getMaximumVisibleWidth(), (int) list.size() * rowHeight);
    rows.repaint();
    repaint();
}

void FolderList::paint (juce::Graphics& g)
{
    drawSunk (g, view.getBounds().expanded (1).toFloat(), size::radiusControl, color::canvas);
    if (! list.empty()) return;
    g.setColour (color::text3);
    drawText (g, emptyText, TextStyle::body, view.getBounds().withHeight (rowHeight).reduced (8, 0));
}

void FolderList::resized()
{
    auto area = getLocalBounds();
    addButton.setBounds (area.removeFromRight (addButton.idealWidth()).withHeight (size::controlHeight));
    view.setBounds (area.withTrimmedRight (8).reduced (1));
    update();
}

void FolderList::Rows::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) owner.list.size(); ++i)
    {
        auto row = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
        const auto cross = row.removeFromRight (rowHeight);
        const auto folder = ui::text (owner.list[(std::size_t) i]);
        const bool exists = juce::File::isAbsolutePath (folder) && juce::File (folder).isDirectory();
        g.setColour (exists ? color::text : color::text3);
        drawText (g, folder + (exists ? "" : " (missing)"), TextStyle::body, row.withTrimmedLeft (8));
        g.setColour (hovered == i ? color::text : color::text3);
        drawIcon (g, Icon::cross, cross.toFloat(), 11.0f);
    }
}

void FolderList::Rows::mouseMove (const juce::MouseEvent& e)
{
    const int index = e.y / rowHeight;
    const bool isRow = index >= 0 && index < (int) owner.list.size();
    hovered = isRow && e.x >= getWidth() - rowHeight ? index : -1;
    setTooltip (hovered >= 0 ? juce::String ("Remove") : isRow ? ui::text (owner.list[(std::size_t) index]) : juce::String());
    repaint();
}

void FolderList::Rows::mouseUp (const juce::MouseEvent& e)
{
    mouseMove (e);
    if (hovered < 0 || ! e.mouseWasClicked()) return;
    owner.list.erase (owner.list.begin() + hovered);
    hovered = -1;
    owner.update();
    if (owner.onChange) owner.onChange();
}
}
