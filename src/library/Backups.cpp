#include "Backups.h"
#include "Files.h"
#include "Schema.h"
#include <SQLiteCpp/Statement.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sqlite3.h>
#include <vector>

namespace spritz::library
{
namespace
{
namespace fs = std::filesystem;

std::string today()
{
    const std::chrono::year_month_day date { std::chrono::floor<std::chrono::days> (std::chrono::system_clock::now()) };
    char text[16] {};
    std::snprintf (text, sizeof text, "%04d-%02u-%02u", (int) date.year(), (unsigned) date.month(), (unsigned) date.day());
    return text;
}

/** Oldest first: their names are that of the library and the date. */
std::vector<fs::path> copiesIn (const fs::path& folder, const std::string& library)
{
    std::vector<fs::path> copies;
    std::error_code problem;
    for (fs::directory_iterator at (folder, problem), end; ! problem && at != end; at.increment (problem))
        if (at->path().extension() == ".spritzdjlibrary" && fromPath (at->path().filename()).starts_with (library + " ")) copies.push_back (at->path());
    std::sort (copies.begin(), copies.end());
    return copies;
}

fs::file_time_type lastChange (const fs::path& file)
{
    std::error_code problem;
    auto time = fs::last_write_time (file, problem);
    auto log = file;
    log += "-wal";
    if (const auto logTime = fs::last_write_time (log, problem); ! problem && fs::file_size (log, problem) > 0) time = std::max (time, logTime);
    return time;
}

/** Under another name first, so that an unfinished copy is never taken for a good one. */
void copyTo (const std::string& file, const fs::path& target, const std::atomic<bool>* isStopping)
{
    std::error_code ignored;
    fs::create_directories (target.parent_path(), ignored);
    auto unfinished = target;
    unfinished += ".part";
    fs::remove (unfinished, ignored);

    // VACUUM INTO copies one consistent state while others go on writing, and leaves out what is empty.
    auto database = connect (file, true);
    if (isStopping != nullptr)
        sqlite3_progress_handler (database.getHandle(), 10000, [] (void* flag) { return ((const std::atomic<bool>*) flag)->load() ? 1 : 0; }, (void*) isStopping);
    SQLite::Statement copy (database, "VACUUM INTO ?");
    copy.bind (1, fromPath (unfinished));
    copy.exec();
    fs::rename (unfinished, target);
}
}

std::string Backups::folderFor (const std::string& file)
{
    return fromPath (toPath (file).parent_path() / "Backups");
}

void Backups::makeNow (const std::string& file, const std::string& note)
{
    copyTo (file, toPath (folderFor (file)) / toPath (fileStem (file) + " " + today() + " " + note + ".spritzdjlibrary"), nullptr);
}

Backups::Backups (std::string file)
{
    const auto folder = toPath (folderFor (file));
    const auto name = fileStem (file);
    const auto copies = copiesIn (folder, name);
    const auto target = folder / (name + " " + today() + ".spritzdjlibrary");

    std::error_code problem;
    if (fs::exists (target, problem)) return;
    if (! copies.empty() && fs::last_write_time (copies.back(), problem) >= lastChange (toPath (file))) return;

    worker = std::thread ([this, file = std::move (file), folder, name, target]
    {
        try
        {
            copyTo (file, target, &isStopping);
            const auto all = copiesIn (folder, name);
            std::error_code ignored;
            for (std::size_t i = 0; i + numKept < all.size(); ++i) fs::remove (all[i], ignored);
        }
        catch (const std::exception&)
        {
            // Closing the library stops a copy, and a full disk prevents one. The next start tries again.
        }
    });
}

Backups::~Backups()
{
    isStopping = true;
    finish();
}

void Backups::finish()
{
    if (worker.joinable()) worker.join();
}
}
