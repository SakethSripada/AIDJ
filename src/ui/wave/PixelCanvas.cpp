#include "PixelCanvas.h"
#include <cstring>

namespace spritz::ui
{
void WaveColors::fill (int first, int count, const Set& c)
{
    const int from = juce::jmax (0, first), to = juce::jmin ((int) low.size(), first + count);
    if (to <= from) return;
    std::fill (low.begin() + from, low.begin() + to, c.low);
    std::fill (mid.begin() + from, mid.begin() + to, c.mid);
    std::fill (high.begin() + from, high.begin() + to, c.high);
}

void PixelCanvas::fill (juce::Rectangle<int> area, juce::Colour c)
{
    area = area.getIntersection (bounds);
    const auto value = packed (c);
    for (int y = area.getY(); y < area.getBottom(); ++y) std::fill_n (row (y) + area.getX(), area.getWidth(), value);
}

void PixelCanvas::tint (juce::Rectangle<int> area, juce::Colour c, float amount)
{
    area = area.getIntersection (bounds);
    const auto value = packed (c);
    const auto part = (juce::uint32) juce::roundToInt (amount * 256.0f), rest = 256u - part;

    // Two channels at a time, which leaves eight bits of room above each.
    const auto evenPart = (value & 0x00ff00ffu) * part, oddPart = ((value >> 8) & 0x00ff00ffu) * part;

    for (int y = area.getY(); y < area.getBottom(); ++y)
    {
        auto* p = row (y);
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const auto even = (p[x] & 0x00ff00ffu) * rest + evenPart, odd = ((p[x] >> 8) & 0x00ff00ffu) * rest + oddPart;
            p[x] = ((even >> 8) & 0x00ff00ffu) | (odd & 0xff00ff00u);
        }
    }
}

void PixelCanvas::waveRow (int y, int left, int right, float distance, const BandColumns& columns, const WaveColors& colors, const juce::uint32* behind) const
{
    auto* to = row (y);
    const float *low = columns.low.data(), *mid = columns.mid.data(), *high = columns.high.data();
    const juce::uint32 *lows = colors.low.data(), *mids = colors.mid.data(), *highs = colors.high.data();

    // All three are chosen for every pixel, without a branch, so that the compiler can do eight at once.
    for (int x = left; x < right; ++x)
    {
        auto c = low[x] > distance ? lows[x] : behind[x];
        c = mid[x] > distance ? mids[x] : c;
        to[x] = high[x] > distance ? highs[x] : c;
    }
}

void PixelCanvas::wave (juce::Rectangle<int> area, const BandColumns& columns, const WaveColors& colors, const std::vector<juce::uint32>& behind)
{
    area = area.getIntersection (bounds);
    const int half = area.getHeight() / 2;
    const auto bytes = (std::size_t) area.getWidth() * sizeof (juce::uint32);

    // Both halves are alike, so the lower one is copied. A middle row is left over if the height is odd.
    for (int i = 0; i < area.getHeight() - half; ++i)
    {
        const int above = area.getY() + half - 1 - i, below = area.getY() + half + i;
        waveRow (below, area.getX(), area.getRight(), ((float) i + 0.5f) / (float) juce::jmax (1, half), columns, colors, behind.data());
        if (i < half) std::memcpy (row (above) + area.getX(), row (below) + area.getX(), bytes);
    }
}

void PixelCanvas::halfWave (juce::Rectangle<int> area, const BandColumns& columns, const WaveColors& colors, juce::uint32 behind)
{
    area = area.getIntersection (bounds);
    const std::vector<juce::uint32> back (columns.low.size(), behind);
    for (int i = 0; i < area.getHeight(); ++i)
        waveRow (area.getBottom() - 1 - i, area.getX(), area.getRight(), ((float) i + 0.5f) / (float) area.getHeight(), columns, colors, back.data());
}
}
