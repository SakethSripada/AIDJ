#include "control/script/MixPlaces.h"
#include "control/script/PlanText.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "plan/Song.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>
#include <ctime>

/** What a listener with a notebook would say about the whole set. It judges what can be counted. */
namespace spritz::control
{
using plan::Item;
using plan::Mix;

namespace
{
struct Point { int weight = 0; std::string text; };     // the heavier, the earlier in the list

/** One item with what the rules need to know. */
struct Stop
{
    const Item* item;
    TrackRef track;
    const plan::Timeline::Place* place;
    double startsIn = 0;                        // seconds from now, or from the start of a set that hasn't begun
    double energy = 5;                          // of the strongest part that is played
    bool isKnown = false;

    std::string ref() const                     { return refOf ('i', item->id); }
    const TrackAnalysis* analysis() const       { return track != nullptr ? track->analysis.get() : nullptr; }
};

double energyOf (const Item& i, const Track& t)
{
    const auto end = endBarOf (i, t);
    double strongest = 0;
    for (auto& s : t.analysis->sections)
        if (s.end() > i.inBar && s.bar < end) strongest = std::max (strongest, (double) s.energy);
    return strongest > 0 ? strongest : t.analysis->energy;
}

/** Seconds until the next time that a clock shows hh:mm, if the text has one. */
std::optional<double> clockTimeIn (std::string_view text, std::int64_t now)
{
    for (std::size_t i = 1; i + 2 < text.size(); ++i)
    {
        const auto digit = [&] (std::size_t at) { return at < text.size() && text[at] >= '0' && text[at] <= '9'; };
        if (text[i] != ':' || ! digit (i - 1) || ! digit (i + 1) || ! digit (i + 2)) continue;
        const int hours = (i >= 2 && digit (i - 2) ? 10 * (text[i - 2] - '0') : 0) + text[i - 1] - '0', minutes = 10 * (text[i + 1] - '0') + text[i + 2] - '0';
        if (hours > 23 || minutes > 59) continue;

        const auto shown = clockText (now);     // in local time, as the person means it
        const auto part = [&] (std::size_t at) { return 10 * (shown[at] - '0') + shown[at + 1] - '0'; };
        const int until = (hours * 3600 + minutes * 60) - (part (0) * 3600 + part (3) * 60 + part (6));
        return until < 0 ? until + 24 * 3600 : until;
    }
    return {};
}

class Review
{
public:
    Review (const Call& call, std::vector<Stop> s, std::string g) : c (call), stops (std::move (s)), goal (std::move (g)) {}

    std::string run()
    {
        checkTracks();
        checkEnergy();
        checkArtists();
        checkMixes();
        checkStyles();
        checkLengths();

        std::stable_sort (points.begin(), points.end(), [] (auto& a, auto& b) { return a.weight > b.weight; });
        auto text = overview();
        for (std::size_t i = 0; i < std::min<std::size_t> (points.size(), 8); ++i) text += "\n" + std::to_string (i + 1) + ". " + points[i].text;
        if (points.size() > 8) text += "\nand " + std::to_string (points.size() - 8) + " smaller things";
        return text + "\nfine: " + joined (fine);
    }

private:
    const Call& c;
    std::vector<Stop> stops;
    std::string goal;
    std::vector<Point> points;
    std::vector<std::string> fine;

    void add (int weight, std::string text)     { points.push_back ({ weight, std::move (text) }); }
    std::size_t soFar() const                   { return points.size(); }

    std::string timeOf (double seconds) const
    {
        return isRunning (*c.state) ? clockText (c.host.now() + (std::int64_t) (1000 * seconds)).substr (0, 5) : durationText (seconds) + " after the start";
    }

    const Mix* mixAfter (std::size_t i) const
    {
        const auto* m = c.state->plan->mixOutOf (stops[i].item->id);
        return m != nullptr && i + 1 < stops.size() && m->to == stops[i + 1].item->id ? m : nullptr;
    }

