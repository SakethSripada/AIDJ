#include "RateConverter.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace spritz::session
{
void RateConverter::prepare (double inputRate, double outputRate, int mostAtOnce)
{
    table = &Table::shared();
    isSameRate = inputRate == outputRate;
    reach = isSameRate ? 0 : numTaps / 2;
    step = inputRate / outputRate;
    cutoff = table->cutoffFor (step);
    for (auto& channel : buffer) channel.assign ((std::size_t) (mostAtOnce + 2 * numTaps), 0.0f);
    reset();
}

void RateConverter::reset()
{
    for (auto& channel : buffer) std::fill (channel.begin(), channel.end(), 0.0f);

    // The kernel reaches back as far as forward, so silence stands before the first frame.
    filled = 2 * reach;
    position = reach;
}

int RateConverter::missingFor (int outputFrames) const
{
    if (outputFrames <= 0) return 0;
    const double last = position + step * (outputFrames - 1);
    return std::max (0, (int) std::floor (last) + reach + 1 - filled);
}

int RateConverter::available() const
{
    return std::max (0, (int) std::ceil (waiting() / step - 1.0e-9));
}

void RateConverter::put (const float* left, const float* right, int frames) noexcept
{
    const auto place = (std::size_t) filled;
    const auto count = std::min ((std::size_t) std::max (0, frames), buffer[0].size() - place);

    for (std::size_t c = 0; c < 2; ++c)
    {
        const float* const from = c == 0 ? left : right;
        if (from != nullptr)    std::memcpy (buffer[c].data() + place, from, count * sizeof (float));
        else                    std::fill_n (buffer[c].data() + place, count, 0.0f);
    }

    filled += (int) count;
}

void RateConverter::take (float* left, float* right, int frames) noexcept
{
    const float *const l = buffer[0].data(), *const r = buffer[1].data();

    if (left == nullptr && right == nullptr)
    {
        position += step * frames;
    }
    else for (int i = 0; i < frames; ++i, position += step)
    {
        const auto whole = (int) position;
        const double fraction = position - whole;
        const auto sound = isSameRate ? std::array { l[whole], r[whole] } : table->read (l + whole, r + whole, fraction, cutoff);
        if (left != nullptr)  left[i] = sound[0];
        if (right != nullptr) right[i] = sound[1];
    }

    forgetUsed();
}

void RateConverter::forgetUsed() noexcept
{
    const int used = std::min ((int) position, filled) - reach;
    if (used <= 0) return;

    for (auto& channel : buffer) std::memmove (channel.data(), channel.data() + used, (std::size_t) (filled - used) * sizeof (float));
    filled -= used;
    position -= used;
}
}
