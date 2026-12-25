#include "FilterMenu.h"
#include <algorithm>
#include <map>

namespace spritz::ui
{
namespace
{
juce::String nameOf (const juce::String& condition)     { return condition.initialSectionNotContaining ("=<>~:\""); }

/** Split at spaces, but not at those within quotes. */
juce::StringArray wordsOf (const juce::String& search)
{
    juce::StringArray words;
    words.addTokens (search, " ", "\"'");
    words.removeEmptyStrings();
    return words;
}

/** The genres that most of the tracks have, in the order of the alphabet. */
std::vector<juce::String> commonGenres (std::span<const library::Match> listed)
{
    std::map<std::string, int> counts;
    for (auto& m : listed) if (m.track != nullptr && ! m.track->genre.empty()) ++counts[m.track->genre];
    std::vector<std::pair<int, std::string>> byCount;
    for (auto& [genre, count] : counts) byCount.push_back ({ -count, genre });
    std::sort (byCount.begin(), byCount.end());
    if (byCount.size() > 20) byCount.resize (20);

    std::vector<juce::String> names;
    for (auto& [count, genre] : byCount) names.push_back (juce::String::fromUTF8 (genre.c_str()));
    std::sort (names.begin(), names.end(), [] (auto& a, auto& b) { return a.compareNatural (b) < 0; });
    return names;
}
}

bool hasCondition (const juce::String& search, const juce::String& condition)       { return wordsOf (search).contains (condition, true); }

juce::String withCondition (const juce::String& search, const juce::String& condition)
{
    auto words = wordsOf (search);
    const bool wasThere = words.contains (condition, true);
    for (int i = words.size(); --i >= 0;)
        if (words[i] != nameOf (words[i]) && nameOf (words[i]).equalsIgnoreCase (nameOf (condition))) words.remove (i);
    if (! wasThere) words.add (condition);
    return words.joinIntoString (" ");
}

juce::PopupMenu filterMenu (const juce::String& search, const Heard& heard, std::span<const library::Match> listed, std::function<void (juce::String)> onChosen)
{
    const auto add = [&] (juce::PopupMenu& menu, const juce::String& name, const juce::String& condition, bool isEnabled = true)
    {
        menu.addItem (name, isEnabled, condition.isNotEmpty() && hasCondition (search, condition), [onChosen, text = withCondition (search, condition)] { onChosen (text); });
    };

    juce::PopupMenu menu;
    const juce::String key = heard.key ? juce::String (heard.key->camelot()) : juce::String();
    menu.addSectionHeader ("Like what plays now");
    add (menu, "Tempo" + (heard.bpm > 0 ? " near " + juce::String (juce::roundToInt (heard.bpm)) : juce::String()), "bpm~" + juce::String (juce::roundToInt (heard.bpm)), heard.bpm > 0);
    add (menu, "Key" + (key.isNotEmpty() ? " that fits " + key : juce::String()), "key~" + key, key.isNotEmpty());

    menu.addSectionHeader ("Tracks");
    juce::PopupMenu tempo, energy, rating, added, genres;
    for (const int low : { 70, 80, 90, 100, 110, 120, 125, 130, 140, 160 })
    {
        const int high = low == 120 || low == 125 ? low + 5 : low == 140 || low == 160 ? low + 20 : low + 10;
        add (tempo, juce::String (low) + " to " + juce::String (high), "bpm=" + juce::String (low) + ".." + juce::String (high));
    }
    menu.addSubMenu ("Tempo", tempo);
    for (const auto& [name, condition] : { std::pair ("Low, 1 to 3", "energy=1..3"), std::pair ("Middle, 4 to 6", "energy=4..6"), std::pair ("High, 7 to 10", "energy=7..10") }) add (energy, name, condition);
    menu.addSubMenu ("Energy", energy);
    for (const int stars : { 5, 4, 3 }) add (rating, stars == 5 ? "5 stars" : juce::String (stars) + " stars or more", "rating>=" + juce::String (stars));
    menu.addSubMenu ("Rating", rating);
    for (const auto& genre : commonGenres (listed)) if (! genre.containsChar ('"')) add (genres, genre, "genre=\"" + genre + "\"");
    menu.addSubMenu ("Genre", genres, genres.getNumItems() > 0);
    for (const auto& [name, condition] : { std::pair ("In the last week", "added=7d"), std::pair ("In the last month", "added=1m"), std::pair ("In the last year", "added=1y") }) add (added, name, condition);
    menu.addSubMenu ("Added", added);

    menu.addSeparator();
    add (menu, "Never played", "played=no");
    add (menu, "With stems", "stems=yes");
    add (menu, "With vocals", "vocals=yes");
    add (menu, "Without vocals", "vocals=no");
    add (menu, "Not analyzed yet", "analyzed=no");
    add (menu, "File is missing", "missing=yes");
    menu.addSeparator();
    menu.addItem ("Clear the search", search.isNotEmpty(), false, [onChosen] { onChosen ({}); });
    return menu;
}
}
