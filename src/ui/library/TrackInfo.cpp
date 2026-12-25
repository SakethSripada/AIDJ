#include "TrackInfo.h"
#include "ui/library/Columns.h"
#include "ui/support/Format.h"

namespace spritz::ui
{
namespace
{
constexpr std::array names { "Title", "Artist", "Album", "Genre", "Label", "Year", "Comment", "Tags" };
constexpr int nameWidth = 66, margin = 12, ratingRow = TrackInfo::numFields, colorRow = ratingRow + 1, factsRow = colorRow + 1;
}

TrackInfo::TrackInfo (Source& s) : source (s)
{
    setOpaque (true);
    setTitle ("Track info");
    for (int i = 0; i < numFields; ++i)
    {
        auto& f = fields[(std::size_t) i];
        f = std::make_unique<juce::TextEditor>();
        f->setTitle (names[(std::size_t) i]);
        f->setFont (fontFor (TextStyle::body));
        f->setJustification (juce::Justification::centredLeft);
        f->setIndents (6, 0);
        f->setSelectAllWhenFocused (true);
        // Later, because closing takes the keyboard from the field that is still calling.
        f->onReturnKey = [this] { juce::MessageManager::callAsync ([safe = SafePointer (this)] { if (safe) safe->close (true); }); };
        f->onEscapeKey = [this] { juce::MessageManager::callAsync ([safe = SafePointer (this)] { if (safe) safe->close (false); }); };
        addAndMakeVisible (*f);
    }
    field (Field::year).setInputRestrictions (4, "0123456789");
    for (auto* b : { &lock, &cancel, &done }) addAndMakeVisible (b);
    lock.setClickingTogglesState (true);
    lock.setHint ("No later analysis changes the beat grid of this track");
    done.onClick = [this] { close (true); };
    cancel.onClick = [this] { close (false); };
}

bool TrackInfo::open (TrackId id)
{
    const auto t = source.track (id);
    if (t == nullptr) return false;
    if (isVisible() && shown.id != 0 && shown.id != id) save();
    shown = *t;

    juce::StringArray tags;
    for (auto& tag : shown.tags) tags.add (juce::String (tag));
    const std::array<juce::String, numFields> texts { juce::String (shown.title), juce::String (shown.artist), juce::String (shown.album), juce::String (shown.genre), juce::String (shown.label),
                                                      shown.year > 0 ? juce::String (shown.year) : juce::String(), juce::String (shown.comment), tags.joinIntoString (", ") };
    for (std::size_t i = 0; i < texts.size(); ++i) fields[i]->setText (texts[i], false);
    lock.setToggleState (shown.gridIsLocked, juce::dontSendNotification);
    repaint();
    return true;
}

void TrackInfo::save()
{
    // Everything else comes from the library as it is now, because an analysis may have finished in the meantime.
    const auto now = source.track (shown.id);
    if (now == nullptr) return;
    auto t = *now;
    const auto text = [this] (Field f) { return field (f).getText().trim().toStdString(); };
    t.title = text (Field::title);
    t.artist = text (Field::artist);
    t.album = text (Field::album);
    t.genre = text (Field::genre);
    t.label = text (Field::label);
    t.comment = text (Field::comment);
    t.year = field (Field::year).getText().getIntValue();
    t.rating = shown.rating;
    t.color = shown.color;
    t.gridIsLocked = lock.getToggleState();
    t.tags.clear();
    for (auto& tag : juce::StringArray::fromTokens (field (Field::tags).getText(), ",", "")) if (tag.trim().isNotEmpty()) t.tags.push_back (tag.trim().toStdString());

    const auto edited = [] (const Track& x) { return std::tie (x.title, x.artist, x.album, x.genre, x.label, x.comment, x.year, x.rating, x.color, x.gridIsLocked, x.tags); };
    if (edited (t) != edited (*now)) source.updateTrack (t);
}

void TrackInfo::close (bool shouldSave)
{
    if (shouldSave) save();
    shown = {};
    if (onClose) onClose();
}

//==============================================================================
int TrackInfo::rowHeight() const                        { return juce::jlimit (20, 25, (getHeight() - 32 - 34) / (factsRow + 2)); }
juce::Rectangle<int> TrackInfo::starArea (int i) const  { return { nameWidth + margin + i * 18, rowTop (ratingRow), 18, rowHeight() }; }
juce::Rectangle<int> TrackInfo::colorArea (int i) const { return { nameWidth + margin + i * 18, rowTop (colorRow), 18, rowHeight() }; }

void TrackInfo::resized()
{
    for (int i = 0; i < numFields; ++i)
        fields[(std::size_t) i]->setBounds (nameWidth + margin, rowTop (i) + (rowHeight() - size::fieldHeight) / 2, getWidth() - nameWidth - 2 * margin, size::fieldHeight);
    auto bar = getLocalBounds().removeFromBottom (34).reduced (margin, 0);
    done.setBounds (bar.removeFromRight (done.idealWidth()).withSizeKeepingCentre (done.idealWidth(), size::controlHeight));
    bar.removeFromRight (6);
    cancel.setBounds (bar.removeFromRight (cancel.idealWidth()).withSizeKeepingCentre (cancel.idealWidth(), size::controlHeight));
    lock.setBounds (bar.removeFromLeft (lock.idealWidth()).withSizeKeepingCentre (lock.idealWidth(), size::controlHeight));
}

juce::String TrackInfo::facts() const
{
    juce::StringArray parts { cellText (shown, ColumnId::bpm) + " BPM", cellText (shown, ColumnId::key), timeText (shown.seconds) };
    parts.add (shown.playCount == 0 ? juce::String ("never played") : "played " + countText (shown.playCount, "time", "times"));
    parts.removeEmptyStrings();
    return parts.joinIntoString ("  ");
}

void TrackInfo::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::text);
    drawText (g, "Track info", TextStyle::strong, { margin, 0, getWidth() - 2 * margin, 30 });
    const auto nameOf = [&] (int row, const char* name)
    {
        g.setColour (color::text3);
        drawText (g, name, TextStyle::label, { margin, rowTop (row), nameWidth - 4, rowHeight() });
    };
    for (int i = 0; i < numFields; ++i) nameOf (i, names[(std::size_t) i]);

    nameOf (ratingRow, "Rating");
    for (int i = 0; i < 5; ++i) drawDot (g, starArea (i).getCentre().toFloat(), i < shown.rating ? 9.0f : 4.0f, i < shown.rating ? color::on : color::textOff);

    nameOf (colorRow, "Color");
    for (int i = 0; i <= (int) color::cue.size(); ++i)
    {
        const auto place = colorArea (i).withSizeKeepingCentre (14, 14).toFloat();
        const auto c = i == 0 ? juce::Colour() : color::cue[(std::size_t) i - 1];
        if (i > 0) fillRounded (g, place.reduced (1.0f), c, 2.0f);
        else       drawDot (g, place.getCentre(), 4.0f, color::textOff);
        if (shown.color == (i == 0 ? 0u : c.getARGB() & 0xffffffu)) drawSolidRing (g, place, 3.0f);
    }

    g.setColour (color::text2);
    drawText (g, facts(), TextStyle::body, { margin, rowTop (factsRow), getWidth() - 2 * margin, rowHeight() });
    if (rowTop (factsRow + 2) > getHeight() - 34) return;
    g.setColour (shown.isMissing ? color::warning : color::text3);
    drawText (g, (shown.isMissing ? "Missing: " : "") + juce::String (shown.path), TextStyle::small, { margin, rowTop (factsRow + 1), getWidth() - 2 * margin, rowHeight() });
}

void TrackInfo::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < 5; ++i) if (starArea (i).contains (e.getPosition())) shown.rating = shown.rating == i + 1 ? 0 : i + 1;
    for (int i = 0; i <= (int) color::cue.size(); ++i) if (colorArea (i).contains (e.getPosition())) shown.color = i == 0 ? 0u : color::cue[(std::size_t) i - 1].getARGB() & 0xffffffu;
    repaint();
}

Hint TrackInfo::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (p.y >= rowTop (factsRow + 1) && p.y < getHeight() - 34) return { juce::String (shown.path), {} };
    return { "Track info", { { "Enter", "Save" }, { "Esc", "Leave it as it was" } } };
}
}
