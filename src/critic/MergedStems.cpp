#include "critic/MergedStems.h"
#include <algorithm>
#include <array>

namespace spritz::critic
{
bool MergedStems::read (int, Frame start, std::span<float> left, std::span<float> right) const noexcept
{
    std::array<float, 256> l, r;
    bool isThere = true;

    for (std::size_t done = 0; done < left.size(); done += l.size())
    {
        const auto count = std::min (l.size(), left.size() - done);
        const auto toLeft = left.subspan (done, count), toRight = right.subspan (done, count);
        isThere = asset->read (0, start + (Frame) done, toLeft, toRight) && isThere;

        for (int stem = 1; stem < asset->stems(); ++stem)
        {
            isThere = asset->read (stem, start + (Frame) done, std::span (l).first (count), std::span (r).first (count)) && isThere;
            for (std::size_t i = 0; i < count; ++i)
            {
                toLeft[i] += l[i];
                toRight[i] += r[i];
            }
        }
    }

    return isThere;
}
}
