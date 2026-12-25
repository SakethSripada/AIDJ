#pragma once

#include "app/clients/ConfigFile.h"
#include <juce_core/juce_core.h>

namespace spritz::test
{
/** An empty folder that is gone after the test. */
struct Scratch
{
    Scratch() : folder (juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("spritz-app-test", {})) { folder.createDirectory(); }
    ~Scratch()                                  { folder.deleteRecursively(); }

    std::filesystem::path path() const          { return app::toPath (folder.getFullPathName().toStdString()); }
    std::string text() const                    { return folder.getFullPathName().toStdString(); }
    juce::File file (const juce::String& name) const    { return folder.getChildFile (name); }

    const juce::File folder;
};
}
