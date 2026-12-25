#include "engine/mixer/fx/Crush.h"
#include "dsp/core/Math.h"
#include <cmath>

namespace spritz::engine::mix
{
Crush::Crush (double sampleRate)
{
    device.setParameter (dsp::crush::output, 0);
    device.prepare ({ .sampleRate = sampleRate, .maxBlockSize = quantum });
    sent.fill (-1000);
}

void Crush::set (dsp::crush::Parameter p, float value)
{
    if (std::exchange (sent[p], value) != value)
        device.setParameter (p, value);
}

void Crush::process (StereoBlock& block, const FxInput& in)
{
    // Music at the usual level gets this much louder when it is pushed against the top, so that much is taken
    // back. The harder it is driven, the closer it comes to a square wave that can't get any louder.
    constexpr float usualLevel = 0.14f;         // -17 dBFS
    const float driveDb = 24.0f * in.setting (drive), driven = dsp::dbToGain (driveDb);
    const float louder = std::sqrt ((1.0f + usualLevel * usualLevel) / (1.0f / (driven * driven) + usualLevel * usualLevel));
    set (dsp::crush::rate, in.setting (rate));
    set (dsp::crush::bits, in.setting (bits));
    set (dsp::crush::drive, driveDb);
    set (dsp::crush::output, -dsp::gainToDb (louder));
    set (dsp::crush::mix, 100.0f * in.amount.end);

    if (std::exchange (isFresh, false))
        device.reset();

    dsp::Block audio;
    audio.left = block.channels[0].data();
    audio.right = block.channels[1].data();
    audio.numSamples = quantum;
    device.process (audio);
}
}
