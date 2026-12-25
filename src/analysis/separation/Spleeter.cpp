#include "analysis/models/ModelFiles.h"
#include "analysis/models/Network.h"
#include "analysis/separation/FrameTransform.h"
#include "analysis/separation/Separator.h"
#include <algorithm>
#include <numeric>
#include <optional>

namespace spritz::analysis
{
namespace
{
using Bin = std::complex<float>;
constexpr std::size_t numFrames = 512, numHeard = 1024, numBins = FrameTransform::numBins;     // of each run of the networks
constexpr std::size_t shared = 128, step = numFrames - shared;                                  // neighbors fade over the shared frames

/** For each frame and bin of one channel, how much of the sound belongs to a stem. */
using Mask = std::vector<float>;

struct Chunk
{
    std::array<std::vector<Bin>, 2> spectra;
    std::array<std::array<Mask, 2>, numStems> masks;

    Chunk()
    {
        for (auto& spectrum : spectra) spectrum.resize (numFrames * numBins);
        for (auto& stem : masks)
            for (auto& mask : stem) mask.resize (numFrames * numBins);
    }
};

/** Frames start before the sound does, so that its first samples are heard as often as all others. */
std::int64_t startOf (std::size_t frame)            { return ((std::int64_t) frame - FrameTransform::framesPerSample + 1) * FrameTransform::hop; }
std::size_t framesFor (std::size_t samples)         { return (samples + FrameTransform::hop - 1) / FrameTransform::hop + FrameTransform::framesPerSample - 1; }

/** The networks hear nothing above 11 kHz. There each stem gets the share it has from 7.5 to 10.8 kHz. */
void extendUpwards (float* mask)
{
    constexpr std::size_t from = 700, to = 1000;
    float sum = 0;
    for (auto bin = from; bin < to; ++bin) sum += mask[bin];
    std::fill (mask + numHeard, mask + numBins, sum / (float) (to - from));
}

class Spleeter : public Separator
{
public:
    explicit Spleeter (std::array<std::optional<Network>, numStems> loaded) : networks (std::move (loaded)) {}

    Status separate (const Audio& sound, Stems& stems, const Progress& progress) override
    {
        const auto total = framesFor (sound.frames());
        Chunk chunk, previous;

        for (std::size_t first = 0;; first += step)
        {
            analyze (sound, first, chunk);

            for (std::size_t s = 0; s < numStems; ++s)
            {
                const auto done = ((double) first + (double) (step * s) / numStems) / (double) total;
                if (progress && ! progress (std::min (done, 1.0))) return stopped;
                if (const auto status = estimate (s); ! status) return status.error();
            }

            makeMasks (chunk);
            if (first > 0) fadeFrom (previous, chunk);

            const bool isLast = first + numFrames >= total;
            add (chunk, first, isLast ? total - first : step, stems);
            std::swap (chunk, previous);
            if (isLast) break;
        }

        if (progress && ! progress (1)) return stopped;
        return Ok {};
    }

private:
    void analyze (const Audio& sound, std::size_t first, Chunk& chunk)
    {
        for (std::size_t c = 0; c < 2; ++c)
        {
            for (std::size_t f = 0; f < numFrames; ++f)
            {
                auto* const bins = chunk.spectra[c].data() + f * numBins;
                transform.forward (sound.channels[c], startOf (first + f), bins);
                for (std::size_t bin = 0; bin < numHeard; ++bin) magnitudes[(c * numFrames + f) * numHeard + bin] = std::abs (bins[bin]);
            }
        }
    }

    Status estimate (std::size_t stem)
    {
        auto result = networks[stem]->run ({ { "mix", { 1, 2, (std::int64_t) numFrames, (std::int64_t) numHeard }, magnitudes } }, { "stem" });
        if (! result) return result.error();
        estimates[stem] = std::move (result->front().values);
        return Ok {};
    }

