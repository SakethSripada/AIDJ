#pragma once

#include "music/Stem.h"
#include "music/TempoMap.h"
#include <memory>
#include <span>

namespace spritz
{
/** The sound of a track in memory, at the engine's sample rate. Never changes once it is made, so
    any thread may read it. */
class PcmAsset
{
public:
    virtual ~PcmAsset() = default;

    virtual Frame frames() const = 0;

    /** 1 while a track hasn't been separated, otherwise numStems. The stems add up to the original. */
    virtual int stems() const = 0;

    /** Realtime safe. Fills both spans, with silence outside the recording. Returns false, and leaves
        silence, if this part isn't in memory. */
    virtual bool read (int stem, Frame start, std::span<float> left, std::span<float> right) const noexcept = 0;
};

using AssetRef = std::shared_ptr<const PcmAsset>;
}
