#include "MainView.h"
#include "ui/shell/MainMenu.h"
#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"

namespace spritz::ui
{
MainView::Edge::Edge()                  { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
Hint MainView::Edge::hintAt (juce::Point<int>, juce::ModifierKeys)      { return { "Height", { { "Drag", "Change" }, { "Double click", "Usual height" } } }; }

MainView::MainView (Source& s, Host h)
    : source (s), host (std::move (h)), topBar (s, moves), setStrip (s, moves), waveZone (s, moves), mixerView (s), libraryView (s, moves), nextPanel (s, moves), trackInfo (s), hints (*this)
{
    setOpaque (true);
    setTitle ("Spritz DJ");
    setWantsKeyboardFocus (true);
    wireDecks();
    for (auto* c : std::initializer_list<juce::Component*> { &topBar, &setStrip, &waveZone, &mixerView, &libraryView, &nextPanel, &hints, &underWaves, &underDecks }) addAndMakeVisible (c);
    addChildComponent (notice);
    addChildComponent (trackInfo);
    trackInfo.onClose = [this] { trackInfo.setVisible (false); nextPanel.setVisible (true); grabKeyboardFocus(); };

    topBar.onDecksChosen = [this] (bool four) { setFourDecks (four); };
    topBar.onMenu = [this] (juce::Component& button) { allMenus (*this, source, host).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withDeletionCheck (*this)); };
    topBar.onSettings = [this] { if (host.openSettings) host.openSettings(); };
    notice.onVisibilityChanged = [this] { wishes.hasNotice = notice.isVisible(); layOut(); };
    setStrip.onLook = [this] (double beat) { waveZone.lookAt (beat); };
    setStrip.onMixOpened = [this] (int mix) { nextPanel.showMix (mix); };
    setStrip.onProblem = nextPanel.onProblem = [this] (const juce::String& p) { say (p); };
    nextPanel.onLook = [this] (double beat) { waveZone.lookAt (beat); };
    waveZone.onMoveClicked = [this] (const PlannedMove& m) { if (m.mix != 0) nextPanel.showMix (m.mix); };
    waveZone.onDrop = [this] (int deck, const juce::var& what, juce::ModifierKeys mods) { drop (deck, what, mods); };
    waveZone.onAskDrop = [this] (int deck, const juce::var& what) { return dropAnswer (deck, what); };
    waveZone.onEditGrid = [this] (int deck) { editGrid (deck); };
    waveZone.onProblem = [this] (const juce::String& p) { say (p); };
    waveZone.onEdit = [this] (const std::string& script, const juce::String& label)
    {
        source.edit (script, label.toStdString(), [safe = SafePointer (this), label] (std::string problem)
        {
            if (safe) safe->say (problem.empty() ? label + ". " + shortcutText (Action::undo) + " takes it back" : juce::String (problem), ! problem.empty());
        });
    };

    underWaves.onBegin = [this] { heightBefore = waveZone.getHeight(); };
    underWaves.onDrag = [this] (int by) { wishes.waves = juce::jlimit (WindowLayout::leastWaves, WindowLayout::mostWaves, heightBefore + by); layOut(); };
    underWaves.onReset = [this] { wishes.waves = 0; layOut(); };
    underDecks.onBegin = [this] { heightBefore = libraryView.getY() - size::gutter - waveZone.getBottom() - size::gutter; };
    underDecks.onDrag = [this] (int by) { wishes.decks = juce::jmax (1, heightBefore + by); layOut(); };
    underDecks.onReset = [this] { wishes.decks = 0; layOut(); };

    wireLibrary();
    setFocusedDeck (0);
    nextPanel.showPage (NextPanel::Page::next);
    clock->add (*this);
}

MainView::~MainView()       { clock->remove (*this); }

juce::PopupMenu MainView::menu (const juce::String& name)      { return menuNamed (name, *this, source, host); }

void MainView::wireDecks()
{
    for (int d = 0; d < 4; ++d)
    {
        auto& view = deckViews[(std::size_t) d];
        view = std::make_unique<DeckView> (source, moves, d);
        addChildComponent (*view);
        view->onFocus = [this] (int deck) { setFocusedDeck (deck); };
        view->onSwitch = [this] (int deck) { showDeck (deck); };
        view->onDrop = [this] (int deck, const juce::var& what, juce::ModifierKeys mods) { drop (deck, what, mods); };
        view->onAskDrop = [this] (int deck, const juce::var& what) { return dropAnswer (deck, what); };
        view->onEditGrid = [this] (int deck) { editGrid (deck); };
        view->onShowInfo = [this] (TrackId id) { showInfo (id); };
        view->onChooseSound = [this] (auto chosen) { if (host.chooseSound) host.chooseSound (std::move (chosen)); };
        view->onCopy = [this] (int first, int second) { copyDeck (first, second); };
        view->gridPanel().onClose = [this] { gridClosed(); };
    }
}

void MainView::wireLibrary()
{
    libraryView.onShowInfo = [this] (TrackId id) { showInfo (id); };
    libraryView.onSay = [this] (const juce::String& text) { say (text, false); };
    libraryView.onLoad = [this] (TrackId id) { loadFree (id); };
    libraryView.onLoadTo = [this] (int deck, TrackId id) { loadTo (deck, id); };
    libraryView.onAddToSet = [this] (auto& ids, bool isNext) { addToSet (ids, isNext); };
    libraryView.onAddFolder = [this] { if (host.chooseFolder) host.chooseFolder(); };
}

//==============================================================================
void MainView::layOut()
{
    from = to = WindowLayout::make (getLocalBounds(), wishes);
    change.jump (1.0);
    place();
}

void MainView::changeLayout (WindowLayout::Wishes w)
{
    wishes = w;
    from = to;
    to = WindowLayout::make (getLocalBounds(), wishes);
    change.jump (0.0);
    change.to (1.0, motion::time::panel);
    place();
}

void MainView::place()
{
    const auto t = (float) change.value();
    const auto between = [t] (juce::Rectangle<int> a, juce::Rectangle<int> b)
    {
        // Only heights glide. What changes its width would lay itself out anew in every frame.
        if (t >= 1.0f || a.isEmpty()) return b;
        const auto mix = [t] (int x, int y) { return juce::roundToInt ((float) x + (float) (y - x) * t); };
        return juce::Rectangle<int>::leftTopRightBottom (b.getX(), mix (a.getY(), b.getY()), b.getRight(), mix (a.getBottom(), b.getBottom()));
    };

    topBar.setBounds (to.topBar);
    notice.setBounds (to.notice);
    setStrip.setBounds (between (from.setStrip, to.setStrip));
    waveZone.setBounds (between (from.waves, to.waves));
    libraryView.setTreeWidth (to.treeWidth);
    libraryView.setBounds (between (from.library, to.library));
    nextPanel.setBounds (between (from.next, to.next));
    trackInfo.setBounds (nextPanel.getBounds());
    hints.setBounds (to.hintBar);

    mixerView.setVisible (! to.mixer.isEmpty());
    mixerView.setFourDecks (wishes.hasFourDecks);
    mixerView.setBounds (to.mixer);

    const auto form = wishes.isLibraryBig ? DeckView::Form::mini : wishes.hasFourDecks ? DeckView::Form::compact : DeckView::Form::full;
    for (int d = 0; d < 4; ++d)
    {
        auto& view = *deckViews[(std::size_t) d];
        const auto area = wishes.hasFourDecks ? to.decks[(std::size_t) d] : slots[(std::size_t) d % 2] == d ? to.decks[(std::size_t) d % 2] : juce::Rectangle<int>();
        view.setVisible (! area.isEmpty());
        view.setForm (form);
        view.setSwitchable (! wishes.hasFourDecks);
        view.setBounds (area);
    }

    const int decksEnd = to.library.getY() - size::gutter;
    underWaves.setBounds (to.waves.getX(), to.waves.getBottom(), to.waves.getWidth(), size::gutter);
    underDecks.setBounds (to.waves.getX(), decksEnd, to.waves.getWidth(), size::gutter);
    underDecks.setVisible (! wishes.isLibraryBig);
    chooseLanes();
}

void MainView::setFourDecks (bool four)
{
    topBar.setFourDecks (four);
    if (wishes.hasFourDecks == four) return;
    auto w = wishes;
    w.hasFourDecks = four;
    w.decks = 0;
    if (! four) showDeck (focused);
    changeLayout (w);
}

void MainView::setLibraryBig (bool big)
{
    if (wishes.isLibraryBig == big) return;
    auto w = wishes;
    w.isLibraryBig = big;
    changeLayout (w);
}

juce::String MainView::saveLook() const
{
    auto* look = new juce::DynamicObject();
    const juce::var text (look);
    look->setProperty ("fourDecks", wishes.hasFourDecks);
    look->setProperty ("waves", wishes.waves);
    look->setProperty ("decks", wishes.decks);
    look->setProperty ("waveStyle", (int) waveZone.getStyle());
    look->setProperty ("playhead", waveZone.playhead());
    look->setProperty ("columns", libraryView.columns().save());
    return juce::JSON::toString (text, true);
}

void MainView::restoreLook (const juce::String& text)
{
    const auto look = juce::JSON::parse (text);
    if (! look.isObject()) return;
    setFourDecks (look.getProperty ("fourDecks", wishes.hasFourDecks));
    wishes.waves = juce::jlimit (0, WindowLayout::mostWaves, (int) look.getProperty ("waves", wishes.waves));
    wishes.decks = juce::jmax (0, (int) look.getProperty ("decks", wishes.decks));
    waveZone.setStyle ((WaveZone::Style) juce::jlimit (0, 2, (int) look.getProperty ("waveStyle", (int) waveZone.getStyle())));
    waveZone.setPlayhead (juce::jlimit (0.1, 0.9, (double) look.getProperty ("playhead", waveZone.playhead())));
    libraryView.columns().restore (look.getProperty ("columns", {}).toString());
    libraryView.table().columnsChanged();
    layOut();
}

void MainView::showDeck (int d)
{
    slots[(std::size_t) d % 2] = d;
    if (! wishes.hasFourDecks) place();
    setFocusedDeck (d);
}

void MainView::setFocusedDeck (int d)
{
    focused = d;
    if (! wishes.hasFourDecks && slots[(std::size_t) d % 2] != d) return showDeck (d);
    for (auto& v : deckViews) v->setFocused (v->deck == d);
}

/** The waves show every deck that has or will have something, also those without a place of their own below. */
void MainView::chooseLanes()
{
    std::vector<int> lanes;
    const auto& snapshot = source.snapshot();
    const auto isUsed = [&] (int d)
    {
        if (snapshot.decks[(std::size_t) d].isLoaded || source.deck (d).track != nullptr) return true;
        const auto* state = moves.state();
        if (state == nullptr || state->timeline == nullptr) return false;
        return std::any_of (state->timeline->places.begin(), state->timeline->places.end(), [&] (auto& p) { return p.deck == d && p.endBeat > snapshot.beat && p.startBeat < snapshot.beat + 64 * 4.0; });
    };

    for (const int d : { 2, 0, 1, 3 }) if (wishes.hasFourDecks || slots[(std::size_t) d % 2] == d || isUsed (d)) lanes.push_back (d);
    if (lanes != waveZone.getLanes()) waveZone.setLanes (std::move (lanes));
}

//==============================================================================
void MainView::frame (double seconds)
{
    const double sinceLast = steps.next (seconds);
    now = seconds;
    source.advance (seconds);
    moves.update (source.state(), [this] (TrackId id) { return source.track (id); });

    if (change.isMoving())
    {
        change.step (sinceLast, 0.002);
        place();
    }

    waveZone.frame (seconds, sinceLast);
    setStrip.frame (seconds, sinceLast);
    for (auto& v : deckViews) if (v->isVisible()) v->frame (seconds, sinceLast);
    if (mixerView.isVisible()) mixerView.frame (seconds);
    topBar.frame (seconds);
    libraryView.frame (sinceLast);

    // Text that is read and not watched.
    if (seconds - slowAt < 0.1 && seconds >= slowAt) return;
    slowAt = seconds;
    chooseLanes();
    nextPanel.frame();
    updateNotices();
    const auto audio = source.audio();
    hints.setStatus ({ audio.sampleRate, audio.latencyMs, source.snapshot().load, audio.blockSize });
}

void MainView::updateNotices()
{
    if (auto said = host.notice ? host.notice() : std::nullopt) notice.show (said->text, std::move (said->choices));
    else if (source.audio().sampleRate <= 0.0) notice.show ("No audio device is open", { { "Choose one", [this] { if (host.openSettings) host.openSettings(); } } });
    else                                  notice.hide();

    const auto& snapshot = source.snapshot();
    const auto* state = moves.state();
    const bool isHandsOn = state != nullptr && state->mode == session::Mode::handsOn && state->giveBackBeat < 0.0;
    int playing = 0;
    for (auto& d : snapshot.decks) playing += d.isPlaying ? 1 : 0;

    for (int d = 0; d < 4; ++d)
    {
        auto& view = *deckViews[(std::size_t) d];
        const auto& status = source.deck (d);
        const auto& deck = snapshot.decks[(std::size_t) d];
        if (std::exchange (refusals[(std::size_t) d], status.notice) != status.notice && ! status.notice.empty()) say ("Deck " + juce::String (d + 1) + ": " + juce::String (status.notice));
        if (now < noticeUntil[(std::size_t) d]) continue;       // the answer to something that was just tried

        if (! status.problem.empty()) { view.showNotice (juce::String (status.problem), {}); continue; }
        const double left = status.track != nullptr && deck.isPlaying && deck.rate > 0.0 ? (status.track->seconds - deck.sourceSeconds) / deck.rate : 1000.0;
        if (isHandsOn && playing == 1 && left < 60.0 && deck.loopBeats <= 0.0)
            view.showNotice ("Ends in " + juce::String (juce::roundToInt (left)) + " seconds, and nothing follows", { { "Let " + agentName (state) + " mix out", [this] { source.giveBack(); } } });
        else view.hideNotice();
    }
}
}
