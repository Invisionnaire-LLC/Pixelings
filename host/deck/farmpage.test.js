import assert from 'node:assert/strict'
import fs from 'node:fs'
import { test } from 'node:test'

import { ARRIVE_MS, Farm, FARM_H, farmLayout, LEAVE_MS, SCENES } from './farm.js'
import {
  actorAlpha,
  arrivalDrop,
  atChip,
  chipBox,
  clockHands,
  contextColor,
  contextFill,
  DAY,
  easeGrowth,
  frontActors,
  frontList,
  hash,
  hourOf,
  inFront,
  lerp,
  liveTaps,
  menuAt,
  nearBox,
  nextScene,
  pageScale,
  pingpongBall,
  pingpongPartner,
  sceneFor,
  SKIES,
  skyAt,
  sunOrMoon,
  tagBox,
  tagWord,
  TAP_MS,
} from './farmpage.js'
import { DESKTOP_SIZES } from './mode.js'
import { heatColor } from './render.js'

const at = (h, m = 0) => new Date(2026, 10, 5, h, m)
const actor = (sid, kind = 'idle', more = {}) => ({ sid, agent: { sid, kind, title: sid }, x: 100.4, y: 180.6, born: 0, leftAt: null, ...more })

test('a colour part of the way to another is rounded to whole values', () => {
  assert.deepEqual(lerp([0, 0, 0], [255, 100, 10], 0), [0, 0, 0])
  assert.deepEqual(lerp([0, 0, 0], [255, 100, 10], 1), [255, 100, 10])
  assert.deepEqual(lerp([0, 0, 0], [255, 100, 11], 0.5), [128, 50, 6])
})

test('the same seed and number always hash the same, between 0 and 1', () => {
  for (let n = 0; n < 200; n++) {
    const v = hash(7, n)
    assert.ok(v >= 0 && v < 1)
    assert.equal(hash(7, n), v)
  }
  assert.notEqual(hash(7, 3), hash(8, 3))
})

test('the sky is the hour of the clock, or the one ?hour= holds it at', () => {
  assert.equal(hourOf(at(14, 30)), 14.5)
  assert.equal(hourOf(at(14, 30), '22'), 22)
  assert.equal(hourOf(at(14, 30), ''), 14.5, 'an empty ?hour= holds nothing')
  assert.equal(hourOf(at(14, 30), '0'), 0)
  // Not an hour of the day: the clock's.
  for (const hold of ['24', '-1', 'noon']) assert.equal(hourOf(at(9, 15), hold), 9.25)
})

test('the sky is each keyframe at its hour, and in between part of the way', () => {
  assert.deepEqual(skyAt(12), { hour: 12, ...SKIES.day })
  assert.deepEqual(skyAt(2), { hour: 2, ...SKIES.night })
  assert.deepEqual(skyAt(6.5), { hour: 6.5, ...SKIES.dawn })
  assert.deepEqual(skyAt(19), { hour: 19, ...SKIES.dusk })
  const dusk = skyAt(19.75)
  assert.deepEqual(dusk.top, lerp(SKIES.dusk.top, SKIES.night.top, 0.5))
  assert.ok(Math.abs(dusk.tint - (SKIES.dusk.tint + SKIES.night.tint) / 2) < 1e-9)
  // Every hour of the day has a sky, darker at night than by day.
  for (let h = 0; h < 24; h += 0.25) assert.ok(skyAt(h).tint >= 0)
  assert.ok(skyAt(23.99).tint > skyAt(12).tint)
  assert.equal(DAY.at(-1)[0], 24)
})

test('the sun is up from six to half past seven, and the moon the rest', () => {
  const w = 854
  const horizon = 96
  const rise = sunOrMoon(6, w, horizon)
  assert.equal(rise.sun, true)
  assert.equal(rise.x, w * 0.08)
  assert.equal(rise.y, horizon)
  const noon = sunOrMoon(12.75, w, horizon)
  assert.equal(noon.sun, true)
  assert.ok(Math.abs(noon.x - w / 2) < 1e-9)
  assert.ok(Math.abs(noon.y - 16) < 1e-9)
  assert.equal(sunOrMoon(19.5, w, horizon).sun, true)
  for (const h of [19.6, 23, 0, 3, 5.9]) assert.equal(sunOrMoon(h, w, horizon).sun, false)
  // The moon is highest at half past midnight, half way across.
  const midnight = sunOrMoon(0.75, w, horizon)
  assert.ok(Math.abs(midnight.x - w / 2) < 1e-9)
  assert.ok(Math.abs(midnight.y - 16) < 1e-9)
})

