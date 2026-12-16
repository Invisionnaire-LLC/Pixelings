import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { DatabaseSync } from 'node:sqlite'

import { CodeForgeThreads } from './codeforge.js'

const NOW = 1_800_000_000_000
const MIN = 60_000

// A CodeForge data folder with the parts of its database that are read.
function home() {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'codeforge-'))
  fs.writeFileSync(path.join(dir, 'server.lock'), '4242\n')
  const db = new DatabaseSync(path.join(dir, 'codeforge.db'))
  db.exec(`
    PRAGMA journal_mode = WAL;
    CREATE TABLE projects (id TEXT, root_path TEXT);
    CREATE TABLE provider_instances (id TEXT, kind TEXT);
    CREATE TABLE threads (id TEXT, project_id TEXT, title TEXT, instance_id TEXT, status TEXT, archived_at INTEGER,
      deleted_at INTEGER, settled_at INTEGER, last_activity_at INTEGER, created_at INTEGER, updated_at INTEGER, worktree TEXT, context TEXT);
    CREATE TABLE runs (thread_id TEXT, ordinal INTEGER, status TEXT, startup TEXT, started_at INTEGER, ended_at INTEGER,
      created_at INTEGER, rolled_back_at INTEGER);
    CREATE TABLE asks (thread_id TEXT, kind TEXT, status TEXT, created_at INTEGER);
    CREATE TABLE thread_sessions (thread_id TEXT, instance_id TEXT, native_session_id TEXT);
    CREATE TABLE processes (pid INTEGER, spawned_at INTEGER, kind TEXT);
    INSERT INTO projects VALUES ('p', '/code/app');
    INSERT INTO provider_instances VALUES ('claude', 'claude'), ('codex', 'codex');
    INSERT INTO processes VALUES (77, 1, 'claude');`)
  const insert = (table, row) =>
    db.prepare(`INSERT INTO ${table} (${Object.keys(row)}) VALUES (${Object.keys(row).map(() => '?')})`).run(...Object.values(row))
  const thread = (id, over = {}) => {
    insert('threads', { id, project_id: 'p', title: id, instance_id: 'claude', status: 'idle', last_activity_at: NOW, created_at: NOW - 60 * MIN, updated_at: NOW, ...over })
    insert('thread_sessions', { thread_id: id, instance_id: 'claude', native_session_id: `s-${id}` })
  }
  const run = (id, status, at, over = {}) => insert('runs', { thread_id: id, ordinal: 1, status, created_at: at, started_at: at, ended_at: at, ...over })
  return { dir, db, insert, thread, run }
}
const reader = (dir, isAlive = () => true) => new CodeForgeThreads({ dir, isAlive })
const byId = agents => Object.fromEntries(agents.map(a => [a.sid, a]))

