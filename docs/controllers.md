# Controllers

Plug a controller in and play. Spritz DJ opens every MIDI port, also those that appear later, and finds the mapping by the
name of the device. Hands and agents play the same decks: whatever you touch is yours at once, and stays yours until
you give it back.

## What is supported

**None of these mappings has been tried on the device yet.** They were written from the sources that each file names,
and tested with simulated messages. If you have one of these, please tell us what is wrong.

| Device | Decks | Remarks |
|---|---|---|
| Pioneer DDJ-400 | 2 | |
| Pioneer DDJ-FLX4 | 2 | KEYBOARD mode mutes stems |
| Pioneer DDJ-SB3 | 4 | |
| Numark Mixtrack Pro FX | 2 | The displays stay as the device sets them |
| Numark Mixtrack Platinum FX | 4 | The same |
| Denon DJ MC7000 | 4 | Hot cues in color |
| Hercules DJControl Inpulse 300 | 2 | |
| Hercules DJControl Inpulse 500 | 2 of 4 | Hot cues in color |
| Novation Launchpad, S, Mini, Mini MK3, MK2 | 2 of 4 | Pads only |
| Akai APC mini | 2 of 4 | The first one, not the mk2 |
| Korg nanoKONTROL2 | 4 | Set LED Mode to External in the Korg Kontrol Editor |

Not supported:

- **Pioneer DDJ-1000**: we have no list of its messages that we could check. Learning works.
- **Traktor Kontrol S2 MK3**: it speaks HID and not MIDI, which Spritz DJ doesn't read.
- **Denon Prime Go**: we found no list of its messages.
- The sound cards that are built into controllers are chosen under audio, like any other.

Any other device gets the generic mapping: drum pads on channel 10 play hot cues, and the volume of channels 1 to 4 the
faders. The rest is learned.

## How it behaves

- **Knobs and faders** don't make a value jump. After connecting, or when a plan, an agent or the mouse has moved the
  value, it waits until your fader gets to it. As soon as you move the fader, though, nobody else moves the value.
- **SHIFT** counts when a button is pressed. Letting go of SHIFT first changes nothing.
- **Wheels** hold the record when touched on top, and push a playing deck by 144 ms a turn at the rim, a quarter of that
  with SHIFT. On a deck that stands they search: 1.8 seconds a turn, or 8 beats with SHIFT.
- **Unplugging** lets go of all that was held. Values stay, and the music plays on.
- **Two of the same** play decks 1 and 2, and 3 and 4.

## Learning

Choose an action, then move the control. Spritz DJ finds out from the messages whether it is a button, a knob with 7 or 14
bits, a knob without ends in any of the five usual encodings, or a wheel with a sensor. Turn knobs without ends to the
right first, because nothing else tells which way a device counts.

What you learn is saved as a mapping of your own, which goes before the one that comes with Spritz DJ until you restore it.

## Writing a mapping

A mapping is a JSON file. This one plays a deck on each side:

```json
{
  "name": "My controller",
  "ports": ["MyController"],
  "ticksPerTurn": 720,
  "modes": ["cues", "loops"],
  "controls": [
    { "for": [{ "deck": "left", "n": "90", "b": "B0" }, { "deck": "right", "n": "91", "b": "B1" }], "controls": [
      { "midi": "{n} 3F", "do": "shift" },
      { "midi": "{n} 0B", "shiftMidi": "{n} 47", "do": "play", "shift": "reverse", "lamp": true },
      { "midi": "{b} 13", "low": "{b} 33", "do": "fader" },
      { "midi": "{n} 36", "do": "wheelTouch" },
      { "midi": "{b} 22", "do": "wheel", "as": "offset64" },
      { "midi": "{n} 1B", "do": "mode cues", "lamp": true },
      { "midi": "{n} 1E", "do": "mode loops", "lamp": true },
      { "midi": "{n} 20..27", "do": "hotCue 1..8", "shift": "clearHotCue 1..8", "mode": "cues", "lamp": true },
      { "midi": "{n} 20..23", "do": ["loop 1/2", "loop 1", "loop 4", "loop 8"], "mode": "loops", "lamp": true }
    ] },
    { "midi": "B6 1F", "do": "crossfader" }
  ]
}
```

A mistake is reported with the control it is in. A later control replaces an earlier one with the same address, so
changing one means adding a line at the end.

### At the top

