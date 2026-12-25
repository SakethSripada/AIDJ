#include "MainView.h"
#include "ui/support/Format.h"

// How tracks get onto the decks and into the set.
namespace spritz::ui
{
void MainView::loadTo (int deck, TrackId id, bool evenIfPlaying)
{
    using Result = booth::Booth::LoadResult;

    // The second double click on a track puts it on the next deck at the same place.
    if (id == lastLoaded && lastLoadedDeck >= 0 && lastLoadedDeck != deck && now - lastLoadAt < 0.5) return copyDeck (std::exchange (lastLoadedDeck, -1), deck);
    setFocusedDeck (deck);
    const auto result = source.load (deck, id, evenIfPlaying);
    if (result == Result::started)
    {
        lastLoaded = id;
        lastLoadedDeck = deck;
        lastLoadAt = now;
        if (source.previewed().track == id) source.stopPreview();
    }

    switch (result)
    {
        case Result::started:   noticeUntil[(std::size_t) deck] = 0.0; deckViews[(std::size_t) deck]->hideNotice(); warnOfForgotten (deck); break;
        case Result::notFound:  say ("The track isn't in the library any more"); break;
        case Result::deckIsPlaying:
            noticeUntil[(std::size_t) deck] = now + 8.0;
            deckViews[(std::size_t) deck]->showNotice ("Deck " + juce::String (deck + 1) + " is playing. Choose another, or hold Alt to replace it", { { "Replace it", [this, deck, id] { loadTo (deck, id, true); } } });
            break;
    }
}

/** A bass that was cut for the last track is the usual reason why the next one sounds of nothing. */
void MainView::warnOfForgotten (int deck)
{
    using P = engine::DeckParam;
    const auto& snapshot = source.snapshot();
    const auto& status = source.deck (deck);
    std::vector<engine::ParamId> off;
    juce::StringArray names;
    for (const auto& [param, name] : { std::pair (P::low, "low"), std::pair (P::mid, "mid"), std::pair (P::high, "high") })
        if (const auto id = engine::deckParam (deck, param); snapshot.value (id) < 0.5f) { off.push_back (id); names.add (name); }
    for (int band = 0; band < 3; ++band) if (const char* name = std::array { "low", "mid", "high" }[(std::size_t) band]; status.isKilled[(std::size_t) band]) names.addIfNotAlreadyThere (name);
    const bool hasFilter = std::abs (source.filter (deck)) > 0.1f;
    if (hasFilter) names.add ("filter");
    if (names.isEmpty()) return;

    const auto text = "Still turned from the last track on deck " + juce::String (deck + 1) + ": " + names.joinIntoString (", ");
    noticeUntil[(std::size_t) deck] = now + 8.0;
    deckViews[(std::size_t) deck]->showNotice (text, { { "Reset", [this, deck, off, hasFilter]
    {
        for (const auto id : off) source.set (id, 1.0f);
        if (hasFilter) source.setFilter (deck, 0.0f);
        for (int band = 0; band < 3; ++band)
            if (const auto button = (booth::Button) ((int) booth::Button::killLow + band); source.deck (deck).isKilled[(std::size_t) band]) { source.press (deck, button); source.release (deck, button); }
        noticeUntil[(std::size_t) deck] = 0.0;
    } } });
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
    else say ("All decks are in use" + firstToEnd() + ". Drag the track to one, or to the set at the top");
}

/** ", deck 2 is free in 1:20" when all of them play. */
juce::String MainView::firstToEnd() const
{
    int first = -1;
    double least = 0.0;
    for (int d = 0; d < 4; ++d)
    {
        const auto& state = source.snapshot().decks[(std::size_t) d];
        const auto& track = source.deck (d).track;
        if (track == nullptr || ! state.isPlaying || state.rate <= 0.0 || state.loopBeats > 0.0) continue;
        const double left = (track->seconds - state.sourceSeconds) / state.rate;
        if (first < 0 || left < least) { first = d; least = left; }
    }
    return first < 0 ? juce::String() : ", deck " + juce::String (first + 1) + " ends in " + timeText (juce::jmax (0.0, least));
}

DropAnswer MainView::dropAnswer (int deck, const juce::var& what) const
{
    const auto drag = TrackDrag::read (what);
    if (! drag || drag->deck == deck) return { false, {} };
    const auto name = "Deck " + juce::String (deck + 1);
    if (source.snapshot().decks[(std::size_t) deck].isPlaying && ! juce::ModifierKeys::getCurrentModifiers().isAltDown())
        return { false, name + " is playing. Hold " + (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX ? "Option" : "Alt") + " to replace it" };
    if (drag->deck >= 0) return { true, "Copy deck " + juce::String (drag->deck + 1) + " to deck " + juce::String (deck + 1) };
    if (drag->tracks.size() > 1) return { true, "Load the first of " + juce::String ((int) drag->tracks.size()) + " on deck " + juce::String (deck + 1) };
    return { true, "Load on deck " + juce::String (deck + 1) };
}

void MainView::drop (int deck, const juce::var& what, juce::ModifierKeys mods)
{
    const auto drag = TrackDrag::read (what);
    if (! drag || drag->deck == deck) return;
    if (drag->deck >= 0 && ! source.snapshot().decks[(std::size_t) deck].isPlaying) copyDeck (drag->deck, deck);
    else loadTo (deck, drag->tracks.front(), mods.isAltDown());
}

void MainView::copyDeck (int first, int second)
{
    if (source.snapshot().decks[(std::size_t) second].isPlaying) return say ("Deck " + juce::String (second + 1) + " is playing");
    if (! hasFourDecks()) showDeck (second);
    source.copyDeck (first, second);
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
