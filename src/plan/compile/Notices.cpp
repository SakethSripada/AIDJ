#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include "plan/compile/LaneWriter.h"
#include <algorithm>
#include <array>
#include <cmath>

/** What is worth knowing about a plan that works. The critic listens; this only reads, so it can say at once
    what would be a waste of time to render. */
namespace spritz::plan
{
namespace
{
using engine::DeckParam;

constexpr double step = 0.5;                    // beats
constexpr double farthest = 0.08;               // how much faster or slower a track may be
constexpr float audible = 0.25f, fullBass = 0.35f;      // -12 and -9 dB
constexpr double nearlyNever = 1.0e-3;

std::string name (const Mix& m)                 { return "x" + std::to_string (m.id); }
std::string percent (double x)                  { return dsp::printNumber (std::abs (x) * 100, 0) + "%"; }

/** How loud the parts of a voice are, as far as the lanes decide it. */
class Levels
{
public:
    explicit Levels (const Voice& v) : voice (v)
    {
        for (int i = 0; i < count; ++i) courses.emplace_back (v, engine::deckParam (0, (DeckParam) i));
    }

    float of (DeckParam p, double beat) const   { return courses[(std::size_t) p].valueAt (beat); }

    float part (Stem stem, DeckParam band, double beat) const
    {
        const bool isFiltered = stem == Stem::bass && of (DeckParam::highPass, beat) > 200;
        const float ofStem = voice.track->hasStems ? of ((DeckParam) ((int) DeckParam::drums + (int) stem), beat) : 1.0f;
        return isFiltered ? 0.0f : of (DeckParam::fader, beat) * of (band, beat) * ofStem;
    }

    bool isSinging (double beat) const
    {
        const double at = voice.route.trackAt (beat);
        const auto& spans = voice.track->analysis->vocals;
        return std::any_of (spans.begin(), spans.end(), [at] (auto& s) { return at >= s.start && at < s.end; }) && part (Stem::vocals, DeckParam::mid, beat) > audible;
    }

    bool hasBass (double beat) const
    {
        const double bar = voice.route.trackAt (beat) / 4;
        for (const auto& s : voice.track->analysis->sections)
            if (bar >= s.bar && bar < s.end())
                return s.hasBass && part (Stem::bass, DeckParam::low, beat) > fullBass;

        return part (Stem::bass, DeckParam::low, beat) > fullBass;
    }

private:
    static constexpr int count = (int) DeckParam::fx;
    const Voice& voice;
    std::vector<ParamCourse> courses;
};

/** The first and last beat in which something is true, and for how long in all. */
struct Stretch
{
    double first = 0, last = 0, beats = 0;

    void add (double beat)                      { if (beats == 0) first = beat; last = beat + step; beats += step; }
    std::string text (const MixSpan& m) const   { return "from bar " + printBar ((first - m.start) / 4) + " to " + printBar ((last - m.start) / 4) + " of " + name (*m.mix); }
};

bool isIntended (const Mix& m, std::string_view fault)
{
    return std::find (m.intended.begin(), m.intended.end(), fault) != m.intended.end();
}

class Reader
{
public:
    Reader (const Draft& d, const TempoMap& t, const CompileOptions& o) : draft (d), tempo (t), fence (fenceBeat (o)) {}

    std::vector<std::string> read()
    {
        for (const auto& mix : draft.mixes)
            if (mix.end > fence)
            {
                timing (mix);
                sound (mix);
                afterwards (mix);
            }

        for (const auto& v : draft.voices)
            if (v.end > fence) voice (v);

        return std::move (notices);
    }

private:
    void say (std::string text)                 { notices.push_back (std::move (text)); }

    void timing (const MixSpan& m)
    {
        if (m.start < fence - nearlyNever && ! m.to->hasBegun)
            say (name (*m.mix) + " begins " + dsp::printNumber (fence - m.start, 1) + " beats before what can still be changed, so " + m.to->name() + " comes in late, in the middle of it");

        if (m.from->in != nullptr && m.start < m.from->inEnd() - nearlyNever)
            say (name (*m.mix) + " begins before " + name (*m.from->in) + " is over; from there its lanes decide about " + m.from->name());

        if (m.from->route.end() < m.end - 0.5 && Levels (*m.from).of (DeckParam::fader, m.from->end - 0.1) > 0.05f)
            say (m.from->name() + " is over at bar " + printBar ((m.from->route.end() - m.start) / 4) + " of " + name (*m.mix) + ", before the mix is; begin earlier, or loop it with out.loop");

        if (laneOf (m.mix->outLanes, "loop") == nullptr) phrase (m, *m.from, m.from->route.trackAt (m.change - nearlyNever) + nearlyNever / m.from->ratio());
        phrase (m, *m.to, m.to->route.trackAt (m.change));

        for (const auto* v : { m.from, m.to })
            if (const auto c = v->track->analysis->gridConfidence; c < 0.6f && m.end - m.start > 4 * 4)
                say ("the beats of t" + std::to_string (v->track->id) + " (" + v->name() + ") are uncertain; a short mix such as 'echo out' is safer in " + name (*m.mix));
    }

    void phrase (const MixSpan& m, const Voice& v, double trackBeat)
    {
        const auto& phrases = v.track->analysis->phrases;
        if (phrases.empty()) return;
        const double bar = trackBeat / 4;
        const auto nearest = *std::min_element (phrases.begin(), phrases.end(), [bar] (int a, int b) { return std::abs (a - bar) < std::abs (b - bar); });
        if (std::abs (nearest - bar) < 0.01) return;
        say (name (*m.mix) + " switches at bar " + printBar (bar) + " of " + v.name() + ", where no phrase starts; the nearest is at " + printBar (nearest));
    }

