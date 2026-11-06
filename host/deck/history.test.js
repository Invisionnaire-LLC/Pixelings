import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

import { BEAT_MS, dateOf, History } from './history.js'

const MIN = 60 * 1000
// Ten in the morning, local time, on a day well clear of summer time.
const AT = new Date(2026, 10, 5, 10, 0).getTime()
const DAY = dateOf(AT)

function tempDir() {
  return fs.mkdtempSync(path.join(os.tmpdir(), 'pixelings-history-'))
}

const agent = (sid, kind, extra = {}) => ({ sid, kind, title: `${sid} title`, folder: `${sid}-folder`, tool: 'claude', ...extra })

// Records the same agents every half second from `from` to `to`, as the hub
// does; returns `to`.
function hold(h, agents, from, to, step = 500) {
  for (let t = from; t < to; t += step) h.record(agents, t)
  return to
}

const linesIn = (dir, date) =>
  fs
    .readFileSync(path.join(dir, `${date}.jsonl`), 'utf8')
    .split('\n')
    .filter(Boolean)
    .map(l => JSON.parse(l))

test('time in each state adds up per agent, the most working first', () => {
  const dir = tempDir()
  const h = new History({ dir })
  let t = AT
  t = hold(h, [agent('a', 'working'), agent('b', 'ask', { ask: 'permission' })], t, t + 10 * MIN)
  t = hold(h, [agent('a', 'done'), agent('b', 'working')], t, t + 5 * MIN)
  t = hold(h, [agent('a', 'compacting'), agent('b', 'working')], t, t + 1 * MIN)
  t = hold(h, [agent('a', 'idle'), agent('b', 'working')], t, t + 2 * MIN)
  const day = h.day(DAY, t)
  assert.deepEqual(
    day.agents.map(a => a.sid),
    ['a', 'b'],
  )
  const [a, b] = day.agents
  assert.equal(a.totals.working, 10 * MIN)
  assert.equal(a.totals.yourMove, 5 * MIN)
  assert.equal(a.totals.compacting, 1 * MIN)
  assert.equal(a.totals.idle, 2 * MIN)
  assert.equal(b.totals.asking, 10 * MIN)
  assert.equal(b.totals.working, 8 * MIN)
  assert.equal(a.title, 'a title')
  assert.equal(a.folder, 'a-folder')
  assert.equal(a.tool, 'claude')
  assert.deepEqual(
    a.segments.map(s => s.state),
    ['working', 'yourMove', 'compacting', 'idle'],
  )
  assert.equal(day.totals.working, 18 * MIN)
  assert.equal(day.totals.asking, 10 * MIN)
})

test('only changes are written, not every read', () => {
  const dir = tempDir()
  const h = new History({ dir })
  let t = AT
  t = hold(h, [agent('a', 'working')], t, t + 30 * 1000)
  hold(h, [agent('a', 'done')], t, t + 30 * 1000)
  const lines = linesIn(dir, DAY)
  assert.deepEqual(
    lines.map(l => l.boot ? 'boot' : l.s),
    ['boot', 'working', 'yourMove'],
  )
  // His names go on his first line only.
  assert.equal(lines[1].title, 'a title')
  assert.equal(lines[2].title, undefined)
})

test('a change is dated when it was first seen, not when it settled', () => {
  const dir = tempDir()
  const h = new History({ dir })
  let t = hold(h, [agent('a', 'working')], AT, AT + MIN)
  hold(h, [agent('a', 'done')], t, t + MIN)
  const seg = h.day(DAY, t + MIN).agents[0].segments
  assert.deepEqual(seg[0], { state: 'working', from: AT, to: AT + MIN })
  assert.equal(seg[1].from, AT + MIN)
})

test('a state shorter than two seconds that flips back is never written', () => {
  const dir = tempDir()
  const h = new History({ dir })
  let t = hold(h, [agent('a', 'working')], AT, AT + MIN)
  t = hold(h, [agent('a', 'done')], t, t + 1500)
  t = hold(h, [agent('a', 'working')], t, t + MIN)
  // And missing from one read is not gone.
  t = hold(h, [], t, t + 1000)
  t = hold(h, [agent('a', 'working')], t, t + MIN)
  assert.equal(linesIn(dir, DAY).filter(l => l.sid).length, 1)
  const a = h.day(DAY, t).agents[0]
  assert.equal(a.totals.working, 3 * MIN + 2500)
  assert.equal(a.segments.length, 1)
})

test('an agent gone from the list ends his segment', () => {
  const dir = tempDir()
  const h = new History({ dir })
  let t = hold(h, [agent('a', 'working'), agent('b', 'working')], AT, AT + MIN)
  t = hold(h, [agent('b', 'working')], t, t + 5 * MIN)
  const day = h.day(DAY, t)
  const a = day.agents.find(x => x.sid === 'a')
  assert.equal(a.totals.working, MIN)
  assert.equal(day.agents.find(x => x.sid === 'b').totals.working, 6 * MIN)
  assert.deepEqual(linesIn(dir, DAY).find(l => l.sid === 'a' && l.s === null), { t: AT + MIN, sid: 'a', s: null })
})

test('a new title is kept, and the latest wins', () => {
  const dir = tempDir()
  const h = new History({ dir })
  let t = hold(h, [agent('a', 'working')], AT, AT + MIN)
  t = hold(h, [agent('a', 'working', { title: 'Fix the login bug' })], t, t + MIN)
  const a = h.day(DAY, t).agents[0]
  assert.equal(a.title, 'Fix the login bug')
  assert.equal(a.folder, 'a-folder')
  // A rename is not a new segment.
  assert.equal(a.segments.length, 1)
})

