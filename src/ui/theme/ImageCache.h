#pragma once

#include "ui/theme/PixelGrid.h"
#include <array>
#include <unordered_map>

namespace spritz::ui
{
/** Small pictures of things that are drawn many times, such as knobs and marks, because copying
    a picture is several times faster than filling a rounded shape. Each is drawn once for each
    look and pixel density. The cache is bounded: the pictures that were not used for longest go
    first. For the message thread only. */
class ImageCache final : private juce::DeletedAtShutdown
{
public:
    enum class Kind { corners, masks, caps, raised, sunk, dot, knob, faderCap, platter, mark };
    using Look = std::array<juce::uint32, 5>;       // colors and states, whatever tells two apart
    using Parts = std::array<juce::Image, 4>;       // most kinds use the first only

    static constexpr int capacity = 256;

    struct Key
    {
        Kind kind;
        int width, height;      // in pixels of the screen
        float scale;
        Look look;
        bool operator== (const Key&) const = default;
    };

    static ImageCache& get();
    ~ImageCache() override                  { instance = nullptr; }

    /** The pictures of a key. `make` returns them and is called only if they are not known. */
    template <class Make>
    const Parts& find (const Key& key, Make&& make)
    {
        if (auto* known = lookUp (key)) return *known;
        return keep (key, make());
    }

    int size() const                        { return (int) entries.size(); }
    void clear()                            { entries.clear(); }        // when the theme changes

    /** An empty picture of the type that these graphics can copy without a conversion. */
    static juce::Image blank (juce::Graphics&, int width, int height);

private:
    struct Hash { std::size_t operator() (const Key&) const; };
    struct Entry { Parts parts; juce::uint64 lastUse = 0; };

    static inline ImageCache* instance = nullptr;
    std::unordered_map<Key, Entry, Hash> entries;
    juce::uint64 uses = 0;

    const Parts* lookUp (const Key&);
    const Parts& keep (const Key&, Parts);
};

/** Copies a picture to a place that already lies on whole pixels, without resampling. */
void copyImage (juce::Graphics&, const PixelGrid&, const juce::Image&, juce::Point<float> corner);

/** Draws something through the cache. `draw (Graphics&, Rectangle<float>)` paints it into an
    area at the origin with the size of `area`, and must depend on nothing but the look. */
template <class Draw>
void drawCached (juce::Graphics& g, const PixelGrid& grid, ImageCache::Kind kind, juce::Rectangle<float> area, const ImageCache::Look& look, Draw&& draw)
{
    const auto place = grid.snapped (area);
    const int width = grid.count (place.getWidth()), height = grid.count (place.getHeight());
    if (width <= 0 || height <= 0) return;

    const auto& parts = ImageCache::get().find ({ kind, width, height, grid.scale(), look }, [&]
    {
        auto image = ImageCache::blank (g, width, height);
        juce::Graphics inner (image);
        inner.addTransform (juce::AffineTransform::scale (grid.scale()));
        draw (inner, place.withZeroOrigin());
        return ImageCache::Parts { std::move (image) };
    });

    copyImage (g, grid, parts[0], place.getPosition());
}
}