test("the office clock's hands point at the time", () => {
  assert.deepEqual(clockHands(at(0, 0)), { hour: 0, minute: 0 })
  const three = clockHands(at(15, 0))
  assert.ok(Math.abs(three.hour - Math.PI / 2) < 1e-9)
  assert.equal(three.minute, 0)
  const half = clockHands(at(6, 30))
  assert.ok(Math.abs(half.minute - Math.PI) < 1e-9)
  assert.ok(Math.abs(half.hour - (6.5 / 12) * Math.PI * 2) < 1e-9)
})

test('the Scene is as many whole times as the world fits, and the Desktop as big as chosen', () => {
  assert.deepEqual(pageScale({ desktop: false, innerHeight: 720 }), { scale: 3, res: 1 })
  assert.deepEqual(pageScale({ desktop: false, innerHeight: FARM_H * 2 - 1 }), { scale: 1, res: 1 })
  // Never less than once, even in a short window.
  assert.deepEqual(pageScale({ desktop: false, innerHeight: 100 }), { scale: 1, res: 1 })
  assert.deepEqual(pageScale({ desktop: true, desktopSize: 2, innerHeight: 100, pixelRatio: 2 }), { scale: 2, res: 4 })
  assert.deepEqual(pageScale({ desktop: true, innerHeight: 100, pixelRatio: 2 }), { scale: DESKTOP_SIZES.default, res: 3 })
  assert.deepEqual(pageScale({ desktop: true, desktopSize: 1, innerHeight: 100, pixelRatio: 0.5 }), { scale: 1, res: 1 })
})

test('the place shown is the Desktop, else ?scene=, else the one chosen, else the farm', () => {
  assert.equal(sceneFor({ desktop: true, param: 'mall', chosen: 'office' }), 'desktop')
  assert.equal(sceneFor({ desktop: false, param: 'mall', chosen: 'office' }), 'mall')
  assert.equal(sceneFor({ desktop: false, param: null, chosen: 'office' }), 'office')
  assert.equal(sceneFor({ desktop: false, param: null, chosen: undefined }), 'farm')
})

test('a tap on the corner goes through every place and round again', () => {
  assert.deepEqual(SCENES.map(nextScene), ['office', 'mall', 'farm'])
})

test("the place's name sits in the top corner, and a tap near it counts", () => {
  const L = farmLayout(854, FARM_H, 'office')
  const c = chipBox(L)
  assert.equal(c.word, 'OFFICE')
  assert.equal(c.x + c.w + 4, 854)
  assert.ok(atChip(L, c.x + 1, c.y + 1))
  assert.ok(atChip(L, c.x - 4, 0))
  assert.ok(!atChip(L, c.x - 5, c.y))
  assert.ok(!atChip(L, c.x + 1, c.y + c.h + 5))
})

test('taps drop off once they have shown long enough', () => {
  const taps = [{ at: 0 }, { at: 500 }, { at: 1500 }]
  assert.equal(liveTaps(taps, TAP_MS), taps)
  assert.equal(taps.length, 3)
  liveTaps(taps, 1800)
  assert.deepEqual(taps, [{ at: 1500 }])
  liveTaps(taps, 5000)
  assert.deepEqual(taps, [])
})

test('his menu opens beside the mouse, inside the window', () => {
  assert.deepEqual(menuAt(100, 20, 80, 30, 1000, 200), { left: 102, top: 22 })
  // No room under the mouse: above it.
  assert.deepEqual(menuAt(100, 180, 80, 30, 1000, 200), { left: 102, top: 148 })
  // No room to the right: kept in.
  assert.deepEqual(menuAt(990, 20, 80, 30, 1000, 200), { left: 916, top: 22 })
  // Never off the top or the left.
  assert.deepEqual(menuAt(0, 10, 80, 30, 50, 20), { left: 4, top: 4 })
})

test('the mouse counts as on a box a little outside it too', () => {
  const r = { left: 10, right: 50, top: 10, bottom: 30 }
  assert.ok(nearBox(r, 20, 20))
  assert.ok(nearBox(r, 6, 34))
  assert.ok(!nearBox(r, 5, 20))
  assert.ok(!nearBox(r, 20, 35))
})

