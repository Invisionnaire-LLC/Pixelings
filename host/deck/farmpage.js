// What the farm page (public/farm.js) works out before it draws: the sky
// at an hour, where the sun or the moon is, how big a world pixel is, which
// place to show and which is next, how far along an arrival or a leaving
// is, the words over his head and the bar under his feet, how big he is
// drawn on the Desktop, the ball between two at the ping-pong table, the
// office clock's hands, and who shows in the Desktop's front window. The
// page draws what these say. No Node imports: the page runs it.
import { ARRIVE_MS, FARM_H, LEAVE_MS, SCENES } from './farm.js'
import { DESKTOP_SIZES } from './mode.js'
import { fitWords, heat, heatColor, keyLabel } from './render.js'

// A colour a part `t` of the way from a to b.
export const lerp = (a, b, t) => a.map((v, i) => Math.round(v + (b[i] - v) * t))

// The same number every time for n and a world's seed: 0 to 1.
export function hash(seed, n) {
  const v = Math.sin(n * 127.1 + seed * 311.7) * 43758.5453
  return v - Math.floor(v)
}

// ---- The sky through the day ----

export const SKIES = {
  night: { top: [8, 12, 34], low: [30, 40, 82], tint: 0.5 },
  dawn: { top: [70, 88, 160], low: [250, 172, 122], tint: 0.15 },
  day: { top: [86, 158, 230], low: [182, 222, 246], tint: 0 },
  dusk: { top: [62, 60, 132], low: [246, 142, 102], tint: 0.22 },
}
export const DAY = [
  [0, 'night'],
  [5.5, 'night'],
  [6.5, 'dawn'],
  [8, 'day'],
  [17.5, 'day'],
  [19, 'dusk'],
  [20.5, 'night'],
  [24, 'night'],
]

// The hour to show the sky at: `hold` (the page's ?hour=, a string or
// null) when it is an hour of the day, else `date`'s, with its minutes.
export function hourOf(date, hold = null) {
  return hold !== null && hold !== '' && Number(hold) >= 0 && Number(hold) < 24 ? Number(hold) : date.getHours() + date.getMinutes() / 60
}

// The sky at hour `h` (0 to under 24), from the keyframes either side of it.
export function skyAt(h) {
  const i = DAY.findIndex(([at], k) => h >= at && h < DAY[k + 1][0])
  const [a, an] = DAY[i]
  const [b, bn] = DAY[i + 1]
  const t = (h - a) / (b - a)
  const A = SKIES[an]
  const B = SKIES[bn]
  return { hour: h, top: lerp(A.top, B.top, t), low: lerp(A.low, B.low, t), tint: A.tint + (B.tint - A.tint) * t }
}

// Where the sun or the moon is over a field `w` wide: the sun crosses from
// six to half past seven, the moon the rest, each in an arch from the
// horizon up to 16 from the top and down again.
export function sunOrMoon(hour, w, horizon) {
  const day = (hour - 6) / 13.5
  const sun = day >= 0 && day <= 1
  const p = sun ? day : ((hour + 24 - 19.5) % 24) / 10.5
  return { sun, x: w * (0.08 + 0.84 * p), y: horizon - Math.sin(p * Math.PI) * (horizon - 16) }
}

// The office clock's hands at `date`, as angles clockwise from twelve.
export function clockHands(date) {
  const minute = (date.getMinutes() / 60) * Math.PI * 2
  const hour = (((date.getHours() % 12) + date.getMinutes() / 60) / 12) * Math.PI * 2
  return { hour, minute }
}

// ---- The page ----

// Screen pixels to a world pixel: on the Desktop as big as chosen in
// Settings, drawn at the screen's own pixels so one grown a little bigger
// stays sharp (`res`); in the Scene as many whole times as the world's
// height fits, never less than once.
export function pageScale({ desktop, desktopSize, innerHeight, pixelRatio = 1 }) {
  const scale = desktop ? (desktopSize ?? DESKTOP_SIZES.default) : Math.max(1, Math.floor(innerHeight / FARM_H))
  const res = desktop ? Math.max(1, Math.round(scale * pixelRatio)) : 1
  return { scale, res }
}

// The place to show: the Desktop's own, else ?scene=, else the one chosen
// in Settings, else the farm.
export function sceneFor({ desktop, param = null, chosen }) {
  if (desktop) return 'desktop'
  return param ?? chosen ?? 'farm'
}

// The place after `scene`, round again after the last.
export function nextScene(scene) {
  return SCENES[(SCENES.indexOf(scene) + 1) % SCENES.length]
}

// The place's name in the top corner: a tap there goes to the next one.
export function chipBox(L) {
  const word = L.scene.toUpperCase()
  const w = word.length * 6 + 7
  return { x: L.w - w - 4, y: 4, w, h: 11, word }
}

export function atChip(L, x, y) {
  const c = chipBox(L)
  return x >= c.x - 4 && x <= c.x + c.w + 4 && y >= 0 && y <= c.y + c.h + 4
}

// How long a tap's ring and word show.
export const TAP_MS = 1200

// The taps still showing at `now`, the oldest dropped off the front.
export function liveTaps(taps, now) {
  while (taps.length && now - taps[0].at > TAP_MS) taps.shift()
  return taps
}

