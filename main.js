import { player } from './mix.js'
import { film, check, places, levels, credits } from './content.js'

const $ = (q, from = document) => from.querySelector(q)
const make = (tag, props = {}, ...inside) => { const e = Object.assign(document.createElement(tag), props); e.append(...inside); return e }

// The film: plays while it is in view, says what is happening, and starts over when the sound is switched on.
{
  const box = $('#film'), video = $('video', box), button = $('.sound', box), caption = $('figcaption', box)
  const still = matchMedia('(prefers-reduced-motion: reduce)').matches
  const quiet = () => { video.muted = true; button.textContent = 'Sound on'; button.ariaPressed = false }

  new IntersectionObserver(([e]) => {
    if (e.isIntersecting && !still) video.play().catch(() => {})
    else { video.pause(); quiet() }
  }, { threshold: .25 }).observe(video)

  button.onclick = () => {
    if (!video.muted) return quiet()
    document.dispatchEvent(new CustomEvent('listening', { detail: video }))
    video.currentTime = 0; video.muted = false; video.play()
    button.textContent = 'Sound off'; button.ariaPressed = true
  }
  document.addEventListener('listening', e => { if (e.detail !== video) quiet() })
  video.addEventListener('timeupdate', () => {
    const now = film.findLast(([at]) => at <= video.currentTime)
    if (now && caption.textContent !== now[1]) caption.textContent = now[1]
  })
}

player($('#player'))

$('#check').append(...check.map(c => make('article', {},
  make('header', {}, make('h3', { textContent: c.name }), make('strong', { textContent: c.score })),
  make('pre', { textContent: c.text }))))

// The window: each place moves the picture there. [x, y, width] are shares of the picture.
{
  const image = $('#tour img'), list = $('#tour .places')
  const look = (button, [x, y, w]) => {
    for (const b of list.children) b.ariaPressed = b === button
    image.style.transform = `scale(${1 / w}) translate(${-x * 100}%, ${-y * 100}%)`
  }
  for (const p of places) {
    const b = make('button', { type: 'button' }, make('b', { textContent: p.name }), p.text)
    b.onclick = () => look(b, p.at)
    list.append(b)
  }
  look(list.firstChild, places[0].at)
}

// Each level includes those before it.
{
  const list = $('#levels')
  const choose = i => [...list.children].forEach((li, n) => { li.className = n <= i ? 'in' : ''; li.firstChild.ariaPressed = n === i })
  levels.forEach(([name, text], i) => {
    const b = make('button', { type: 'button', onclick: () => choose(i) }, make('b', { textContent: name }), make('span', { textContent: text }))
    b.onmouseenter = () => choose(i)
    list.append(make('li', {}, b))
  })
  choose(0)
}

for (const b of document.querySelectorAll('.code button')) b.onclick = async () => {
  await navigator.clipboard.writeText(b.previousElementSibling.textContent)
  b.textContent = 'Copied'; setTimeout(() => b.textContent = 'Copy', 1500)
}

{
  const a = navigator.userAgent, names = { mac: 'Mac', windows: 'Windows', linux: 'Linux' }
  const os = /iPhone|iPad|Android/.test(a) ? '' : /Mac/.test(a) ? 'mac' : /Windows/.test(a) ? 'windows' : /Linux|X11/.test(a) ? 'linux' : ''
  if (os) { $(`[data-os=${os}]`).classList.add('yours'); $('#get').textContent = `Download for ${names[os]}` }
}

for (const c of credits) $('#credits').append(c.link ? make('a', { href: c.link, textContent: c.text }) : c.text)
