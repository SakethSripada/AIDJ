#pragma once

#include <cstdint>

#if defined (__SSE__) || defined (_M_X64)
 #include <xmmintrin.h>
#endif

namespace spritz::dsp
{
/** Flushes denormal numbers to zero for the lifetime of the object. */
class ScopedNoDenormals
{
public:
   #if defined (__SSE__) || defined (_M_X64)
    ScopedNoDenormals() noexcept : previous (_mm_getcsr())  { _mm_setcsr (previous | 0x8040); }
    ~ScopedNoDenormals() noexcept                           { _mm_setcsr (previous); }
   #elif defined (__aarch64__)
    ScopedNoDenormals() noexcept
    {
        asm volatile ("mrs %0, fpcr" : "=r" (previous));
        asm volatile ("msr fpcr, %0" : : "r" (previous | (1ull << 24)));
    }
    ~ScopedNoDenormals() noexcept                           { asm volatile ("msr fpcr, %0" : : "r" (previous)); }
   #endif

    ScopedNoDenormals (const ScopedNoDenormals&) = delete;
    ScopedNoDenormals& operator= (const ScopedNoDenormals&) = delete;

private:
   #if defined (__SSE__) || defined (_M_X64)
    unsigned int previous;
   #elif defined (__aarch64__)
    std::uint64_t previous;
   #endif
};
}
