// What the page says and shows that changes with the recordings.

export const film = [
  [0, 'The set was planned before it began. Green is what the agent will do next.'],
  [13.5, 'Deck 2 comes in, highs first.'],
  [24.5, 'The bass changes hands, and the drop lands on the one.'],
  [32.5, 'A hand takes the filter. It shows the hand, and the plan keeps off it.'],
  [38.5, 'You can also just ask.'],
  [47, 'The agent lays a chorus over the next track. It is the pink mark at the top.'],
]

export const mixes = [
  {
    id: 'm1', tab: 'A long blend', title: 'Paper Lantern into Corner Booth', sub: '16 bars, 124 to 126 BPM, 8A to 9A', seconds: 53.7,
    about: 'Highs first, then the mids, and the bass changes hands on the one, just as the new track drops. The tempo climbs by two while nobody notices.',
    lines: [
      [7.8, 38.5, "mix(i1, i2, at=137, in=41, len=16, switch=9, style='long blend')"],
      [7.8, 25.1, 'in.high = -14 1-5:-5 5-9:-1 9-10:0'],
      [15.5, 23.2, 'in.mid = off 5:-12 5-9:0'],
      [15.5, 38.5, 'out.high = 0 5-9:-3 9-13:-10 13-17:off'],
      [22.0, 23.2, 'out.low = 0 8.4-9:off'],
      [23.2, 25.7, 'in.low = off 9:0'],
    ],
  },
  {
    id: 'm2', tab: 'A vocal on top', title: 'Chasing Marks sung over Geoscape', sub: 'A layer of 17 bars at 136 BPM, both in 6A', seconds: 44.1,
    about: 'The voice was separated from its song on the same computer. Geoscape gives up its own lead while it sings, because the first try had both at once.',
    lines: [
      [7.0, 37.0, "l = layer(t23, over=i3, at=80, in=86, len=17, stems='vocals')"],
      [7.0, 37.0, 'i3.vocals = 0 17:off 34:0'],
      [7.0, 37.0, 'l.gain = 3'],
      [33.5, 39.9, 'l.echo = 0 16:40%'],
    ],
  },
  {
    id: 'm3', tab: 'A drop swap', title: 'Low Cloud into Undertow', sub: '8 bars, 172 to 174 BPM, 6B to 7A', seconds: 38.8,
    about: 'One track builds, the other one drops. Their keys clash, so the plan keeps the two apart.',
    lines: [
      [5.6, 16.7, "mix(i5, i6, at=81, in=41, len=8, switch=9, style='drop swap')"],
      [16.0, 16.7, 'out.echo = 0% 8.3:40%'],
      [16.4, 16.8, 'out.vol = 0 8.4:off'],
      [16.7, 19.4, 'in.vol = off 9:0'],
    ],
  },
]

// What the audition tool answered for the vocal in the second mix, shortened.
export const check = [
  { name: 'The first try', score: 39, text: `> audition l13
FAULT: vocal clash, both sing for 5.2 s, from bar 6.4 to 18.
Try: turn i3.vocals off while it lasts, or lay it over a part where nobody sings
fine: stretch (4.6%), bass clash (one low end at a time), key clash (6A and 6A fit), balance (5 dB quieter than the track below)` },
  { name: 'Two lines later', score: 100, text: `> edit i3.vocals = 0 17:off 34:0
       l13.gain = 3
> audition l13
fine: stretch (4.6%), vocal clash (never two voices at once), bass clash (one low end at a time), key clash (6A and 6A fit), balance (2 dB quieter than the track below)` },
]

export const places = [
  { name: 'Everything', text: 'One window, with two or four decks.', at: [0, 0, 1] },
  { name: 'The set', text: 'The whole evening at the top, both tracks below it. Green is planned.', at: [0, .045, .52] },
  { name: 'A deck', text: 'Hot cues, loops, rolls, and a button for each stem.', at: [0, .335, .42] },
  { name: 'The mixer', text: 'Turn anything. A knob you hold leaves the plan until you give it back.', at: [.335, .335, .33] },
  { name: 'The library', text: 'Sort by what fits the track that plays.', at: [.12, .62, .38] },
  { name: 'What comes next', text: 'Every move, in bars, and why.', at: [.68, .645, .32] },
]

export const levels = [
  ['Watch', 'Looks at your library and the plan, tries out mixes nobody hears'],
  ['Suggest', 'Also proposes changes, which count once you accept them'],
  ['Perform', 'Also starts the set, changes the plan and answers requests'],
  ['Everything', 'Also ends the set, records it, and exports to folders you opened'],
]

const cc = 'https://creativecommons.org/licenses/'
export const credits = [
  { text: 'Music in the recordings: Chasing Marks by Silver Note (' }, { text: 'CC BY 4.0', link: cc + 'by/4.0/' },
  { text: ') and Geoscape by Karl Macklin (' }, { text: 'CC BY 3.0', link: cc + 'by/3.0/' },
  { text: '), both mixed and shortened here. Paper Lantern, Corner Booth, Low Cloud and Undertow were made to test the program, and their artists are invented. Typefaces: Archivo and Martian Mono, under the Open Font License.' },
]
