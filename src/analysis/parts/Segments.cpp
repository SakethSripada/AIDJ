#include "analysis/parts/Segments.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace spritz::analysis
{
namespace
{
constexpr int numDimensions = SoundFrames::numBands + 3;
using Point = std::array<double, numDimensions>;

/** What a listener would compare between bars. One unit is a clear difference. */
std::vector<Point> pointsOf (const std::vector<BarFeatures>& bars, const std::vector<float>& vocals)
{
    float loudest = -100, lowest = -100, kick = 0.1f;

    for (const auto& bar : bars)
    {
        loudest = std::max (loudest, *std::ranges::max_element (bar.spectrum));
        lowest = std::max (lowest, bar.low);
        kick = std::max (kick, bar.kick);
    }

    std::vector<Point> points;

    for (std::size_t i = 0; i < bars.size(); ++i)
    {
        auto& point = points.emplace_back();
        const auto& bar = bars[i];
        // Whatever is 50 dB below the loudest is not heard, so it can't be a difference either.
        for (std::size_t band = 0; band < SoundFrames::numBands; ++band) point[band] = std::max (bar.spectrum[band], loudest - 50) / 10;
        const float presence = std::clamp (1 + (bar.low - lowest) / 15, 0.0f, 1.0f);
        point[SoundFrames::numBands] = 2.5 * presence;
        point[SoundFrames::numBands + 1] = 1.5 * presence * bar.kick / kick;
        point[SoundFrames::numBands + 2] = i < vocals.size() ? 1.0 * vocals[i] : 0;
    }

    return points;
}

/** A single bar that differs from both of its neighbors is a fill or a rest, not a new part. */
void hideFills (std::vector<Point>& points)
{
    const auto original = points;
    for (std::size_t i = 1; i + 1 < points.size(); ++i)
        for (std::size_t d = 0; d < numDimensions; ++d)
        {
            const double a = original[i - 1][d], b = original[i][d], c = original[i + 1][d];
            points[i][d] = std::max (std::min (a, b), std::min (std::max (a, b), c));
        }
}

/** Divides each dimension by how much it usually changes from bar to bar. What always moves, such as the
    pitch of a bass line, then says little about where a part begins. */
void weigh (std::vector<Point>& points)
{
    constexpr double smallest = 0.1;            // 1 dB

    for (std::size_t d = 0; d < numDimensions; ++d)
    {
        std::vector<double> changes;
        for (std::size_t i = 1; i < points.size(); ++i) changes.push_back (std::abs (points[i][d] - points[i - 1][d]));
        if (changes.empty()) return;
        const auto middle = changes.begin() + (std::ptrdiff_t) (changes.size() / 2);
        std::nth_element (changes.begin(), middle, changes.end());

        const double usual = std::hypot (*middle, smallest);
        for (auto& point : points) point[d] /= usual;
    }
}

/** Sums that give the scatter of any stretch at once. */
class Scatter
{
public:
    explicit Scatter (const std::vector<Point>& points) : sums (points.size() + 1), squares (points.size() + 1)
    {
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            squares[i + 1] = squares[i];

            for (std::size_t d = 0; d < numDimensions; ++d)
            {
                sums[i + 1][d] = sums[i][d] + points[i][d];
                squares[i + 1] += points[i][d] * points[i][d];
            }
        }
    }

    /** The squared distances of the bars from their mean. */
    double of (int from, int to) const
    {
        double mean = 0;
        for (std::size_t d = 0; d < numDimensions; ++d)
        {
            const double sum = sums[(std::size_t) to][d] - sums[(std::size_t) from][d];
            mean += sum * sum;
        }
        return std::max (0.0, squares[(std::size_t) to] - squares[(std::size_t) from] - mean / (to - from));
    }

private:
    std::vector<Point> sums;
    std::vector<double> squares;
};

double priceOf (int length, bool isFirst, bool isLast)
{
    if (length % 8 == 0) return 5;
    if (length % 4 == 0) return isFirst || isLast ? 8 : 12;
    // A song may start with a pickup, and end anywhere.
    if (isFirst || isLast) return length < 3 ? 40 : 16;
    return length % 2 == 0 ? 24 : 40;
}

/** How many other cuts are whole phrases away. */
int agreement (const std::vector<int>& cuts, int cut)
{
    int votes = 0;
    for (const int other : cuts)
        if (other != cut) votes += (other - cut) % 8 == 0 ? 2 : (other - cut) % 4 == 0 ? 1 : 0;
    return votes;
}

/** Moves a border by a bar or two if nearly all others say that the phrase starts there. Fills hide the exact
    bar: the drums may stop a bar before the drop, or a crash cover the bar after it. */
void alignCuts (std::vector<int>& cuts)
{
    const auto original = cuts;

    for (std::size_t i = 1; i + 1 < original.size(); ++i)
    {
        int best = original[i], most = std::max (3 * agreement (original, best), 5);

        for (const int shift : { -1, 1, -2, 2 })
            if (const int votes = agreement (original, original[i] + shift); votes > most)
            {
                best = original[i] + shift;
                most = votes;
            }

        cuts[i] = best;
    }

    std::ranges::sort (cuts);
    cuts.erase (std::unique (cuts.begin(), cuts.end()), cuts.end());
}

/** One to three bars inside of a track are a fill, a crash or a rest at the border of two parts. Of their
    two ends the one stays that fits the other borders. */
void dropSlivers (std::vector<int>& cuts)
{
    for (std::size_t i = 1; i + 2 < cuts.size();)
    {
        if (cuts[i + 1] - cuts[i] >= 4)
        {
            ++i;
            continue;
        }

        const bool keepsFirst = agreement (cuts, cuts[i]) >= agreement (cuts, cuts[i + 1]);
        cuts.erase (cuts.begin() + (std::ptrdiff_t) (keepsFirst ? i + 1 : i));
        i = std::max<std::size_t> (i - 1, 1);
    }
}
}