    std::string overview() const
    {
        auto text = stops.front().ref() + ".." + stops.back().ref();
        const auto& last = stops.back();
        if (last.place != nullptr)
        {
            const auto length = secondsUntil (c.host, *c.state->timeline, last.place->endBeat) - secondsUntil (c.host, *c.state->timeline, last.place->startBeat);
            text += ", " + timeOf (std::max (0.0, stops.front().startsIn)) + " to " + timeOf (last.startsIn + length);
        }

        std::vector<std::string> energies, keys;
        for (auto& s : stops)
        {
            energies.push_back (s.isKnown ? std::to_string ((int) std::lround (s.energy)) : "?");
            const auto* a = s.analysis();
            keys.push_back (a != nullptr && a->key ? a->key->transposed (s.item->semitones).camelot() : "?");
        }
        text += "\nenergy " + joined (energies, " ") + " | keys " + joined (keys, " ");
        text += "\ngoal: " + (goal.empty() ? "none; session goal('...') sets one" : foreign (goal, 300));
        if (isRunning (*c.state)) text += "\ntime left: " + durationText (c.host.runwaySeconds()) + " planned";
        return text;
    }

    void checkTracks()
    {
        const auto before = soFar();
        for (auto& s : stops)
        {
            if (s.track == nullptr)                 add (99, s.ref() + " has a track that is no longer in the library. Replace it");
            else if (s.track->isMissing)            add (98, s.ref() + "'s file is missing, so it can't be played. Replace it");
            else if (s.track->analysis == nullptr)  add (90, s.ref() + " isn't analyzed: jobs analyze(" + refOf ('t', s.item->track) + ")");
        }
        if (before == soFar()) fine.push_back ("all tracks are ready");

        if (isRunning (*c.state) && c.host.runwaySeconds() < 600) add (95, "only " + durationText (c.host.runwaySeconds()) + " are planned. Add tracks first, polish later");
    }

    void checkEnergy()
    {
        const auto before = soFar();
        int high = 0;

        for (std::size_t i = 0; i < stops.size(); ++i)
        {
            high = stops[i].isKnown && stops[i].energy >= 8.5 ? high + 1 : 0;
            if (high == 4) add (40, "four tracks in a row at 9 or more, up to " + stops[i].ref() + ". Nothing is a peak without a rest before it");

            if (i == 0 || ! stops[i].isKnown || ! stops[i - 1].isKnown) continue;
            if (const auto step = stops[i].energy - stops[i - 1].energy; std::abs (step) > 2.4)
                add (45, "energy " + std::string (step > 0 ? "jumps from " : "falls from ") + std::to_string ((int) std::lround (stops[i - 1].energy)) + " to "
                             + std::to_string ((int) std::lround (stops[i].energy)) + " at " + stops[i].ref() + ". Good if you mean it, otherwise put something between");
        }

        checkPeak();
        if (before == soFar()) fine.push_back ("energy");
    }

    /** "peak at 01:00": the strongest track is there, and nothing sags on the way up. */
    void checkPeak()
    {
        const auto lower = dsp::lowerCase (goal);
        const bool wantsPeak = lower.find ("peak") != std::string::npos || lower.find ("build") != std::string::npos;
        const auto at = clockTimeIn (goal, c.host.now());
        if (! wantsPeak || ! at) return;

        const Stop* there = nullptr;
        for (auto& s : stops) if (s.place != nullptr && s.startsIn <= *at) there = &s;
        const auto& last = stops.back();
        const auto end = last.place != nullptr ? last.startsIn + (double) (last.place->end - last.place->start) / c.host.sampleRate() : 0;

        if (there == nullptr || *at > end)
        {
            add (35, "the plan doesn't reach the peak of the goal yet; keep something at least as strong as the best so far for it");
            return;
        }

        const auto strongest = std::max_element (stops.begin(), stops.end(), [] (auto& a, auto& b) { return a.energy < b.energy; });
        if (there->isKnown && strongest->energy > there->energy + 0.9)
            add (60, "the goal has its peak at " + timeOf (*at) + ", when " + there->ref() + " plays at " + std::to_string ((int) std::lround (there->energy)) + ". " + strongest->ref()
                         + " is stronger (" + std::to_string ((int) std::lround (strongest->energy)) + "): move it there");

        for (auto& s : stops)
            if (&s != there && s.isKnown && s.startsIn < *at && s.startsIn > *at - 600 && s.energy < there->energy - 2)
                add (50, s.ref() + " falls to " + std::to_string ((int) std::lround (s.energy)) + " in the ten minutes before the peak. Move it after " + there->ref() + ", or replace it");
    }

