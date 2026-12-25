#include "ChannelStrip.h"
#include "ui/controls/HoldMark.h"

namespace spritz::ui
{
using engine::DeckParam;

void LevelMeter::feed (float peakGain, double seconds)
{
    ballistics.update (peakGain > 1.0e-5f ? 20.0f * std::log10 (peakGain) : -100.0f, seconds);
    const int length = isVertical ? getHeight() : getWidth();
    const int now = meterPixels (ballistics.level, length), peak = meterPixels (ballistics.peak, length);
    if (now == drawn && peak == drawnPeak) return;
    drawn = now;
    drawnPeak = peak;
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)      { drawMeterBar (g, getLocalBounds().toFloat(), ballistics.level, ballistics.peak, isVertical); }

//==============================================================================
namespace
{
constexpr int headHeight = 22, labelHeight = 12, meterWidth = 6;

juce::String nameFor (int deck, const char* what)       { return juce::String (what) + ", Deck " + juce::String (deck + 1); }
booth::Button killOf (int band)                         { return (booth::Button) ((int) booth::Button::killLow + band); }
float mostOf (int deck, DeckParam p)                    { return engine::infoFor (engine::deckParam (deck, p)).max; }
}

ChannelStrip::ChannelStrip (Source& s, int d)
    : deck (d), source (s), fader (volumeSpec (nameFor (d, "Volume")), Fader::Direction::vertical), faderLink (fader, s, engine::deckParam (d, DeckParam::fader)),
      headphones (nameFor (d, "Headphones"), {})
{
    const auto add = [&] (ValueSpec spec, const char* name, auto&& makeLink)
    {
        Row row { std::make_unique<Knob> (std::move (spec), Knob::Size::small, true), nullptr, name };
        row.link = makeLink (*row.knob);
        addAndMakeVisible (*row.knob);
        rows.push_back (std::move (row));
    };
    const auto one = [&] (DeckParam p) { return [&s, d, p] (Knob& k) { return std::make_unique<ParamLink> (k, s, engine::deckParam (d, p)); }; };

    add (trimSpec (nameFor (d, "Trim"), mostOf (d, DeckParam::trim)), "Trim", one (DeckParam::trim));
    add (equalizerSpec (nameFor (d, "High"), mostOf (d, DeckParam::high)), "High", one (DeckParam::high));
    add (equalizerSpec (nameFor (d, "Mid"), mostOf (d, DeckParam::mid)), "Mid", one (DeckParam::mid));
    add (equalizerSpec (nameFor (d, "Low"), mostOf (d, DeckParam::low)), "Low", one (DeckParam::low));
    add (filterSpec (nameFor (d, "Filter")), "Filter", [&s, d] (Knob& k)
    {
        return std::make_unique<ParamLink> (k, s, std::vector { engine::deckParam (d, DeckParam::lowPass), engine::deckParam (d, DeckParam::highPass) },
                                            [&s, d] { return (double) s.filter (d); }, [&s, d] (double v) { s.setFilter (d, (float) v); });
    });

    for (int band = 0; band < 3; ++band) rows[(std::size_t) (3 - band)].band = band;       // low is the third below the trim

    addAndMakeVisible (fader);
    addAndMakeVisible (meter);
    addAndMakeVisible (headphones);
    headphones.setIcon (Icon::headphones);
    headphones.setHint ("Hear this deck in the headphones. Hold Shift for this one and no other");
    headphones.onPress = [this] { source.press (deck, booth::Button::headphones, juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? 1 : 0); };
    headphones.onRelease = [this] { source.release (deck, booth::Button::headphones); };
}

void ChannelStrip::setMirrored (bool m)
{
    isMirrored = m;
    resized();
}

void ChannelStrip::frame (double seconds)
{
    const auto& now = source.snapshot();
    for (auto& row : rows)
    {
        row.link->frame (seconds);
        if (const bool held = row.link->isHeld(); std::exchange (row.isHeld, held) != held) repaint (row.label);
        const bool killed = row.band >= 0 && source.deck (deck).isKilled[(std::size_t) row.band];
        if (std::exchange (row.isKilled, killed) != killed) repaint (row.label);
    }

    faderLink.frame (seconds);
    if (const bool held = faderLink.isHeld(); std::exchange (isFaderHeld, held) != held) repaint (faderMark());
    const auto& state = now.decks[(std::size_t) deck];
    meter.feed (juce::jmax (state.peakBeforeFader[0], state.peakBeforeFader[1]), seconds);
    headphones.setLit (now.value (engine::deckParam (deck, DeckParam::cue)) > 0.5f);
    if (const float s = now.value (engine::deckParam (deck, DeckParam::crossfaderSide)); std::exchange (side, s) != s) repaint (numberArea());
}

juce::Rectangle<int> ChannelStrip::faderMark() const    { return { fader.getBounds().getCentreX() - 6, 5, 12, 14 }; }

void ChannelStrip::resized()
{
    auto area = getLocalBounds().withTrimmedTop (headHeight);
    const bool isNarrow = getWidth() < 68;
    auto knobs = isMirrored ? area.removeFromRight (isNarrow ? 34 : 44) : area.removeFromLeft (isNarrow ? 34 : 44);

    const int pitch = juce::jmin (52, knobs.getHeight() / (int) rows.size());
    for (auto& row : rows)
    {
        auto cell = knobs.removeFromTop (pitch);
        row.knob->setBounds (cell.removeFromTop (27));
        row.label = cell.withHeight (labelHeight);
    }

    const int bottom = pitch * (int) rows.size();
    area.setHeight (bottom);
    headphones.setBounds (area.removeFromBottom (20).withSizeKeepingCentre (juce::jmin (26, area.getWidth()), 20));
    area.removeFromBottom (6);
    auto level = isMirrored ? area.removeFromLeft (meterWidth) : area.removeFromRight (meterWidth);
    meter.setBounds (level.withTrimmedTop (4).withTrimmedBottom (2));
    fader.setBounds (area.withSizeKeepingCentre (juce::jmin (26, area.getWidth()), area.getHeight()));
}

void ChannelStrip::paint (juce::Graphics& g)
{
    const auto number = numberArea();
    g.setColour (color::text);
    drawText (g, juce::String (deck + 1), TextStyle::strong, number.withTrimmedBottom (4), juce::Justification::centred);
    const auto line = juce::Rectangle<int> (16, 2).withCentre ({ number.getCentreX(), number.getBottom() - 2 });
    g.setColour (color::deck[(std::size_t) deck]);
    g.fillRect (line);

    if (side != 0.0f)
    {
        g.setColour (color::text3);
        drawText (g, side < 0.0f ? "A" : "B", TextStyle::small, line.translated (22, -8).withSize (12, 12));
    }

    for (auto& row : rows)
    {
        const bool isWide = row.label.getWidth() >= 40;
        if (row.isKilled || (&row == hoveredKill && row.band >= 0)) fillRounded (g, row.label.reduced (isWide ? 4 : 1, 0).toFloat(), row.isKilled ? color::on : color::control, 2.0f);
        g.setColour (row.isKilled ? color::ink : row.isHeld ? color::text : color::text3);
        drawText (g, row.name, TextStyle::small, row.isHeld ? row.label.withTrimmedLeft (isWide ? 10 : 8) : row.label, juce::Justification::centred);
        if (row.isHeld) drawHoldMark (g, { (float) row.label.getX() + (isWide ? 6.0f : 4.0f), (float) row.label.getCentreY() });
    }

    if (isFaderHeld) drawHoldMark (g, faderMark().toFloat().getCentre());
}

void ChannelStrip::mouseDown (const juce::MouseEvent& e)
{
    for (auto& row : rows)
        if (row.isHeld && row.label.withWidth (12).contains (e.getPosition())) return row.link->giveBack();
    for (auto& row : rows)
        if (row.band >= 0 && row.label.contains (e.getPosition()) && ! e.mods.isPopupMenu())
        {
            pressedKill = row.band;
            return source.press (deck, killOf (pressedKill));
        }
    if (isFaderHeld && faderMark().contains (e.getPosition())) return faderLink.giveBack();
    if (e.mods.isPopupMenu() || numberArea().contains (e.getPosition())) openMenu();
}

void ChannelStrip::mouseUp (const juce::MouseEvent&)
{
    // The booth turns it back if it was held for long.
    if (const int band = std::exchange (pressedKill, -1); band >= 0) source.release (deck, killOf (band));
}

void ChannelStrip::mouseMove (const juce::MouseEvent& e)
{
    const Row* now = nullptr;
    for (auto& row : rows) if (row.band >= 0 && row.label.contains (e.getPosition())) now = &row;
    if (std::exchange (hoveredKill, now) != now) repaint();
}

void ChannelStrip::openMenu()
{
    juce::PopupMenu menu;
    const auto id = engine::deckParam (deck, DeckParam::crossfaderSide);
    menu.addSectionHeader ("Crossfader");
    for (const auto& [name, value] : { std::pair ("Left side", -1.0f), std::pair ("Neither, always open", 0.0f), std::pair ("Right side", 1.0f) })
        menu.addItem (name, true, side == value, [&s = source, id, v = value] { s.set (id, v); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (numberArea())));
}

Hint ChannelStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    for (auto& row : rows)
        if (row.isHeld && row.label.withWidth (12).contains (p)) return { row.knob->spec().name + ", held by you", { { "Click the hand", "Give it back" } } };
    for (auto& row : rows)
        if (row.band >= 0 && row.label.contains (p)) return { row.knob->spec().name + (row.isKilled ? ", cut" : ""), { { "Click", row.isKilled ? "Bring it back" : "Cut it" }, { "Hold", "Cut for as long" } } };
    if (numberArea().contains (p)) return { "Channel " + juce::String (deck + 1), { { "Click", "Side of the crossfader" } } };
    return { "Channel " + juce::String (deck + 1), {} };
}
}
