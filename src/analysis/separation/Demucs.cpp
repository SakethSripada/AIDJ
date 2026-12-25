#include "analysis/models/Network.h"
#include "analysis/separation/FrameTransform.h"
#include "analysis/separation/Separator.h"
#include <algorithm>

namespace spritz::analysis
{
namespace
{
using Bin = std::complex<float>;

/** The network hears 7.8 s at a time, as sound and as a spectrum without its highest bin. It answers with
    sound and with spectra as well, and the sum of the two is the result. */
constexpr std::size_t length = 343980, numFrames = 336, numHeard = FrameTransform::numBins - 1;
constexpr std::int64_t before = 1536;               // samples of frame 0 before the sound
constexpr std::size_t step = length / 4 * 3;
constexpr float spectrumScale = 1.0f / 64;          // the network was trained with orthonormal transforms

class Demucs : public Separator
{
public:
    explicit Demucs (Network loaded) : network (std::move (loaded)) {}

    Status separate (const Audio& sound, Stems& stems, const Progress& progress) override
    {
        const auto total = sound.frames();
        std::vector<float> weights (total);

        for (std::size_t start = 0;; start += step)
        {
            if (progress && ! progress ((double) start / (double) total)) return stopped;

            gather (sound, start);
            auto result = network.run ({ { "mix", { 1, 2, (std::int64_t) length }, waves },
                                         { "spectrum", { 1, 4, (std::int64_t) numHeard, (std::int64_t) numFrames }, spectrum } },
                                       { "waves", "spectra" });
            if (! result) return result.error();
            addPiece ((*result)[0].values, (*result)[1].values, start, stems);

            const auto end = std::min (total, start + length);
            for (auto n = start; n < end; ++n) weights[n] += weightAt (n - start);
            if (end == total) break;
        }

        for (auto& stem : stems)
            for (auto& channel : stem.channels)
                for (std::size_t n = 0; n < total; ++n) channel[n] /= weights[n];

        if (progress && ! progress (1)) return stopped;
        return Ok {};
    }

private:
    /** Pieces count most in their middle, where the network has heard what comes before and after. */
    static float weightAt (std::size_t n)           { return (float) std::min (n + 1, length - n) / (float) (length / 2); }

    void gather (const Audio& sound, std::size_t start)
    {
        std::array<float, FrameTransform::length> samples;
        std::array<Bin, FrameTransform::numBins> bins;
        const auto available = std::min (length, sound.frames() - start);

        for (std::size_t c = 0; c < 2; ++c)
        {
            float* const wave = waves.data() + c * length;
            std::copy_n (sound.channels[c].begin() + (std::ptrdiff_t) start, available, wave);
            std::fill (wave + available, wave + length, 0.0f);

            for (std::size_t f = 0; f < numFrames; ++f)
            {
                for (std::size_t i = 0; i < samples.size(); ++i)
                {
                    // Both ends are mirrored.
                    auto n = std::abs ((std::int64_t) (f * FrameTransform::hop + i) - before);
                    if (n >= (std::int64_t) length) n = 2 * (std::int64_t) (length - 1) - n;
                    samples[i] = wave[n];
                }

                transform.forward (samples.data(), bins.data());

                for (std::size_t bin = 0; bin < numHeard; ++bin)
                {
                    spectrum[(2 * c * numHeard + bin) * numFrames + f] = bins[bin].real() * spectrumScale;
                    spectrum[((2 * c + 1) * numHeard + bin) * numFrames + f] = bins[bin].imag() * spectrumScale;
                }
            }
        }
    }

    void addPiece (const std::vector<float>& ownWaves, const std::vector<float>& spectra, std::size_t start, Stems& stems)
    {
        std::array<Bin, FrameTransform::numBins> bins {};
        std::vector<float> samples (length + FrameTransform::length + (std::size_t) before);

        // The network's order of stems is ours.
        for (std::size_t s = 0; s < numStems; ++s)
        {
            for (std::size_t c = 0; c < 2; ++c)
            {
                std::ranges::fill (samples, 0.0f);

                for (std::size_t f = 0; f < numFrames; ++f)
                {
                    for (std::size_t bin = 0; bin < numHeard; ++bin)
                    {
                        const auto at = ((s * 4 + 2 * c) * numHeard + bin) * numFrames + f;
                        bins[bin] = Bin (spectra[at], spectra[at + numHeard * numFrames]) / spectrumScale;
                    }

                    transform.addInverse (bins.data(), samples.data() + f * FrameTransform::hop);
                }

                auto& out = stems[s].channels[c];
                const float* const wave = ownWaves.data() + (s * 2 + c) * length;
                const auto count = std::min (length, out.size() - start);
                for (std::size_t n = 0; n < count; ++n) out[start + n] += weightAt (n) * (wave[n] + samples[n + (std::size_t) before]);
            }
        }
    }

    Network network;
    FrameTransform transform;
    std::vector<float> waves = std::vector<float> (2 * length), spectrum = std::vector<float> (4 * numHeard * numFrames);
};
}

Result<std::unique_ptr<Separator>> makeDemucs (const std::string& file)
{
    auto network = Network::load (file);
    if (! network) return network.error();
    return std::unique_ptr<Separator> (std::make_unique<Demucs> (std::move (*network)));
}
}
