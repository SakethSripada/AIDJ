#include "NoteScheduler.h"
#include <algorithm>
#include <cmath>

namespace spritz::dsp
{
using Type = NoteEvent::Type;

namespace
{
constexpr auto isLater = [] (auto& a, auto& b) { return a.at != b.at ? a.at > b.at : a.order > b.order; };
}

void NoteScheduler::reset()
{
    numQueued = numSounding = numOpen = 0;
    position = counter = 0;
    nextId = -1;
}

void NoteScheduler::add (std::int64_t at, const NoteEvent& event)
{
    queue[numQueued++] = { std::max (at, position), counter++, event };
    std::push_heap (queue.begin(), queue.begin() + (std::ptrdiff_t) numQueued, isLater);
}

std::int32_t NoteScheduler::start (std::int64_t at, NoteEvent note)
{
    note.type = Type::on;
    note.noteId = nextId;

    // Every note that got in needs a place for its end.
    if (numQueued + numOpen + 1 >= queue.size()) return 0;
    add (at, note);
    ++numOpen;
    nextId = nextId > -2000000000 ? nextId - 1 : -1;
    return note.noteId;
}

void NoteScheduler::end (std::int64_t at, std::int32_t id, float velocity)
{
    if (id == 0) return;
    NoteEvent off;
    off.type = Type::off;
    off.noteId = id;
    off.velocity = velocity;
    --numOpen;
    add (at, off);
}

void NoteScheduler::change (std::int64_t at, std::int32_t id, NoteEvent event)
{
    event.noteId = id;
    if (numQueued + numOpen < queue.size()) add (at, event);
}

void NoteScheduler::send (int numSamples, NoteOutput& output)
{
    sendUntil (position + numSamples, output);
    position += numSamples;
}

void NoteScheduler::sendUntil (std::int64_t end, NoteOutput& output)
{
    while (numQueued > 0 && queue.front().at < end)
    {
        std::pop_heap (queue.begin(), queue.begin() + (std::ptrdiff_t) numQueued, isLater);
        auto entry = queue[--numQueued];
        entry.event.sampleOffset = (int) (entry.at - position);
        sendNow (entry.event, output);
    }
}

void NoteScheduler::sendNow (NoteEvent event, NoteOutput& output)
{
    if (event.type == Type::on)  return startNow (event, output);
    if (event.type == Type::off) return endNow (event, output);

    if (event.noteId != 0)
    {
        const auto known = std::span (sounding).first (numSounding);
        const auto note = std::find_if (known.begin(), known.end(), [&] (auto& s) { return s.id == event.noteId; });
        if (note == known.end()) return;
        event.noteId = note->sentAs;
        if (event.type == Type::slide) note->key = (int) std::lround (event.pitch);
    }

    output.add (event);
}

void NoteScheduler::startNow (const NoteEvent& event, NoteOutput& output)
{
    const int key = (int) std::lround (event.pitch);
    const auto known = std::span (sounding).first (numSounding);

    if (const auto same = std::find_if (known.begin(), known.end(), [=] (auto& s) { return s.key == key; }); same != known.end())
    {
        if (samePitch == SamePitch::shared)
        {
            if (numSounding < sounding.size()) sounding[numSounding++] = { event.noteId, same->sentAs, key };
            return;
        }

        output.add (NoteEvent::end (event.sampleOffset, same->sentAs));
        *same = sounding[--numSounding];
    }

    if (numSounding < sounding.size() && output.add (event))
        sounding[numSounding++] = { event.noteId, event.noteId, key };
}

void NoteScheduler::endNow (const NoteEvent& event, NoteOutput& output)
{
    const auto known = std::span (sounding).first (numSounding);
    const auto note = std::find_if (known.begin(), known.end(), [&] (auto& s) { return s.id == event.noteId; });
    if (note == known.end()) return;

    auto off = event;
    off.noteId = note->sentAs;
    *note = sounding[--numSounding];

    const auto rest = std::span (sounding).first (numSounding);
    if (std::none_of (rest.begin(), rest.end(), [&] (auto& s) { return s.sentAs == off.noteId; })) output.add (off);
}

void NoteScheduler::endAll (int sampleOffset, NoteOutput& output)
{
    sendUntil (position + sampleOffset, output);
    while (numSounding > 0) endNow (NoteEvent::end (sampleOffset, sounding[0].id), output);
    output.add ({ Type::allOff, sampleOffset });
    numQueued = numOpen = 0;
}
}
