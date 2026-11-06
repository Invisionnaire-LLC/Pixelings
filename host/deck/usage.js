// How much Claude Code you have used: in the 5-hour block you are in, and in
// the last 7 days. Tokens (input, output, cache reads and writes) and what
// they would cost at API prices, from Claude Code's own transcripts.
//
// Every response Claude Code gets is written to the session's transcript,
// ~/.claude/projects/<folder>/<session id>.jsonl (a subagent's to
// <session id>/subagents/agent-<id>.jsonl beside it), as an "assistant" line
// with the message's model, its usage and the time. One response can be
// written several times: a line per part of it (thinking, text, each tool
// call), and again in another file when a session is resumed or forked. So
// responses are counted once, by their message and request ids.
//
// Transcripts only grow, and some grow large, so each is read once, then
// only what was added since; files not written to in 7 days are not read.
//
// The 5-hour block is the usual one (as ccusage counts it): a block starts at
// the hour your first message after a 5-hour gap was sent in, and lasts 5
// hours; the next message after it starts the next. That is close to, not
// the same as, the window your plan's limit counts. When Claude Code has
// fetched your plan's own 5-hour and 7-day use, it keeps it in its config
// (~/.claude.json, "cachedUsageUtilization"); that is read too, as `limits`.
// It is not documented, so it is used only when it is there and has the
// shape it has had.
import fs from 'node:fs'
import path from 'node:path'

import { claudeDir } from './paths.js'

export const HOUR_MS = 60 * 60 * 1000
export const BLOCK_MS = 5 * HOUR_MS
export const WEEK_MS = 7 * 24 * HOUR_MS
// How much of a transcript is read at a time.
const CHUNK_BYTES = 4 * 1024 * 1024

// API prices, US dollars per million tokens, from Anthropic's pricing page
// (platform.claude.com/docs/en/about-claude/pricing, as of November 2026).
// cacheWrite is the 5-minute cache, cacheWrite1h the 1-hour one (Claude Code
// asks for the 1-hour one); cacheRead is a cache hit. `fast` is fast mode's
// prices (cache multipliers on top of its input price); `over100k` Haiku
// 5.5's prices for a prompt over 100,000 tokens; `geo` that US-only
// inference costs 1.1x (Claude 4.6 and later).
const price = (input, output, cacheRead, more = {}) => ({
  input,
  output,
  cacheWrite: input * 1.25,
  cacheWrite1h: input * 2,
  cacheRead,
  ...more,
})
// Fast mode: the input and output prices, cache reads at the model's own
// multiple of input.
const fast = (input, output, readMultiple) => price(input, output, input * readMultiple)

export const PRICES = {
  'claude-fable-5-1': price(10, 50, 0.25, { geo: true }),
  'claude-mythos-5-1': price(10, 50, 0.25, { geo: true }),
  'claude-fable-5': price(10, 50, 1, { geo: true }),
  'claude-mythos-5': price(10, 50, 1, { geo: true }),
  'claude-opus-5-5': price(4, 20, 0.2, { geo: true, fast: fast(8, 40, 0.05) }),
  'claude-opus-5': price(5, 25, 0.5, { geo: true, fast: fast(10, 50, 0.1) }),
  'claude-opus-4-8': price(5, 25, 0.5, { geo: true, fast: fast(10, 50, 0.1) }),
  'claude-opus-4-7': price(5, 25, 0.5, { geo: true }),
  'claude-opus-4-6': price(5, 25, 0.5, { geo: true }),
  'claude-opus-4-5': price(5, 25, 0.5),
  'claude-opus-4-1': price(15, 75, 1.5),
  'claude-opus-4': price(15, 75, 1.5),
  'claude-sonnet-5-5': price(2, 10, 0.1, { geo: true }),
  'claude-sonnet-5': price(2, 10, 0.2, { geo: true }),
  'claude-sonnet-4-6': price(3, 15, 0.3, { geo: true }),
  'claude-sonnet-4-5': price(3, 15, 0.3),
  'claude-sonnet-4': price(3, 15, 0.3),
  'claude-haiku-5-5': price(0.1, 0.5, 0.01, { geo: true, over100k: price(0.5, 2.5, 0.05) }),
  'claude-haiku-4-5': price(1, 5, 0.1),
}

