# AIDJ

A DJ program that an AI agent can play.

Connect Claude, ChatGPT, or an agent of your own, and tell it what you want to hear. It picks tracks from your
library, writes the mixes ahead of time, listens to them before you do, and plays them through a real mixing
engine with stems, key lock, effects and sample-accurate timing. You can watch it work and take any knob out
of its hands.

**Status:** early development. There are no releases yet.

## How it works

A language model takes seconds to think, so it can't press buttons in time with the music. In AIDJ it doesn't
have to. The agent writes a plan of the set, minutes ahead, and can change it until just before it is heard.
The engine plays the plan. If the agent goes quiet, the autopilot carries on.

It is also a DJ program for people: decks, mixer, hot cues, loops, stems, effects, a library that reads
rekordbox and Serato collections, and controllers.

## Documentation

- [Playing with an agent](docs/agents.md)
- [Architecture](docs/architecture.md)
- [Contributing](CONTRIBUTING.md)

## License

[AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com).
