#include "CueAlignment.h"
#include "Files.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace spritz::library
{
namespace
{
/** Whether files of this kind have the problem at all. */
bool hasUncertainStart (const std::string& path)
{
    auto extension = fromPath (toPath (path).extension());
    for (auto& c : extension) c = (char) std::tolower ((unsigned char) c);
    return extension == ".mp3" || extension == ".m4a" || extension == ".aac" || extension == ".mp4";
}
}

double clockDifference (const BeatGrid& theirs, const BeatGrid& ours, double seconds)
{
    constexpr double smallest = 0.003, largest = 0.07;
    if (! theirs.isValid() || ! ours.isValid() || seconds <= 0) return 0;

    // One of them can count twice as many beats, which still fall on each other.
    const auto ratio = theirs.bpm() / ours.bpm();
    const auto nearest = std::exp2 (std::round (std::log2 (ratio)));
    if (std::abs (ratio / nearest - 1) > 0.004) return 0;
    const auto ourBeats = nearest > 1 ? ours.scaled (nearest) : ours;

    std::vector<double> differences;
    for (double beat = std::ceil (theirs.beatAt (0)), end = theirs.beatAt (seconds); beat < end; beat += 4)
    {
        const auto time = theirs.secondsAt (beat);
        differences.push_back (ourBeats.secondsAt (std::round (ourBeats.beatAt (time))) - time);
    }
    if (differences.size() < 8) return 0;

    const auto median = [] (std::vector<double>& values)
    {
        const auto middle = values.begin() + (std::ptrdiff_t) (values.size() / 2);
        std::nth_element (values.begin(), middle, values.end());
        return *middle;
    };
    const auto difference = median (differences);
    for (auto& d : differences) d = std::abs (d - difference);

    // If it isn't the same all the way through, the grids differ and not the clocks.
    if (median (differences) > 0.005 || std::abs (difference) < smallest || std::abs (difference) > largest) return 0;
    return difference;
}

void alignCues (Track& track)
{
    if (track.analysis == nullptr || track.analysis->gridConfidence < 0.6f || ! hasUncertainStart (track.path)) return;

    const auto difference = clockDifference (track.fileGrid, track.analysis->grid, track.analysis->seconds);
    if (difference == 0) return;
    for (auto& cue : track.cues) cue.seconds = std::max (0.0, cue.seconds + difference);
    track.fileGrid = track.fileGrid.shiftedBy (difference);
}
}
