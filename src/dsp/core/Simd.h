#pragma once

#include <cstdint>

#if defined (__SSE2__) || defined (_M_X64)
 #define DAW_SIMD_SSE 1
 #include <emmintrin.h>
#elif defined (__aarch64__) || defined (_M_ARM64)
 #define DAW_SIMD_NEON 1
 #include <arm_neon.h>
#else
 #error "spritz_dsp needs SSE2 or 64-bit NEON"
#endif

// MSVC has no macro for FMA, but its /arch:AVX2 includes it.
#if defined (__AVX2__) && (defined (__FMA__) || defined (_MSC_VER))
 #define DAW_SIMD_AVX2 1
 #include <immintrin.h>
 #define DAW_SIMD_NAMESPACE simd_avx2
#else
 #define DAW_SIMD_NAMESPACE simd_base
#endif

/** Four- and eight-lane vectors. The baseline is SSE2 on x86-64 and NEON on 64-bit ARM, which
    every supported machine has. A file compiled for AVX2 gets the same types with wider
    registers underneath.

    The types live in a namespace named after the instruction set. Without that, the linker
    could merge an inline function from an AVX2 file into code that runs on older machines. */
namespace spritz::dsp::inline DAW_SIMD_NAMESPACE
{
struct Int4
{
   #if DAW_SIMD_SSE
    __m128i v;

    static Int4 all (std::uint32_t x)                           { return { _mm_set1_epi32 ((int) x) }; }
    static Int4 load (const std::uint32_t* p)                   { return { _mm_loadu_si128 ((const __m128i*) p) }; }
    void store (std::int32_t* p) const                          { _mm_storeu_si128 ((__m128i*) p, v); }

    friend Int4 operator+ (Int4 a, Int4 b)                      { return { _mm_add_epi32 (a.v, b.v) }; }
    friend Int4 operator<< (Int4 a, int bits)                   { return { _mm_sll_epi32 (a.v, _mm_cvtsi32_si128 (bits)) }; }

    /** Shifts in zeros. */
    friend Int4 operator>> (Int4 a, int bits)                   { return { _mm_srl_epi32 (a.v, _mm_cvtsi32_si128 (bits)) }; }
   #else
    uint32x4_t v;

    static Int4 all (std::uint32_t x)                           { return { vdupq_n_u32 (x) }; }
    static Int4 load (const std::uint32_t* p)                   { return { vld1q_u32 (p) }; }
    void store (std::int32_t* p) const                          { vst1q_s32 (p, vreinterpretq_s32_u32 (v)); }

    friend Int4 operator+ (Int4 a, Int4 b)                      { return { vaddq_u32 (a.v, b.v) }; }
    friend Int4 operator<< (Int4 a, int bits)                   { return { vshlq_u32 (a.v, vdupq_n_s32 (bits)) }; }
    friend Int4 operator>> (Int4 a, int bits)                   { return { vshlq_u32 (a.v, vdupq_n_s32 (-bits)) }; }
   #endif
};

struct Float4
{
   #if DAW_SIMD_SSE
    __m128 v;

    Float4() = default;
    Float4 (__m128 x) : v (x) {}
    Float4 (float x) : v (_mm_set1_ps (x)) {}
    Float4 (float a, float b, float c, float d) : v (_mm_setr_ps (a, b, c, d)) {}

    static Float4 load (const float* p)                         { return _mm_loadu_ps (p); }
    void store (float* p) const                                 { _mm_storeu_ps (p, v); }

    /** These touch two floats and the first two lanes. The other lanes load as zero. */
    static Float4 loadPair (const float* p)                     { return _mm_loadl_pi (_mm_setzero_ps(), reinterpret_cast<const __m64*> (p)); }
    void storePair (float* p) const                             { _mm_storel_pi (reinterpret_cast<__m64*> (p), v); }

    friend Float4 operator+ (Float4 a, Float4 b)                { return _mm_add_ps (a.v, b.v); }
    friend Float4 operator- (Float4 a, Float4 b)                { return _mm_sub_ps (a.v, b.v); }
    friend Float4 operator* (Float4 a, Float4 b)                { return _mm_mul_ps (a.v, b.v); }
    friend Float4 operator/ (Float4 a, Float4 b)                { return _mm_div_ps (a.v, b.v); }

