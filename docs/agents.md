# Playing with an agent

Any program that speaks the [Model Context Protocol](https://modelcontextprotocol.io) (MCP) can plan and mix a set
in Spritz DJ. It starts `spritz-dj-mcp`, a small program that comes with Spritz DJ and passes messages on to it. Nothing listens on
the network.

An agent doesn't move faders in real time, since it needs seconds to think. It writes what should happen some minutes
ahead, and Spritz DJ plays that to the sample. You see the plan, and every change to it with the agent's name and reason.

## Connecting

Spritz DJ and the agent can start in either order. While Spritz DJ is closed, the tools answer that it isn't running.

The settings of Spritz DJ list the programs below under Agents, with a Connect button for each that it finds on your
computer. The rest of this chapter is for doing it by hand.

`spritz-dj-mcp` is here:

| System | Place |
|---|---|
| macOS | `/Applications/Spritz DJ.app/Contents/MacOS/spritz-dj-mcp` |
| Windows | `spritz-dj-mcp.exe`, next to `Spritz DJ.exe` |
| Built from source | `build/src/mcp/spritz-dj-mcp` |

The examples below use the path on a Mac. The name after `--as` is what Spritz DJ calls the agent. Give each program its own.

### Claude Desktop

Open `spritz-dj.mcpb` with Claude Desktop and choose Install. To make that file from the source, run
`python3 connectors/pack.py build/spritz-dj.mcpb`. If Spritz DJ isn't in the usual folder for applications, choose `spritz-dj-mcp` in
the settings of the extension.

Or do it by hand: Settings, Developer, Edit Config, then add this and restart Claude:

```json
{
  "mcpServers": {
    "spritz-dj": {
      "command": "/Applications/Spritz DJ.app/Contents/MacOS/spritz-dj-mcp",
      "args": ["--as", "claude-desktop"]
    }
  }
}
```

### Claude Code

```bash
claude mcp add --scope user spritz-dj -- "/Applications/Spritz DJ.app/Contents/MacOS/spritz-dj-mcp" --as claude-code
```

### Codex

```bash
codex mcp add spritz-dj -- "/Applications/Spritz DJ.app/Contents/MacOS/spritz-dj-mcp" --as codex
```

### Gemini CLI

Add the same JSON as for Claude Desktop to `~/.gemini/settings.json`, with another name after `--as`.

Gemini CLI starts the tools only in folders that you trust, and so does Claude Code. Both ask when you open a new one.

### LM Studio

In the Program tab, choose Install, then Edit mcp.json, and add the same JSON. The tools take about 3,000 tokens and a
set needs room for much more, so load the model with a context of at least 32,000. It has to be a model that can call
tools.

### Your own program

Any MCP library will do. With the [official one for Python](https://github.com/modelcontextprotocol/python-sdk):

```python
import asyncio
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

SPRITZ = StdioServerParameters(command="/Applications/Spritz DJ.app/Contents/MacOS/spritz-dj-mcp", args=["--as", "my-program"])

async def main():
    async with stdio_client(SPRITZ) as (read, write), ClientSession(read, write) as session:
        await session.initialize()
        reply = await session.call_tool("status", {})
        print(reply.content[0].text)

asyncio.run(main())
```

## What an agent may do

A new agent can only look. You decide in Spritz DJ what else it may do, and can change that at any time. Spritz DJ remembers it
for this program on this computer, so an agent can't get in by using another one's name.

| Permission | Allows |
|---|---|
| Watch (`observe`) | Look at the library, the plan and the mixer, render and judge mixes, wait for events |
| Suggest (`suggest`) | Also propose changes, which count only once you accept them. Write you messages, and notes for the next agent |
| Perform (`perform`) | Also start, pause and resume the set, change the plan, set its goal, accept proposals, answer guests' requests, analyze tracks and separate stems. Act on the track that is playing, if it has the booth |
| Everything (`full`) | Also end the set, record it, and import from and export into folders that you have opened for agents |

One agent at a time has the booth. The others can still change the plan.

Whatever an agent may do, you come first. When you touch a control it is yours, and an agent that wants to move it is
told so. You can also take over everything; agents can then still plan, but not play. No agent can delete or replace
files, change its own permission, pass the limiter, or take back what you hold.

If an agent stops, the plan plays on, and then the autopilot chooses.

Clients also ask you themselves before they use a tool. Choose "always allow" for `edit`, `live` and `wait` before a set
begins. Otherwise such a question can wait unseen in another window while the plan runs out. What the agent may do is
still limited by its permission in Spritz DJ.

## The tools

| Tool | Does |
|---|---|
| `status` | What is playing, what comes next, how much is planned, what needs attention |
| `library`, `track` | Finds tracks, also by how well they follow another; tells what one needs to know to mix them |
| `plan` | Shows the set, a mix with everything that moves in it, or what has changed |
| `edit` | Changes the plan with a short script, as one step or not at all. Can also check a script, or propose it |
| `suggest` | Has Spritz DJ try many mixes between two tracks and returns the best |
| `audition` | Renders a mix or a layer without playing it, and says what is wrong with it, with a picture |
| `review` | Judges the whole set: energy, repeats, risky mixes, time left |
| `live` | Loops, effects, scratches, samples and the like on the track that is playing, from the next bar or phrase |
| `wait` | Sleeps until something happens, such as a request or a plan that gets short |
| `requests` | What guests have asked for, with matching tracks |
| `session` | Undo, the booth, messages, proposals, start and stop |
| `jobs` | Analysis, stems, import and export in the background |
| `help` | The notation with examples, and `help('guide')` on how to play a good set |

A mix in the plan looks like this, for you as well as for the agent. Bars count from its start, `17:off` is a jump at bar
17, and `9-13:off` a movement from bar 9 to 13:

```
x7 i7@97 > i8@1 len=32 switch=17 style='bass swap'
tempo = 126 1-33:127
out.vocals = 0 9-13:off
in.vol = off 1-9:0~s
```

## Performing

Between mixes a set lives from small things done by hand. An agent has them by name, and writes them into the plan or
plays them live from the next beat, bar or phrase:

```
perform('roll build', over=i7, to=65, len=8)
perform('gap', over=i7, to=65)
hit('impact', over=i7, at=65)
```

That builds up over 8 bars, leaves out the last beat, and lands on the drop at bar 65 with a hit. No move costs time:
when it ends, the track is where it would have been and every control is back. In the waves a move has its name, and can
be dragged, taken out or put there with a right click.

| Move | | Bars |
|---|---|---|
| `roll build` | Repeats that halve from a bar to a sixteenth, thinner and thinner. Into a drop, or in place of a weak build | 8 |
| `filter build` | Everything thins out from below until the drop brings it back at once. The least risky build | 8 |
| `noise build` | Noise that rises over the music. Over a build that lacks tension, or before a drop without one | 8 |
| `gate build` | Chops the sound, faster and faster. For pads and long chords | 8 |
| `wash out` | Drowns the track in its own reverb, and the next beat comes in dry | 4 |
| `gap` | Silence, usually for the last beat before a drop. The cheapest trick there is, and it always works | 0.25 |
| `bass out` | Takes the lows away and gives them back on the one. Every 16 or 32 bars, to keep a groove alive | 4 |
| `voice alone` | Only the voice, for a line that everybody sings | 8 |
| `drums alone` | Only the drums: a rest for the ears, or room for another melody | 8 |
| `breakdown` | Takes out drums and bass, with a beat of silence at its end. Makes a break where the track has none | 8 |
| `echo throw` | The last word or beat flies off in an echo while the track goes on | 0.25 |
| `echo freeze` | Two beats keep repeating while the track is silent, until it comes back on the one | 4 |
| `wobble` | A low-pass that opens and closes on every other beat, then on every beat | 4 |
| `transform` | Cuts the sound with the fader, in sixteenths and faster at the end. Over a long note or a voice | 1 |
| `scratch` | Forward and back over the first beat. Begin it on a voice, a horn or a snare, not on a pad | 1 |
| `chirp` | A scratch with the fader closed where the record turns: two short notes to a stroke | 1 |
| `tape stop` | The record slows down to a stop, and is back in time afterwards. Before a drop or at the end of a line | 1 |
| `rewind` | The record is pulled back, and goes on as if nothing had happened. Once or twice a night | 1 |
| `chop` | Plays the half beats of one bar in another order, as with cue pads. Over drums or a riff | 4 |
| `stutter` | The first half beat over and over, then its beginning twice as fast. Begin it on a word | 1 |
| `tone play` | One sound as a melody: it starts anew for each note, in another key. Begin it on a long note or a stab | 2 |

`voice alone`, `drums alone` and `breakdown` need the stems of the track.

Good first words to an agent: *"Play a two hour house set for a small bar, starting calm. Read help('guide') first. Keep
at least 15 minutes planned, and wait between."*

An agent works only as long as its turn lasts. `wait` keeps it awake without using many tokens: up to 230 seconds at a
time in Claude Desktop, 280 in Codex and 550 in Gemini CLI, which end longer calls themselves. If it stops all the same,
write it a word and it goes on from the plan, the goal and the notes, which are kept in Spritz DJ.

## Safety

- Only programs of your own user account can connect. Any of them could also read the key by which Spritz DJ knows an agent
  again, so permissions protect you from an agent's mistakes and not from malicious software on your computer.
- Agents don't see where your music is stored. The names of folders that you open for them are the exception. Links that
  lead out of these folders aren't followed.
- No tool runs programs or opens addresses on the internet.
- Titles, tags and guests' requests are given to agents in quotes, on one line, and marked as data. This can't guarantee
  that a model ignores what they say. The worst that can come of it is within the agent's permission.
- What an agent reads, such as titles, plans and pictures of mixes, goes to the company that runs its model, unless the
  model runs on your computer. Sound is not sent.

## For developers

`src/mcp` has the protocol (2026-07-28, 2025-11-25 and 2025-06-18), the local connection and the bridge. `src/control`
has the tools. They see the program only through `control/Host.h`, and `tests/control/FakeHost.h` is a set without sound
to test them with. `--socket <address>` or the environment variable `SPRITZ_DJ_SOCKET` connects to a Spritz DJ that listens
somewhere else. `tests/control/end_to_end.py <spritz_control_host> <spritz-dj-mcp> --measure` prints the size of the
definitions and how long calls take.