| Key | Meaning |
|---|---|
| `name` | Mappings of your own replace the one with the same name |
| `ports` | Parts of the names of the ports. The longest that fits wins |
| `source`, `tested`, `notes` | For people |
| `start`, `stop` | Messages to send after connecting and before leaving, in hexadecimal |
| `keepAlive` | `{ "midi": "F0 ... F7", "seconds": 0.2 }`, for devices that want to hear from us |
| `messagesPerSecond` | The most that the device takes. 1000 unless it says otherwise |
| `ticksPerTurn` | Of the wheels |
| `takeover` | `pickup` waits for the fader, `catchUp` moves along and arrives with it, `jump` is for motor faders and devices that do this by themselves |
| `lamps` | `{ "on": 127, "off": 0, "dark": 0 }`, the usual values. `dark` is sent on leaving |
| `colors` | Which value shows which color: `{ "FF0000": 5 }`. The nearest is taken |
| `modes` | Names for what the pads do. The first is on at the start |

### A control

| Key | Meaning |
|---|---|
| `midi` | Status and number: `90 0B` is note 11 on channel 1, `B0 13` controller 19, `E0` the pitch wheel. `90 00..07` are eight controls |
| `low` | The second message of a control with 14 bits |
| `shiftMidi`, `shiftLow` | What the same control sends while the device's own SHIFT is held |
| `do`, `shift` | What it does, and with SHIFT. For a range, a list or `hotCue 1..8` |
| `deck` | `left` or `right`, which can be changed to the other two decks, or `1` to `4` |
| `mode` | Only in this mode |
| `as` | What the values mean: `button`, `position`, or steps as `twosComplement` (1, 127), `offset64` (65, 63), `signBit` (1, 65), `onesComplement` (1, 126) or `onOff` (127, 0). Without it, notes are buttons, and controllers what suits the action |
| `invert` | The other way round |
| `amount` | The value for `toggle` and `hold`, or how far a step goes, from 0 to 1 |
| `takeover`, `ticksPerTurn` | As above, for this control |
| `lamp` | `true` shows what the control does. Or `{ "midi": "90 0B", "shows": "level", "on": 127, "off": 0, "from": 0, "to": 90, "set": 1, "colored": true }`, where all but one key can be left out |

A control with only `lamp` and `deck` is a display. `from` and `to` are the ends of meters and rings.

### Actions

- **Deck**: `play`, `cue`, `sync`, `syncOnce`, `syncTempo`, `keyLock`, `slip`, `quantize`, `reverse`, `reverseOn`, `brake`,
  `spinback`, `toStart`, `tempo`, `tempoRange`, `bendUp`, `bendDown`, `nudgeForward`, `nudgeBack`, `keyUp`, `keyDown`,
  `keySync`, `keyReset`, `load`, `eject`, `giveBack` (to the plan)
- **Pads**: `hotCue 1`, `clearHotCue 1`, `loop 4`, `loop` (of the size that is set), `roll 1/4`, `jumpBack 8`, `jumpForward 8`,
  `muteStem vocals`, `soloStem drums`, `sample 1` (to `sample 16`)
- **Loops**: `loopIn`, `loopOut`, `reloop`, `loopHalve`, `loopDouble`, `moveLoopBack 4`, `moveLoopForward 4`
- **Mixer**: `fader`, `trim`, `low`, `mid`, `high`, `filter`, `crossfader`, `gain`, `drums`, `bass`, `melody`, `vocals`,
  `headphones`, `headphonesOnly`, `headphoneGain`, `headphoneMix`, `killLow`, `killMid`, `killHigh`
- **Effects, one at a time**: `effect echo`, `nextEffect`, `previousEffect`, `effectOn`, `effectHold`, `effectAmount`,
  `effectShorter`, `effectLonger`, `effectDeck 1` (on and off), `effectOnly 1`, `effectWhile 1`, `effectAll`
- **Any parameter**, as agents name them: `echo`, `echo.time`, `reverb.decay`. A knob moves it. For buttons there are
  `toggle echo`, `hold echo` and `reset low`
- **Wheels**: `wheel`, `wheelTouch`, `wheelRim`, `wheelSearch`, `vinyl`
- **Library**: `browse`, `browse -10`, `browseLists`, `open`
- **The controller itself**: `shift`, `mode loops`, `otherDeck`, `deck 3`
- **Only shown by lamps**: `level`, `masterLevel`, `progress`, `loaded`, `taken` (a person plays the deck)
