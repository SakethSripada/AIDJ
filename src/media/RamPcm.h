#pragma once

#include "base/Result.h"
#include "media/PcmAsset.h"
#include <array>
#include <cstdint>
#include <vector>

namespace spritz
{
/** A track in memory as 16-bit samples and one common gain, which is a quarter of the size of what
    a decoder gives and leaves noise at -101 dB. The gain keeps separated stems that overshoot full
    scale from clipping. */
class RamPcm final : public PcmAsset
{
public:
    using Stereo = std::array<std::span<const float>, 2>;

    /** One entry for an unseparated track, or numStems. All spans have to be of the same length.
        What came from a 16-bit file is stored without any change, anything finer is dithered. */
    static Result<std::shared_ptr<const RamPcm>> make (std::span<const Stereo> stems);
    static Result<std::shared_ptr<const RamPcm>> make (const Stereo& track)     { return make (std::span (&track, 1)); }

    /** From samples as samples() returned them: for a cache on disk. All channels one after another. */
    static Result<std::shared_ptr<const RamPcm>> fromSamples (std::span<const std::int16_t> channels, Frame frames, int stems, float scale);

    Frame frames() const override               { return length; }
    int stems() const override                  { return stemCount; }
    bool read (int stem, Frame start, std::span<float> left, std::span<float> right) const noexcept override;

    std::span<const std::int16_t> samples (int stem, int channel) const;
    float scale() const                         { return gain; }
    std::size_t bytes() const                   { return data.size() * sizeof (std::int16_t); }

private:
    RamPcm (Frame frames, int stems, float scale);

    std::size_t startOf (int stem, int channel) const;

    /** Silence around each channel, so that a read that overlaps an end stays a plain copy. */
    static constexpr Frame guardFrames = 64;

    Frame length = 0;
    int stemCount = 1;
    float gain = 1.0f / 32768.0f;
    std::vector<std::int16_t> data;
};
}
