#include "engine/deck/VinylVoice.h"
#include "engine/CompiledPlan.h"
#include "engine/deck/SincReader.h"
#include <algorithm>
#include <cmath>

namespace spritz::engine
{
namespace
{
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
}

Workspace::Workspace (int frames) : storage ((std::size_t) (frames * maxChannels)), length (frames)
{
    for (std::size_t c = 0; c < pointers.size(); ++c)
        pointers[c] = storage.data() + c * (std::size_t) frames;
}

int VinylVoice::longestRead()                           { return (int) (fastestRate * quantum) + sinc::longest + 4; }
void VinylVoice::prepare()                              { sinc::prepare(); }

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
    const int bank = sinc::bankFor (std::max (std::abs (path.rateAt (0)), std::abs (path.rateAt (1))));
    const int before = lastBank < 0 ? bank : lastBank;
    const float wantedLevel = std::min (1.0f, (float) (std::abs (path.rateAt (1)) / slowestAudible));
    const float startLevel = lastBank < 0 ? wantedLevel : level;
    level = std::clamp (wantedLevel, startLevel - levelStep, startLevel + levelStep);
    const int reach = sinc::reachOf (std::max (bank, before));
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
        sinc::read (before, positions, firstRead, work.channels(), channels, out);

    sinc::read (bank, positions, firstRead, work.channels(), channels, out, before != bank);

    if (startLevel < 1 || level < 1)
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < quantum; ++i)
                out[(std::size_t) c][i] *= startLevel + (level - startLevel) * (float) i / (float) quantum;

    return isComplete;
}
}
