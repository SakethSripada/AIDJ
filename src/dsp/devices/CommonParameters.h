#pragma once

#include "dsp/Processor.h"

/** Entries that appear in the parameter tables of several effects. */
namespace spritz::dsp::common
{
inline constexpr std::string_view offOn[] { "Off", "On" };

constexpr ParameterInfo toggle (std::string_view id, std::string_view name, bool isOn, std::string_view description)
{
    return { .id = id, .name = name, .defaultValue = isOn ? 1.0f : 0.0f, .choices = offOn, .description = description };
}

template <std::size_t size>
constexpr ParameterInfo choice (std::string_view id, std::string_view name, const std::string_view (&choices)[size],
                                int defaultIndex, std::string_view description, bool automatable = true)
{
    return { .id = id, .name = name, .max = (float) (size - 1), .defaultValue = (float) defaultIndex,
             .choices = choices, .description = description, .automatable = automatable };
}

inline constexpr ParameterInfo mix { .id = "mix", .name = "Mix", .max = 100, .defaultValue = 100, .unit = Unit::percent,
                                     .description = "Blends the processed sound with the original." };
inline constexpr ParameterInfo output { .id = "output", .name = "Output", .min = -24, .max = 24, .unit = Unit::decibels,
                                        .description = "Level after the effect." };
inline constexpr ParameterInfo bypass = toggle ("bypass", "Bypass", false, "Passes the original sound through unchanged.");
}
