#include "MixMaker.h"
#include "TestMusic.h"
#include <cstdio>
#include <ctime>
#include <functional>

using namespace spritz;
using namespace spritz::critic::test;
using critic::Finding;

namespace
{
/** A mix with one fault, or with none. */
struct Case
{
    std::string name;
    std::vector<std::string> expected;          // one of these has to be found; empty: a good mix
    MixSketch sketch;
    std::function<void (TestMusic&)> prepare {};
};

TrackAnalysis known (const TestMusic& music, const std::string& name)   { return *music.find (music.id (name))->analysis; }

auto shiftGrid (std::string track, double milliseconds)
{
    return [=] (TestMusic& music) { auto a = known (music, track); a.grid = a.grid.shiftedBy (milliseconds / 1000); music.replace (music.id (track), a); };
}

auto moveDownbeat (std::string track, int beats)
{
    return [=] (TestMusic& music) { auto a = known (music, track); a.grid = a.grid.withDownbeatMoved (beats); music.replace (music.id (track), a); };
}

auto forgetKey (std::string track)
{
    return [=] (TestMusic& music) { auto a = known (music, track); a.key.reset(); music.replace (music.id (track), a); };
}

std::vector<Case> goodMixes()
{
    return {
        { "bass swap, outro over intro", {}, { "house_am_124", "house_em_126", "bass swap", 136, 0 } },
        { "bass swap into a drop", {}, { "house_am_124", "house_em_126", "bass swap", 128, 8 } },
        { "bass swap, melodic", {}, { "melodic_gm_123", "melodic_cm_122", "bass swap", 152, 0 } },
        { "long blend", {}, { "melodic_cm_122", "melodic_gm_123", "long blend", 128, 16, 32, 16 } },
        { "short blend", {}, { "disco_cm_118", "melodic_cm_122", "short blend", 108, 12, 8, 4 } },
        { "bass swap to a song", {}, { "house_em_126", "dancepop_g_128", "bass swap", 120, 0 } },
        { "echo out", {}, { "pop_c_104", "house_am_124", "echo out", 91, 15, 2, 1 } },
        { "cut", {}, { "hiphop_csharpm_90", "trap_ebm_140", "cut", 76, 8, 0, 0 } },
        { "drop swap", {}, { "house_am_124", "house_em_126", "drop swap", 96, 40, 8, 8 } },
        { "drum bridge", {}, { "dnb_dm_174", "dnb_bb_172", "drum bridge", 176, 16, 16, 16 } },
        { "breakdown swap", {}, { "melodic_gm_123", "techno_fm_134", "breakdown swap", 88, 80, 16, 8 } },
        { "vocal over", {}, { "house_am_124", "house_em_126", "vocal over", 104, 8, 32, 8 } },
        { "stem relay", {}, { "melodic_cm_122", "melodic_gm_123", "stem relay", 128, 56, 32, 16 } },
        { "filter fade", {}, { "disco_cm_118", "melodic_cm_122", "filter fade", 104, 8, 16, 8 } },
        { "loop roll", {}, { "trap_ebm_140", "futurebass_ab_150", "loop roll", 92, 68, 4, 4 } },
        { "brake", {}, { "hiphop_csharpm_90", "pop_c_104", "brake", 75, 23, 1, 1 } },
        { "tempo reset", {}, { "trance_fsharpm_138", "house_em_126", "tempo reset", 124, 12, 4, 4 } },
        { "drums only", {}, { "techno_fm_134", "trance_fsharpm_138", "drums only", 136, 0 } },
        { "loop out", {}, { "dancepop_g_128", "house_em_126", "loop out", 116, 0 } },
        { "techno into techno", {}, { "techno_fm_134", "melodic_cm_122", "bass swap", 136, 8 } },
        { "double drop", {}, { "melodic_gm_123", "melodic_cm_122", "double drop", 104, 56, 32, 16 } },
        { "vocal hand-off", {}, { "dancepop_g_128", "house_em_126", "vocal hand-off", 80, 24, 16, 8 } },
    };
}

/** Good ones that something is done to. */
std::vector<Case> brokenMixes()
{
    const MixSketch plain { "house_am_124", "house_em_126", "bass swap", 136, 0 }, full { "house_am_124", "house_em_126", "bass swap", 128, 8 },
                    melodic { "melodic_gm_123", "melodic_cm_122", "bass swap", 152, 0 }, song { "house_em_126", "dancepop_g_128", "bass swap", 120, 0 };
    std::vector<Case> all;
    const auto add = [&] (std::string name, std::vector<std::string> expected, MixSketch sketch, std::function<void (TestMusic&)> prepare = {})
    { all.push_back ({ std::move (name), std::move (expected), std::move (sketch), std::move (prepare) }); };
    const auto with = [] (MixSketch s, auto change) { change (s); return s; };

    for (const auto& base : { plain, full, melodic, song })
    {
        for (const double ms : { 30.0, -40.0, 80.0 }) add ("beat offset " + std::to_string ((int) ms) + " ms", { "beat offset" }, base, shiftGrid (base.to, ms));
        add ("wrong downbeat, entered a beat late", { "downbeat offset" }, with (base, [] (auto& s) { s.in += 0.25; }));
        add ("wrong downbeat, entered two beats late", { "downbeat offset" }, with (base, [] (auto& s) { s.in += 0.5; }));
        add ("wrong downbeat in the grid", { "downbeat offset" }, base, moveDownbeat (base.to, 1));
        add ("phrase, new track 3 bars late", { "phrase offset" }, with (base, [] (auto& s) { s.in += 3; }));
        add ("phrase, old track 2 bars early", { "phrase offset" }, with (base, [] (auto& s) { s.at -= 2; }));
        add ("both basses", { "bass clash" }, with (base, [] (auto& s) { s.lanes = { "out.low = 0", "in.low = 0" }; }));
        add ("6 dB too loud", { "loudness step" }, with (base, [] (auto& s) { s.gainIn = 6; }));
        add ("7 dB too quiet", { "loudness step" }, with (base, [] (auto& s) { s.gainIn = -7; }));
        add ("hole", { "energy hole" }, with (base, [] (auto& s) { s.lanes = { "out.vol = 0 3-7:-24 17:off", "in.vol = off 3:-24 11-15:0" }; }));
        add ("old track stops dead", { "cut tail" }, with (base, [] (auto& s) { s.lanes = { "out.vol = 0 7:off", "out.mid = 0", "out.high = 0" }; }));
        add ("two bars of nothing", { "silence" }, with (base, [] (auto& s) { s.lanes = { "out.vol = 0 7:off", "in.vol = off 9:0" }; }));
        add ("far too hot", { "clipping" }, with (base, [] (auto& s) { s.gainIn = 9; s.gainOut = 9; }));
    }

    add ("semitone apart, both melodies", { "key clash" }, { "house_am_124", "techhouse_bbm_126", "", 104, 40, 16, 8, { "out.vol = 0 13-17:off", "out.low = 0 9:off", "in.low = off 9:0", "out.vocals = off", "in.vocals = off" } });
    add ("tritone apart", { "key clash" }, { "melodic_gm_123", "melodic_cm_122", "", 120, 72, 16, 8, { "out.vol = 0 13-17:off", "out.low = 0 9:off", "in.low = off 9:0" }, 0, 0, 1 }, forgetKey ("melodic_cm_122"));
    add ("semitone apart, unknown", { "key clash" }, { "house_am_124", "house_em_126", "bass swap", 128, 8, 16, 8, {}, 0, 0, -6 }, forgetKey ("house_em_126"));
    add ("semitone apart, trance", { "key clash" }, { "techno_fm_134", "trance_fsharpm_138", "", 120, 80, 16, 8, { "out.vol = 0 13-17:off", "out.low = 0 9:off", "in.low = off 9:0" } });
    add ("two songs at once", { "vocal clash" }, { "house_am_124", "dancepop_g_128", "", 104, 72, 16, 8, { "out.vol = 0 13-17:off", "out.low = 0 9:off", "in.low = off 9:0" } });
    add ("two songs at once, pop", { "vocal clash" }, { "disco_cm_118", "melodic_cm_122", "", 96, 32, 16, 8, { "out.vol = 0 13-17:off", "out.low = 0 9:off", "in.low = off 9:0" } });
    add ("voices meet for 2 bars", { "vocal clash" }, { "house_am_124", "house_em_126", "", 128, 26, 16, 8, { "out.vol = 0 9:0 13-17:off", "out.low = 0 9:off", "in.low = off 9:0" } });
    add ("cut in the middle of a line", { "voice cut" }, { "disco_cm_118", "house_em_126", "cut", 72, 16, 0, 0 });
    add ("cut in the middle of a rap", { "voice cut" }, { "hiphop_csharpm_90", "trap_ebm_140", "cut", 68, 8, 0, 0 });
    add ("64 bars of both", { "too long" }, { "melodic_gm_123", "melodic_cm_122", "", 88, 72, 64, 32, { "out.low = 0 33:off", "in.low = off 33:0", "out.vol = 0 65:off" } });
    add ("80 bars of both", { "too long" }, { "techno_fm_134", "melodic_cm_122", "long blend", 80, 0, 80, 40 });
    add ("two drops at full level", { "mud" }, { "melodic_gm_123", "melodic_cm_122", "", 120, 72, 16, 8, { "out.low = 0 9:off", "in.low = off 9:0", "out.vol = 0 16-17:off" } });
    add ("two drops at full level, house", { "mud" }, { "house_em_126", "dancepop_g_128", "", 88, 32, 16, 8, { "out.low = 0 9:off", "in.low = off 9:0", "out.vol = 0 16-17:off", "out.vocals = off" } });
    add ("enters before its first sound", { "silence" }, { "dnb_dm_174", "dnb_bb_172", "cut", 192, -3, 0, 0 });
    add ("stretched by 18 %", { "stretch" }, { "pop_c_104", "house_am_124", "bass swap", 76, 0, 16, 8 });
    add ("no bass for 6 bars", { "bass gap" }, { "house_am_124", "house_em_126", "bass swap", 128, 8, 16, 8, { "out.low = 0 3:off", "in.low = off 9:0" } });
    return all;
}

std::string levelOf (const Finding& f)      { return f.level == Finding::Level::fault ? "FAULT" : "warning"; }
}

