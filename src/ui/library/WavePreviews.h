#pragma once

#include "ui/Source.h"
#include <unordered_map>

namespace spritz::ui
{
/** The small waves of tracks in lists, drawn once for each. A few at a time, because a list that is
    scrolled fast shows more new ones in a frame than can be drawn in it. */
class WavePreviews
{
public:
    explicit WavePreviews (Source& s) : source (s) {}

    /** At the start of a paint. */
    void beginPaint()                           { left = most; isMissingSome = false; }
    /** Null while there is nothing to show yet. */
    juce::Image find (juce::Graphics&, TrackId, int widthInPixels, int heightInPixels, juce::Colour behind);
    /** Whether some have been put off to the next paint. */
    bool isIncomplete() const                   { return isMissingSome; }
    void clear()                                { pictures.clear(); }

private:
    static constexpr int most = 6;
    static constexpr std::size_t capacity = 400;

    struct Picture { juce::Image image; juce::uint32 behind = 0; juce::uint64 lastUse = 0; };

    Source& source;
    std::unordered_map<TrackId, Picture> pictures;
    juce::uint64 uses = 0;
    int left = most;
    bool isMissingSome = false;
};
}
