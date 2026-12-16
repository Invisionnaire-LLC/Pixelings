// CodeForge's threads, from its own database (read only; CodeForge needs no
// changes or settings).
//
// CodeForge runs Claude Code and Codex itself: Claude Code without your
// plugins, so the pixelings plugin's hooks never run there, and each
// account in a folder of its own, so ~/.claude/sessions misses some. But
// its database, <data folder>/codeforge.db, says it all: each thread's
// title, folder, status and context, its turns (runs) and what it is asking
// (asks), and the Claude Code or Codex session behind it (thread_sessions).
// A thread's link is codeforge://thread/<thread id>.
//
// CodeForge is open while the pid in <data folder>/server.lock is alive;
// closed, its threads leave the deck. The sessions it runs (`sids` and
// `pids`) are always given, so the hub can drop the copies the Claude Code
// and Codex readers find.
import fs from 'node:fs'
import path from 'node:path'

import { codeForgeDir } from './paths.js'

export const CODEFORGE_DIR = codeForgeDir()
// How long after its last turn a thread still counts, unless told.
const KEEP_MS = 120 * 60_000
// A finished turn reads as "your move" this long, then as idle (as for
// Claude Code).
const YOUR_MOVE_MS = 30 * 60 * 1000

const NONE = { agents: [], sids: new Set(), pids: new Set() }

// Put away by you (settled), archived or deleted threads are left out, but
// a settled one still at work is not.
const THREADS = `
  SELECT t.id, t.title, t.status, t.created_at, t.worktree, t.context, p.root_path, i.kind AS provider
  FROM threads t
  JOIN projects p ON p.id = t.project_id
  LEFT JOIN provider_instances i ON i.id = t.instance_id
  WHERE t.deleted_at IS NULL AND t.archived_at IS NULL
    AND (t.status IN ('running', 'needs-input')
      OR (t.settled_at IS NULL AND max(t.last_activity_at, t.updated_at) > ?))`
const ACTIVE_RUN = `
  SELECT startup, coalesce(started_at, created_at) AS at FROM runs
  WHERE thread_id = ? AND status NOT IN ('completed', 'failed', 'interrupted') ORDER BY ordinal LIMIT 1`
const LAST_RUN = `
  SELECT status, coalesce(ended_at, started_at, created_at) AS at FROM runs
  WHERE thread_id = ? AND status IN ('completed', 'failed', 'interrupted') AND rolled_back_at IS NULL
  ORDER BY ordinal DESC LIMIT 1`
const OPEN_ASK = `
  SELECT kind, created_at AS at FROM asks
  WHERE thread_id = ? AND status = 'open' ORDER BY created_at LIMIT 1`

function parse(text) {
  try {
    return JSON.parse(text)
  } catch {
    return null
  }
}

// A thread as the deck shows agents, or null for one never used. `run` is
// its turn under way, or its last one; `ask` what it is asking.
export function agentOfThread(t, run, ask, now) {
  if (!run && !ask) return null
  let kind
  let since = run?.at ?? t.created_at
  let idleSince
  if (t.status === 'needs-input') {
    kind = 'ask'
    since = ask?.at ?? since
  } else if (t.status === 'running') kind = run.startup === 'compacting' ? 'compacting' : 'working'
  else if (run.status === 'interrupted') {
    // You stopped it.
    kind = 'idle'
    idleSince = since
  } else if (now - since < YOUR_MOVE_MS) kind = 'done'
  else {
    kind = 'idle'
    idleSince = since + YOUR_MOVE_MS
  }
  const cwd = parse(t.worktree)?.path || t.root_path
  const folder = path.basename(cwd)
  const context = parse(t.context)
  return {
    // The thread's own id: its session changes with its account.
    sid: t.id,
    pid: 0,
    tool: t.provider === 'codex' ? 'codex' : 'claude',
    kind,
    ask: kind === 'ask' ? (ask?.kind === 'question' ? 'question' : 'permission') : undefined,
    since,
    startedAt: t.created_at,
    // As for Claude Code: 80% of the window fills the bar.
    pct: context?.limit > 0 ? Math.min(100, Math.floor((context.used / context.limit / 0.8) * 100)) : undefined,
    title: t.title || folder,
    folder,
    cwd,
    app: 'codeforge',
    codeForgeThread: t.id,
    idleSince,
    byAgent: false,
  }
}

function alive(pid) {
  try {
    process.kill(pid, 0)
    return true
  } catch (e) {
    return e.code === 'EPERM'
  }
}

export class CodeForgeThreads {
  constructor({ dir = CODEFORGE_DIR, isAlive = alive } = {}) {
    this.dir = dir
    this.isAlive = isAlive
    this.db = null
    // The CodeForge process `db` was opened for; undefined before any read.
    this.pid = undefined
    this.last = NONE
  }

  // The pid of the CodeForge that is open, or null.
  running() {
    try {
      const pid = Number(fs.readFileSync(path.join(this.dir, 'server.lock'), 'utf8').trim())
      return Number.isInteger(pid) && pid > 0 && this.isAlive(pid) ? pid : null
    } catch {
      return null
    }
  }

  open() {
    const file = path.join(this.dir, 'codeforge.db')
    // Missing from older Nodes; the app's Electron has it.
    const sqlite = process.getBuiltinModule?.('node:sqlite')
    if (!sqlite || !fs.existsSync(file)) return null
    return new sqlite.DatabaseSync(file, { readOnly: true, timeout: 100 })
  }

  close() {
    this.db?.close()
    this.db = null
  }

  // { agents, sids, pids } at `now`: the threads to show, and the sessions
  // and processes that are CodeForge's. `keepMs`: how long after its last
  // turn a thread still counts.
  read(now = Date.now(), { keepMs = KEEP_MS } = {}) {
    const pid = this.running()
    if (pid !== this.pid) {
      this.close()
      this.pid = pid
      this.last = { ...NONE, sids: this.last.sids }
    } else if (pid === null) return this.last
    try {
      this.db ??= this.open()
      if (this.db) this.last = this.query(pid !== null, now, keepMs)
    } catch {
      // Busy, or a layout we don't know: what was last read stands.
      this.close()
    }
    // Closed, its database is let go of.
    if (pid === null) this.close()
    return this.last
  }

  query(open, now, keepMs) {
    const { db } = this
    const sids = new Set(db.prepare('SELECT native_session_id AS sid FROM thread_sessions').all().map(r => r.sid))
    if (!open) return { ...NONE, sids }
    const pids = new Set(db.prepare('SELECT pid FROM processes').all().map(r => r.pid))
    const active = db.prepare(ACTIVE_RUN)
    const last = db.prepare(LAST_RUN)
    const asks = db.prepare(OPEN_ASK)
    const agents = []
    for (const t of db.prepare(THREADS).all(now - keepMs)) {
      const busy = t.status === 'running' || t.status === 'needs-input'
      const run = (busy && active.get(t.id)) || last.get(t.id)
      const agent = agentOfThread(t, run, t.status === 'needs-input' ? asks.get(t.id) : undefined, now)
      if (agent) agents.push(agent)
    }
    return { agents, sids, pids }
  }
}
