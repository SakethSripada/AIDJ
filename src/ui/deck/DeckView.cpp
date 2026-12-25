#include "DeckView.h"
#include "ui/support/Format.h"
#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"

namespace spritz::ui
{
using Action = booth::Button;
using Lamp = booth::DeckStatus::Lamp;

namespace
{
ValueSpec pitchSpec (int deck)
{
    ValueSpec s;
    s.name = "Tempo, Deck " + juce::String (deck + 1);

    // Down is faster, as on every turntable and player.
    s.range = { -0.08, 0.08, [] (double low, double high, double f) { return high + (low - high) * f; }, [] (double low, double high, double v) { return (high - v) / (high - low); } };
    s.print = [] (double v) { return percentText (1.0 + v); };
    s.read = [] (const juce::String& t) -> std::optional<double> { return t.containsAnyOf ("0123456789") ? std::optional (t.retainCharacters ("0123456789.-").getDoubleValue() / 100.0) : std::nullopt; };
    s.detent = 0.0;
    return s;
}

bool isLampOn (Lamp lamp, double seconds)
{
    switch (lamp)
    {
        case Lamp::off:     return false;
        case Lamp::on:      return true;
        case Lamp::slow:    return std::fmod (seconds, 1.0) < 0.5;
        case Lamp::fast:    return std::fmod (seconds, 0.25) < 0.125;
    }
    return false;
}
}

DeckView::DeckView (Source& s, const PlannedMoves& m, int d)
    : deck (d), source (s), moves (m), header (s, d), overview (s, m, d),
      sync ("Sync", "Sync"), cue ("Cue", "Cue"), play ("Play", "Play", TextStyle::strong), platter (s, d), pads (s, d), stems (s, d),
      pitch (pitchSpec (d), Fader::Direction::vertical), effects (s, d), grid (s, d),
      loopHalve ("Half the loop", "<"), loopSize ("Size of the loop", "4 beats"), loopDouble ("Double the loop", ">"), loop ("Loop", "Loop")
{
    setOpaque (true);
    setTitle ("Deck " + juce::String (d + 1));
    for (auto* c : std::initializer_list<juce::Component*> { &header, &overview, &sync, &cue, &play, &platter, &pads, &stems, &pitch, &effects, &loopHalve, &loopSize, &loopDouble, &loop })
        addAndMakeVisible (c);
    addChildComponent (grid);
    addChildComponent (notice);
    setUpButtons();
}

void DeckView::setUpButtons()
{
    const auto wire = [this] (PressButton& b, Action what)
    {
        b.onPress = [this, what] { if (onFocus) onFocus (deck); source.press (deck, what); };
        b.onRelease = [this, what] { source.release (deck, what); };
    };

    wire (sync, Action::sync);
    wire (cue, Action::cue);
    wire (play, Action::play);
    wire (loopHalve, Action::loopHalve);
    wire (loopDouble, Action::loopDouble);
    wire (loop, Action::loop);
    loopSize.setQuiet (true);
    loopSize.onPress = [this] { openLoopSizes(); };
    sync.setHint ("Sync: beats stay on the beats of the set");
    cue.setHint ("Cue: back to the cue point, or set it while the deck stands still. Hold to hear it");
    loop.setHint ("Loop from the last beat, or go on");

    pitch.setTicks (9);
    pitch.onBegin = [this] { if (onFocus) onFocus (deck); };
    pitch.onChange = [this] (double v) { source.setTempo (deck, 1.0 + v); };
    pitch.onMenu = [this] { openMenu(); };
    header.onFocus = [this] { if (onFocus) onFocus (deck); };
    header.onSwitch = [this] { if (onSwitch) onSwitch ((deck + 2) % 4); };
    header.onMenu = [this] { openMenu(); };
    header.onShowInfo = [this] (TrackId id) { if (onShowInfo) onShowInfo (id); };
}

double DeckView::pitchNow() const
{
    const auto& now = source.snapshot();
    const auto& state = now.decks[(std::size_t) deck];
    if (state.isPlaying && ! state.isScratching && state.rate > 0.0) return state.rate - 1.0;
    const auto& track = source.deck (deck).track;
    if (state.followsTempo && track != nullptr && track->analysis != nullptr && track->analysis->grid.isValid()) return now.bpm / track->analysis->grid.bpm() - 1.0;
    return pitch.getValue();
}

DeckView::Coming DeckView::comingNow() const
{
    const auto* state = moves.state();
    if (state == nullptr || state->timeline == nullptr) return {};
    const double beat = source.snapshot().beat;
    for (auto& place : state->timeline->places)
        if (place.deck == deck && place.startBeat > beat - 1.0e-6)
            if (const auto track = source.track (place.track)) return { juce::String::fromUTF8 (track->title.c_str()), place.startBeat - beat < 0.5 ? juce::String ("Next") : "Next, " + distanceText (place.startBeat - beat) };
    return {};
}

void DeckView::frame (double seconds, double sinceLast)
{
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    const auto& status = source.deck (deck);

    if (std::exchange (isEmpty, status.track == nullptr) != (status.track == nullptr)) { showParts(); repaint(); }
    header.frame();
    grid.frame (seconds);
    if (isEmpty)
    {
        if (auto now = comingNow(); now != coming) { coming = std::move (now); repaint(); }
        return;
    }

    overview.frame();
    platter.frame (sinceLast);
    pads.frame();
    stems.frame (seconds);
    effects.frame (seconds);

    play.setLabel (state.isPlaying ? "Pause" : "Play");
    play.setLit (state.isPlaying || (status.playLamp != Lamp::slow && isLampOn (status.playLamp, seconds)));
    cue.setLit (! state.isPlaying && isLampOn (status.cueLamp, seconds));
    sync.setLit (state.followsTempo);
    loop.setLit (state.loopBeats > 0.0);
    loopSize.setLabel (form == Form::full ? beatsText (status.loopPower) : shortBeatsText (status.loopPower));
    pitch.setValue (pitchNow());
}

//==============================================================================
void DeckView::setForm (Form f, bool showsRow)
{
    if (form == f && showsLowestRow == showsRow) return;
    form = f;
    showsLowestRow = showsRow;
    pads.setCompact (form != Form::full);
    stems.setCompact (form != Form::full);
    showParts();
    resized();
    repaint();
}

void DeckView::showGridPanel (bool shouldShow)
{
    if (std::exchange (isGridShown, shouldShow) == shouldShow) return;
    showParts();
    resized();
}

void DeckView::showParts()
{
    const bool isFull = form == Form::full, isMini = form == Form::mini;
    for (auto* c : std::initializer_list<juce::Component*> { &overview, &cue, &play }) c->setVisible (! isEmpty);
    for (auto* c : std::initializer_list<juce::Component*> { &sync, &stems, &pads, &loop, &loopSize, &loopHalve, &loopDouble }) c->setVisible (! isEmpty && ! isMini);
    for (auto* c : std::initializer_list<juce::Component*> { &platter, &pitch }) c->setVisible (! isEmpty && isFull);
    effects.setVisible (! isEmpty && isFull && showsLowestRow);
    if (isFull && ! showsLowestRow) for (auto* c : { &loop, &loopSize, &loopHalve, &loopDouble }) c->setVisible (false);

    grid.setVisible (isGridShown && ! isEmpty && ! isMini);
    grid.setCompact (! isFull);
    if (! grid.isVisible()) return;
    pads.setVisible (false);
    stems.setVisible (false);
    if (! isFull) for (auto* c : { &sync, &cue, &play, &loop, &loopSize, &loopHalve, &loopDouble }) c->setVisible (false);
}

void DeckView::resized()
{
    auto area = getLocalBounds().withTrimmedLeft (size::deckEdge).reduced (size::inset, 0);
    if (form == Form::full) layOutFull (area.withTrimmedTop (4).withTrimmedBottom (size::inset));
    else                    layOutCompact (area.withTrimmedTop (3).withTrimmedBottom (6));
}

void DeckView::layOutFull (juce::Rectangle<int> area)
{
    header.setBounds (area.removeFromTop (46));
    area.removeFromTop (4);
    // A notice lies over the overview, because nothing may move away under a pointer.
    overview.setBounds (area.removeFromTop (40));
    notice.setBounds (overview.getBounds().withSizeKeepingCentre (overview.getWidth(), 26));
    area.removeFromTop (size::relatedGap);

    if (showsLowestRow)
    {
        auto row = area.removeFromBottom (25);
        area.removeFromBottom (size::relatedGap);
        loop.setBounds (row.removeFromRight (52));
        row.removeFromRight (size::gap);
        loopDouble.setBounds (row.removeFromRight (24));
        row.removeFromRight (size::gap);
        loopSize.setBounds (row.removeFromRight (56));
        row.removeFromRight (size::gap);
        loopHalve.setBounds (row.removeFromRight (24));
        row.removeFromRight (12);
        effects.setBounds (row);
    }

    auto buttons = area.removeFromLeft (64);
    const int unit = (buttons.getHeight() - 2 * size::gap) / 11;
    sync.setBounds (buttons.removeFromTop (juce::jmax (22, unit * 2)));
    buttons.removeFromTop (size::gap);
    play.setBounds (buttons.removeFromBottom ((buttons.getHeight() - size::gap) * 6 / 10));
    buttons.removeFromBottom (size::gap);
    cue.setBounds (buttons);

    area.removeFromLeft (10);
    platter.setBounds (area.removeFromLeft (juce::jmin (area.getHeight(), 164)));
    area.removeFromLeft (12);
    pitch.setBounds (area.removeFromRight (28));
    area.removeFromRight (8);
    stems.setBounds (area.removeFromRight (juce::jlimit (84, 140, area.getWidth() * 27 / 100)));
    grid.setBounds (area.withRight (stems.getRight()));
    area.removeFromRight (12);
    pads.setBounds (area);
}

void DeckView::layOutCompact (juce::Rectangle<int> area)
{
    const auto placeRow = [] (juce::Rectangle<int>& row, juce::Component& c, int width, int gapAfter = size::gap)
    {
        c.setBounds (row.removeFromLeft (width));
        row.removeFromLeft (gapAfter);
    };

    if (form == Form::mini)
    {
        auto buttons = area.removeFromLeft (56).withTrimmedTop (3);
        cue.setBounds (buttons.removeFromTop ((buttons.getHeight() - size::gap) / 2));
        buttons.removeFromTop (size::gap);
        play.setBounds (buttons);
        area.removeFromLeft (size::relatedGap);
        header.setBounds (area.removeFromTop (44));
        overview.setBounds (area.withTrimmedTop (2));
        notice.setBounds (area.removeFromTop (26));
        return;
    }

    header.setBounds (area.removeFromTop (44));
    area.removeFromTop (2);
    const int rowHeight = juce::jlimit (22, 30, (area.getHeight() - 30) * 3 / 10);
    grid.setBounds (area.withTop (area.getBottom() - 2 * rowHeight - 5));
    pads.setBounds (area.removeFromBottom (rowHeight));
    area.removeFromBottom (5);
    auto row = area.removeFromBottom (rowHeight);
    area.removeFromBottom (5);
    overview.setBounds (area);
    notice.setBounds (area.withHeight (26));

    const bool isWide = row.getWidth() > 640;
    placeRow (row, cue, isWide ? 64 : 44);
    placeRow (row, play, isWide ? 80 : 54);
    placeRow (row, sync, isWide ? 56 : 44, 10);
    loop.setBounds (row.removeFromRight (isWide ? 56 : 42));
    row.removeFromRight (size::gap);
    loopDouble.setBounds (row.removeFromRight (20));
    row.removeFromRight (2);
    loopSize.setBounds (row.removeFromRight (30));
    row.removeFromRight (2);
    loopHalve.setBounds (row.removeFromRight (20));
    row.removeFromRight (10);
    stems.setBounds (row);
}

void DeckView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::deck[(std::size_t) deck]);
    g.fillRect (0, 0, size::deckEdge, getHeight());
    if (! isEmpty) return;

    g.setColour (color::text3);
    if (coming.title.isEmpty()) return drawText (g, "Drop a track here", TextStyle::body, getLocalBounds(), juce::Justification::centred);
    auto lines = getLocalBounds().reduced (size::inset * 4, 0).withSizeKeepingCentre (juce::jmax (0, getWidth() - size::inset * 8), 40);
    drawText (g, coming.when, TextStyle::small, lines.removeFromBottom (18), juce::Justification::centred);
    g.setColour (color::text2);
    drawText (g, coming.title, TextStyle::strong, lines, juce::Justification::centred);
}

