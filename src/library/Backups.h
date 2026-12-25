#pragma once

#include <atomic>
#include <string>
#include <thread>

namespace spritz::library
{
/** Copies of the library in a folder "Backups" next to it, one for each of the last days on which it was
    changed. They are made when it is opened, in the background. */
class Backups
{
public:
    static constexpr int numKept = 7;

    /** `file` has to exist. Does nothing if today's copy is there or nothing has changed since the last one. */
    explicit Backups (std::string file);
    ~Backups();

    /** Waits for the copy that is being made. */
    void finish();

    static std::string folderFor (const std::string& file);

    /** A copy made right away, before the file is changed for a new version of the program. */
    static void makeNow (const std::string& file, const std::string& note);

private:
    std::atomic<bool> isStopping { false };
    std::thread worker;
};
}
