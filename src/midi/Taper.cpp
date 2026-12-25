#include "Taper.h"
#include <algorithm>
#include <cmath>

namespace spritz::midi
{
namespace
{
using engine::DeckParam;
using engine::MasterParam;
using engine::ParamInfo;

enum class Shape { volume, equalizer, trim, logarithmic, straight };

Shape shapeOf (engine::ParamId p, const ParamInfo& info)
{
    if (! p.isMaster() && p.index == (int) DeckParam::trim)    return Shape::trim;
    if (p.isMaster() && p.index == (int) MasterParam::gain)    return Shape::trim;
    if (info.unit == ParamInfo::Unit::gain) return info.max > 1 && info.defaultValue == 1 ? Shape::equalizer : Shape::volume;

    // Hertz, beats and seconds are heard by their ratios.
    const bool isHeardByRatio = info.unit == ParamInfo::Unit::hertz || info.unit == ParamInfo::Unit::beats || info.unit == ParamInfo::Unit::seconds;
    return isHeardByRatio && info.min > 0 ? Shape::logarithmic : Shape::straight;
}
}

bool hasMiddle (engine::ParamId p)
{
    const auto& info = engine::infoFor (p);
    const auto shape = shapeOf (p, info);
    return shape == Shape::equalizer || shape == Shape::trim || (shape == Shape::straight && info.min < 0);
}

float toValue (engine::ParamId p, float position)
{
    const auto& info = engine::infoFor (p);
    const auto f = std::clamp (position, 0.0f, 1.0f);

    switch (shapeOf (p, info))
    {
        case Shape::volume:         return info.max * f * f;
        case Shape::equalizer:      return f <= 0.5f ? std::pow (2 * f, 2.5f) : std::pow (info.max, 2 * f - 1);
        case Shape::trim:           return std::pow (info.max, 2 * f - 1);
        case Shape::logarithmic:    return info.min * std::pow (info.max / info.min, f);
        case Shape::straight:       break;
    }
    return info.min + (info.max - info.min) * f;
}

float toPosition (engine::ParamId p, float value)
{
    const auto& info = engine::infoFor (p);
    const auto v = std::clamp (value, info.min, info.max);

    switch (shapeOf (p, info))
    {
        case Shape::volume:         return std::sqrt (v / info.max);
        case Shape::equalizer:      return v <= 1 ? std::pow (v, 0.4f) / 2 : 0.5f + 0.5f * std::log (v) / std::log (info.max);
        case Shape::trim:           return v <= 0 ? 0 : std::clamp (0.5f + 0.5f * std::log (v) / std::log (info.max), 0.0f, 1.0f);
        case Shape::logarithmic:    return std::log (v / info.min) / std::log (info.max / info.min);
        case Shape::straight:       break;
    }
    return (v - info.min) / (info.max - info.min);
}
}
