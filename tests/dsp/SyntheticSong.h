#pragma once

#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/sample/SampleBuffer.h"
#include <array>
#include <cmath>

namespace spritz::dsp::test
{
/** Drums, a bass, chords and a tune whose beats and key are known. */
struct SyntheticSong
{
    enum class Feel { straight, swung, halfTime, fourOnTheFloor };

    struct Settings
    {
        double tempo = 120;
        Feel feel = Feel::straight;
        int root = 0;                                   // of the key; 0 is C
        bool isMinor = false, hasDrums = true, hasMusic = true;
        double tuning = 0;                              // cents
        double drift = 0;                               // how far the tempo wanders, as a part of it
        double lead = 0;                                // seconds of silence before it starts
        int bars = 12;
        unsigned seed = 1;
    };

    std::vector<float> audio;
    std::vector<double> beats;                          // seconds; the first is the first of a bar
    double sampleRate = 44100;

    std::shared_ptr<const SampleBuffer> buffer() const      { return SampleBuffer::create (audio, {}, sampleRate); }

    static SyntheticSong make (const Settings& s)
    {
        SyntheticSong song;
        Random random (s.seed);
        double time = s.lead;
        const double wander = 6.0 + 6.0 * random.unipolar();

        for (int i = 0; i <= s.bars * 4; ++i)
        {
            song.beats.push_back (time);
            time += 60.0 / (s.tempo * (1.0 + s.drift * std::sin (twoPi * i / (4.0 * wander))));
        }

        song.audio.resize ((std::size_t) (song.beats.back() * song.sampleRate));
        if (s.hasDrums) song.addDrums (s, random);
        if (s.hasMusic) song.addMusic (s, random);
        song.beats.pop_back();
        for (auto& x : song.audio) x = 0.5f * x + 0.0005f * random.bipolar();
        return song;
    }

private:
    /** Seconds at a place counted in beats. */
    double at (double beat) const
    {
        const auto whole = std::min (beats.size() - 2, (std::size_t) beat);
        return beats[whole] + (beat - (double) whole) * (beats[whole + 1] - beats[whole]);
    }

    template <class Shape>
    void add (double seconds, double length, Shape&& shape)
    {
        const auto start = (std::int64_t) std::llround (seconds * sampleRate);
        for (std::int64_t i = std::max<std::int64_t> (0, -start); start + i < (std::int64_t) audio.size() && (double) i < length * sampleRate; ++i)
            audio[(std::size_t) (start + i)] += (float) shape ((double) i / sampleRate);
    }

    void addDrum (double seconds, int kind, double level, Random& random)
    {
        double phase = 0, previous = 0;
        const double decay = kind == 0 ? 0.12 : kind == 1 ? 0.09 : 0.03;
        add (seconds, decay * 7, [&] (double t)
        {
            const double noise = random.bipolar(), bright = noise - previous;
            previous = noise;
            phase += (kind == 0 ? 50.0 + 180.0 * std::exp (-t / 0.02) : 190.0) / sampleRate;
            const double tone = std::sin (twoPi * phase);
            return level * std::exp (-t / decay) * std::min (1.0, t * 3000.0) * (kind == 0 ? tone : kind == 1 ? 0.5 * tone + 0.6 * noise : 0.6 * bright);
        });
    }

