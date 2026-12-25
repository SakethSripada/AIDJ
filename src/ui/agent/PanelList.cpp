#include "PanelList.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
namespace { constexpr int margin = 12, titleHeight = 18, lineHeight = 14, rowGap = 9; }

PanelList::PanelList()      { setTitle ("What comes next"); }

void PanelList::show (std::vector<PanelRow> now, const juce::String& whenEmpty)
{
    if (now == rows && emptyText == whenEmpty) return;

    // Usually only the countdowns change, and then nothing has to be broken into lines again.
    bool isSameText = now.size() == rows.size();
    for (std::size_t i = 0; isSameText && i < now.size(); ++i) isSameText = now[i].detail == rows[i].detail;
    rows = std::move (now);
    emptyText = whenEmpty;
    if (! isSameText) layOut();
    repaint();
}

void PanelList::layOut()
{
    details.clear();
    tops = { 4 };
    const int width = getWidth() - 2 * margin - leadWidth;
    for (auto& r : rows)
    {
        details.push_back (r.detail.isEmpty() || width < 40 ? juce::StringArray() : wrapText (r.detail, TextStyle::label, width, 2));
        tops.push_back (tops.back() + titleHeight + details.back().size() * lineHeight + rowGap);
    }
    scrollTo (first);
}

/** Rows are either all there or not at all. The last one can always be reached. */
void PanelList::scrollTo (int row)
{
    int last = (int) rows.size() - 1;
    while (last > 0 && tops.back() - tops[(std::size_t) last - 1] + tops.front() <= getHeight()) --last;
    first = juce::jlimit (0, juce::jmax (0, last), row);
    offset = tops.empty() ? 0 : tops[(std::size_t) first] - tops.front();
    repaint();
}

int PanelList::rowAt (int y) const
{
    for (int i = 0; i < (int) rows.size(); ++i) if (y + offset >= tops[(std::size_t) i] && y + offset < tops[(std::size_t) i + 1]) return i;
    return -1;
}

void PanelList::select (int mix)
{
    selectedMix = mix;
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (mix != 0 && rows[i].mix == mix) 
        {
            if (tops[i] < offset || tops[i + 1] - rowGap > offset + getHeight()) scrollTo ((int) i);
            break;
        }
    repaint();
}

void PanelList::paint (juce::Graphics& g)
{
    if (rows.empty())
    {
        g.setColour (color::text3);
        const auto lines = wrapText (emptyText, TextStyle::body, getWidth() - 2 * margin, 3);
        for (int i = 0; i < lines.size(); ++i) drawText (g, lines[i], TextStyle::body, { margin, 8 + i * 17, getWidth() - 2 * margin, 17 });
        return;
    }

    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto& r = rows[i];
        auto area = juce::Rectangle<int>::leftTopRightBottom (0, tops[i] - offset, getWidth(), tops[i + 1] - offset);
        if ((int) i < first || (area.getBottom() - rowGap > getHeight() && (int) i > first)) continue;
        if (hovered == (int) i || (r.mix != 0 && r.mix == selectedMix)) fillRounded (g, area.withTrimmedBottom (rowGap).expanded (0, 3).reduced (5, 0).toFloat(), hovered == (int) i ? color::grouped : color::row, size::radiusItem);

        area.reduce (margin, 0);
        auto lead = area.removeFromLeft (leadWidth).withHeight (titleHeight);
        g.setColour (r.tone == PanelRow::Tone::now ? color::agentText : color::text2);
        drawText (g, r.lead, r.tone == PanelRow::Tone::now ? TextStyle::strong : TextStyle::body, lead.withTrimmedRight (6));
        g.setColour (color::text);
        drawText (g, r.title, TextStyle::strong, area.removeFromTop (titleHeight));
        g.setColour (color::text3);
        for (auto& line : details[i]) drawText (g, line, TextStyle::label, area.removeFromTop (lineHeight));
    }
}

void PanelList::mouseMove (const juce::MouseEvent& e)   { if (const int row = rowAt (e.y); std::exchange (hovered, row) != row) repaint(); }

void PanelList::mouseDown (const juce::MouseEvent& e)
{
    const int row = rowAt (e.y);
    selectedMix = row >= 0 ? rows[(std::size_t) row].mix : 0;
    repaint();
    if (row >= 0 && onClick) onClick (PanelRow (rows[(std::size_t) row]));
}

void PanelList::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    wheelRest -= wheel.deltaY * 5.0f;
    const int by = (int) wheelRest;
    wheelRest -= (float) by;
    if (by != 0) scrollTo (first + by);
}

Hint PanelList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int row = rowAt (p.y);
    if (row < 0) return {};
    const auto& r = rows[(std::size_t) row];
    return { r.title + (r.detail.isNotEmpty() ? ". " + r.detail : juce::String()), r.beat >= 0.0 ? std::vector<Hint::Action> { { "Click", "Look at it in the waves" } } : std::vector<Hint::Action>() };
}
}
