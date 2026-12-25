#include "analysis/models/ModelFiles.h"
#include "analysis/separation/FrameTransform.h"
#include "analysis/separation/Separator.h"
#include <algorithm>

namespace spritz::analysis
{
namespace
{
/** Puts whatever the stems leave of the sound into the melody, which is the stem for everything else. */
void completeMelody (const Audio& sound, Stems& stems)
{
    const auto& [drums, bass, melody, vocals] = stems;

    for (std::size_t c = 0; c < sound.channels.size(); ++c)
        for (std::size_t n = 0; n < sound.frames(); ++n)
            stems[(std::size_t) Stem::melody].channels[c][n] = sound.channels[c][n]
                                                             - (drums.channels[c][n] + bass.channels[c][n] + vocals.channels[c][n]);
}
}

Result<Stems> separateWith (Separator& separator, const Audio& sound, const Progress& progress)
{
    const bool converts = sound.sampleRate != FrameTransform::sampleRate;
    const Audio converted = converts ? resample (sound, FrameTransform::sampleRate) : Audio {};
    const Audio& input = converts ? converted : sound;

    Stems stems;

    for (auto& stem : stems)
    {
        stem.sampleRate = input.sampleRate;
        for (auto& channel : stem.channels) channel.resize (input.frames());
    }

    if (input.frames() > 0)
        if (const auto status = separator.separate (input, stems, progress); ! status) return status.error();

    if (converts)
    {
        for (auto& stem : stems)
        {
            stem = resample (stem, sound.sampleRate);
            for (auto& channel : stem.channels) channel.resize (sound.frames());
        }
    }

    completeMelody (sound, stems);
    return stems;
}

Result<Stems> separate (const Audio& sound, const Models& models, const Progress& progress)
{
    auto separator = hasModels (models.folder, ModelSet::demucs) ? makeDemucs (pathOf (models.folder, "htdemucs.onnx"))
                                                                 : makeSpleeter (models.folder);
    if (! separator) return separator.error();
    return separateWith (**separator, sound, progress);
}
}
