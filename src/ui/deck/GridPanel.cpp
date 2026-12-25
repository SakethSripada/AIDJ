#include "GridPanel.h"
#include "ui/support/Format.h"
#include "ui/support/Prompt.h"

namespace spritz::ui
{
namespace
{
struct Text { const char *label, *name, *hint; };

/** In the order of GridPanel::Part. */
constexpr std::array<Text, 16> texts {{
    { "\xe2\x88\x92""10 ms", "Lines 10 ms earlier", nullptr }, { "\xe2\x88\x92""1 ms", "Lines 1 ms earlier", nullptr },
    { "+1 ms", "Lines 1 ms later", nullptr }, { "+10 ms", "Lines 10 ms later", nullptr },
    { "Beat here", "Beat here", "Beat here: the nearest line comes to the playhead" }, { "Bar here", "Bar here", "Bar here: the nearest line begins a bar. No line moves" },
    { "\xe2\x88\x92", "Slower by 0.01 BPM", "Lines further apart, for an error that grows. Hold Shift for steps of 0.1 BPM" }, { "", "Tempo", "Tempo of the track. Click to type it" },
    { "+", "Faster by 0.01 BPM", "Lines closer together, for an error that grows. Hold Shift for steps of 0.1 BPM" },
    { "\xc3\xb7""2", "Half the tempo", nullptr }, { "\xc3\x97""2", "Double the tempo", nullptr },
    { "Tap", "Tap", "Tap along with the beat. From the fourth on the lines follow" },
    { "Lock", "Lock", "Lock: no later analysis changes this grid" }, { "Undo", "Undo the last step", nullptr },
    { "Cancel", "Leave the grid as it was", nullptr }, { "Save", "Save the grid", nullptr } }};
}

GridPanel::GridPanel (Source& s, int d) : source (s), deck (d)
{
    setOpaque (true);
    setTitle ("Beat grid of deck " + juce::String (d + 1));
    for (int i = 0; i < numParts; ++i)
    {
        const auto& t = texts[(std::size_t) i];
        auto& b = parts[(std::size_t) i];
        b = std::make_unique<PressButton> (juce::String (t.name), juce::String (juce::CharPointer_UTF8 (t.label)));
        if (t.hint != nullptr) b->setHint (t.hint);
        b->onPress = [this, i] { act ((Part) i); };
        addAndMakeVisible (*b);
    }
    parts[tempo]->setQuiet (true);
    parts[save]->setLit (true);

    // Later, because closing hides the button that is still being pressed.
    for (const auto part : { cancel, save })
    {
        parts[(std::size_t) part]->onPress = nullptr;
        parts[(std::size_t) part]->onRelease = [this, part] { juce::MessageManager::callAsync ([safe = SafePointer (this), part] { if (safe) safe->close (part == save); }); };
    }
}

bool GridPanel::open()
{
    const auto on = source.deck (deck).track;
    if (on == nullptr || on->analysis == nullptr) return false;
    track = on->id;
    work = GridEdit (on->analysis->grid, on->fileBpm);
    isLocked = on->gridIsLocked;
    frame (now);
    return true;
}

void GridPanel::close (bool shouldSave)
{
    const auto id = std::exchange (track, 0);
    if (id == 0) return;

    if (const auto t = source.track (id); shouldSave && t != nullptr)
    {
        if (work.isChanged()) source.setGrid (id, work.grid());
        // A grid that was made by hand locks itself, so only the other way has to be said.
        if (const auto after = source.track (id); after != nullptr && after->gridIsLocked != isLocked && (work.isChanged() || t->gridIsLocked != isLocked))
        {
            auto changed = *after;
            changed.gridIsLocked = isLocked;
            source.updateTrack (changed);
        }
    }
    if (onClose) onClose();
}

void GridPanel::tap()
{
    const double rate = source.snapshot().decks[(std::size_t) deck].rate;
    work.tap (now, place(), rate > 0.05 ? rate : 1.0);
}

void GridPanel::askForTempo()
{
    askForText (*parts[tempo], "Tempo in BPM", juce::String (work.grid().bpm(), 2), [safe = SafePointer (this)] (juce::String text)
    {
        if (safe == nullptr || ! safe->isOpen()) return;
        safe->work.begin();
        safe->work.setTempo (text.getDoubleValue());
    });
}

void GridPanel::act (Part part)
{
    const double step = juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? 0.1 : 0.01;
    if (part == tapping)    return tap();
    if (part == undoing)    return work.undo();
    if (part == tempo)      return askForTempo();
    if (part == lock)       { isLocked = ! isLocked; return; }

    work.begin();
    switch (part)
    {
        case back10:        work.shift (-0.010); break;
        case back1:         work.shift (-0.001); break;
        case on1:           work.shift (0.001); break;
        case on10:          work.shift (0.010); break;
        case beatHere:      work.beatHere (place()); break;
        case downbeatHere:  work.downbeatHere (place()); break;
        case slower:        work.setTempo (work.grid().bpm() - step); break;
        case faster:        work.setTempo (work.grid().bpm() + step); break;
        case half:          work.scale (0.5); break;
        case twice:         work.scale (2.0); break;
        case tempo: case tapping: case lock: case undoing: case cancel: case save: case numParts: break;
    }
    if (work.isChanged()) isLocked = true;
}

void GridPanel::frame (double seconds)
{
    now = seconds;
    if (! isOpen()) return;
    // Another track came onto the deck, and this work has nothing to do with it.
    if (const auto& on = source.deck (deck).track; on == nullptr || on->id != track) return close (false);
    parts[tempo]->setLabel (juce::String (work.grid().bpm(), 2));
    parts[tapping]->setLabel (work.taps() > 0 && work.taps() < 4 ? "Tap " + juce::String (4 - work.taps()) + " more" : juce::String ("Tap"));
    parts[lock]->setLit (isLocked);
    parts[undoing]->setEnabled (work.canUndo());
}

void GridPanel::resized()
{
    struct Cell { Part part; int share; };
    using Row = std::vector<Cell>;
    static const std::vector<Row> three { { { back10, 3 }, { back1, 3 }, { on1, 3 }, { on10, 3 }, { beatHere, 5 } },
                                          { { slower, 2 }, { tempo, 4 }, { faster, 2 }, { half, 2 }, { twice, 2 }, { downbeatHere, 5 } },
                                          { { tapping, 4 }, { lock, 3 }, { undoing, 3 }, { cancel, 4 }, { save, 3 } } };
    static const std::vector<Row> two { { { back10, 4 }, { back1, 3 }, { on1, 3 }, { on10, 4 }, { beatHere, 4 }, { downbeatHere, 4 }, { tapping, 4 } },
                                        { { slower, 2 }, { tempo, 3 }, { faster, 2 }, { half, 2 }, { twice, 2 }, { lock, 3 }, { undoing, 3 }, { cancel, 4 }, { save, 3 } } };
    const auto& rows = isCompact ? two : three;
    const auto edge = [] (int whole, int count, int n) { return (whole + size::gap) * n / juce::jmax (1, count); };

    for (int r = 0; r < (int) rows.size(); ++r)
    {
        const int top = edge (getHeight(), (int) rows.size(), r), bottom = edge (getHeight(), (int) rows.size(), r + 1) - size::gap;
        int shares = 0, at = 0;
        for (auto& c : rows[(std::size_t) r]) shares += c.share;
        for (auto& c : rows[(std::size_t) r])
        {
            const int left = edge (getWidth(), shares, at);
            at += c.share;
            parts[(std::size_t) c.part]->setBounds (juce::Rectangle<int>::leftTopRightBottom (left, top, edge (getWidth(), shares, at) - size::gap, bottom));
        }
    }
}
}
