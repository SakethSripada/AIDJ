#include "Machine.h"
#include <cstddef>

#if defined (_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#elif defined (__APPLE__)
    #include <pthread.h>
    #include <sys/sysctl.h>
#else
    #include <sys/resource.h>
    #include <sys/syscall.h>
    #include <unistd.h>
#endif

namespace spritz::session
{
namespace
{
constexpr std::int64_t assumed = 8LL << 30;
}

std::int64_t memoryBytes()
{
   #if defined (_WIN32)
    MEMORYSTATUSEX status {};
    status.dwLength = sizeof (status);
    return GlobalMemoryStatusEx (&status) ? (std::int64_t) status.ullTotalPhys : assumed;
   #elif defined (__APPLE__)
    std::int64_t bytes = 0;
    std::size_t size = sizeof (bytes);
    return sysctlbyname ("hw.memsize", &bytes, &size, nullptr, 0) == 0 ? bytes : assumed;
   #else
    const auto pages = sysconf (_SC_PHYS_PAGES), pageSize = sysconf (_SC_PAGESIZE);
    return pages > 0 && pageSize > 0 ? (std::int64_t) pages * pageSize : assumed;
   #endif
}

void lowerPriority()
{
   #if defined (_WIN32)
    SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_LOWEST);
   #elif defined (__APPLE__)
    pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
   #else
    // On Linux this holds for one thread, whatever the standard says.
    (void) setpriority (PRIO_PROCESS, (id_t) syscall (SYS_gettid), 10);
   #endif
}
}
