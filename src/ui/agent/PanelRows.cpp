#include "PanelRows.h"
#include "ui/agent/AgentLine.h"
#include "ui/support/Format.h"
#include <set>
#include <cmath>

namespace spritz::ui
{
namespace
{
juce::String leadFor (double beats)     { const auto text = distanceText (beats); return text == "now" ? juce::String ("Now") : text.fromFirstOccurrenceOf ("in ", false, false); }

/** "Bass out" of deck 1 and "Bass in" of deck 2 at one time are one thing: "Bass out on 1, in on 2". */
juce::String titleOf (const std::vector<const PlannedMove*>& group)
{
    juce::StringArray parts;
    juce::String word;
    for (const auto* m : group)
    {
        if (parts.size() == 3) return parts.joinIntoString (", ") + " and more";
        const auto deck = juce::String (m->deck + 1);
        const auto what = m->label.upToFirstOccurrenceOf (",", false, false);
        if (m->kind == PlannedMove::Kind::start)        { parts.add ("Start Deck " + deck + what.fromFirstOccurrenceOf ("Start", false, false)); word.clear(); }
        else if (m->kind == PlannedMove::Kind::end)     { parts.add ("Deck " + deck + " ends"); word.clear(); }
        else
        {
            const auto first = what.upToFirstOccurrenceOf (" ", false, false);
            parts.add ((first == word && word.isNotEmpty() ? what.fromFirstOccurrenceOf (" ", false, false) : parts.isEmpty() ? what : what.substring (0, 1).toLowerCase() + what.substring (1)) + " on " + deck);
            word = first;
        }
    }
    return parts.joinIntoString (", ");
}

juce::String agoText (std::int64_t ms)
{
    const auto minutes = ms / 60000;
    if (minutes < 1) return "now";
    return minutes < 60 ? juce::String (minutes) + " min" : juce::String (minutes / 60) + " h";
}
}

std::vector<PanelRow> nextRows (const PlannedMoves& moves, const engine::Snapshot& now, int most)
{
    std::vector<PanelRow> rows;
    const auto* state = moves.state();
    if (state == nullptr || state->plan == nullptr || state->timeline == nullptr) return rows;

    // What is going on stands first, also when nothing changes at the moment.
    PanelRow present;
    present.lead = "Now";
    present.tone = PanelRow::Tone::now;
    for (auto& m : moves.all())
        if (m.kind == PlannedMove::Kind::glide && m.startBeat <= now.beat && now.beat < m.endBeat)
        {
            present.title = m.label.upToFirstOccurrenceOf (",", false, false) + " on " + juce::String (m.deck + 1);
            present.detail = "Done " + distanceText (m.endBeat - now.beat);
            present.mix = m.mix;
        }
    if (state->mode == session::Mode::handsOn) present.title = "You are playing";
    if (state->mode == session::Mode::paused) present.title = "Paused";
    if (state->mode == session::Mode::idle && ! state->plan->items.empty())
    {
        present.title = "Ready to start";
        present.detail.clear();
        present.mix = 0;
    }
    if (present.title.isEmpty())
        for (auto& m : state->timeline->mixes)
            if (m.startBeat <= now.beat && now.beat < m.endBeat) present.title = "Holding both tracks";
    if (present.title.isEmpty())
        for (auto& p : state->timeline->places)
            if (! p.isLayer && p.startBeat <= now.beat && now.beat < p.endBeat) present.title = "Holding Deck " + juce::String (p.deck + 1);
    if (present.title.isNotEmpty()) rows.push_back (present);

    std::vector<const PlannedMove*> group;
    std::set<int> explained;
    const auto finish = [&]
    {
        if (group.empty()) return;
        PanelRow row;
        row.beat = group.front()->startBeat;
        row.lead = leadFor (row.beat - now.beat);
        row.title = titleOf (group);
        row.item = group.front()->item;
        for (const auto* m : group) if (m->mix != 0) row.mix = m->mix;

        // The reason of a mix stands at its first step only.
        if (const auto* item = state->plan->item (row.item); row.mix == 0 && item != nullptr && group.front()->kind == PlannedMove::Kind::start)
            if (const auto* into = state->plan->mixInto (item->id)) row.mix = into->id;
        if (const auto* mix = state->plan->mix (row.mix); mix != nullptr && explained.insert (row.mix).second)
        {
            row.detail = describe (*mix) + (mix->why.empty() ? juce::String() : ". " + juce::String (mix->why));
            row.isAutomatic = mix->author == "autopilot";
        }
        rows.push_back (std::move (row));
        group.clear();
    };

    for (auto& m : moves.all())
    {
        if (m.startBeat <= now.beat + 0.01) continue;
        if (! group.empty() && m.startBeat - group.front()->startBeat > 0.5) finish();
        if ((int) rows.size() >= most) break;
        group.push_back (&m);
    }
    if ((int) rows.size() < most) finish();
    return rows;
}

namespace
{
/** "vocal", "drums, bass", "the whole track". */
juce::String stemsText (StemMask stems)
{
    if (stems == allStems) return "the whole track";
    juce::StringArray names;
    for (const auto& [stem, name] : { std::pair (Stem::drums, "drums"), std::pair (Stem::bass, "bass"), std::pair (Stem::melody, "melody"), std::pair (Stem::vocals, "vocal") })
        if ((stems & maskOf (stem)) != 0) names.add (name);
    return names.joinIntoString (", ");
}
}

std::vector<PanelRow> queueRows (const PlannedMoves& moves, const engine::Snapshot& now, const std::function<TrackRef (TrackId)>& tracks)
{
    std::vector<PanelRow> rows;
    const auto* state = moves.state();
    if (state == nullptr || state->plan == nullptr || state->timeline == nullptr) return rows;

    for (auto& p : state->timeline->places)
    {
        if (p.endBeat <= now.beat) continue;
        const auto track = tracks (p.track);
        const auto* item = state->plan->item (p.id);
        PanelRow row;
        row.lead = p.startBeat <= now.beat ? juce::String ("Now") : timeText ((p.startBeat - now.beat) * 60.0 / juce::jmax (1.0, now.bpm));
        row.tone = p.startBeat <= now.beat ? PanelRow::Tone::now : PanelRow::Tone::normal;
        row.title = track != nullptr ? juce::String (track->title) : juce::String ("Unknown track");
        row.detail = track != nullptr ? juce::String (track->artist) : juce::String();
        if (track != nullptr && track->analysis != nullptr && track->analysis->key) row.detail += (row.detail.isEmpty() ? "" : ", ") + juce::String (track->analysis->key->camelot()) + ", " + juce::String (track->analysis->grid.bpm(), 1);
        if (const auto* layer = p.isLayer ? state->plan->layer (p.id) : nullptr) row.detail = "On top, " + stemsText (layer->stems);
        row.isAutomatic = item != nullptr && item->isAutomatic;
        row.beat = p.startBeat;
        row.item = p.id;
        rows.push_back (std::move (row));
    }
    return rows;
}

std::vector<PanelRow> logRows (const session::State* state, std::int64_t nowMs)
{
    std::vector<std::pair<std::int64_t, PanelRow>> found;
    if (state == nullptr) return {};

    for (auto& r : state->history)
    {
        PanelRow row;
        row.lead = agoText (nowMs - r.at);
        row.title = juce::String (r.undoes != 0 ? "Took back: " + r.label : r.label);
        const auto who = r.author == "you" ? juce::String ("You") : r.author == "autopilot" ? juce::String ("Autopilot") : juce::String (r.author);
        row.detail = who + (r.why.empty() ? juce::String() : ". " + juce::String (r.why));
        row.isAutomatic = r.author == "autopilot";
        found.push_back ({ r.at, std::move (row) });
    }

    for (auto& r : state->requests)
    {
        PanelRow row;
        row.lead = agoText (r.at > 0 ? nowMs - r.at : 0);
        row.title = juce::String (r.text);
        row.detail = r.answer.empty() ? juce::String ("You asked. No answer yet") : juce::String (r.answer);
        found.push_back ({ r.at > 0 ? r.at : nowMs, std::move (row) });
    }

    for (auto& s : state->sayings)
    {
        PanelRow row;
        row.lead = agoText (nowMs - s.at);
        row.title = juce::String::fromUTF8 (s.text.c_str());
        row.detail = juce::String::fromUTF8 (s.who.c_str());
        found.push_back ({ s.at, std::move (row) });
    }

    std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<PanelRow> rows;
    for (auto& f : found) rows.push_back (std::move (f.second));
    return rows;
}
}
