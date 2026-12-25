#include "ContentKey.h"
#include "FlacWriter.h"
#include "analysis/Analyzer.h"
#include "analysis/files/InputFile.h"
#include "media/RamPcm.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <future>
#include <iterator>
#include <list>
#include <locale>
#include <mutex>
#include <shared_mutex>
#include <system_error>

/** One folder for each track, two levels deep because some systems are slow with thousands of entries:

        3f/3f81...c2/waveform, artwork, stems/about, stems/drums.flac and so on

    Everything is written under "unfinished" first and then moved to its place in one step, so whatever is in its
    place is whole, even if the program was ended in the middle. */
namespace spritz::analysis
{
namespace fs = std::filesystem;

namespace
{
std::vector<unsigned char> contentOf (const fs::path& path)
{
    std::ifstream file (path, std::ios::binary);
    if (! file) return {};
    return { std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>() };
}

/** Keys become names of folders. */
bool isKey (const std::string& key)
{
    return key.size() >= 8 && key.size() <= 128 && std::all_of (key.begin(), key.end(), [] (unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); });
}

std::int64_t sizeOf (const fs::path& folder)
{
    std::int64_t sum = 0;
    std::error_code problem;

    for (fs::recursive_directory_iterator at (folder, fs::directory_options::skip_permission_denied, problem), end; ! problem && at != end; at.increment (problem))
    {
        std::error_code ignored;
        if (at->is_regular_file (ignored)) sum += (std::int64_t) at->file_size (ignored);
    }

    return sum;
}

std::string stemFile (std::size_t stem)     { return std::string (stemNames[stem]) + ".flac"; }

/** What the FLAC files can't say. The scale is that of RamPcm, because stems can be louder than full scale. */
struct AboutStems
{
    std::int64_t frames = 0;
    double scale = 0;

    static std::optional<AboutStems> read (const fs::path& path)
    {
        std::ifstream file (path);
        file.imbue (std::locale::classic());
        AboutStems about;
        std::string framesWord, scaleWord;
        file >> framesWord >> about.frames >> scaleWord >> about.scale;
        return file && framesWord == "frames" && scaleWord == "scale" && about.frames > 0 && about.scale > 0 ? std::optional (about) : std::nullopt;
    }

    bool write (const fs::path& path) const
    {
        std::ofstream file (path);
        file.imbue (std::locale::classic());
        file.precision (17);
        file << "frames " << frames << "\nscale " << scale << "\n";
        file.close();
        return (bool) file;
    }
};
}

struct Cache::Impl
{
    static constexpr std::size_t waveformsInMemory = 48;

    fs::path root;
    std::atomic<unsigned> counter { 0 };
    std::string session = std::to_string (std::chrono::system_clock::now().time_since_epoch().count());
    mutable std::shared_mutex stemsInUse;               // alone while stems are being replaced or deleted

    std::mutex memory;
    std::list<std::pair<std::string, std::shared_ptr<const Waveform>>> recent;     // latest first

    fs::path unfinished() const                         { return root / "unfinished"; }
    fs::path folderOf (const std::string& key) const    { return root / key.substr (0, 2) / key; }

    fs::path newTemporary()
    {
        std::error_code ignored;
        fs::create_directories (unfinished(), ignored);
        return unfinished() / (session + "-" + std::to_string (counter++));
    }

    /** What an earlier run left behind. Another copy of the program may be busy there right now. */
    void removeLeftovers()
    {
        std::error_code problem;
        const auto old = fs::file_time_type::clock::now() - std::chrono::hours (24);
        std::vector<fs::path> found;

        for (fs::directory_iterator at (unfinished(), problem), end; ! problem && at != end; at.increment (problem))
        {
            std::error_code ignored;
            if (at->last_write_time (ignored) < old && ! ignored) found.push_back (at->path());
        }

        for (const auto& path : found) fs::remove_all (path, problem);
    }

    Status saveFile (const std::string& key, const char* name, std::span<const unsigned char> bytes)
    {
        if (! isKey (key)) return Error { "The track couldn't be read, so nothing can be stored for it." };

        const auto temporary = newTemporary();
        std::ofstream file (temporary, std::ios::binary);
        file.write (reinterpret_cast<const char*> (bytes.data()), (std::streamsize) bytes.size());
        file.close();

        std::error_code problem;
        if (file) fs::create_directories (folderOf (key), problem);
        if (file && ! problem) fs::rename (temporary, folderOf (key) / name, problem);
        if (file && ! problem) return Ok {};

        std::error_code ignored;
        fs::remove (temporary, ignored);
        return Error { "The disk is full or can't be written to, so what was found out about the track isn't kept." };
    }

    void remember (const std::string& key, std::shared_ptr<const Waveform> wave)
    {
        const std::scoped_lock lock (memory);
        recent.remove_if ([&] (const auto& entry) { return entry.first == key; });
        recent.emplace_front (key, std::move (wave));
        if (recent.size() > waveformsInMemory) recent.pop_back();
    }

    std::shared_ptr<const Waveform> remembered (const std::string& key)
    {
        const std::scoped_lock lock (memory);
        const auto found = std::find_if (recent.begin(), recent.end(), [&] (const auto& entry) { return entry.first == key; });
        if (found == recent.end()) return {};
        recent.splice (recent.begin(), recent, found);
        return found->second;
    }
};

Cache::Cache (std::string folder) : impl (std::make_unique<Impl>())
{
    impl->root = toPath (folder);
    impl->removeLeftovers();
}

Cache::~Cache() = default;

std::string Cache::keyOf (const std::string& file)      { return contentKey (file); }

bool Cache::hasStems (const std::string& key) const
{
    std::error_code ignored;
    return isKey (key) && fs::exists (impl->folderOf (key) / "stems" / "about", ignored);
}

