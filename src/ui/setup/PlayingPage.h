#pragma once

#include "ui/controls/Segmented.h"
#include "ui/setup/CheckBox.h"
#include "ui/setup/Form.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
/** How the decks behave under somebody's hands. */
class PlayingPage final : public SetupPage
{
public:
    explicit PlayingPage (SetupHost&);
    void refresh() override;
    void resized() override                     { form.setBounds (getLocalBounds()); }

private:
    Form form;
    Segmented cue { "Cue button", { { Icon::none, "Hold", "Plays from the cue as long as the button is held", {} }, { Icon::none, "Play", "Goes to the cue, and plays when the button is let go", {} } } };
    Segmented snap { "Quantize", { { Icon::none, "1/4", "Cues and loops go to quarters of a beat", {} }, { Icon::none, "1/2", "Cues and loops go to half beats", {} },
                                   { Icon::none, "1", "Cues and loops go to beats", {} }, { Icon::none, "4", "Cues and loops go to bars", {} } } };
    CheckBox firstCue { "Start at the first cue if there is no main cue" };
    CheckBox goesOn { "Keep playing when a track is loaded over another" };
    CheckBox resets { "Reset equalizer and filter" };
    CheckBox repeats { "Repeat its last bars if nothing else plays" };
    Segmented brake { "Brake", { { Icon::none, "0.5 s", {}, {} }, { Icon::none, "1 s", {}, {} }, { Icon::none, "2 s", {}, {} }, { Icon::none, "4 s", {}, {} } } };
    Segmented spinback { "Spinback", { { Icon::none, "0.5 s", {}, {} }, { Icon::none, "1 s", {}, {} }, { Icon::none, "2 s", {}, {} }, { Icon::none, "4 s", {}, {} } } };
    int cueRow;

    void change (const std::function<void (booth::Settings&)>&);
};
}