    void addDrums (const Settings& s, Random& random)
    {
        const bool isDense = s.tempo < 105 || random.unipolar() < 0.3f;         // sixteenths on the hat
        const double late = s.feel == Feel::swung ? 0.62 : 0.5;
        std::array<bool, 16> extraKick {};
        for (std::size_t i = 0; i < 16; ++i) extraKick[i] = random.unipolar() < (i % 2 == 0 ? 0.25f : 0.06f);

        for (int step = 0; step < s.bars * 16; ++step)
        {
            const int inBar = step % 16, beat = inBar / 4, part = inBar % 4;
            const double place = step / 4 + std::array { 0.0, late / 2, late, (1.0 + late) / 2 }[(std::size_t) part];
            const double t = at (place) + 0.004 * random.bipolar();
            const bool isBackbeat = s.feel == Feel::halfTime ? inBar == 8 : part == 0 && beat % 2 == 1;
            const bool isKick = s.feel == Feel::fourOnTheFloor ? part == 0 : s.feel == Feel::halfTime ? inBar == 0 || (inBar == 6 && random.unipolar() < 0.5f) || (inBar == 14 && random.unipolar() < 0.3f)
                                                              : inBar == 0 || inBar == 8 || (extraKick[(std::size_t) inBar] && ! isBackbeat);
            if (isKick)                                 addDrum (t, 0, 0.8, random);
            if (isBackbeat)                             addDrum (t, 1, 0.6, random);
            if (part % 2 == 0 || (isDense && random.unipolar() < 0.8f)) addDrum (t, 2, part == 0 ? 0.25 : part == 2 ? 0.2 : 0.12, random);
        }
    }

    void addNote (double from, double to, double midi, double level, int voice)
    {
        const double hz = 440.0 * std::exp2 ((midi - 69.0) / 12.0);
        add (from, to - from, [&] (double t)
        {
            const double envelope = std::min ({ 1.0, t / 0.005, (to - from - t) / 0.02 }) * (voice == 0 ? std::exp (-t * 1.5) : 0.4 + 0.6 * std::exp (-t * 3.0));
            double x = 0;
            for (int h = 1; h <= (voice == 0 ? 6 : 8); ++h) if (h * hz < 9000) x += std::sin (twoPi * h * hz * t) / (voice == 2 ? h * h : h);
            return level * envelope * x;
        });
    }

    void addMusic (const Settings& s, Random& random)
    {
        // Steps of the scale that the chords stand on; all start or end at home.
        static constexpr std::array<std::array<int, 4>, 6> major { { { 0, 4, 5, 3 }, { 0, 5, 3, 4 }, { 0, 3, 4, 0 }, { 0, 3, 0, 4 }, { 3, 4, 0, 0 }, { 0, 2, 3, 4 } } },
                                                          minor { { { 0, 5, 2, 6 }, { 0, 3, 4, 0 }, { 0, 6, 5, 6 }, { 0, 5, 3, 4 }, { 0, 0, 3, 4 }, { 0, 3, 6, 2 } } };
        static constexpr std::array<int, 7> majorScale { 0, 2, 4, 5, 7, 9, 11 }, minorScale { 0, 2, 3, 5, 7, 8, 10 };
        const auto& scale = s.isMinor ? minorScale : majorScale;
        const auto& chords = (s.isMinor ? minor : major)[(std::size_t) (random.unipolar() * 5.999f)];
        const bool raisesSeventh = s.isMinor && random.unipolar() < 0.5f;
        const double tuning = s.tuning / 100.0;

        const auto pitch = [&] (int step, bool isDominant)
        {
            const int octave = step / 7, degree = step % 7;
            return s.root + 12 * octave + scale[(std::size_t) degree] + (isDominant && raisesSeventh && degree == 6 ? 1 : 0) + tuning;
        };

        for (int bar = 0; bar < s.bars; ++bar)
        {
            const int chord = chords[(std::size_t) (bar % 4)];
            const bool isDominant = chord == 4;
            const double start = bar * 4.0;

            for (int note : { 0, 2, 4 })                addNote (at (start), at (start + 3.9), 48 + pitch (chord + note, isDominant), 0.05, 1);
            for (int i = 0; i < 4; ++i)                 addNote (at (start + i), at (start + i + 0.8), 36 + pitch (i == 3 && random.unipolar() < 0.4f ? chord + 4 : chord, isDominant), 0.14, 0);

            for (double beat = 0; beat < 4; beat += random.unipolar() < 0.5f ? 1.0 : 0.5)
                if (random.unipolar() < 0.7f)           // mostly notes of the chord
                    addNote (at (start + beat), at (start + beat + 0.45), 60 + pitch (random.unipolar() < 0.65f ? chord + 2 * (int) (random.unipolar() * 2.99f) : (int) (random.unipolar() * 6.99f), isDominant), 0.09, 2);
        }
    }
};
}
