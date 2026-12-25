#pragma once

#include <memory>
#include <new>
#include <vector>

namespace spritz::dsp
{
/** Allocates memory aligned for SIMD. */
template <typename T>
struct AlignedAllocator
{
    using value_type = T;
    static constexpr std::align_val_t alignment { 64 };

    AlignedAllocator() = default;
    template <typename U> AlignedAllocator (const AlignedAllocator<U>&) {}

    T* allocate (std::size_t n)                 { return static_cast<T*> (::operator new (n * sizeof (T), alignment)); }
    void deallocate (T* p, std::size_t)         { ::operator delete (p, alignment); }
    bool operator== (const AlignedAllocator&) const = default;
};

using AlignedVector = std::vector<float, AlignedAllocator<float>>;

/** A real Fourier transform. Every pointer must be 16-byte aligned, as AlignedVector is.

    Ordered spectra hold size/2 complex numbers as (re, im) pairs, with the real Nyquist
    value in place of the imaginary part of DC. Unordered spectra are faster and only good
    for multiplyAdd() and inverseUnordered(). */
class Fft
{
public:
    /** Allocates. The size must be a power of two, at least 32. */
    explicit Fft (int size);
    ~Fft();
    Fft (Fft&&) noexcept;
    Fft& operator= (Fft&&) noexcept;

    int size() const                            { return length; }

    void forward (const float* time, float* spectrum);
    void forwardUnordered (const float* time, float* spectrum);

    /** Scaled so that a forward and an inverse transform give back the input. */
    void inverse (const float* spectrum, float* time);
    void inverseUnordered (const float* spectrum, float* time);

    /** sum += a * b, for unordered spectra. */
    void multiplyAdd (const float* a, const float* b, float* sum) const;

private:
    struct Setup;
    std::unique_ptr<Setup> setup;
    AlignedVector work;
    int length;

    void normalize (float* time) const;
};
}
