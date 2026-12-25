// What the page says and shows that changes with the recordings.

export const film = [
  [0, 'Deck 1 plays. The next track gets its lows turned down first.'],
  [8.4, 'Play, and deck 2 comes in on the beat.'],
  [12.2, 'The filter makes room for what is coming.'],
  [23.6, 'The drop lands on the one, and the bass changes hands.'],
  [27.5, 'Fader down, and the mix is done.'],
  [36.6, 'One bar without the drums.'],
  [44, 'Hold a roll. Let go, and the track is where it would have been.'],
]

export const mixes = [
  {
    id: 'm1', tab: 'A long blend', title: 'Paper Lantern into Corner Booth', sub: '16 bars, 124 to 126 BPM, 8A to 9A', seconds: 53.7,
    about: 'Highs first, then the mids, and the bass changes hands on the one, just as the new track drops. The tempo climbs from 124 to 126 on the way.',
  },
  {
    id: 'm2', tab: 'A vocal on top', title: 'Chasing Marks sung over Geoscape', sub: 'A layer of 17 bars at 136 BPM, both in 6A', seconds: 44.1,
    about: 'Only the voice of one song, over the drums and bass of another. Geoscape gives up its own lead while it sings.',
  },
  {
    id: 'm3', tab: 'A drop swap', title: 'Low Cloud into Undertow', sub: '8 bars, 172 to 174 BPM, 6B to 7A', seconds: 38.8,
    about: 'One track builds, the other one drops. Their keys clash, so the two never play at once.',
  },
]

export const stems = [['vocals', 'Vocal'], ['melody', 'Melody'], ['bass', 'Bass'], ['drums', 'Drums']]

export const gear = [
  ['Pioneer DJ', ['DDJ-400', 'DDJ-FLX4', 'DDJ-SB3']],
  ['Numark', ['Mixtrack Pro FX', 'Mixtrack Platinum FX']],
  ['Denon DJ', ['MC7000']],
  ['Hercules', ['Inpulse 300', 'Inpulse 500']],
  ['Novation', ['Launchpad', 'Launchpad Mini', 'Launchpad S']],
  ['Akai', ['APC mini']],
  ['Korg', ['nanoKONTROL2']],
]

const cc = 'https://creativecommons.org/licenses/'
export const credits = [
  { text: 'Music in the recordings: Chasing Marks by Silver Note (' }, { text: 'CC BY 4.0', link: cc + 'by/4.0/' },
  { text: ') and Geoscape by Karl Macklin (' }, { text: 'CC BY 3.0', link: cc + 'by/3.0/' },
  { text: '), both mixed and shortened here. Paper Lantern, Corner Booth, Low Cloud and Undertow were made to test the program, and their artists are invented. Typeface: Archivo, under the Open Font License. Names and logos of other products belong to their owners.' },
]
