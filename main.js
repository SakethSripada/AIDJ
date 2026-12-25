import { player } from './mix.js'
import { split } from './stems.js'
import { film, gear, credits } from './content.js'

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

split($('#split'))

$('.gear').append(...gear.map(([maker, names]) => make('div', {}, make('dt', { textContent: maker }), make('dd', { textContent: names.join(', ') }))))

{
  const a = navigator.userAgent, names = { mac: 'Mac', windows: 'Windows', linux: 'Linux' }
  const os = /iPhone|iPad|Android/.test(a) ? '' : /Mac/.test(a) ? 'mac' : /Windows/.test(a) ? 'windows' : /Linux|X11/.test(a) ? 'linux' : ''
  if (os) { $(`[data-os=${os}]`).classList.add('yours'); $('#get').textContent = `Download for ${names[os]}` }
}

for (const c of credits) $('#credits').append(c.link ? make('a', { href: c.link, textContent: c.text }) : c.text)
