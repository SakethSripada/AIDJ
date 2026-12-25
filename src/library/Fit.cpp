#include "Fit.h"
#include "Catalog.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace spritz::library
{
namespace
{
float between (double x, double x0, double y0, double x1, double y1)
{
    return (float) (y0 + (y1 - y0) * std::clamp ((x - x0) / (x1 - x0), 0.0, 1.0));
}

/** Up to 3 percent nobody hears the stretch; beyond 8 only cuts, echoes and tempo ramps still work. */
float tempoScore (double stretch)
{
    const auto percent = std::abs (stretch) * 100;
    if (percent <= 3) return between (percent, 0, 1.0, 3, 0.96);
    if (percent <= 8) return between (percent, 3, 0.96, 8, 0.72);
    return between (percent, 8, 0.72, 16, 0.3);
}

float keyScore (const FitParts& p)
{
    switch (p.relation)
    {
        case KeyRelation::same:         return 1.0f;
        case KeyRelation::relative:
        case KeyRelation::fifth:        return 0.96f;
        default:                        break;
    }

    // One semitone is hardly heard on a whole track, two are.
    if (p.shift && std::abs (*p.shift) == 1)    return 0.86f;
    if (p.relation == KeyRelation::wholeTone)   return 0.78f;
    if (p.shift && std::abs (*p.shift) == 2)    return 0.74f;
    return 0.66f;
}

/** A step up is what a set needs most of the time, so it costs less than one down. */
float energyScore (double step)
{
    return step >= 0 ? between (step, 1.2, 1.0, 5, 0.6) : between (-step, 0.4, 1.0, 5, 0.5);
}

/** How much of a stretch of bars is sung. */
double sungPart (const TrackAnalysis& a, double startBar, double endBar)
{
    const auto start = startBar * a.grid.beatsPerBar, end = endBar * a.grid.beatsPerBar;
    if (end <= start) return 0;

    double sung = 0;
    for (auto& span : a.vocals)
    {
        if (span.start >= end) break;
        sung += std::max (0.0, std::min (span.end, end) - std::max (span.start, start));
    }
    return sung / (end - start);
}

/** The title without "(Extended Mix)" and the like. */
std::string_view baseTitle (std::string_view title)
{
    const auto bracket = title.find_first_of ("([", 1);
    auto base = bracket == std::string_view::npos ? title : title.substr (0, bracket);
    while (base.ends_with (' ')) base.remove_suffix (1);
    return base;
}

std::string signedNumber (int n)                { return (n > 0 ? "+" : "") + std::to_string (n); }
}

Side sideOf (const Entry& e)
{
    return { *e.track, e.field (Field::title), e.field (Field::artist), e.field (Field::genre), e.bpm, e.key };
}

FitParts weigh (const Side& a, const Side& b)
{
    FitParts p;
    p.isSameTrack = &a.track == &b.track || (a.track.id == b.track.id && (a.track.id != 0 || a.track.path == b.track.path));
    if (p.isSameTrack) return p;

    p.isSameArtist = ! a.artist.empty() && a.artist == b.artist;
    p.isOtherVersion = p.isSameArtist && ! a.title.empty() && baseTitle (a.title) == baseTitle (b.title);
    p.variety = p.isOtherVersion ? 0.3f : p.isSameArtist ? 0.8f : 1.0f;

    p.tempoIsKnown = a.bpm > 0 && b.bpm > 0;
    if (p.tempoIsKnown)
    {
        // The tempo that the next track is heard in is its own, half or double, whichever is closest.
        for (const auto octave : { 2.0, 0.5 })
            if (std::abs (std::log (b.bpm * octave / a.bpm)) < std::abs (std::log (b.bpm * p.octave / a.bpm)) - 1e-9) p.octave = octave;

        p.stretch = b.bpm * p.octave / a.bpm - 1;
        p.tempo = tempoScore (p.stretch) * (p.octave == 1 ? 1.0f : 0.85f);
    }
    else p.tempo = 0.7f;

    p.keyIsKnown = a.key && b.key;
    if (p.keyIsKnown)
    {
        p.relation = relationBetween (*a.key, *b.key);
        if (! isCompatible (*a.key, *b.key)) p.shift = shiftToMatch (*b.key, *a.key);
        p.key = keyScore (p);

        // A key that was hardly found, as in a drum track, clashes with nothing.
        if (a.track.analysis != nullptr && b.track.analysis != nullptr)
            p.key = 1 - (1 - p.key) * std::clamp (std::min (a.track.analysis->keyConfidence, b.track.analysis->keyConfidence) * 2, 0.3f, 1.0f);
    }
    else p.key = 0.8f;

    p.isOtherGenre = ! a.genre.empty() && ! b.genre.empty() && a.genre.find (b.genre) == std::string_view::npos && b.genre.find (a.genre) == std::string_view::npos;
    if (p.isOtherGenre) p.character *= 0.92f;

    const auto* from = a.track.analysis.get();
    const auto* to = b.track.analysis.get();
    p.energyIsKnown = from != nullptr && to != nullptr;
    if (! p.energyIsKnown) return p;

    const auto step = (double) to->energy - from->energy;
    p.energyStep = (int) std::lround (step);
    p.energy = energyScore (step);

    // Where the two meet is decided later, but it is usually near the end of one and the start of the other.
    const auto clash = std::min (sungPart (*from, from->bars - 24, from->bars - 8), sungPart (*to, 0, 16));
    p.vocals = (float) (1 - 0.25 * clash);
    if (! to->vocals.empty()) p.vocalsFromBar = (int) std::floor (to->vocals.front().start / to->grid.beatsPerBar);

    // Gain makes them equally loud. A track that is much more or less compressed still sounds like another era.
    const auto range = [] (const TrackAnalysis& t) { return (double) t.truePeak - t.loudness; };
    p.character *= between (std::abs (range (*from) - range (*to)), 3, 1.0, 10, 0.88);
    if (std::min (from->gridConfidence, to->gridConfidence) < 0.6f) p.character *= 0.9f;
    return p;
}

float FitParts::score() const
{
    return isSameTrack ? 0.0f : 100 * tempo * key * energy * vocals * character * variety;
}

std::string FitParts::reason() const
{
    if (isSameTrack) return "the same track";

    // The most important first: what is wrong, then what is good.
    struct Remark { float weight; std::string words; };
    std::vector<Remark> remarks;
    const auto add = [&] (float weight, std::string words) { remarks.push_back ({ weight, std::move (words) }); };

    if (isOtherVersion)     add (2, "another version of it");
    else if (isSameArtist)  add (1 - variety, "same artist");

    if (keyIsKnown)
    {
        const auto isWhole = relation == KeyRelation::same || relation == KeyRelation::relative;
        auto words = (isWhole ? "" : "key ") + std::string (describe (relation));
        if (shift) words += " (" + signedNumber (*shift) + " matches)";
        add (std::max (1 - key, 0.12f), std::move (words));
    }

    if (tempoIsKnown)
    {
        const auto percent = (int) std::lround (stretch * 100);
        std::string words = octave == 2 ? "heard at double tempo" : octave == 0.5 ? "heard at half tempo" : "";
        if (percent != 0) words += (words.empty() ? "" : ", ") + std::to_string (std::abs (percent)) + "% " + (percent > 0 ? "faster" : "slower");
        add (std::max (1 - tempo, 0.02f), words.empty() ? "same tempo" : words);
    }

    if (energyIsKnown)
    {
        add (energyStep == 0 ? 0.01f : std::max (1 - energy, 0.05f), energyStep == 0 ? "same energy" : "energy " + signedNumber (energyStep));
        if (vocals < 0.95f)             add (1 - vocals, "vocals over vocals");
        else if (vocalsFromBar >= 32)   add (0.04f, "no vocals before bar " + std::to_string (vocalsFromBar + 1));
        else if (vocalsFromBar < 0)     add (0.04f, "no vocals");
    }
    else add (0.03f, "not analyzed yet");

    if (isOtherGenre) add (0.06f, "other genre");

    std::stable_sort (remarks.begin(), remarks.end(), [] (auto& a, auto& b) { return a.weight > b.weight; });
    if (remarks.size() > 4) remarks.resize (4);

    std::string text;
    for (auto& remark : remarks) text += (text.empty() ? "" : ", ") + remark.words;
    return text;
}

Fit fitBetween (const Track& current, const Track& next)
{
    // Not owned: the entries live only as long as this call.
    const auto borrow = [] (const Track& t) { return Entry (TrackRef (TrackRef(), &t)); };
    const auto a = borrow (current), b = borrow (next);
    const auto parts = weigh (sideOf (a), sideOf (b));
    return { parts.score(), parts.reason() };
}
}
