#pragma once

#include "ui/Source.h"
#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Everything about one track that a person can change. It takes the place of the Next panel and never stands in
    front of the decks. What is typed counts when the panel is closed with Done or Enter. */
class TrackInfo final : public juce::Component, public HintSource
{
public:
    explicit TrackInfo (Source&);

    /** Shows a track; what was changed of the one before is saved. False if it isn't in the library. */
    bool open (TrackId);
    void close (bool shouldSave);
    TrackId track() const                       { return shown.id; }

    std::function<void()> onClose;

    enum class Field { title, artist, album, genre, label, year, comment, tags };
    static constexpr int numFields = 8;
    juce::TextEditor& field (Field f)           { return *fields[(std::size_t) f]; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Source& source;
    Track shown;                                // as it will be saved
    std::array<std::unique_ptr<juce::TextEditor>, numFields> fields;
    Button done { "Done", Icon::none, "Done", Button::Face::solid }, cancel { "Cancel", Icon::none, "Cancel", Button::Face::solid };
    Button lock { "Lock the beat grid", Icon::none, "Lock grid", Button::Face::solid };

    void save();
    int rowHeight() const;
    int rowTop (int row) const                  { return 32 + row * rowHeight(); }
    juce::Rectangle<int> starArea (int) const, colorArea (int) const;      // color 0 is none
    juce::String facts() const;
};
}
