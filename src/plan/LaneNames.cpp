#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include "plan/Words.h"
#include <algorithm>
#include <array>
#include <numeric>

namespace spritz::plan
{
namespace
{
using Unit = engine::ParamInfo::Unit;
using enum engine::DeckParam;

struct Alias
{
    std::string_view name;
    engine::DeckParam param;
};

/** What people and models write. The first name of a parameter is the one that is printed. */
constexpr std::array aliases {
    Alias { "vol", fader },             Alias { "volume", fader },      Alias { "fader", fader },
    Alias { "drums", drums },           Alias { "drum", drums },        Alias { "bass", bass },
    Alias { "melody", melody },         Alias { "other", melody },      Alias { "harmony", melody },
    Alias { "vocals", vocals },         Alias { "vocal", vocals },
    Alias { "low", low },               Alias { "lows", low },
    Alias { "mid", mid },               Alias { "mids", mid },
    Alias { "high", high },             Alias { "highs", high },        Alias { "hi", high },
    Alias { "highpass", highPass },     Alias { "filter", highPass },   Alias { "hpf", highPass },
    Alias { "lowpass", lowPass },       Alias { "lpf", lowPass },
    Alias { "key", semitones },
};

constexpr std::array onlyInPlans {
    engine::ParamInfo { "loop", "Loop", 0, 256, 0, Unit::beats, 0, "Beats that repeat from where the track is" },
    engine::ParamInfo { "shift", "Shift", -64, 64, 0, Unit::beats, 0, "Beats before (less than 0) or after its usual place, as with cue pads. It only jumps, and 0 is back in place" },
    engine::ParamInfo { "platter", "Platter", -4, 4, 1, Unit::percent, 0, "Speed of the record, without key lock" },
    engine::ParamInfo { "tempo", "Tempo", 20, 400, 120, Unit::beats, 0, "Beats per minute of the set" },
};

std::string plainName (std::string_view name)
{
    auto result = dsp::lowerCase (dsp::trimmed (name));
    std::erase_if (result, [] (char c) { return c == '-' || c == '_' || c == ' '; });
    return result;
}

int distance (std::string_view a, std::string_view b)
{
    std::vector<int> row (b.size() + 1);
    std::iota (row.begin(), row.end(), 0);

    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        int diagonal = row[0];
        row[0] = (int) i;

        for (std::size_t j = 1; j <= b.size(); ++j)
        {
            const int changed = diagonal + (a[i - 1] == b[j - 1] ? 0 : 1);
            diagonal = row[j];
            row[j] = std::min ({ row[j] + 1, row[j - 1] + 1, changed });
        }
    }

    return row.back();
}
}

std::optional<engine::ParamId> findParam (std::string_view name)
{
    if (const auto exact = engine::findDeckParam (0, dsp::trimmed (name))) return exact;
    const auto plain = plainName (name);

    for (const auto& a : aliases)
        if (a.name == plain)
            return engine::deckParam (0, a.param);

    for (const auto& info : engine::deckParameters())
        if (plainName (info.id) == plain)
            return engine::findDeckParam (0, info.id);

    return {};
}

std::string_view printedName (engine::ParamId id)
{
    if (! id.isMaster())
        for (const auto& a : aliases)
            if (id.index == (std::uint8_t) a.param)
                return a.name;

    return engine::infoFor (id).id;
}

const engine::ParamInfo* findLaneInfo (std::string_view name)
{
    const auto plain = plainName (name);

    for (const auto& info : onlyInPlans)
        if (info.id == plain)
            return &info;

    const auto id = findParam (name);
    return id ? &engine::infoFor (*id) : nullptr;
}

std::string_view printedLaneName (std::string_view name)
{
    if (const auto id = findParam (name)) return printedName (*id);
    const auto* info = findLaneInfo (name);
    return info != nullptr ? info->id : name;
}

std::string nearestLaneName (std::string_view name)
{
    const auto plain = plainName (name);
    std::string_view best;
    int bestDistance = std::max (2, (int) plain.size() / 2) + 1;

    const auto consider = [&] (std::string_view candidate, std::string_view printed)
    {
        // Somebody who writes "voc" or "reverb size" means the name that begins the same way.
        const bool isStart = plain.size() >= 2 && (candidate.starts_with (plain) || plain.starts_with (candidate));
        const int d = isStart ? 0 : distance (plain, candidate);
        if (d < bestDistance) { bestDistance = d; best = printed; }
    };

    for (const auto& a : aliases)                       consider (a.name, printedName (engine::deckParam (0, a.param)));
    for (const auto& info : onlyInPlans)                consider (info.id, info.id);
    for (const auto& info : engine::deckParameters())   consider (info.id, info.id);
    return std::string (best);
}
}
