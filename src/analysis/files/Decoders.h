#pragma once

#include "InputFile.h"
#include "analysis/Analyzer.h"
#include <vector>

/** One decoder for each kind of file. All of them hand their sound to a Sink. */
namespace spritz::analysis
{
/** In which order files with more than two channels store them. */
enum class ChannelOrder { wave, vorbis };

/** Collects what a decoder gives, as stereo. More channels are folded down with the usual -3 dB for the center
    and the surrounds, and one channel goes to both sides. */
class Sink
{
public:
    Sink (Audio& target, const std::function<bool (double)>& keepGoing) : audio (target), progress (keepGoing) {}

    /** Frames may be 0 if they aren't known. What a file says about itself is only used as a hint. Returns false
        if there can't be such sound. May be called again if the number of channels changes on the way. */
    bool start (double sampleRate, int channels, ChannelOrder, std::int64_t frames);

    /** Interleaved. Returns false if the decoder should stop. */
    bool add (const float* samples, std::size_t frames);
    bool addSilence (std::size_t frames);

    std::size_t frames() const          { return audio.frames(); }
    bool wasCancelled() const           { return isCancelled; }

    /** Forgets everything after this many frames. */
    void cutTo (std::size_t frames);

private:
    bool report();

    Audio& audio;
    const std::function<bool (double)>& progress;
    int channels = 0;
    std::vector<std::array<float, 2>> shares;       // of each channel in left and right
    std::int64_t expected = 0;
    std::size_t reportAt = 0;
    bool isCancelled = false;
};

/** Each returns false if the file isn't of its kind. Damaged files are decoded as far as that goes. */
bool decodeWave (InputFile&, Sink&);
bool decodeMp3 (InputFile&, Sink&);
bool decodeFlac (InputFile&, Sink&);
bool decodeVorbis (InputFile&, Sink&);
bool decodeOpus (InputFile&, Sink&);

/** AAC and Apple Lossless, through what the system has for that. */
bool decodeWithSystem (InputFile&, const std::string& path, Sink&);
bool systemCanDecode();
}
