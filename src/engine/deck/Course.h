#pragma once

#include "music/TempoMap.h"
#include <cmath>
#include <limits>

namespace spritz::engine
{
/** Rounds in a way that a sum of beats never lands on the border: lengths of loops are often an odd
    multiple of half a frame, and would otherwise go up or down by chance. */
inline Frame roundedFrames (double frames)              { return (Frame) std::floor (frames + 0.50013); }

/** A stretch of tape that is one straight copy of the recording. */
struct Piece
{
    static constexpr Frame never = std::numeric_limits<Frame>::max();

    Frame offset = 0;                                   // from tape to recording
    Frame end = never;                                  // where the tape jumps
    Frame nextOffset = 0;                               // after the jump
    int fadeFrames = 0;                                 // before the jump, in which both sides are heard

    bool jumps() const                                  { return end != never && nextOffset != offset; }
};

/** Where a deck goes: how the tape runs, and what is on it.

    The tape is what is heard, laid out without jumps. Whatever plays it only has to follow a position
    that moves evenly, also through loops. */
class Course
{
public:
    virtual ~Course() = default;

    /** The position on the tape so many rendered frames from the start of this quantum. */
    virtual double tapeAt (double ahead) const noexcept = 0;

    /** What is on the tape there. The same answer for a frame whenever it is asked, unless the course
        was changed on purpose. */
    virtual Piece pieceAt (Frame tape) const noexcept = 0;
};
}
