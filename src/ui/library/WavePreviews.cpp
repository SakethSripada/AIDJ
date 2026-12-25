#include "WavePreviews.h"
#include "ui/wave/Overview.h"

namespace spritz::ui
{
juce::Image WavePreviews::find (juce::Graphics& g, TrackId id, int width, int height, juce::Colour behind)
{
    if (const auto known = pictures.find (id); known != pictures.end())
    {
        auto& p = known->second;
        if (p.image.getWidth() == width && p.image.getHeight() == height && p.behind == behind.getARGB())
        {
            p.lastUse = ++uses;
            return p.image;
        }
    }

    const auto wave = source.waveform (id);
    if (wave == nullptr) return {};
    if (--left < 0)
    {
        isMissingSome = true;
        return {};
    }

    if (pictures.size() >= capacity)
        pictures.erase (std::min_element (pictures.begin(), pictures.end(), [] (auto& a, auto& b) { return a.second.lastUse < b.second.lastUse; }));

    auto image = drawWholeTrack (g, *wave, width, height, 1.0f, behind);
    pictures[id] = { image, behind.getARGB(), ++uses };
    return image;
}
}
