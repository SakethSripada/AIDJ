#include "Canvas.h"
#include "control/picture/Font.h"
#include <algorithm>
#include <cmath>

#if defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
 #pragma GCC diagnostic ignored "-Wunused-function"
#elif defined (_MSC_VER)
 #pragma warning (push, 0)
#endif
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#if defined (__GNUC__)
 #pragma GCC diagnostic pop
#elif defined (_MSC_VER)
 #pragma warning (pop)
#endif

namespace spritz::control
{
Color between (Color a, Color b, double amount)
{
    const auto mix = [t = std::clamp (amount, 0.0, 1.0)] (std::uint8_t x, std::uint8_t y) { return (std::uint8_t) std::lround (x + (y - x) * t); };
    return { mix (a.r, b.r), mix (a.g, b.g), mix (a.b, b.b) };
}

Canvas::Canvas (int width, int height, Color background) : w (width), h (height), pixels ((std::size_t) (width * height * 3))
{
    fill (0, 0, w, h, background);
}

Color Canvas::at (int x, int y) const
{
    const auto* p = pixels.data() + (y * w + x) * 3;
    return { p[0], p[1], p[2] };
}

void Canvas::blend (int x, int y, Color c, double opacity)
{
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const auto mixed = opacity >= 1 ? c : between (at (x, y), c, opacity);
    auto* p = pixels.data() + (y * w + x) * 3;
    p[0] = mixed.r;
    p[1] = mixed.g;
    p[2] = mixed.b;
}

void Canvas::fill (int x, int y, int width, int height, Color c, double opacity)
{
    for (int row = std::max (0, y); row < std::min (h, y + height); ++row)
        for (int column = std::max (0, x); column < std::min (w, x + width); ++column)
            blend (column, row, c, opacity);
}

void Canvas::frame (int x, int y, int width, int height, Color c, int t)
{
    fill (x, y, width, t, c);
    fill (x, y + height - t, width, t, c);
    fill (x, y, t, height, c);
    fill (x + width - t, y, t, height, c);
}

void Canvas::line (double x1, double y1, double x2, double y2, Color c, double thickness)
{
    // Every pixel near the line, as opaque as it is covered.
    const auto r = thickness / 2 + 1;
    const auto dx = x2 - x1, dy = y2 - y1, length = dx * dx + dy * dy;

    for (int y = (int) std::floor (std::min (y1, y2) - r); y <= (int) std::ceil (std::max (y1, y2) + r); ++y)
        for (int x = (int) std::floor (std::min (x1, x2) - r); x <= (int) std::ceil (std::max (x1, x2) + r); ++x)
        {
            const auto t = length > 0 ? std::clamp (((x - x1) * dx + (y - y1) * dy) / length, 0.0, 1.0) : 0.0;
            const auto distance = std::hypot (x - x1 - t * dx, y - y1 - t * dy);
            if (const auto cover = thickness / 2 + 0.5 - distance; cover > 0) blend (x, y, c, std::min (1.0, cover));
        }
}

void Canvas::text (int x, int y, std::string_view words, Color c, int scale)
{
    for (const char letter : words)
    {
        const auto index = letter >= ' ' && letter <= '~' ? letter - ' ' : '?' - ' ';
        for (int column = 0; column < 5; ++column)
            for (int row = 0; row < letterHeight; ++row)
                if ((letters[(std::size_t) index][(std::size_t) column] >> row) & 1) fill (x + column * scale, y + row * scale, scale, scale, c);
        x += letterWidth * scale;
    }
}

std::string Canvas::png() const
{
    std::string file;
    stbi_write_png_to_func ([] (void* context, void* data, int size) { static_cast<std::string*> (context)->append (static_cast<const char*> (data), (std::size_t) size); },
                            &file, w, h, 3, pixels.data(), w * 3);
    return file;
}
}
