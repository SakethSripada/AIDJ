<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <img src="docs/images/logo-light.svg" alt="Spritz DJ" height="56">
</picture>

A DJ program that an AI agent can play.

Connect Claude, ChatGPT, or an agent of your own, and tell it what you want to hear. It picks tracks from your
library, writes the mixes ahead of time, listens to them before you do, and plays them through a real mixing
engine with stems, key lock, effects and sample-accurate timing. You can watch it work and take any knob out
of its hands.

**[Watch it play, and hear three of its mixes](https://sakethsripada.github.io/SpritzDJ/)**

[![The window during a mix](docs/images/window.png)](https://sakethsripada.github.io/SpritzDJ/)

## A mix, as the agent writes it

```
mix(i1, i2, at=137, in=41, len=16, switch=9, style='long blend')
in.high = -14 1-5:-5 5-9:-1 9-10:0
out.low = 0 8.4-9:off
in.low  = off 9:0
```

Over 16 bars the second track comes in with its highs, and at bar 9 the bass changes hands. The agent can have it
rendered and scored before anyone hears it, and gets an answer like this one:

```
FAULT: vocal clash, both sing for 5.2 s, from bar 6.4 to 18. Try: turn i3.vocals off while it lasts
fine: downbeat offset (bars start together), key clash (6A and 6A fit), bass clash (one low end at a time)
```

## Try it

Spritz DJ is in early development and has no releases yet. Builds for macOS (Apple silicon), Windows and Linux come out of
the [App workflow](https://github.com/SakethSripada/SpritzDJ/actions/workflows/app.yml): open its latest run and download
one under Artifacts, which takes a GitHub account. The models for stems and beats are inside. The builds aren't signed
yet, so macOS and Windows ask before they open one. To build it yourself, see
[Contributing](CONTRIBUTING.md#building-and-testing).

To start, add a folder of music, connect an agent under Agents in the settings, and tell it what to play. Without one,
Start Set lets the autopilot choose.

## How it works

A language model takes seconds to think, so it can't press buttons in time with the music. In Spritz DJ it doesn't
have to. The agent writes a plan of the set, minutes ahead, and can change it until just before it is heard.
The engine plays the plan. If the agent goes quiet, the autopilot carries on.

It is also a DJ program for people: decks, mixer, hot cues, loops, stems, effects, a library that reads
rekordbox and Serato collections, and controllers.

## Documentation

- [Playing with an agent](docs/agents.md)
- [Decks, mixer and keyboard](docs/decks.md)
- [Controllers](docs/controllers.md)
- [Architecture](docs/architecture.md)
- [Contributing](CONTRIBUTING.md)

## License

[AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com).

Making music rather than playing it? [Spritz](https://github.com/SakethSripada/SpritzDAW) is the studio that goes with it.
