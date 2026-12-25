#include "engine/deck/SincReader.h"
#include "dsp/core/Simd.h"
#include "dsp/delay/SincTable.h"
#include <algorithm>
#include <cmath>

namespace spritz::engine::sinc
{
namespace
{
/** Kernels in steps of a quarter of an octave of speed. Reading faster needs a lower cutoff, or the top of the
    spectrum folds back, and a longer kernel to keep it as steep. */
class Kernels
{
public:
    static constexpr int numBanks = 13;                // up to eight times the speed

    struct Bank
    {
        int taps = 0, phases = 0;
        std::vector<float> rows;
    };

    static const Kernels& shared()
    {
        static const Kernels kernels;
        return kernels;
    }

    static int bankFor (double rate)
    {
        // Slightly late, so that ordinary tempo changes stay in the first bank and keep their treble.
        const double steps = std::ceil (4.0 * std::log2 (std::max (rate, 1.0e-3) / 1.12));
        return (int) std::clamp (steps, 0.0, (double) (numBanks - 1));
    }

    const Bank& bank (int i) const                      { return banks[(std::size_t) i]; }

private:
    Kernels()
    {
        for (int i = 0; i < numBanks; ++i)
        {
            const double speed = std::exp2 (0.25 * i);
            auto& b = banks[(std::size_t) i];
            b.taps = (int) std::ceil (32 * speed / 4 - 1.0e-9) * 4;
            b.phases = std::max (128, (int) (512 / speed));
            b.rows = dsp::makeSincRows ({ b.taps, b.phases, 1.0 / speed, 16 * speed, 10.5 });
        }
    }

    std::array<Bank, numBanks> banks;
};
}

void prepare()                                          { Kernels::shared(); }
int bankFor (double rate)                               { return Kernels::bankFor (rate); }
int reachOf (int bank)                                  { return Kernels::shared().bank (bank).taps / 2; }

void read (int bankIndex, std::span<const double> positions, Frame firstRead, const ChannelPointers& in, int channels,
           const ChannelPointers& out, bool mixIn) noexcept
{
    using dsp::Float4;
    const auto& bank = Kernels::shared().bank (bankIndex);
    alignas (16) std::array<float, longest> weights;

    for (std::size_t i = 0; i < positions.size(); ++i)
    {
        const double whole = std::floor (positions[i]);
        const double scaled = (positions[i] - whole) * bank.phases;
        const auto phase = (std::size_t) scaled;
        const Float4 blend = (float) (scaled - (double) phase);
        const float* const row = bank.rows.data() + phase * (std::size_t) bank.taps;
        const float* const nextRow = row + bank.taps;

        for (int k = 0; k < bank.taps; k += 4)
        {
            const Float4 here = Float4::load (row + k);
            (here + (Float4::load (nextRow + k) - here) * blend).store (weights.data() + k);
        }

        const auto offset = (Frame) whole - (bank.taps / 2 - 1) - firstRead;

        for (int c = 0; c < channels; ++c)
        {
            const float* const x = in[(std::size_t) c] + offset;
            Float4 sum = 0.0f;
            for (int k = 0; k < bank.taps; k += 4)
                sum += Float4::load (x + k) * Float4::load (weights.data() + k);

            alignas (16) std::array<float, 4> lanes;
            sum.store (lanes.data());
            const float value = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
            float& target = out[(std::size_t) c][i];

            // From the filter of the last quantum to a new one.
            const float t = ((float) i + 1) / (float) positions.size();
            target = mixIn ? target + (value - target) * t : value;
        }
    }
}
}
