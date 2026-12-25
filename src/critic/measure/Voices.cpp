#include "critic/measure/Voices.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
using engine::DeckParam;

/** How much of the middle of a voice, around 600 Hz, a filter leaves. */
double filterGain (double highPass, double lowPass)
{
    constexpr double voice = 600;
    const double up = std::pow (highPass / voice, 4), down = std::pow (voice / lowPass, 4);
    return 1 / std::sqrt ((1 + up) * (1 + down));
}

double gainAt (const Scene& scene, const Side& side, double beat)
{
    const auto value = [&] (DeckParam p) { return (double) scene.value (side, p, beat); };
    const double stem = side.hasStems() ? value (DeckParam::vocals) : 1.0;
    return value (DeckParam::trim) * value (DeckParam::fader) * value (DeckParam::mid) * stem * filterGain (value (DeckParam::highPass), value (DeckParam::lowPass));
}

double energyOf (const Side& side, double from, double to)
{
    constexpr int stem = (int) Stem::vocals;
    std::array<float, 1024> left, right;
    const auto length = (Frame) std::max (1.0, to - from);
    double sum = 0;

    for (Frame done = 0; done < length; done += (Frame) left.size())
    {
        const auto count = (std::size_t) std::min<Frame> ((Frame) left.size(), length - done);
        side.asset->read (stem, (Frame) from + done, std::span (left).first (count), std::span (right).first (count));
        for (std::size_t i = 0; i < count; ++i) sum += (double) left[i] * left[i] + (double) right[i] * right[i];
    }

    return sum / (double) length * side.matching * side.matching;
}

Voices::Side listen (const Heard& heard, const Side& side, const SideLevels& levels)
{
    const auto& scene = heard.scene;
    const auto cells = (std::size_t) (scene.beats * Voices::cellsPerBeat);
    constexpr double step = 1.0 / Voices::cellsPerBeat;

    Voices::Side result;
    result.sung.resize (cells);
    result.gain.resize (cells);
    result.isCertain = side.hasStems();
    std::vector<double> sounding;

    for (std::size_t i = 0; i < cells; ++i)
    {
        const double beat = scene.firstBeat + (double) i * step, setBeat = scene.start + beat;
        const bool isThere = side.isThereAt (setBeat);
        if (isThere) result.gain[i] = gainAt (scene, side, beat + step / 2);
        else if (setBeat < side.place->startBeat - 4 || setBeat > side.place->endBeat + 4) continue;

        const double at = side.trackBeatAt (setBeat + step / 2);
        const auto& lines = side.analysis().vocals;
        if (std::none_of (lines.begin(), lines.end(), [at] (auto& l) { return at >= l.start && at < l.end; })) continue;

        const double from = side.sourceFrameAt (setBeat, scene.rate());
        const double length = scene.rate() * 60 / side.analysis().grid.bpmAt (at) * step;
        result.sung[i] = side.hasStems() ? energyOf (side, from, from + length) : isThere ? levels.own[i / Voices::cellsPerBeat].loudness : 1.0e-3;
        if (result.sung[i] > 0) sounding.push_back (result.sung[i]);
    }

    if (! side.hasStems() || sounding.empty()) return result;

    // Between words there is breath, reverb and what the separation has left over.
    const auto usual = sounding.begin() + (std::ptrdiff_t) (sounding.size() * 7 / 10);
    std::nth_element (sounding.begin(), usual, sounding.end());
    const double quietest = *usual * 0.03;
    for (auto& s : result.sung) if (s < quietest) s = 0;
    return result;
}
}

Voices measureVoices (const Heard& heard)
{
    return { listen (heard, heard.scene.out, heard.out), listen (heard, heard.scene.in, heard.in) };
}
}
