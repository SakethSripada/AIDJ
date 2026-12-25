#include "ImportedGrid.h"
#include "SeratoRecords.h"
#include "SeratoTags.h"
#include "library/Folding.h"
#include <algorithm>
#include <bit>
#include <cmath>

// The formats are described in https://github.com/Holzhaus/serato-tags and, for the order in which the two tags
// with markers count, in Mixxx.

namespace spritz::library
{
namespace
{
constexpr int firstLoopSlot = 8;

std::uint32_t colorAt (std::string_view data, std::size_t at)
{
    return at + 3 <= data.size() ? bigEndian32 (std::string (1, '\0') + std::string (data.substr (at, 3))) : 0;
}

std::string nameAt (std::string_view data, std::size_t at)
{
    if (at >= data.size()) return {};
    data.remove_prefix (at);
    const auto name = data.substr (0, data.find ('\0'));
    return isUtf8 (name) ? std::string (name) : fromLatin1 (name);
}

/** 24 bits spread over 4 bytes that never have their highest bit set, as in ID3. */
std::uint32_t spreadNumber (std::string_view data)
{
    const auto value = bigEndian32 (data);
    return (value & 0x7f) | (value >> 1 & 0x3f80) | (value >> 2 & 0x1fc000) | (value >> 3 & 0xe00000);
}

void put (std::vector<Cue>& cues, Cue cue)
{
    const auto same = std::find_if (cues.begin(), cues.end(), [&] (auto& c) { return c.slot == cue.slot; });
    if (same != cues.end())     *same = std::move (cue);
    else                        cues.push_back (std::move (cue));
}

void sort (std::vector<Cue>& cues)
{
    std::stable_sort (cues.begin(), cues.end(), [] (auto& a, auto& b) { return a.slot < b.slot; });
}
}

void readMarkers2 (std::string_view content, SeratoMarks& marks)
{
    if (content.size() < 2 || content.substr (0, 2) != "\x01\x01") return;
    const auto decoded = fromBase64 (content.substr (2));
    std::string_view data (decoded);
    if (data.substr (0, 2) != "\x01\x01") return;
    data.remove_prefix (2);

    while (! data.empty() && data[0] != '\0')
    {
        const auto end = data.find ('\0');
        if (end == std::string_view::npos || end + 5 > data.size()) break;
        const auto type = data.substr (0, end);
        const auto length = (std::size_t) bigEndian32 (data.substr (end + 1));
        if (length > data.size() - end - 5) break;
        const auto entry = data.substr (end + 5, length);
        data.remove_prefix (end + 5 + length);

        if (type == "COLOR" && entry.size() >= 4) marks.color = colorAt (entry, 1);

        if (type == "CUE" && entry.size() >= 12)
            put (marks.cues, { (unsigned char) entry[1], bigEndian32 (entry.substr (2)) / 1000.0, 0, nameAt (entry, 12), colorAt (entry, 7) });

        if (type == "LOOP" && entry.size() >= 20)
        {
            const auto from = bigEndian32 (entry.substr (2)), to = bigEndian32 (entry.substr (6));
            if (to > from) put (marks.cues, { firstLoopSlot + (unsigned char) entry[1], from / 1000.0, (to - from) / 1000.0, nameAt (entry, 20), colorAt (entry, 15) });
        }
    }

    sort (marks.cues);
}

void readMarkers1 (std::string_view content, SeratoMarks& marks)
{
    constexpr std::size_t entrySize = 22;
    constexpr int numCues = 5;
    if (content.substr (0, 2) != "\x02\x05") return;
    const auto count = std::min<std::size_t> (bigEndian32 (content.substr (2)), 14);
    if (content.size() < 6 + count * entrySize) return;

    auto cues = marks.cues;
    auto isAnyValid = false;
    std::erase_if (cues, [] (auto& c) { return c.slot < numCues; });

    for (std::size_t i = 0; i < count; ++i)
    {
        const auto entry = content.substr (6 + i * entrySize, entrySize);
        const auto isLoop = (int) i >= numCues;
        const auto from = spreadNumber (entry.substr (1)), to = spreadNumber (entry.substr (6)), color = spreadNumber (entry.substr (16));
        if (entry[0] != 0 || (isLoop && (entry[5] != 0 || to <= from))) continue;
        if (! isLoop && entry[20] != 1 && entry[20] != 3) continue;
        // An empty place can look like a black cue at the start.
        if (! isLoop && from == 0 && color == 0) continue;

        Cue cue { isLoop ? firstLoopSlot + (int) i - numCues : (int) i, from / 1000.0, isLoop ? (to - from) / 1000.0 : 0, {}, color };
        const auto named = std::find_if (marks.cues.begin(), marks.cues.end(), [&] (auto& c) { return c.slot == cue.slot; });
        if (named != marks.cues.end())
        {
            cue.name = named->name;
            if (isLoop) cue.color = named->color;       // loops have no color of their own in this tag
        }
        put (cues, std::move (cue));
        isAnyValid = true;
    }

    if (content.size() >= 6 + count * entrySize + 4 && ! marks.color) marks.color = spreadNumber (content.substr (6 + count * entrySize));
    if (! isAnyValid) return;
    marks.cues = std::move (cues);
    sort (marks.cues);
}

void readBeatGrid (std::string_view content, SeratoMarks& marks)
{
    if (content.substr (0, 2) != std::string_view ("\x01\x00", 2)) return;
    const auto count = (std::size_t) bigEndian32 (content.substr (2));
    if (count == 0 || count > (content.size() - 6) / 8) return;

    // Serato doesn't say which beat of a bar the first mark is. People set it on the one.
    std::vector<BeatGrid::Anchor> anchors;
    double beat = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto entry = content.substr (6 + i * 8, 8);
        const double seconds = std::bit_cast<float> (bigEndian32 (entry));
        if (! std::isfinite (seconds)) return;
        anchors.push_back ({ beat, seconds });

        if (i + 1 < count) { beat += bigEndian32 (entry.substr (4)); continue; }
        const double bpm = std::bit_cast<float> (bigEndian32 (entry.substr (4)));
        if (! (bpm >= 20 && bpm <= 999)) return;
        anchors.push_back ({ beat + 64, seconds + 64 * 60 / bpm });
    }

    marks.grid = gridFromMarks (std::move (anchors), 4);
}
}
