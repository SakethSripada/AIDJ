#pragma once

#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
 #define DAW_DOUBLE2_SSE 1
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define DAW_DOUBLE2_NEON 1
#endif

namespace spritz::dsp
{
/** Two doubles processed together, normally the left and right channel. */
struct Double2
{
   #if DAW_DOUBLE2_SSE
    using Native = __m128d;
    Double2() : v (_mm_setzero_pd()) {}
    Double2 (Native n) : v (n) {}
    Double2 (double both) : v (_mm_set1_pd (both)) {}
    Double2 (double first, double second) : v (_mm_set_pd (second, first)) {}

    double first() const                                { return _mm_cvtsd_f64 (v); }
    double second() const                               { return _mm_cvtsd_f64 (_mm_unpackhi_pd (v, v)); }
    Double2 swapped() const                             { return _mm_shuffle_pd (v, v, 1); }

    friend Double2 operator+ (Double2 a, Double2 b)     { return _mm_add_pd (a.v, b.v); }
    friend Double2 operator- (Double2 a, Double2 b)     { return _mm_sub_pd (a.v, b.v); }
    friend Double2 operator* (Double2 a, Double2 b)     { return _mm_mul_pd (a.v, b.v); }
    friend Double2 operator/ (Double2 a, Double2 b)     { return _mm_div_pd (a.v, b.v); }
    friend Double2 min (Double2 a, Double2 b)           { return _mm_min_pd (a.v, b.v); }
    friend Double2 max (Double2 a, Double2 b)           { return _mm_max_pd (a.v, b.v); }
    friend Double2 abs (Double2 a)                      { return _mm_andnot_pd (_mm_set1_pd (-0.0), a.v); }
    friend Double2 sqrt (Double2 a)                     { return _mm_sqrt_pd (a.v); }
   #elif DAW_DOUBLE2_NEON
    using Native = float64x2_t;
    Double2() : v (vdupq_n_f64 (0.0)) {}
    Double2 (Native n) : v (n) {}
    Double2 (double both) : v (vdupq_n_f64 (both)) {}
    Double2 (double first, double second) : v (vsetq_lane_f64 (second, vdupq_n_f64 (first), 1)) {}

    double first() const                                { return vgetq_lane_f64 (v, 0); }
    double second() const                               { return vgetq_lane_f64 (v, 1); }
    Double2 swapped() const                             { return vextq_f64 (v, v, 1); }

    friend Double2 operator+ (Double2 a, Double2 b)     { return vaddq_f64 (a.v, b.v); }
    friend Double2 operator- (Double2 a, Double2 b)     { return vsubq_f64 (a.v, b.v); }
    friend Double2 operator* (Double2 a, Double2 b)     { return vmulq_f64 (a.v, b.v); }
    friend Double2 operator/ (Double2 a, Double2 b)     { return vdivq_f64 (a.v, b.v); }
    friend Double2 min (Double2 a, Double2 b)           { return vminq_f64 (a.v, b.v); }
    friend Double2 max (Double2 a, Double2 b)           { return vmaxq_f64 (a.v, b.v); }
    friend Double2 abs (Double2 a)                      { return vabsq_f64 (a.v); }
    friend Double2 sqrt (Double2 a)                     { return vsqrtq_f64 (a.v); }
   #else
    #error "Double2 needs SSE2 or 64-bit NEON"
   #endif

    Double2& operator+= (Double2 other)                 { return *this = *this + other; }
    Double2& operator-= (Double2 other)                 { return *this = *this - other; }
    Double2& operator*= (Double2 other)                 { return *this = *this * other; }

    Native v;
};

/** Turns (left, right) into (mid, side), and back again: the rotation is its own inverse. */
inline Double2 rotateMidSide (Double2 x)
{
    constexpr double scale = 0.70710678118654752;
    const Double2 swapped = x.swapped();
    return (Double2 (x.first(), -x.second()) + swapped) * scale;
}

/** Exactly one or the other at the ends, so a full mix and a bypass are bit for bit right. */
inline Double2 blend (Double2 from, Double2 to, float amount)
{
    return amount <= 0.0f ? from : amount >= 1.0f ? to : from + (to - from) * (double) amount;
}
}