std::optional<Stems> Cache::loadStems (const std::string& key) const
{
    if (! hasStems (key)) return {};

    const std::shared_lock lock (impl->stemsInUse);
    const auto folder = impl->folderOf (key) / "stems";
    const auto about = AboutStems::read (folder / "about");
    if (! about) return {};

    // Someone may be waiting for this track, so all at once.
    std::array<std::future<Result<Audio>>, numStems> readers;
    for (std::size_t s = 0; s < readers.size(); ++s)
    {
        const auto name = (folder / stemFile (s)).u8string();
        readers[s] = std::async (std::launch::async, [path = std::string (name.begin(), name.end()), about]
        {
            auto stem = decode (path);
            const auto gain = (float) (about->scale * 32768.0);
            if (stem && gain != 1.0f)
                for (auto& channel : stem->channels)
                    for (auto& x : channel) x *= gain;
            return stem;
        });
    }

    std::optional<Stems> stems (std::in_place);
    bool isWhole = true;

    for (std::size_t s = 0; s < readers.size(); ++s)
    {
        auto stem = readers[s].get();
        isWhole = isWhole && stem && (std::int64_t) stem->frames() == about->frames;
        if (isWhole) (*stems)[s] = std::move (*stem);
    }

    if (! isWhole) return {};

    // trimTo goes by this. The time of reading that systems keep is often switched off.
    std::error_code ignored;
    fs::last_write_time (folder / "about", fs::file_time_type::clock::now(), ignored);
    return stems;
}

Status Cache::saveStems (const std::string& key, const Stems& stems)
{
    if (! isKey (key)) return Error { "The track couldn't be read, so its stems can't be stored." };

    std::array<RamPcm::Stereo, numStems> spans;
    for (std::size_t s = 0; s < stems.size(); ++s) spans[s] = { stems[s].channels[0], stems[s].channels[1] };

    const auto samples = RamPcm::make (spans);
    if (! samples) return samples.error();
    if ((*samples)->frames() == 0) return Error { "The stems are empty." };

    const auto temporary = impl->newTemporary(), target = impl->folderOf (key) / "stems";
    std::error_code problem, ignored;
    fs::create_directories (temporary, problem);

    std::array<std::future<Status>, numStems> writers;
    for (std::size_t s = 0; s < writers.size(); ++s)
        writers[s] = std::async (std::launch::async, [&, s]
        {
            return writeFlac (temporary / stemFile (s), (*samples)->samples ((int) s, 0), (*samples)->samples ((int) s, 1), (unsigned) std::lround (stems[s].sampleRate));
        });

    Status result = Ok {};
    for (auto& writer : writers)
        if (auto status = writer.get(); ! status) result = status;

    if (result && ! AboutStems { (*samples)->frames(), (double) (*samples)->scale() }.write (temporary / "about")) problem = std::make_error_code (std::errc::io_error);

    if (result && ! problem)
    {
        const std::unique_lock lock (impl->stemsInUse);
        fs::create_directories (target.parent_path(), problem);
        const auto old = impl->newTemporary();
        fs::rename (target, old, ignored);              // if there were some
        if (! problem) fs::rename (temporary, target, problem);
        fs::remove_all (old, ignored);
    }

    fs::remove_all (temporary, ignored);
    if (result && problem) return Error { "The disk is full or can't be written to, so the stems weren't stored." };
    return result;
}

std::shared_ptr<const Waveform> Cache::waveform (const std::string& key) const
{
    if (! isKey (key)) return {};
    if (auto wave = impl->remembered (key)) return wave;

    auto wave = unpackWaveform (contentOf (impl->folderOf (key) / "waveform"));
    if (! wave) return {};
    auto shared = std::make_shared<const Waveform> (std::move (*wave));
    impl->remember (key, shared);
    return shared;
}

Status Cache::saveWaveform (const std::string& key, const Waveform& wave)
{
    auto status = impl->saveFile (key, "waveform", pack (wave));
    if (isKey (key)) impl->remember (key, std::make_shared<const Waveform> (wave));     // the window can draw it anyway
    return status;
}

std::vector<unsigned char> Cache::artwork (const std::string& key) const
{
    if (! isKey (key)) return {};
    return contentOf (impl->folderOf (key) / "artwork");
}

Status Cache::saveArtwork (const std::string& key, const std::vector<unsigned char>& picture)
{
    return impl->saveFile (key, "artwork", picture);
}

std::int64_t Cache::bytes() const       { return sizeOf (impl->root); }

void Cache::trimTo (std::int64_t wanted)
{
    struct Entry { fs::path folder; fs::file_time_type used; };
    std::vector<Entry> entries;
    std::error_code problem;

    for (fs::recursive_directory_iterator at (impl->root, fs::directory_options::skip_permission_denied, problem), end; ! problem && at != end; at.increment (problem))
    {
        if (at->path().filename() == "unfinished") at.disable_recursion_pending();
        if (at->path().filename() != "stems") continue;
        std::error_code unknown;
        const auto used = fs::last_write_time (at->path() / "about", unknown);
        entries.push_back ({ at->path(), unknown ? fs::file_time_type::min() : used });
        at.disable_recursion_pending();
    }

    std::sort (entries.begin(), entries.end(), [] (auto& a, auto& b) { return a.used < b.used; });
    auto left = bytes();

    for (const auto& entry : entries)
    {
        if (left <= wanted) break;
        left -= sizeOf (entry.folder);

        const auto temporary = impl->newTemporary();
        std::error_code failed, ignored;
        const std::unique_lock lock (impl->stemsInUse);
        fs::rename (entry.folder, temporary, failed);   // in one step, too
        fs::remove_all (failed ? entry.folder : temporary, ignored);
    }
}
}