    friend Float4 min (Float4 a, Float4 b)                      { return _mm_min_ps (a.v, b.v); }
    friend Float4 max (Float4 a, Float4 b)                      { return _mm_max_ps (a.v, b.v); }
    friend Float4 abs (Float4 a)                                { return _mm_andnot_ps (_mm_set1_ps (-0.0f), a.v); }
    friend Float4 copySign (Float4 magnitude, Float4 sign)
    {
        const __m128 bit = _mm_set1_ps (-0.0f);
        return _mm_or_ps (_mm_andnot_ps (bit, magnitude.v), _mm_and_ps (bit, sign.v));
    }

    /** x where a < b, otherwise y. */
    friend Float4 whereLess (Float4 a, Float4 b, Float4 x, Float4 y)
    {
        const __m128 mask = _mm_cmplt_ps (a.v, b.v);
        return _mm_or_ps (_mm_and_ps (mask, x.v), _mm_andnot_ps (mask, y.v));
    }

    /** 1 / sqrt (a) for a > 0, with a relative error below 3e-7. */
    friend Float4 inverseSqrt (Float4 a)
    {
        const Float4 r = _mm_rsqrt_ps (a.v);
        return r * (Float4 (1.5f) - Float4 (0.5f) * a * r * r);
    }

    /** The first two lanes of a, then the first two of b. */
    friend Float4 lowHalves (Float4 a, Float4 b)                { return _mm_movelh_ps (a.v, b.v); }
    friend Float4 highHalves (Float4 a, Float4 b)               { return _mm_movehl_ps (b.v, a.v); }

    /** Turns { a0 a1 a2 a3 } and { b0 b1 b2 b3 } into { a0 b0 a1 b1 } and { a2 b2 a3 b3 }. */
    friend Float4 interleaveLow (Float4 a, Float4 b)            { return _mm_unpacklo_ps (a.v, b.v); }
    friend Float4 interleaveHigh (Float4 a, Float4 b)           { return _mm_unpackhi_ps (a.v, b.v); }

    static Float4 fromInt (Int4 a)                              { return _mm_cvtepi32_ps (a.v); }
    friend Int4 truncate (Float4 a)                             { return { _mm_cvttps_epi32 (a.v) }; }

    friend void transpose (Float4& a, Float4& b, Float4& c, Float4& d)
    {
        _MM_TRANSPOSE4_PS (a.v, b.v, c.v, d.v);
    }
   #else
    float32x4_t v;

    Float4() = default;
    Float4 (float32x4_t x) : v (x) {}
    Float4 (float x) : v (vdupq_n_f32 (x)) {}
    Float4 (float a, float b, float c, float d)                 { const float x[] { a, b, c, d }; v = vld1q_f32 (x); }

    static Float4 load (const float* p)                         { return vld1q_f32 (p); }
    void store (float* p) const                                 { vst1q_f32 (p, v); }

    static Float4 loadPair (const float* p)                     { return vcombine_f32 (vld1_f32 (p), vdup_n_f32 (0)); }
    void storePair (float* p) const                             { vst1_f32 (p, vget_low_f32 (v)); }

    friend Float4 operator+ (Float4 a, Float4 b)                { return vaddq_f32 (a.v, b.v); }
    friend Float4 operator- (Float4 a, Float4 b)                { return vsubq_f32 (a.v, b.v); }
    friend Float4 operator* (Float4 a, Float4 b)                { return vmulq_f32 (a.v, b.v); }
    friend Float4 operator/ (Float4 a, Float4 b)                { return vdivq_f32 (a.v, b.v); }

    friend Float4 min (Float4 a, Float4 b)                      { return vminq_f32 (a.v, b.v); }
    friend Float4 max (Float4 a, Float4 b)                      { return vmaxq_f32 (a.v, b.v); }
    friend Float4 abs (Float4 a)                                { return vabsq_f32 (a.v); }
    friend Float4 copySign (Float4 magnitude, Float4 sign)      { return vbslq_f32 (vdupq_n_u32 (0x80000000u), sign.v, magnitude.v); }

