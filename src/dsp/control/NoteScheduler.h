#pragma once

#include "dsp/Processor.h"
#include <array>

namespace spritz::dsp
{
/** Sends the notes that a note effect makes, now or later, and sees to it that each of them ends.

    Every note gets an id when it is scheduled. Its end and its changes are scheduled with that id, at
    any time from the note on. What is scheduled for the same sample goes out in the order it was
    given. Audio thread; never allocates. */
class NoteScheduler
{
public:
    /** What happens when a note starts at a pitch that is sounding already. */
    enum class SamePitch
    {
        shared,             // it goes on, until everyone who wanted it has let go
        restarted           // it ends and starts again
    };

    explicit NoteScheduler (SamePitch s) : samePitch (s) {}

    /** Forgets everything without sending anything. */
    void reset();

    /** Samples since the last reset, at the start of the block. Times below count the same way. */
    std::int64_t now() const                                    { return position; }

    /** The offset in the event is ignored. Returns the id, or 0 when there is no room. */
    std::int32_t start (std::int64_t at, NoteEvent note);

    /** Has to be called once for every id, unless endAll comes first. */
    void end (std::int64_t at, std::int32_t id, float velocity = 0.5f);

    /** Slides, bends and pressure of one note, or something for all of them if the id is 0. */
    void change (std::int64_t at, std::int32_t id, NoteEvent change);

    /** Sends what is due within the block and moves on to the next. */
    void send (int numSamples, NoteOutput&);

    /** Sends what is due up to a sample of the block, then ends every note and drops the rest. */
    void endAll (int sampleOffset, NoteOutput&);

private:
    struct Entry
    {
        std::int64_t at = 0, order = 0;
        NoteEvent event;
    };

    struct Sounding
    {
        std::int32_t id = 0, sentAs = 0;                        // differ when two share one note
        int key = 0;
    };

    const SamePitch samePitch;
    std::array<Entry, 1024> queue;                              // a heap with the earliest first
    std::size_t numQueued = 0, numOpen = 0;                     // open notes have no end scheduled yet
    std::array<Sounding, 256> sounding;
    std::size_t numSounding = 0;
    std::int64_t position = 0, counter = 0;
    std::int32_t nextId = -1;

    void add (std::int64_t at, const NoteEvent&);
    void sendUntil (std::int64_t end, NoteOutput&);
    void sendNow (NoteEvent, NoteOutput&);
    void startNow (const NoteEvent&, NoteOutput&);
    void endNow (const NoteEvent&, NoteOutput&);
};
}
