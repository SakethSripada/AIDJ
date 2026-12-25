<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <img src="docs/images/logo-light.svg" alt="Spritz DJ" height="56">
</picture>

DJ software for macOS, Windows and Linux, free and open source.

[![Two decks, the mixer and the library in Spritz DJ](docs/images/window.png)](https://sakethsripada.github.io/SpritzDJ/)

**[Watch it, play with the stems and hear three mixes](https://sakethsripada.github.io/SpritzDJ/)**

- **Decks**: two or four, with sync, key lock and key shift, hot cues, loops, rolls, beat jump, slip and scratching
- **Stems**: vocal, melody, bass and drums of any track, separated on your computer
- **Mixer**: three-band EQ with kills, filter, eight effects on whole tracks or single stems, crossfader with a curve,
  microphone with talkover, booth output, and headphones on a second pair, a second card or a splitter cable
- **Sampler**: sixteen pads with risers and hits, your own sounds, and loops caught from a deck
- **Library**: tempo, key, energy and waveforms, with playlists, cues and grids from rekordbox and Serato. Filters,
  smart crates, and "Fits what plays"
- **Controllers**: mapped ones from Pioneer DJ, Numark, Denon DJ, Hercules, Novation, Akai and Korg, and MIDI learn
  for any other
- **Sets**: planned ahead on a timeline, with scratches, builds and drops that you can move about
- **Recording**: what you play, or a planned set exported faster than it would play, and the track list of the night

**Designed for both agents and humans.** Play it with your hands, let an agent mix, or share the decks. An agent has the
same decks, mixer and moves as you, and what you touch is always yours. [How that works](#playing-with-an-agent)

## Try it

Spritz DJ runs on macOS (Apple silicon), Windows and Linux. Versions are on the
[releases page](https://github.com/SakethSripada/SpritzDJ/releases). Newer builds, and the only ones until the first version
is out, come from the [App workflow](https://github.com/SakethSripada/SpritzDJ/actions/workflows/app.yml): open its latest
run and download one under Artifacts, which takes a GitHub account. The models for stems and beats are inside.

The builds aren't signed yet, so your system asks before it opens one. On a Mac, open it once, then allow it under System
Settings, Privacy & Security. On Windows, choose More info, Run anyway. To build it yourself, see
[Contributing](CONTRIBUTING.md#building-and-testing).

To start, add a folder of music, double-click two tracks and press play. The status line at the bottom says what the
control under your mouse does. [Decks](docs/decks.md) has the whole manual.

## Playing with an agent

Spritz DJ can also be played over MCP. Connect Claude, Codex, Gemini CLI or an agent of your own under Agents in the
settings, and it can suggest tracks or prepare whole mixes. It writes them ahead of time, as text:

```
mix(i1, i2, at=137, in=41, len=16, switch=9, style='long blend')
in.high = -14 1-5:-5 5-9:-1 9-10:0
out.low = 0 8.4-9:off
in.low  = off 9:0
```

Over 16 bars the second track comes in with its highs, and at bar 9 the bass changes hands. Between mixes an agent does
what DJs do by hand: `perform('scratch', over=i1, at=33)`, a build that leads into a drop, a chop. A mix can be rendered and
checked for clashing voices, basses and keys before anyone hears it. Whatever you touch stays yours, and if the agent
goes quiet, the autopilot carries on. [More about agents](docs/agents.md)

## Documentation

- [Decks, mixer and keyboard](docs/decks.md)
- [Controllers](docs/controllers.md)
- [Playing with an agent](docs/agents.md)
- [Architecture](docs/architecture.md)
- [Contributing](CONTRIBUTING.md)

## License

[AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com).

Making your own music? [Spritz](https://github.com/SakethSripada/SpritzDAW) is the studio from the same workshop.
