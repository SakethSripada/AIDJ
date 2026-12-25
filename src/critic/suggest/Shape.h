#pragma once

#include "music/Track.h"
#include "plan/SetPlan.h"

namespace spritz::critic
{
/** What is known about a track, asked in bars. Everything has an answer, also for a track that little is known
    about: then it is an even stretch of music with phrases of 8 bars. */
class Shape
{
public:
    explicit Shape (const Track&);

    const Track& track() const                              { return *subject; }
    const TrackAnalysis& analysis() const                   { return *subject->analysis; }
    int bars() const                                        { return length; }

    /** Every place where a phrase starts, and the end of the last one. */
    const std::vector<int>& phrases() const                 { return starts; }
    bool startsSection (double bar) const;
    const Section& sectionAt (double bar) const;

    /** Means over some bars. */
    float energy (double from, double to) const;
    float activity (Stem, double from, double to) const;    // 0 to 1

    /** Beats in which somebody sings. */
    double sung (double from, double to) const;
    /** How many beats of a line are still to come at a bar that lies in the middle of it. */
    double lineLeft (double bar) const;
    double lineBegun (double bar) const;

    /** Whether all of the structure is worth believing. */
    bool isCertain() const                                  { return certain; }

private:
    const Track* subject;
    int length = 0;
    std::vector<int> starts;
    std::vector<Section> sections;
    bool certain = false;
};
}
