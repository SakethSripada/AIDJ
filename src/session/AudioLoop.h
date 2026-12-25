#pragma once

#include "base/Result.h"
#include "engine/Engine.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>

namespace spritz::session
{
/** Between a sound card and the engine: cuts device blocks of any size into quanta, converts from the engine's
    rate to the device's, measures the load, and hands the master to the recorder. The headless program uses it
    with a clock in place of a card. */
class AudioLoop
{
public:
    explicit AudioLoop (engine::Engine&);
    ~AudioLoop();

    /** Before the device starts, never while it runs. Allocates. */
    void prepare (double deviceRate, int maxFrames);

    struct Buses { std::array<float*, 2> master {}, cue {}, booth {}; std::array<const float*, 2> mic {}; };
    /** The audio thread. Any may be null; mono devices get the sum in the first. `hostTimeNs` is when the block will be heard. */
    void process (const Buses&, int frames, std::uint64_t hostTimeNs) noexcept;

    /** Frames from the engine to the output of process(), at the engine's rate. */
    double latencyFrames() const;

    /** The master as 24-bit WAV or FLAC, by the file's extension, written by a thread of its own. If the disk is
        too slow, sound is lost in the file and never in the room, and droppedFrames() says how much. */
    Status startRecording (const std::string& file);
    Status stopRecording();
    bool isRecording() const;
    std::int64_t droppedFrames() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
