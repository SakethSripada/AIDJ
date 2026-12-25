#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/control/DryWet.h"
#include "dsp/core/Handoff.h"
#include "dsp/devices/timegate/ReadHeads.h"
#include "dsp/devices/timegate/TimeGateParameters.h"
#include "dsp/filter/BandLimiter.h"

namespace spritz::dsp
{
/** Half-time, reverse, stutter, tape stop and gating in time with the song.

    Everything follows from the song position: the pattern and the curves say which beat to
    play now, and the history finds that beat. Nothing counts time on its own, so a bar comes
    out the same on every pass, after a seek and in a render, once the beats it needs have
    been played. Until then the sound passes through unchanged. The one exception is the
    crossfade after a jump of the song itself, in which the old place fades out.

    Patterns aren't parameters: a slot holds two curves. The message thread replaces whole
    slots and the audio thread picks the new set up between blocks. */
class TimeGateDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();
    TimeGateDevice();

    std::string_view id() const override                            { return "timegate"; }
    std::string_view name() const override                          { return "Time Gate"; }
    bool takesNotes() const override                            { return true; }
    std::span<const ParameterInfo> parameters() const override      { return timegate::table; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double tailSeconds() const override;

    /** Message thread. */
    const timegate::PatternBank& patterns() const                   { return bank; }
    void setPattern (std::size_t slot, std::shared_ptr<const timegate::Pattern>);
    void setPatterns (timegate::PatternBank);

private:
    /** Everything that turns a song position into a place on the curves. */
    struct Playing
    {
        const timegate::Pattern* pattern = nullptr;
        double length = 4, speed = 0.5;
        int version = 0;                // goes up with every change
    };

    /** A song position within the pattern. */
    struct Position
    {
        double beat = 0, window = 0, phase = 0;
    };

    void pickUpSettings();
    void handleNote (const NoteEvent&);
    int requestedSlot() const;
    void choosePattern (double beat, bool atOnce);
    void playSlot (int slot);

    Position positionAt (double beat) const;
    timegate::ReadHeads::Target targetAt (const Position&, double beatsPerSample) const;
    int fadeSamplesFrom (const Position&, double beatsPerSample) const;
    float nextGain (const Position*, bool settle);

    std::array<float, timegate::numParameters> values {};
    double sampleRate = 48000, lastTempo = 120, previousBeat = 0;
    bool wasPlaying = false;

    timegate::PatternBank bank;                         // message thread
    Handoff<timegate::PatternBank> handoff;

    timegate::SongHistory history;
    timegate::ReadHeads heads;
    Playing playing;
    int currentSlot = 0, noteCounter = 0;
    std::array<int, timegate::numSlots> heldNotes {};   // when each was pressed; 0 is not held

    LinearSmoother timeMix, volumeMix;
    BandLimiter filter;
    DryWet dryWet;
    Bypass bypassFade;

    // The volume curve's jumps are turned into ramps by adding a correction that dies away.
    float lastGain = 1, gainCorrection = 0;
    int correctionLeft = 0, correctionLength = 1;
    timegate::ReadHeads::Target::Source gainSource;
};
}
