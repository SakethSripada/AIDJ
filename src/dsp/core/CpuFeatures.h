#pragma once

#if defined (_MSC_VER) && defined (_M_X64)
 #include <immintrin.h>
 #include <intrin.h>
#endif

namespace spritz::dsp
{
/** True when both the processor and the operating system support AVX2 and FMA. */
inline bool hasAvx2()
{
   #if defined (_MSC_VER) && defined (_M_X64)
    static const bool result = []
    {
        int info[4];
        __cpuidex (info, 1, 0);
        const bool savesRegisters = (info[2] & (1 << 27)) != 0 && (_xgetbv (0) & 6) == 6;
        const bool hasFma = (info[2] & (1 << 12)) != 0;
        __cpuidex (info, 7, 0);
        return savesRegisters && hasFma && (info[1] & (1 << 5)) != 0;
    }();
    return result;
   #elif defined (__x86_64__)
    static const bool result = __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma");
    return result;
   #else
    return false;
   #endif
}
}
