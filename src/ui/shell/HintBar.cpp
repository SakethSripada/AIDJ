#include "HintBar.h"

namespace spritz::ui
{
namespace
{
constexpr int margin = 12;      // to the window's edge, where the menus begin too
}

HintBar::HintBar (juce::Component& w) : window (w)
{
    setOpaque (true);
    window.addMouseListener (&watcher, true);
}

HintBar::~HintBar()     { window.removeMouseListener (&watcher); }

void HintBar::setStatus (const Status& s)
{
    const auto device = s.sampleRate <= 0 ? juce::String ("No speakers or headphones chosen")
                                          : juce::String (s.sampleRate / 1000.0, s.sampleRate == std::floor (s.sampleRate / 1000.0) * 1000.0 ? 0 : 1) + " kHz    "
                                              + juce::String (s.blockSize) + " smp   " + juce::String (s.latencyMs, 1) + " ms";
    const auto dsp = s.sampleRate <= 0 ? juce::String() : "DSP " + juce::String (juce::roundToInt (s.load * 100.0)) + "%";
    if (device == status && dsp == load) return;
    status = device;
    load = dsp;
    isLoadHigh = s.load >= 0.7;
    repaint (statusArea());
}

void HintBar::say (juce::String m, bool problem)
{
    message = std::move (m);
    messageTime = clock();
    isProblem = problem;
    repaint();
}

void HintBar::refresh()     { if (window.isShowing()) lookAt (window.getMouseXYRelative(), juce::ModifierKeys::getCurrentModifiers()); }

void HintBar::lookAt (juce::Point<int> position, juce::ModifierKeys mods)
{
    if (window.getLocalBounds().contains (position))
        for (auto* c = window.getComponentAt (position); c != nullptr; c = c->getParentComponent())
            if (auto* source = dynamic_cast<HintSource*> (c))
                return show (source->hintAt (c->getLocalPoint (&window, position), mods));

    show ({});
}

void HintBar::show (Hint h)
{
    const auto same = [&]
    {
        return h.subject == hint.subject && std::equal (h.actions.begin(), h.actions.end(), hint.actions.begin(), hint.actions.end(),
                                                        [] (auto& a, auto& b) { return a.keys == b.keys && a.verb == b.verb; });
    };

    const bool isSame = same();
    const bool isRead = message.isNotEmpty() && clock() - messageTime > (isSame ? 10000u : 3000u);
    if (isSame && ! isRead) return;
    if (isRead) message.clear();
    hint = std::move (h);
    repaint (getLocalBounds().withTrimmedRight (statusArea().getWidth()));
}

// While a drag goes on, the component that began it speaks, wherever the pointer is.
void HintBar::showDrag (const juce::MouseEvent& e)
{
    for (auto* c = e.originalComponent; c != nullptr; c = c->getParentComponent())
        if (auto* source = dynamic_cast<HintSource*> (c))
            return show (source->hintAt (c->getLocalPoint (e.originalComponent, e.getPosition()), e.mods));
}

void HintBar::mouseUp (const juce::MouseEvent& e)
{
    if (statusArea().contains (e.getPosition()) && onStatusClicked) onStatusClicked();
}

void HintBar::paint (juce::Graphics& g)
{
    g.fillAll (color::ground);
    auto area = getLocalBounds().reduced (margin, 0);
    auto right = statusArea().withTrimmedRight (margin);

    if (load.isNotEmpty())
    {
        g.setColour (isLoadHigh ? color::warning : color::text2);
        drawText (g, load, TextStyle::body, right.removeFromRight (62), juce::Justification::centredRight);
    }

    g.setColour (color::text2);
    drawText (g, status, TextStyle::body, right, juce::Justification::centredRight);
    area.setRight (statusArea().getX() - size::gap);

    if (message.isNotEmpty())
    {
        g.setColour (isProblem ? color::warning : color::text);
        drawText (g, message, TextStyle::body, area);
        return;
    }

    g.setColour (color::text);
    drawText (g, hint.subject, TextStyle::body, area);
    area.removeFromLeft (juce::roundToInt (textWidth (hint.subject, TextStyle::body)) + 14);

    for (auto& a : hint.actions)
    {
        const int keys = juce::roundToInt (textWidth (a.keys, TextStyle::small)) + 1, verb = juce::roundToInt (textWidth (a.verb, TextStyle::body));
        if (area.getWidth() < keys + size::gap + verb) break;
        g.setColour (color::text);
        drawText (g, a.keys, TextStyle::small, area.removeFromLeft (keys));
        area.removeFromLeft (size::gap);
        g.setColour (color::text3);
        drawText (g, a.verb, TextStyle::body, area.removeFromLeft (verb + 1));
        area.removeFromLeft (14);
    }
}
}
