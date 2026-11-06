import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

import {
  activeBlock,
  blocks,
  costOf,
  count,
  dedupe,
  entryOfLine,
  HOUR_MS,
  keyLines,
  limitsOf,
  modelKey,
  money,
  pricesFor,
  Usage,
  WEEK_MS,
} from './usage.js'

const NOW = Date.parse('2026-11-05T18:30:00.000Z')
const iso = ms => new Date(ms).toISOString()
const close = (a, b) => assert.ok(Math.abs(a - b) < 1e-9, `${a} is not ${b}`)

// One assistant line as Claude Code writes it.
function line({ at = NOW, model = 'claude-opus-5-5', id = 'msg_1', req = 'req_1', usage = {}, type = 'assistant' } = {}) {
  return JSON.stringify({
    type,
    timestamp: iso(at),
    requestId: req,
    message: {
      model,
      id,
      role: 'assistant',
      content: [{ type: 'text', text: 'hi' }],
      usage: { input_tokens: 10, output_tokens: 100, cache_read_input_tokens: 1000, cache_creation_input_tokens: 0, ...usage },
    },
  })
}

function tempDir() {
  return fs.mkdtempSync(path.join(os.tmpdir(), 'pixelings-usage-'))
}

function write(dir, rel, lines, mtime) {
  const file = path.join(dir, 'projects', rel)
  fs.mkdirSync(path.dirname(file), { recursive: true })
  fs.writeFileSync(file, lines.map(l => `${l}\n`).join(''))
  if (mtime) fs.utimesSync(file, mtime / 1000, mtime / 1000)
  return file
}

test('model ids go by their plain name, whatever the provider or tags', () => {
  assert.equal(modelKey('claude-opus-5-5'), 'claude-opus-5-5')
  assert.equal(modelKey('claude-opus-4-6[1m]'), 'claude-opus-4-6')
  assert.equal(modelKey('claude-haiku-4-5-20251001'), 'claude-haiku-4-5')
  assert.equal(modelKey('us.anthropic.claude-sonnet-4-5-20250929-v1:0'), 'claude-sonnet-4-5')
  assert.equal(modelKey('claude-opus-4-5@20251101'), 'claude-opus-4-5')
  assert.equal(modelKey('claude-opus-4-20250514'), 'claude-opus-4')
  assert.equal(modelKey('claude-sonnet-4-0'), 'claude-sonnet-4')
  assert.equal(pricesFor('claude-opus-4-8').input, 5)
  assert.equal(pricesFor('claude-3-opus-20240229'), undefined)
})

test('the Claude 5 family has its published prices', () => {
  assert.deepEqual(
    ['claude-opus-5-5', 'claude-sonnet-5-5', 'claude-haiku-5-5', 'claude-fable-5-1'].map(m => {
      const p = pricesFor(m)
      return [p.input, p.output, p.cacheWrite, p.cacheWrite1h, p.cacheRead]
    }),
    [
      [4, 20, 5, 8, 0.2],
      [2, 10, 2.5, 4, 0.1],
      [0.1, 0.5, 0.125, 0.2, 0.01],
      [10, 50, 12.5, 20, 0.25],
    ],
  )
})

test('a response costs each kind of token at its own price', () => {
  // A million of each on Opus 5.5: $4 in, $20 out, $0.20 read, $5 written.
  const usage = {
    input_tokens: 1e6,
    output_tokens: 1e6,
    cache_read_input_tokens: 1e6,
    cache_creation_input_tokens: 1e6,
  }
  close(costOf('claude-opus-5-5', usage), 29.2)
})

test('cache written for an hour costs twice the input price, for five minutes 1.25 times', () => {
  const usage = {
    input_tokens: 0,
    output_tokens: 0,
    cache_creation_input_tokens: 2e6,
    cache_creation: { ephemeral_5m_input_tokens: 1e6, ephemeral_1h_input_tokens: 1e6 },
  }
  close(costOf('claude-sonnet-4-6', usage), 3.75 + 6)
})