// The name prices go by for a model id as a transcript has it: no provider
// prefix (us.anthropic.), no context tag ([1m]), no date or version.
export function modelKey(model) {
  if (typeof model !== 'string') return ''
  return model
    .toLowerCase()
    .replace(/\[[^\]]*\]$/, '')
    .replace(/^(?:[a-z]{2,6}\.)?anthropic\./, '')
    .replace(/-v\d+(?::\d+)?$/, '')
    .replace(/[@-]\d{8}$/, '')
    .replace(/-latest$/, '')
    .replace(/^(claude-(?:opus|sonnet)-4)-0$/, '$1')
}

// The prices for `model`, or undefined when there are none.
export const pricesFor = model => PRICES[modelKey(model)]

// One response's usage (message.usage) in tokens.
export function tokensOf(usage = {}) {
  const n = v => (Number.isFinite(v) && v > 0 ? v : 0)
  const cacheWrite = n(usage.cache_creation_input_tokens)
  const split = usage.cache_creation
  // Without the 5-minute/1-hour split, all of it is 5-minute.
  const cacheWrite1h = split ? Math.min(cacheWrite, n(split.ephemeral_1h_input_tokens)) : 0
  return {
    input: n(usage.input_tokens),
    output: n(usage.output_tokens),
    cacheRead: n(usage.cache_read_input_tokens),
    cacheWrite,
    cacheWrite1h,
  }
}

// What one response cost at API prices, in dollars; 0 when its model has
// no prices.
export function costOf(model, usage = {}) {
  let p = pricesFor(model)
  if (!p) return 0
  const t = tokensOf(usage)
  if (usage.speed === 'fast' && p.fast) p = { ...p.fast, geo: p.geo }
  else if (p.over100k && t.input + t.cacheRead + t.cacheWrite > 100_000) p = { ...p.over100k, geo: p.geo }
  const dollars =
    (t.input * p.input +
      t.output * p.output +
      t.cacheRead * p.cacheRead +
      (t.cacheWrite - t.cacheWrite1h) * p.cacheWrite +
      t.cacheWrite1h * p.cacheWrite1h) /
    1e6
  return p.geo && usage.inference_geo === 'us' ? dollars * 1.1 : dollars
}

// The response one transcript line is about, or undefined: when it was,
// which model, its tokens and cost, and the key it is counted once by.
export function entryOfLine(line) {
  // Most lines are not responses (and some are megabytes): skip those
  // before parsing.
  if (!line.includes('"usage"') || !line.includes('"assistant"')) return undefined
  let d
  try {
    d = JSON.parse(line)
  } catch {
    return undefined
  }
  const m = d?.message
  if (d?.type !== 'assistant' || !m || typeof m.usage !== 'object' || !m.usage) return undefined
  // Claude Code's own stand-in messages (an error, an interruption).
  if (!m.model || m.model === '<synthetic>') return undefined
  const at = Date.parse(d.timestamp ?? '')
  if (!Number.isFinite(at)) return undefined
  const ids = [m.id, d.requestId].filter(Boolean)
  return {
    key: ids.length ? ids.join(':') : undefined,
    at,
    model: m.model,
    ...tokensOf(m.usage),
    cost: costOf(m.model, m.usage),
  }
}

// `entries` with each response counted once: of the lines one response was
// written as, the one with the most output (an earlier line can be a part
// of it), at the first one's time. Sorted by time.
export function dedupe(entries) {
  const byKey = new Map()
  const out = []
  for (const e of entries) {
    if (!e.key) {
      out.push(e)
      continue
    }
    const was = byKey.get(e.key)
    if (!was) byKey.set(e.key, e)
    else {
      const keep = e.output > was.output ? e : was
      byKey.set(e.key, keep.at === Math.min(e.at, was.at) ? keep : { ...keep, at: Math.min(e.at, was.at) })
    }
  }
  return out.concat([...byKey.values()]).sort((a, b) => a.at - b.at)
}

// The 5-hour blocks in `entries` (sorted by time): each starts at the hour
// of its first response and takes every response until 5 hours past that,
// or until a gap of 5 hours. [{ start, end, last, entries }]
export function blocks(entries) {
  const out = []
  let block
  for (const e of entries) {
    if (!block || e.at - block.start >= BLOCK_MS || e.at - block.last >= BLOCK_MS) {
      const start = Math.floor(e.at / HOUR_MS) * HOUR_MS
      block = { start, end: start + BLOCK_MS, last: e.at, entries: [] }
      out.push(block)
    }
    block.entries.push(e)
    block.last = e.at
  }
  return out
}

