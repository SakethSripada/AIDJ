#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** The contract every built-in instrument and effect implements.

    A device describes itself through its parameter table. The host adapter, the UI,
    presets and the command layer are all driven by that table, so a parameter that
    isn't in it doesn't exist and one that is needs no further wiring. */
namespace spritz::dsp
{
enum class Unit  { none, percent, decibels, hertz, milliseconds, seconds, semitones, cents, beats, ratio, degrees };
enum class Scale { linear, logarithmic };

struct ParameterInfo
{
    std::string_view id;                                // stable: scripts and presets use it, and projects unless oldId is set
    std::string_view name;
    float min = 0, max = 1, defaultValue = 0;
    Unit unit = Unit::none;
    Scale scale = Scale::linear;                        // logarithmic needs min > 0
    std::span<const std::string_view> choices {};       // when set, the value is an index into this
    std::string_view description {};                    // one sentence: what a user hears
    bool automatable = true;                            // false for anything that changes latency
    std::string_view oldId {};                          // see storedAs

    /** Gives a setting that got a better id the one that projects go on being saved with, so that old
        ones keep their values, automation and modulation without being converted. */
    constexpr ParameterInfo storedAs (std::string_view old) const
    {
        auto info = *this;
        info.oldId = old;
        return info;
    }

    /** What projects and the engine know the setting by. */
    constexpr std::string_view storedId() const         { return oldId.empty() ? id : oldId; }
};

/** Something that shapes a device's sound but isn't a number: a drawn curve, a step pattern, a
    list of names, a file. It is written as text, so that people and scripts can read it, and
    is saved, undone and copied with the device. */
struct DataInfo
{
    enum class Kind : std::uint8_t
    {
        text, curve, pattern,
        file,                                           // the path of one of the user's own
        installed                                       // the name of something that not everyone has, such as a sound from a pack
    };

    std::string_view id;                                // stable, and different from every parameter's
    std::string_view name;
    Kind kind = Kind::text;
    std::string_view description {};                    // one sentence, with the way to write it
    std::string_view example {};
};

/** What a device made of one of its texts, ready for the audio thread. Never changes. */
struct PreparedData
{
    virtual ~PreparedData() = default;
};

struct DataResult
{
    std::shared_ptr<const PreparedData> data;           // null if the text is wrong
    std::string error {};                               // what is wrong with it, for a person
    std::string text {};                                // how to store the text, if that differs from how it was given
};

/** A value the device publishes for display, such as gain reduction. */
struct MeterInfo
{
    std::string_view id, name;
    Unit unit = Unit::none;
};

struct Setup
{
    double sampleRate = 48000;
    int maxBlockSize = 512;
    bool isOffline = false;             // rendering: quality matters more than time
};

struct Transport
{
    double beatsPerMinute = 120;
    double beatPosition = 0;            // at the first sample of the block
    bool isPlaying = false;

    /** The song's key, for note effects that follow it. No notes means that it has none. */
    int keyRoot = 0;                    // 0 is C
    std::uint16_t keyNotes = 0;         // bit n: the note n semitones above the root
};

struct NoteEvent
{
    enum class Type : std::uint8_t
    {
        on, off, slide, allOff,
        pitchBend,                      // of every voice
        noteBend, pressure, timbre,     // of the note with this id, from keyboards that sense each finger
        channelPressure, wheel          // of every voice
    };

    Type type = Type::on;
    int sampleOffset = 0;               // within the block; events arrive sorted by this
    std::int32_t noteId = 0;            // pairs an off, slide or change of one note with its on
    float pitch = 60;                   // semitones, may be fractional; the target for a slide
    float velocity = 0.8f;              // 0 to 1; for an off, how fast the key was let go
    float pan = 0;                      // -1 to 1
    float slideSeconds = 0;             // time to reach the target pitch
    float bendSemitones = 0;            // pitchBend and noteBend; for an on, where the note's own bend starts
    float value = 0;                    // 0 to 1: pressure, timbre, channelPressure and wheel

