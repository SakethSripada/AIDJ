#include "Allocations.h"
#include <algorithm>
#include <cstdlib>
#include <new>
#ifdef _WIN32
 #include <malloc.h>
#endif

namespace
{
thread_local bool countAllocations = false;
thread_local int allocationCount = 0;

void* allocate (std::size_t size, std::size_t alignment = __STDCPP_DEFAULT_NEW_ALIGNMENT__)
{
    if (countAllocations)
        ++allocationCount;

    const auto rounded = (std::max<std::size_t> (size, 1) + alignment - 1) / alignment * alignment;
   #ifdef _WIN32
    void* p = _aligned_malloc (rounded, alignment);
   #else
    void* p = std::aligned_alloc (alignment, rounded);
   #endif

    if (p == nullptr)
        throw std::bad_alloc();

    return p;
}

void release (void* p) noexcept
{
    if (countAllocations && p != nullptr)
        ++allocationCount;

   #ifdef _WIN32
    _aligned_free (p);
   #else
    std::free (p);
   #endif
}
}

void* operator new (std::size_t n)                                          { return allocate (n); }
void* operator new[] (std::size_t n)                                        { return allocate (n); }
void* operator new (std::size_t n, std::align_val_t a)                      { return allocate (n, (std::size_t) a); }
void* operator new[] (std::size_t n, std::align_val_t a)                    { return allocate (n, (std::size_t) a); }
// These call the ones above, except with a sanitizer. Sorting uses them.
void* operator new (std::size_t n, const std::nothrow_t&) noexcept          { try { return allocate (n); } catch (...) { return nullptr; } }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept        { try { return allocate (n); } catch (...) { return nullptr; } }
void operator delete (void* p) noexcept                                     { release (p); }
void operator delete[] (void* p) noexcept                                   { release (p); }
void operator delete (void* p, std::size_t) noexcept                        { release (p); }
void operator delete[] (void* p, std::size_t) noexcept                      { release (p); }
void operator delete (void* p, std::align_val_t) noexcept                   { release (p); }
void operator delete[] (void* p, std::align_val_t) noexcept                 { release (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept      { release (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept    { release (p); }

int spritz::test::allocationsIn (const std::function<void()>& work)
{
    allocationCount = 0;
    countAllocations = true;
    work();
    countAllocations = false;
    return allocationCount;
}