test('fast mode, US-only inference and long Haiku 5.5 prompts cost more', () => {
  const out = { input_tokens: 0, output_tokens: 1e6 }
  close(costOf('claude-opus-5-5', { ...out, speed: 'fast' }), 40)
  close(costOf('claude-opus-5-5', { ...out, inference_geo: 'us' }), 22)
  close(costOf('claude-opus-4-5', { ...out, inference_geo: 'us' }), 25)
  close(costOf('claude-haiku-5-5', { input_tokens: 100_000, output_tokens: 0 }), 0.01)
  close(costOf('claude-haiku-5-5', { input_tokens: 100_001, output_tokens: 0 }), 0.0500005)
})

test('a model with no prices costs nothing', () => {
  assert.equal(costOf('claude-something-9', { input_tokens: 1e6, output_tokens: 1e6 }), 0)
})

test('only assistant lines with usage are responses', () => {
  const e = entryOfLine(line())
  assert.equal(e.key, 'msg_1:req_1')
  assert.equal(e.at, NOW)
  assert.deepEqual([e.input, e.output, e.cacheRead, e.cacheWrite], [10, 100, 1000, 0])
  assert.equal(entryOfLine(line({ type: 'user' })), undefined)
  assert.equal(entryOfLine(line({ model: '<synthetic>' })), undefined)
  assert.equal(entryOfLine('{"type":"assistant","message":{"usage"'), undefined)
  assert.equal(entryOfLine('{"type":"summary"}'), undefined)
})

test('a response written as several lines, or in several files, counts once', () => {
  const a = { key: 'm:r', at: 2, output: 8 }
  const b = { key: 'm:r', at: 1, output: 100 }
  const c = { key: 'n:s', at: 3, output: 5 }
  const d = { key: undefined, at: 0, output: 1 }
  const out = dedupe([a, b, c, a, d])
  assert.equal(out.length, 3)
  assert.deepEqual(out.map(e => [e.at, e.output]), [[0, 1], [1, 100], [3, 5]])
  // The fullest line is kept, at the earliest time.
  assert.deepEqual(dedupe([{ key: 'x', at: 1, output: 1 }, { key: 'x', at: 5, output: 9 }]), [{ key: 'x', at: 1, output: 9 }])
})

test('a block starts at the hour of its first message and lasts five hours', () => {
  const h = HOUR_MS
  const base = Date.parse('2026-11-05T09:00:00.000Z')
  const at = ms => ({ at: base + ms })
  const bs = blocks([at(0.5 * h), at(2 * h), at(5.2 * h), at(11 * h)])
  assert.deepEqual(
    bs.map(b => [b.start - base, b.end - base, b.entries.length]),
    [
      [0, 5 * h, 2],
      // Past the first block's end: the next starts at that message's hour.
      [5 * h, 10 * h, 1],
      // After a gap of five hours or more.
      [11 * h, 16 * h, 1],
    ],
  )
})

test('the active block is the last one, until it ends', () => {
  const base = Date.parse('2026-11-05T09:00:00.000Z')
  const entries = [{ at: base + 20 * 60_000 }]
  assert.equal(activeBlock(entries, base + 4 * HOUR_MS).start, base)
  assert.equal(activeBlock(entries, base + 5 * HOUR_MS), undefined)
  assert.equal(activeBlock([], base), undefined)
})

test('your plan use comes from Claude Code config, when it has it', () => {
  const json = {
    cachedUsageUtilization: {
      fetchedAtMs: NOW - 60_000,
      utilization: {
        five_hour: { utilization: 23, resets_at: iso(NOW + HOUR_MS) },
        seven_day: { utilization: 41.5, resets_at: Math.floor((NOW + 2 * 24 * HOUR_MS) / 1000) },
      },
    },
  }
  assert.deepEqual(limitsOf(json, NOW), {
    fiveHour: { pct: 23, resetsAt: NOW + HOUR_MS },
    sevenDay: { pct: 41.5, resetsAt: NOW + 2 * 24 * HOUR_MS },
    fetchedAt: NOW - 60_000,
  })
  // Past its reset, a window is no longer known.
  assert.equal(limitsOf(json, NOW + 3 * 24 * HOUR_MS), null)
  assert.equal(limitsOf({ cachedUsageUtilization: { utilization: { five_hour: null, seven_day: null } } }, NOW), null)
  assert.equal(limitsOf({}, NOW), null)
})

