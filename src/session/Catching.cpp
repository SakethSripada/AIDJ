#include "SessionImpl.h"
#include "session/audio/SoundFileWriter.h"
#include <algorithm>
#include <cmath>
#include <filesystem>

/** Makes a sample out of what a deck plays. */
namespace spritz::session
{
namespace
{
namespace fs = std::filesystem;

std::string textOf (const fs::path& p)
{
    const auto text = p.u8string();
    return { text.begin(), text.end() };
}

/** The first name that isn't taken, without anything that a file system objects to. */
fs::path freeFile (const fs::path& folder, std::string name)
{
    for (auto& c : name) if ((unsigned char) c < 32 || std::string_view ("/\\:*?\"<>|").find (c) != std::string_view::npos) c = '-';
    for (int number = 1;; ++number)
    {
        const auto full = name + (number > 1 ? " " + std::to_string (number) : "") + ".flac";
        const auto file = folder / std::u8string (full.begin(), full.end());
        std::error_code problem;
        if (! fs::exists (file, problem)) return file;
    }
}

/** The names of files count bytes, and half a character is none. */
std::string shortened (std::string text, std::size_t most)
{
    if (text.size() <= most) return text;
    while (most > 0 && ((unsigned char) text[most] & 0xc0) == 0x80) --most;
    text.resize (most);
    return text;
}
}

Status Session::Impl::catchLoop (int deck, int slot)
{
    if (options.libraryFile.empty() || options.libraryFile == ":memory:") return Error { "There is no folder for samples" };
    const auto status = booth->status (deck);
    if (status.track == nullptr || status.track->analysis == nullptr || ! status.track->analysis->grid.isValid()) return Error { "This deck has nothing with a beat to catch" };

    const auto picture = engine.snapshot();
    const auto& playing = picture.decks[(std::size_t) deck];
    const bool isLooping = playing.loopBeats > 0;
    const double beats = isLooping ? playing.loopBeats : booth::beatsOf (status.loopPower);
    // Without a loop, what has just been heard is meant.
    const double start = isLooping ? playing.loopStart : std::max (0.0, std::floor (playing.beat + 0.1) - beats);

    const auto sound = sounds.find (status.track->id);
    if (sound == nullptr) return Error { "The track is still loading" };

    const auto& grid = status.track->analysis->grid;
    const double rate = options.engine.sampleRate;
    const auto first = (Frame) std::llround (grid.secondsAt (start) * rate), last = (Frame) std::llround (grid.secondsAt (start + beats) * rate);
    if (last <= first) return Error { "The loop is too short to catch" };

    std::error_code problem;
    const auto folder = fs::path (std::u8string (options.libraryFile.begin(), options.libraryFile.end())).parent_path() / "Samples";
    fs::create_directories (folder, problem);

    SamplePad pad;
    pad.name = shortened (status.track->title.empty() ? "Loop" : status.track->title, 60);
    pad.sound = textOf (freeFile (folder, pad.name));
    pad.beats = beats;
    pad.mode = SamplePad::Mode::loop;
    auto writer = SoundFileWriter::create (pad.sound, rate);
    if (! writer) return writer.error();

    constexpr int block = 4096;
    std::vector<float> left (block), right (block), l (block), r (block);
    for (Frame at = first; at < last; at += block)
    {
        const int count = (int) std::min<Frame> (block, last - at);
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        for (int stem = 0; stem < sound->stems(); ++stem)
        {
            // Stems that are muted stay out of it, which is how a voice alone or a beat alone gets onto a pad.
            const float gain = sound->stems() == numStems ? picture.value (engine::stemGain (deck, (Stem) stem)) : 1.0f;
            sound->read (stem, at, std::span (l).first ((std::size_t) count), std::span (r).first ((std::size_t) count));
            for (int n = 0; n < count; ++n)
            {
                left[(std::size_t) n] += gain * l[(std::size_t) n];
                right[(std::size_t) n] += gain * r[(std::size_t) n];
            }
        }
        if (const auto written = (*writer)->write (left.data(), right.data(), count); ! written) return written;
    }
    if (const auto finished = (*writer)->finish(); ! finished) return finished;
    pads.put (slot, std::move (pad));
    return Ok {};
}
}