    /** x where a < b, otherwise y. */
    friend Float4 whereLess (Float4 a, Float4 b, Float4 x, Float4 y)
    {
        return vbslq_f32 (vcltq_f32 (a.v, b.v), x.v, y.v);
    }

    /** 1 / sqrt (a) for a > 0, with a relative error below 3e-7. */
    friend Float4 inverseSqrt (Float4 a)
    {
        float32x4_t r = vrsqrteq_f32 (a.v);
        r = vmulq_f32 (r, vrsqrtsq_f32 (vmulq_f32 (a.v, r), r));
        r = vmulq_f32 (r, vrsqrtsq_f32 (vmulq_f32 (a.v, r), r));
        return r;
    }

    friend Float4 lowHalves (Float4 a, Float4 b)                { return vcombine_f32 (vget_low_f32 (a.v), vget_low_f32 (b.v)); }
    friend Float4 highHalves (Float4 a, Float4 b)               { return vcombine_f32 (vget_high_f32 (a.v), vget_high_f32 (b.v)); }
    friend Float4 interleaveLow (Float4 a, Float4 b)            { return vzip1q_f32 (a.v, b.v); }
    friend Float4 interleaveHigh (Float4 a, Float4 b)           { return vzip2q_f32 (a.v, b.v); }

    static Float4 fromInt (Int4 a)                              { return vcvtq_f32_s32 (vreinterpretq_s32_u32 (a.v)); }
    friend Int4 truncate (Float4 a)                             { return { vreinterpretq_u32_s32 (vcvtq_s32_f32 (a.v)) }; }

    friend void transpose (Float4& a, Float4& b, Float4& c, Float4& d)
    {
        const float32x4x2_t ab = vtrnq_f32 (a.v, b.v), cd = vtrnq_f32 (c.v, d.v);
        a = vcombine_f32 (vget_low_f32 (ab.val[0]), vget_low_f32 (cd.val[0]));
        b = vcombine_f32 (vget_low_f32 (ab.val[1]), vget_low_f32 (cd.val[1]));
        c = vcombine_f32 (vget_high_f32 (ab.val[0]), vget_high_f32 (cd.val[0]));
        d = vcombine_f32 (vget_high_f32 (ab.val[1]), vget_high_f32 (cd.val[1]));
    }
   #endif

    Float4& operator+= (Float4 b)                               { return *this = *this + b; }
};

inline float maxLane (Float4 a)
{
    float lanes[4];
    a.store (lanes);
    const float low = lanes[0] > lanes[1] ? lanes[0] : lanes[1];
    const float high = lanes[2] > lanes[3] ? lanes[2] : lanes[3];
    return low > high ? low : high;
}

#if DAW_SIMD_AVX2
struct Int8
{
    __m256i v;

    static Int8 all (std::uint32_t x)                           { return { _mm256_set1_epi32 ((int) x) }; }
    static Int8 load (const std::uint32_t* p)                   { return { _mm256_loadu_si256 ((const __m256i*) p) }; }
    void store (std::int32_t* p) const                          { _mm256_storeu_si256 ((__m256i*) p, v); }

    friend Int8 operator+ (Int8 a, Int8 b)                      { return { _mm256_add_epi32 (a.v, b.v) }; }
    friend Int8 operator<< (Int8 a, int bits)                   { return { _mm256_sll_epi32 (a.v, _mm_cvtsi32_si128 (bits)) }; }
    friend Int8 operator>> (Int8 a, int bits)                   { return { _mm256_srl_epi32 (a.v, _mm_cvtsi32_si128 (bits)) }; }
};

struct Float8
{
    __m256 v;

    Float8() = default;
    Float8 (__m256 x) : v (x) {}
    Float8 (float x) : v (_mm256_set1_ps (x)) {}
    Float8 (Float4 low, Float4 high) : v (_mm256_insertf128_ps (_mm256_castps128_ps256 (low.v), high.v, 1)) {}

    static Float8 load (const float* p)                         { return _mm256_loadu_ps (p); }
    void store (float* p) const                                 { _mm256_storeu_ps (p, v); }
    Float4 low() const                                          { return _mm256_castps256_ps128 (v); }
    Float4 high() const                                         { return _mm256_extractf128_ps (v, 1); }

