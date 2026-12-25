#include "analysis/Analyzer.h"
#include "media/RamPcm.h"
#include <algorithm>

namespace spritz::analysis
{
AssetRef makeAsset (const Audio& track, double sampleRate, const Stems* stems)
{
    std::vector<const Audio*> parts;
    if (stems != nullptr)   for (const auto& s : *stems) parts.push_back (&s);
    else                    parts.push_back (&track);

    std::vector<Audio> converted (parts.size());

    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        if (parts[i]->sampleRate == sampleRate) continue;
        converted[i] = resample (*parts[i], sampleRate);
        parts[i] = &converted[i];
    }

    // Stems from a model can be a few frames shorter than the others or than the track.
    std::size_t frames = parts.front()->frames();
    for (const auto* p : parts) frames = std::min (frames, p->frames());

    std::vector<RamPcm::Stereo> spans;
    for (const auto* p : parts) spans.push_back ({ std::span (p->channels[0]).first (frames), std::span (p->channels[1]).first (frames) });

    auto asset = RamPcm::make (spans);
    return asset ? AssetRef (*asset) : nullptr;
}
}