test('a newcomer drops in and fades in, and a leaver fades out', () => {
  assert.equal(arrivalDrop(0), -70)
  assert.equal(arrivalDrop(ARRIVE_MS / 2), -17.5)
  assert.equal(arrivalDrop(ARRIVE_MS), 0)
  assert.equal(arrivalDrop(60_000), 0)
  assert.equal(actorAlpha(actor('a'), 0), 0)
  assert.equal(actorAlpha(actor('a'), ARRIVE_MS / 6), 0.5)
  assert.equal(actorAlpha(actor('a'), ARRIVE_MS / 3), 1)
  assert.equal(actorAlpha(actor('a'), 10_000), 1)
  const gone = actor('a', 'idle', { leftAt: 10_000 })
  assert.equal(actorAlpha(gone, 10_000), 1)
  assert.equal(actorAlpha(gone, 10_000 + LEAVE_MS / 2), 0.5)
  assert.equal(actorAlpha(gone, 10_000 + LEAVE_MS * 2), 0)
})

test('over his head is his name when idle, else what he is doing, with dots coming', () => {
  assert.equal(tagWord({ kind: 'idle', title: 'Pixel deck multi-agent dashboard' }, 0), 'PIXEL DECK')
  assert.equal(tagWord({ kind: 'idle' }, 0), '')
  assert.equal(tagWord({ kind: 'working' }, 0), 'WORKING')
  assert.equal(tagWord({ kind: 'working' }, 400), 'WORKING.')
  assert.equal(tagWord({ kind: 'working' }, 1200), 'WORKING...')
  assert.equal(tagWord({ kind: 'working' }, 1600), 'WORKING')
  assert.equal(tagWord({ kind: 'ask', ask: 'question' }, 1200), 'QUESTION')
})

test('the strip over his head is kept on the screen at its edges', () => {
  assert.deepEqual(tagBox('ABC', 400, 854), { width: 21, cx: 400 })
  assert.equal(tagBox('ABC', 0, 854).cx, 11.5)
  assert.equal(tagBox('ABC', 854, 854).cx, 854 - 11.5)
  // As wide with one dot as with three.
  assert.equal(tagBox('WORKING.', 400, 854, true).width, tagBox('WORKING...', 400, 854, true).width)
  assert.equal(tagBox('WORKING', 400, 854, true).width, tagBox('WORKING...', 400, 854, true).width, 'and with none')
  assert.equal(tagBox('MY-REPO', 400, 854).width, 7 * 6 + 3, 'a name is as wide as it is')
})

test('the context bar fills with his context, a pixel at least and all of it at most', () => {
  assert.equal(contextFill(0, 28), 1)
  assert.equal(contextFill(50, 28), 14)
  assert.equal(contextFill(100, 28), 28)
  assert.equal(contextFill(140, 28), 28)
  assert.deepEqual(contextColor(30, 0), heatColor(30))
  // Nearly full, it blinks.
  assert.deepEqual(contextColor(99, 0), heatColor(99))
  assert.deepEqual(contextColor(99, 400), [255, 130, 100])
  assert.deepEqual(contextColor(30, 400), heatColor(30))
})

test('growing on the Desktop eases toward its size and then stays there', () => {
  assert.equal(easeGrowth(1, 2), 1.08)
  assert.equal(easeGrowth(2, 1), 1.92)
  assert.equal(easeGrowth(1.997, 2), 2)
  let k = 1
  for (let i = 0; i < 200; i++) k = easeGrowth(k, 1.5)
  assert.equal(k, 1.5)
})

test('only those asking, and not leaving, show in the front window', () => {
  const ask = actor('a', 'ask')
  const actors = [ask, actor('b', 'working'), actor('c', 'ask', { leftAt: 5 })]
  assert.deepEqual(actors.map(inFront), [true, false, false])
  assert.deepEqual(frontList(new Map(actors.map(a => [a.sid, a])).values()), [{ sid: 'a', x: 100, y: 181, born: 0 }])
})

