#include "AgentCard.h"
#include "ui/setup/Page.h"
#include "ui/setup/PermissionText.h"

namespace spritz::ui
{
namespace
{
/** Watching is what it does anyway, and has a button of its own. */
std::vector<Segmented::Option> options()
{
    std::vector<Segmented::Option> list;
    for (std::size_t i = 1; i < permissionTexts.size(); ++i) list.push_back ({ Icon::none, permissionTexts[i].name, permissionTexts[i].name, {} });
    return list;
}
constexpr int usual = 1;                        // Perform: what the program is for
}

AgentCard::AgentCard() : choice ("What it may do", options())
{
    setTitle ("A new agent");
    choice.setSelected (usual);
    allow.setToggleState (true, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &choice, &allow, &notNow }) addAndMakeVisible (c);
    choice.onChange = [this] (int) { repaint(); };
    allow.onClick = [this] { if (onAnswer) onAnswer (asked.connection, permissionTexts[(std::size_t) choice.getSelected() + 1].permission); };
    notNow.onClick = [this] { if (onAnswer) onAnswer (asked.connection, session::Permission::observe); };
    setSize (width, height);
}

void AgentCard::show (const session::AgentInfo& a)
{
    if (a.connection != asked.connection) choice.setSelected (usual);
    asked = a;
    setTitle (text (a.name) + " wants to play");
    repaint();
}

void AgentCard::resized()
{
    auto area = getLocalBounds().reduced (16, 14);
    auto foot = area.removeFromBottom (size::controlHeight);
    allow.setBounds (foot.removeFromRight (84));
    foot.removeFromRight (size::relatedGap);
    notNow.setBounds (foot.removeFromRight (notNow.idealWidth()));
    choice.setBounds (area.getX(), area.getY() + 48, juce::jmin (area.getWidth(), choice.idealWidth()), size::controlHeight);
}

void AgentCard::paint (juce::Graphics& g)
{
    fillRounded (g, getLocalBounds().toFloat(), color::menu, size::radiusMenu);
    g.setColour (color::outline);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), size::radiusMenu, 1.0f);

    auto area = getLocalBounds().reduced (16, 14);
    auto title = area.removeFromTop (18);
    drawDot (g, { (float) title.removeFromLeft (14).getX() + 4.0f, (float) title.getCentreY() }, 7.0f, color::agent);
    g.setColour (color::text);
    drawText (g, getTitle(), TextStyle::strong, title);
    g.setColour (color::text2);
    drawText (g, asked.client.empty() || asked.client == asked.name ? juce::String ("What may it do?") : "It runs in " + text (asked.client) + ". What may it do?", TextStyle::body, area.removeFromTop (22));

    auto meaning = area.withTop (choice.getBottom() + 6);
    g.setColour (color::text3);
    for (auto& line : wrapText (permissionTexts[(std::size_t) choice.getSelected() + 1].meaning, TextStyle::label, meaning.getWidth(), 2))
        drawText (g, line, TextStyle::label, meaning.removeFromTop (15));
}
}