    static constexpr float usualRelease = 64.0f / 127.0f;

    /** The end of a note that nobody let go of a key for. */
    static NoteEvent end (int sampleOffset, std::int32_t noteId)
    {
        NoteEvent e;
        e.type = Type::off;
        e.sampleOffset = sampleOffset;
        e.noteId = noteId;
        e.velocity = usualRelease;
        return e;
    }
};

/** Stereo, processed in place. Instruments receive silence and add their output. */
struct Block
{
    float* left = nullptr;
    float* right = nullptr;
    int numSamples = 0;                             // 0 to Setup::maxBlockSize
    const float* sidechainLeft = nullptr;           // null when nothing is routed
    const float* sidechainRight = nullptr;
    std::span<const NoteEvent> events {};
    Transport transport {};
};

/** Where a note effect writes. It holds a fixed number of events; what doesn't fit is dropped,
    but never an off or allOff, for which room is kept. */
class NoteOutput
{
public:
    explicit NoteOutput (std::span<NoteEvent> storage) : events (storage) {}

    /** Events have to be added in the order of their offsets. */
    bool add (const NoteEvent& e)
    {
        const bool ends = e.type == NoteEvent::Type::off || e.type == NoteEvent::Type::allOff;
        if (count >= events.size() - (ends ? 0 : events.size() / 4)) return false;
        events[count++] = e;
        return true;
    }

    std::span<const NoteEvent> written() const                  { return events.first (count); }

private:
    std::span<NoteEvent> events;
    std::size_t count = 0;
};

class Processor
{
public:
    virtual ~Processor() = default;

    virtual std::string_view id() const = 0;
    virtual std::string_view name() const = 0;
    virtual bool isInstrument() const                           { return false; }
    virtual bool takesNotes() const                             { return isInstrument() || changesNotes(); }
    virtual bool hasSidechain() const                           { return false; }

    /** True if process() needs the song's key in the transport. Note effects always get it. */
    virtual bool followsKey() const                             { return changesNotes(); }

    /** True for a note effect. It stands before the instrument, gets processNotes() instead of
        process(), and passes the audio by. */
    virtual bool changesNotes() const                           { return false; }
    virtual std::span<const ParameterInfo> parameters() const = 0;

    /** May allocate. Never called while process() is running. Keeps parameter values. */
    virtual void prepare (const Setup&) = 0;

    virtual std::span<const DataInfo> data() const              { return {}; }

    /** Any thread, also while the device is playing, so it can't use anything that changes.
        It may take its time. An empty text means the default. */
    virtual DataResult prepareData (std::size_t, std::string_view) const    { return {}; }

    /** One thread at a time, never the audio thread. The device takes it over at its next block (see
        Handoff) without a click. Its default arrives this way too, before the first block. */
    virtual void setData (std::size_t, std::shared_ptr<const PreparedData>) {}

    /** Clears all sound and jumps smoothed values to their targets. Must not allocate. */
    virtual void reset() = 0;

    /** Audio thread, between blocks. The device smooths, so any step must be inaudible as a click.
        The value is in real units and already within range. */
    virtual void setParameter (std::size_t index, float value) = 0;

    /** Audio thread. Must not allocate, lock, or make system calls. */
    virtual void process (Block&) = 0;

    /** Audio thread. Reads block.events and writes everything the instrument should get. Notes that come
        in have positive ids; those the effect starts itself need negative ones. An allOff, which is what
        arrives when playback stops or jumps, has to end them. The table needs common::bypass: whoever
        hosts the effect sees to that switch and to the notes that are sounding when it is used. */
    virtual void processNotes (Block&, NoteOutput&) {}

    /** Fixed between calls to prepare(). */
    virtual int latencySamples() const                          { return 0; }
    virtual double tailSeconds() const                          { return 0; }

    virtual std::span<const MeterInfo> meters() const           { return {}; }

    /** Any thread. */
    virtual float meterValue (std::size_t) const                { return 0; }
};
}
