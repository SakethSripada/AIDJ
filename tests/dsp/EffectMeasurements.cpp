#include "EffectMeasurements.h"
#include "dsp/core/Math.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>

namespace spritz::dsp::test
{
namespace
{
using Table = std::shared_ptr<const std::vector<ParameterInfo>>;

class PresetDevice final : public Processor
{
public:
    PresetDevice (std::unique_ptr<Processor> d, Table t) : device (std::move (d)), table (std::move (t)) {}

    std::string_view id() const override                                { return device->id(); }
    std::string_view name() const override                              { return device->name(); }
    bool isInstrument() const override                                  { return device->isInstrument(); }
    std::span<const ParameterInfo> parameters() const override          { return *table; }
    void prepare (const Setup& s) override                              { device->prepare (s); }
    void reset() override                                               { device->reset(); }
    void setParameter (std::size_t i, float value) override             { device->setParameter (i, value); }
    void process (Block& block) override                                { device->process (block); }
    int latencySamples() const override                                 { return device->latencySamples(); }
    double tailSeconds() const override                                 { return device->tailSeconds(); }
    std::span<const MeterInfo> meters() const override                  { return device->meters(); }
    float meterValue (std::size_t i) const override                     { return device->meterValue (i); }

private:
    std::unique_ptr<Processor> device;
    Table table;
};
}

Factory withDefaults (Factory create, std::vector<Preset> presets)
{
    const auto original = create();
    auto table = std::make_shared<std::vector<ParameterInfo>> (original->parameters().begin(), original->parameters().end());

    for (auto& preset : presets)
        (*table)[indexOf (*original, preset.parameterId)].defaultValue = preset.value;

    // The factory keeps the table alive, since callers may hold on to it after the device is gone.
    return [create = std::move (create), shared = Table (std::move (table))] () -> std::unique_ptr<Processor>
    {
        return std::make_unique<PresetDevice> (create(), shared);
    };
}

std::vector<std::complex<double>> transferFunction (Processor& device, std::span<const double> frequencies,
                                                    double rate, double seconds)
{
    device.reset();
    Stereo impulse ((std::size_t) (rate * seconds));
    impulse.left[0] = impulse.right[0] = 1.0f;
    run (device, impulse, 512);
    std::vector<std::complex<double>> result;

    for (double hz : frequencies)
    {
        const auto turn = std::polar (1.0, -twoPi * hz / rate);
        std::complex<double> sum = 0;

        // Horner's rule from the end needs one complex multiply per sample.
        for (std::size_t i = impulse.size(); i-- > 0;)
            sum = sum * turn + (double) impulse.left[i];

        result.push_back (sum);
    }

    return result;
}

double decibels (std::complex<double> gain)     { return 20.0 * std::log10 (std::max (1.0e-12, std::abs (gain))); }

std::vector<double> logSpaced (double lowest, double highest, int count)
{
    std::vector<double> result;

    for (int i = 0; i < count; ++i)
        result.push_back (lowest * std::pow (highest / lowest, (double) i / (count - 1)));

    return result;
}

double distortionAndNoiseDb (const std::vector<float>& x, double hz, double rate)
{
    std::complex<double> sum = 0;
    const auto n = (double) x.size();

    for (std::size_t i = 0; i < x.size(); ++i)
        sum += (double) x[i] * std::polar (1.0, -twoPi * hz * (double) i / rate);

    const auto amplitude = sum * 2.0 / n;
    double residual = 0;

    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double e = (double) x[i] - std::real (amplitude * std::polar (1.0, twoPi * hz * (double) i / rate));
        residual += e * e;
    }

    return 10.0 * std::log10 (std::max (1.0e-30, residual / n / (0.5 * std::norm (amplitude))));
}

double cpuPercent (Processor& device)
{
    const auto input = noise (0.25f, 24000);
    double best = 1.0e9;

    for (int i = 0; i < 6; ++i)
    {
        auto audio = input;
        const auto start = std::chrono::steady_clock::now();
        run (device, audio, 512);
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
    }

    return best / 0.5 * 100.0;
}
}
