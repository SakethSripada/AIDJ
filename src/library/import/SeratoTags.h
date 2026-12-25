#pragma once

#include "base/Result.h"
#include "music/Track.h"
#include <optional>
#include <string>
#include <string_view>

namespace spritz::library
{
/** What Serato keeps in the tags of audio files. Hot cues have the slots 0 to 7, saved loops come after them. */
struct SeratoMarks
{
    std::vector<Cue> cues;
    std::optional<std::uint32_t> color;
    BeatGrid grid;

    bool isEmpty() const                        { return cues.empty() && ! color && ! grid.isValid(); }
};

/** The contents of the single tags, as they are in an ID3 tag. Damage costs only what comes after it. */
void readMarkers2 (std::string_view content, SeratoMarks&);
/** The older tag, which Serato believes when the two disagree. Call after readMarkers2(). */
void readMarkers1 (std::string_view content, SeratoMarks&);
void readBeatGrid (std::string_view content, SeratoMarks&);

/** Of MP3, AIFF, WAV, FLAC, MP4 and Ogg Vorbis files. Opens the file only for reading. */
Result<SeratoMarks> readSeratoTags (const std::string& file);
}