    /** Each stem gets the share that its energy has in the sum of all estimates. */
    void makeMasks (Chunk& chunk)
    {
        constexpr float tiny = 1.0e-10f;

        for (std::size_t c = 0; c < 2; ++c)
        {
            for (std::size_t f = 0; f < numFrames; ++f)
            {
                const auto from = (c * numFrames + f) * numHeard;

                for (std::size_t bin = 0; bin < numHeard; ++bin)
                {
                    std::array<float, numStems> energies;
                    float sum = tiny;
                    for (std::size_t s = 0; s < numStems; ++s) sum += energies[s] = estimates[s][from + bin] * estimates[s][from + bin];
                    for (std::size_t s = 0; s < numStems; ++s) chunk.masks[s][c][f * numBins + bin] = (energies[s] + tiny / numStems) / sum;
                }

                for (auto& stem : chunk.masks) extendUpwards (stem[c].data() + f * numBins);
            }
        }
    }

    static void fadeFrom (const Chunk& previous, Chunk& chunk)
    {
        for (std::size_t s = 0; s < numStems; ++s)
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t f = 0; f < shared; ++f)
                {
                    const float share = ((float) f + 0.5f) / (float) shared;
                    const float* const old = previous.masks[s][c].data() + (step + f) * numBins;
                    float* const now = chunk.masks[s][c].data() + f * numBins;
                    for (std::size_t bin = 0; bin < numBins; ++bin) now[bin] = old[bin] + share * (now[bin] - old[bin]);
                }
    }

    void add (const Chunk& chunk, std::size_t first, std::size_t count, Stems& stems)
    {
        std::array<Bin, numBins> bins;

        for (std::size_t s = 0; s < numStems; ++s)
        {
            // The melody is what is left in the end.
            if (s == (std::size_t) Stem::melody) continue;

            for (std::size_t c = 0; c < 2; ++c)
            {
                auto& out = stems[s].channels[c];
                for (std::size_t f = 0; f < count; ++f)
                {
                    for (std::size_t bin = 0; bin < numBins; ++bin)
                        bins[bin] = chunk.spectra[c][f * numBins + bin] * chunk.masks[s][c][f * numBins + bin];

                    transform.addInverse (bins.data(), out, startOf (first + f));
                }
            }
        }
    }

    std::array<std::optional<Network>, numStems> networks;
    FrameTransform transform;
    std::vector<float> magnitudes = std::vector<float> (2 * numFrames * numHeard);
    std::array<std::vector<float>, numStems> estimates;
};
}

Result<VocalLevels> findVocals (const Audio& sound, const std::string& folder, const Progress& progress)
{
    auto network = Network::load (pathOf (folder, "spleeter-vocals.onnx"), { .threads = 1 });
    if (! network) return network.error();

    FrameTransform transform;
    std::vector<float> magnitudes (2 * numFrames * numHeard);
    std::array<Bin, numBins> bins;
    VocalLevels levels;
    const auto total = framesFor (sound.frames());
    levels.vocals.resize (total);
    levels.everything.resize (total);

    for (std::size_t first = 0; first < total; first += numFrames)
    {
        if (progress && ! progress ((double) first / (double) total)) return Separator::stopped;

        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t f = 0; f < numFrames; ++f)
            {
                transform.forward (sound.channels[c], startOf (first + f), bins.data());
                for (std::size_t bin = 0; bin < numHeard; ++bin) magnitudes[(c * numFrames + f) * numHeard + bin] = std::abs (bins[bin]);
            }

        const auto found = network->run ({ { "mix", { 1, 2, (std::int64_t) numFrames, (std::int64_t) numHeard }, magnitudes } }, { "stem" });
        if (! found) return found.error();
        const auto energyOf = [] (const float* row) { return std::inner_product (row, row + numHeard, row, 0.0f); };

        for (std::size_t f = 0; f < std::min (numFrames, total - first); ++f)
            for (std::size_t c = 0; c < 2; ++c)
            {
                const auto row = (c * numFrames + f) * numHeard;
                levels.vocals[first + f] += energyOf (found->front().values.data() + row);
                levels.everything[first + f] += energyOf (magnitudes.data() + row);
            }
    }

    return levels;
}

Result<std::unique_ptr<Separator>> makeSpleeter (const std::string& folder)
{
    std::array<std::optional<Network>, numStems> networks;

    for (std::size_t s = 0; s < numStems; ++s)
    {
        auto network = Network::load (pathOf (folder, "spleeter-" + std::string (stemNames[s]) + ".onnx"));
        if (! network) return network.error();
        networks[s] = std::move (*network);
    }

    return std::unique_ptr<Separator> (std::make_unique<Spleeter> (std::move (networks)));
}
}
