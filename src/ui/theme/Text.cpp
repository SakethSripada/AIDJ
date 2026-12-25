#include "Text.h"
#include <BinaryData.h>
#include <array>
#include <unordered_map>

namespace spritz::ui
{
namespace
{
struct Style { float size, weight, width; };

constexpr std::array<Style, 9> styles {{ { 22, 500, 100 }, { 20, 600, 100 }, { 17, 500, 100 }, { 15, 600, 100 },
                                         { 12, 400, 100 }, { 12, 600, 100 }, { 11, 500, 100 }, { 10, 400, 100 }, { 10, 600, 100 } }};
constexpr float condensedWidth = 85.0f, narrowestCut = 24.0f;

struct Key
{
    juce::String text;
    int style = 0, limit = 0;       // limit 0: as is; 1: condensed; more: condensed and cut to this width

    bool operator== (const Key&) const = default;
};

struct KeyHash
{
    std::size_t operator() (const Key& k) const { return (std::size_t) k.text.hash() * 31 + (std::size_t) (k.style * 4096 + k.limit); }
};

struct Line { juce::GlyphArrangement glyphs; float width = 0; };

/** Freed with JUCE, because typefaces can't outlive it. */
class Typography final : private juce::DeletedAtShutdown
{
public:
    Typography()
    {
        const auto typeface = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSans_ttf, BinaryData::IBMPlexSans_ttfSize);

        const auto make = [&] (Style s, float width)
        {
            const std::array settings { juce::FontVariableSetting ("wght", s.weight), juce::FontVariableSetting ("wdth", width) };
            return juce::Font (juce::FontOptions (typeface->cloneWithVariableSettings (settings)).withPointHeight (s.size));
        };

        for (auto& s : styles)
        {
            fonts.push_back (make (s, s.width));
            condensed.push_back (make (s, condensedWidth));
        }
    }

    ~Typography() override      { instance = nullptr; }

    static Typography& get()
    {
        if (instance == nullptr) instance = new Typography();
        return *instance;
    }

    const Line& line (const juce::String& text, int style, int limit)
    {
        const Key key { text, style, limit };
        if (const auto known = lines.find (key); known != lines.end()) return known->second;
        if (lines.size() > 8000) lines.clear();

        auto& line = lines[key];
        const auto& font = (limit == 0 ? fonts : condensed)[(std::size_t) style];
        if (limit > 1)  line.glyphs.addCurtailedLineOfText (font, text, 0.0f, 0.0f, (float) limit, true);
        else            line.glyphs.addLineOfText (font, text, 0.0f, 0.0f);
        line.width = line.glyphs.getBoundingBox (0, -1, true).getRight();
        return line;
    }

    std::vector<juce::Font> fonts, condensed;

private:
    static inline Typography* instance = nullptr;
    std::unordered_map<Key, Line, KeyHash> lines;
};
}

const juce::Font& fontFor (TextStyle s)                         { return Typography::get().fonts[(std::size_t) s]; }
float textWidth (const juce::String& text, TextStyle s)         { return text.isEmpty() ? 0.0f : Typography::get().line (text, (int) s, 0).width; }

bool textFits (const juce::String& text, TextStyle s, int width)
{
    const auto room = (float) width + 0.5f;
    return textWidth (text, s) <= room || Typography::get().line (text, (int) s, 1).width <= room;
}

void drawText (juce::Graphics& g, const juce::String& text, TextStyle style, juce::Rectangle<int> area, juce::Justification justification)
{
    if (text.isEmpty() || area.isEmpty()) return;

    auto& type = Typography::get();
    const auto room = (float) area.getWidth();
    const auto* line = &type.line (text, (int) style, 0);

    if (line->width > room + 0.5f) line = &type.line (text, (int) style, 1);

    if (line->width > room + 0.5f)
    {
        if (room < narrowestCut) return;
        line = &type.line (text, (int) style, area.getWidth());
    }

    int x = area.getX();
    if (justification.testFlags (juce::Justification::right))                    x = area.getRight() - juce::roundToInt (line->width);
    else if (justification.testFlags (juce::Justification::horizontallyCentred)) x += juce::roundToInt ((room - line->width) / 2.0f);

    // Centered on the height of capitals and digits, which is where the eye puts the middle.
    const auto capitals = styles[(std::size_t) style].size * 0.698f;
    const int baseline = juce::roundToInt ((float) area.getY() + ((float) area.getHeight() + capitals) / 2.0f);

    // Moving the origin keeps glyphs in the renderer's cache; drawing them with a transform doesn't.
    const juce::Graphics::ScopedSaveState state (g);
    g.setOrigin (x, baseline);
    line->glyphs.draw (g);
}

juce::String decibelText (double db)
{
    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    if (db <= -99.5) return minus + juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e"));
    const auto rounded = std::round (db * 10.0) / 10.0;
    return (rounded < 0 ? minus : juce::String()) + juce::String (std::abs (rounded), 1);
}

juce::StringArray wrapText (const juce::String& text, TextStyle style, int width, int maxLines)
{
    juce::StringArray lines;
    juce::String line;

    for (auto& word : juce::StringArray::fromTokens (text, " ", ""))
    {
        const auto longer = line.isEmpty() ? word : line + " " + word;
        if (line.isNotEmpty() && lines.size() + 1 < maxLines && textWidth (longer, style) > (float) width)
        {
            lines.add (line);
            line = word;
        }
        else line = longer;
    }

    if (line.isNotEmpty()) lines.add (line);
    return lines;
}
}
