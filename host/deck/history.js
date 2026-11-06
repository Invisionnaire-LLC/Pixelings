// What each agent did, day by day: how long he spent working, waiting on
// you (your move), asking (a permission or a question), compacting and
// idle, for the window to show.
//
// The hub hands record() the live agents every read (500ms). Only changes
// are written: one short JSON line each, appended to <dir>/<YYYY-MM-DD>.jsonl
// for the local day the change happened on. day() reads a day's file back
// into segments and totals.
//
// The lines (t is ms since the epoch; every other field is optional):
//   { t, sid, s, title, folder, tool }  he is now in state s (working,
//                                       yourMove, asking, compacting, idle);
//                                       s: null, he is gone. title, folder
//                                       and tool only when they changed (and
//                                       on his first line in each file)
//   { t, sid, title }                   only his title (or folder) changed
//   { t, beat: 1 }                      the app was still here at t
//   { t, boot: 1 }                      the app started (or woke) at t
//   { t, end: 1 }                       everything open ends at t (midnight,
//                                       or the app quitting)
//
// The rules:
// - Settling: a new state is written only once it has held SETTLE_MS (2s),
//   and then with the time it was first seen, so nothing is lost but a blip.
//   One shorter than that which flips back (or on to something else) is
//   never written: its moment counts as whatever he was doing before. The
//   same goes for an agent missing from one read: he is gone only once he
//   has stayed gone 2s.
// - Restarts: the app can quit or crash without a word, so while anything is
//   open a beat line goes in every BEAT_MS (a minute). What was open when the
//   app went ends at the file's last line before the next boot line (or at
//   its last line, when there is none): at worst a minute short. A quit the
//   app hears (close()) ends everything exactly. A long gap between reads
//   (the Mac asleep, the app stalled) counts as a restart too, ended at the
//   last read before it.
// - Midnight: the first read after midnight ends everything open in the old
//   day's file at midnight and starts it again in the new day's, so each
//   file stands alone and a segment crossing midnight is split between days.
// - Idle is stored like the rest (one line when it starts, which also ends
//   what came before), so it costs nothing much; it counts only while he is
//   on the list the hub passes, so an agent hidden for being idle stops
//   counting.
import fs from 'node:fs'
import path from 'node:path'

// A new state counts once it has held this long.
export const SETTLE_MS = 2000
// While anything is open, the app says it is still here this often.
export const BEAT_MS = 60 * 1000
// Reads further apart than this mean the app was away (asleep, stalled).
export const GAP_MS = 30 * 1000

export const STATES = ['working', 'yourMove', 'asking', 'compacting', 'idle']
// The readers' kinds, in history's words.
const STATE_OF = { working: 'working', done: 'yourMove', ask: 'asking', compacting: 'compacting', idle: 'idle' }

const DATE = /^\d{4}-\d{2}-\d{2}$/
const FILE = /^(\d{4}-\d{2}-\d{2})\.jsonl$/
const DAY_MS = 24 * 60 * 60 * 1000

const pad = n => String(n).padStart(2, '0')

