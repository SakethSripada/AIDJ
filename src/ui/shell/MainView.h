#pragma once

#include "ui/agent/NextPanel.h"
#include "ui/deck/DeckView.h"
#include "ui/library/LibraryView.h"
#include "ui/library/TrackInfo.h"
#include "ui/mixer/MixerView.h"
#include "ui/set/SetStrip.h"
#include "ui/shell/HintBar.h"
#include "ui/shell/Shortcuts.h"
#include "ui/shell/TopBar.h"
#include "ui/shell/WindowLayout.h"
#include "ui/wave/WaveZone.h"

namespace spritz::ui
{
/** Everything in the window. It places the zones, hands out frames, and carries out the keys.

    For the program around it: give it a Source and a Host, keep it in a window with a native title bar and
    LookAndFeel from ui/theme, and store saveLook(). Settings and other windows are meant to be made of the same
    parts: Button, Segmented, SearchField, TextTabs, Knob and Fader from ui/controls, askForText for a name,
    EmptyState and NoticeBar for what is missing, allShortcuts() for a list of the keys, and HintSource with a
    HintBar of their own for explanations. Colors and sizes come from Theme.h, text from drawText. */
class MainView final : public juce::Component, public juce::DragAndDropContainer, private FrameClock::Client
{
public:
    /** What only the program around the window can do. */
    struct Host
    {
        std::function<void()> openSettings, chooseFolder;
        enum class Does { addMusic, importRekordbox, importSerato, importPlaylist, showRecordings, settings, quit, manual, agentGuide, keys, report, sourceCode, about };
        std::function<void (Does)> act;         // from the menus
        /** Asks where to write a file, and calls back with its path unless that is cancelled. */
        std::function<void (const juce::String& title, const juce::String& name, const juce::String& kinds, std::function<void (std::string)>)> saveFile;
        ChooseSound chooseSound;
        /** What the program around it has to say under the top bar, asked a few times a second. */
        struct Notice { juce::String text; std::vector<NoticeBar::Choice> choices; };
        std::function<std::optional<Notice>()> notice;
        std::function<bool (int keyCode)> isKeyDown = [] (int code) { return juce::KeyPress::isKeyCurrentlyDown (code); };
    };

    MainView (Source&, Host);
    ~MainView() override;

    void setFourDecks (bool);
    bool hasFourDecks() const                   { return wishes.hasFourDecks; }
    void setLibraryBig (bool);
    bool isLibraryBig() const                   { return wishes.isLibraryBig; }
    void setFocusedDeck (int);
    int focusedDeck() const                     { return focused; }

    /** Loads where asked, or says on the deck why not. */
    void loadTo (int deck, TrackId, bool evenIfPlaying = false);
    /** Where a track can go without disturbing what is heard or planned soon; -1 for nowhere. */
    int freeDeck() const;
    void loadFree (TrackId);
    /** What a deck would do with a track that is held over it, and does when it is dropped. */
    DropAnswer dropAnswer (int deck, const juce::var&) const;
    void drop (int deck, const juce::var&, juce::ModifierKeys);
    /** The same track at the same place on another deck. */
    void copyDeck (int from, int to);

    /** Opens the tools for the beat grid of a deck, or closes them and saves. */
    void editGrid (int deck);
    /** Changes a track in place of the Next panel. */
    void showInfo (TrackId);

    /** How somebody has set up the window: heights, decks, waves and columns. As text for the program's settings file;
        what a text doesn't mention stays as it is. */
    juce::String saveLook() const;
    void restoreLook (const juce::String&);

    /** Waves and decks as high as they are at first. */
    void resetHeights()                         { wishes.waves = wishes.decks = 0; layOut(); }
    /** For the menu bar of the system. */
    juce::PopupMenu menu (const juce::String& name);

    bool perform (const Shortcut&);
    void say (const juce::String& text, bool isProblem = true)     { hints.say (text, isProblem); }

    // For tests and pictures.
    WaveZone& waves()                           { return waveZone; }
    LibraryView& library()                      { return libraryView; }
    NextPanel& next()                           { return nextPanel; }
    TopBar& bar()                               { return topBar; }
    SetStrip& set()                             { return setStrip; }
    MixerView& mixer()                          { return mixerView; }
    HintBar& hintBar()                          { return hints; }
    DeckView& deckView (int d)                  { return *deckViews[(std::size_t) d]; }

    void paint (juce::Graphics& g) override     { g.fillAll (color::ground); }
    void resized() override                     { layOut(); }
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isDown) override;
    void focusLost (FocusChangeType) override;

private:
    /** The gap between two zones, which can be dragged. */
    struct Edge final : juce::Component, HintSource
    {
        Edge();
        void mouseDown (const juce::MouseEvent&) override       { if (onBegin) onBegin(); }
        void mouseDrag (const juce::MouseEvent& e) override     { if (onDrag) onDrag (e.getEventRelativeTo (getParentComponent()).getDistanceFromDragStartY()); }
        void mouseDoubleClick (const juce::MouseEvent&) override { if (onReset) onReset(); }
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
        std::function<void()> onBegin, onReset;
        std::function<void (int)> onDrag;
    };

    struct HeldKey { int code; Shortcut shortcut; int deck; };

    Source& source;
    Host host;
    PlannedMoves moves;
    juce::SharedResourcePointer<FrameClock> clock;
    motion::Steps steps;

    TopBar topBar;
    NoticeBar notice;
    SetStrip setStrip;
    WaveZone waveZone;
    std::array<std::unique_ptr<DeckView>, 4> deckViews;
    MixerView mixerView;
    LibraryView libraryView;
    NextPanel nextPanel;
    TrackInfo trackInfo;
    HintBar hints;
    Edge underWaves, underDecks;

    WindowLayout::Wishes wishes;
    WindowLayout from, to;
    motion::Glide change { 1.0 };               // from one layout to the other
    std::array<int, 2> slots { 0, 1 };          // the decks shown in the two-deck layout
    int focused = 0, heightBefore = 0;
    double slowAt = 0.0, now = 0.0;
    std::array<double, 4> noticeUntil {};
    std::array<std::string, 4> refusals;        // the last that each deck has said
    std::vector<HeldKey> heldKeys;
    int gridDeck = -1;                          // the deck whose beat grid is being edited
    int lastLoadedDeck = -1;                    // to tell a second double click on a track from the first
    TrackId lastLoaded = 0;
    double lastLoadAt = -10.0;

    void frame (double seconds) override;
    void layOut();
    void changeLayout (WindowLayout::Wishes);
    void place();
    void chooseLanes();
    void updateNotices();
    void warnOfForgotten (int deck);
    void wireLibrary();
    void wireDecks();
    void gridClosed();
    bool cancel();
    juce::String firstToEnd() const;
    void addToSet (const std::vector<TrackId>&, bool isNext);
    void press (int deck, booth::Button, int argument, bool isDown);
    void releaseKeys (const std::function<bool (const HeldKey&)>&);
    void showDeck (int);
};
}
