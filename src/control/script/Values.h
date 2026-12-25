#pragma once

#include "base/Result.h"
#include "music/Key.h"
#include "music/Stem.h"
#include <string>
#include <string_view>
#include <vector>

/** Values that agents write, read with errors that say what would have been right. */
namespace spritz::control
{
/** "17.3" to 16.5, for a bar of a track that has so many; 0 bars if that isn't known. */
Result<double> readBar (std::string_view text, double barsOfTrack = 0);

/** A length: "32", "4bar", "2 bars", "8beat". */
Result<double> readBars (std::string_view text, double shortest, double longest);

Result<int> readWhole (std::string_view text, int low, int high);
Result<float> readDecibels (std::string_view text);     // -24 to +12
Result<bool> readSwitch (std::string_view text);        // on, off, yes, no
Result<StemMask> readStems (std::string_view text);     // "vocals", "drums bass", "all"
Result<double> readTempoRatio (std::string_view text);  // half, normal, double

Result<float> readAmount (std::string_view text);       // "80%" or 0.8, up to 1
Result<std::vector<float>> readNotes (std::string_view text);   // "0 3 5 7", semitones from -12 to 12

std::string printStems (StemMask);
std::string printBars (double);                         // "32", "0.5"
std::string printDecibels (double);                     // "+1.5", "0"

/** t812, i7: how things are called. */
std::string refOf (char letter, std::int64_t id);
}
