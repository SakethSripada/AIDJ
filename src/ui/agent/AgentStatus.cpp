#include "AgentStatus.h"
#include "ui/theme/Surface.h"

namespace aidj::ui
{
using Who = AgentLine::Who;

AgentStatus::AgentStatus (Source& s, const PlannedMoves& m) : source (s), moves (m)
{
    setTitle ("Agent");
    addAndMakeVisible (takeOver);
    addChildComponent (letGo);
    takeOver.onClick = [this] { hand(); };
    letGo.setIconSize (11.0f);
    letGo.setHint ("Controls that you hold against the plan. A click gives all of them back");
    letGo.onClick = [this] { source.letGoOfAll(); };
}

void AgentStatus::hand()
{
    const auto* state = moves.state();
    if (state == nullptr || state->mode != session::Mode::handsOn || state->giveBackBeat >= 0.0) source.takeOver();
    else source.giveBack();
}

void AgentStatus::frame (double seconds)
{
    const auto* state = moves.state();
    const bool isHandsOn = state != nullptr && state->mode == session::Mode::handsOn;
    takeOver.setLabel (! isHandsOn ? "Take Over" : state->giveBackBeat >= 0.0 ? "Cancel" : "Give Back");
    takeOver.setToggleState (isHandsOn && state->giveBackBeat < 0.0, juce::dontSendNotification);
    const bool canHand = isHandsOn || (state != nullptr && (! state->agents.empty() || state->mode != session::Mode::idle));
    if (takeOver.isVisible() != canHand)
    {
        takeOver.setVisible (canHand);
        resized();
        repaint();
    }
    takeOver.setEnabled (canHand);
    takeOver.setReasonWhenDisabled ("Nobody else is playing");
    takeOver.setHint (isHandsOn ? "The plan goes on at the next phrase, and controls glide to where it wants them" : "Everything stays as it sounds now, and the plan waits until you give back");

    if (const int now = countHeld (source.snapshot()); std::exchange (held, now) != now)
    {
        letGo.setVisible (held >= 3 && ! isHandsOn);
        letGo.setLabel (juce::String (held) + " held");
        resized();
        repaint();
    }

    // The words change once a second at most, or they can't be read.
    auto now = agentLine (moves, source.snapshot(), juce::Time::currentTimeMillis());
    if (now == line || (now.who == line.who && seconds - changedAt < 1.0)) return;
    line = std::move (now);
    changedAt = seconds;
    repaint();
}

void AgentStatus::resized()
{
    takeOver.setBounds (getLocalBounds().removeFromRight (84));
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
