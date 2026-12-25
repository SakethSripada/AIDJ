#include "QuitCard.h"

namespace spritz::app
{
using namespace ui;

QuitCard::QuitCard()
{
    setTitle ("Music is playing. Quit?");
    setWantsKeyboardFocus (true);
    stay.setToggleState (true, juce::dontSendNotification);
    stay.setWantsKeyboardFocus (false);
    leave.setWantsKeyboardFocus (false);
    stay.onClick = [this] { if (onStay) onStay(); };
    leave.onClick = [this] { if (onQuit) onQuit(); };
    addAndMakeVisible (stay);
    addAndMakeVisible (leave);
}

bool QuitCard::keyPressed (const juce::KeyPress& key)
{
    if (key.isKeyCode (juce::KeyPress::returnKey) || key.isKeyCode (juce::KeyPress::escapeKey)) if (onStay) onStay();
    return true;                                // no shortcut may reach a deck meanwhile
}

void QuitCard::resized()
{
    auto foot = box().reduced (20, 18).removeFromBottom (24);
    stay.setBounds (foot.removeFromRight (juce::jmax (104, stay.idealWidth())));
    foot.removeFromRight (size::relatedGap);
    leave.setBounds (foot.removeFromRight (76));
}

void QuitCard::paint (juce::Graphics& g)
{
    g.fillAll (color::deep.withAlpha (0.55f));
    fillRounded (g, box().toFloat(), color::menu, size::radiusMenu);
    g.setColour (color::outline);
    g.drawRoundedRectangle (box().toFloat().reduced (0.5f), size::radiusMenu, 1.0f);

    auto area = box().reduced (20, 18);
    g.setColour (color::text);
    drawText (g, getTitle(), TextStyle::title, area.removeFromTop (22));
    g.setColour (color::text2);
    drawText (g, "It fades out over a second, and a recording is finished.", TextStyle::body, area.removeFromTop (24));
}
}
