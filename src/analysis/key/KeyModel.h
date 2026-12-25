#pragma once

#include "analysis/key/NoteSpectrum.h"
#include "analysis/models/Network.h"
#include "music/Key.h"
#include <array>

namespace spritz::analysis
{
/** How likely each key is, minor ones first, from C upwards. They add up to 1. */
struct KeyOdds
{
    std::array<float, 24> likely {};

    static Key keyAt (std::size_t i)            { return { (int) (i % 12), i < 12 }; }
    static std::size_t indexOf (Key k)          { return (std::size_t) (k.tonic + (k.isMinor ? 0 : 12)); }
};

/** MusicalKeyCNN by Alexander Sommer, code and weights under the MIT license, after Korzeniowski and Widmer,
    "Genre-Agnostic Key Classification with Convolutional Neural Networks" (ISMIR 2018). */
class KeyModel
{
public:
    static constexpr const char* fileName = "keynet.onnx";

    static Result<KeyModel> load (const std::string& folder);
    Result<KeyOdds> listen (const NoteSpectrum&);

private:
    explicit KeyModel (Network n) : network (std::move (n)) {}
    Network network;
};
}