    friend Float8 operator+ (Float8 a, Float8 b)                { return _mm256_add_ps (a.v, b.v); }
    friend Float8 operator- (Float8 a, Float8 b)                { return _mm256_sub_ps (a.v, b.v); }
    friend Float8 operator* (Float8 a, Float8 b)                { return _mm256_mul_ps (a.v, b.v); }
    friend Float8 operator/ (Float8 a, Float8 b)                { return _mm256_div_ps (a.v, b.v); }
    friend Float8 mulAdd (Float8 a, Float8 b, Float8 c)         { return _mm256_fmadd_ps (a.v, b.v, c.v); }
    friend Float8 min (Float8 a, Float8 b)                      { return _mm256_min_ps (a.v, b.v); }
    friend Float8 max (Float8 a, Float8 b)                      { return _mm256_max_ps (a.v, b.v); }
    friend Float8 abs (Float8 a)                                { return _mm256_andnot_ps (_mm256_set1_ps (-0.0f), a.v); }
    friend Float8 copySign (Float8 magnitude, Float8 sign)      { return _mm256_or_ps (abs (magnitude).v, _mm256_and_ps (sign.v, _mm256_set1_ps (-0.0f))); }
    friend Float8 whereLess (Float8 a, Float8 b, Float8 x, Float8 y)
    {
        return _mm256_blendv_ps (y.v, x.v, _mm256_cmp_ps (a.v, b.v, _CMP_LT_OQ));
    }

    friend Float8 inverseSqrt (Float8 a)
    {
        const Float8 r = _mm256_rsqrt_ps (a.v);
        return r * (Float8 (1.5f) - Float8 (0.5f) * a * r * r);
    }

    static Float8 fromInt (Int8 a)                              { return _mm256_cvtepi32_ps (a.v); }
    friend Int8 truncate (Float8 a)                             { return { _mm256_cvttps_epi32 (a.v) }; }
};
#else
struct Int8
{
    Int4 a, b;

    static Int8 all (std::uint32_t x)                           { return { Int4::all (x), Int4::all (x) }; }
    static Int8 load (const std::uint32_t* p)                   { return { Int4::load (p), Int4::load (p + 4) }; }
    void store (std::int32_t* p) const                          { a.store (p); b.store (p + 4); }

    friend Int8 operator+ (Int8 x, Int8 y)                      { return { x.a + y.a, x.b + y.b }; }
    friend Int8 operator<< (Int8 x, int bits)                   { return { x.a << bits, x.b << bits }; }
    friend Int8 operator>> (Int8 x, int bits)                   { return { x.a >> bits, x.b >> bits }; }
};

struct Float8
{
    Float4 a, b;

    Float8() = default;
    Float8 (float x) : a (x), b (x) {}
    Float8 (Float4 low, Float4 high) : a (low), b (high) {}

    static Float8 load (const float* p)                         { return { Float4::load (p), Float4::load (p + 4) }; }
    void store (float* p) const                                 { a.store (p); b.store (p + 4); }
    Float4 low() const                                          { return a; }
    Float4 high() const                                         { return b; }

    friend Float8 operator+ (Float8 x, Float8 y)                { return { x.a + y.a, x.b + y.b }; }
    friend Float8 operator- (Float8 x, Float8 y)                { return { x.a - y.a, x.b - y.b }; }
    friend Float8 operator* (Float8 x, Float8 y)                { return { x.a * y.a, x.b * y.b }; }
    friend Float8 operator/ (Float8 x, Float8 y)                { return { x.a / y.a, x.b / y.b }; }
    friend Float8 mulAdd (Float8 x, Float8 y, Float8 z)         { return x * y + z; }
    friend Float8 min (Float8 x, Float8 y)                      { return { min (x.a, y.a), min (x.b, y.b) }; }
    friend Float8 max (Float8 x, Float8 y)                      { return { max (x.a, y.a), max (x.b, y.b) }; }
    friend Float8 abs (Float8 x)                                { return { abs (x.a), abs (x.b) }; }
    friend Float8 copySign (Float8 x, Float8 sign)              { return { copySign (x.a, sign.a), copySign (x.b, sign.b) }; }
    friend Float8 whereLess (Float8 p, Float8 q, Float8 x, Float8 y)
    {
        return { whereLess (p.a, q.a, x.a, y.a), whereLess (p.b, q.b, x.b, y.b) };
    }

