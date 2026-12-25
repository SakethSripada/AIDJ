#pragma once

#include "ui/setup/ActionList.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
/** Where music comes from: folders, and the libraries of other DJ programs. */
class LibraryPage final : public SetupPage
{
public:
    explicit LibraryPage (SetupHost&);
    void refresh() override;
    void paint (juce::Graphics&) override;
    void resized() override                     { sources.setBounds (getLocalBounds().withTrimmedTop (30).withHeight (sources.idealHeight())); }

private:
    ActionList sources;
    juce::String heading;
};
}
