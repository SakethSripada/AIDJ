#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace spritz::dsp
{
/** Audio loaded for playback. Immutable once made, so any number of devices and voices
    can share it across threads.

    It also holds copies at a half, a quarter and so on of the original rate. Voices that
    play more than an octave up read from those, which keeps them free of aliasing without
    longer kernels. */
class SampleBuffer
{
public:
    static constexpr int numOctaves = 6;                // enough to play 72 semitones up
    static constexpr int padding = 80;                  // silent frames before and after the audio

    /** Message thread. Leave right empty for mono. Non-finite samples become silence. */
    static std::shared_ptr<const SampleBuffer> create (std::span<const float> left, std::span<const float> right,
                                                       double sampleRate);

    std::int64_t numFrames() const          { return frames; }
    double sampleRate() const               { return rate; }
    bool isStereo() const                   { return stereo; }
    float peak() const                      { return peakLevel; }

    /** The first frame at a given octave. Indices from -padding up to the length plus
        padding are valid. Channel 1 of a mono buffer is channel 0. */
    const float* channel (int index, int octave = 0) const
    {
        return octaves[(std::size_t) octave].channels[stereo ? (std::size_t) index : 0].data() + padding;
    }

    std::int64_t numFrames (int octave) const
    {
        return (std::int64_t) octaves[(std::size_t) octave].channels[0].size() - 2 * padding;
    }

private:
    struct Octave { std::vector<float> channels[2]; };

    SampleBuffer() = default;

    std::vector<Octave> octaves;
    std::int64_t frames = 0;
    double rate = 48000;
    float peakLevel = 0;
    bool stereo = false;
};
}
