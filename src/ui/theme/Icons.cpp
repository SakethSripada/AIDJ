#include "Icons.h"
#include "ui/theme/LucidePaths.h"
#include <map>

namespace spritz::ui
{
namespace
{
struct Source { const char* path; float grid; };

Source sourceOf (Icon icon)
{
    switch (icon)
    {
        case Icon::play:            return { lucide::play, 24 };
        case Icon::record:          return { lucide::circle, 24 };
        case Icon::loop:            return { lucide::repeat, 24 };
        case Icon::undo:            return { lucide::undo, 24 };
        case Icon::search:          return { lucide::search, 24 };
        case Icon::chevronDown:     return { lucide::chevronDown, 24 };
        case Icon::chevronRight:    return { lucide::chevronRight, 24 };
        case Icon::chevronLeft:     return { lucide::chevronLeft, 24 };
        case Icon::folder:          return { lucide::folder, 24 };
        case Icon::waveform:        return { lucide::audioWaveform, 24 };
        case Icon::mic:             return { lucide::mic, 24 };
        case Icon::pencil:          return { lucide::pencil, 24 };
        case Icon::plus:            return { lucide::plus, 24 };
        case Icon::cross:           return { lucide::cross, 24 };
        case Icon::copy:            return { lucide::copy, 24 };
        case Icon::music:           return { lucide::music, 24 };
        case Icon::bin:             return { lucide::bin, 24 };
        case Icon::link:            return { lucide::link, 24 };
        case Icon::check:           return { lucide::check, 24 };
        case Icon::settings:        return { lucide::settings, 24 };
        case Icon::headphones:      return { lucide::headphones, 24 };
        case Icon::ellipsis:        return { lucide::ellipsis, 24 };
        case Icon::hand:            return { lucide::hand, 24 };
        case Icon::lock:            return { lucide::lock, 24 };
        case Icon::list:            return { lucide::list, 24 };
        case Icon::history:         return { lucide::history, 24 };
        case Icon::pause:           return { "M4.5 3h2v10h-2zM9.5 3h2v10h-2z", 16 };
        case Icon::sparkle:         return { "M8 2l1.5 4.5L14 8l-4.5 1.5L8 14l-1.5-4.5L2 8l4.5-1.5z", 16 };
        case Icon::none:            break;
    }

    return { "", 16 };
}

const juce::Path& outlineOf (Icon icon, float size, bool filled)
{
    static std::map<std::tuple<Icon, float, bool>, juce::Path> cache;
    const auto [entry, isNew] = cache.try_emplace ({ icon, size, filled });
    auto& outline = entry->second;

    if (isNew)
    {
        const auto source = sourceOf (icon);
        auto path = juce::Drawable::parseSVGPath (source.path);
        path.applyTransform (juce::AffineTransform::scale (size / source.grid));

        const bool isRounded = source.grid > 16;
        const auto width = (size < 13.5f ? 1.15f : 1.3f) * (filled ? 0.75f : 1.0f);
        juce::PathStrokeType (width, isRounded ? juce::PathStrokeType::curved : juce::PathStrokeType::mitered,
                              isRounded ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt)
            .createStrokedPath (outline, path, {}, 4.0f);

        // Twice, because the inner edge of a stroke runs the other way round and would cancel a
        // path drawn once, which leaves a thin ring in the shape.
        if (filled) for (int i = 0; i < 2; ++i) outline.addPath (path);
        outline.setUsingNonZeroWinding (true);
    }

    return outline;
}
}

void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, float size, bool filled)
{
    if (icon == Icon::none) return;
    const auto corner = area.getCentre() - juce::Point (size / 2.0f, size / 2.0f);
    g.fillPath (outlineOf (icon, size, filled), juce::AffineTransform::translation (corner));
}

std::unique_ptr<juce::Drawable> iconDrawable (Icon icon, juce::Colour c)
{
    auto drawable = std::make_unique<juce::DrawablePath>();
    drawable->setPath (outlineOf (icon, 14.0f, false));
    drawable->setFill (c);
    return drawable;
}
}
