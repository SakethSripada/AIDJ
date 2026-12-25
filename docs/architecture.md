# Architecture

Spritz DJ is a DJ program whose main operator is an AI agent. A person can watch, and take any control at any
time. Two facts shape everything here:

- **A language model needs seconds to decide, and music doesn't wait.** So agents never play in real time.
  They write a plan ahead of the playhead, and the engine plays it to the sample.
- **An agent can only judge what it can measure.** So every stretch of a plan can be rendered before it is
  heard, by the same engine, and examined.

```
  window     keyboard, controllers        agents (MCP)
     \              |                        /
      \           booth                 control          buttons and their rules; tools and their text
       \            |                     /
                  session                                plan history, permissions, jobs, events
      /        /         \          \
  library   plan       critic     autopilot              tracks; documents; measuring; carrying on alone
      \        \         /          /
   analysis          engine                              files to facts; plan to sound
                        |
                       dsp
```

## The plan

`plan::SetPlan` is a document: items (a track, with where it is entered and left), mixes between
neighbors, layers on top for mashups, and one-shots. Nothing in it is an absolute time. An item hangs on
the one before it, and the bars of a mix count from its own start, so changing something early never
breaks what was written for later.

A mix has a style, such as `bass swap`, which writes lanes: the way of one parameter over the mix. Lanes
can then be changed one by one. A gesture is what a DJ does by hand, such as a scratch; `plan/Moves.h` writes it into
lanes when the plan is compiled. Agents read and write all of this as short text (`plan/Notation.h`).

`plan::compile` turns the document into an `engine::CompiledPlan`: segments of tape on decks, and lanes in
frames. It also returns a `Timeline`, which says where everything ended up and is what the window draws.

Changes take effect from a *fence* on, a little ahead of the playhead. What lies before it has been
decided. A new compiled plan equals the old one up to its `validFrom`, and the engine swaps a pointer.

## The engine

`engine::Engine` has no idea of bars, songs or JUCE.

- **Position, not speed.** Time is a count of frames. Where a deck is in its track follows from the tempo
  map and the track's grid at that frame. Nothing is nudged into sync, so nothing can drift.
- **Blocks of 64 frames**, always. Device blocks of any size are cut from them. Live playback and offline
  rendering run the same code and give the same samples.
- **Loops and jumps are spliced before the time stretch**, so the stretcher never sees a jump.
- **Lanes and hands.** Every parameter has the plan's value unless a hand holds it. Letting go glides back.
- A deck can be *taken* from the plan. It goes on exactly as it was and then obeys the booth. *Returning*
  it goes to where the plan is by then.

| Thread | Does |
|---|---|
| Audio | `Engine::render`. No allocation, locks, files or waiting |
| Session | Compiles and publishes plans, runs the autopilot, finishes jobs |
| Workers | Decoding, analysis, separation, rendering for the critic |
| Window | Draws from `State` and `Snapshot`, and calls the booth and the session |
| Server | Talks to agents |

## Who may do what

People, agents and the autopilot change the plan through `session::Session::edit`, which gives each change
a revision, an author and a reason. A person always wins: touching a control holds that control, and
the plan goes on underneath. An agent has a permission (observe, suggest, perform, full) that belongs to its
connection and that only a person can change. No permission lets it delete files, pass the limiter, or take
back what a person holds.

If an agent goes silent, the autopilot extends the plan before it runs out. If everything else fails, the
engine loops the end of what was planned. There is no way to silence by accident.

## Modules

Everything but the last row is plain C++20 and builds without JUCE (`-DSPRITZ_CORE_ONLY=ON`).

| Folder | Contents | May use |
|---|---|---|
| `base`, `dsp` | Results; filters, dynamics, effects | |
| `music`, `media` | Grids, tempo, keys, tracks; sound in memory | base |
| `engine` | Playing and rendering | dsp, music, media |
| `analysis` | Decoding, beats, key, sections, stems, waveforms | dsp, music, media |
| `library` | The database, search, crates, imports | music |
| `plan` | The document, its text form, styles, the compiler | engine's headers, music |
| `critic` | Rendering and measuring mixes | engine, plan, dsp |
| `booth` | What the buttons of a deck do | engine |
| `autopilot` | Choosing tracks and mixes without an agent | plan, critic, library |
| `session` | All of it running together | everything above |
| `control`, `mcp` | The tools for agents, the server and its bridge | session |
| `host` | `spritz-dj-headless` and `spritz`, without a window | control |
| `platform`, `devices`, `midi`, `ui`, `app` | JUCE, sound cards, controllers, the window | everything |

Much of `dsp`, and the way agents connect, come from [AINativeDAW](https://github.com/SakethSripada/AINativeDAW)
by the same author.
