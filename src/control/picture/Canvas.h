#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace spritz::control
{
struct Color { std::uint8_t r = 0, g = 0, b = 0; };

/** From one color to another; 0 is the first. */
Color between (Color, Color, double amount);

/** A small picture to draw charts on, made for the eyes of models: flat colors, sharp edges, letters with
    whole pixels. Whatever lies outside is left out. */
class Canvas
{
public:
    Canvas (int width, int height, Color background);

    int width() const           { return w; }
    int height() const          { return h; }
    Color at (int x, int y) const;

    void fill (int x, int y, int width, int height, Color, double opacity = 1);
    void frame (int x, int y, int width, int height, Color, int thickness = 1);
    void line (double x1, double y1, double x2, double y2, Color, double thickness = 2);

    static constexpr int letterWidth = 6, letterHeight = 7;    // before scaling, with the gap between two letters

    /** ASCII only; anything else becomes a question mark. */
    void text (int x, int y, std::string_view, Color, int scale = 2);
    static int widthOf (std::string_view text, int scale = 2)   { return (int) text.size() * letterWidth * scale; }

    std::string png() const;

private:
    int w, h;
    std::vector<std::uint8_t> pixels;           // RGB, row by row

    void blend (int x, int y, Color, double opacity);
};
}
