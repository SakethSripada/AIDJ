// A deck with one loop of a song in four parts. The files play together, and the buttons only turn them up and down.
import { stems } from './content.js'

const lead = .1, length = 8 * 240 / 130      // seconds before the loop in each file, and of the loop itself
const bytes = text => Uint8Array.from(atob(text), c => c.charCodeAt(0))

export function split(root) {
  const $ = q => root.querySelector(q), on = new Set(stems.map(([id]) => id)), rows = new Map()
  const play = $('.play'), silent = new Audio()
  let context, gains = {}, sources, sounds, began = 0, from = 0, asked = 0

  const place = () => sources ? (context.currentTime - began + from) % length : from
  const icon = () => {
    play.ariaLabel = sources || asked ? 'Pause' : 'Play'
    play.querySelector('path').setAttribute('d', sources || asked ? 'M6 4h4v16H6zM14 4h4v16h-4z' : 'M7 4v16l13-8z')
  }

  function mix() {
    for (const [id, { row }] of rows) {
      row.classList.toggle('off', !on.has(id)); row.querySelector('button').ariaPressed = on.has(id)
      if (gains[id]) gains[id].gain.setTargetAtTime(on.has(id) ? 1 : 0, context.currentTime, .008)
    }
    for (const b of $('.quick').children) b.ariaPressed = b.parts.length === on.size && b.parts.every(p => on.has(p))
  }

  async function start() {
    const mine = asked = performance.now()
    context ??= new AudioContext()
    context.resume(); icon()
    document.dispatchEvent(new CustomEvent('listening', { detail: silent }))
    sounds ??= Promise.all(stems.map(async ([id]) => context.decodeAudioData(await (await fetch(`media/stems/${id}.m4a`)).arrayBuffer())))
    const loaded = await sounds.catch(() => { sounds = undefined })
    if (asked !== mine) return
    asked = 0
    if (!loaded) return icon()
    began = context.currentTime + .06
    sources = loaded.map((buffer, i) => {
      const s = context.createBufferSource(), g = gains[stems[i][0]] = context.createGain()
      s.buffer = buffer; s.loop = true; s.loopStart = lead; s.loopEnd = lead + length
      g.gain.value = on.has(stems[i][0]) ? 1 : 0
      s.connect(g).connect(context.destination); s.start(began, lead + from)
      return s
    })
    icon(); requestAnimationFrame(follow)
  }
  function stop() {
    asked = 0
    if (sources) { from = Math.max(0, place()); sources.forEach(s => s.stop()); sources = undefined; gains = {} }
    icon()
  }
  function follow() {
    root.style.setProperty('--at', Math.max(0, place()) / length)
    if (sources) requestAnimationFrame(follow)
  }

  function draw() {
    for (const { canvas, peaks } of rows.values()) {
      if (!peaks) continue
      const d = Math.min(devicePixelRatio, 2), w = canvas.clientWidth, h = canvas.clientHeight, g = canvas.getContext('2d'), n = Math.min(peaks.length, Math.floor(w / 3))
      canvas.width = w * d; canvas.height = h * d; g.scale(d, d)
      for (let bar = 1; bar < 8; ++bar) { g.fillStyle = '#ffffff12'; g.fillRect(Math.round(bar / 8 * w), 0, 1, h) }
      g.fillStyle = getComputedStyle(canvas).color
      for (let i = 0; i < n; ++i) {
        const part = peaks.slice(Math.floor(i / n * peaks.length), Math.max(Math.floor(i / n * peaks.length) + 1, Math.floor((i + 1) / n * peaks.length)))
        const tall = Math.max(1.5, Math.max(...part) / 255 * (h - 12))
        g.fillRect(i * w / n, (h - tall) / 2, w / n - 1, tall)
      }
    }
  }

  for (const [id, name] of stems) {
    const row = document.createElement('div'), button = document.createElement('button'), canvas = document.createElement('canvas')
    row.className = id; button.type = 'button'; button.textContent = name
    button.onclick = () => { on.has(id) ? on.delete(id) : on.add(id); mix() }
    row.append(button, canvas); $('.lanes').append(row); rows.set(id, { row, canvas })
  }
  for (const [name, parts] of [['Everything', stems.map(s => s[0])], ['Acapella', ['vocals']], ['Instrumental', ['melody', 'bass', 'drums']], ['Drums only', ['drums']]]) {
    const b = Object.assign(document.createElement('button'), { type: 'button', textContent: name, parts })
    b.onclick = () => { on.clear(); parts.forEach(p => on.add(p)); mix(); if (!sources && !asked) start() }
    $('.quick').append(b)
  }
  play.onclick = () => sources || asked ? stop() : start()
  document.addEventListener('listening', e => { if (e.detail !== silent && (sources || asked)) stop() })

  fetch('media/stems/stems.json').then(r => r.json()).then(all => { for (const id in all) rows.get(id).peaks = bytes(all[id]); draw() })
  new ResizeObserver(draw).observe($('.lanes'))
  mix(); icon()
}
