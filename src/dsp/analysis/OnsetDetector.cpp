#include "OnsetDetector.h"
#include "Tempo.h"
#include "dsp/filter/Svf.h"
#include "dsp/spectral/Fft.h"
#include <bit>

namespace spritz::dsp
{
namespace
{
constexpr double framesPerSecond = RhythmAnalysis::curveRate;
constexpr int bandsPerOctave = 24;
constexpr double lowestBand = 30, highestBand = 17000;
constexpr int fluxLag = 2;                              // frames; half a window apart on the rising side

/** Triangular filters spaced evenly in pitch, as spans of FFT bins with weights. */
class FilterBank
{
public:
    FilterBank (std::size_t fftLength, double sampleRate)
    {
        std::vector<std::size_t> centers;

        // Low down, neighboring filters would share a bin. Keep one per bin there.
        for (double hz = lowestBand; hz < std::min (highestBand, sampleRate * 0.5); hz *= std::exp2 (1.0 / bandsPerOctave))
            if (const auto bin = (std::size_t) std::lround (hz * (double) fftLength / sampleRate); centers.empty() || bin > centers.back())
                centers.push_back (bin);

        for (std::size_t i = 1; i + 1 < centers.size(); ++i)
        {
            Band band { centers[i - 1] + 1, {} };

            for (auto bin = band.firstBin; bin < centers[i + 1]; ++bin)
                band.weights.push_back (bin <= centers[i] ? (float) (bin - centers[i - 1]) / (float) (centers[i] - centers[i - 1])
                                                          : (float) (centers[i + 1] - bin) / (float) (centers[i + 1] - centers[i]));

            bands.push_back (std::move (band));
        }
    }

    std::size_t size() const        { return bands.size(); }

    void apply (std::span<const float> magnitudes, float* output) const
    {
        for (auto& band : bands)
        {
            float sum = 0;

            for (std::size_t i = 0; i < band.weights.size(); ++i)
                sum += band.weights[i] * magnitudes[band.firstBin + i];

            *output++ = std::log10 (1.0f + sum);
        }
    }

private:
    struct Band
    {
        std::size_t firstBin;
        std::vector<float> weights;
    };

