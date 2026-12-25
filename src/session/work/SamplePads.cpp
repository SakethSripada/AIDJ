#include "SamplePads.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace spritz::session
{
namespace
{
namespace fs = std::filesystem;
using Json = nlohmann::json;

constexpr std::array<const char*, 3> modes { "once", "loop", "hold" };

/** The sounds that come with the program, so that what belongs together lies together: hits on the pads of the left
    deck, and what leads up or down on those of the right. */
constexpr std::array<const char*, SamplePads::count> usualSounds { "impact", "impact deep", "crash", "clap big", "air horn", "siren", "sub drop", "vinyl stop",
                                                                   "riser 4", "riser 8", "riser 16", "sweep up", "sweep down", "downlifter 4", "downlifter 8", "clap" };

fs::path pathOf (const std::string& text)       { return std::u8string (text.begin(), text.end()); }

SamplePad padFrom (const Json& j)
{
    SamplePad pad;
    pad.sound = j.value ("sound", "");
    pad.name = j.value ("name", pad.sound);
    pad.beats = std::clamp (j.value ("beats", 0.0), 0.0, 512.0);
    pad.gain = std::clamp (j.value ("gain", 1.0f), 0.0f, 4.0f);
    const auto mode = std::find (modes.begin(), modes.end(), j.value ("mode", "once"));
    if (mode != modes.end()) pad.mode = (SamplePad::Mode) (mode - modes.begin());
    return pad;
}
}

SamplePads::SamplePads (engine::Engine& e, SampleBank& b, Workers& w, std::string f) : engine (e), bank (b), workers (w), file (std::move (f))
{
    const std::lock_guard lock (mutex);
    list = usual();
    read();
    for (int slot = 0; slot < count; ++slot) if (! list[(std::size_t) slot].sound.empty()) load (slot);
}

SamplePads::List SamplePads::usual() const
{
    List result;
    for (int slot = 0; slot < count; ++slot)
    {
        auto& pad = result[(std::size_t) slot];
        if (! bank.has (usualSounds[(std::size_t) slot])) continue;
        pad.sound = usualSounds[(std::size_t) slot];
        pad.name = pad.sound;
        pad.name[0] = (char) (pad.name[0] - 'a' + 'A');
        pad.beats = bank.beatsOf (pad.sound);
    }
    return result;
}

SamplePads::List SamplePads::pads() const
{
    const std::lock_guard lock (mutex);
    return list;
}

void SamplePads::put (int slot, SamplePad pad)
{
    if (slot < 0 || slot >= count) return;
    const std::lock_guard lock (mutex);
    auto& there = list[(std::size_t) slot];
    if (pad.sound != there.sound && pad.beats <= 0) pad.beats = bank.beatsOf (pad.sound);
    const bool isSameSound = pad.sound == there.sound && pad.beats == there.beats && there.isReady;
    pad.isReady = isSameSound;
    pad.problem.clear();
    there = std::move (pad);
    if (! isSameSound) load (slot);
    write();
    ++changes;
}

void SamplePads::reset()
{
    const std::lock_guard lock (mutex);
    list = usual();
    for (int slot = 0; slot < count; ++slot) load (slot);
    write();
    ++changes;
}

/** Reading takes a moment, and in the meantime the pad may have been given something else. */
void SamplePads::load (int slot)
{
    const int number = ++loads[(std::size_t) slot];
    const auto pad = list[(std::size_t) slot];
    if (pad.sound.empty())
    {
        engine.loadSample (slot, nullptr, 0);
        return;
    }

    workers.post ([this, slot, number, pad]
    {
        const auto sound = bank.open (pad.sound);
        const std::lock_guard lock (mutex);
        if (loads[(std::size_t) slot] != number) return;
        auto& there = list[(std::size_t) slot];
        if (sound) engine.loadSample (slot, *sound, there.beats);
        there.isReady = (bool) sound;
        there.problem = sound ? "" : sound.error().message;
        ++changes;
    });
}

bool SamplePads::press (int slot)
{
    if (slot < 0 || slot >= count) return false;
    const std::lock_guard lock (mutex);
    const auto& pad = list[(std::size_t) slot];
    if (! pad.isReady) return false;

    const auto number = (std::uint8_t) slot;
    const bool plays = (engine.snapshot().samplesPlaying >> slot & 1u) != 0;
    if (pad.mode == SamplePad::Mode::loop && plays) return engine.send ({ engine::StopSample { number } });
    isHeld[(std::size_t) slot] = pad.mode == SamplePad::Mode::hold;
    return engine.send ({ engine::PlaySample { number, pad.gain, pad.mode != SamplePad::Mode::once, pad.beats > 0 } });
}

void SamplePads::release (int slot)
{
    if (slot < 0 || slot >= count) return;
    const std::lock_guard lock (mutex);
    if (std::exchange (isHeld[(std::size_t) slot], false)) (void) engine.send ({ engine::StopSample { (std::uint8_t) slot } });
}

void SamplePads::stopAll()
{
    const std::lock_guard lock (mutex);
    for (int slot = 0; slot < count; ++slot) (void) engine.send ({ engine::StopSample { (std::uint8_t) slot } });
}

//==============================================================================
void SamplePads::read()
{
    if (file.empty()) return;
    std::ifstream in (pathOf (file));
    if (! in) return;
    const auto kept = Json::parse (in, nullptr, false);
    if (! kept.is_array()) return;
    for (std::size_t slot = 0; slot < std::min (kept.size(), list.size()); ++slot)
    {
        // A file that somebody has written in by hand can hold anything.
        try { list[slot] = padFrom (kept[slot]); }
        catch (const Json::exception&) {}
    }
}

void SamplePads::write() const
{
    if (file.empty()) return;
    auto kept = Json::array();
    for (auto& pad : list) kept.push_back ({ { "sound", pad.sound }, { "name", pad.name }, { "beats", pad.beats }, { "gain", pad.gain }, { "mode", modes[(std::size_t) pad.mode] } });

    // Beside the old one first, so that a crash in the middle leaves one of them whole.
    const auto target = pathOf (file);
    auto fresh = target;
    fresh += ".new";
    { std::ofstream out (fresh); out << kept.dump (2, ' ', false, Json::error_handler_t::replace) << "\n"; if (! out) return; }
    std::error_code problem;
    fs::rename (fresh, target, problem);
}
}
