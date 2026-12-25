#include "TopBar.h"
#include "ui/support/Format.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace spritz::ui
{
namespace { constexpr int numbersLeft = 42; }

TopBar::TopBar (Source& s, const PlannedMoves& m) : source (s), moves (m), status (s, m)
{
    setOpaque (true);
    setTitle ("Set");
    for (auto* c : std::initializer_list<juce::Component*> { &menu, &status, &decks, &settings }) addAndMakeVisible (c);
    decks.setGap (14);
    decks.onChange = [this] (int i) { if (onDecksChosen) onDecksChosen (i == 1); };
    menu.setHint ("Everything that can be done here, by name");
    menu.onClick = [this] { if (onMenu) onMenu (menu); };
    settings.onClick = [this] { if (onSettings) onSettings(); };
}

void TopBar::resized()
{
    const auto area = getLocalBounds();
    menu.setBounds (area.withTrimmedLeft (6 + leftMargin).withWidth (26).withSizeKeepingCentre (26, 24));
    settings.setBounds (area.withLeft (area.getRight() - 36).withSizeKeepingCentre (26, 24));
    status.setBounds (area.withSizeKeepingCentre (AgentStatus::idealWidth, 24));
    const int width = decks.idealWidth();
    decks.setBounds (recordArea().getX() - width - 16, 10, width, 24);
}

juce::Rectangle<int> TopBar::clockArea() const      { return { getWidth() - 36 - 50, 0, 44, getHeight() }; }
juce::Rectangle<int> TopBar::meterArea() const      { return { clockArea().getX() - 10 - 100, getHeight() / 2 - 6, 100, 12 }; }
juce::Rectangle<int> TopBar::recordArea() const     { return { meterArea().getX() - 16 - 62, 8, 62, 24 }; }

void TopBar::frame (double seconds)
{
    const auto& now = source.snapshot();
    const auto* state = moves.state();

    if (const bool records = state != nullptr && state->isRecording; std::exchange (isRecording, records) != records) recordingSince = records ? seconds : -1.0;

    Numbers n;
    n.bpm = juce::String (now.bpm, 1);
    n.place = barText (now.beat);
    n.phrase = "Bar " + juce::String ((((int) std::floor (now.beat / 4.0) % 8) + 8) % 8 + 1) + " of 8";
    n.clock = juce::Time::getCurrentTime().formatted ("%H:%M");
    n.recorded = isRecording ? timeText (seconds - recordingSince) : juce::String ("Rec");
    if (n != shown)
    {
        shown = std::move (n);
        repaint();
    }

    for (std::size_t i = 0; i < 2; ++i)
    {
        const float peak = now.masterPeak[i];
        levels[i].update (peak > 1.0e-5f ? 20.0f * std::log10 (peak) : -100.0f, seconds);
        const int pixels = meterPixels (levels[i].level, meterArea().getWidth()) * 1000 + meterPixels (levels[i].peak, meterArea().getWidth());
        if (std::exchange (drawnLevels[i], pixels) != pixels) repaint (meterArea());
    }
    status.frame (seconds);
}

void TopBar::paint (juce::Graphics& g)
{
    g.fillAll (color::grouped);
    auto area = getLocalBounds().withTrimmedLeft (numbersLeft + leftMargin);

    const auto write = [&] (const juce::String& text, TextStyle style, juce::Colour c, int width, int drop = 0)
    {
        g.setColour (c);
        drawText (g, text, style, area.removeFromLeft (width).translated (0, drop));
    };
    write (shown.bpm, TextStyle::clock, color::text, juce::roundToInt (textWidth ("000.0", TextStyle::clock)) + 5);
    write ("BPM", TextStyle::label, color::text3, 46, 2);
    write (shown.place, TextStyle::clock, color::text, juce::roundToInt (textWidth ("0000.0", TextStyle::clock)) + 5);
    write (shown.phrase, TextStyle::label, color::text3, 70, 2);

    const auto record = recordArea();
    drawDot (g, { (float) record.getX() + 7.0f, (float) record.getCentreY() }, 8.0f, isRecording ? color::record : color::textOff);
    g.setColour (isRecording ? color::text : color::text2);
    drawText (g, shown.recorded, TextStyle::label, record.withTrimmedLeft (17));

    const auto meter = meterArea();
    drawMeterBar (g, meter.withHeight (5).toFloat(), levels[0].level, levels[0].peak, false);
    drawMeterBar (g, meter.withTrimmedTop (7).toFloat(), levels[1].level, levels[1].peak, false);
    g.setColour (color::text2);
    drawText (g, shown.clock, TextStyle::body, clockArea(), juce::Justification::centredRight);
}

void TopBar::mouseDown (const juce::MouseEvent& e)      { if (recordArea().contains (e.getPosition())) source.record (! isRecording); }

Hint TopBar::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (recordArea().contains (p))              return { isRecording ? "Recording the set" : "Record the set", { { "Click", isRecording ? "Stop" : "Start" } } };
    if (meterArea().expanded (0, 10).contains (p)) return { "Level that goes out", {} };
    if (p.x < numbersLeft + 106 + leftMargin)                 return { "Tempo of the set", {} };
    if (p.x < numbersLeft + 246 + leftMargin)                 return { "Bar and beat of the set, and the bar of its phrase", {} };
    return {};
}
}
