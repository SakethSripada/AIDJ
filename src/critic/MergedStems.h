#pragma once

#include "media/PcmAsset.h"

namespace spritz::critic
{
/** A separated track played as one. Stretching four stems takes four times as long as stretching their sum,
    and as long as nothing moves a single stem both sound the same. */
class MergedStems : public PcmAsset
{
public:
    explicit MergedStems (AssetRef a) : asset (std::move (a)) {}

    Frame frames() const override               { return asset->frames(); }
    int stems() const override                  { return 1; }
    bool read (int stem, Frame start, std::span<float> left, std::span<float> right) const noexcept override;

private:
    AssetRef asset;
};
}
