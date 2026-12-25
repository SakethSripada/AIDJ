# Decks

What the buttons do. The same rules hold for the mouse, the keyboard, a controller and an agent.
The code is in `src/booth`, and `tests/booth` checks these tables on the rendered sound.

## Playing and cueing

| The deck | CUE | PLAY |
|---|---|---|
| plays | stops and goes to the cue | stops where it is |
| stands at the cue | plays as long as CUE is held, then goes back | plays |
| stands elsewhere | sets the cue here | plays |
| plays because CUE or a pad is held | plays from the cue | keeps playing, and letting go does nothing |
| is held still on the platter | sets the cue here | decides whether it plays when the hand lets go |
| is at the end of the track | goes to the cue | does nothing |
| brakes | stops and goes to the cue | speeds up again |

With the setting "CUE plays when you let go", CUE goes to the cue and plays once it is released.

| Lamp | On | Blinks fast | Blinks slowly | Off |
|---|---|---|---|---|
| PLAY | playing | | loaded and standing | empty, at the end, or only as long as something is held |
| CUE | at the cue, or held | standing elsewhere | | playing, or empty |

| Pad | Deck plays | Deck stands |
|---|---|---|
| with a cue | jumps there, in time | plays from there as long as it is held |
| with a loop | jumps there if it has to and loops; again: the loop ends | loops as long as it is held |
| empty | stores what you hear now, or the loop if one is on | stores where the deck stands |
| Shift | clears it; undo brings it back | the same |

If several inputs hold a button, the last one to let go counts. If the window loses the keyboard or a
controller is unplugged, everything it held is released, and nothing starts to play because of that.

## Staying in time

With quantize on, cues and loops are set to the closest beat, or to 1/4, 1/2 or 4 beats if you set that.

Pressing is never exactly on the beat, and what you hear is a few milliseconds older than what the computer
is working on. Both are taken into account: press a pad 30 ms late and the track lands 30 ms behind the
cue, so it stays in time with the other deck. The same goes for PLAY, RELOOP and clicks on the waveform.

Quantize does nothing if the beats of a track aren't known, or are only a guess. What you hear while CUE or a
pad is held always starts exactly at the cue.

## Sync and tempo

| SYNC | |
|---|---|
| beat | follows the tempo of the set and stays on its beats |
| tempo | follows the tempo; where the beats fall is up to you |
| off | keeps the tempo it had, on its own fader |

- The first track plays at its own tempo and gives it to the set. Later ones follow, at half or double time where
  that is closer.
- The tempo belongs to the set. Stopping, scratching, ejecting or turning down a deck changes it for nobody.
- The fader of a deck in sync moves all decks that are in sync. The range (8 % at first) limits the fader and
  never changes the tempo by itself.
- Bending moves a track by 4 % as long as it is held, or 1 % for the fine one. What it moved stays moved. SYNC off and
  on takes it back.
- Pressing SYNC while another deck is heard goes by that deck, even if it isn't in sync itself.

## Key

| | |
|---|---|
| Key lock | on at first; holds the key while the tempo changes, and pauses during scratches and brakes |
| Up, down | by a semitone, 12 at most; back to normal with the next track |
| Key sync | the smallest shift, 2 semitones at most, that fits what the other deck sounds like now; again: back |

## Loops, rolls and jumps

| | |
|---|---|
| Loop | from the closest beat, also if that is a little ahead; the same size again ends it, another size changes its end |
| Under one beat | the closest place that fits the size, not the beat |
| Half, double | the start stays; if the playhead is outside then, it moves by whole loops |
| IN, OUT | set the ends; hold them to move them along with the track |
| RELOOP | on: off. Before the loop: waits for it. Inside: on. After it: jumps to its start in time |
| Jump | takes a loop along, never ends a track, and may go up to 32 beats before its start |
| Move loop | the playhead comes along only if it has to |
| Roll | a loop as long as it is held, and then the track is where it would have been; LOOP keeps it |

If the only track that plays runs out, its last 4 beats with sound are repeated instead of leaving silence.
This can be switched off.

## Slip, reverse and brake

| | |
|---|---|
| Slip | the track goes on underneath pauses, scratches, loops, pads and reverse, and is where it would have been afterwards |
| Reverse, held | always covers the track like slip |
| Reverse, switched | really goes back, and stops at the start |
| Brake, spinback | like a record; ends in a pause |

## Loading

A track isn't loaded to a deck that plays, not even with its fader down, nor to one that the plan needs within 32
beats. This is checked again when the file has been read. Holding Alt loads anyway.

- It starts at its main cue, else at the first hot cue, else just before the first sound.
- If the file can't be read, the old track stays. If you choose several quickly, the last one counts.
- An analysis that comes later changes the beats and the loudness once the deck stands, and never the place.
- Stems that come later slip in under the playing track.

