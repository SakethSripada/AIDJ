#include "AboutPage.h"

namespace spritz::ui
{
AboutPage::AboutPage (SetupHost& h) : SetupPage (h)
{
    constexpr std::array places { SetupHost::Place::source, SetupHost::Place::license, SetupHost::Place::credits, SetupHost::Place::files };
    for (std::size_t i = 0; i < links.size(); ++i)
    {
        links[i].onClick = [this, place = places[i]] { host.open (place); };
        addAndMakeVisible (links[i]);
    }
}

void AboutPage::resized()
{
    auto row = getLocalBounds().withY (128).withHeight (size::controlHeight);
    for (auto& l : links)
    {
        l.setBounds (row.removeFromLeft (l.idealWidth()));
        row.removeFromLeft (size::relatedGap);
    }
}

void AboutPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    g.setColour (color::text);
    drawText (g, "Spritz DJ", TextStyle::number, area.removeFromTop (30));
    g.setColour (color::text2);
    drawText (g, "Version " + text (host.version()), TextStyle::body, area.removeFromTop (20));
    area.removeFromTop (14);
    for (auto& line : wrapText ("Free software under the GNU Affero General Public License, version 3. You may use, change and share it, and whoever gets a changed version from you has a right to its source.", TextStyle::body, getWidth(), 3))
        drawText (g, line, TextStyle::body, area.removeFromTop (18));
}
}
