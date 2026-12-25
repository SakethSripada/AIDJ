#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::app
{
/** The system's window for choosing a file, or JUCE's own where there is none. One is open at a time. */
class FileDialog : private juce::FocusChangeListener
{
public:
    FileDialog();
    ~FileDialog() override;

    /** Nothing happens if the user cancels. */
    void open (const juce::String& title, const juce::File& start, const juce::String& pattern, std::function<void (juce::File)> chosen);
    void chooseFolder (const juce::String& title, const juce::File& start, std::function<void (juce::File)> chosen);
    void save (const juce::String& title, const juce::File& suggestion, const juce::String& pattern, std::function<void (juce::File)> chosen);

private:
    std::unique_ptr<juce::FileChooser> chooser;

    void launch (int flags, std::function<void (juce::File)> chosen);
    void globalFocusChanged (juce::Component* focused) override;
};
}
