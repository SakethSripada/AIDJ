#include "DeviceTests.h"
#include "../Allocations.h"
#include "../Distributions.h"
#include "dsp/core/Denormals.h"
#include "dsp/core/Math.h"
#include <catch2/catch_test_macros.hpp>
#include <ctime>
#include <complex>
#include <cstdlib>
#include <limits>
#include <new>
#include <set>

namespace spritz::dsp::test
{
namespace
{
struct Input
{
    Stereo audio;
    std::vector<NoteEvent> events;
};

Input typicalInput (const Processor& device, double sampleRate, double seconds)
{
    const auto length = (std::size_t) (sampleRate * seconds);

    if (! device.isInstrument())
        return { noise (0.25f, length), {} };

    Input input { Stereo (length), {} };
    using Type = NoteEvent::Type;
    const auto at = [&] (double fraction) { return (int) (fraction * (double) length); };
    input.events = { { Type::on, 0, 1, 48.0f, 0.9f },
                     { Type::on, at (0.1), 2, 60.0f, 0.5f, 0.3f },
                     { Type::slide, at (0.2), 1, 55.0f, 0.9f, 0.0f, 0.05f },
                     { Type::off, at (0.35), 2, 60.0f },
                     { Type::off, at (0.5), 1, 55.0f } };
    return input;
}

bool isFinite (const Stereo& s)
{
    const auto finite = [] (float x) { return std::isfinite (x); };
    return std::all_of (s.left.begin(), s.left.end(), finite) && std::all_of (s.right.begin(), s.right.end(), finite);
}

void checkParameterTable (const Processor& device)
{
    std::set<std::string_view> ids;

    for (auto& p : device.parameters())
    {
        INFO ("parameter " << p.id);
        CHECK (! p.id.empty());
        CHECK (! p.name.empty());
        CHECK (! p.description.empty());
        CHECK (ids.insert (p.id).second);
        CHECK (p.min < p.max);
        CHECK (p.defaultValue >= p.min);
        CHECK (p.defaultValue <= p.max);

        if (p.scale == Scale::logarithmic)
            CHECK (p.min > 0.0f);

        if (! p.choices.empty())
        {
            CHECK (p.min == 0.0f);
            CHECK (p.max == (float) (p.choices.size() - 1));
        }
    }

    for (std::size_t i = 0; i < device.data().size(); ++i)
    {
        const auto& d = device.data()[i];
        INFO ("text " << d.id);
        CHECK (! d.name.empty());
        CHECK (! d.description.empty());
        CHECK (ids.insert (d.id).second);
        CHECK (device.prepareData (i, {}).data != nullptr);

        if (d.kind != DataInfo::Kind::file && d.kind != DataInfo::Kind::installed)
        {
            CHECK (! d.example.empty());
            CHECK (device.prepareData (i, d.example).data != nullptr);
        }
    }

    if (device.changesNotes())
        CHECK (ids.contains ("bypass"));
}

void checkBlockSizes (const Factory& create)
{
    const Setup setup { 48000, 4096 };
    auto device = prepared (create, setup);
    const auto input = typicalInput (*device, setup.sampleRate, 0.5);

    auto reference = input.audio;
    run (*device, reference, 480, input.events);

    for (int size : { 1, 17, 64, 4096 })
    {
        INFO ("block size " << size);
        auto other = prepared (create, setup);
        auto audio = input.audio;
        run (*other, audio, size, input.events);
        CHECK (differenceDb (reference, audio) < -100.0);
    }

    device->reset();
    auto again = input.audio;
    run (*device, again, 480, input.events);
    CHECK (again.left == reference.left);
    CHECK (again.right == reference.right);
}

void checkRealtimeSafety (const Factory& create)
{
    auto device = prepared (create);
    auto input = typicalInput (*device, 48000, 0.5);
    std::vector<NoteEvent> events = input.events;
    Block block { input.audio.left.data(), input.audio.right.data(), 512 };
    block.events = std::span (events).first (events.empty() ? 0 : 1);

    const auto work = [&]
    {
        for (std::size_t i = 0; i < device->parameters().size(); ++i)
            if (device->parameters()[i].automatable)
                device->setParameter (i, device->parameters()[i].max);

        for (int i = 0; i < 20; ++i)
        {
            block.left = input.audio.left.data() + i * 512;
            block.right = input.audio.right.data() + i * 512;
            device->process (block);
        }

        device->reset();
    };

    CHECK (spritz::test::allocationsIn (work) == 0);
}

void checkBadInput (const Factory& create)
{
    auto device = prepared (create);

    if (device->isInstrument())
        return;

    Stereo bad (4800);
    std::fill (bad.left.begin(), bad.left.end(), std::numeric_limits<float>::quiet_NaN());
    std::fill (bad.right.begin(), bad.right.end(), std::numeric_limits<float>::infinity());
    run (*device, bad, 512);

    auto loud = noise (16.0f, 48000);
    run (*device, loud, 512);

    auto after = noise (0.25f, 48000);
    run (*device, after, 512);
    CHECK (isFinite (after));
    CHECK (std::any_of (after.left.end() - 4800, after.left.end(), [] (float x) { return std::abs (x) > 1.0e-4f; }));
}

void checkRandomSettings (const Factory& create)
{
    std::mt19937 random (7);
    auto device = prepared (create);

    for (int round = 0; round < 60; ++round)
    {
        for (std::size_t i = 0; i < device->parameters().size(); ++i)
        {
            const auto& p = device->parameters()[i];

            if (! p.automatable)
                continue;

            const float value = spritz::test::between (random, p.min, p.max);
            device->setParameter (i, p.choices.empty() ? value : std::round (value));
        }

        auto input = typicalInput (*device, 48000, 0.05);
        run (*device, input.audio, 512, input.events);
        INFO ("round " << round);
        REQUIRE (isFinite (input.audio));
    }
}

/** Runs without flush-to-zero, so a device that lets its state decay into denormals shows up. */
void checkSilenceCost (const Factory& create)
{
    auto device = prepared (create);
    const auto time = [&] (Stereo audio, std::span<const NoteEvent> events)
    {
        // Processor time, as other programs may be running.
        const auto start = std::clock();
        run (*device, audio, 512, events);
        return (double) (std::clock() - start) / CLOCKS_PER_SEC;
    };

    const auto input = typicalInput (*device, 48000, 1.0);
    const double active = time (input.audio, input.events);
    time (Stereo (48000 * 10), {});
    const double silent = std::min (time (Stereo (48000), {}), time (Stereo (48000), {}));
    CHECK (silent < active * 2.0 + 0.002);
}

void checkSampleRates (const Factory& create)
{
    for (double rate : { 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        INFO ("sample rate " << rate);
        auto device = prepared (create, { rate, 512 });
        auto input = typicalInput (*device, rate, 0.25);
        run (*device, input.audio, 512, input.events);
        CHECK (isFinite (input.audio));
        CHECK (std::any_of (input.audio.left.begin(), input.audio.left.end(), [] (float x) { return std::abs (x) > 1.0e-4f; }));
    }
}
}

std::size_t indexOf (const Processor& device, std::string_view id)
{
    const auto table = device.parameters();

    for (std::size_t i = 0; i < table.size(); ++i)
        if (table[i].id == id)
            return i;

    FAIL ("no parameter called " << id);
    return 0;
}

void set (Processor& device, std::string_view id, float value)
{
    device.setParameter (indexOf (device, id), value);
}

void setText (Processor& device, std::string_view id, std::string_view text)
{
    const auto table = device.data();

    for (std::size_t i = 0; i < table.size(); ++i)
        if (table[i].id == id)
        {
            const auto result = device.prepareData (i, text);
            INFO (id << "=" << text << ": " << result.error);
            REQUIRE (result.data != nullptr);
            return device.setData (i, result.data);
        }

    FAIL ("no text called " << id);
}

std::unique_ptr<Processor> prepared (const Factory& create, Setup setup)
{
    auto device = create();

    for (std::size_t i = 0; i < device->parameters().size(); ++i)
        device->setParameter (i, device->parameters()[i].defaultValue);

    for (std::size_t i = 0; i < device->data().size(); ++i)
        device->setData (i, device->prepareData (i, {}).data);

    device->prepare (setup);
    device->reset();
    return device;
}

void run (Processor& device, Stereo& audio, int blockSize, std::span<const NoteEvent> events,
          const Stereo* sidechain, double startBeat)
{
    std::vector<NoteEvent> blockEvents;

    for (std::size_t start = 0; start < audio.size(); start += (std::size_t) blockSize)
    {
        const auto n = std::min ((std::size_t) blockSize, audio.size() - start);
        blockEvents.clear();

        for (auto e : events)
            if (e.sampleOffset >= (int) start && e.sampleOffset < (int) (start + n))
            {
                e.sampleOffset -= (int) start;
                blockEvents.push_back (e);
            }

        Block block { audio.left.data() + start, audio.right.data() + start, (int) n };
        block.events = blockEvents;
        block.transport = { 120.0, startBeat + (double) start / 24000.0, true };

        if (sidechain != nullptr)
        {
            block.sidechainLeft = sidechain->left.data() + start;
            block.sidechainRight = sidechain->right.data() + start;
        }

        device.process (block);
    }
}

Stereo sine (double hz, float amplitude, double rate, std::size_t n)
{
    Stereo s (n);

    for (std::size_t i = 0; i < n; ++i)
        s.left[i] = s.right[i] = amplitude * (float) std::sin (twoPi * hz * (double) i / rate);

    return s;
}

Stereo noise (float amplitude, std::size_t n, unsigned seed)
{
    Stereo s (n);
    std::mt19937 random (seed);

    for (std::size_t i = 0; i < n; ++i)
    {
        s.left[i] = spritz::test::between (random, -amplitude, amplitude);
        s.right[i] = spritz::test::between (random, -amplitude, amplitude);
    }

    return s;
}

double differenceDb (const Stereo& a, const Stereo& b, std::size_t skip)
{
    REQUIRE (a.size() == b.size());
    float peak = 0;

    for (std::size_t i = skip; i < a.size(); ++i)
        peak = std::max ({ peak, std::abs (a.left[i] - b.left[i]), std::abs (a.right[i] - b.right[i]) });

    return gainToDb (peak, -200.0f);
}

double levelAt (const std::vector<float>& x, double hz, double rate)
{
    std::complex<double> sum = 0;
    double windowSum = 0;

    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (twoPi * (double) i / (double) x.size());
        sum += w * (double) x[i] * std::polar (1.0, -twoPi * hz * (double) i / rate);
        windowSum += w;
    }

