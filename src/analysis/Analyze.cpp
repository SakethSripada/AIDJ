#include "Analyzer.h"
#include "analysis/beats/GridFinder.h"
#include "analysis/key/KeyFinder.h"
#include "analysis/loudness/Loudness.h"
#include "analysis/parts/Parts.h"
#include <optional>

namespace spritz::analysis
{
namespace
{
/** Where in the whole analysis each step ends, by how long they take. */
struct Steps { double beats, key, parts; };
constexpr Steps withModel { 0.65, 0.7, 1.0 }, withoutModel { 0.5, 0.65, 1.0 };

std::vector<float> monoOf (const dsp::SampleBuffer& sound)
{
    std::vector<float> mono ((std::size_t) sound.numFrames());
    const float *left = sound.channel (0), *right = sound.channel (1);
    for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (left[i] + right[i]);
    return mono;
}

const Error stopped { "The analysis was stopped." };
}

Result<TrackAnalysis> analyze (const Audio& audio, const Models& models, const Stems* stems, const std::function<bool (double)>& keepGoing)
{
    if (audio.frames() == 0 || ! (audio.sampleRate > 0)) return Error { "There is no sound in this file." };
    bool goesOn = true;                                 // once stopped it stays stopped
    const auto report = [&] (double done) { return goesOn = goesOn && (! keepGoing || keepGoing (done)); };

    TrackAnalysis result;
    result.seconds = (double) audio.frames() / audio.sampleRate;
    const auto audible = findAudible (audio);
    result.audibleStart = audible.start;
    result.audibleEnd = audible.end;

    const auto loudness = measureLoudness (audio);
    result.loudness = loudness.loudSections;
    result.integratedLoudness = loudness.integrated;
    result.truePeak = loudness.truePeak;
    if (audible.end <= audible.start) return result;
    if (! report (0.03)) return stopped;

    const auto sound = dsp::SampleBuffer::create (audio.channels[0], audio.channels[1], audio.sampleRate);
    const auto bands = MelSpectrogram::of (*sound);
    std::optional<BeatOdds> odds;

    // A model that is missing or broken is no reason to refuse a track.
    if (models.canFindBeats())
        if (auto model = BeatModel::load (models.folder))
        {
            auto heard = model->listen (bands, [&] (double part) { return report (0.05 + (withModel.beats - 0.1) * part); });
            if (heard) odds = std::move (*heard);
            else if (! goesOn) return stopped;
        }

    const auto& steps = odds ? withModel : withoutModel;
    const auto grid = findGrid ({ *sound, OnsetCurve::of (monoOf (*sound), audio.sampleRate), bands, odds ? &*odds : nullptr, audible.start, audible.end });
    result.grid = grid.grid;
    result.gridConfidence = grid.confidence;
    if (! report (steps.beats)) return stopped;

    auto keyModel = KeyModel::load (models.folder);
    const auto key = findKey (*sound, keyModel ? &*keyModel : nullptr);
    result.key = key.key;
    result.keyConfidence = key.confidence;
    result.tuningCents = key.tuningCents;
    if (! report (steps.key)) return stopped;

    const auto parts = findParts (audio, models, stems, [&] (double part) { return report (steps.key + (steps.parts - steps.key) * part); }, result);
    if (! parts) return parts.error();
    return result;
}
}
