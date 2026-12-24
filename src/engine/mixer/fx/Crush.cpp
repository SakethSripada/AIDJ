#include "engine/mixer/fx/Crush.h"

namespace aidj::engine::mix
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
    // Half of the drive is taken back, which keeps music of the usual loudness about as loud as it was.
    const float driveDb = 24.0f * in.setting (drive);
    set (dsp::crush::rate, in.setting (rate));
    set (dsp::crush::bits, in.setting (bits));
    set (dsp::crush::drive, driveDb);
    set (dsp::crush::output, -0.5f * driveDb);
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
