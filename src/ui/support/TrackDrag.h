#pragma once

#include "music/Track.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <optional>
#include <vector>

namespace spritz::ui
{
/** Tracks on their way from the library to a deck, a crate or the set. */
struct TrackDrag
{
    std::vector<TrackId> tracks;
    int deck = -1;                              // when it is dragged from a deck

    /** Starts the drag, with a small row that has the title and the tempo on it beside the pointer. */
    void begin (juce::Component& from, const juce::MouseEvent&, const juce::String& title, const juce::String& tempo) const;

    juce::var write() const
    {
        juce::Array<juce::var> ids;
        for (const auto id : tracks) ids.add ((juce::int64) id);
        auto* object = new juce::DynamicObject();
        object->setProperty ("tracks", ids);
        object->setProperty ("deck", deck);
        return object;
    }

    static std::optional<TrackDrag> read (const juce::var& v)
    {
        const auto* ids = v.getProperty ("tracks", {}).getArray();
        if (ids == nullptr || ids->isEmpty()) return {};
        TrackDrag drag;
        drag.deck = (int) v.getProperty ("deck", -1);
        for (auto& id : *ids) drag.tracks.push_back ((juce::int64) id);
        return drag;
    }
};

/** What a deck answers to a track that is held over it. */
struct DropAnswer
{
    bool isAllowed = true;
    juce::String text;                          // "Load on Deck 2", or why not
};
using DropQuestion = std::function<DropAnswer (int deck, const juce::var&)>;
}
