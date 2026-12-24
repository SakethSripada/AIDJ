#pragma once

#include "ui/agent/NextPanel.h"
#include "ui/deck/DeckView.h"
#include "ui/library/LibraryView.h"
#include "ui/mixer/MixerView.h"
#include "ui/set/SetStrip.h"
#include "ui/shell/HintBar.h"
#include "ui/shell/Shortcuts.h"
#include "ui/shell/TopBar.h"
#include "ui/shell/WindowLayout.h"
#include "ui/wave/WaveZone.h"

namespace aidj::ui
{
/** Everything in the window. It places the zones, hands out frames, and carries out the keys. */
class MainView final : public juce::Component, public juce::DragAndDropContainer, private FrameClock::Client
{
public:
    /** What only the program around the window can do. */
    struct Host
    {
        std::function<void()> openSettings, chooseFolder;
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

    bool perform (const Shortcut&);
    void say (const juce::String& text)         { hints.say (text); }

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
    HintBar hints;
    Edge underWaves, underDecks;

    WindowLayout::Wishes wishes;
    WindowLayout from, to;
    motion::Glide change { 1.0 };               // from one layout to the other
    std::array<int, 2> slots { 0, 1 };          // the decks shown in the two-deck layout
    int focused = 0, heightBefore = 0;
    double slowAt = 0.0, now = 0.0;
    std::array<double, 4> noticeUntil {};
    std::vector<HeldKey> heldKeys;

    void frame (double seconds) override;
    void layOut();
    void changeLayout (WindowLayout::Wishes);
    void place();
    void chooseLanes();
    void updateNotices();
    void wireLibrary();
    void addToSet (const std::vector<TrackId>&, bool isNext);
    void press (int deck, booth::Button, int argument, bool isDown);
    void releaseKeys (const std::function<bool (const HeldKey&)>&);
    void showDeck (int);
};
}