/** calibrate [good|broken|all] [part of a name] [-v: every value] [-m: without stems] */
int main (int argc, char** argv)
{
    std::string which = argc > 1 ? argv[1] : "all", only;
    bool isVerbose = false, withStems = true;
    for (int i = 2; i < argc; ++i)
    {
        const std::string word = argv[i];
        if (word == "-v") isVerbose = true;
        else if (word == "-m") withStems = false;
        else only = word;
    }

    std::vector<Case> cases;
    if (which != "broken") for (auto& c : goodMixes()) cases.push_back (c);
    if (which != "good") for (auto& c : brokenMixes()) cases.push_back (c);

    TestMusic original (musicFolder());
    original.withStems = withStems;
    int good = 0, clean = 0, faulty = 0, broken = 0, found = 0, asFault = 0;

    for (const auto& c : cases)
    {
        if (c.name.find (only) == std::string::npos) continue;
        TestMusic music (musicFolder());
        music.withStems = withStems;
        if (c.prepare) c.prepare (music);

        const critic::Sources sources { music, [&] (TrackId id) { return original.sound (id); }, {} };
        try
        {
            const auto request = requestFor (c.sketch, music);
            (void) sources.asset (request.plan.items[0].track);
            (void) sources.asset (request.plan.items[1].track);
            const auto started = std::clock();
            const auto heard = critic::audition (request, sources);
            if (! heard) { std::printf ("%s: %s\n", c.name.c_str(), heard.error().message.c_str()); continue; }

            bool isFound = false, isFault = false, isClean = true;
            std::string text;
            for (const auto& f : heard->report.findings)
            {
                const bool isWanted = std::find (c.expected.begin(), c.expected.end(), f.id) != c.expected.end();
                if (f.level != Finding::Level::fine)
                {
                    isClean = false;
                    isFound = isFound || isWanted;
                    isFault = isFault || (isWanted && f.level == Finding::Level::fault);
                }
                if (f.level != Finding::Level::fine || isVerbose || isWanted)
                    text += "    " + std::string (isWanted ? "* " : "  ") + (f.level == Finding::Level::fine ? "fine" : levelOf (f)) + " " + f.id + " (" + std::to_string (f.value) + "): " + f.text + (f.advice.empty() ? "" : " -> " + f.advice) + "\n";
            }

            if (c.expected.empty()) { ++good; clean += isClean; faulty += heard->report.hasFault(); }
            else                    { ++broken; found += isFound; asFault += isFault; }
            std::printf ("%s %-42s %s>%s  score %.0f  %.1f s\n%s", c.expected.empty() ? (isClean ? "ok  " : "LOUD") : (isFault ? "ok  " : isFound ? "weak" : "MISS"),
                         c.name.c_str(), c.sketch.from.c_str(), c.sketch.to.c_str(), heard->report.score, (double) (std::clock() - started) / CLOCKS_PER_SEC, text.c_str());
            std::fflush (stdout);
        }
        catch (const std::exception& problem) { std::printf ("%s: %s\n", c.name.c_str(), problem.what()); }
    }

    std::printf ("good mixes: %d, without any finding: %d, with a fault: %d\nbroken mixes: %d, found: %d, as a fault: %d\n", good, clean, faulty, broken, found, asFault);
}
