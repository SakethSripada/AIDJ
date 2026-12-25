#include "MainMenu.h"
#include "ui/mixer/MixerMenu.h"
#include "ui/support/Format.h"

namespace spritz::ui
{
namespace
{
using Does = MainView::Host::Does;

/** Fills a menu with things that the window, the source or the program do, as long as the window is there. */
struct Maker
{
    MainView& view;
    Source& source;
    const MainView::Host& host;
    juce::PopupMenu menu {};

    void add (const juce::String& name, std::function<void()> does, bool isEnabled = true, bool isTicked = false, const juce::String& key = {})
    {
        juce::PopupMenu::Item item (name);
        item.isEnabled = isEnabled;
        item.isTicked = isTicked;
        item.shortcutKeyDescription = key;
        item.action = [safe = juce::Component::SafePointer (&view), does = std::move (does)] { if (safe != nullptr) does(); };
        menu.addItem (std::move (item));
    }

    /** What has a key does here what the key does. */
    void add (const juce::String& name, Action action, int argument = 0, bool isEnabled = true, bool isTicked = false)
    {
        for (auto& s : allShortcuts())
            if (s.action == action && s.argument == argument)
                return add (name, [&v = view, &s] { v.perform (s); }, isEnabled, isTicked, shortcutText (action, argument));
    }

    void add (const juce::String& name, Does what)
    {
        if (host.act) add (name, [&h = host, what] { h.act (what); });
    }

