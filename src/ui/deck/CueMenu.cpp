#include "CueMenu.h"
#include "ui/support/Prompt.h"
#include "ui/theme/Theme.h"

namespace spritz::ui
{
const Cue* cueIn (const TrackRef& t, int slot)
{
    if (t != nullptr) for (auto& c : t->cues) if (c.slot == slot) return &c;
    return nullptr;
}

juce::Colour colorOf (const Cue& c)     { return c.color != 0 ? juce::Colour (0xff000000u | c.color) : color::cue[(std::size_t) juce::jmax (0, c.slot) % color::cue.size()]; }
juce::String letterOf (int slot)        { return juce::String::charToString ((juce::juce_wchar) ('A' + slot)); }

void changeCue (Source& source, int deck, int slot, const std::function<void (Cue&)>& change)
{
    const auto track = source.deck (deck).track;
    if (cueIn (track, slot) == nullptr) return;
    auto changed = *track;
    for (auto& c : changed.cues) if (c.slot == slot) change (c);
    source.updateTrack (changed);
}

void openCueMenu (juce::Component& owner, Source& source, int deck, int slot, juce::Rectangle<int> beside)
{
    const auto* cue = cueIn (source.deck (deck).track, slot);
    if (cue == nullptr) return;
    juce::PopupMenu menu, colors;
    const auto safe = juce::Component::SafePointer (&owner);
    constexpr std::array names { "Green", "Yellow", "Red", "Blue", "Violet", "Teal", "Pink", "Gray" };

    for (std::size_t i = 0; i < color::cue.size(); ++i)
    {
        auto swatch = std::make_unique<juce::DrawableRectangle>();
        swatch->setRectangle (juce::Rectangle<float> (2.0f, 2.0f, 10.0f, 10.0f));
        swatch->setFill (color::cue[i]);
        juce::PopupMenu::Item item (names[i]);
        item.isTicked = colorOf (*cue) == color::cue[i];
        item.image = std::move (swatch);
        item.action = [safe, &source, deck, slot, i] { if (safe) changeCue (source, deck, slot, [i] (Cue& c) { c.color = color::cue[i].getARGB() & 0xffffffu; }); };
        colors.addItem (std::move (item));
    }

    menu.addSectionHeader ("Cue " + letterOf (slot));
    menu.addItem ("Rename...", [safe, &source, deck, slot, name = juce::String (cue->name)]
    {
        if (safe) askForText (*safe, "Name of cue " + letterOf (slot), name, [safe, &source, deck, slot] (juce::String text)
                              { if (safe) changeCue (source, deck, slot, [&] (Cue& c) { c.name = text.toStdString(); }); });
    });
    menu.addSubMenu ("Color", colors);
    menu.addSeparator();
    menu.addItem ("Delete", [safe, &source, deck, slot]
    {
        if (safe == nullptr) return;
        source.press (deck, booth::Button::clearHotCue, slot);
        source.release (deck, booth::Button::clearHotCue, slot);
    });
    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (owner).withTargetScreenArea (beside));
}
}