test('usage adds up the active block and the last seven days from every transcript', () => {
  const dir = tempDir()
  const opus = { input_tokens: 0, output_tokens: 1e6, cache_read_input_tokens: 0 }
  write(dir, 'a/s1.jsonl', [
    // Two days ago: in the week, not the block.
    line({ at: NOW - 48 * HOUR_MS, id: 'old', req: 'r0', usage: opus }),
    // In the block (it started at 17:00), written as two lines.
    line({ at: NOW - 60 * 60_000, id: 'm1', req: 'r1', usage: { ...opus, output_tokens: 10 } }),
    line({ at: NOW - 60 * 60_000 + 500, id: 'm1', req: 'r1', usage: opus }),
    '{"type":"user","message":{"role":"user","content":"what is usage?"}}',
  ])
  // A subagent, and a resumed session that repeats m1.
  write(dir, 'a/s1/subagents/agent-x.jsonl', [line({ at: NOW - 30 * 60_000, id: 'm2', req: 'r2', model: 'claude-haiku-4-5-20251001', usage: opus })])
  write(dir, 'b/s2.jsonl', [line({ at: NOW - 60 * 60_000, id: 'm1', req: 'r1', usage: opus })])
  // A model with no prices.
  write(dir, 'b/s3.jsonl', [line({ at: NOW - 10 * 60_000, id: 'm3', req: 'r3', model: 'claude-new-9', usage: opus })])
  // More than a week ago, in a file written more than a week ago.
  write(dir, 'c/old.jsonl', [line({ at: NOW - 8 * 24 * HOUR_MS, id: 'm4', req: 'r4', usage: opus })], NOW - 8 * 24 * HOUR_MS)

  const u = new Usage({ dir, now: NOW, configFile: path.join(dir, 'none.json') })
  const r = u.read()
  assert.equal(r.at, NOW)
  assert.equal(r.fiveHour.start, Date.parse('2026-11-05T17:00:00.000Z'))
  assert.equal(r.fiveHour.resetsAt, Date.parse('2026-11-05T22:00:00.000Z'))
  // m1 on Opus 5.5 ($20), m2 on Haiku 4.5 ($5), m3 unpriced.
  assert.equal(r.fiveHour.tokens.output, 3e6)
  close(r.fiveHour.cost, 25)
  assert.equal(r.sevenDay.tokens.output, 4e6)
  close(r.sevenDay.cost, 45)
  assert.equal(r.sevenDay.tokens.total, 4e6)
  assert.deepEqual(r.unpriced, ['claude-new-9'])
  assert.equal(r.limits, null)
  // The old file was not kept.
  assert.equal(u.files.size, 4)
})

test('only what was added to a transcript is read again, and a half-written line waits', () => {
  const dir = tempDir()
  const file = write(dir, 'a/s.jsonl', [line({ id: 'm1', req: 'r1', at: NOW - 1000 })])
  const u = new Usage({ dir, configFile: path.join(dir, 'none.json') })
  assert.equal(u.read(NOW).sevenDay.tokens.output, 100)
  const offset = u.files.get(file).offset

  const next = line({ id: 'm2', req: 'r2', at: NOW - 500 })
  fs.appendFileSync(file, next.slice(0, 40))
  assert.equal(u.read(NOW).sevenDay.tokens.output, 100)
  assert.equal(u.files.get(file).offset, offset)

  fs.appendFileSync(file, `${next.slice(40)}\n`)
  assert.equal(u.read(NOW).sevenDay.tokens.output, 200)
  assert.equal(u.files.get(file).offset, fs.statSync(file).size)
})

