#include "Fft.h"
#include <pffft/pffft.h>
#include <stdexcept>

namespace spritz::dsp
{
struct Fft::Setup
{
    explicit Setup (int size) : handle (pffft_new_setup (size, PFFFT_REAL))
    {
        if (handle == nullptr)
            throw std::invalid_argument ("unsupported FFT size");
    }

    ~Setup()                                    { pffft_destroy_setup (handle); }
    Setup (const Setup&) = delete;
    Setup& operator= (const Setup&) = delete;

    PFFFT_Setup* handle;
};

Fft::Fft (int size)
    : setup (std::make_unique<Setup> (size)), work ((std::size_t) size), length (size)
{
}

Fft::~Fft() = default;
Fft::Fft (Fft&&) noexcept = default;
Fft& Fft::operator= (Fft&&) noexcept = default;

void Fft::forward (const float* time, float* spectrum)
{
    pffft_transform_ordered (setup->handle, time, spectrum, work.data(), PFFFT_FORWARD);
}

void Fft::forwardUnordered (const float* time, float* spectrum)
{
    pffft_transform (setup->handle, time, spectrum, work.data(), PFFFT_FORWARD);
}

void Fft::inverse (const float* spectrum, float* time)
{
    pffft_transform_ordered (setup->handle, spectrum, time, work.data(), PFFFT_BACKWARD);
    normalize (time);
}

void Fft::inverseUnordered (const float* spectrum, float* time)
{
    pffft_transform (setup->handle, spectrum, time, work.data(), PFFFT_BACKWARD);
    normalize (time);
}

void Fft::multiplyAdd (const float* a, const float* b, float* sum) const
{
    pffft_zconvolve_accumulate (setup->handle, a, b, sum, 1.0f);
}

void Fft::normalize (float* time) const
{
    const float scale = 1.0f / (float) length;

    for (int i = 0; i < length; ++i)
        time[i] *= scale;
}
}
