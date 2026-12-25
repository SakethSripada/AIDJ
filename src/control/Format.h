#pragma once

#include "control/Host.h"
#include "control/script/Foreign.h"

/** How times, places and events are written for agents. */
namespace spritz::control
{
std::string clockText (std::int64_t unixMilliseconds);      // "23:41:07", in the time of this computer
std::string durationText (double seconds);                  // "0:50", "1:02:05"

/** Where the set is at a beat: the item that is heard as the main one, and the bar of its track. */
struct SetPlace { const plan::Timeline::Place* item = nullptr; double bar = 0; };
SetPlace placeAt (const plan::Timeline&, double beat);

/** Seconds from now until a beat of the set. */
double secondsUntil (const Host&, const plan::Timeline&, double beat);

bool isRunning (const session::State&);                     // a set has begun and hasn't ended

/** r43 | 23:41:07 | i7 bar 71 | runway 13:20 to i10 | fence bar 73. Begins every reply. */
std::string header (const Host&, const session::State&);

/** e121 23:43:28 request "anything by Lune?" */
std::string eventText (const session::LogEntry&);

/** t812 "Glasshouse" / "Mira Voss" 126 8A e6 */
std::string trackLine (TrackId, const TrackRef&);
/** 126 8A e6, as it will be heard with a shift in semitones. */
std::string soundOf (const Track&, int semitones = 0);
std::string printBpm (double);

/** "a, b and c"; "nothing" for none. */
std::string joined (const std::vector<std::string>&, std::string_view separator = ", ");
}