    void checkArtists()
    {
        const auto before = soFar();
        for (std::size_t i = 1; i < stops.size(); ++i)
            for (std::size_t j = i; j-- > 0;)
            {
                if (stops[i].item->track == stops[j].item->track)
                {
                    add (70, stops[j].ref() + " and " + stops[i].ref() + " are the same track");
                    break;
                }
                if (stops[i].track == nullptr || stops[j].track == nullptr) continue;
                if (const auto song = plan::songOf (*stops[i].track); i - j <= 12 && ! song.empty() && song == plan::songOf (*stops[j].track))
                {
                    add (i - j == 1 ? 60 : 50, stops[j].ref() + " and " + stops[i].ref() + " are versions of the same song");
                    break;
                }
                if (i - j <= 4 && ! stops[i].track->artist.empty()
                      && dsp::lowerCase (stops[i].track->artist) == dsp::lowerCase (stops[j].track->artist))
                {
                    add (30, stops[j].ref() + " and " + stops[i].ref() + " are both by " + foreign (stops[i].track->artist, 40));
                    break;
                }
            }
        if (before == soFar()) fine.push_back ("no repeats");
    }

    void checkMixes()
    {
        const auto before = soFar();
        for (std::size_t i = 0; i < stops.size(); ++i)
            if (const auto* m = mixAfter (i))
            {
                const auto ref = refOf ('x', m->id);
                const auto report = c.state->reports.find (m->id);
                if (report != c.state->reports.end())
                {
                    for (auto& f : report->second.findings)
                        if (f.level != critic::Finding::Level::fine && ! f.isIntended)
                        {
                            const bool isFault = f.level == critic::Finding::Level::fault;
                            add (isFault ? 85 : 42, ref + (isFault ? " has a fault: " : ": ") + oneLine (f.text, 160) + (f.advice.empty() ? "" : ". Try: " + oneLine (f.advice, 160)));
                            break;
                        }
                }
                else checkUnheard (*m, stops[i], stops[i + 1]);
                checkTempo (*m, stops[i], stops[i + 1]);
            }
        if (before == soFar() && stops.size() > 1) fine.push_back ("mixes and tempo");
    }

    void checkUnheard (const Mix& m, const Stop& a, const Stop& b)
    {
        const auto *from = a.analysis(), *to = b.analysis();
        if (from == nullptr || to == nullptr) return;
        const auto ref = refOf ('x', m.id);

        // These have no melody of one over the other.
        const bool hidesKeys = m.style == "drum bridge" || m.style == "drums only" || m.style == "echo out" || m.style == "cut" || m.style == "tempo reset" || m.style == "drop swap"
                                 || m.style == "brake" || m.style == "spinback" || m.style == "breakdown swap" || m.style == "loop roll";

        if (from->key && to->key && m.bars > 4 && ! hidesKeys)
        {
            const auto x = from->key->transposed (a.item->semitones), y = to->key->transposed (b.item->semitones);
            if (! isCompatible (x, y))
                add (55, ref + " lays " + y.camelot() + " over " + x.camelot() + " for " + printBars (m.bars) + " bars. A drum bridge or echo out would hide it; then audition('" + ref + "')");
        }

        if (std::min (from->gridConfidence, to->gridConfidence) < 0.6f && m.bars > 4 && m.style != "echo out" && m.style != "tempo reset")
            add (52, ref + " mixes over " + printBars (m.bars) + " bars, and the grid of " + (from->gridConfidence < to->gridConfidence ? a : b).ref() + " is doubtful. Use echo out or cut, or audition it");
    }

    void checkTempo (const Mix& m, const Stop& a, const Stop& b)
    {
        if (a.analysis() == nullptr || b.analysis() == nullptr) return;
        const auto from = a.analysis()->grid.bpm() * a.item->tempoRatio, to = b.analysis()->grid.bpm() * b.item->tempoRatio;
        if (from <= 0 || to <= 0) return;
        const auto change = std::abs (to / from - 1);
        const auto* style = plan::findStyle (m.style);
        if (style != nullptr && style->tempo != plan::TempoMove::blend) return;
        if (change > 0.08)
            add (65, refOf ('x', m.id) + " goes from " + printBpm (from) + " to " + printBpm (to) + " BPM with both beats running. Use breakdown swap, tempo reset or cut");
    }