test("each thread shows what CodeForge says it is doing", () => {
  const { dir, insert, thread, run } = home()
  thread('working', { status: 'running', context: '{"used":400000,"limit":1000000}' })
  run('working', 'running', NOW - MIN, { ended_at: null })
  thread('compacting', { status: 'running' })
  run('compacting', 'running', NOW - MIN, { startup: 'compacting' })
  thread('question', { status: 'needs-input' })
  run('question', 'waiting', NOW - 5 * MIN)
  insert('asks', { thread_id: 'question', kind: 'question', status: 'open', created_at: NOW - 2 * MIN })
  thread('approval', { status: 'needs-input' })
  run('approval', 'waiting', NOW - 5 * MIN)
  insert('asks', { thread_id: 'approval', kind: 'question', status: 'answered', created_at: NOW - 3 * MIN })
  insert('asks', { thread_id: 'approval', kind: 'approval', status: 'open', created_at: NOW - MIN })
  thread('done', { instance_id: 'codex', worktree: '{"path":"/trees/fix","branch":"fix","state":"ready"}' })
  run('done', 'completed', NOW - 10 * MIN)
  thread('failed', { status: 'error' })
  run('failed', 'failed', NOW - MIN)
  thread('idle')
  run('idle', 'completed', NOW - 40 * MIN)
  thread('stopped')
  run('stopped', 'interrupted', NOW - MIN)

  const a = byId(reader(dir).read(NOW).agents)
  assert.equal(a.working.kind, 'working')
  assert.equal(a.working.since, NOW - MIN)
  assert.equal(a.working.pct, 50)
  assert.equal(a.working.app, 'codeforge')
  assert.equal(a.working.tool, 'claude')
  assert.equal(a.working.cwd, '/code/app')
  assert.equal(a.compacting.kind, 'compacting')
  assert.deepEqual([a.question.kind, a.question.ask, a.question.since], ['ask', 'question', NOW - 2 * MIN])
  assert.deepEqual([a.approval.kind, a.approval.ask, a.approval.since], ['ask', 'permission', NOW - MIN])
  assert.deepEqual([a.done.kind, a.done.tool, a.done.folder], ['done', 'codex', 'fix'])
  assert.equal(a.failed.kind, 'done', 'a failed turn waits for you')
  assert.deepEqual([a.idle.kind, a.idle.idleSince], ['idle', NOW - 10 * MIN])
  assert.deepEqual([a.stopped.kind, a.stopped.idleSince], ['idle', NOW - MIN])
})

test('threads put away, never used or long quiet are left out', () => {
  const { dir, thread, run } = home()
  const old = NOW - 300 * MIN
  for (const [id, over] of [
    ['archived', { archived_at: NOW }],
    ['deleted', { deleted_at: NOW }],
    ['settled', { settled_at: NOW }],
    ['old', { last_activity_at: old, updated_at: old }],
    ['settled-busy', { settled_at: NOW, status: 'running' }],
    ['old-busy', { last_activity_at: old, updated_at: old, status: 'running' }],
  ]) {
    thread(id, over)
    run(id, over.status ?? 'completed', NOW - MIN)
  }
  thread('unused')
  assert.deepEqual(reader(dir).read(NOW).agents.map(a => a.sid).sort(), ['old-busy', 'settled-busy'])
})

test('CodeForge closed: its threads go, its sessions stay known, and it comes back', () => {
  const { dir, thread, run } = home()
  thread('t')
  run('t', 'completed', NOW)
  let open = false
  const threads = reader(dir, () => open)
  let got = threads.read(NOW)
  assert.deepEqual(got.agents, [])
  assert.ok(got.sids.has('s-t'))
  assert.equal(got.pids.size, 0, "a closed CodeForge's pids may be anyone's by now")
  assert.equal(threads.db, null)
  open = true
  got = threads.read(NOW)
  assert.equal(got.agents.length, 1)
  assert.ok(got.pids.has(77))
  open = false
  got = threads.read(NOW)
  assert.deepEqual(got.agents, [])
  assert.ok(got.sids.has('s-t'))
})

test('what CodeForge changes shows on the next read', () => {
  const { dir, db, thread, run } = home()
  thread('t', { status: 'running' })
  run('t', 'running', NOW - MIN)
  const threads = reader(dir)
  assert.equal(threads.read(NOW).agents[0].kind, 'working')
  db.exec("UPDATE threads SET status = 'idle'; UPDATE runs SET status = 'completed'")
  assert.equal(threads.read(NOW).agents[0].kind, 'done')
  threads.close()
})

test('no CodeForge, or a database laid out differently: nothing, and no error', () => {
  assert.deepEqual(reader(path.join(os.tmpdir(), 'no-codeforge-here')).read(NOW).agents, [])
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'codeforge-'))
  fs.writeFileSync(path.join(dir, 'server.lock'), '4242')
  new DatabaseSync(path.join(dir, 'codeforge.db')).exec('CREATE TABLE threads (id TEXT)')
  assert.deepEqual(reader(dir).read(NOW).agents, [])
})
