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

namespace
{
void putInOrder (Track& changed)
{
    std::vector<Cue*> hot;
    for (auto& c : changed.cues) if (c.slot >= 0) hot.push_back (&c);
    std::vector<int> slots;
    for (auto* c : hot) slots.push_back (c->slot);
    std::sort (slots.begin(), slots.end());
    std::stable_sort (hot.begin(), hot.end(), [] (auto* a, auto* b) { return a->seconds < b->seconds; });
    for (std::size_t i = 0; i < hot.size(); ++i) hot[i]->slot = slots[i];
}
}

void placeCues (Source& source, int deck)
{
    const auto track = source.deck (deck).track;
    if (track == nullptr || track->analysis == nullptr || ! track->analysis->grid.isValid()) return;
    using Kind = Section::Kind;
    constexpr std::array order { Kind::drop, Kind::breakdown, Kind::build, Kind::outro, Kind::intro, Kind::verse };
    constexpr std::array names { "Intro", "Verse", "Build", "Drop", "Break", "Outro" };     // by kind
    const auto& grid = track->analysis->grid;
    auto changed = *track;

    for (const auto kind : order)
        for (auto& section : track->analysis->sections)
        {
            if (section.kind != kind) continue;
            const double at = juce::jmax (0.0, grid.secondsAt (section.bar * 4.0));
            const double near = 60.0 / juce::jmax (1.0, grid.bpm());
            int slot = 0;
            while (slot < 8 && std::any_of (changed.cues.begin(), changed.cues.end(), [slot] (auto& c) { return c.slot == slot; })) ++slot;
            if (slot == 8) break;
            if (std::any_of (changed.cues.begin(), changed.cues.end(), [=] (auto& c) { return c.slot >= 0 && std::abs (c.seconds - at) < near; })) continue;
            Cue cue;
            cue.slot = slot;
            cue.seconds = at;
            cue.name = names[(std::size_t) kind];
            changed.cues.push_back (std::move (cue));
        }

    if (changed.cues == track->cues) return;
    // New ones among old ones would jump about, but a track that had none gets them in order.
    const bool hadNone = std::none_of (track->cues.begin(), track->cues.end(), [] (auto& c) { return c.slot >= 0; });
    if (hadNone) putInOrder (changed);
    source.updateTrack (changed);
}

void sortCues (Source& source, int deck)
{
    const auto track = source.deck (deck).track;
    if (track == nullptr) return;
    auto changed = *track;
    putInOrder (changed);
    if (changed.cues != track->cues) source.updateTrack (changed);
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
