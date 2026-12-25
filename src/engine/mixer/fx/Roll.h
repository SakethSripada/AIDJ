#pragma once

#include "engine/mixer/fx/Insert.h"
#include <vector>

namespace spritz::engine::mix
{
/** Repeats a slice of the sound that was cut on the beat of the set.

    It always remembers the last seconds, so that a roll that starts late still begins on its own
    fraction: until the slice is over the track plays on, then the slice comes again. Slices are joined by
    a fade that ends where the slice begins, which keeps a kick there whole. */
class Roll final : public Insert
{
public:
    enum Setting { sizeBeats, decay, length };

    explicit Roll (double sampleRate);
    void reset() override                       { isRolling = false; }
    void process (StereoBlock&, const FxInput&) override;
    void listen (const StereoBlock&, const MixerTime&) override;

private:
    /** Places in the memory are counted from the first frame that was ever stored. */
    using Place = std::int64_t;

    struct Voice
    {
        Place place = 0;
        float gain = 1;
    };

    /** Forgets everything if frames have been left out. */
    void remember (const StereoBlock&, Frame);
    void begin (const MixerTime&, double size);
    void resize (const MixerTime&, double size);
    void switchTo (Voice, int fadeOver);
    double usableSize (double wanted, double beatsPerFrame) const;
    bool isRemembered (Place p) const           { return p >= firstValid && p < written && p >= written - capacity; }
    float heard (std::size_t channel, const Voice&, float openFrames) const;

    std::array<std::vector<float>, 2> memory;
    Place capacity, written = 0, firstValid = 0;
    Frame expected = 0;                         // the frame of the set that comes next in the memory
    bool isRolling = false;

    double anchorBeat = 0, size = 1;
    Place sliceStart = 0;
    Voice current, last;
    int fadePosition = 0, fadeFrames = 0;       // equal when only the current voice is heard
};
}