std::vector<int> findSegments (const std::vector<BarFeatures>& bars, const std::vector<float>& vocals)
{
    const int count = (int) bars.size();
    if (count == 0) return { 0 };

    constexpr int longest = 64;
    constexpr double numChanging = 8;           // dimensions that say something new; the others follow them
    auto points = pointsOf (bars, vocals);
    hideFills (points);
    weigh (points);
    const Scatter scatter (points);

    // best[n] is the lowest price of cutting the first n bars, and cameFrom[n] where its last stretch starts.
    std::vector<double> best ((std::size_t) count + 1, std::numeric_limits<double>::infinity());
    std::vector<int> cameFrom ((std::size_t) count + 1);
    best[0] = 0;

    for (int end = 1; end <= count; ++end)
        for (int start = std::max (0, end - longest); start < end; ++start)
        {
            const double price = best[(std::size_t) start] + scatter.of (start, end) / numChanging + priceOf (end - start, start == 0, end == count);
            if (price < best[(std::size_t) end])
            {
                best[(std::size_t) end] = price;
                cameFrom[(std::size_t) end] = start;
            }
        }

    std::vector<int> cuts { count };
    while (cuts.back() > 0) cuts.push_back (cameFrom[(std::size_t) cuts.back()]);
    std::ranges::reverse (cuts);
    alignCuts (cuts);
    dropSlivers (cuts);
    return cuts;
}

std::vector<int> phrasesIn (const std::vector<int>& segments)
{
    std::vector<int> phrases;

    for (std::size_t i = 0; i + 1 < segments.size(); ++i)
        for (int bar = segments[i]; bar < segments[i + 1]; bar += 8)
            // A rest of less than half a phrase belongs to the one before it.
            if (bar == segments[i] || segments[i + 1] - bar >= 4) phrases.push_back (bar);

    return phrases;
}
}