    return 20.0 * std::log10 (std::max (1.0e-10, 2.0 * std::abs (sum) / windowSum));
}

double responseDb (Processor& device, double hz, double rate)
{
    device.reset();
    auto audio = sine (hz, 0.1f, rate, (std::size_t) rate);
    run (device, audio, 512);
    const std::vector<float> settled (audio.left.begin() + (long) (rate / 2), audio.left.end());
    return levelAt (settled, hz, rate) + 20.0;
}

void checkCommon (const Factory& create)
{
    checkParameterTable (*create());
    checkBlockSizes (create);
    checkRealtimeSafety (create);
    checkBadInput (create);
    checkRandomSettings (create);
    checkSilenceCost (create);
    checkSampleRates (create);
}

namespace
{
/** A step is a click if it adds energy far above the tone. Compares the largest second
    difference around the step with that of the settled output on either side. */
void checkStep (Processor& device, std::size_t parameter, float from, float to)
{
    INFO ("from " << from << " to " << to);
    device.setParameter (parameter, from);

    const auto isInstrument = device.isInstrument();
    const auto audio = isInstrument ? Stereo (96000) : sine (200.0, 0.25f, 48000, 96000);
    const NoteEvent note { NoteEvent::Type::on, 0, 1, 48.0f };
    Stereo first (48000), second (48000);
    std::copy_n (audio.left.begin(), 48000, first.left.begin());
    std::copy_n (audio.right.begin(), 48000, first.right.begin());
    std::copy_n (audio.left.begin() + 48000, 48000, second.left.begin());
    std::copy_n (audio.right.begin() + 48000, 48000, second.right.begin());
    run (device, first, 480, std::span (&note, isInstrument ? 1 : 0));
    device.setParameter (parameter, to);

    // The song goes on where it was. Starting over would jump the transport at the very
    // moment that is being checked.
    run (device, second, 480, {}, nullptr, 2.0);

    std::vector<float> joined (first.left.begin() + 24000, first.left.end());
    const auto step = joined.size();
    joined.insert (joined.end(), second.left.begin(), second.left.end());

    const auto roughness = [&] (std::size_t start, std::size_t end)
    {
        float worst = 0;
        for (std::size_t n = std::max<std::size_t> (start, 2); n < end; ++n)
            worst = std::max (worst, std::abs (joined[n] - 2 * joined[n - 1] + joined[n - 2]));
        return worst;
    };

    const float settled = std::max (roughness (0, step - 480), roughness (joined.size() - 12000, joined.size()));
    CHECK (roughness (step - 2, step + 12000) < settled * 2.0f + 0.002f);
}
}

void checkNoClicks (const Factory& create, std::span<const std::string_view> excluded, std::span<const Setting> settings)
{
    const auto reference = create();
    const auto table = reference->parameters();

    for (std::size_t i = 0; i < table.size(); ++i)
    {
        const auto& p = table[i];

        if (! p.automatable || std::find (excluded.begin(), excluded.end(), p.id) != excluded.end())
            continue;

        INFO ("stepping " << p.id);

        for (const auto [from, to] : { std::pair (p.min, p.max), std::pair (p.max, p.min) })
        {
            auto device = prepared (create);

            for (auto& s : settings)
                set (*device, s.id, s.value);

            checkStep (*device, i, from, to);
        }
    }
}

void checkLatency (Processor& device)
{
    device.reset();
    Stereo impulse (16384 + (std::size_t) device.latencySamples());
    impulse.left[100] = impulse.right[100] = 0.5f;
    run (device, impulse, 512);

    const auto peak = std::max_element (impulse.left.begin(), impulse.left.end(),
                                        [] (float a, float b) { return std::abs (a) < std::abs (b); });
    CHECK (peak - impulse.left.begin() == 100 + device.latencySamples());
}
}
