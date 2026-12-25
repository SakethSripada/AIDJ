#pragma once

#include "analysis/Analyzer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <vector>

namespace spritz::analysis
{
/** Plays dance music in which every beat is known to the sample. */
class Song
{
public:
    enum class Drums : std::uint8_t { fourOnTheFloor, breakbeat };

    struct Settings
    {
        double bpm = 124, start = 0;            // of the first downbeat, seconds
        int bars = 48;
        Drums drums = Drums::fourOnTheFloor;
        double looseness = 0;                   // how many ms a drummer's tempo wanders from beat to beat
        double sampleRate = 44100;
    };

    std::vector<double> beats;                  // seconds
    Audio audio;

    explicit Song (const Settings& s) : settings (s), random (7)
    {
        double time = s.start;
        for (int i = 0; i <= s.bars * 4; ++i)
        {
            beats.push_back (time);
            time += 60 / tempoAt (i) + s.looseness * 0.001 * std::sin (i * 0.21);
        }
        play();
    }

    /** One tempo up to a bar and another from there on. */
    Song (const Settings& s, int changeAtBar, double secondBpm) : settings (s), changeBeat (changeAtBar * 4), otherBpm (secondBpm), random (7)
    {
        double time = s.start;
        for (int i = 0; i <= s.bars * 4; ++i) { beats.push_back (time); time += 60 / tempoAt (i); }
        play();
    }

    /** Hits before the first downbeat, that many beats of them. */
    void addPickup (double lengthInBeats)
    {
        for (double beat = lengthInBeats; beat > 0; beat -= 0.5) addNoise (beats.front() - beat * (beats[1] - beats[0]), 0.4, 0.05);
        finish();
    }

private:
    double tempoAt (int beat) const             { return beat < changeBeat ? settings.bpm : otherBpm; }

    template <class Shape>
    void add (double seconds, double length, Shape&& shape)
    {
        const double first = std::ceil (seconds * settings.sampleRate);
        for (double n = std::max (0.0, first); n < (double) mono.size() && n / settings.sampleRate < seconds + length; ++n)
            mono[(std::size_t) n] += (float) shape (n / settings.sampleRate - seconds);
    }

    /** Tuned to the key, A minor. */
    void addKick (double seconds)
    {
        add (seconds, 0.3, [] (double t) { return 0.8 * std::exp (-t / 0.09) * std::min (1.0, t * 4000) * std::sin (2 * std::numbers::pi * (55 * t + 3.2 * (1 - std::exp (-t / 0.02)))); });
    }

    void addNoise (double seconds, double level, double decay)
    {
        std::uniform_real_distribution<double> noise (-1, 1);
        double previous = 0;
        add (seconds, 7 * decay, [&] (double t)
        {
            const double x = noise (random), bright = x - previous;
            previous = x;
            return level * bright * std::exp (-t / decay) * std::min (1.0, t * 4000);
        });
    }

    void addTone (double from, double to, double hz, double level)
    {
        add (from, to - from, [&] (double t)
        {
            double x = 0;
            for (int h = 1; h <= 5; ++h) x += std::sin (2 * std::numbers::pi * h * hz * t) / h;
            return level * x * std::min ({ 1.0, t / 0.02, (to - from - t) / 0.02 });
        });
    }

    void play()
    {
        mono.assign ((std::size_t) (beats.back() * settings.sampleRate), 0.0f);
        const bool isBroken = settings.drums == Drums::breakbeat;

        for (int i = 0; i < settings.bars * 4; ++i)
        {
            const double beat = beats[(std::size_t) i], length = beats[(std::size_t) i + 1] - beat;
            const int inBar = i % 4, bar = i / 4;
            // A breakdown without drums, and a hat that comes in with the second phrase.
            const bool hasDrums = bar < settings.bars / 2 || bar >= settings.bars / 2 + 8;

            if (hasDrums)
            {
                if (! isBroken || inBar == 0) addKick (beat);
                if (isBroken && inBar == 2) addKick (beat + length / 2);
                if (inBar % 2 == 1) addNoise (beat, 0.35, 0.08);
                if (bar >= 8) addNoise (beat + length / 2, 0.12, 0.02);
                if (isBroken) addNoise (beat, 0.08, 0.02);
            }

            // Am, F, C, G, a bar each. The bass keeps off the kick, as it does in dance music.
            static constexpr double roots[] { 55.0, 43.65, 65.41, 49.0 };
            const double root = roots[bar % 4];
            if (bar >= 4 && hasDrums) addTone (beat + length / 2, beat + 0.95 * length, root, 0.12);
            if (inBar == 0)
                for (double ratio : { 4.0, bar % 4 == 0 ? 4.7568 : 5.0397, 5.9932 }) addTone (beat, beats[(std::size_t) i + 4] - 0.01, root * ratio, 0.05);
        }

        finish();
    }

    void finish()
    {
        audio.sampleRate = settings.sampleRate;
        audio.channels = { mono, mono };
    }

    Settings settings;
    int changeBeat = 1 << 30;
    double otherBpm = 0;
    std::vector<float> mono;
    std::mt19937 random;
};
}