// Where his menu goes for a right-click at x, y: beside the mouse, kept
// inside a window `width` by `height` (the Desktop's is short), above the
// mouse when there is no room under it.
export function menuAt(x, y, menuW, menuH, width, height) {
  const left = Math.min(x + 2, width - menuW - 4)
  const top = y + menuH + 4 > height ? y - menuH - 2 : y + 2
  return { left: Math.max(4, left), top: Math.max(4, top) }
}

// Whether x, y is on a box (a DOMRect's left, right, top and bottom) or
// within `pad` of it.
export function nearBox(r, x, y, pad = 4) {
  return x >= r.left - pad && x <= r.right + pad && y >= r.top - pad && y <= r.bottom + pad
}

// ---- The Pixelings ----

// How far above where he lands one arriving is (he drops in), `since` he
// was born; none once he is down.
export function arrivalDrop(since) {
  return since < ARRIVE_MS ? -70 * (1 - since / ARRIVE_MS) ** 2 : 0
}

// How much of him shows at `now`: fading in as he drops in, out as he leaves.
export function actorAlpha(a, now) {
  let alpha = 1
  const since = now - a.born
  if (since < ARRIVE_MS) alpha = Math.min(1, (since / ARRIVE_MS) * 3)
  if (a.leftAt !== null) alpha = Math.max(0, 1 - (now - a.leftAt) / LEAVE_MS)
  return alpha
}

// The words over his head: what he is doing, or idle, his name; working,
// done or compacting, with dots coming one at a time.
export const DOTTED = ['working', 'done', 'compacting']

export function tagWord(agent, now) {
  let word = agent.kind === 'idle' ? fitWords((agent.title ?? '').toUpperCase(), 18) : keyLabel(agent)
  if (DOTTED.includes(agent.kind)) word += '.'.repeat(Math.floor(now / 400) % 4)
  return word
}

// The strip behind `word` over his head at x, in a world `w` wide: how wide
// it is and where its middle goes, kept on the screen at its edges. With
// `dots` (a busy one's running dots), always as wide as three dots, none
// shown or all, so it does not grow and shrink as they run.
export function tagBox(word, x, w, dots = false) {
  const width = (dots ? word.replace(/\.*$/, '...') : word).length * 6 + 3
  return { width, cx: Math.min(w - width / 2 - 1, Math.max(width / 2 + 1, x)) }
}

// How much of a bar `w` long his context fills: always a pixel, never more
// than all of it.
export function contextFill(pct, w) {
  return Math.max(1, Math.round((w * Math.min(100, pct)) / 100))
}

// The bar's colour, the fire's (as over his key's hat); nearly full, it
// blinks.
export function contextColor(pct, now) {
  return heat(pct) >= 4 && now % 700 >= 350 ? [255, 130, 100] : heatColor(pct)
}

// How big he is drawn next frame, from `k` now, easing toward `want`; there
// once near enough.
export function easeGrowth(k, want) {
  return Math.abs(want - k) < 0.005 ? want : k + (want - k) * 0.08
}

// Whether he shows in the Desktop's front window rather than the back one:
// he is asking you something.
export const inFront = a => a.leftAt === null && a.agent.kind === 'ask'

// Who the back page tells the front one about: those asking, and where.
export function frontList(actors) {
  return [...actors].filter(inFront).map(a => ({ sid: a.sid, x: Math.round(a.x), y: Math.round(a.y), born: a.born }))
}

// The front page's actors: just those in `list` still asking in `agents`
// (by sid), standing still where the back page says, but for the one being
// dragged (`held`, kept as he is in `was`) and those just put down there
// (`putDown`, until the back page has them there too, or two seconds on).
export function frontActors(list, agents, { was, held = null, putDown, now }) {
  return new Map(
    list
      .filter(p => agents.get(p.sid)?.kind === 'ask')
      .map(p => {
        const agent = agents.get(p.sid)
        if (held === p.sid && was.has(p.sid)) return [p.sid, Object.assign(was.get(p.sid), { agent })]
        const put = putDown.get(p.sid)
        if (put && (now - put.at > 2000 || (put.x === p.x && put.y === p.y))) putDown.delete(p.sid)
        const at = putDown.get(p.sid) ?? p
        return [p.sid, { sid: p.sid, agent, x: at.x, y: at.y, born: p.born, leftAt: null, plan: 'busy' }]
      }),
  )
}

// Whether someone is playing at the ping-pong table's other end from
// `spot`: at it, and playing, not just on his way.
export function pingpongPartner(farm, spot) {
  const other = farm.L.spots.findIndex(o => o.kind === 'pingpong' && o !== spot)
  return other >= 0 && farm.taken.has(other) && farm.actors.get(farm.taken.get(other))?.activity === 'pingpong'
}

// The ping-pong ball at `now`: how far across the table it is (0 at his
// bat; with a partner, 1 at the other's) and how high it hops. Alone, it
// goes half way and comes back.
export function pingpongBall(now, partner) {
  const p = (now % 1400) / 1400
  const t = partner ? (p < 0.5 ? p * 2 : 2 - p * 2) : p < 0.5 ? p : 1 - p
  return { t, hop: Math.abs(Math.sin(t * Math.PI * 2)) * 10 }
}
