#pragma once

#include "ui/setup/SetupHost.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** One page of the settings. It is brought up to date a few times a second while it is shown, and changes
    only what differs. */
class SetupPage : public juce::Component
{
public:
    explicit SetupPage (SetupHost& h) : host (h) {}
    virtual void refresh() = 0;

protected:
    SetupHost& host;
};

inline juce::String text (const std::string& s)     { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

/** "1.2 GB" */
inline juce::String sizeText (std::int64_t bytes)
{
    const double mb = (double) bytes / 1.0e6;
    return mb >= 1000.0 ? juce::String (mb / 1000.0, 1) + " GB" : juce::String (juce::roundToInt (mb)) + " MB";
}
}
