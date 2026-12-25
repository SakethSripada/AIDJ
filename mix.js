// Plays a recorded mix and draws both decks under the playhead, as the program does.
// media/<id>.json holds, for each deck and in the time of the mix, 60 columns a second of low, mid and high.
import { mixes } from './content.js'

const rate = 60, view = 9, head = .3          // columns a second, seconds across, where the playhead stands
const clock = s => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`
const bytes = text => Uint8Array.from(atob(text), c => c.charCodeAt(0))

function level(lane, t) {
  let last = lane[0]
  for (const p of lane) {
    if (p[0] > t) return p[0] === last[0] ? p[1] : last[1] + (p[1] - last[1]) * (t - last[0]) / (p[0] - last[0])
    last = p
  }
  return last[1]
}

export function player(root) {
  const $ = q => root.querySelector(q)
  const canvas = $('canvas'), g = canvas.getContext('2d'), button = $('.play'), script = $('.script'), audio = new Audio()
  audio.preload = 'none'
  let mix, at = 0, seen = 0, frame = 0, drag, wide = 0, high = 0

  const icon = () => {
    button.ariaLabel = audio.paused ? 'Play' : 'Pause'
    button.querySelector('path').setAttribute('d', audio.paused ? 'M7 4v16l13-8z' : 'M6 4h4v16H6zM14 4h4v16h-4z')
  }
  const fit = () => {
    const box = canvas.getBoundingClientRect(), d = Math.min(devicePixelRatio, 2)
    canvas.width = Math.round(box.width * d); canvas.height = Math.round(box.height * d)
    g.setTransform(d, 0, 0, d, 0, 0); wide = box.width; high = box.height
    draw()
  }

  function deck(d, top, tall, left, right) {
    const step = wide / view / rate, middle = top + tall / 2, first = Math.max(0, Math.floor(left * rate)), end = Math.min(d.low.length, Math.ceil(right * rate))
    for (const [part, color] of [['low', '#d18a33'], ['mid', '#3f74c9'], ['high', '#ece7db']]) {
      g.fillStyle = color; g.beginPath()
      for (let i = first; i < end; ++i) {
        if (d[part][i] < 6) continue
        const h = d[part][i] / 255 * tall * .94
        g.rect((i / rate - left) / view * wide, middle - h / 2, step + .6, h)
      }
      g.fill()
    }
  }

  function draw() {
    if (!mix?.decks || !wide) return
    const left = at - view * head, right = left + view, gap = 24, tall = (high - gap) / 2, x = t => (t - left) / view * wide
    g.fillStyle = '#0b0c0d'; g.fillRect(0, 0, wide, high)

    g.font = '12px Archivo, sans-serif'; g.textAlign = 'left'
    mix.beats.forEach((t, i) => {
      if (t < left || t > right) return
      const bar = (i - mix.bar) % 4 === 0
      g.fillStyle = bar ? '#3a3e42' : '#1b1d1f'; g.fillRect(x(t), 0, 1, high)
      if (bar) { g.fillStyle = '#85898c'; g.fillText((i - mix.bar) / 4 + 1, x(t) + 6, tall + 16) }
    })

    mix.decks.forEach((d, i) => {
      const top = i * (tall + gap)
      deck(d, top, tall, left, right)
      // What the agent wrote for its bass, voice or fader
      g.strokeStyle = '#5cc4a6'; g.lineWidth = 2; g.beginPath()
      for (let p = 0; p <= wide; p += 3) { const y = top + tall - 4 - level(d.level, left + p / wide * view) * (tall - 8); p ? g.lineTo(p, y) : g.moveTo(p, y) }
      g.stroke()
      g.font = '12px Archivo, sans-serif'; g.fillStyle = '#0b0c0dd9'
      g.fillRect(4, top + tall - 24, g.measureText(d.lane).width + 20, 24)
      g.fillStyle = '#5cc4a6'; g.fillText(d.lane, 14, top + tall - 8)
      g.fillStyle = i ? '#dc5a40' : '#3f8fe0'; g.fillRect(0, top, 4, tall)
      g.font = '600 14px Archivo, sans-serif'
      const w = g.measureText(d.name).width
      g.fillStyle = '#0b0c0dd9'; g.fillRect(4, top, w + 22, 28)
      g.fillStyle = '#ece9e2'; g.fillText(d.name, 14, top + 19)
    })
    g.fillStyle = '#fffaf0'; g.fillRect(Math.round(wide * head) - 1, 0, 2, high)
  }

  function show() {
    draw()
    $('output').textContent = `${clock(at)} / ${clock(mix.seconds)}`
    canvas.ariaValueNow = Math.round(at); canvas.ariaValueText = clock(at)
    ;[...script.children].forEach((li, i) => { const [from, to] = mix.lines[i]; li.className = at < from ? '' : at < to ? 'on' : 'past' })
  }

  // currentTime moves in jumps, so the picture runs on its own clock and is pulled towards it.
  function tick(now) {
    const heard = audio.currentTime
    at += Math.min(.1, (now - seen) / 1000); seen = now
    at = Math.abs(at - heard) > .15 ? heard : at + (heard - at) * .08
    show(); frame = audio.paused ? 0 : requestAnimationFrame(tick)
  }
  const go = t => { at = Math.min(mix.seconds, Math.max(0, t)); audio.currentTime = at; show() }

  async function open(i) {
    audio.pause()
    ;[...$('.tabs').children].forEach((b, n) => { b.ariaSelected = n === i; b.tabIndex = n === i ? 0 : -1 })
    const chosen = mix = mixes[i]
    $('.now b').textContent = mix.title; $('.now span').textContent = mix.sub; $('.about').textContent = mix.about
    script.replaceChildren(...mix.lines.map(l => Object.assign(document.createElement('li'), { textContent: l[2] })))
    canvas.ariaValueMax = Math.round(mix.seconds)
    audio.src = `media/${mix.id}.m4a`; at = 0
    if (!mix.decks) {
      const data = await (await fetch(`media/${mix.id}.json`)).json()
      for (const d of data.decks) for (const p of ['low', 'mid', 'high']) d[p] = bytes(d[p])
      Object.assign(chosen, data)
    }
    if (mix === chosen) show()
  }

  mixes.forEach((m, i) => $('.tabs').append(Object.assign(document.createElement('button'), { type: 'button', role: 'tab', textContent: m.tab, onclick: () => open(i) })))
  $('.tabs').onkeydown = e => {
    const by = { ArrowRight: 1, ArrowLeft: -1 }[e.key]
    if (by) { const i = (mixes.indexOf(mix) + by + mixes.length) % mixes.length; open(i); $('.tabs').children[i].focus() }
  }

  button.onclick = () => audio.paused ? audio.play() : audio.pause()
  audio.onplay = () => { document.dispatchEvent(new CustomEvent('listening', { detail: audio })); icon(); seen = performance.now(); if (!frame) frame = requestAnimationFrame(tick) }
  audio.onpause = icon
  audio.onended = () => go(0)
  document.addEventListener('listening', e => { if (e.detail !== audio) audio.pause() })

  canvas.onpointerdown = e => { drag = { x: e.clientX, at }; canvas.setPointerCapture(e.pointerId) }
  canvas.onpointermove = e => { if (drag) go(drag.at - (e.clientX - drag.x) / wide * view) }
  canvas.onpointerup = canvas.onpointercancel = () => drag = undefined
  canvas.onkeydown = e => {
    const by = { ArrowRight: 2, ArrowLeft: -2 }[e.key]
    if (by) { e.preventDefault(); go(at + by) }
    if (e.key === ' ') { e.preventDefault(); button.click() }
  }

  icon(); new ResizeObserver(fit).observe(canvas); open(0)
}
