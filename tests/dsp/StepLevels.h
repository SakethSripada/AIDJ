#pragma once

#include "dsp/Processor.h"
#include "dsp/control/Smoother.h"
#include "dsp/core/Handoff.h"
#include "dsp/core/Math.h"
#include <cmath>
#include <fstream>
#include <sstream>

namespace spritz::dsp::test
{
/** An instrument for tests that has texts: a tone whose level comes from a list, one for each beat,
    times a number in a file. */
class StepLevels final : public Processor
{
public:
    static constexpr std::string_view typeId = "steplevels";

    struct List final : PreparedData { std::vector<float> levels; };

    std::string_view id() const override                        { return typeId; }
    std::string_view name() const override                      { return "Step Levels"; }
    bool isInstrument() const override                          { return true; }

    std::span<const ParameterInfo> parameters() const override
    {
        static constexpr ParameterInfo table[] { { .id = "height", .name = "Height", .max = 100, .defaultValue = 100, .unit = Unit::percent, .description = "How loud it is." } };
        return table;
    }

    std::span<const DataInfo> data() const override
    {
        static constexpr DataInfo table[] { { "steps", "Steps", DataInfo::Kind::pattern, "A level from 0 to 1 for each beat, starting again at the end.", "1 .5 .25" },
                                            { "scale", "Scale", DataInfo::Kind::file, "A file with a number in it that the levels are multiplied by." } };
        return table;
    }

    DataResult prepareData (std::size_t index, std::string_view text) const override
    {
        auto list = std::make_shared<List>();
        std::string source (text);

        if (index == 1 && ! text.empty())
        {
            std::ifstream file (source);
            if (! file) return { nullptr, "the file can't be read" };
            std::getline (file, source);
        }

        std::istringstream words (source);

        for (std::string word; words >> word;)
        {
            char* end = nullptr;
            const float level = std::strtof (word.c_str(), &end);
            if (*end != 0 || ! (level >= 0 && level <= 1)) return { nullptr, "'" + word + "' is not a level from 0 to 1" };
            list->levels.push_back (level);
        }

        if (list->levels.empty()) list->levels = { 1.0f };
        return { list };
    }

    void setData (std::size_t index, std::shared_ptr<const PreparedData> data) override
    {
        (index == 0 ? steps : scale).publish (std::static_pointer_cast<const List> (std::move (data)));
    }

    void prepare (const Setup& setup) override                  { rate = setup.sampleRate; smoothed.prepare (rate, 0.01); }
    void setParameter (std::size_t, float value) override       { level = value * 0.01f; }

    void reset() override
    {
        steps.update();
        scale.update();
        smoothed.snap (levelAt (0));
        phase = 0;
        isPlaying = false;
    }

    void process (Block& block) override
    {
        steps.update();
        scale.update();
        auto event = block.events.begin();

        for (int i = 0; i < block.numSamples; ++i)
        {
            for (; event != block.events.end() && event->sampleOffset <= i; ++event)
                isPlaying = event->type == NoteEvent::Type::on || (isPlaying && event->type != NoteEvent::Type::off && event->type != NoteEvent::Type::allOff);

            smoothed.setTarget (isPlaying ? levelAt (block.transport.beatPosition + i * block.transport.beatsPerMinute / (60.0 * rate)) : 0.0f);
            const float out = smoothed.next() * (float) std::sin (twoPi * phase);
            phase = std::fmod (phase + 200.0 / rate, 1.0);
            block.left[i] += out;
            block.right[i] += out;
        }
    }

private:
    float levelAt (double beat) const
    {
        const auto& list = steps.latest()->levels;
        return level * scale.latest()->levels.front() * list[(std::size_t) std::max (0.0, beat + 1.0e-6) % list.size()];
    }

    Handoff<List> steps, scale;
    LinearSmoother smoothed;
    double rate = 48000, phase = 0;
    float level = 1;
    bool isPlaying = false;
};
}
