#include "Pictures.h"

namespace spritz::ui
{
namespace
{
constexpr int coverSize = 256;                  // more than any place in the window needs on a dense screen

juce::Image readCover (const std::vector<unsigned char>& bytes)
{
    if (bytes.empty()) return {};
    const auto image = juce::ImageFileFormat::loadFrom (bytes.data(), bytes.size());
    if (! image.isValid()) return {};

    // The middle, if it isn't square.
    const int side = juce::jmin (image.getWidth(), image.getHeight());
    return image.getClippedImage (image.getBounds().withSizeKeepingCentre (side, side)).rescaled (juce::jmin (side, coverSize), juce::jmin (side, coverSize), juce::Graphics::highResamplingQuality);
}
}

template <class Thing, class Read>
Thing Pictures::get (Shelf<Thing>& shelf, const Track& track, Read read)
{
    auto& slot = shelf.findOrAdd (track.id);
    if (slot.read != slot.wanted && ! slot.isWaiting)
    {
        slot.isWaiting = true;
        reading.run ([read, path = track.path] { return read (analysis::Cache::keyOf (path)); },
                     [&shelf, id = track.id, version = slot.wanted] (Thing thing)
                     {
                         auto* s = shelf.find (id);
                         if (s == nullptr) return;
                         s->thing = std::move (thing);
                         s->read = version;
                         s->isWaiting = false;
                     });
    }
    return slot.thing;
}

std::shared_ptr<const analysis::Waveform> Pictures::waveform (const TrackRef& track)
{
    if (track == nullptr) return {};
    return get (waves, *track, [this] (const std::string& key) { return cache.waveform (key); });
}

juce::Image Pictures::artwork (const TrackRef& track)
{
    if (track == nullptr) return {};
    return get (covers, *track, [this] (const std::string& key) { return readCover (cache.artwork (key)); });
}

void Pictures::renew (TrackId id)
{
    if (auto* slot = waves.find (id)) ++slot->wanted;
    if (auto* slot = covers.find (id)) ++slot->wanted;
}

void Pictures::renewAll()
{
    for (auto& slot : waves.slots) ++slot.wanted;
    for (auto& slot : covers.slots) ++slot.wanted;
}
}