    /** Asks for a place, writes a file there and says what became of it. */
    void addExport (const juce::String& name, const juce::String& file, const juce::String& kinds, bool isEnabled, std::function<void (const std::string&, Source::Done)> write)
    {
        if (! host.saveFile) return;
        add (name, [&v = view, &h = host, name, file, kinds, write = std::move (write)]
        {
            h.saveFile (name.upToFirstOccurrenceOf ("...", false, false), file, kinds, [safe = juce::Component::SafePointer (&v), write] (const std::string& path)
            {
                if (safe == nullptr) return;
                write (path, [safe, path] (const std::string& problem)
                {
                    if (safe == nullptr) return;
                    const auto written = juce::File (juce::String::fromUTF8 (path.c_str())).getFileName();
                    safe->say (problem.empty() ? "Writing " + written : juce::String::fromUTF8 (problem.c_str()), ! problem.empty());
                });
            });
        }, isEnabled);
    }
};

juce::PopupMenu fileMenu (Maker m)
{
    auto& source = m.source;
    m.add ("Add a Folder of Music...", Does::addMusic);
    if (m.host.act)
    {
        Maker from { m.view, m.source, m.host };
        from.add ("rekordbox XML...", Does::importRekordbox);
        from.add ("Serato...", Does::importSerato);
        from.add ("A Playlist (M3U)...", Does::importPlaylist);
        m.menu.addSubMenu ("Import from", from.menu);
    }
    m.menu.addSeparator();

    std::vector<TrackId> shown;
    for (auto& item : m.view.library().table().items()) shown.push_back (item.track->id);
    const auto list = juce::File::createLegalFileName (m.view.library().crates().nameOfChoice());
    const auto* state = source.state().get();
    m.addExport ("Export This List as a Playlist...", (list.isEmpty() ? juce::String ("Playlist") : list) + ".m3u8", "*.m3u8", ! shown.empty(),
                 [&source, shown] (const std::string& path, Source::Done done) { source.exportTracks (shown, path, std::move (done)); });
    m.addExport ("Export What Was Played...", "Track list.txt", "*.txt;*.m3u8", true, [&source] (const std::string& path, Source::Done done) { source.exportHistory (path, std::move (done)); });
    m.addExport ("Export the Planned Set as Sound...", "Set.wav", "*.wav;*.flac", state != nullptr && state->plan != nullptr && ! state->plan->items.empty(),
                 [&source] (const std::string& path, Source::Done done) { source.exportSet (path, std::move (done)); });
    m.menu.addSeparator();
    m.add (state != nullptr && state->isRecording ? "Stop Recording" : "Record", Action::record);
    m.add ("Show the Recordings", Does::showRecordings);
    m.menu.addSeparator();
    m.add ("Settings...", Does::settings);
   #if ! JUCE_MAC
    m.add ("Quit", Does::quit);
   #endif
    return m.menu;
}

juce::PopupMenu editMenu (Maker m)
{
    m.add ("Undo in the Set", Action::undo);
    m.add ("Undo in the Library", [&v = m.view, &s = m.source] { s.undoInLibrary ([safe = juce::Component::SafePointer (&v)] (std::string what)
    {
        if (safe) safe->say (what.empty() ? juce::String ("There is nothing to take back") : "Undone: " + juce::String::fromUTF8 (what.c_str()), false);
    }); });
    m.menu.addSeparator();
    m.add ("Search", Action::search);
    m.add ("Select All Tracks", Action::selectAll);
    m.add ("Rename", Action::rename);
    m.add ("Track Info", Action::trackInfo);
    m.add ("Take out of the Crate", Action::removeRows);
    return m.menu;
}

juce::PopupMenu deckMenu (Maker m)
{
    const int focused = m.view.focusedDeck();
    const auto& now = m.source.snapshot().decks[(std::size_t) focused];
    const bool isLoaded = m.source.deck (focused).track != nullptr;
    m.menu.addSectionHeader ("Deck " + juce::String (focused + 1));
    m.add (now.isPlaying ? "Pause" : "Play", Action::play, 0, isLoaded);
    m.add ("Sync", Action::sync, 0, isLoaded, now.followsTempo);
    m.add ("Loop", Action::loop, 0, isLoaded, now.loopBeats > 0.0);
    m.add ("Loop In", Action::loopIn, 0, isLoaded);
    m.add ("Loop Out", Action::loopOut, 0, isLoaded);
    m.add ("Reloop", Action::reloop, 0, isLoaded);
    m.add ("Headphones", Action::headphones);
    m.menu.addSeparator();
    m.add ("Load What Is Chosen on the Left", Action::loadLeft);
    m.add ("Load What Is Chosen on the Right", Action::loadRight);
    m.menu.addSeparator();
    for (int d = 0; d < 4; ++d) m.menu.addSubMenu ("Deck " + juce::String (d + 1), m.view.deckView (d).menu());
    return m.menu;
}

juce::PopupMenu setMenu (Maker m)
{
    using session::Mode;
    auto& source = m.source;
    const auto state = source.state();
    const auto mode = state != nullptr ? state->mode : Mode::idle;
    const bool isRunning = mode != Mode::idle;

    if (! isRunning) m.add ("Start", [&source] { source.startSet(); }, source.hasMusic());
    else             m.add (mode == Mode::paused ? "Resume" : "Pause", [&source, on = mode != Mode::paused] { source.pauseSet (on); });
    m.add (mode == Mode::handsOn ? "Give Back" : "Take Over", Action::handOver, 0, isRunning);
    m.add ("Give Back Every Control I Hold", [&source] { source.letGoOfAll(); });
    m.menu.addSeparator();
    for (const int bars : { 8, 16, 32 }) m.add ("Keep This Track Playing " + juce::String (bars) + " Bars Longer", [&source, bars] { source.keepPlaying (bars); }, mode == Mode::playing);
    m.add ("Mix into the Next Track Now", [&source] { source.skipToNext(); }, mode == Mode::playing);
    m.menu.addSeparator();
    const bool isOn = state != nullptr && state->autopilotIsOn;
    m.add ("Autopilot When Nothing Is Planned", [&source, isOn] { source.setAutopilot (! isOn); }, true, isOn);
    m.menu.addSeparator();
    m.add ("End the Set", [&source] { source.endSet(); }, isRunning);
    return m.menu;
}

juce::PopupMenu viewMenu (Maker m)
{
    auto& view = m.view;
    m.add ("2 Decks", [&view] { view.setFourDecks (false); }, true, ! view.hasFourDecks());
    m.add ("4 Decks", [&view] { view.setFourDecks (true); }, true, view.hasFourDecks(), shortcutText (Action::fourDecks));
    m.add ("Big Library", Action::bigLibrary, 0, true, view.isLibraryBig());
    m.menu.addSeparator();
    using Style = WaveZone::Style;
    Maker waves { view, m.source, m.host };
    for (const auto& [name, style] : { std::pair ("Bass, Mids and Highs", Style::bands), std::pair ("In the Color of the Deck", Style::deckColor), std::pair ("Stems", Style::stems) })
        waves.add (name, [&view, s = style] { view.waves().setStyle (s); }, true, view.waves().getStyle() == style);
    m.menu.addSubMenu ("Waves", waves.menu);
    m.add ("Zoom In", Action::zoomIn);
    m.add ("Zoom Out", Action::zoomOut);
    m.add ("Usual Heights", [&view] { view.resetHeights(); });
    m.menu.addSeparator();
    for (const auto& [name, mode] : { std::pair ("Cues", PadGrid::Mode::hotCue), std::pair ("Loops", PadGrid::Mode::loop), std::pair ("Jumps", PadGrid::Mode::jump),
                                      std::pair ("Rolls", PadGrid::Mode::roll), std::pair ("Samples", PadGrid::Mode::sample) })
        m.add ("Pads: " + juce::String (name), [&view, p = mode] { for (int d = 0; d < 4; ++d) view.deckView (d).padGrid().setMode (p); });
    return m.menu;
}

juce::PopupMenu helpMenu (Maker m)
{
    m.add ("How to Play", Does::manual);
    m.add ("How Agents Play", Does::agentGuide);
    m.add ("Keys", Does::keys);
    m.menu.addSeparator();
    m.add ("Report a Problem", Does::report);
    m.add ("Source Code", Does::sourceCode);
    m.add ("About Spritz DJ", Does::about);
    return m.menu;
}
}

juce::StringArray menuNames()           { return { "File", "Edit", "Deck", "Mixer", "Set", "View", "Help" }; }

juce::PopupMenu menuNamed (const juce::String& name, MainView& view, Source& source, const MainView::Host& host)
{
    const Maker maker { view, source, host };
    if (name == "File")     return fileMenu (maker);
    if (name == "Edit")     return editMenu (maker);
    if (name == "Deck")     return deckMenu (maker);
    if (name == "Mixer")    return mixerMenu (source);
    if (name == "Set")      return setMenu (maker);
    if (name == "View")     return viewMenu (maker);
    return helpMenu (maker);
}

juce::PopupMenu allMenus (MainView& view, Source& source, const MainView::Host& host)
{
    juce::PopupMenu menu;
    for (auto& name : menuNames()) menu.addSubMenu (name, menuNamed (name, view, source, host));
    return menu;
}
}
