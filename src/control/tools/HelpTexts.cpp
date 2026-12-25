#include "HelpTexts.h"

namespace spritz::control
{
namespace
{
constexpr CommandHelp live[] {
    { "loop", "loop(i7, len=4, times=4, at=phrase)", "Repeats bars of the track that plays. Everything after comes later. len down to 1/16 of a bar" },
    { "exit", "exit(i7)", "Ends its loop after the round that is playing" },
    { "jump", "jump(i7, 97, at=phrase)", "Goes to another bar of the track, without a gap" },
    { "cue", "cue(i7, 3)", "Jumps to a hot cue; track shows them" },
    { "stem", "stem(i7, vocals, off, over=2, len=8)", "Level of a stem: drums, bass, melody or vocals. With len it comes back after so many bars" },
    { "eq", "eq(i7, low, -6, len=4)", "low, mid or high, in decibels or off" },
    { "fx", "fx(i7, echo, 40%, len=1)", "An effect such as echo, reverb, flanger, gate or roll, for len bars" },
    { "filter", "filter(i7, 0.3, over=4)", "One knob: below 0 takes the highs away, above 0 the lows. 0 is off" },
    { "fade", "fade(i7, -6, over=8)", "Level of the whole track" },
    { "perform", "perform(i7, 'roll build', to=phrase, len=8)", "What DJs do by hand: scratches, builds, chops, tape stops. help('moves') lists them. at= says where it begins, to= where it is over. The next bar if neither is given" },
    { "hit", "hit(i7, 'impact', at=phrase, gain=-3)", "A one-shot from the sampler" },
    { "hold", "hold(8)", "The track plays so many bars longer, and what follows comes later. Alone in its script" },
    { "skip", "skip(style='echo out')", "The next mix begins as soon as it can. Alone in its script" } };

constexpr CommandHelp session[] {
    { "control", "control('take')", "The booth, which live needs. One agent has it at a time; control('release') leaves it" },
    { "undo", "undo()", "Takes back your own latest change, as far as it hasn't been heard" },
    { "redo", "redo()", "Does again what undo took back" },
    { "accept", "accept(p3)", "Puts a proposal into the plan. Only if the human asked for it" },
    { "reject", "reject(p3)", "Closes a proposal" },
    { "goal", "goal('build to 01:00, then melodic')", "What the set should do; status and review show it" },
    { "note", "note('the floor likes piano house')", "For whichever agent comes next" },
    { "say", "say('Two tracks by Oru are too much, so I swapped one')", "Shows the human a message" },
    { "start", "start()", "Begins the set with the first item" },
    { "pause", "pause()", "Stops the sound where it is" },
    { "resume", "resume()", "Goes on after a pause" },
    { "record", "record(on)", "Records the set; record(off) ends it" },
    { "stop", "stop()", "Ends the set" } };

constexpr CommandHelp jobs[] {
    { "analyze", "analyze(t812, t90)", "Tempo, key, sections and the rest. A track has to be analyzed before it can be planned" },
    { "stems", "stems(t812, t90)", "Separates drums, bass, melody and vocals. Takes a minute or more for each track" },
    { "import", "import('/music/new')", "Adds the audio files of a folder that the human has opened" },
    { "export", "export('set.wav')", "Writes the planned set to a new file in an opened folder" },
    { "list", "list()", "What is running, and what has failed" },
    { "cancel", "cancel(j3)", "Stops a job" } };
}

std::span<const CommandHelp> liveCommands()         { return live; }
std::span<const CommandHelp> sessionCommands()      { return session; }
std::span<const CommandHelp> jobsCommands()         { return jobs; }

std::string_view guideText()
{
    return R"(How to play a good set

The loop
 status, then review: what is missing. library(after=the last item), track('t1, t2, t3') for the best few, edit, audition.
 Plan 15 minutes ahead, several tracks in one edit. Then wait as long as your client allows, with until='runway<300, human, request, problem'.
 One bar at 126 BPM lasts 1.9 seconds, and your answer takes many of them. Write moments into the plan; live is for reactions.

Choosing
 Where a track comes in and goes out matters more than how it is mixed. Come in at an intro or 16 clean bars before a drop, verse or chorus.
 Go out after the strongest section: at the outro, 16 bars after a drop, or where a break begins. Never in the middle of a sung line.
 Play at least one complete idea: a build and its drop, or a verse and its chorus. 32 bars are the least.
 Per track: techno 4 to 6 minutes, house 3 to 4, festival 1:30 to 2:45, party 1:15 to 2:30.
 Neighbors share a groove, a sound, a key or a theme. Change at most two of tempo, key, genre and energy at once.
 No artist twice within four tracks, and no track twice.

Energy
 Think in waves of 10 to 15 minutes that climb over the set. A step of more than 1.5 between tracks is an event, so make it one on purpose.
 At most three tracks in a row at 9 or more. A rest before the peak makes the peak.
 Warm-up 3 to 7, peak time 6 to 9, festival 7 to 10 with a real rest half way. Keep the biggest songs for the second half.

Keys and tempo
 The same key, one step on the wheel (8A to 7A or 9A) and the relative (8A to 8B) can be layered for as long as you like.
 Two steps (8A to 10A) lift, for at most 4 bars together. Anything else: drum bridge, echo out, cut or drop swap, so that no two melodies meet.
 key = +1 or -1 on an item can fix a clash. 2 is for vocals only.
 Up to 5 % tempo change goes unnoticed, 8 % is the limit. Beyond that: breakdown swap, tempo reset, cut, or beats=half.
 Move the tempo by 2 BPM per mix, more only where the set turns a page.

Mixing
 Usual: bass swap over 16 bars, 32 for techno and deep house, 8 for a dense set. Begin and switch at phrases, which are 8 bars, better 16.
 One bass at a time. It changes hands on the first beat of a phrase; the styles do that.
 One voice at a time. If both sing in a mix, move it, or write x7.out.vocals = 0 9:off.
 Two full tracks have about 5 dB more peak than one. Leave the levels to the styles unless audition complains.
 Don't use one style more than three times in a row. Effects lead less than a quarter of all mixes.
 loop roll, brake and spinback at most once in 10 minutes, a double drop twice an hour.
 If a grid is doubtful, only echo out, cut and tempo reset are safe.

Stems
 A voice alone shows what separation did to it. Keep something under it, or keep it short.
 For a mashup, layer the vocals of one track over another in the same key: l = layer(t5, over=i7, at=33, len=16, stems='vocals').
 Then i7.vocals = 0 33:off if the lower one sings as well. Bars in the lanes of an item count from where it comes in.

Performing
 Between mixes a set lives from small things done by hand. help('moves') lists them; perform('...', over=i7, at=33) puts one into the plan.
 A track that plays for 3 minutes can take two or three: bass out before a phrase, a build into a drop that needs one, one surprise.
 Lead into the drop with to=65: a build of 8 bars, then gap over its last beat, then hit('impact', over=i7, at=65).
 Scratch, stutter, tone play and chop need the right sound under them. track shows where a voice, a riff or bare drums begin.
 The same move at most twice in half an hour, and none over a line that people sing. In a warm-up almost none.
 A routine is a chain on neighboring bars, such as chop for 4, stutter for 1, tape stop for 1 into the drop. Listen to it with audition or review.

Checking
 Audition what is risky: every layer, voices on both sides, keys that don't fit, doubtful grids, long blends, anything you wrote by hand.
 Fix faults always and warnings if you can. The score ranks versions of one mix and says nothing about taste.
 A clean report means nothing is broken. Whether it is good is your judgment.

A long set
 Before every wait at least 10 minutes are planned. If you run out of time, any safe track beats a perfect one: suggest finds a mix by itself.
 Items marked auto came from the autopilot. Replace them if you have something better.
 Answer requests honestly: later or no is fine. Leave alone what the human holds.
 Before your conversation gets too long, leave a note('...') with what you intended.)";
}

std::string_view metricsText()
{
    return R"(What audition reports, worst first. fault: broken, fix it. warning: listen again or change it. intended: you marked it.
 beat offset: milliseconds between the beats of both tracks. Under 5 is tight, over 15 is heard
 vocal clash: bars in which both sing. Turn one off, or move the mix
 bass clash: bars with two basses. One low end at a time
 key clash: how badly the notes sound together. Shorten the overlap, use only drums, or shift one by a semitone
 loudness step: how far the level jumps or dips
 energy: 1 to 10 for every bar, as rendered
 score: 0 to 100, for ranking versions of the same mix
 The picture has both tracks' stems as they are heard, the lanes, and red bars where something is wrong.
A fault that is on purpose: x7.intended = 'bass clash')";
}
}
