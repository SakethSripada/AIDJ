#include "PlayingPage.h"

namespace spritz::ui
{
namespace
{
constexpr std::array snaps { 0.25, 0.5, 1.0, 4.0 };
constexpr std::array times { 0.5f, 1.0f, 2.0f, 4.0f };

template <class List, class Value>
int nearest (const List& list, Value v)
{
    int best = 0;
    for (int i = 1; i < (int) list.size(); ++i) if (std::abs (list[(std::size_t) i] - v) < std::abs (list[(std::size_t) best] - v)) best = i;
    return best;
}
}

PlayingPage::PlayingPage (SetupHost& h) : SetupPage (h)
{
    addAndMakeVisible (form);
    cueRow = form.addRow ("Cue button", cue, cue.idealWidth());
    const int snapRow = form.addRow ("Quantize", snap, snap.idealWidth());
    form.setNote (snapRow, "In beats. It counts on decks where Quant is on");
    form.addRow ("Loading", firstCue);
    form.addRow ({}, goesOn);
    form.addRow ({}, resets);
    form.addRow ("End of a track", repeats);
    form.addRow ("Brake", brake, brake.idealWidth());
    form.addRow ("Spinback", spinback, spinback.idealWidth());

    using Cue = booth::Settings::CueMode;
    cue.onChange = [this] (int i) { change ([=] (auto& s) { s.cueMode = i == 1 ? Cue::cuePlay : Cue::standard; }); };
    snap.onChange = [this] (int i) { change ([=] (auto& s) { s.snapBeats = snaps[(std::size_t) i]; }); };
    firstCue.onClick = [this] { change ([this] (auto& s) { s.startsAtFirstCue = firstCue.getToggleState(); }); };
    goesOn.onClick = [this] { change ([this] (auto& s) { s.goesOnAfterLoading = goesOn.getToggleState(); }); };
    resets.onClick = [this] { change ([this] (auto& s) { s.resetsMixerOnLoad = resets.getToggleState(); }); };
    repeats.onClick = [this] { change ([this] (auto& s) { s.repeatsTheEnd = repeats.getToggleState(); }); };
    brake.onChange = [this] (int i) { change ([=] (auto& s) { s.brakeSeconds = times[(std::size_t) i]; }); };
    spinback.onChange = [this] (int i) { change ([=] (auto& s) { s.spinbackSeconds = times[(std::size_t) i]; }); };
}

void PlayingPage::change (const std::function<void (booth::Settings&)>& how)
{
    auto s = host.playing();
    how (s);
    host.setPlaying (s);
    refresh();
}

void PlayingPage::refresh()
{
    const auto s = host.playing();
    const bool plays = s.cueMode == booth::Settings::CueMode::cuePlay;
    cue.setSelected (plays ? 1 : 0);
    form.setNote (cueRow, plays ? "The deck goes to its cue, and plays as soon as you let go" : "The deck plays from its cue as long as you hold the button");
    snap.setSelected (nearest (snaps, s.snapBeats));
    firstCue.setToggleState (s.startsAtFirstCue, juce::dontSendNotification);
    goesOn.setToggleState (s.goesOnAfterLoading, juce::dontSendNotification);
    resets.setToggleState (s.resetsMixerOnLoad, juce::dontSendNotification);
    repeats.setToggleState (s.repeatsTheEnd, juce::dontSendNotification);
    brake.setSelected (nearest (times, s.brakeSeconds));
    spinback.setSelected (nearest (times, s.spinbackSeconds));
}
}
