#include "Relaunch.h"
#include <juce_core/juce_core.h>
#include <chrono>

#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <csignal>
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace spritz::app
{
namespace
{
constexpr auto leastRun = std::chrono::seconds (30);
const auto startedAt = std::chrono::steady_clock::now();

bool hasRunLongEnough()                         { return std::chrono::steady_clock::now() - startedAt > leastRun; }

#if JUCE_WINDOWS
std::wstring commandLine;

LONG WINAPI crashed (EXCEPTION_POINTERS*)
{
    if (hasRunLongEnough())
    {
        STARTUPINFOW startup {};
        startup.cb = sizeof (startup);
        PROCESS_INFORMATION process {};
        CreateProcessW (nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process);
    }
    return EXCEPTION_CONTINUE_SEARCH;           // Windows writes its report
}
#else
// Everything is made ready before, because in a crashed program not even memory can be had.
std::string program;
#if JUCE_MAC
std::string bundle;
#endif

void crashed (int number)
{
    std::signal (number, SIG_DFL);
    if (hasRunLongEnough() && fork() == 0)
    {
        // The old one still has the sound card, the socket and the lock that keeps a second program away.
        for (int file = 3; file < 1024; ++file) close (file);
        sleep (1);
       #if JUCE_MAC
        execl ("/usr/bin/open", "open", "-n", bundle.c_str(), "--args", afterCrash, static_cast<char*> (nullptr));
       #endif
        execl (program.c_str(), program.c_str(), afterCrash, static_cast<char*> (nullptr));
        _exit (1);
    }
    raise (number);                             // the system writes its report
}
#endif
}

void relaunchAfterCrash()
{
    const auto file = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
   #if JUCE_WINDOWS
    commandLine = ("\"" + file.getFullPathName() + "\" " + afterCrash).toWideCharPointer();
    SetUnhandledExceptionFilter (crashed);
   #else
    program = file.getFullPathName().toStdString();
   #if JUCE_MAC
    bundle = juce::File::getSpecialLocation (juce::File::currentApplicationFile).getFullPathName().toStdString();
   #endif
    for (const int number : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT }) std::signal (number, crashed);
   #endif
}
}
