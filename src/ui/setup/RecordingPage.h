#pragma once

#include "ui/controls/Segmented.h"
#include "ui/setup/CheckBox.h"
#include "ui/setup/Form.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
class RecordingPage final : public SetupPage
{
public:
    explicit RecordingPage (SetupHost&);
    void refresh() override;
    void resized() override                     { form.setBounds (getLocalBounds()); }

private:
    Form form;
    Button folder { "Folder for recordings", Icon::folder, "Choose", Button::Face::solid };
    Segmented format { "Format", { { Icon::none, "WAV", "WAV, 24 bits", {} }, { Icon::none, "FLAC", "FLAC, 24 bits: the same sound in about two thirds of the space", {} } } };
    CheckBox starts { "Record every set from its first track on" };
    int folderRow, formatRow;

    void change (const std::function<void (RecordingChoice&)>&);
};
}
