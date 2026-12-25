#include "EqParameters.h"
#include "dsp/devices/LabelText.h"
#include <array>
#include <cmath>

namespace spritz::dsp::eq
{
namespace
{
constexpr std::string_view offOn[] { "Off", "On" };
constexpr std::string_view typeNames[] { "Bell", "Low shelf", "High shelf", "Low cut", "High cut", "Notch", "Band pass", "Tilt", "All pass" };
constexpr std::string_view slopeNames[] { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" };
constexpr std::string_view channelNames[] { "Stereo", "Left", "Right", "Mid", "Side" };
constexpr std::string_view sourceNames[] { "Band", "Sidechain" };
constexpr std::string_view phaseNames[] { "Zero latency", "Linear phase" };
constexpr std::string_view qualityNames[] { "4096", "8192", "16384" };

static_assert (std::size (slopeNames) == std::size (slopes));

constexpr float spread[] { 40, 100, 200, 500, 1000, 2500, 6000, 12000 };

constexpr ParameterInfo choice (std::string_view id, std::string_view name, std::span<const std::string_view> names,
                                float defaultValue, std::string_view description)
{
    return { id, name, 0, (float) (names.size() - 1), defaultValue, Unit::none, Scale::linear, names, description };
}

constexpr ParameterInfo fixed (ParameterInfo p)
{
    p.automatable = false;
    return p;
}

constexpr std::array<ParameterInfo, numGlobals> globals
{
    fixed (choice ("phase", "Phase", phaseNames, 0, "Linear phase keeps transients aligned but adds delay and ignores dynamics.")),
    fixed (choice ("linearPhaseLength", "Linear Phase Length", qualityNames, 1, "Longer follows low frequencies more closely and delays more.")),
    ParameterInfo { "gainScale", "Gain Scale", 0, 200, 100, Unit::percent, Scale::linear, {}, "Scales the gain of every band at once." },
    ParameterInfo { "mix", "Mix", 0, 100, 100, Unit::percent, Scale::linear, {}, "Blends the unprocessed sound back in." },
    ParameterInfo { "output", "Output", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level after the equalizer." },
    choice ("bypass", "Bypass", offOn, 0, "Passes the sound through untouched, at the same delay.")
};

/** Names are written without the band's prefix, which is added below. */
constexpr std::array<ParameterInfo, numPerBand> perBand
{
    choice ("on", "On", offOn, 0, "Switches the band on."),
    choice ("type", "Type", typeNames, 0, "The shape of the band."),
    ParameterInfo { "freq", "Frequency", 10, 30000, 1000, Unit::hertz, Scale::logarithmic, {}, "The center or corner of the band." },
    ParameterInfo { "gain", "Gain", -30, 30, 0, Unit::decibels, Scale::linear, {}, "How much bells, shelves and tilts boost or cut." },
    ParameterInfo { "q", "Q", 0.1f, 40, 0.707f, Unit::none, Scale::logarithmic, {}, "Higher is narrower, or more resonant at a corner." },
    choice ("slope", "Slope", slopeNames, 1, "How steeply a low or high cut falls."),
    choice ("channel", "Channel", channelNames, 0, "Which part of the stereo signal the band changes."),
    choice ("solo", "Solo", offOn, 0, "Plays only the part of the sound this band works on."),
    ParameterInfo { "dynamicRange", "Dynamic Range", -30, 30, 0, Unit::decibels, Scale::linear, {}, "How far the gain moves when the band gets loud; zero keeps it still." },
    ParameterInfo { "threshold", "Threshold", -80, 0, -30, Unit::decibels, Scale::linear, {}, "The level at which the gain starts to move." },
    choice ("autoThreshold", "Auto Threshold", offOn, 1, "Follows the band's average level instead of the set threshold."),
    ParameterInfo { "attack", "Attack", 0.1f, 200, 10, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the gain moves when the band gets loud." },
    ParameterInfo { "release", "Release", 5, 2000, 120, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the gain returns." },
    choice ("detector", "Detector", sourceNames, 0, "Listens to the band itself or to the sidechain input.")
};

struct Label
{
    LabelText id, name;
};

constexpr auto labels = []
{
    std::array<Label, numBands * numPerBand> all {};

    for (int band = 0; band < numBands; ++band)
        for (int p = 0; p < numPerBand; ++p)
        {
            auto& label = all[(std::size_t) (band * numPerBand + p)];
            label.id.add ("b").add (band + 1).add (".").add (perBand[(std::size_t) p].id);
            label.name.add ("Band ").add (band + 1).add (" ").add (perBand[(std::size_t) p].name);
        }

    return all;
}();

constexpr auto table = []
{
    std::array<ParameterInfo, numParameters> all {};

    for (std::size_t i = 0; i < numGlobals; ++i)
        all[i] = globals[i];

    for (int band = 0; band < numBands; ++band)
        for (int p = 0; p < numPerBand; ++p)
        {
            const auto& label = labels[(std::size_t) (band * numPerBand + p)];
            auto& info = all[indexOf (band, (PerBand) p)];
            info = perBand[(std::size_t) p];
            info.id = label.id.view();
            info.name = label.name.view();

            if ((PerBand) p == PerBand::frequency)
                info.defaultValue = spread[(std::size_t) band % std::size (spread)];
        }

    return all;
}();

constexpr auto meterLabels = []
{
    std::array<Label, numBands> all {};

    for (int band = 0; band < numBands; ++band)
    {
        all[(std::size_t) band].id.add ("b").add (band + 1).add (".dynamicGain");
        all[(std::size_t) band].name.add ("Band ").add (band + 1).add (" Dynamic Gain");
    }

    return all;
}();

constexpr auto meterInfos = []
{
    std::array<MeterInfo, numBands> all {};

    for (std::size_t i = 0; i < numBands; ++i)
        all[i] = { meterLabels[i].id.view(), meterLabels[i].name.view(), Unit::decibels };

    return all;
}();
}

std::span<const ParameterInfo> parameterTable()         { return table; }
std::span<const MeterInfo> meterTable()                 { return meterInfos; }

void apply (BandSettings& s, PerBand p, float value)
{
    switch (p)
    {
        case PerBand::on:               s.on = value > 0.5f; break;
        case PerBand::type:             s.type = (BandType) std::lround (value); break;
        case PerBand::frequency:        s.hz = value; break;
        case PerBand::gain:             s.gainDb = value; break;
        case PerBand::q:                s.q = value; break;
        case PerBand::slope:            s.slope = (int) std::lround (value); break;
        case PerBand::channel:          s.channel = (ChannelMode) std::lround (value); break;
        case PerBand::solo:             s.solo = value > 0.5f; break;
        case PerBand::dynamicRange:     s.dynamicRangeDb = value; break;
        case PerBand::threshold:        s.thresholdDb = value; break;
        case PerBand::autoThreshold:    s.autoThreshold = value > 0.5f; break;
        case PerBand::attack:           s.attackMs = value; break;
        case PerBand::release:          s.releaseMs = value; break;
        case PerBand::source:           s.source = (DetectorSource) std::lround (value); break;
        case PerBand::count:            break;
    }
}

BandSettings bandFromValues (std::span<const float> values, int band)
{
    BandSettings s;

    for (int p = 0; p < numPerBand; ++p)
        apply (s, (PerBand) p, values[indexOf (band, (PerBand) p)]);

    s.gainDb *= values[indexOf (Global::gainScale)] * 0.01;
    return s;
}
}