    void sound (const MixSpan& m)
    {
        const Levels from (*m.from), to (*m.to);
        const double end = std::min (m.end, m.from->end);
        Stretch voices, basses, chords;

        for (double beat = m.start; beat < end - nearlyNever; beat += step)
        {
            if (from.isSinging (beat) && to.isSinging (beat)) voices.add (beat);
            if (from.hasBass (beat) && to.hasBass (beat)) basses.add (beat);
            if (std::min (from.part (Stem::melody, DeckParam::mid, beat), to.part (Stem::melody, DeckParam::mid, beat)) > audible) chords.add (beat);
        }

        if (voices.beats > 1.5 && ! isIntended (*m.mix, "vocal clash")) say ("both sing " + voices.text (m) + "; turn one off, or use 'vocal over'");
        if (basses.beats > 4 && ! isIntended (*m.mix, "bass clash")) say ("both basses play " + basses.text (m) + "; turn one low off when the other comes");

        const auto &keyA = m.from->track->analysis->key, &keyB = m.to->track->analysis->key;
        if (! keyA || ! keyB || chords.beats < 16 || isIntended (*m.mix, "key clash")) return;
        const auto a = keyA->transposed (m.from->item->semitones), b = keyB->transposed (m.to->item->semitones);
        if (! isCompatible (a, b)) say (a.name() + " and " + b.name() + " sound together " + chords.text (m) + ", which don't fit; 'drum bridge' and 'echo out' avoid it");
    }

    /** What a hand-written lane leaves behind for the rest of the track. */
    void afterwards (const MixSpan& m)
    {
        const auto& v = *m.to;
        if (v.outStart <= m.end + nearlyNever) return;

        for (const auto& lane : m.mix->inLanes)
        {
            const auto id = findParam (lane.param);
            if (! id || lane.isFromStyle || engine::infoFor (*id).unit != engine::ParamInfo::Unit::gain) continue;
            if (ParamCourse (v, *id).valueAt (v.outStart - nearlyNever) < 0.03f)
                say (v.name() + "." + std::string (printedName (*id)) + " stays off after " + name (*m.mix) + "; if it should come back, add the bar, such as " + printBar (m.mix->bars + 1) + ":0");
        }
    }

    void voice (const Voice& v)
    {
        stretch (v);

        for (const auto& loop : v.isLayer() ? v.layer->loops : v.item->loops)
            if ((loop.bar + loop.bars) * 4 > v.route.trackAt (v.route.end()) + nearlyNever || loop.bar * 4 < v.route.trackAt (v.start) - nearlyNever)
                say (v.name() + ": the loop at bar " + printBar (loop.bar) + " isn't in the part that is heard");

        if (v.track->hasStems) return;

        if (v.isLayer() && v.layer->stems != allStems)
            say (v.name() + ": t" + std::to_string (v.track->id) + " has no stems yet, so only its bands are turned down; separate it first");

        const auto check = [&] (const std::vector<Lane>& lanes, const std::string& where)
        {
            for (const auto& lane : lanes)
            {
                const auto id = findParam (lane.param);
                const bool isStem = id && id->index >= (int) DeckParam::drums && id->index <= (int) DeckParam::vocals;
                if (isStem && ! lane.isFromStyle)
                    say (where + "." + std::string (printedName (*id)) + " does nothing: t" + std::to_string (v.track->id) + " has no stems yet; use " + (id->index <= (int) DeckParam::bass ? "low" : "mid") + ", or separate it first");
            }
        };

        check (v.lanes(), v.name());
        if (v.in != nullptr) check (v.in->inLanes, name (*v.in) + ".in");
        if (v.out != nullptr) check (v.out->outLanes, name (*v.out) + ".out");
    }

    void stretch (const Voice& v)
    {
        const double own = v.bpm();
        double worst = 0;

        // Only where it is heard: before the switch a track often waits with its fader down.
        const ParamCourse fader (v, engine::deckParam (0, DeckParam::fader));
        for (double beat = v.start; beat < v.end; beat += 4)
            if (fader.valueAt (beat) > 0.05f)
                if (const double d = tempo.bpmAt (tempo.frameAt (beat)) / own - 1; std::abs (d) > std::abs (worst)) worst = d;

        if (std::abs (worst) <= farthest) return;
        auto text = v.name() + " plays " + percent (worst) + (worst > 0 ? " faster" : " slower") + " than it was made";

        for (const double fold : { 0.5, 2.0 })
            if (const double folded = (1 + worst) / fold - 1; std::abs (folded) < farthest)
            {
                say (text + "; at tempo ratio " + dsp::printNumber (v.ratio() * fold, 2) + " it would be " + percent (folded));
                return;
            }

        say (text + "; 'echo out', 'cut' and 'tempo reset' change the tempo without that");
    }

    const Draft& draft;
    const TempoMap& tempo;
    double fence;
    std::vector<std::string> notices;
};
}

std::vector<std::string> findNotices (const Draft& draft, const TempoMap& tempo, const CompileOptions& options)
{
    auto notices = Reader (draft, tempo, options).read();
    notices.insert (notices.begin(), draft.notices.begin(), draft.notices.end());
    return notices;
}
}