    friend Float8 inverseSqrt (Float8 x)                        { return { inverseSqrt (x.a), inverseSqrt (x.b) }; }
    static Float8 fromInt (Int8 x)                              { return { Float4::fromInt (x.a), Float4::fromInt (x.b) }; }
    friend Int8 truncate (Float8 x)                             { return { truncate (x.a), truncate (x.b) }; }
};
#endif

/** Reads four neighboring values from each of eight places, turned so that column k holds
    the k-th value of every place. */
struct Columns
{
    Float8 c0, c1, c2, c3;
};

inline Columns loadColumns (const float* data, const std::int32_t* index)
{
    const auto row = [&] (int i) { return Float4::load (data + index[i]); };

   #if DAW_SIMD_AVX2
    const __m256 r04 = Float8 (row (0), row (4)).v, r15 = Float8 (row (1), row (5)).v;
    const __m256 r26 = Float8 (row (2), row (6)).v, r37 = Float8 (row (3), row (7)).v;
    const __m256 a = _mm256_unpacklo_ps (r04, r15), b = _mm256_unpackhi_ps (r04, r15);
    const __m256 c = _mm256_unpacklo_ps (r26, r37), d = _mm256_unpackhi_ps (r26, r37);
    const auto lowPairs = [] (__m256 x, __m256 y)   { return _mm256_castpd_ps (_mm256_unpacklo_pd (_mm256_castps_pd (x), _mm256_castps_pd (y))); };
    const auto highPairs = [] (__m256 x, __m256 y)  { return _mm256_castpd_ps (_mm256_unpackhi_pd (_mm256_castps_pd (x), _mm256_castps_pd (y))); };
    return { lowPairs (a, c), highPairs (a, c), lowPairs (b, d), highPairs (b, d) };
   #else
    Float4 a = row (0), b = row (1), c = row (2), d = row (3);
    Float4 e = row (4), f = row (5), g = row (6), h = row (7);
    transpose (a, b, c, d);
    transpose (e, f, g, h);
    return { { a, e }, { b, f }, { c, g }, { d, h } };
   #endif
}

inline Float8 clamp (Float8 x, Float8 low, Float8 high)         { return min (max (x, low), high); }

/** Correct for |x| below 2^31. */
inline Float8 floor (Float8 x)
{
    const Float8 whole = Float8::fromInt (truncate (x));
    return whole - whereLess (x, whole, 1.0f, 0.0f);
}

/** Wraps into [0, 1]. The upper bound is included because of rounding. */
inline Float8 fraction (Float8 x)                               { return x - floor (x); }

/** sin (2 pi x) for any x, with an absolute error below 5e-7. */
inline Float8 sinCycles (Float8 x)
{
    // Folded into a quarter cycle either side of zero, where a short odd polynomial is enough.
    const Float8 centered = x - floor (x + 0.5f);
    const Float8 magnitude = abs (centered);
    const Float8 folded = copySign (min (magnitude, Float8 (0.5f) - magnitude), centered);
    const Float8 t = folded * folded;
    Float8 y = mulAdd (t, 39.53670193f, -76.54978177f);
    y = mulAdd (t, y, 81.60100405f);
    y = mulAdd (t, y, -41.34165503f);
    y = mulAdd (t, y, 6.28318516f);
    return folded * y;
}

/** atan (x) with an absolute error below 1e-6. */
inline Float8 atan (Float8 x)
{
    const Float8 magnitude = abs (x);
    const Float8 reduced = min (magnitude, 1.0f) / max (magnitude, 1.0f);
    const Float8 t = reduced * reduced;
    Float8 y = mulAdd (t, 0.00681173f, -0.03360402f);
    y = mulAdd (t, y, 0.07962343f);
    y = mulAdd (t, y, -0.13233328f);
    y = mulAdd (t, y, 0.19807812f);
    y = mulAdd (t, y, -0.33317368f);
    y = reduced * mulAdd (t, y, 0.99999611f);
    return copySign (whereLess (1.0f, magnitude, Float8 (1.57079633f) - y, y), x);
}
}
