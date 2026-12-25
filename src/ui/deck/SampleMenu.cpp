#include "SampleMenu.h"
#include "ui/support/Format.h"
#include "ui/support/Prompt.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
using session::SamplePad;

void putFile (Source& source, int slot, const std::string& path)
{
    SamplePad pad;
    pad.sound = path;
    pad.name = juce::File (juce::String::fromUTF8 (path.c_str())).getFileNameWithoutExtension().toStdString();
    source.putSample (slot, pad);
}

void openSampleMenu (juce::Component& owner, Source& source, int deck, int slot, const ChooseSound& chooseSound, juce::Rectangle<int> beside)
{
    const auto pad = source.samples()[(std::size_t) slot];
    const auto safe = juce::Component::SafePointer (&owner);
    const auto change = [safe, &source, slot, pad] (auto&& how)
    {
        return [safe, &source, slot, pad, how] { if (safe == nullptr) return; auto changed = pad; how (changed); source.putSample (slot, changed); };
    };

    juce::PopupMenu menu, sounds, lengths, levels;
    menu.addSectionHeader ("Sample " + juce::String (slot + 1) + (pad.sound.empty() ? juce::String (", empty") : juce::String()));

    if (! pad.sound.empty())
    {
        if (! pad.problem.empty()) menu.addItem (juce::String::fromUTF8 (pad.problem.c_str()), false, false, {});
        using Mode = SamplePad::Mode;
        for (const auto& [name, mode] : { std::pair ("Play once", Mode::once), std::pair ("Loop until pressed again", Mode::loop), std::pair ("Play while held", Mode::hold) })
            menu.addItem (name, true, pad.mode == mode, change ([m = mode] (SamplePad& p) { p.mode = m; }));
        menu.addSeparator();

        lengths.addItem ("Its own length, at once", true, pad.beats <= 0.0, change ([] (SamplePad& p) { p.beats = 0.0; }));
        lengths.addSeparator();
        for (const int beats : { 1, 2, 4, 8, 16, 32, 64 })
            lengths.addItem (countText (beats, "beat", "beats"), true, std::abs (pad.beats - beats) < 0.01, change ([beats] (SamplePad& p) { p.beats = beats; }));
        menu.addSubMenu ("In time with the set", lengths);

        for (const int db : { 6, 3, 0, -3, -6, -12, -18 })
        {
            const float gain = juce::Decibels::decibelsToGain ((float) db);
            levels.addItem (decibelText (db) + " dB", true, std::abs (pad.gain - gain) < 0.01f, change ([gain] (SamplePad& p) { p.gain = gain; }));
        }
        menu.addSubMenu ("Level", levels);
        menu.addItem ("Rename...", [safe, &source, slot, pad]
        {
            if (safe) askForText (*safe, "Name of sample " + juce::String (slot + 1), juce::String::fromUTF8 (pad.name.c_str()), [safe, &source, slot, pad] (juce::String text)
            {
                if (safe == nullptr) return;
                auto changed = pad;
                changed.name = text.toStdString();
                source.putSample (slot, changed);
            });
        });
        menu.addSeparator();
    }

    const bool hasTrack = source.deck (deck).track != nullptr;
    const bool isLooping = source.snapshot().decks[(std::size_t) deck].loopBeats > 0.0;
    menu.addItem (isLooping ? "Catch the loop of deck " + juce::String (deck + 1) : "Catch what deck " + juce::String (deck + 1) + " just played", hasTrack, false,
                  [safe, &source, deck, slot] { if (safe) source.catchLoop (deck, slot); });
    if (chooseSound) menu.addItem ("Choose a file...", [safe, &source, slot, chooseSound] { if (safe) chooseSound ([safe, &source, slot] (const std::string& path) { if (safe) putFile (source, slot, path); }); });
    for (const auto& name : source.sampleNames())
        sounds.addItem (juce::String (name).substring (0, 1).toUpperCase() + juce::String (name).substring (1), true, pad.sound == name, [safe, &source, slot, name]
        {
            if (safe == nullptr) return;
            SamplePad fresh;
            fresh.sound = name;
            fresh.name = (juce::String (name).substring (0, 1).toUpperCase() + juce::String (name).substring (1)).toStdString();
            source.putSample (slot, fresh);
        });
    if (sounds.getNumItems() > 0) menu.addSubMenu ("Sounds that come with Spritz DJ", sounds);
    if (! pad.sound.empty()) menu.addItem ("Clear this pad", [safe, &source, slot] { if (safe) source.putSample (slot, {}); });

    menu.addSeparator();
    menu.addItem ("Stop all samples", [safe, &source] { if (safe) source.stopSamples(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (owner).withTargetScreenArea (beside));
}
}
