#include "FileDialog.h"

namespace spritz::app
{
namespace
{
/** The only text that can be edited in JUCE's window; the path above it is a menu. */
juce::TextEditor* findNameField (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (dynamic_cast<juce::ComboBox*> (child) != nullptr) continue;
        if (auto* editor = dynamic_cast<juce::TextEditor*> (child); editor != nullptr && ! editor->isReadOnly()) return editor;
        if (auto* editor = findNameField (*child)) return editor;
    }

    return nullptr;
}
}

FileDialog::FileDialog()        { juce::Desktop::getInstance().addFocusChangeListener (this); }
FileDialog::~FileDialog()       { juce::Desktop::getInstance().removeFocusChangeListener (this); }

/** The window manager activates JUCE's window some time after it opens, and JUCE then gives the
    focus to the window, where typing does nothing. */
void FileDialog::globalFocusChanged (juce::Component* focused)
{
    if (auto* window = dynamic_cast<juce::FileChooserDialogBox*> (focused))
        if (auto* name = findNameField (*window))
            name->grabKeyboardFocus();
}

void FileDialog::open (const juce::String& title, const juce::File& start, const juce::String& pattern, std::function<void (juce::File)> chosen)
{
    chooser = std::make_unique<juce::FileChooser> (title, start, pattern);
    launch (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, std::move (chosen));
}

void FileDialog::chooseFolder (const juce::String& title, const juce::File& start, std::function<void (juce::File)> chosen)
{
    chooser = std::make_unique<juce::FileChooser> (title, start);
    launch (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, std::move (chosen));
}

void FileDialog::save (const juce::String& title, const juce::File& suggestion, const juce::String& pattern, std::function<void (juce::File)> chosen)
{
    chooser = std::make_unique<juce::FileChooser> (title, suggestion, pattern);
    launch (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, std::move (chosen));
}

void FileDialog::launch (int flags, std::function<void (juce::File)> chosen)
{
    chooser->launchAsync (flags, [chosen = std::move (chosen)] (const juce::FileChooser& c)
    {
        if (c.getResult() != juce::File()) chosen (c.getResult());
    });
}
}
