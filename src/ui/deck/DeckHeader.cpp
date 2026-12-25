#include "DeckHeader.h"
#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"
#include "ui/theme/PixelGrid.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include <cmath>

namespace spritz::ui
{
namespace
{
constexpr int numberWidth = 24, tempoWidth = 78, keyWidth = 40, timeWidth = 62;
constexpr double endIsNear = 30.0;              // seconds

std::optional<Key> soundingKey (const engine::DeckState& state, const TrackRef& track, float semitones)
{
    if (track == nullptr || track->analysis == nullptr || ! track->analysis->key) return {};
    const double pitch = semitones + (state.keyLock || state.rate <= 0.0 ? 0.0 : 12.0 * std::log2 (state.rate));
    return track->analysis->key->transposed (juce::roundToInt (pitch));
}
}

DeckHeader::DeckHeader (Source& s, int d) : source (s), deck (d)    { setTitle ("Deck " + juce::String (d + 1)); }

void DeckHeader::setFocused (bool f)        { if (std::exchange (isFocused, f) != f) repaint(); }

juce::Rectangle<int> DeckHeader::tempoColumn() const    { return getLocalBounds().removeFromRight (tempoWidth); }
juce::Rectangle<int> DeckHeader::keyColumn() const      { return getLocalBounds().withTrimmedRight (tempoWidth).removeFromRight (keyWidth); }
juce::Rectangle<int> DeckHeader::timeColumn() const     { return getLocalBounds().withTrimmedRight (tempoWidth + keyWidth).removeFromRight (timeWidth); }

DeckHeader::Text DeckHeader::read() const
{
    const auto& now = source.snapshot();
    const auto& state = now.decks[(std::size_t) deck];
    const auto& status = source.deck (deck);
    Text t;
    if (status.track == nullptr) return t;

    const auto& track = *status.track;
    const auto* analysis = track.analysis.get();
    const double length = analysis != nullptr ? analysis->seconds : track.seconds;
    const double own = analysis != nullptr && analysis->grid.isValid() ? analysis->grid.bpmAt (state.beat) : track.fileBpm;
    const double rate = std::abs (state.rate) > 0.01 && ! state.isScratching ? std::abs (state.rate) : state.followsTempo && own > 0.0 ? now.bpm / own : 1.0;
    const double left = (length - state.sourceSeconds) / juce::jmax (0.1, rate);

    t.track = track.id;
    t.title = juce::String (track.title.empty() ? juce::File (juce::String (track.path)).getFileNameWithoutExtension().toStdString() : track.title);
    t.artist = status.problem.empty() ? status.isLoading ? juce::String ("Loading") : juce::String (track.artist) : juce::String (status.problem);
    t.time = showsElapsed ? timeText (state.sourceSeconds) : timeLeftText (left);
    t.timeLabel = showsElapsed ? "Played" : state.loopBeats > 0.0 && state.isPlaying ? "Looping" : "Left";
    t.isEnding = state.isPlaying && state.loopBeats <= 0.0 && left < endIsNear;
    t.bpm = bpmText (own * rate);
    t.pitch = percentText (rate) + "  " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (juce::roundToInt (status.tempoRange * 100.0f));
    t.hasPicture = source.artwork (track.id).isValid();

    const auto key = soundingKey (state, status.track, now.value (engine::deckParam (deck, engine::DeckParam::semitones)));
    t.key = key ? juce::String (key->camelot()) : juce::String ("--");

    for (int other = 0; key && other < 4; ++other)
    {
        const auto& o = now.decks[(std::size_t) other];
        if (other == deck || ! o.isPlaying) continue;
        const auto sounding = soundingKey (o, source.deck (other).track, now.value (engine::deckParam (other, engine::DeckParam::semitones)));
        t.isKeyFitting = t.isKeyFitting || (sounding && isCompatible (*sounding, *key));
    }

    return t;
}

void DeckHeader::setSwitchable (bool s)      { if (std::exchange (isSwitchable, s) != s) repaint(); }

void DeckHeader::frame()
{
    if (const bool plays = source.snapshot().decks[(std::size_t) other()].isPlaying; std::exchange (isOtherPlaying, plays) != plays) repaint (otherArea());
    auto now = read();
    if (now == shown) return;

    // Most of the time only the clock goes on.
    auto same = now;
    same.time = shown.time;
    const bool isTimeOnly = same == shown;
    shown = std::move (now);
    if (isTimeOnly) repaint (timeColumn()); else repaint();
}

void DeckHeader::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto right = juce::Justification::centredRight;
    const int top = juce::jmin (26, getHeight() * 6 / 10);
    auto area = getLocalBounds();

