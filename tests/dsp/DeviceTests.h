#pragma once

#include "dsp/Processor.h"
#include <functional>
#include <vector>

/** Checks that apply to every device. Call them from each device's own test file. */
namespace spritz::dsp::test
{
using Factory = std::function<std::unique_ptr<Processor>()>;

struct Setting
{
    std::string_view id;
    float value;
};

struct Stereo
{
    std::vector<float> left, right;

    explicit Stereo (std::size_t n) : left (n), right (n) {}
    std::size_t size() const { return left.size(); }
};

std::size_t indexOf (const Processor&, std::string_view parameterId);
void set (Processor&, std::string_view parameterId, float value);

/** One of the device's texts, which has to be right. */
void setText (Processor&, std::string_view dataId, std::string_view text);

/** Creates, sets every parameter and text to its default, prepares and resets. */
std::unique_ptr<Processor> prepared (const Factory&, Setup = {});

/** Runs audio through in blocks at 120 BPM. Event offsets are absolute and may be in any block. */
void run (Processor&, Stereo& audio, int blockSize, std::span<const NoteEvent> events = {},
          const Stereo* sidechain = nullptr, double startBeat = 0);

Stereo sine (double hz, float amplitude, double sampleRate, std::size_t numSamples);
Stereo noise (float amplitude, std::size_t numSamples, unsigned seed = 1);

/** Peak difference in dBFS, ignoring the first `skip` samples. */
double differenceDb (const Stereo&, const Stereo&, std::size_t skip = 0);

/** Magnitude in dBFS at one frequency over the whole buffer, using a Hann window. */
double levelAt (const std::vector<float>&, double hz, double sampleRate);

/** Gain in dB of a steady sine through the device. */
double responseDb (Processor&, double hz, double sampleRate);

/** Runs every common check: the parameter table is valid, blocks of any size give the
    same result, two runs are identical, nothing allocates while processing, extreme
    and non-finite input recovers, silence costs no more than sound, and all sample
    rates work. Instruments are played with notes and effects are fed noise. */
void checkCommon (const Factory&);

/** Steps each continuous parameter across its range, up and down, under a steady tone, or for an
    instrument under a held note, and fails on a click.
    Settings are applied first, to switch on what is off by default.
    Not in checkCommon because some parameters, such as a delay's time, change pitch by design. */
void checkNoClicks (const Factory&, std::span<const std::string_view> excludedIds = {}, std::span<const Setting> settings = {});

/** Compares the reported latency with where an impulse comes out. For devices that are
    neutral at the given settings. */
void checkLatency (Processor&);
}
