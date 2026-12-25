#include "MixerView.h"
#include "ui/controls/HoldMark.h"

namespace spritz::ui
{
using engine::MasterParam;

namespace
{
ValueSpec crossfaderSpec()
{
    ValueSpec s;
    s.name = "Crossfader";
    s.range = { -1.0, 1.0 };
    s.detent = 0.0;
    s.print = [] (double v) { const int side = juce::roundToInt (std::abs (v) * 100.0); return side == 0 ? juce::String ("center") : juce::String (side) + (v < 0 ? "% left" : "% right"); };
    return s;
}
}

MixerView::MixerView (Source& s) : source (s), crossfader (crossfaderSpec(), Fader::Direction::horizontal), crossfaderLink (crossfader, s, engine::masterParam (MasterParam::crossfader))
{
    setOpaque (true);
    setTitle ("Mixer");
    for (int d = 0; d < 4; ++d)
    {
        strips.push_back (std::make_unique<ChannelStrip> (s, d));
        addChildComponent (*strips.back());
    }

    const auto add = [&] (ValueSpec spec, const char* name, MasterParam p, bool startsInMiddle)
    {
        Master m { std::make_unique<Knob> (std::move (spec), Knob::Size::small, startsInMiddle), nullptr, name };
        m.link = std::make_unique<ParamLink> (*m.knob, s, engine::masterParam (p));
        addAndMakeVisible (*m.knob);
        masters.push_back (std::move (m));
    };

    add (trimSpec ("Main volume", engine::infoFor (engine::masterParam (MasterParam::gain)).max), "Main", MasterParam::gain, true);
    add (volumeSpec ("Volume of the headphones"), "Phones", MasterParam::headphoneGain, false);
    auto mix = partSpec ("Headphones, from cue to main");
    mix.print = [] (double v) { return v < 0.01 ? juce::String ("cue only") : v > 0.99 ? juce::String ("main only") : juce::String (juce::roundToInt (v * 100.0)) + "% main"; };
    add (std::move (mix), "Cue mix", MasterParam::headphoneMix, false);

    addAndMakeVisible (crossfader);
    crossfader.setTicks (3);
    setFourDecks (false);
}

void MixerView::setFourDecks (bool four)
{
    hasFour = four;
    for (auto& s : strips) s->setVisible (s->deck < 2 || four);
    strips[1]->setMirrored (! four);
    resized();
}

void MixerView::frame (double seconds)
{
    for (auto& s : strips) if (s->isVisible()) s->frame (seconds);
    crossfaderLink.frame (seconds);
    for (auto& m : masters)
    {
        m.link->frame (seconds);
        if (const bool held = m.link->isHeld(); std::exchange (m.isHeld, held) != held) repaint (m.label);
    }
}

void MixerView::resized()
{
    auto area = getLocalBounds().reduced (6, 0).withTrimmedTop (4).withTrimmedBottom (6);
    crossfader.setBounds (area.removeFromBottom (24).withSizeKeepingCentre (juce::jmin (190, area.getWidth() - 40), 24));
    area.removeFromBottom (6);

    const int width = hasFour ? 61 : 84;
    auto left = area.removeFromLeft (hasFour ? 2 * width : width), right = area.removeFromRight (hasFour ? 2 * width : width);
    if (hasFour)
    {
        strips[2]->setBounds (left.removeFromLeft (width));
        strips[3]->setBounds (right.removeFromRight (width));
    }
    strips[0]->setBounds (left);
    strips[1]->setBounds (right);

    area.removeFromTop (22);
    const int pitch = juce::jmin (52, area.getHeight() / 5);
    for (auto& m : masters)
    {
        auto cell = area.removeFromTop (pitch);
        m.knob->setBounds (cell.removeFromTop (27));
        m.label = cell.withHeight (12);
    }
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    for (auto& m : masters)
    {
        g.setColour (m.isHeld ? color::text2 : color::text3);
        drawText (g, m.name, TextStyle::small, m.label.expanded (3, 0), juce::Justification::centred);
    }
}

void MixerView::mouseDown (const juce::MouseEvent& e)
{
    for (auto& m : masters) if (m.isHeld && m.label.contains (e.getPosition())) m.link->giveBack();
}
}
