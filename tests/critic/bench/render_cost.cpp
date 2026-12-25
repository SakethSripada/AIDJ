#include "TestMusic.h"
#include "plan/Styles.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>

/** Where the time of an audition goes: render_cost [with stems: 1 or 0] [bars]. */
int main (int argc, char** argv)
{
    using namespace spritz;
    critic::test::TestMusic music (critic::test::musicFolder());
    music.withStems = argc < 2 || std::atoi (argv[1]) != 0;
    const double bars = argc > 2 ? std::atof (argv[2]) : 48;

    plan::SetPlan p;
    plan::Item a, b;
    a.id = 1; a.track = music.id ("house_am_124");
    b.id = 2; b.track = music.id ("house_em_126");
    p.items = { a, b };
    plan::Mix m;
    m.id = 3; m.from = 1; m.to = 2; m.atBar = 128; m.bars = 16; m.switchBar = 8; m.style = "bass swap";
    p.mixes = { m };
    if (! plan::applyStyle (p.mixes[0], p, music)) return 1;

    plan::CompileOptions options;
    options.asset = [&] (TrackId t) { return music.sound (t); };
    const auto compiled = plan::compile (p, music, options);
    if (! compiled) return 1;

    engine::RenderRequest r;
    r.plan = compiled->plan;
    r.withDecks = true;
    r.config.decks = 2;
    const double middle = compiled->timeline->mixes[0].startBeat + 32;
    r.from = (Frame) compiled->plan->tempo.frameAt (middle - bars * 2);
    r.to = (Frame) compiled->plan->tempo.frameAt (middle + bars * 2);

    const auto before = std::clock();
    const auto sound = engine::render (r);
    std::printf ("%.1f s rendered in %.2f s of processor time\n", (double) sound.master[0].size() / 44100, (double) (std::clock() - before) / CLOCKS_PER_SEC);
}
