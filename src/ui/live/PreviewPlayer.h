#pragma once

#include "media/PcmAsset.h"
#include "session/audio/RateConverter.h"
#include <atomic>
#include <juce_core/juce_core.h>

namespace spritz::ui
{
/** Plays a track into the headphones, next to whatever the decks do. The engine knows nothing of it. */
class PreviewPlayer
{
public:
    // Message thread.
    void play (AssetRef, double fromSeconds, double engineRate, float gain);
    void stop()                                 { shouldPlay = false; }
    bool isPlaying() const                      { return shouldPlay.load(); }
    double seconds() const                      { return heardFrames.load() / engineRate; }
    /** Of the headphones, as their knob has it. */
    void setVolume (float v)                    { volume = v; }
    /** Frees sound that the audio thread has let go of. */
    void collect();

    /** Before the device starts. */
    void prepare (double rate, int maxFrames);
    /** The audio thread: adds to what is there. */
    void addTo (float* left, float* right, int frames) noexcept;

private:
    struct Voice { AssetRef asset; Frame at = 0; float gain = 1; };

    std::unique_ptr<Voice> current, retired;    // exchanged under the lock, freed by the message thread
    juce::SpinLock lock;                        // the audio thread only tries it
    std::atomic<bool> shouldPlay { false };
    std::atomic<float> volume { 1 };
    std::atomic<double> heardFrames { 0 };
    double engineRate = 44100;

    session::RateConverter converter;
    std::array<std::vector<float>, 2> out;
    float level = 0;                            // fades in and out
    double deviceRate = 0;

    void fill (Voice&, int outputFrames) noexcept;
};
}
