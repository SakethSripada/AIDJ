#include "LibraryPage.h"
#include "ui/support/Format.h"

namespace spritz::ui
{
namespace
{
struct SourceText { SetupHost::Import kind; const char *id, *title, *usual, *action; };

constexpr SourceText sourceTexts[]
{
    { SetupHost::Import::folder, "folder", "Folder of music", "Files stay where they are and are never changed", "Add Folder" },
    { SetupHost::Import::rekordbox, "rekordbox", "rekordbox", "Export the collection there: File, Export Collection in xml format", "Choose File" },
    { SetupHost::Import::serato, "serato", "Serato", "Crates, cues, loops and beat grids", "Import" },
    { SetupHost::Import::playlist, "playlist", "Playlist", "M3U files, from almost any player", "Choose File" }
};
}

LibraryPage::LibraryPage (SetupHost& h) : SetupPage (h)
{
    addAndMakeVisible (sources);
    sources.onAction = [this] (const std::string& id)
    {
        for (auto& s : sourceTexts) if (id == s.id) host.import (s.kind);
        refresh();
    };
}

void LibraryPage::refresh()
{
    std::vector<ActionList::Row> rows;
    for (auto& s : sourceTexts)
    {
        const auto state = host.importState (s.kind);
        ActionList::Row row { s.id, s.title, state.note.empty() ? juce::String (s.usual) : text (state.note), s.action, {} };
        if (state.isProblem) row.mark = ActionList::Row::Mark::warning;
        if (state.isRunning)
        {
            row.progress = state.progress;
            row.isEnabled = false;
        }
        rows.push_back (std::move (row));
    }
    sources.setRows (std::move (rows));

    const int count = host.trackCount();
    const auto now = count == 0 ? juce::String ("The library is empty") : countText (count, "track", "tracks") + " in the library";
    if (std::exchange (heading, now) != now) repaint();
    resized();
}

void LibraryPage::paint (juce::Graphics& g)
{
    g.setColour (color::text2);
    drawText (g, heading, TextStyle::body, getLocalBounds().withHeight (20));
}
}
