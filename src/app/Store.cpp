#include "Store.h"
#include "ui/setup/Page.h"

namespace spritz::app
{
namespace
{
constexpr const char *cardKey = "card", *folderKey = "recordingFolder", *flacKey = "recordsFlac", *startsKey = "recordsEverySet",
                     *windowKey = "windowPlace", *decksKey = "fourDecks", *libraryKey = "bigLibrary", *askedKey = "askedAbout", *lookKey = "look", *playingKey = "playing", *mixerKey = "mixer";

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

booth::Settings Store::playing() const
{
    booth::Settings s;
    const auto text = juce::JSON::parse (kept.getValue (playingKey));
    if (! text.isObject()) return s;
    if ((bool) text.getProperty ("cuePlay", false)) s.cueMode = booth::Settings::CueMode::cuePlay;
    s.snapBeats = juce::jlimit (0.25, 4.0, (double) text.getProperty ("snap", s.snapBeats));
    s.startsAtFirstCue = text.getProperty ("firstCue", s.startsAtFirstCue);
    s.goesOnAfterLoading = text.getProperty ("goesOn", s.goesOnAfterLoading);
    s.resetsMixerOnLoad = text.getProperty ("resets", s.resetsMixerOnLoad);
    s.repeatsTheEnd = text.getProperty ("repeats", s.repeatsTheEnd);
    s.brakeSeconds = juce::jlimit (0.1f, 10.0f, (float) text.getProperty ("brake", s.brakeSeconds));
    s.spinbackSeconds = juce::jlimit (0.1f, 10.0f, (float) text.getProperty ("spinback", s.spinbackSeconds));
    return s;
}

void Store::setPlaying (const booth::Settings& s)
{
    auto* o = new juce::DynamicObject();
    const juce::var text (o);
    o->setProperty ("cuePlay", s.cueMode == booth::Settings::CueMode::cuePlay);
    o->setProperty ("snap", s.snapBeats);
    o->setProperty ("firstCue", s.startsAtFirstCue);
    o->setProperty ("goesOn", s.goesOnAfterLoading);
    o->setProperty ("resets", s.resetsMixerOnLoad);
    o->setProperty ("repeats", s.repeatsTheEnd);
    o->setProperty ("brake", s.brakeSeconds);
    o->setProperty ("spinback", s.spinbackSeconds);
    kept.setValue (playingKey, juce::JSON::toString (text, true));
}

std::map<juce::String, float> Store::mixer() const
{
    std::map<juce::String, float> values;
    const auto text = juce::JSON::parse (kept.getValue (mixerKey));
    if (const auto* o = text.getDynamicObject()) for (auto& p : o->getProperties()) if (p.value.isDouble() || p.value.isInt()) values[p.name.toString()] = (float) p.value;
    return values;
}

void Store::setMixer (const std::map<juce::String, float>& values)
{
    auto* o = new juce::DynamicObject();
    const juce::var text (o);
    for (auto& [name, value] : values) o->setProperty (name, value);
    kept.setValue (mixerKey, juce::JSON::toString (text, true));
}

Store::Layout Store::layout() const             { return { kept.getValue (windowKey), kept.getValue (lookKey), kept.getBoolValue (decksKey), kept.getBoolValue (libraryKey) }; }

void Store::setLayout (const Layout& l)
{
    kept.setValue (windowKey, l.window);
    kept.setValue (lookKey, l.look);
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