// The local date of a moment, as YYYY-MM-DD.
export function dateOf(t) {
  const d = new Date(t)
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`
}

// When a local day starts and ends (not always 24h apart, with summer time).
export function dayBounds(date) {
  const [y, m, d] = date.split('-').map(Number)
  return { from: new Date(y, m - 1, d).getTime(), to: new Date(y, m - 1, d + 1).getTime() }
}

const zero = () => Object.fromEntries(STATES.map(s => [s, 0]))

export class History {
  constructor({ dir, keepDays = 30 } = {}) {
    this.dir = dir
    this.keepDays = keepDays
    // sid → { state, title, folder, tool }: what the files say he is doing.
    this.open = new Map()
    // sid → { state, at }: a change not yet settled (state null: gone).
    this.pending = new Map()
    // sid → { title, folder, tool }: what today's file last said of him.
    this.meta = new Map()
    // The day the open states were last written to.
    this.today = null
    // The last read, and the last line written.
    this.lastAt = null
    this.wroteAt = null
    // Whether this run (or this waking) has yet to say it started.
    this.booting = true
  }

  // Takes the live agents (the hub's) at `now`, and writes what changed.
  record(agents, now = Date.now()) {
    const lines = []
    // Away a while: what was open ended at the last read before it.
    if (this.lastAt !== null && now - this.lastAt > GAP_MS) {
      if (this.open.size) lines.push({ t: this.lastAt, beat: 1 })
      this.forget()
    }
    if (this.lastAt !== null && now < this.lastAt) now = this.lastAt
    this.lastAt = now

    // Midnight since the last read: end the old day, start the new one.
    const today = dateOf(now)
    if (this.today !== null && this.today !== today && this.open.size) {
      const midnight = dayBounds(today).from
      // At midnight, but in the old day's file (day: where it goes).
      lines.push({ t: midnight, end: 1, day: this.today })
      this.meta.clear()
      for (const [sid, o] of this.open) lines.push(this.line(midnight, sid, o.state, o))
      for (const p of this.pending.values()) p.at = Math.max(p.at, midnight)
    }
    this.today = today

    const seen = new Map()
    for (const a of agents ?? []) {
      if (typeof a?.sid !== 'string' || !a.sid) continue
      seen.set(a.sid, {
        state: STATE_OF[a.kind] ?? 'idle',
        title: typeof a.title === 'string' ? a.title : undefined,
        folder: typeof a.folder === 'string' ? a.folder : undefined,
        tool: typeof a.tool === 'string' ? a.tool : undefined,
      })
    }

    for (const sid of new Set([...this.open.keys(), ...this.pending.keys(), ...seen.keys()])) {
      const live = seen.get(sid)
      const want = live?.state ?? null
      const was = this.open.get(sid)
      if (want === (was?.state ?? null)) {
        this.pending.delete(sid)
        // Same state, new name: latest wins.
        if (live && was && this.renamed(sid, live)) {
          Object.assign(was, live)
          lines.push(this.line(now, sid, undefined, live))
        }
        continue
      }
      let p = this.pending.get(sid)
      if (p?.state !== want) {
        p = { state: want, at: now }
        this.pending.set(sid, p)
      }
      if (now - p.at < SETTLE_MS) continue
      this.pending.delete(sid)
      if (want === null) {
        this.open.delete(sid)
        lines.push({ t: p.at, sid, s: null })
      } else {
        const next = { ...live }
        this.open.set(sid, next)
        lines.push(this.line(p.at, sid, want, next))
      }
    }

    // Nothing new, but something open: say the app is still here.
    if (!lines.length && this.open.size && now - (this.wroteAt ?? 0) >= BEAT_MS) lines.push({ t: now, beat: 1 })
    this.write(lines)
  }

  // The app is quitting: everything open ends now.
  close(now = Date.now()) {
    if (this.open.size) this.write([{ t: now, end: 1 }])
    this.forget()
    this.lastAt = null
  }

  // Starts afresh, as after a restart.
  forget() {
    this.open.clear()
    this.pending.clear()
    this.meta.clear()
    this.today = null
    this.booting = true
  }

  // Whether his title, folder or tool differs from what the file last said.
  renamed(sid, info) {
    const m = this.meta.get(sid)
    return !m || m.title !== info.title || m.folder !== info.folder || m.tool !== info.tool
  }

  // A line for him at t (state undefined: only his names), with whichever
  // of his names the day's file doesn't have yet.
  line(t, sid, state, info) {
    const out = { t, sid }
    if (state !== undefined) out.s = state
    const m = this.meta.get(sid) ?? {}
    for (const k of ['title', 'folder', 'tool']) if (info[k] !== undefined && info[k] !== m[k]) out[k] = info[k]
    this.meta.set(sid, { title: info.title, folder: info.folder, tool: info.tool })
    return out
  }

  // Appends lines to their days' files; a write that fails is lost.
  write(lines) {
    const real = lines.filter(l => !l.beat && !l.end)
    if (!lines.length) return
    if (this.booting && real.length) {
      // The first change of this run says so first, so what an earlier run
      // left open ends where that run's lines do.
      lines.unshift({ t: Math.min(...real.map(l => l.t)), boot: 1 })
      this.booting = false
    }
    const byDay = new Map()
    for (const { day, ...l } of lines) {
      const date = day ?? dateOf(l.t)
      byDay.set(date, (byDay.get(date) ?? '') + JSON.stringify(l) + '\n')
      this.wroteAt = Math.max(this.wroteAt ?? 0, l.t)
    }
    try {
      fs.mkdirSync(this.dir, { recursive: true })
      for (const [date, text] of byDay) fs.appendFileSync(path.join(this.dir, `${date}.jsonl`), text)
    } catch {
      // History is best effort: the app goes on without it.
    }
  }

  // A day's file, as its lines in time order (a torn or odd line skipped).
  lines(date) {
    let text = ''
    try {
      text = fs.readFileSync(path.join(this.dir, `${date}.jsonl`), 'utf8')
    } catch {
      return []
    }
    const out = []
    for (const raw of text.split('\n')) {
      if (!raw) continue
      try {
        const l = JSON.parse(raw)
        if (l && typeof l.t === 'number' && Number.isFinite(l.t)) out.push(l)
      } catch {
        // Half a line, from a crash mid-write.
      }
    }
    // Stable, so a boot line keeps its place before the line it came with.
    return out.sort((a, b) => a.t - b.t)
  }

  // What everyone did on a local day (YYYY-MM-DD), each agent with his
  // totals (ms) and segments, the most working first.
  day(date, now = Date.now()) {
    const empty = { date, agents: [], totals: zero() }
    if (typeof date !== 'string' || !DATE.test(date)) return empty
    const { from: dayFrom, to: dayTo } = dayBounds(date)
    const lines = this.lines(date)
    if (!lines.length) return empty

    const agents = new Map()
    const who = sid => {
      if (!agents.has(sid)) agents.set(sid, { sid, title: undefined, folder: undefined, tool: undefined, segments: [], open: null })
      return agents.get(sid)
    }
    const end = (a, t) => {
      if (!a.open) return
      const seg = { state: a.open.state, from: Math.max(a.open.from, dayFrom), to: Math.min(t, dayTo) }
      if (seg.to > seg.from) a.segments.push(seg)
      a.open = null
    }
    let last = null
    for (const l of lines) {
      if (l.boot) for (const a of agents.values()) end(a, last ?? l.t)
      else if (l.end) for (const a of agents.values()) end(a, l.t)
      else if (typeof l.sid === 'string') {
        const a = who(l.sid)
        for (const k of ['title', 'folder', 'tool']) if (typeof l[k] === 'string') a[k] = l[k]
        if (l.s === null || STATES.includes(l.s)) {
          end(a, l.t)
          if (l.s) a.open = { state: l.s, from: l.t }
        }
      }
      last = l.t
    }
    // Still open at the file's end: up to now when this run holds it open
    // (today), else where the file ends.
    for (const a of agents.values()) {
      if (!a.open) continue
      const live = this.today === date && this.open.get(a.sid)?.state === a.open.state
      end(a, live ? Math.max(now, last) : last)
    }

    const totals = zero()
    const out = []
    for (const a of agents.values()) {
      // Touching segments of one state are one.
      const segments = []
      for (const s of a.segments) {
        const prev = segments.at(-1)
        if (prev && prev.state === s.state && prev.to === s.from) prev.to = s.to
        else segments.push({ ...s })
      }
      if (!segments.length) continue
      const mine = zero()
      for (const s of segments) {
        mine[s.state] += s.to - s.from
        totals[s.state] += s.to - s.from
      }
      out.push({ sid: a.sid, title: a.title, folder: a.folder, tool: a.tool, totals: mine, segments })
    }
    out.sort((a, b) => b.totals.working - a.totals.working || (a.title ?? '').localeCompare(b.title ?? ''))
    return { date, agents: out, totals }
  }

  // The days with a file, newest first.
  days() {
    try {
      return fs
        .readdirSync(this.dir)
        .map(n => FILE.exec(n)?.[1])
        .filter(Boolean)
        .sort()
        .reverse()
    } catch {
      return []
    }
  }

  // Deletes the days older than keepDays (today is the first of them).
  prune(now = Date.now()) {
    const { from } = dayBounds(dateOf(now))
    const oldest = dateOf(from - (this.keepDays - 1) * DAY_MS + DAY_MS / 2)
    for (const date of this.days()) {
      if (date >= oldest) continue
      try {
        fs.unlinkSync(path.join(this.dir, `${date}.jsonl`))
      } catch {
        // Gone already, or not ours to delete: tried again next time.
      }
    }
  }
}
