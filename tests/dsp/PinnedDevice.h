#pragma once

#include "DeviceTests.h"

namespace spritz::dsp::test
{
/** A factory for a device that keeps some parameters at fixed values and ignores attempts to
    change them, so that the common checks can run with settings other than the defaults. */
inline Factory pinned (Factory create, std::vector<std::pair<std::string_view, float>> values)
{
    struct Pinned final : Processor
    {
        std::unique_ptr<Processor> device;
        std::vector<bool> isPinned;

        std::string_view id() const override                        { return device->id(); }
        std::string_view name() const override                      { return device->name(); }
        bool isInstrument() const override                          { return device->isInstrument(); }
        std::span<const ParameterInfo> parameters() const override  { return device->parameters(); }
        void prepare (const Setup& setup) override                  { device->prepare (setup); }
        void reset() override                                       { device->reset(); }
        void process (Block& block) override                        { device->process (block); }
        int latencySamples() const override                         { return device->latencySamples(); }

        void setParameter (std::size_t index, float value) override
        {
            if (! isPinned[index])
                device->setParameter (index, value);
        }
    };

    return [create, values]
    {
        auto result = std::make_unique<Pinned>();
        result->device = create();
        result->isPinned.resize (result->device->parameters().size());

        for (auto& [id, value] : values)
        {
            set (*result->device, id, value);
            result->isPinned[indexOf (*result->device, id)] = true;
        }

        return std::unique_ptr<Processor> (std::move (result));
    };
}
}
