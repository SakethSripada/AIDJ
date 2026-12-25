#pragma once

#include "base/Result.h"
#include "media/PcmAsset.h"
#include "music/TrackAnalysis.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

/** Finds out how a track sounds. Everything here takes seconds and runs on workers. */
namespace spritz::analysis
{
/** Decoded sound, planar. */
struct Audio
{
    double sampleRate = 44100;
    std::array<std::vector<float>, 2> channels;
    std::size_t frames() const                  { return channels[0].size(); }
};

/** WAV, AIFF, FLAC, MP3, Ogg Vorbis, and AAC and ALAC where the system can. Mono becomes stereo. */
Result<Audio> decode (const std::string& file, const std::function<bool (double)>& keepGoing = {});
Audio resample (const Audio&, double sampleRate);

struct TagData { std::string title, artist, album, genre, comment, label, key; int year = 0; double bpm = 0, seconds = 0; std::vector<unsigned char> picture; };
Result<TagData> readTags (const std::string& file);

using Stems = std::array<Audio, numStems>;      // they add up to the original

struct Models
{
    std::string folder;                         // where beat and separation models are; may be empty
    bool canSeparate() const;
    bool canFindBeats() const;                  // otherwise a simpler method without a model is used
};

/** With stems, what each of them does is measured; without, it is estimated. */
Result<TrackAnalysis> analyze (const Audio&, const Models&, const Stems* = nullptr, const std::function<bool (double)>& keepGoing = {});
Result<Stems> separate (const Audio&, const Models&, const std::function<bool (double)>& keepGoing = {});

/** The picture of a track's sound: how loud lows, mids and highs are, at several resolutions. */
struct Waveform
{
    struct Column { std::uint8_t low = 0, mid = 0, high = 0; };
    static constexpr double columnsPerSecond = 441;

    /** Level 0 has columnsPerSecond; each next one a quarter of the one before, keeping peaks. */
    std::vector<std::vector<Column>> levels;
    std::array<std::vector<std::vector<Column>>, numStems> stems;       // the same, empty without stems
    double seconds = 0;
};

Waveform makeWaveform (const Audio&, const Stems* = nullptr);
std::vector<unsigned char> pack (const Waveform&);
std::optional<Waveform> unpackWaveform (std::span<const unsigned char>);

/** In memory as 16-bit samples at `sampleRate`, ready for the engine. */
AssetRef makeAsset (const Audio&, double sampleRate, const Stems* = nullptr);

/** What was found out about each file, on disk: decoded stems as FLAC, waveforms, artwork. Keyed by the
    content of the file, so moving or renaming it loses nothing. Any thread. */
class Cache
{
public:
    explicit Cache (std::string folder);
    ~Cache();

    static std::string keyOf (const std::string& file);         // empty if it can't be read

    bool hasStems (const std::string& key) const;
    std::optional<Stems> loadStems (const std::string& key) const;
    Status saveStems (const std::string& key, const Stems&);
    std::shared_ptr<const Waveform> waveform (const std::string& key) const;     // kept in memory for a while
    Status saveWaveform (const std::string& key, const Waveform&);
    std::vector<unsigned char> artwork (const std::string& key) const;
    Status saveArtwork (const std::string& key, const std::vector<unsigned char>&);

    std::int64_t bytes() const;
    void trimTo (std::int64_t bytes);           // forgets the stems that haven't been used for longest

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
