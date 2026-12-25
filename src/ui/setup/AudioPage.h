#pragma once

#include "ui/setup/Dropdown.h"
#include "ui/setup/Form.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
/** The sound card, and which of its outputs carries what. */
class AudioPage final : public SetupPage
{
public:
    explicit AudioPage (SetupHost&);

    void refresh() override;
    void resized() override                     { form.setBounds (getLocalBounds()); }

private:
    /** What a menu entry stands for, by its id. */
    struct Choice { std::string name; int channel = 0; bool isStereo = false, isSplit = false; };

    Form form;
    Dropdown driver { "Driver" }, card { "Sound card" }, rate { "Sample rate" }, buffer { "Buffer" },
             master { "Master" }, headphones { "Headphones" }, booth { "Booth" }, mic { "Microphone" };
    int driverRow, cardRow, rateRow, bufferRow, masterRow, headphonesRow, boothRow, micRow;
    std::vector<Choice> headphoneChoices, micChoices;
    std::vector<double> rates;
    std::vector<std::string> drivers, cards;
    juce::String shown;                         // everything that the menus are made from

    void fill();
    void showNotes();
    void change (const std::function<void (devices::CardSettings&)>&);
    juce::String pairText (int first) const;
};
}
