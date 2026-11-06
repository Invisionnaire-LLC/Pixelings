import { test } from 'node:test'
import assert from 'node:assert/strict'

import { askText, newAsks } from './notify.js'

test('only an agent that starts asking, or asks something else, is new', () => {
  let r = newAsks(new Map(), [
    { sid: 'a', ask: 'permission' },
    { sid: 'b', kind: 'working' },
  ])
  assert.deepEqual(
    r.fresh.map(a => a.sid),
    ['a'],
  )
  r = newAsks(r.asking, [
    { sid: 'a', ask: 'permission' },
    { sid: 'b', ask: 'question' },
  ])
  assert.deepEqual(
    r.fresh.map(a => a.sid),
    ['b'],
  )
  r = newAsks(r.asking, [{ sid: 'a', ask: 'question' }, { sid: 'b' }])
  assert.deepEqual(
    r.fresh.map(a => a.sid),
    ['a'],
  )
  // b answered; when it asks again it is new again.
  r = newAsks(r.asking, [{ sid: 'b', ask: 'question' }])
  assert.deepEqual(
    r.fresh.map(a => a.sid),
    ['b'],
  )
})

test('the notification names the session and what it asks', () => {
  assert.deepEqual(askText({ title: 'Fix login', ask: 'permission' }), { title: 'Fix login', body: 'Needs your permission' })
  assert.deepEqual(askText({ folder: 'my-repo', ask: 'question' }), { title: 'my-repo', body: 'Has a question for you' })
  assert.equal(askText({ ask: 'question' }).title, 'An agent')
})
