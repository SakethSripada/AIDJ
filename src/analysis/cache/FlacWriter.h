#pragma once

#include "base/Result.h"
#include <cstdint>
#include <filesystem>
#include <span>

namespace spritz::analysis
{
/** Writes a stereo file of 16 bits. */
Status writeFlac (const std::filesystem::path&, std::span<const std::int16_t> left, std::span<const std::int16_t> right, unsigned sampleRate);
}
