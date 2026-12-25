#pragma once

#include <array>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace spritz::dsp::timegate
{
/** A point on a curve that covers one pattern, from position 0 to 1. */
struct CurvePoint
{
    double position = 0, value = 0;
    double tension = 0;                 // -1 to 1, bends the line to the next point; 0 is straight

    bool operator== (const CurvePoint&) const = default;
};

/** A line through points. Two points at the same position make a jump. It can't change once
    made, so the audio thread can read it freely. */
class Curve
{
public:
    /** Sorts the points and puts anything out of range back inside. No points means a flat
        line at the lowest value. */
    Curve (std::vector<CurvePoint> points, double lowest, double highest);

    struct Value
    {
        double value = 0;
        int piece = 0;                  // goes up by one at every jump
    };

    /** A position this close below a jump counts as being on it, since hosts round. */
    static constexpr double tolerance = 2.0e-8;

    Value at (double position) const;

    /** Where the next jump after a position is, or 1 if there are no more. */
    double nextJump (double position) const;

    std::span<const CurvePoint> points() const      { return data; }

private:
    std::size_t firstAfter (double position) const;

    std::vector<CurvePoint> data;
    std::vector<int> pieces;            // the piece that starts at or contains each point
};

/** What one slot does to the sound, played in time with the song. */
struct Pattern
{
    std::string name;

    /** How far behind the song to play, as a fraction of the pattern's length. Flat is normal
        speed, a slope of 1 stands still and a slope of 2 plays backward. */
    Curve time;

    /** 0 is silent, 1 is full level. */
    Curve volume;

    static constexpr double longestDelay = 4.0;

    static std::shared_ptr<const Pattern> make (std::string name, std::vector<CurvePoint> time, std::vector<CurvePoint> volume);
};

inline constexpr std::size_t numSlots = 32;
using PatternBank = std::array<std::shared_ptr<const Pattern>, numSlots>;

const PatternBank& factoryPatterns();
}