void DeckView::paintOverChildren (juce::Graphics& g)
{
    if (! isDropTarget) return;
    g.setColour (dropAnswer.isAllowed ? color::deck[(std::size_t) deck] : color::textOff);
    g.drawRect (getLocalBounds(), 2);
    if (dropAnswer.text.isEmpty()) return;

    // Where notices of the deck are too, so that its controls stay in view.
    const int width = juce::roundToInt (textWidth (dropAnswer.text, TextStyle::strong)) + 28;
    const auto over = overview.getHeight() > 0 ? overview.getBounds() : getLocalBounds();
    const auto place = over.withSizeKeepingCentre (juce::jmin (width, over.getWidth()), 26);
    drawFloating (g, place.toFloat(), color::menu, size::radiusControl);
    g.setColour (dropAnswer.isAllowed ? color::text : color::warning);
    drawText (g, dropAnswer.text, TextStyle::strong, place, juce::Justification::centred);
}

void DeckView::showNotice (const juce::String& text, std::vector<NoticeBar::Choice> choices)
{
    notice.show (text, std::move (choices));
    notice.toFront (false);
}

//==============================================================================
void DeckView::openMenu()
{
    const auto& status = source.deck (deck);
    juce::PopupMenu menu, ranges, copies;
    if (status.track == nullptr)
    {
        menu.addItem ("Bring back the last track", [safe = SafePointer (this)] { if (safe) safe->source.eject (safe->deck); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
        return;
    }
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    const auto press = [safe = SafePointer (this)] (Action b) { return [safe, b] { if (safe) { safe->source.press (safe->deck, b); safe->source.release (safe->deck, b); } }; };

    menu.addItem ("Key lock", true, state.keyLock, press (Action::keyLock));
    menu.addItem ("Quantize", true, status.quantize, press (Action::quantize));
    menu.addItem ("Slip", true, state.slip, press (Action::slip));
    menu.addSeparator();
    for (const int percent : { 8, 16, 50, 100 })
        ranges.addItem (juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (percent) + "%", true, juce::roundToInt (status.tempoRange * 100.0f) == percent,
                        [safe = SafePointer (this), percent] { if (safe) safe->source.setTempoRange (safe->deck, (float) percent / 100.0f); });
    menu.addSubMenu ("Tempo range", ranges);
    menu.addItem ("Match key to what is playing", press (Action::keySync));
    menu.addItem ("Own key again", press (Action::keyReset));
    menu.addSeparator();
    menu.addItem ("Edit the beat grid", status.track->analysis != nullptr, false, [safe = SafePointer (this)] { if (safe && safe->onEditGrid) safe->onEditGrid (safe->deck); });
    menu.addItem ("Track info", [safe = SafePointer (this), id = status.track->id] { if (safe && safe->onShowInfo) safe->onShowInfo (id); });
    for (int other = 0; other < 4; ++other)
        if (other != deck) copies.addItem ("Deck " + juce::String (other + 1), ! source.snapshot().decks[(std::size_t) other].isPlaying, false, [safe = SafePointer (this), other] { if (safe && safe->onCopy) safe->onCopy (safe->deck, other); });
    menu.addSubMenu ("Same track at the same place on", copies);
    menu.addSeparator();
    if (state.isTaken && source.state()->plan != nullptr && ! source.state()->plan->items.empty())
        menu.addItem ("Give this deck back to the plan", [safe = SafePointer (this)] { if (safe) safe->source.giveBackDeck (safe->deck); });
    menu.addItem ("Eject", ! state.isPlaying, false, [safe = SafePointer (this)] { if (safe) safe->source.eject (safe->deck); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

void DeckView::openLoopSizes()
{
    juce::PopupMenu menu;
    const int now = source.deck (deck).loopPower;
    for (int power = -5; power <= 5; ++power)
        menu.addItem (beatsText (power), true, power == now, [safe = SafePointer (this), power]
        {
            // The booth steps by halves and doubles, so that a loop that is on changes with its size.
            for (int at = safe ? safe->source.deck (safe->deck).loopPower : power; safe && at != power; at += power > at ? 1 : -1)
            {
                const auto b = power > at ? Action::loopDouble : Action::loopHalve;
                safe->source.press (safe->deck, b);
                safe->source.release (safe->deck, b);
            }
        });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (loopSize));
}

void DeckView::mouseDown (const juce::MouseEvent& e)
{
    if (onFocus) onFocus (deck);
    if (e.mods.isPopupMenu()) openMenu();
}

void DeckView::mouseDoubleClick (const juce::MouseEvent&)
{
    // An empty deck gets back what was on it, for an eject by mistake.
    if (isEmpty) source.eject (deck);
}

Hint DeckView::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    const auto name = "Deck " + juce::String (deck + 1);
    return isEmpty ? Hint { name + ", empty", { { "Drop a track", "Load" }, { "Double click", "Bring back the last one" } } } : Hint { name, {} };
}

bool DeckView::isInterestedInDragSource (const SourceDetails& d)     { return TrackDrag::read (d.description).has_value(); }
void DeckView::itemDragEnter (const SourceDetails& d)   { isDropTarget = true; itemDragMove (d); repaint(); }

void DeckView::itemDragMove (const SourceDetails& d)
{
    // Asked again with every move, because Alt may be pressed while a track is held here.
    auto answer = onAskDrop ? onAskDrop (deck, d.description) : DropAnswer();
    if (answer.text != dropAnswer.text) repaint();
    dropAnswer = std::move (answer);
}

void DeckView::itemDragExit (const SourceDetails&)      { isDropTarget = false; repaint(); }

void DeckView::itemDropped (const SourceDetails& d)
{
    isDropTarget = false;
    repaint();
    if (onDrop) onDrop (deck, d.description, juce::ModifierKeys::getCurrentModifiers());
}
}
