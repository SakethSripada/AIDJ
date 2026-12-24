#include "engine/deck/VinylVoice.h"
#include "dsp/core/Simd.h"
#include "dsp/delay/SincTable.h"
#include "engine/CompiledPlan.h"
#include <algorithm>
#include <cmath>

namespace aidj::engine
{
namespace
{
/** Kernels in steps of half an octave of speed. Reading faster needs a lower cutoff, or the top of the
    spectrum folds back, and a longer kernel to keep it as steep. */
class Kernels
{
public:
    static constexpr int numBanks = 7, longest = 256;   // up to eight times the speed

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
        const double steps = std::ceil (2.0 * std::log2 (std::max (rate, 1.0e-3) / 1.12));
        return (int) std::clamp (steps, 0.0, (double) (numBanks - 1));
    }

    const Bank& bank (int i) const                      { return banks[(std::size_t) i]; }

private:
    Kernels()
    {
        for (int i = 0; i < numBanks; ++i)
        {
            const double speed = std::exp2 (0.5 * i);
            auto& b = banks[(std::size_t) i];
            b.taps = (int) std::ceil (32 * speed / 4 - 1.0e-9) * 4;
            b.phases = std::max (128, (int) (512 / speed));
            b.rows = dsp::makeSincRows ({ b.taps, b.phases, 1.0 / speed, 16 * speed, 10.5 });
        }
    }

    std::array<Bank, numBanks> banks;
};

/** Below this rate the sound fades: a platter that stands still must not leave a constant voltage. */
constexpr double slowestAudible = 0.02;

/** The most that this fade moves in a quantum. A hand can stop within a few samples. */
constexpr float levelStep = 0.25f;

/** The positions within one quantum, as a parabola through its start, middle and end, so that the
    rate has no steps between quanta. */
struct Path
{
    double start, linear, square;                       // over s from 0 to 1

    Path (const Course& course)
    {
        const double a = course.tapeAt (0), b = course.tapeAt (quantum / 2), c = course.tapeAt (quantum);
        start = a;
        linear = -3 * a + 4 * b - c;
        square = 2 * a - 4 * b + 2 * c;
    }

    double at (double s) const                          { return start + s * (linear + s * square); }
    double rateAt (double s) const                      { return (linear + 2 * s * square) / quantum; }

    bool isPlainCopy() const
    {
        return std::abs (start - std::round (start)) < 1.0e-5 && std::abs (linear + square - quantum) < 1.0e-5
            && std::abs (square) < 1.0e-5;
    }
};

void readWith (const Kernels::Bank& bank, const std::array<double, quantum>& positions, Frame firstRead,
               const ChannelPointers& in, int channels, const ChannelPointers& out, bool mixIn)
{
    using dsp::Float4;
    alignas (16) std::array<float, Kernels::longest> weights;

    for (int i = 0; i < quantum; ++i)
    {
        const double whole = std::floor (positions[(std::size_t) i]);
        const double scaled = (positions[(std::size_t) i] - whole) * bank.phases;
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
            const float t = ((float) i + 1) / (float) quantum;
            target = mixIn ? target + (value - target) * t : value;
        }
    }
}
}

Workspace::Workspace (int frames) : storage ((std::size_t) (frames * maxChannels)), length (frames)
{
    for (std::size_t c = 0; c < pointers.size(); ++c)
        pointers[c] = storage.data() + c * (std::size_t) frames;
}

int VinylVoice::longestRead()                           { return (int) (fastestRate * quantum) + Kernels::longest + 4; }
void VinylVoice::prepare()                              { Kernels::shared(); }

bool VinylVoice::render (const Course& course, const PcmAsset& asset, TapeReader& reader, const Workspace& work, const ChannelPointers& out) noexcept
{
    const Path path (course);
    const int channels = asset.stems() * 2;

    if (path.isPlainCopy() && (level == 1 || lastBank < 0))
    {
        lastBank = 0;
        return reader.read (course, asset, (Frame) std::llround (path.start), quantum, out);
    }

    std::array<double, quantum> positions;
    for (int i = 0; i < quantum; ++i) positions[(std::size_t) i] = path.at ((double) i / quantum);

    const auto [lowest, highest] = std::minmax_element (positions.begin(), positions.end());
    const auto& kernels = Kernels::shared();
    const int bank = Kernels::bankFor (std::max (std::abs (path.rateAt (0)), std::abs (path.rateAt (1))));
    const int before = lastBank < 0 ? bank : lastBank;
    const float wantedLevel = std::min (1.0f, (float) (std::abs (path.rateAt (1)) / slowestAudible));
    const float startLevel = lastBank < 0 ? wantedLevel : level;
    level = std::clamp (wantedLevel, startLevel - levelStep, startLevel + levelStep);
    const int reach = kernels.bank (std::max (bank, before)).taps / 2;
    const auto firstRead = (Frame) std::floor (*lowest) - reach + 1;
    const auto count = (Frame) std::floor (*highest) + reach - firstRead + 1;
    lastBank = bank;

    if (! (count <= work.frames()))
    {
        // Faster than any hand. There would be nothing to hear anyway.
        for (int c = 0; c < channels; ++c) std::fill_n (out[(std::size_t) c], quantum, 0.0f);
        return true;
    }

    const bool isComplete = reader.read (course, asset, firstRead, (int) count, work.channels());

    if (before != bank)
        readWith (kernels.bank (before), positions, firstRead, work.channels(), channels, out, false);

    readWith (kernels.bank (bank), positions, firstRead, work.channels(), channels, out, before != bank);

    if (startLevel < 1 || level < 1)
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < quantum; ++i)
                out[(std::size_t) c][i] *= startLevel + (level - startLevel) * (float) i / (float) quantum;

    return isComplete;
}
}
