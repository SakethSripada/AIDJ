#include "StemsPage.h"

namespace spritz::ui
{
StemsPage::StemsPage (SetupHost& h) : SetupPage (h)
{
    addAndMakeVisible (models);
    addAndMakeVisible (disk);
    models.onAction = [this] (const std::string& id)
    {
        const auto found = std::find_if (known.begin(), known.end(), [&] (auto& m) { return m.id == id; });
        if (found == known.end()) return;
        const bool isBusy = found->state == ModelInfo::State::downloading || found->state == ModelInfo::State::checking;
        if (isBusy) host.cancelDownload (id); else host.download (id);
        refresh();
    };
    disk.onAction = [this] (const std::string&) { host.forgetStems(); refresh(); };
}

void StemsPage::refresh()
{
    using State = ModelInfo::State;
    using Mark = ActionList::Row::Mark;
    known = host.models();
    std::vector<ActionList::Row> rows;
    for (auto& m : known)
    {
        ActionList::Row row;
        row.id = m.id;
        row.title = text (m.name);
        row.note = text (m.what);
        switch (m.state)
        {
            case State::absent:         row.action = "Download"; row.note += ". " + sizeText (m.bytes); break;
            case State::downloading:    row.action = "Cancel"; row.progress = m.progress; row.note = sizeText ((std::int64_t) ((double) m.progress * (double) m.bytes)) + " of " + sizeText (m.bytes); break;
            case State::checking:       row.action = "Cancel"; row.progress = 1; row.note = "Checking"; break;
            case State::ready:          row.mark = Mark::on; break;
            case State::failed:         row.action = "Try Again"; row.mark = Mark::warning; row.note = text (m.problem); break;
        }
        rows.push_back (std::move (row));
    }
    models.setRows (std::move (rows));

    const auto bytes = host.stemBytes();
    disk.setRows ({ { "stems", "Stems on disk", bytes > 0 ? sizeText (bytes) + ". Made again when they are needed" : juce::String ("None yet"), bytes > 0 ? "Delete" : "", {} } });
    resized();
}

void StemsPage::resized()
{
    models.setBounds (0, 56, getWidth(), models.idealHeight());
    disk.setBounds (0, models.getBottom() + 18, getWidth(), disk.idealHeight());
}

void StemsPage::paint (juce::Graphics& g)
{
    g.setColour (color::text2);
    auto area = getLocalBounds();
    for (auto& line : wrapText ("Taking a track apart into vocals, melody, bass and drums lets an agent mix each by itself. It is done on this computer, and nothing is sent anywhere.", TextStyle::body, getWidth(), 2))
        drawText (g, line, TextStyle::body, area.removeFromTop (18));
}
}
