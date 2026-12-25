#pragma once

#include "analysis/Analyzer.h"

namespace spritz::analysis
{
/** Called with how much is done, from 0 to 1. Returning false stops the work. */
using Progress = std::function<bool (double)>;

/** A way of taking a track apart. */
class Separator
{
public:
    /** `stems` are silent and as long as the sound, which is at 44.1 kHz. They come close to adding up
        to it, and separate() below makes that exact. */
    virtual Status separate (const Audio&, Stems& stems, const Progress&) = 0;
    virtual ~Separator() = default;

    static inline const Error stopped { "The separation was stopped." };
};

/** Spleeter by Deezer: fast, from one network for each stem. Works on loudness only, up to 11 kHz. */
Result<std::unique_ptr<Separator>> makeSpleeter (const std::string& folder);

/** How loud the voice is, as Spleeter's network for vocals believes, which takes a quarter of the time of a
    separation. As energies up to 11 kHz; the middle of value n is at secondsAt (n). At 44.1 kHz. */
struct VocalLevels
{
    std::vector<float> vocals, everything;
    static double secondsAt (double n)          { return (n - 1) * 1024 / 44100; }
};

Result<VocalLevels> findVocals (const Audio&, const std::string& folder, const Progress&);

/** Hybrid Transformer Demucs by Meta: much cleaner and much slower. */
Result<std::unique_ptr<Separator>> makeDemucs (const std::string& file);

/** Runs a separator on sound of any rate and makes the stems add up to it. */
Result<Stems> separateWith (Separator&, const Audio&, const Progress&);
}
