#include "Store.h"
#include "ui/setup/Page.h"

namespace spritz::app
{
namespace
{
constexpr const char *cardKey = "card", *folderKey = "recordingFolder", *flacKey = "recordsFlac", *startsKey = "recordsEverySet",
                     *windowKey = "windowPlace", *decksKey = "fourDecks", *libraryKey = "bigLibrary", *askedKey = "askedAbout";

juce::PropertiesFile::Options options()
{
    juce::PropertiesFile::Options o;
    o.millisecondsBeforeSaving = 500;
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    return o;
}

juce::String keyOf (const session::AgentInfo& a)    { return ui::text (a.client.empty() ? a.name : a.client); }
}

juce::File Store::usualFolder()
{
    // Another folder for a second library, or for trying something out.
    if (const auto wanted = juce::SystemStats::getEnvironmentVariable ("SPRITZ_DJ_HOME", {}); juce::File::isAbsolutePath (wanted)) return juce::File (wanted);

    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    return base.getChildFile ("Application Support/Spritz DJ");
   #else
    return base.getChildFile ("Spritz DJ");
   #endif
}

Store::Store (juce::File f) : home (std::move (f)), kept (home.getChildFile ("Spritz DJ.settings"), options())     { home.createDirectory(); }

devices::CardSettings Store::card() const       { return devices::CardSettings::fromText (kept.getValue (cardKey).toStdString()); }
void Store::setCard (const devices::CardSettings& s)    { kept.setValue (cardKey, ui::text (s.toText())); }

ui::RecordingChoice Store::recording() const
{
    const auto usual = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Spritz DJ Recordings").getFullPathName();
    return { kept.getValue (folderKey, usual).toStdString(), kept.getBoolValue (flacKey), kept.getBoolValue (startsKey) };
}

void Store::setRecording (const ui::RecordingChoice& r)
{
    kept.setValue (folderKey, ui::text (r.folder));
    kept.setValue (flacKey, r.isFlac);
    kept.setValue (startsKey, r.startsWithSet);
}

Store::Layout Store::layout() const             { return { kept.getValue (windowKey), kept.getBoolValue (decksKey), kept.getBoolValue (libraryKey) }; }

void Store::setLayout (const Layout& l)
{
    kept.setValue (windowKey, l.window);
    kept.setValue (decksKey, l.hasFourDecks);
    kept.setValue (libraryKey, l.isLibraryBig);
}

bool Store::wasAsked (const session::AgentInfo& a) const
{
    return juce::StringArray::fromLines (kept.getValue (askedKey)).contains (keyOf (a));
}

void Store::noteAsked (const session::AgentInfo& a)
{
    auto list = juce::StringArray::fromLines (kept.getValue (askedKey));
    list.addIfNotAlreadyThere (keyOf (a));
    list.removeEmptyStrings();
    kept.setValue (askedKey, list.joinIntoString ("\n"));
}
}