test('the front window stands those still asking where the back one says', () => {
  const agents = new Map([
    ['a', { sid: 'a', kind: 'ask' }],
    ['b', { sid: 'b', kind: 'working' }],
  ])
  const list = [
    { sid: 'a', x: 10, y: 200, born: 5 },
    { sid: 'b', x: 30, y: 200, born: 5 },
    { sid: 'c', x: 50, y: 200, born: 5 },
  ]
  const shown = frontActors(list, agents, { was: new Map(), putDown: new Map(), now: 0 })
  assert.deepEqual([...shown.keys()], ['a'])
  assert.deepEqual(shown.get('a'), { sid: 'a', agent: agents.get('a'), x: 10, y: 200, born: 5, leftAt: null, plan: 'busy' })
})

test('the one being dragged in the front window stays where he is held', () => {
  const agents = new Map([['a', { sid: 'a', kind: 'ask', title: 'new' }]])
  const held = { sid: 'a', agent: { sid: 'a', kind: 'ask' }, x: 300, y: 210, held: true }
  const shown = frontActors([{ sid: 'a', x: 10, y: 200, born: 5 }], agents, { was: new Map([['a', held]]), held: 'a', putDown: new Map(), now: 0 })
  assert.equal(shown.get('a'), held)
  assert.equal(held.x, 300)
  assert.equal(held.agent, agents.get('a'))
})

test('one just put down in the front window stays there until the back one agrees, or a while', () => {
  const agents = new Map([['a', { sid: 'a', kind: 'ask' }]])
  const putDown = new Map([['a', { sid: 'a', x: 300, y: 210, at: 1000 }]])
  const args = now => ({ was: new Map(), putDown, now })
  const old = [{ sid: 'a', x: 10, y: 200, born: 5 }]
  assert.equal(frontActors(old, agents, args(2000)).get('a').x, 300)
  assert.ok(putDown.has('a'))
  // The back page has him there now.
  assert.equal(frontActors([{ sid: 'a', x: 300, y: 210, born: 5 }], agents, args(2000)).get('a').x, 300)
  assert.ok(!putDown.has('a'))
  // Or two seconds on, the back page's word goes.
  putDown.set('a', { sid: 'a', x: 300, y: 210, at: 1000 })
  assert.equal(frontActors(old, agents, args(3001)).get('a').x, 10)
  assert.ok(!putDown.has('a'))
})

test('the ping-pong ball goes to his partner and back, or half way when he is alone', () => {
  assert.deepEqual(pingpongBall(0, true), { t: 0, hop: 0 })
  assert.equal(pingpongBall(700, true).t, 1)
  assert.equal(pingpongBall(1050, true).t, 0.5)
  assert.equal(pingpongBall(700, false).t, 0.5)
  assert.equal(pingpongBall(1400, false).t, 0)
  for (let now = 0; now < 1400; now += 10) {
    const { t, hop } = pingpongBall(now, now % 20 === 0)
    assert.ok(t >= 0 && t <= 1)
    assert.ok(hop >= 0 && hop <= 10)
  }
})

test('a partner at the ping-pong table is one playing at its other end, not on his way', () => {
  const farm = new Farm(farmLayout(854, FARM_H, 'office'), () => 0.5)
  const ends = farm.L.spots.flatMap((s, i) => (s.kind === 'pingpong' ? [i] : []))
  assert.equal(ends.length, 2)
  const [mine, theirs] = ends
  assert.equal(pingpongPartner(farm, farm.L.spots[mine]), false)
  farm.actors.set('b', { sid: 'b', plan: 'walk', activity: null })
  farm.taken.set(theirs, 'b')
  assert.equal(pingpongPartner(farm, farm.L.spots[mine]), false)
  farm.actors.get('b').activity = 'pingpong'
  assert.equal(pingpongPartner(farm, farm.L.spots[mine]), true)
  // From the other end, no one is at the first.
  assert.equal(pingpongPartner(farm, farm.L.spots[theirs]), false)
})

test('every /lib/ module the farm page imports is one the server gives out', () => {
  const page = fs.readFileSync(new URL('./public/farm.js', import.meta.url), 'utf8')
  const server = fs.readFileSync(new URL('./server.js', import.meta.url), 'utf8')
  const wanted = [...page.matchAll(/from '(\/lib\/[\w-]+\.js)'/g)].map(m => m[1])
  assert.ok(wanted.includes('/lib/farmpage.js'))
  for (const url of wanted) assert.ok(server.includes(`'${url}':`), `${url} is not in server.js's STATIC`)
})