// The block you are in at `now`, or undefined when there is none.
export function activeBlock(entries, now) {
  const last = blocks(entries).at(-1)
  return last && now < last.end && now - last.last < BLOCK_MS ? last : undefined
}

// The tokens and cost of `entries` added up.
export function total(entries) {
  const tokens = { input: 0, output: 0, cacheRead: 0, cacheWrite: 0, total: 0 }
  let cost = 0
  for (const e of entries) {
    tokens.input += e.input
    tokens.output += e.output
    tokens.cacheRead += e.cacheRead
    tokens.cacheWrite += e.cacheWrite
    cost += e.cost
  }
  tokens.total = tokens.input + tokens.output + tokens.cacheRead + tokens.cacheWrite
  return { tokens, cost: Math.round(cost * 1e6) / 1e6 }
}

// Your plan's own use, from the "cachedUsageUtilization" Claude Code keeps in
// its config's `json` (parsed), as it was at `now`: { fiveHour, sevenDay,
// fetchedAt }, each window { pct, resetsAt } or null, or null when there is
// none. A window whose reset has passed is no longer known.
export function limitsOf(json, now) {
  const c = json?.cachedUsageUtilization
  const u = c?.utilization
  if (!u || typeof u !== 'object') return null
  const windowOf = w => {
    if (!w || typeof w !== 'object' || !Number.isFinite(w.utilization)) return null
    const r = w.resets_at
    const resetsAt = typeof r === 'number' ? (r < 1e12 ? r * 1000 : r) : Date.parse(r ?? '')
    if (Number.isFinite(resetsAt) && resetsAt <= now) return null
    return { pct: w.utilization, resetsAt: Number.isFinite(resetsAt) ? resetsAt : null }
  }
  const fiveHour = windowOf(u.five_hour)
  const sevenDay = windowOf(u.seven_day)
  if (!fiveHour && !sevenDay) return null
  return { fiveHour, sevenDay, fetchedAt: Number.isFinite(c.fetchedAtMs) ? c.fetchedAtMs : null }
}

// Claude Code's config: in CLAUDE_CONFIG_DIR when that is set, else beside
// ~/.claude (~/.claude.json).
function configFileFor(dir) {
  const inside = path.join(dir, '.claude.json')
  return fs.existsSync(inside) ? inside : path.join(path.dirname(dir), '.claude.json')
}

export class Usage {
  constructor({ dir = claudeDir(), now, configFile } = {}) {
    this.dir = dir
    this.projects = path.join(dir, 'projects')
    this.configFile = configFile ?? configFileFor(dir)
    this.clock = typeof now === 'function' ? now : Number.isFinite(now) ? () => now : Date.now
    // file → { offset, mtimeMs, entries }: read again from `offset` once it
    // changes. Only the last 7 days' entries are kept.
    this.files = new Map()
    this.config = { mtimeMs: -1, json: null }
  }

  // Every transcript under projects/, however deep (subagents).
  list() {
    const found = []
    const walk = d => {
      let entries = []
      try {
        entries = fs.readdirSync(d, { withFileTypes: true })
      } catch {
        return
      }
      for (const e of entries) {
        if (e.isDirectory()) walk(path.join(d, e.name))
        else if (e.isFile() && e.name.endsWith('.jsonl')) found.push(path.join(d, e.name))
      }
    }
    walk(this.projects)
    return found
  }

  // A transcript brought up to date: what was added since the last read
  // (all of it the first time, or when it got shorter).
  update(file, st, since) {
    let was = this.files.get(file)
    if (was && st.size < was.offset) was = undefined
    if (was && st.size === was.offset) return was
    const entries = was ? was.entries : []
    let offset = was ? was.offset : 0
    const fd = fs.openSync(file, 'r')
    try {
      let buf = Buffer.alloc(Math.min(CHUNK_BYTES, st.size - offset))
      while (offset < st.size) {
        const want = Math.min(buf.length, st.size - offset)
        const got = fs.readSync(fd, buf, 0, want, offset)
        if (got <= 0) break
        // Only whole lines are read: a read can end mid-line (or mid
        // character), and that part waits for the next.
        const nl = buf.lastIndexOf(10, got - 1)
        if (nl < 0) {
          // One line longer than the buffer: a bigger one; or a line still
          // being written: next time.
          if (got < buf.length || offset + got >= st.size) break
          buf = Buffer.alloc(buf.length * 2)
          continue
        }
        for (const line of buf.toString('utf8', 0, nl).split('\n')) {
          const e = entryOfLine(line)
          if (e && e.at >= since) entries.push(e)
        }
        offset += nl + 1
      }
    } finally {
      fs.closeSync(fd)
    }
    const next = { offset, mtimeMs: st.mtimeMs, entries }
    this.files.set(file, next)
    return next
  }

