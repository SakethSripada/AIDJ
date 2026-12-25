#pragma once

#include "devices/CardSettings.h"
#include "ui/setup/SetupHost.h"
#include <map>
#include <juce_data_structures/juce_data_structures.h>

namespace spritz::app
{
/** What the program remembers from one time to the next, and the folders it keeps things in. */
class Store
{
public:
    /** The usual folder of this computer's user, or another one for tests. */
    explicit Store (juce::File folder = usualFolder());
    static juce::File usualFolder();

    juce::File folder() const                   { return home; }
    juce::File file (const juce::String& name) const    { return home.getChildFile (name); }

    devices::CardSettings card() const;
    void setCard (const devices::CardSettings&);

    ui::RecordingChoice recording() const;
    void setRecording (const ui::RecordingChoice&);

    booth::Settings playing() const;
    void setPlaying (const booth::Settings&);

    /** How the mixer was left, by the names of its parameters. */
    std::map<juce::String, float> mixer() const;
    void setMixer (const std::map<juce::String, float>&);

    struct Layout { juce::String window, look; bool hasFourDecks = false, isLibraryBig = false; };
    Layout layout() const;
    void setLayout (const Layout&);

    /** Agents that a person has answered the card for, by name and program. */
    bool wasAsked (const session::AgentInfo&) const;
    void noteAsked (const session::AgentInfo&);

    void save()                                 { kept.saveIfNeeded(); }

private:
    juce::File home;
    mutable juce::PropertiesFile kept;
};
}
