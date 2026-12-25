#include "BeatModel.h"
#include "analysis/models/ModelFiles.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
Result<BeatModel> BeatModel::load (const std::string& folder)
{
    // One thread, as several tracks are analyzed side by side.
    auto network = Network::load (pathOf (folder, fileName), { .threads = 1 });
    if (! network) return network.error();
    return BeatModel (std::move (*network));
}

Result<BeatOdds> BeatModel::listen (const MelSpectrogram& mel, const std::function<bool (double)>& keepGoing)
{
    // Attention takes time with the square of the length. Pieces of 15 s give the same beats as the 30 s
    // it was trained with, in little more than half the time. At the seams it can't hear what comes next,
    // so the pieces overlap by a few frames on both sides.
    constexpr std::ptrdiff_t piece = 750, border = 6, bands = MelSpectrogram::numBands;
    const auto frames = (std::ptrdiff_t) mel.frames();
    BeatOdds odds;
    odds.beat.resize (mel.frames());
    odds.downbeat.resize (mel.frames());
    std::vector<float> input ((std::size_t) (piece * bands));

    for (std::ptrdiff_t done = 0; done < frames;)
    {
        // The last piece reaches back so that it is as long as the others.
        const auto start = std::min (done, std::max<std::ptrdiff_t> (0, frames + border - (piece - border))) - border;
        std::fill (input.begin(), input.end(), 0.0f);
        const auto from = std::max<std::ptrdiff_t> (start, 0), to = std::min (start + piece, frames);
        std::copy (mel.values.begin() + from * bands, mel.values.begin() + to * bands, input.begin() + (from - start) * bands);

        const auto length = std::min (piece, frames + 2 * border);
        const auto result = network.run ({ { "mel", { 1, length, bands }, std::span (input).first ((std::size_t) (length * bands)) } }, { "beat", "downbeat" });
        if (! result) return result.error();

        const auto end = std::min (start + length - border, frames);
        if ((*result)[0].values.size() < (std::size_t) length || (*result)[1].values.size() < (std::size_t) length)
            return Error { "The beat model gave less than it was asked for. The file is probably damaged." };

        for (; done < end; ++done)
        {
            odds.beat[(std::size_t) done] = (*result)[0].values[(std::size_t) (done - start)];
            odds.downbeat[(std::size_t) done] = (*result)[1].values[(std::size_t) (done - start)];
        }

        if (keepGoing && ! keepGoing ((double) done / (double) frames)) return Error { "The analysis was stopped." };
    }

    return odds;
}

std::vector<HeardBeat> peaksOf (std::span<const float> odds, float threshold)
{
    constexpr std::size_t reach = 3;
    std::vector<HeardBeat> peaks;

    for (std::size_t i = 1; i + 1 < odds.size(); ++i)
    {
        const auto from = odds.begin() + (std::ptrdiff_t) (i - std::min (i, reach)), to = odds.begin() + (std::ptrdiff_t) std::min (i + reach + 1, odds.size());
        if (odds[i] <= threshold || odds[i] < *std::max_element (from, to)) continue;
        if (! peaks.empty() && (double) i / MelSpectrogram::framesPerSecond - peaks.back().seconds < 0.03) continue;

        const double a = odds[i - 1], b = odds[i], c = odds[i + 1], bend = a - 2 * b + c;
        const double between = bend < -1.0e-6 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0;
        peaks.push_back ({ 0, ((double) i + between) / MelSpectrogram::framesPerSecond, 1.0 / (1.0 + std::exp (-b)) });
    }

    return peaks;
}
}