  // Your plan's use from Claude Code's config, read again only once it
  // changes.
  limits(now) {
    try {
      const { mtimeMs } = fs.statSync(this.configFile)
      if (mtimeMs !== this.config.mtimeMs) {
        this.config = { mtimeMs, json: null }
        this.config.json = JSON.parse(fs.readFileSync(this.configFile, 'utf8'))
      }
    } catch {
      return null
    }
    return limitsOf(this.config.json, now)
  }

  // Your use at `now`: the 5-hour block you are in (or null), the last 7
  // days, the models with no prices, and your plan's own use when known.
  read(now = this.clock()) {
    const since = now - WEEK_MS
    const seen = new Set()
    const all = []
    for (const file of this.list()) {
      let st
      try {
        st = fs.statSync(file)
      } catch {
        continue
      }
      // Not written in 7 days: nothing in it counts.
      if (st.mtimeMs < since) continue
      seen.add(file)
      let f
      try {
        f = this.update(file, st, since)
      } catch {
        continue
      }
      if (f.entries.length && f.entries[0].at < since) f.entries = f.entries.filter(e => e.at >= since)
      for (const e of f.entries) all.push(e)
    }
    for (const file of this.files.keys()) if (!seen.has(file)) this.files.delete(file)
    const week = dedupe(all).filter(e => e.at <= now)
    const block = activeBlock(week, now)
    const unpriced = [...new Set(week.filter(e => !pricesFor(e.model)).map(e => e.model))].sort()
    return {
      fiveHour: block ? { start: block.start, resetsAt: block.end, ...total(block.entries) } : null,
      sevenDay: total(week),
      unpriced,
      limits: this.limits(now),
      at: now,
    }
  }
}

// Dollars, short: $0.42, $4.20, $61.4, $612, $1234, $12K.
export function money(dollars) {
  const d = Math.max(0, dollars || 0)
  if (d < 10) return `$${d.toFixed(2)}`
  if (d < 100) return `$${d.toFixed(1)}`
  if (d < 10_000) return `$${Math.round(d)}`
  return `$${Math.round(d / 1000)}K`
}

// Tokens, short: 950, 1.2K, 12K, 1.2M, 120M, 1.2B.
export function count(n) {
  const v = Math.max(0, n || 0)
  for (const [unit, size] of [['B', 1e9], ['M', 1e6], ['K', 1e3]]) {
    if (v >= size) {
      const x = v / size
      return `${x < 10 ? Math.floor(x * 10) / 10 : Math.floor(x)}${unit}`
    }
  }
  return String(Math.floor(v))
}

// How long until `at`, short: 2H10M, 45M.
function left(ms) {
  const m = Math.max(0, Math.ceil(ms / 60_000))
  return m >= 60 ? `${Math.floor(m / 60)}H${String(m % 60).padStart(2, '0')}M` : `${m}M`
}

// `usage` (from read()) for a deck key: four short lines, upper case, none
// over 11 characters. The block's cost and when it resets, the week's cost,
// then your plan's use when known (5-hour/7-day percent), else the week's
// tokens.
export function keyLines(usage, now = usage?.at ?? Date.now()) {
  const five = usage?.fiveHour
  const lines = [five ? `5H ${money(five.cost)}` : '5H --', five ? `RESET ${left(five.resetsAt - now)}` : 'NO BLOCK']
  lines.push(`7D ${money(usage?.sevenDay?.cost)}`)
  const l = usage?.limits
  if (l && (l.fiveHour || l.sevenDay)) {
    const pct = w => (w ? String(Math.round(w.pct)) : '--')
    lines.push(`USE ${pct(l.fiveHour)}/${pct(l.sevenDay)}%`)
  } else lines.push(`7D ${count(usage?.sevenDay?.tokens?.total)} TK`)
  return lines.map(s => s.toUpperCase().slice(0, 11))
}
