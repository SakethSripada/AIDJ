#pragma once

#include "dsp/control/NoteScheduler.h"
#include <algorithm>

namespace spritz::dsp
{
/** The notes that a note effect plays for each key that is down, so that they end, slide and bend
    with it. For effects that answer every note with some of their own. */
class NoteFamilies
{
public:
    explicit NoteFamilies (NoteScheduler& s) : scheduler (s) {}

    void clear()                                                { count = 0; }

    /** Starts a note that belongs to `source`, some samples after it. */
    void start (const NoteEvent& source, float pitch, float velocity, std::int64_t delay)
    {
        if (count == members.size()) return;
        const auto at = scheduler.now() + source.sampleOffset + delay;
        auto note = source;
        note.pitch = std::clamp (pitch, 0.0f, 127.0f);
        note.velocity = std::clamp (velocity, 1.0f / 127.0f, 1.0f);
        if (const auto id = scheduler.start (at, note); id != 0) members[count++] = { source.noteId, id, note.pitch - source.pitch, at, delay };
    }

    /** Ends what belongs to the key that is let go. `extra` samples are added for each note, though none can end
        before the key is let go. */
    template <typename Extra>
    void release (const NoteEvent& off, Extra&& extra)
    {
        const auto at = scheduler.now() + off.sampleOffset;
        std::size_t kept = 0;

        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& m = members[i];
            if (m.source == off.noteId) scheduler.end (std::max ({ at, m.startsAt + 1, at + m.delay + extra (m.startsAt, at + m.delay) }), m.id, off.velocity);
            else                        members[kept++] = m;
        }

        count = kept;
    }

    void release (const NoteEvent& off)                         { release (off, [] (auto, auto) { return std::int64_t (0); }); }

    /** Passes on a slide, a bend or pressure, to the notes of one key or as it is. */
    void change (const NoteEvent& event)
    {
        change (event, [] (const NoteEvent& e, float interval) { return e.pitch + interval; });
    }

    /** Calls target (event, interval) for where each note slides to. */
    template <typename Target>
    void change (const NoteEvent& event, Target&& target)
    {
        const auto at = scheduler.now() + event.sampleOffset;
        if (event.noteId == 0) return scheduler.change (at, 0, event);

        for (auto& m : std::span (members).first (count))
        {
            if (m.source != event.noteId) continue;
            auto own = event;
            if (event.type == NoteEvent::Type::slide) own.pitch = std::clamp (target (event, m.interval), 0.0f, 127.0f);
            scheduler.change (at + m.delay, m.id, own);
        }
    }

private:
    struct Member
    {
        std::int32_t source = 0, id = 0;
        float interval = 0;                                     // from the key's pitch
        std::int64_t startsAt = 0, delay = 0;
    };

    NoteScheduler& scheduler;
    std::array<Member, 512> members;
    std::size_t count = 0;
};
}