    std::vector<Band> bands;
};

std::vector<float> mixToMono (const SampleBuffer& buffer)
{
    std::vector<float> mono ((std::size_t) buffer.numFrames());
    const float* left = buffer.channel (0);
    const float* right = buffer.channel (1);
    const float gain = buffer.peak() > 0.0f ? 0.5f / buffer.peak() : 0.0f;

    for (std::size_t i = 0; i < mono.size(); ++i)
        mono[i] = gain * (left[i] + right[i]);

    return mono;
}

/** Onset strength for each analysis frame. Frame n is centered on n / framesPerSecond. */
std::vector<float> superFlux (const std::vector<float>& audio, double sampleRate)
{
    const auto length = std::max<std::size_t> (32, std::bit_floor ((std::size_t) (sampleRate * 0.0465)));      // 2048 at 44.1 and 48 kHz
    Fft fft ((int) length);
    const FilterBank bank (length, sampleRate);
    const auto numBands = bank.size();
    const auto numFrames = (std::size_t) std::ceil ((double) audio.size() / sampleRate * framesPerSecond);

    std::vector<float> window (length), magnitudes (length / 2 + 1), bands (numFrames * numBands), flux (numFrames);
    AlignedVector windowed (length), bins (length);

    // Scaled so that levels match the 2048-sample frames the thresholds were set with.
    for (std::size_t i = 0; i < length; ++i)
        window[i] = (float) ((0.5 - 0.5 * std::cos (twoPi * ((double) i + 0.5) / (double) length)) * 2048.0 / (double) length);

    // Silence on both sides, so that a hit on the first sample counts.
    const auto lead = length / 2;
    std::vector<float> padded (lead + audio.size() + length * 2);
    std::copy (audio.begin(), audio.end(), padded.begin() + (long) lead);

    const auto startOf = [&] (std::size_t frame) { return (std::size_t) std::lround ((double) frame * sampleRate / framesPerSecond); };

    for (std::size_t frame = 0; frame < numFrames; ++frame)
    {
        const float* source = padded.data() + startOf (frame);

        for (std::size_t i = 0; i < length; ++i)
            windowed[i] = source[i] * window[i];

        fft.forward (windowed.data(), bins.data());
        magnitudes[0] = std::abs (bins[0]);
        magnitudes[length / 2] = std::abs (bins[1]);

        for (std::size_t i = 1; i < length / 2; ++i)
            magnitudes[i] = std::sqrt (bins[2 * i] * bins[2 * i] + bins[2 * i + 1] * bins[2 * i + 1]);

        bank.apply (magnitudes, bands.data() + frame * numBands);
    }

    for (std::size_t frame = 0; frame < numFrames; ++frame)
        for (std::size_t band = 0; band < numBands; ++band)
        {
            // Comparing with the loudest neighbor keeps a gliding tone from counting as new.
            float before = 0;

            if (frame >= fluxLag)
            {
                const float* row = bands.data() + (frame - fluxLag) * numBands;
                before = std::max ({ row[band], row[band > 0 ? band - 1 : 0], row[std::min (band + 1, numBands - 1)] });
            }

            flux[frame] += std::max (0.0f, bands[frame * numBands + band] - before);
        }

    return flux;
}

std::vector<double> sumEnergy (const std::vector<float>& audio, double sampleRate)
{
    // Prefix sums, so that any stretch can be measured at once. The high-pass keeps the swings of
    // a ringing kick, which are as long as the stretches, from looking like new hits.
    std::vector<double> sums (audio.size() + 1);
    Svf filter;
    const auto highPass = Svf::Coefficients::highPass (1000.0, std::sqrt (0.5), sampleRate);

    for (std::size_t i = 0; i < audio.size(); ++i)
    {
        const double y = filter.process (audio[i], highPass);
        sums[i + 1] = sums[i] + y * y;
    }

    return sums;
}

/** Moves a rough onset to the sample where the sound begins. */
std::int64_t refine (std::int64_t rough, const std::vector<float>& audio, const std::vector<double>& energySums, double sampleRate)
{
    const auto numFrames = (std::int64_t) audio.size();
    const auto milliseconds = [&] (double t) { return (std::int64_t) std::lround (t * 0.001 * sampleRate); };
    const auto window = milliseconds (1);

    const auto energy = [&] (std::int64_t from, std::int64_t to)
    {
        from = std::clamp<std::int64_t> (from, 0, numFrames);
        to = std::clamp<std::int64_t> (to, 0, numFrames);
        return to > from ? (energySums[(std::size_t) to] - energySums[(std::size_t) from]) / (double) (to - from) : 0.0;
    };

    const auto first = std::max<std::int64_t> (0, rough - milliseconds (15));
    const auto last = std::min (numFrames - 1, rough + milliseconds (15));
    double loudest = 0;

    for (auto n = first; n <= last; ++n)
        loudest = std::max (loudest, energy (n, n + window));

    // The steepest rise, with a floor 50 dB down so that near silence can't win.
    const double floor = loudest * 1.0e-5 + 1.0e-14;
    auto steepest = first;
    double bestRise = 0;

    for (auto n = first; n <= last; ++n)
        if (const double rise = (energy (n, n + window) + floor) / (energy (n - window, n) + floor); rise > bestRise)
        {
            bestRise = rise;
            steepest = n;
        }

    // Walk back to where the level is within 6 dB of what came before the hit.
    const double background = energy (steepest - 6 * window, steepest - 2 * window) + floor;
    auto start = steepest;

    while (start > first && energy (start, start + window / 4) > background * 4.0)
        --start;

    // Cutting at a zero crossing avoids a step in the audio.
    const auto reach = milliseconds (0.5);

    for (std::int64_t distance = 0; distance <= reach; ++distance)
        for (const auto n : { start - distance, start + distance })
            if (n >= 1 && n < numFrames && (audio[(std::size_t) n - 1] <= 0.0f) != (audio[(std::size_t) n] <= 0.0f))
                return n;

    return start;
}
}

float minimumStrength (float sensitivity)
{
    // One finds the most hits for the fewest mistakes in the test loops. Clear hits reach 50.
    return std::exp2 ((50.0f - sensitivity) / 12.5f);
}

RhythmAnalysis analyzeRhythm (const SampleBuffer& buffer)
{
    RhythmAnalysis result;
    result.numFrames = buffer.numFrames();
    result.sampleRate = buffer.sampleRate();

    if (buffer.numFrames() == 0 || buffer.peak() == 0.0f)
        return result;

    const auto audio = mixToMono (buffer);
    result.curve = superFlux (audio, buffer.sampleRate());
    const auto& flux = result.curve;
    const auto energySums = sumEnergy (audio, buffer.sampleRate());
    const float faintest = minimumStrength (100);
    constexpr std::size_t neighborhood = 6, history = 30;       // 30 ms and 150 ms

    // Audio that stops in the middle of a sound looks like a hit to the frames that reach the end.
    const auto usable = flux.size() - std::min<std::size_t> (flux.size(), 5);

    for (std::size_t i = 0; i < usable; ++i)
    {
        const auto from = i - std::min (i, neighborhood), to = std::min (i + neighborhood / 2 + 1, flux.size());

        if (flux[i] < *std::max_element (flux.begin() + (long) from, flux.begin() + (long) to))
            continue;

        const auto oldest = i - std::min (i, history);
        float mean = 0;

        for (auto j = oldest; j <= i; ++j)
            mean += flux[j];

        const float strength = flux[i] - mean / (float) (i - oldest + 1);

        if (strength < faintest)
            continue;

        const auto rough = (std::int64_t) std::llround ((double) i * buffer.sampleRate() / framesPerSecond);
        const auto frame = refine (rough, audio, energySums, buffer.sampleRate());

        if (! result.onsets.empty() && frame <= result.onsets.back().frame)
            result.onsets.back().strength = std::max (result.onsets.back().strength, strength);
        else
            result.onsets.push_back ({ frame, strength });
    }

    result.beatsPerMinute = estimateTempo (flux, framesPerSecond, (double) buffer.numFrames() / buffer.sampleRate());
    return result;
}
}
