#include "Codec.h"
#include "Bytes.h"
#include <algorithm>
#include <cmath>

namespace spritz::library
{
namespace
{
constexpr std::uint8_t analysisFormat = 1, cueFormat = 1, gridFormat = 1;
constexpr float energySteps = 4096;
constexpr std::uint8_t noKey = 0xff;

void writeEnergy (ByteWriter& to, float energy)
{
    to.number16 ((std::uint16_t) std::lround (std::clamp (std::isfinite (energy) ? energy : 0.0f, 0.0f, 15.9f) * energySteps));
}

float readEnergy (ByteReader& from)             { return (float) from.number16() / energySteps; }

std::uint8_t toByte (float value)               { return (std::uint8_t) std::lround (std::clamp (std::isfinite (value) ? value : 0.0f, 0.0f, 1.0f) * 255); }

void writeGrid (ByteWriter& to, const BeatGrid& grid)
{
    to.count ((std::uint64_t) std::max (1, grid.beatsPerBar));
    const auto anchors = grid.isValid() ? grid.points() : std::span<const BeatGrid::Anchor>();
    to.count (anchors.size());
    for (auto& a : anchors) { to.real (a.beat); to.real (a.seconds); }
}

BeatGrid readGrid (ByteReader& from)
{
    const auto beatsPerBar = (int) std::clamp<std::uint64_t> (from.count(), 1, 32);
    std::vector<BeatGrid::Anchor> anchors (from.countOf (16));
    for (auto& a : anchors) { a.beat = from.real(); a.seconds = from.real(); }

    auto grid = anchors.empty() ? BeatGrid() : BeatGrid::fromAnchors (std::move (anchors));
    grid.beatsPerBar = beatsPerBar;
    return grid;
}
}

Bytes pack (const TrackAnalysis& a)
{
    ByteWriter to;
    to.bytes.reserve (1024);
    to.byte (analysisFormat);
    to.count ((std::uint64_t) std::max (0, a.version));
    to.real (a.seconds);
    writeGrid (to, a.grid);
    to.single (a.gridConfidence);
    to.byte (a.key ? (std::uint8_t) (a.key->tonic | (a.key->isMinor ? 0x10 : 0)) : noKey);
    for (const auto value : { a.keyConfidence, a.tuningCents, a.loudness, a.integratedLoudness, a.truePeak, a.energy }) to.single (value);
    to.integer (a.bars);
    to.real (a.audibleStart);
    to.real (a.audibleEnd);

    to.count (a.sections.size());
    for (auto& s : a.sections)
    {
        to.byte ((std::uint8_t) s.kind);
        to.integer (s.bar);
        to.integer (s.bars);
        to.single (s.energy);
        to.byte ((std::uint8_t) ((s.hasDrums ? 1 : 0) | (s.hasBass ? 2 : 0) | (s.hasVocals ? 4 : 0)));
        to.single (s.confidence);
    }

    to.count (a.phrases.size());
    for (int before = 0; const auto bar : a.phrases) { to.integer (bar - before); before = bar; }

    to.count (a.barEnergy.size());
    for (const auto energy : a.barEnergy) writeEnergy (to, energy);

    to.byte (a.stemActivityIsEstimated ? 1 : 0);
    to.count (a.stemActivity.size());
    for (auto& row : a.stemActivity)
    {
        to.count (row.size());
        for (const auto value : row) to.byte (toByte (value));
    }

    to.count (a.vocals.size());
    for (auto& span : a.vocals) { to.single ((float) span.start); to.single ((float) span.end); }
    return std::move (to.bytes);
}

std::shared_ptr<const TrackAnalysis> unpackAnalysis (std::span<const unsigned char> data)
{
    ByteReader from (data);
    if (from.byte() != analysisFormat) return nullptr;

    auto result = std::make_shared<TrackAnalysis>();
    auto& a = *result;
    a.version = (int) from.count();
    a.seconds = from.real();
    a.grid = readGrid (from);
    a.gridConfidence = from.single();
    if (const auto key = from.byte(); key != noKey) a.key = Key { (key & 0x0f) % 12, (key & 0x10) != 0 };
    for (auto* value : { &a.keyConfidence, &a.tuningCents, &a.loudness, &a.integratedLoudness, &a.truePeak, &a.energy }) *value = from.single();
    a.bars = (int) from.integer();
    a.audibleStart = from.real();
    a.audibleEnd = from.real();

    a.sections.resize (from.countOf (12));
    for (auto& s : a.sections)
    {
        s.kind = (Section::Kind) std::min<int> (from.byte(), (int) Section::Kind::outro);
        s.bar = (int) from.integer();
        s.bars = (int) from.integer();
        s.energy = from.single();
        const auto parts = from.byte();
        s.hasDrums = (parts & 1) != 0;
        s.hasBass = (parts & 2) != 0;
        s.hasVocals = (parts & 4) != 0;
        s.confidence = from.single();
    }

    a.phrases.resize (from.countOf (1));
    for (int before = 0; auto& bar : a.phrases) before = bar = before + (int) from.integer();

    a.barEnergy.resize (from.countOf (2));
    for (auto& energy : a.barEnergy) energy = readEnergy (from);

    a.stemActivityIsEstimated = from.byte() != 0;
    a.stemActivity.resize (from.countOf (1));
    for (auto& row : a.stemActivity)
    {
        row.resize (from.countOf (1));
        for (auto& value : row) value = (float) from.byte() / 255.0f;
    }

    a.vocals.resize (from.countOf (8));
    for (auto& span : a.vocals) { span.start = from.single(); span.end = from.single(); }
    return from.failed ? nullptr : result;
}

Bytes pack (const std::vector<Cue>& cues)
{
    if (cues.empty()) return {};

    ByteWriter to;
    to.byte (cueFormat);
    to.count (cues.size());
    for (auto& cue : cues)
    {
        to.integer (cue.slot);
        to.real (cue.seconds);
        to.real (cue.loopSeconds);
        to.number32 (cue.color);
        to.text (cue.name);
    }
    return std::move (to.bytes);
}

std::vector<Cue> unpackCues (std::span<const unsigned char> data)
{
    ByteReader from (data);
    if (data.empty() || from.byte() != cueFormat) return {};

    std::vector<Cue> cues (from.countOf (22));
    for (auto& cue : cues)
    {
        cue.slot = (int) from.integer();
        cue.seconds = from.real();
        cue.loopSeconds = from.real();
        cue.color = from.number32();
        cue.name = from.text();
    }
    return from.failed ? std::vector<Cue>() : cues;
}

Bytes pack (const BeatGrid& grid)
{
    if (! grid.isValid()) return {};
    ByteWriter to;
    to.byte (gridFormat);
    writeGrid (to, grid);
    return std::move (to.bytes);
}

BeatGrid unpackGrid (std::span<const unsigned char> data)
{
    ByteReader from (data);
    if (data.empty() || from.byte() != gridFormat) return {};
    auto grid = readGrid (from);
    return from.failed ? BeatGrid() : grid;
}
}
