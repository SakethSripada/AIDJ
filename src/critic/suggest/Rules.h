#pragma once

#include "critic/suggest/Shape.h"
#include "plan/Styles.h"
#include <string>
#include <string_view>
#include <vector>

namespace spritz::critic
{
/** Two tracks, and how the second would be played after the first. */
struct Pairing
{
    Shape from, to;
    const plan::Item& item;                     // that is left
    double entered = 0;                         // the bar at which it was, or will be, heard first
    double tempoRatio = 1;                      // of the new one
    int semitones = 0;
    double stretch = 0;                         // 0.03: the new one is 3 % faster in the set than the old one
    bool knowsKeys = false, keysFit = true;
    std::vector<std::string> recentStyles {};   // of the last mixes before this one, latest first

    double bpm() const                          { return from.analysis().grid.bpm() * item.tempoRatio; }
};

/** A way from one to the other. The bars are those in which the tracks change over, each in its own count. */
struct Candidate
{
    const plan::Style* style = nullptr;
    double leave = 0, enter = 0;
    double bars = 0, change = 0;

    double score = 0;                           // 0 to 100, by rules
    std::vector<std::string> reasons;           // what speaks for it, most important first

    double atBar (const Pairing& p) const       { return leave - change / p.item.tempoRatio; }
    double inBar (const Pairing& p) const       { return enter - change / p.tempoRatio; }
};

/** Everything that is possible, unrated. */
std::vector<Candidate> candidatesFor (const Pairing&, std::string_view style, double earliestBar, double latestBar);

/** Says how good a candidate is and why. False if it can't work. Takes microseconds. */
bool rate (Candidate&, const Pairing&);
}
