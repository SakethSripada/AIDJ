#include "PitchDetector.h"
#include "dsp/core/Math.h"
#include "dsp/pitch/SelfSimilarity.h"

namespace spritz::dsp
{
namespace
{
constexpr double lowestHz = 25, highestHz = 2500;
constexpr float clearEnough = 0.8f;

struct Frame
{
    double period = 0;                                  // samples
    float clarity = 0;
    double weight = 0;                                  // RMS level
};

/** The period of a stretch of audio, measured as exactly as its length allows. */
Frame findPeriod (SelfSimilarity& similarity, const float* audio, std::size_t shortestLag, std::size_t longestLag)
{
    if (! similarity.measure (audio))
        return {};

    longestLag = std::min (longestLag, similarity.size() - 2);
    std::vector<std::size_t> peaks;
    similarity.forEachPeak (shortestLag, longestLag, [&] (std::size_t lag) { peaks.push_back (lag); });

    if (peaks.empty())
        return {};

    double highest = 0;

    for (auto p : peaks)
        highest = std::max (highest, similarity.summit (p).height);

    // The first peak that is nearly as high as the highest. Later ones are multiples of the period.
    const auto chosen = *std::find_if (peaks.begin(), peaks.end(), [&] (std::size_t p) { return similarity.summit (p).height >= 0.9 * highest; });
    double period = similarity.summit (chosen).lag;

    // Several periods together pin the length down far more precisely than one.
    for (double multiple = 2; period * multiple < (double) similarity.size() - 3.0; multiple *= 2)
    {
        auto near = (std::size_t) std::lround (period * multiple);

        while (near + 2 < similarity.size() && similarity[near + 1] > similarity[near])  ++near;
        while (near > 2 && similarity[near - 1] > similarity[near])                      --near;

        if (similarity[near] < 0.8 * similarity[chosen] || std::abs ((double) near - period * multiple) > 0.25 * period)
            break;

        period = similarity.summit (near).lag / multiple;
    }

    return { period, (float) std::min (1.0, similarity.summit (chosen).height), similarity.level() };
}
}

std::optional<PitchEstimate> detectRootPitch (const SampleBuffer& buffer)
{
    // Half the usual rate still gives the highest pitches eight samples per period.
    int octave = 0;

    while (octave + 1 < SampleBuffer::numOctaves && buffer.sampleRate() / (1 << (octave + 1)) > 20000.0)
        ++octave;

    const double rate = buffer.sampleRate() / (1 << octave);
    const auto numFrames = (std::size_t) std::min ((double) buffer.numFrames (octave), rate * 6.0);
    const auto window = std::min (numFrames, (std::size_t) (rate * 0.18));
    const auto shortestLag = (std::size_t) (rate / highestHz);

    if (window < shortestLag * 8)
        return std::nullopt;

    SelfSimilarity similarity (window, window / 2 + 2);
    std::vector<Frame> frames;
    std::vector<float> mono (window);
    const float* left = buffer.channel (0, octave);
    const float* right = buffer.channel (1, octave);

    for (std::size_t start = 0; start + window <= numFrames; start += window / 2)
    {
        for (std::size_t i = 0; i < window; ++i)
            mono[i] = 0.5f * (left[start + i] + right[start + i]);

        if (const auto frame = findPeriod (similarity, mono.data(), shortestLag, (std::size_t) (rate / lowestHz) + 2); frame.clarity >= clearEnough)
            frames.push_back (frame);
    }

    if (frames.empty())
        return std::nullopt;

    // The median by level ignores both the drop at the start of an 808 and a noisy tail.
    std::sort (frames.begin(), frames.end(), [] (const Frame& a, const Frame& b) { return a.period < b.period; });
    double total = 0, reached = 0;

    for (auto& f : frames)
        total += f.weight;

    const auto median = std::find_if (frames.begin(), frames.end(), [&] (const Frame& f) { return (reached += f.weight) >= total * 0.5; });
    const double center = median != frames.end() ? median->period : frames.back().period;

    double sum = 0, weights = 0, clarity = 0;

    for (auto& f : frames)
        if (std::abs (std::log2 (f.period / center)) < 0.25 / 12.0)
        {
            const double weight = f.weight * f.clarity;
            sum += weight * std::log2 (f.period);
            clarity += weight * f.clarity;
            weights += weight;
        }

    PitchEstimate estimate;
    estimate.hz = rate / std::exp2 (sum / weights);
    estimate.semitones = 69.0 + 12.0 * std::log2 (estimate.hz / 440.0);
    estimate.clarity = (float) (clarity / weights);
    return estimate;
}
}
