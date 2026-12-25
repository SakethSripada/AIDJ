#include "control/script/MixPlaces.h"
#include "control/script/PlanText.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>
#include <map>

/** library and track: what an agent has to know to choose. */
namespace spritz::control
{
namespace
{
std::string bar (double fromZero)       { return plan::printBar (fromZero); }
std::string whole (float value)         { return std::to_string ((int) std::lround (value)); }
std::string sureness (float c)          { return c >= 0.8f ? "sure" : c >= 0.6f ? "fairly sure" : "doubtful"; }

/** "sort=energy" anywhere in the query, which the library itself doesn't know. */
Result<std::optional<library::SortBy>> takeSort (std::string& q)
{
    using library::SortBy;
    static const std::map<std::string, SortBy, std::less<>> names {
        { "fit", SortBy::fit }, { "title", SortBy::title }, { "artist", SortBy::artist }, { "bpm", SortBy::bpm }, { "key", SortBy::key },
        { "energy", SortBy::energy }, { "duration", SortBy::duration }, { "added", SortBy::added }, { "plays", SortBy::plays }, { "rating", SortBy::rating } };

    const auto at = q.find ("sort=");
    if (at == std::string::npos || (at > 0 && q[at - 1] != ' ')) return std::optional<SortBy>();
    const auto end = std::min (q.find (' ', at), q.size());
    const auto name = q.substr (at + 5, end - at - 5);
    q.erase (at, end - at);

    const auto found = names.find (name);
    if (found == names.end()) return Error { "can't sort by " + foreign (name, 20) + "; there are fit title artist bpm key energy duration added plays rating" };
    return std::optional (found->second);
}

std::string sections (const TrackAnalysis& a)
{
    std::string text = "\nsections (bar, energy 1-10):";
    const Section* before = nullptr;

    for (auto& s : a.sections)
    {
        text += "\n " + std::to_string (s.bar + 1) + " " + std::string (nameOf (s.kind)) + " e" + whole (s.energy);
        std::vector<std::string> parts;
        if (before == nullptr || before->hasDrums != s.hasDrums)    parts.push_back (s.hasDrums ? "drums" : "no drums");
        if (before == nullptr || before->hasBass != s.hasBass)      parts.push_back (s.hasBass ? "bass" : "no bass");
        if (before == nullptr ? s.hasVocals : before->hasVocals != s.hasVocals) parts.push_back (s.hasVocals ? "vocals" : "no vocals");
        if (! parts.empty()) text += " " + joined (parts, " ");
        before = &s;
    }

    return a.sections.empty() ? "\nsections: not known" : text;
}

/** Spans of bars in which a stem is at more than a quarter of its usual level. */
std::string spansOf (const TrackAnalysis& a, Stem stem)
{
    std::vector<std::string> spans;
    int start = -1;

    for (int i = 0; i <= (int) a.stemActivity.size(); ++i)
    {
        const bool isOn = i < (int) a.stemActivity.size() && a.stemActivity[(std::size_t) i].size() > (std::size_t) stem
                            && a.stemActivity[(std::size_t) i][(std::size_t) stem] > 0.25f;
        if (isOn && start < 0) start = i;
        if (! isOn && start >= 0) { spans.push_back (std::to_string (start + 1) + ".." + std::to_string (i)); start = -1; }
    }

    return joined (spans);
}

/** Where others can come in or take over: phrases without a voice at the start, and the last parts. */
std::string mixPlaces (const Track& t)
{
    const auto& a = *t.analysis;
    std::vector<std::string> in, out;

    for (auto& s : a.sections)
    {
        if (in.size() < 3 && s.bar < a.bars / 2 && ! s.hasVocals)
            in.push_back (std::to_string (s.bar + 1) + " (" + std::to_string (s.bars) + " bars" + (s.hasBass ? "" : ", no bass") + (s.hasDrums ? "" : ", no drums") + ")");
        if (s.bar >= a.bars / 2 && (s.kind == Section::Kind::outro || s.kind == Section::Kind::breakdown || ! s.hasVocals))
            out.push_back (std::to_string (s.bar + 1) + " " + std::string (nameOf (s.kind)));
    }

    if (out.size() > 4) out.erase (out.begin(), out.end() - 4);
    return "\nmix in: " + joined (in) + " | mix out: " + joined (out);
}

std::string cues (const Track& t)
{
    std::vector<std::string> list;
    for (auto& c : t.cues)
    {
        if (c.slot < 0) continue;
        const auto place = t.analysis != nullptr ? t.analysis->grid.beatAt (c.seconds) / 4 : 0;
        list.push_back (std::to_string (c.slot + 1) + " " + (c.name.empty() ? "" : foreign (c.name, 30) + " ")
                          + (t.analysis != nullptr ? "at " + bar (std::round (place * 4) / 4) : durationText (c.seconds)) + (c.loopSeconds > 0 ? " (loop)" : ""));
    }
    return list.empty() ? "" : "\ncues: " + joined (list);
}

std::string describe (const Track& t, const std::string& show)
{
    auto text = refOf ('t', t.id) + " " + titleOf (&t);
    if (t.isMissing) return text + "\nits file is missing, so it can't be played";
    if (t.analysis == nullptr)
        return text + " " + soundOf (t) + ", " + durationText (t.seconds) + "\nrun jobs analyze(" + refOf ('t', t.id) + ") before you plan it";

    const auto& a = *t.analysis;
    text += " " + dsp::printNumber (a.grid.bpm(), 2) + " BPM " + (a.grid.isSteady() ? "steady" : "varying, played by hand") + ", "
              + (a.key ? a.key->camelot() + " (" + a.key->name() + ")" : "no key") + ", " + std::to_string (a.bars) + " bars, " + dsp::printNumber (a.loudness, 1) + " LUFS, e"
              + whole (a.energy) + ", " + (t.hasStems ? "stems" : "no stems") + ", played " + std::to_string (t.playCount) + "x";
    if (! t.genre.empty()) text += ", " + foreign (t.genre, 40);

    text += sections (a);
    if (! a.phrases.empty())
    {
        bool isRegular = true;
        for (std::size_t i = 1; i < a.phrases.size(); ++i) isRegular = isRegular && a.phrases[i] - a.phrases[i - 1] == 8;
        std::vector<std::string> list;
        for (const int p : a.phrases) list.push_back (std::to_string (p + 1));
        text += "\nphrases: " + (isRegular && show.find ("phrase") == std::string::npos ? "every 8 bars from " + list.front() : "start at " + joined (list, " "));
    }

    text += mixPlaces (t);

    std::vector<std::string> sung;
    for (auto& v : a.vocals) sung.push_back (bar (std::floor (v.start) / 4) + ".." + bar (std::ceil (v.end) / 4));
    text += "\nvocals: " + joined (sung) + cues (t);

    const auto* estimated = a.stemActivityIsEstimated ? " (estimated)" : "";
    if (show.find ("drums") != std::string::npos)   text += "\ndrums: " + spansOf (a, Stem::drums) + estimated;
    if (show.find ("bass") != std::string::npos)    text += "\nbass: " + spansOf (a, Stem::bass) + estimated;
    if (show.find ("melody") != std::string::npos)  text += "\nmelody: " + spansOf (a, Stem::melody) + estimated;

    if (show.find ("energy") != std::string::npos)
    {
        text += "\nenergy, every 4 bars from 1:";
        for (std::size_t i = 0; i < a.barEnergy.size(); i += 4) text += " " + whole (a.barEnergy[i]);
    }

    float sectionsAreSure = a.sections.empty() ? 0.0f : 1.0f;
    for (auto& s : a.sections) sectionsAreSure = std::min (sectionsAreSure, s.confidence);
    text += "\nanalysis: grid " + sureness (a.gridConfidence) + ", key " + sureness (a.keyConfidence) + ", sections " + sureness (sectionsAreSure);
    if (a.gridConfidence < 0.6f) text += ". Only short mixes, and audition them";
    if (! t.comment.empty()) text += "\ncomment: " + foreign (t.comment, 120);
    return text;
}
}

ToolReply libraryTool (const Call& c)
{
    library::Query query;
    query.text = c.text ("q");
    if (query.text.size() > 500) return Error { "q is too long" };
    const auto sort = takeSort (query.text);
    if (! sort) return sort.error();

    std::string follows;
    if (const auto after = c.text ("after"); ! after.empty())
    {
        const auto track = trackFor (c, after);
        if (! track) return Error { "after: " + track.error().message };
        query.after = (*track)->id;
        follows = " after " + after + " (" + soundOf (**track) + ")";
    }

    if (*sort == library::SortBy::fit && ! query.after) return Error { "sort=fit needs after=, the item or track it should follow" };
    query.sort = sort->value_or (query.after ? library::SortBy::fit : library::SortBy::title);
    query.descending = query.sort == library::SortBy::energy || query.sort == library::SortBy::added || query.sort == library::SortBy::plays || query.sort == library::SortBy::rating;
    query.limit = c.number ("limit").value_or (12);
    query.offset = (c.number ("page").value_or (1) - 1) * query.limit;

    const auto found = c.host.search (query);
    // What the library made of the query, such as a filter that it doesn't know.
    std::string notices;
    for (std::size_t i = 0; i < std::min<std::size_t> (4, found.notices.size()); ++i) notices += "\nnote: " + oneLine (found.notices[i], 200);

    if (found.items.empty())
        return Answer { found.total > 0 ? "no more; there are " + std::to_string (found.total) + " in all" + notices
                                        : "no track fits. Use fewer filters, or a wider range such as bpm=118..130" + notices };

    std::string text = std::to_string (found.items.size()) + " of " + std::to_string (found.total) + (query.sort == library::SortBy::fit ? ", best fit" + follows : "");

    for (auto& m : found.items)
    {
        const auto& t = *m.track;
        text += "\n" + trackLine (t.id, m.track) + " " + durationText (t.seconds);
        if (query.after)            text += " | fit " + whole (m.fit) + (m.reason.empty() ? "" : ": " + oneLine (m.reason, 160));
        if (! t.hasStems)           text += " | no stems";
        if (t.playCount > 0)        text += " | played " + std::to_string (t.playCount) + "x";
        if (t.isMissing)            text += " | file is missing";

        if (c.state->plan != nullptr)
            for (auto& i : c.state->plan->items) if (i.track == t.id) { text += " | in the plan as " + refOf ('i', i.id); break; }
    }

    if (query.offset + (int) found.items.size() < found.total) text += "\nmore: page=" + std::to_string (c.number ("page").value_or (1) + 1);
    return Answer { text + notices };
}

ToolReply trackTool (const Call& c)
{
    auto refs = c.text ("ref");
    std::replace (refs.begin(), refs.end(), ',', ' ');
    std::vector<std::string> list;

    for (std::string_view rest = refs; ! (rest = dsp::trimmed (rest)).empty();)
    {
        const auto end = std::min (rest.find (' '), rest.size());
        list.emplace_back (rest.substr (0, end));
        rest.remove_prefix (end);
    }

    if (list.empty()) return Error { "ref is empty; write t812, or t812, t90" };
    if (list.size() > 4) return Error { "at most 4 tracks at a time" };

    std::string text;
    for (auto& ref : list)
    {
        const auto track = trackFor (c, ref);
        if (! track) return track.error();
        text += (text.empty() ? "" : "\n\n") + describe (**track, dsp::lowerCase (c.text ("show")));
    }
    return Answer { text };
}
}
