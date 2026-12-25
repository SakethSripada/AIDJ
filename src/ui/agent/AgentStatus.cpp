#include "AgentStatus.h"
#include "ui/theme/Surface.h"

namespace spritz::ui
{
using Who = AgentLine::Who;

AgentStatus::AgentStatus (Source& s, const PlannedMoves& m) : source (s), moves (m)
{
    setTitle ("Agent");
    addChildComponent (takeOver);
    addChildComponent (more);
    addChildComponent (letGo);
    more.setHint ("Pause or end the set");
    more.onClick = [this] { openMenu(); };
    takeOver.onClick = [this]
    {
        if (const auto now = does(); now == Does::start) source.startSet();
        else if (now == Does::resume) source.pauseSet (false);
        else hand();
    };
    letGo.setIconSize (11.0f);
    letGo.setHint ("Controls that you hold against the plan. A click gives all of them back");
    letGo.onClick = [this] { source.letGoOfAll(); };
}

AgentStatus::Does AgentStatus::does() const
{
    using session::Mode;
    const auto* state = moves.state();
    if (state == nullptr) return Does::nothing;
    switch (state->mode)
    {
        case Mode::idle:        return (state->plan != nullptr && ! state->plan->items.empty()) || source.hasMusic() ? Does::start : Does::nothing;
        case Mode::paused:      return Does::resume;
        case Mode::playing:     return Does::takeOver;
        case Mode::handsOn:     return state->giveBackBeat >= 0.0 ? Does::cancel : Does::giveBack;
    }
    return Does::nothing;
}

void AgentStatus::hand()
{
    switch (does())
    {
        case Does::takeOver: case Does::cancel:     return source.takeOver();
        case Does::giveBack:                        return source.giveBack();
        case Does::start: case Does::resume: case Does::nothing: return;
    }
}

void AgentStatus::openMenu()
{
    const bool isPaused = does() == Does::resume;
    juce::PopupMenu menu;
    menu.addItem (isPaused ? "Resume" : "Pause", [this, isPaused] { source.pauseSet (! isPaused); });
    menu.addItem ("End Set", [this] { source.endSet(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more));
}

void AgentStatus::frame (double seconds)
{
    struct Look { const char *label, *hint; };
    const auto now = does();
    const auto look = [now]() -> Look
    {
        switch (now)
        {
            case Does::start:       return { "Start Set", "Plays the plan. Without one, the autopilot chooses from your music" };
            case Does::resume:      return { "Resume", "The set goes on where it stopped" };
            case Does::giveBack:    return { "Give Back", "The plan goes on at the next phrase, and controls glide to where it wants them" };
            case Does::cancel:      return { "Cancel", "You keep playing" };
            case Does::takeOver: case Does::nothing: break;
        }
        return { "Take Over", "Everything stays as it sounds now, and the plan waits until you give back" };
    }();
    takeOver.setLabel (look.label);
    takeOver.setHint (look.hint);
    takeOver.setToggleState (now == Does::giveBack || now == Does::start, juce::dontSendNotification);

    const bool canHand = now != Does::nothing, isRunning = canHand && now != Does::start;
    if (takeOver.isVisible() != canHand || more.isVisible() != isRunning)
    {
        takeOver.setVisible (canHand);
        more.setVisible (isRunning);
        resized();
        repaint();
    }

    if (const int count = countHeld (source.snapshot()); std::exchange (held, count) != count)
    {
        letGo.setVisible (held >= 3 && now == Does::takeOver);
        letGo.setLabel (juce::String (held) + " held");
        resized();
        repaint();
    }

    // The words change once a second at most, or they can't be read.
    auto next = agentLine (moves, source.snapshot(), juce::Time::currentTimeMillis());
    if (next == line || (next.who == line.who && seconds - changedAt < 1.0)) return;
    line = std::move (next);
    changedAt = seconds;
    repaint();
}

void AgentStatus::resized()
{
    auto area = getLocalBounds();
    if (more.isVisible()) { more.setBounds (area.removeFromRight (24)); area.removeFromRight (4); }
    takeOver.setBounds (area.removeFromRight (84));
    letGo.setBounds (field().removeFromRight (72).reduced (2));
}

void AgentStatus::paint (juce::Graphics& g)
{
    auto area = field();
    drawSunk (g, area.toFloat(), size::radiusControl);
    const auto mark = area.removeFromLeft (26).toFloat().getCentre();

    // Full while somebody is there, an open ring for the autopilot, an empty one for nobody.
    if (line.who == Who::agent || line.who == Who::person) drawDot (g, mark, 8.0f, line.who == Who::agent ? color::agent : color::on);
    else
    {
        juce::Path ring, dashes;
        ring.addEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (mark));
        static const float pattern[] { 2.6f, 1.6f };
        g.setColour (line.who == Who::autopilot ? color::agentText : color::textOff);
        if (line.who == Who::autopilot) juce::PathStrokeType (1.5f).createDashedStroke (dashes, ring, pattern, 2);
        else                            juce::PathStrokeType (1.5f).createStrokedPath (dashes, ring);
        g.fillPath (dashes);
    }

    if (letGo.isVisible()) area.removeFromRight (76);
    g.setColour (line.who == Who::nobody ? color::text2 : color::text);
    const int name = juce::jmin (area.getWidth(), juce::roundToInt (std::ceil (textWidth (line.name, TextStyle::strong))) + 1);
    drawText (g, line.name, TextStyle::strong, area.removeFromLeft (name));
    area.removeFromLeft (size::relatedGap);
    g.setColour (color::text2);
    drawText (g, line.text, TextStyle::body, area.withTrimmedRight (6));
}

Hint AgentStatus::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    const auto* state = moves.state();
    const auto handOver = Hint::Action { "T", state != nullptr && state->mode == session::Mode::handsOn ? "Give back" : "Take over" };
    if (state == nullptr || state->agents.empty()) return { "No agent is connected", {} };
    const auto& agent = state->agents.front();
    return { juce::String (agent.name) + (agent.client.empty() ? juce::String() : " in " + juce::String (agent.client)) + (agent.doing.empty() ? juce::String() : ": " + juce::String (agent.doing)), { handOver } };
}
}
