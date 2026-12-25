#pragma once

#include "dsp/grain/GrainSource.h"

namespace spritz::dsp
{
/** Shifts the pitch of a stereo signal without changing its length, one sample at a time, so
    that it can sit inside a feedback loop.

    Two readers take turns. Each runs through the recent past at the wanted speed, and before it
    gets too close or falls too far behind, the other begins at a place where the waves line up
    and fades in. That keeps single notes and chords steady. Drums get doubled by up to a
    grain's length. At a shift of zero this is a plain delay of 12 samples. */
class PitchShifter
{
public:
    static constexpr float mostSemitones = 24;

    /** Allocates. Longer grains suit chords and pads, shorter ones voices and drums. */
    void prepare (double sampleRate, double grainSeconds = 0.08);
    void reset();

    /** Glides over a few milliseconds. */
    void setSemitones (float semitones);

    StereoFrame process (float left, float right);

private:
    /** Looks for the place where the next grain should start. That is a lot of work, so it is done
        a little for each sample and begins some time ahead. */
    struct Search
    {
        enum class Stage { idle, gather, rough, close, exact, later, earlier };

        Stage stage = Stage::idle;
        int step = 0;                                   // within the stage
        std::int64_t first = 0, reference = 0;          // the newest place allowed, and what it should be like
        int center = 0, bestLag = 0;                    // how much earlier than the first
        float best = -1, later = 0;
        double distance = 0;                            // the result: how far ahead of the reference
    };

    void beginSearch();
    void continueSearch();
    void enter (Search::Stage);
    void gather();
    void compareRoughly();
    void tryLag (int lag);
    void finishSearch (float earlier);
    void beginNextGrain();
    float likenessAt (int lag) const;
    double newestStart (int samplesAhead) const;
    double nextPosition (double from) const;

    LiveRecording recording;
    LiveRecording::Speed cutoff = 0;
    static constexpr int roughCount = 128;
    std::array<std::array<float, roughCount>, 2> wanted {};     // what gather() found
    std::array<std::vector<float>, 2> past;
    Search search;
    int scale = 1;                                      // frames there are for each one at 48 kHz
    double speed = 1, wantedSpeed = 1, glide = 1;
    int stepLength = 1, fadeLength = 1;                 // a grain lasts for a step and a fade
    int longestLag = 0, searchLength = 0;
    int age = 0;                                        // of the newer reader
    double position = 0, fadingPosition = 0;
    float likeness = 1;                                 // of the two readers: 1 when the waves agree, 0 when unrelated
};
}
