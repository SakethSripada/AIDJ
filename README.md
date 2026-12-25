# Spritz DJ

A DJ program that an AI agent can play.

Connect Claude, ChatGPT, or an agent of your own, and tell it what you want to hear. It picks tracks from your
library, writes the mixes ahead of time, listens to them before you do, and plays them through a real mixing
engine with stems, key lock, effects and sample-accurate timing. You can watch it work and take any knob out
of its hands.

![The window, shortly before a mix](docs/images/window.png)

**Status:** early development, with no releases yet. Builds for macOS (Apple silicon), Windows and Linux come out of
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
