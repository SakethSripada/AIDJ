#pragma once

namespace spritz::dsp::eq
{
inline constexpr int numBands = 24;

/** The parameters are stored as positions in these lists, so only ever add to the end. */
enum class BandType { bell, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tilt, allPass };
enum class ChannelMode { stereo, left, right, mid, side };
enum class DetectorSource { band, external };

inline constexpr int slopes[] { 6, 12, 18, 24, 36, 48, 72, 96 };

struct BandSettings
{
    bool on = false;
    BandType type = BandType::bell;
    double hz = 1000, gainDb = 0, q = 0.7071;
    int slope = 1;                                  // index into slopes, for the cuts
    ChannelMode channel = ChannelMode::stereo;

    double dynamicRangeDb = 0;                      // zero switches the dynamics off
    double thresholdDb = -30;
    bool autoThreshold = true;
    double attackMs = 10, releaseMs = 120;
    DetectorSource source = DetectorSource::band;
    bool solo = false;
};

constexpr bool hasGain (BandType type)
{
    return type == BandType::bell || type == BandType::lowShelf || type == BandType::highShelf || type == BandType::tilt;
}
}