test('a transcript that got shorter is read again from the start', () => {
  const dir = tempDir()
  const file = write(dir, 'a/s.jsonl', [line({ id: 'm1', req: 'r1' }), line({ id: 'm2', req: 'r2' })])
  const u = new Usage({ dir, configFile: path.join(dir, 'none.json') })
  assert.equal(u.read(NOW + 1).sevenDay.tokens.output, 200)
  fs.writeFileSync(file, `${line({ id: 'm3', req: 'r3' })}\n`)
  assert.equal(u.read(NOW + 1).sevenDay.tokens.output, 100)
})

test('lines longer than a read, and characters split across reads, are read whole', () => {
  const dir = tempDir()
  const big = JSON.stringify({ type: 'user', message: { content: 'é'.repeat(3 * 1024 * 1024) } })
  write(dir, 'a/s.jsonl', [big, line({ id: 'm1', req: 'r1' }), big, line({ id: 'm2', req: 'r2' })])
  const u = new Usage({ dir, configFile: path.join(dir, 'none.json') })
  assert.equal(u.read(NOW + 1).sevenDay.tokens.output, 200)
})

test('responses age out of the week and the block as time goes on', () => {
  const dir = tempDir()
  write(dir, 'a/s.jsonl', [line({ at: NOW })])
  const u = new Usage({ dir, configFile: path.join(dir, 'none.json') })
  assert.notEqual(u.read(NOW + 1).fiveHour, null)
  const later = u.read(NOW + 6 * HOUR_MS)
  assert.equal(later.fiveHour, null)
  assert.equal(later.sevenDay.tokens.output, 100)
  assert.equal(u.read(NOW + WEEK_MS + 1).sevenDay.tokens.output, 0)
})

test('the plan use is read from Claude Code config beside the transcripts', () => {
  const dir = tempDir()
  fs.writeFileSync(
    path.join(dir, '.claude.json'),
    JSON.stringify({ cachedUsageUtilization: { fetchedAtMs: NOW, utilization: { five_hour: { utilization: 12, resets_at: iso(NOW + HOUR_MS) } } } }),
  )
  const r = new Usage({ dir }).read(NOW)
  assert.deepEqual(r.limits, { fiveHour: { pct: 12, resetsAt: NOW + HOUR_MS }, sevenDay: null, fetchedAt: NOW })
  assert.equal(r.fiveHour, null)
})

test('no Claude folder at all is no usage, not an error', () => {
  const r = new Usage({ dir: path.join(tempDir(), 'missing') }).read(NOW)
  assert.equal(r.fiveHour, null)
  assert.deepEqual(r.sevenDay, { tokens: { input: 0, output: 0, cacheRead: 0, cacheWrite: 0, total: 0 }, cost: 0 })
})

test('money and token counts are short', () => {
  assert.deepEqual([0.424, 4.2, 61.44, 612.4, 1234, 12_345].map(money), ['$0.42', '$4.20', '$61.4', '$612', '$1234', '$12K'])
  assert.deepEqual([950, 1234, 12_345, 1_234_567, 123_456_789, 1.2e9].map(count), ['950', '1.2K', '12K', '1.2M', '123M', '1.2B'])
})

test('a deck key shows the block, its reset, the week, then plan use or tokens', () => {
  const usage = {
    fiveHour: { start: NOW - HOUR_MS, resetsAt: NOW + 2 * HOUR_MS + 10 * 60_000, tokens: {}, cost: 4.2 },
    sevenDay: { tokens: { total: 561_390_945 }, cost: 61 },
    unpriced: [],
    limits: null,
    at: NOW,
  }
  assert.deepEqual(keyLines(usage), ['5H $4.20', 'RESET 2H10M', '7D $61.0', '7D 561M TK'])
  const withLimits = { ...usage, limits: { fiveHour: { pct: 23.4 }, sevenDay: { pct: 100 } } }
  assert.equal(keyLines(withLimits)[3], 'USE 23/100%')
  assert.deepEqual(keyLines({ fiveHour: null, sevenDay: { tokens: { total: 0 }, cost: 0 }, at: NOW }), ['5H --', 'NO BLOCK', '7D $0.00', '7D 0 TK'])
  for (const l of keyLines(withLimits)) assert.ok(l.length <= 11 && l === l.toUpperCase())
})
