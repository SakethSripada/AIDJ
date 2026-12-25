#include "ImageCache.h"

namespace spritz::ui
{
ImageCache& ImageCache::get()
{
    if (instance == nullptr) instance = new ImageCache();
    return *instance;
}

std::size_t ImageCache::Hash::operator() (const Key& k) const
{
    auto hash = (std::size_t) k.kind;
    const auto add = [&] (std::size_t v) { hash = (hash ^ v) * 0x100000001b3ull; hash ^= hash >> 29; };
    add ((std::size_t) k.width * 65536 + (std::size_t) k.height);
    add (std::hash<float>() (k.scale));
    for (const auto v : k.look) add (v);
    return hash;
}

const ImageCache::Parts* ImageCache::lookUp (const Key& key)
{
    const auto known = entries.find (key);
    if (known == entries.end()) return nullptr;
    known->second.lastUse = ++uses;
    return &known->second.parts;
}

const ImageCache::Parts& ImageCache::keep (const Key& key, Parts parts)
{
    if ((int) entries.size() >= capacity)
        entries.erase (std::min_element (entries.begin(), entries.end(), [] (auto& a, auto& b) { return a.second.lastUse < b.second.lastUse; }));

    return entries.insert_or_assign (key, Entry { std::move (parts), ++uses }).first->second.parts;
}

juce::Image ImageCache::blank (juce::Graphics& g, int width, int height)
{
    return { juce::Image::ARGB, width, height, true, *g.getInternalContext().getPreferredImageTypeForTemporaryImages() };
}

void copyImage (juce::Graphics& g, const PixelGrid& grid, const juce::Image& image, juce::Point<float> corner)
{
    // JUCE's own renderer copies plainly only if the place in pixels is whole after rounding down. The
    // renderers of macOS and Windows blend neighboring pixels by however little a place is off.
    const auto pixel = 1.0f / grid.scale();
    const auto nudge = dynamic_cast<juce::LowLevelGraphicsSoftwareRenderer*> (&g.getInternalContext()) != nullptr ? 0.02f * pixel : 0.0f;
    g.setOpacity (1.0f);
    g.drawImageTransformed (image, juce::AffineTransform::scale (pixel).translated (corner.x + nudge, corner.y + nudge));
}
}