test('today\'s open segment runs to now', () => {
  const dir = tempDir()
  const h = new History({ dir })
  const t = hold(h, [agent('a', 'working')], AT, AT + MIN)
  assert.equal(h.day(DAY, t + 10 * 1000).agents[0].totals.working, MIN + 10 * 1000)
})

test('while something is open the app writes a beat each minute, and nothing else', () => {
  const dir = tempDir()
  const h = new History({ dir })
  hold(h, [agent('a', 'working')], AT, AT + 10 * MIN)
  const beats = linesIn(dir, DAY).filter(l => l.beat)
  assert.ok(beats.length >= 9 && beats.length <= 10, `${beats.length} beats`)
  for (let i = 1; i < beats.length; i++) assert.ok(beats[i].t - beats[i - 1].t >= BEAT_MS)
})

test('after a crash, what was open ends at the last line the old run wrote', () => {
  const dir = tempDir()
  const before = new History({ dir })
  const t = hold(before, [agent('a', 'working')], AT, AT + 10 * MIN + 30 * 1000)
  const lastLine = linesIn(dir, DAY).at(-1).t
  // The app is gone (no close) for an hour, then starts again.
  const after = new History({ dir })
  const back = t + 60 * MIN
  const end = hold(after, [agent('a', 'done')], back, back + 5 * MIN)
  const a = after.day(DAY, end).agents[0]
  assert.deepEqual(a.segments[0], { state: 'working', from: AT, to: lastLine })
  assert.ok(t - lastLine <= BEAT_MS)
  assert.deepEqual(a.segments[1], { state: 'yourMove', from: back, to: end })
})

test('a quit the app hears ends everything then', () => {
  const dir = tempDir()
  const h = new History({ dir })
  const t = hold(h, [agent('a', 'working')], AT, AT + 90 * 1000)
  h.close(t)
  const reader = new History({ dir })
  assert.deepEqual(reader.day(DAY, t + 60 * MIN).agents[0].segments, [{ state: 'working', from: AT, to: t }])
})

test('a long gap between reads (the Mac asleep) ends what was open at the last read', () => {
  const dir = tempDir()
  const h = new History({ dir })
  const t = hold(h, [agent('a', 'working')], AT, AT + 90 * 1000)
  const lastRead = t - 500
  const back = t + 30 * MIN
  const end = hold(h, [agent('a', 'working')], back, back + MIN)
  const a = h.day(DAY, end).agents[0]
  assert.deepEqual(a.segments, [
    { state: 'working', from: AT, to: lastRead },
    { state: 'working', from: back, to: end },
  ])
})

test('a segment crossing midnight is split between the two days', () => {
  const dir = tempDir()
  const h = new History({ dir })
  const night = new Date(2026, 10, 5, 23, 50).getTime()
  const midnight = new Date(2026, 10, 6).getTime()
  const t = hold(h, [agent('a', 'working')], night, midnight + 20 * MIN)
  const first = new History({ dir }).day('2026-11-05', t)
  const second = h.day('2026-11-06', t)
  assert.deepEqual(first.agents[0].segments, [{ state: 'working', from: night, to: midnight }])
  assert.deepEqual(second.agents[0].segments, [{ state: 'working', from: midnight, to: t }])
  // The new day's file stands alone: it has his names too.
  assert.equal(second.agents[0].title, 'a title')
})

test('days lists the days with data, newest first, and prune drops the old ones', () => {
  const dir = tempDir()
  for (const d of ['2026-09-01', '2026-10-07', '2026-10-06', '2026-11-05']) fs.writeFileSync(path.join(dir, `${d}.jsonl`), '')
  fs.writeFileSync(path.join(dir, 'notes.txt'), '')
  const h = new History({ dir, keepDays: 30 })
  assert.deepEqual(h.days(), ['2026-11-05', '2026-10-07', '2026-10-06', '2026-09-01'])
  h.prune(AT)
  // Today and the 29 days before it stay.
  assert.deepEqual(h.days(), ['2026-11-05', '2026-10-07'])
  assert.ok(fs.existsSync(path.join(dir, 'notes.txt')))
})

test('a day with no file, or a date that is not one, is empty', () => {
  const h = new History({ dir: tempDir() })
  assert.deepEqual(h.day('2026-01-01', AT), { date: '2026-01-01', agents: [], totals: { working: 0, yourMove: 0, asking: 0, compacting: 0, idle: 0 } })
  assert.deepEqual(h.day('../../etc/passwd', AT).agents, [])
})

test('a half-written line from a crash is skipped', () => {
  const dir = tempDir()
  const h = new History({ dir })
  const t = hold(h, [agent('a', 'working')], AT, AT + MIN)
  fs.appendFileSync(path.join(dir, `${DAY}.jsonl`), '{"t":12')
  assert.equal(h.day(DAY, t).agents[0].totals.working, MIN)
})

test('nothing is written while there are no agents', () => {
  const dir = tempDir()
  const h = new History({ dir })
  hold(h, [], AT, AT + 5 * MIN)
  assert.deepEqual(h.days(), [])
})

test('a folder it cannot write to never throws', () => {
  const dir = tempDir()
  const blocked = path.join(dir, 'file')
  fs.writeFileSync(blocked, '')
  const h = new History({ dir: path.join(blocked, 'history') })
  assert.doesNotThrow(() => hold(h, [agent('a', 'working')], AT, AT + MIN))
  assert.doesNotThrow(() => h.close(AT + MIN))
  assert.deepEqual(h.days(), [])
  assert.deepEqual(h.day(DAY, AT).agents, [])
  assert.doesNotThrow(() => h.prune(AT))
})
