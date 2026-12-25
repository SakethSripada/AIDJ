#include "analysis/parts/Parts.h"

#include "analysis/models/ModelFiles.h"
#include "analysis/parts/Sections.h"
#include "analysis/parts/Segments.h"
#include "analysis/parts/VocalPhrases.h"
#include "analysis/separation/FrameTransform.h"
#include "analysis/separation/Separator.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
/** Whole bars up to the end of the last one in which something happens. What rings on after that is no bar. */
int countBars (const Audio& sound, const BeatGrid& grid, double audibleEnd)
{
    const double bars = grid.beatAt (audibleEnd) / grid.beatsPerBar;
    int count = std::max (1, (int) std::floor (bars + 0.25));

    std::vector<double> energies;

    for (int bar = 0; bar < count; ++bar)
    {
        const auto frameAt = [&] (int b) { return (std::size_t) std::clamp (grid.secondsAt (b * grid.beatsPerBar) * sound.sampleRate, 0.0, (double) sound.frames()); };
        double sum = 0;
        for (const auto& channel : sound.channels)
            for (auto n = frameAt (bar); n < frameAt (bar + 1); ++n) sum += channel[n] * channel[n];
        energies.push_back (sum);
    }

    constexpr double ringing = 1.0e-3;          // 30 dB below the loudest bar
    const double loudest = *std::ranges::max_element (energies);
    while (count > 1 && energies[(std::size_t) count - 1] < loudest * ringing) --count;
    return count;
}

Result<VoiceCurve> listenForVoice (const Audio& sound, const Models& models, const std::function<bool (double)>& keepGoing)
{
    if (! hasModels (models.folder, ModelSet::spleeter)) return VoiceCurve {};

    const bool converts = sound.sampleRate != FrameTransform::sampleRate;
    const Audio converted = converts ? resample (sound, FrameTransform::sampleRate) : Audio {};
    auto levels = findVocals (converts ? converted : sound, models.folder, keepGoing);
    if (! levels) return levels.error();

    VoiceCurve curve;
    curve.voice = std::move (levels->vocals);
    curve.everything = std::move (levels->everything);
    curve.start = VocalLevels::secondsAt (0);
    return curve;
}
}

AudibleRange findAudible (const Audio& sound)
{
    constexpr float audible = 0.001f;           // -60 dB
    AudibleRange range;
    bool found = false;

    for (const auto& channel : sound.channels)
    {
        const auto isHeard = [] (float x) { return std::abs (x) > audible; };
        const auto first = std::ranges::find_if (channel, isHeard);
        if (first == channel.end()) continue;
        const auto last = std::find_if (channel.rbegin(), channel.rend(), isHeard);

        const double start = (double) (first - channel.begin()) / sound.sampleRate, end = (double) (channel.rend() - last) / sound.sampleRate;
        range.start = found ? std::min (range.start, start) : start;
        range.end = std::max (range.end, end);
        found = true;
    }

    return range;
}

Status findParts (const Audio& sound, const Models& models, const Stems* stems, const std::function<bool (double)>& keepGoing, TrackAnalysis& track)
{
    const auto& grid = track.grid;
    const auto audible = findAudible (sound);
    track.audibleStart = audible.start;
    track.audibleEnd = audible.end;
    track.bars = 0;
    track.sections.clear();
    track.phrases.clear();
    track.barEnergy.clear();
    track.vocals.clear();
    track.stemActivity.assign (numStems, {});
    track.stemActivityIsEstimated = stems == nullptr;
    if (audible.end <= audible.start || grid.secondsAt (0) >= audible.end) return Ok {};

    track.bars = countBars (sound, grid, audible.end);
    const auto bars = measureBars (SoundFrames::of (sound), grid, track.bars);

    const auto curve = stems != nullptr ? Result<VoiceCurve> (voiceCurveOf ((*stems)[(std::size_t) Stem::vocals], sound))
                                        : listenForVoice (sound, models, keepGoing);
    if (! curve) return curve.error();
    track.vocals = findVocalPhrases (*curve, grid);

    track.stemActivity = stems != nullptr ? measureActivity (*stems, grid, track.bars) : estimateActivity (bars);
    track.stemActivity[(std::size_t) Stem::vocals] = vocalActivity (*curve, track.vocals, grid, track.bars);

    const auto energy = measureEnergy (bars, grid.bpm());
    const auto segments = findSegments (bars, track.stemActivity[(std::size_t) Stem::vocals]);
    track.energy = energy.track;
    track.barEnergy = energy.bars;
    track.phrases = phrasesIn (segments);
    track.sections = nameSegments (segments, bars, energy, track.stemActivity);
    return Ok {};
}
}