    g.setColour (isFocused ? color::on : color::text2);
    const auto numbers = area.removeFromLeft (numberWidth);
    drawText (g, juce::String (deck + 1), TextStyle::deck, isSwitchable ? numbers.withHeight (top + 2) : numbers);
    if (isSwitchable)
    {
        const auto place = otherArea();
        g.setColour (color::text3);
        drawText (g, juce::String (other() + 1), TextStyle::label, place.withTrimmedLeft (2));
        if (isOtherPlaying) drawDot (g, { (float) place.getX() + 14.0f, (float) place.getCentreY() }, 5.0f, color::deck[(std::size_t) other()]);
    }
    if (shown.track == 0) return;

    const auto artSide = juce::jmin (36, getHeight() - 4);
    const auto art = area.removeFromLeft (artSide).withSizeKeepingCentre (artSide, artSide);
    if (const auto picture = source.artwork (shown.track); picture.isValid())
    {
        g.setOpacity (1.0f);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (picture, art.toFloat());
    }
    else
    {
        g.setColour (color::canvas);
        g.fillRect (art);
        g.setColour (color::textOff);
        drawText (g, shown.title.substring (0, 1), TextStyle::title, art, juce::Justification::centred);
    }

    area.removeFromLeft (10);
    area.setRight (timeColumn().getX() - 8);
    g.setColour (color::text);
    drawText (g, shown.title, TextStyle::title, area.withHeight (top).translated (0, 1));
    g.setColour (color::text2);
    drawText (g, shown.artist, TextStyle::body, area.withTop (top).withTrimmedBottom (3));

    const auto column = [&] (juce::Rectangle<int> place, const juce::String& value, TextStyle style, juce::Colour c, const juce::String& label)
    {
        g.setColour (c);
        drawText (g, value, style, place.withHeight (top).translated (0, 1), right);
        g.setColour (color::text3);
        drawText (g, label, TextStyle::small, place.withTop (top).withTrimmedBottom (3), right);
    };

    column (timeColumn(), shown.time, TextStyle::title, shown.isEnding ? color::warning : color::text, shown.timeLabel);
    column (keyColumn(), shown.key, TextStyle::title, shown.isKeyFitting ? color::text : color::text2, "Key");
    column (tempoColumn(), shown.bpm, TextStyle::number, color::text, shown.pitch);
}

void DeckHeader::mouseDown (const juce::MouseEvent& e)
{
    if (isSwitchable && onSwitch && otherArea().contains (e.getPosition())) return onSwitch();
    if (onFocus) onFocus();

    if (timeColumn().contains (e.getPosition()) && ! e.mods.isPopupMenu())
    {
        showsElapsed = ! showsElapsed;
        frame();
    }
    else if (onMenu && (e.mods.isPopupMenu() || tempoColumn().contains (e.getPosition()))) onMenu();
}

bool DeckHeader::isOnTitle (juce::Point<int> p) const   { return shown.track != 0 && p.x >= numberWidth && p.x < timeColumn().getX(); }

void DeckHeader::mouseDrag (const juce::MouseEvent& e)
{
    if (! isOnTitle (e.getMouseDownPosition()) || e.mods.isPopupMenu() || e.getDistanceFromDragStart() <= size::dragThreshold) return;
    TrackDrag { { shown.track }, deck }.begin (*this, e, shown.title, shown.bpm);
}

void DeckHeader::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isOnTitle (e.getPosition()) && onShowInfo) onShowInfo (shown.track);
}

Hint DeckHeader::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto name = "Deck " + juce::String (deck + 1);
    if (isSwitchable && otherArea().contains (p)) return { "Deck " + juce::String (other() + 1) + (isOtherPlaying ? ", playing" : ""), { { "Click", "Show it here" } } };
    if (shown.track == 0)               return { name, { { "Drop a track", "Load" } } };
    if (timeColumn().contains (p))      return { showsElapsed ? "Time played" : "Time left", { { "Click", showsElapsed ? "Time left" : "Time played" } } };
    if (keyColumn().contains (p))       return { shown.isKeyFitting ? "Key " + shown.key + ", fits what is playing" : "Key " + shown.key, {} };
    if (tempoColumn().contains (p))     return { "Tempo " + shown.bpm + ", " + shown.pitch, { { "Click", "Range and key lock" } } };
    return { shown.title + ", " + shown.artist, { { "Drag", "To another deck, the same place" }, { "Double click", "Track info" }, { "Right click", "More" } } };
}
}