    void checkStyles()
    {
        const auto before = soFar();
        std::string style;
        int same = 0;
        double lastTrick = -1.0e9;

        for (std::size_t i = 0; i < stops.size(); ++i)
        {
            const auto* m = mixAfter (i);
            if (m == nullptr) continue;
            same = m->style == style && ! style.empty() ? same + 1 : 1;
            style = m->style;
            if (same == 4) add (25, "four mixes in a row are " + style + ", up to " + refOf ('x', m->id) + ". One that is short or a surprise would wake things up");

            if (style == "loop roll" || style == "brake" || style == "spinback")
            {
                if (stops[i + 1].startsIn - lastTrick < 600) add (28, "a second trick within ten minutes, the " + style + " of " + refOf ('x', m->id) + ". They wear off fast");
                lastTrick = stops[i + 1].startsIn;
            }
        }
        if (before == soFar() && stops.size() > 2) fine.push_back ("variety of mixes");
    }

    void checkLengths()
    {
        for (std::size_t i = 0; i + 1 < stops.size(); ++i)
        {
            if (stops[i].place == nullptr || stops[i + 1].place == nullptr) continue;
            const auto alone = stops[i + 1].startsIn - stops[i].startsIn;
            if (alone > 8 * 60)             add (22, stops[i].ref() + " plays for " + durationText (alone) + ". Leave earlier, or let something happen in it");
            if (alone < 35 && alone >= 0)   add (24, stops[i].ref() + " is gone after " + durationText (alone) + ", before anybody knows it");
        }
    }
};

Result<std::vector<Stop>> stopsIn (const Call& c, const std::string& range)
{
    const auto& plan = *c.state->plan;
    std::size_t first = 0, last = plan.items.size() - 1;

    if (! range.empty() && range != "all" && range != "ahead")
    {
        const auto dash = std::min (range.find ('-'), range.size());
        const auto from = dsp::trimmed (std::string_view (range).substr (0, dash)), to = dash < range.size() ? dsp::trimmed (std::string_view (range).substr (dash + 1)) : from;
        const auto indexOf = [&] (std::string_view ref)
        {
            const auto id = (int) refNumber (ref, 'i');
            return (std::size_t) (std::find_if (plan.items.begin(), plan.items.end(), [id] (auto& i) { return i.id == id; }) - plan.items.begin());
        };
        first = indexOf (from);
        last = indexOf (to);
        if (first >= plan.items.size() || last >= plan.items.size() || last < first)
            return Error { "range must be two items of the plan in their order, such as 'i5-i14', or 'ahead' or 'all', and " + foreign (range, 40) + " isn't" };
    }

    std::vector<Stop> stops;
    const auto start = c.state->timeline != nullptr && ! c.state->timeline->places.empty() && ! isRunning (*c.state) ? secondsUntil (c.host, *c.state->timeline, c.state->timeline->places.front().startBeat) : 0;

    for (std::size_t i = first; i <= last; ++i)
    {
        const auto& item = plan.items[i];
        const auto* place = c.state->timeline != nullptr ? c.state->timeline->find (item.id) : nullptr;
        if ((range.empty() || range == "ahead") && isRunning (*c.state) && place != nullptr && place->endBeat <= c.host.snapshot().beat) continue;

        Stop s { &item, c.host.tracks().find (item.track), place };
        if (place != nullptr) s.startsIn = secondsUntil (c.host, *c.state->timeline, place->startBeat) - start;
        s.isKnown = s.analysis() != nullptr;
        if (s.isKnown) s.energy = energyOf (item, *s.track);
        stops.push_back (std::move (s));
    }

    if (stops.empty()) return Error { "nothing is planned ahead. Add tracks first: library, then edit" };
    return stops;
}
}

ToolReply reviewTool (const Call& c)
{
    if (c.state->plan == nullptr || c.state->plan->items.empty()) return Answer { "nothing is planned yet, so there is nothing to judge" };
    auto stops = stopsIn (c, dsp::lowerCase (dsp::trimmed (c.text ("range"))));
    if (! stops) return stops.error();
    const auto goal = c.text ("goal");
    return Answer { Review (c, std::move (*stops), goal.empty() ? c.state->goal : goal).run() };
}
}