| Back to normal with a new track | Stays |
|---|---|
| place, cue, loop, slip, bends | size of loops, quantize, key lock, sync, tempo range |
| key shift, tempo without sync | faders and headphones |
| trim, mutes and levels of stems, kills | equalizer and filter, unless you set that they go back too |

Copying a deck gives the same sound to the sample: place, tempo, key, loop and stems, but nothing of the mixer.
Eject does nothing while a deck plays. On an empty deck it brings the last track back, where it was.

## Mixer

| | |
|---|---|
| Mute, solo, kill | lie over the knobs, which may move underneath; a click switches, holding is only for as long |
| Filter | left takes the highs away, right the lows; nothing happens in the middle 3 % |
| Headphones | any number of decks; with Shift only this one |
| Cue mix | left the decks that you listen to ahead, right the master |
| Crossfader | a click on the number of a channel gives it a side; the curve goes from a slow blend to a cut, under the three dots |
| Microphone | the music steps back while somebody speaks; a right click has its level and the way it steps back |
| Booth, Phones | levels of their own, after the master |

What you listen to ahead needs outputs of its own: a card with four of them, a second card, or a splitter cable on
one stereo output, which then carries the master on its left side and the headphones on its right. All three are under
Settings, Audio, Headphones.

A double click puts a knob or fader back where it began. If you hold it against the plan, a right click gives it back.

## Effects

Echo, reverb and flanger stand under each deck. Click the name to switch one on, hold it to have it for as long, and
drag for its amount. A click on the number at its right has the rest: length, sound, which stems it is on, and another
effect in its place.

## Sampler

Sixteen sounds lie on the pads called Sample: eight on the left deck and eight on the right. Risers, sweeps, impacts, claps
and a horn come with the program.

| | |
|---|---|
| Click a pad | plays its sound, in time with the set if it has a length in beats |
| Drop a file on a pad, or right click, Choose a file | puts a sound of your own there |
| Right click, Catch the loop | puts the loop of a deck on the pad, or what it just played, with the stems that are on |
| Right click | whether it plays once, in a loop or as long as it is held; its length, level and name; stop all samples |

Pads stay as they are until the next time. They have a level of their own, Samples, and controllers can play them as
`sample 1` to `sample 16`.

## The waves

| | |
|---|---|
| Drag | nudges a deck that plays, and moves one that stands |
| Right click | puts a move there, such as a scratch or a build, if the deck plays from the plan; the beat grid, colors |
| Drag what is planned | sooner or later; Delete takes it out |
| Wheel | zoom; sideways looks ahead |

[Playing with an agent](agents.md#performing) lists the moves.

## Library

Type to search, or narrow the list down with Filter. Both are the same text: `bpm=122..128 key~8A energy>=7 stems=yes`
finds energetic tracks that fit 8A. "Fits what plays" sorts by what follows best now.

| | |
|---|---|
| Double click, or Enter | loads to the deck that is free |
| P | plays the track in the headphones, over the cue |
| Right click | load, add to the set or a crate, analyze, separate into stems |
| File, Export This List | writes what is shown as a playlist for other programs |
| File, Export What Was Played | writes the track list of the night, with times |

## Menus and settings

Every command is in the menus: in the menu bar on a Mac, and under the button at the top left everywhere. The keys stand
beside the commands, and all of them under Help, Keys.

Settings, Playing has what DJs disagree about: whether CUE plays while it is held or once it is let go, how fine quantize
is, where a track starts and what goes back when it is loaded, whether the last beats repeat when nothing follows, and how
long brakes and spinbacks take.

## Keys

| Key | |
|---|---|
| 1 to 4 | choose the deck that the other keys play |
| Space, Q, E | play, cue, sync |
| A S D F, Z X C V | the eight pads |
| I, O, U, L | loop in, loop out, reloop, loop on and off |
| [ and ] | half and double the loop |
| , and . | nudge back and forward, as long as they are held |
| H, M | headphones, microphone |
| Shift Left, Shift Right | load what is chosen to the left or right |
| Tab | big library |
| T | take over from the plan, or give back |
| Cmd or Ctrl Z, F, R | undo, search, record |

## You and the plan

| You touch | |
|---|---|
| PLAY, CUE, pads, loops, the waveform, the platter, SYNC, key lock | the deck is yours and goes on from where it is, without a seam; the others stay with the plan |
| a fader or a knob | only that one is yours, until you let go of it |
| the tempo | the tempo of the set is yours |
| "Give back" | the deck goes to where the plan is by now, with a short fade |

An agent uses the same buttons, and can't move what you hold. It is told so, and why. You can always take what an
agent holds.
