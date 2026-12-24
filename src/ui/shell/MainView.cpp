#include "MainView.h"
#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"

namespace aidj::ui
{
MainView::Edge::Edge()                  { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
Hint MainView::Edge::hintAt (juce::Point<int>, juce::ModifierKeys)      { return { "Height", { { "Drag", "Change" }, { "Double click", "Usual height" } } }; }

MainView::MainView (Source& s, Host h)
    : source (s), host (std::move (h)), topBar (s, moves), setStrip (s, moves), waveZone (s, moves), mixerView (s), libraryView (s, moves), nextPanel (s, moves), hints (*this)
{
    setOpaque (true);
    setTitle ("AIDJ");
    setWantsKeyboardFocus (true);
    for (int d = 0; d < 4; ++d)
    {
        auto& view = deckViews[(std::size_t) d];
        view = std::make_unique<DeckView> (s, moves, d);
        addChildComponent (*view);
        view->onFocus = [this] (int deck) { setFocusedDeck (deck); };
        view->onSwitch = [this] (int deck) { showDeck (deck); };
        view->onDrop = [this] (int deck, const juce::var& what, juce::ModifierKeys mods) { if (const auto drag = TrackDrag::read (what)) loadTo (deck, drag->tracks.front(), mods.isAltDown()); };
    }
    for (auto* c : std::initializer_list<juce::Component*> { &topBar, &setStrip, &waveZone, &mixerView, &libraryView, &nextPanel, &hints, &underWaves, &underDecks }) addAndMakeVisible (c);
    addChildComponent (notice);

    topBar.onDecksChosen = [this] (bool four) { setFourDecks (four); };
    topBar.onSettings = [this] { if (host.openSettings) host.openSettings(); };
    notice.onVisibilityChanged = [this] { wishes.hasNotice = notice.isVisible(); layOut(); };
    setStrip.onLook = [this] (double beat) { waveZone.lookAt (beat); };
    setStrip.onMixOpened = [this] (int mix) { nextPanel.showMix (mix); };
    setStrip.onProblem = nextPanel.onProblem = [this] (const juce::String& p) { say (p); };
    nextPanel.onLook = [this] (double beat) { waveZone.lookAt (beat); };
    waveZone.onMoveClicked = [this] (const PlannedMove& m) { if (m.mix != 0) nextPanel.showMix (m.mix); };
    waveZone.onDrop = [this] (int deck, const juce::var& what, juce::ModifierKeys mods) { if (const auto drag = TrackDrag::read (what)) loadTo (deck, drag->tracks.front(), mods.isAltDown()); };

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

void MainView::wireLibrary()
{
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
        view.setForm (form, to.showsLowestRow);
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
    if (source.audio().sampleRate <= 0.0) notice.show ("No audio device is open", { { "Choose one", [this] { if (host.openSettings) host.openSettings(); } } });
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
        if (now < noticeUntil[(std::size_t) d]) continue;       // the answer to something that was just tried

        if (! status.problem.empty()) { view.showNotice (juce::String (status.problem), {}); continue; }
        const double left = status.track != nullptr && deck.isPlaying && deck.rate > 0.0 ? (status.track->seconds - deck.sourceSeconds) / deck.rate : 1000.0;
        if (isHandsOn && playing == 1 && left < 60.0 && deck.loopBeats <= 0.0)
            view.showNotice ("Ends in " + juce::String (juce::roundToInt (left)) + " seconds, and nothing follows", { { "Let " + agentName (state) + " mix out", [this] { source.giveBack(); } } });
        else view.hideNotice();
    }
}

//==============================================================================
void MainView::loadTo (int deck, TrackId id, bool evenIfPlaying)
{
    using Result = booth::Booth::LoadResult;
    setFocusedDeck (deck);
    switch (source.load (deck, id, evenIfPlaying))
    {
        case Result::started:   noticeUntil[(std::size_t) deck] = 0.0; deckViews[(std::size_t) deck]->hideNotice(); break;
        case Result::notFound:  say ("The track isn't in the library any more"); break;
        case Result::deckIsPlaying:
            noticeUntil[(std::size_t) deck] = now + 8.0;
            deckViews[(std::size_t) deck]->showNotice ("Deck " + juce::String (deck + 1) + " is playing. Choose another, or hold Alt to replace it", { { "Replace it", [this, deck, id] { loadTo (deck, id, true); } } });
            break;
    }
}

int MainView::freeDeck() const
{
    const auto& snapshot = source.snapshot();
    const auto* state = moves.state();
    const auto isFree = [&] (int d)
    {
        if (snapshot.decks[(std::size_t) d].isPlaying) return false;
        if (state == nullptr || state->timeline == nullptr || state->mode != session::Mode::playing) return true;
        return std::none_of (state->timeline->places.begin(), state->timeline->places.end(),
                             [&] (auto& p) { return p.deck == d && p.endBeat > snapshot.beat && p.startBeat < snapshot.beat + 32 * 4.0; });
    };

    std::vector<int> visible;
    for (int d = 0; d < 4; ++d) if (wishes.hasFourDecks || slots[(std::size_t) d % 2] == d) visible.push_back (d);
    for (const int d : visible) if (source.deck (d).track == nullptr && isFree (d)) return d;
    if (std::find (visible.begin(), visible.end(), focused) != visible.end() && isFree (focused)) return focused;
    for (const int d : visible) if (isFree (d)) return d;
    return -1;
}

void MainView::loadFree (TrackId id)
{
    const int deck = freeDeck();
    if (deck >= 0) loadTo (deck, id);
    else say ("All decks are in use. Drag the track to one, or to the set at the top");
}

void MainView::addToSet (const std::vector<TrackId>& ids, bool isNext)
{
    const auto* state = moves.state();
    int after = 0;
    if (isNext && state != nullptr && state->timeline != nullptr)
        for (auto& p : state->timeline->places) if (! p.isLayer && p.startBeat <= source.snapshot().beat) after = p.id;

    juce::StringArray lines;
    for (int i = 0; i < (int) ids.size(); ++i)
    {
        const auto anchor = ! isNext ? juce::String() : i > 0 ? "a" + juce::String (i - 1) : after > 0 ? "i" + juce::String (after) : juce::String();
        lines.add ("a" + juce::String (i) + " = add(t" + juce::String (ids[(std::size_t) i]) + (anchor.isEmpty() ? juce::String() : ", after=" + anchor) + ")");
    }
    source.edit (lines.joinIntoString ("\n").toStdString(), isNext ? "Play next" : "Add to the set", [safe = SafePointer (this)] (std::string problem) { if (safe && ! problem.empty()) safe->say (juce::String (problem)); });
}
}
