#include "RecordingPage.h"

namespace spritz::ui
{
RecordingPage::RecordingPage (SetupHost& h) : SetupPage (h)
{
    addAndMakeVisible (form);
    folderRow = form.addRow ("Folder", folder, folder.idealWidth());
    formatRow = form.addRow ("Format", format, format.idealWidth());
    form.addRow ("Sets", starts);

    folder.onClick = [this]
    {
        host.chooseFolder ([page = SafePointer (this)] (std::string f) { if (page != nullptr) page->change ([&] (auto& r) { r.folder = f; }); });
    };
    format.onChange = [this] (int i) { change ([=] (auto& r) { r.isFlac = i == 1; }); };
    starts.onClick = [this] { change ([this] (auto& r) { r.startsWithSet = starts.getToggleState(); }); };
}

void RecordingPage::change (const std::function<void (RecordingChoice&)>& how)
{
    auto r = host.recording();
    how (r);
    host.setRecording (r);
    refresh();
}

void RecordingPage::refresh()
{
    const auto r = host.recording();
    format.setSelected (r.isFlac ? 1 : 0);
    starts.setToggleState (r.startsWithSet, juce::dontSendNotification);
    form.setNote (folderRow, text (r.folder));

    // 24 bits, two channels, at 44.1 kHz. FLAC of club music takes about two thirds of that.
    const double bytesPerHour = 44100.0 * 6.0 * 3600.0 * (r.isFlac ? 0.68 : 1.0);
    const auto free = host.bytesFree();
    const double hours = (double) free / bytesPerHour;
    const auto room = free < 0 ? juce::String() : hours < 1.0 ? "Less than an hour fits on the disk" : "About " + juce::String (juce::roundToInt (hours)) + " hours fit on the disk";
    form.setNote (formatRow, room, free >= 0 && hours < 6.0);
}
}
