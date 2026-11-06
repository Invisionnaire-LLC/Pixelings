import { test } from 'node:test'
import assert from 'node:assert/strict'
import { EventEmitter } from 'node:events'

import {
  agentMessage,
  bodyHex,
  byNeed,
  choose,
  decodeLine,
  encode,
  findBoard,
  nextAgent,
  PIN_MS,
  plainText,
  sameMessage,
  startBoard,
  takeLines,
  tappedAgent,
} from './board.js'

const NOW = 1_800_000_000_000
const agent = (sid, kind, since, more = {}) => ({ sid, kind, since, ...more })

test('the one asking is shown first, the one asking longest before the others', () => {
  const agents = [
    agent('a', 'working', NOW - 1000),
    agent('b', 'ask', NOW - 5000, { ask: 'question' }),
    agent('c', 'ask', NOW - 9000, { ask: 'permission' }),
  ]
  assert.equal(choose(agents, null, NOW).agent.sid, 'c')
  assert.deepEqual(byNeed(agents).map(a => a.sid), ['c', 'b', 'a'])
})

test('with nobody asking, the one busy most recently is shown', () => {
  const agents = [
    agent('idle', 'idle', NOW - 100),
    agent('old', 'working', NOW - 60_000),
    agent('new', 'compacting', NOW - 2000),
    agent('done', 'done', NOW - 50),
  ]
  assert.equal(choose(agents, null, NOW).agent.sid, 'new')
  assert.deepEqual(byNeed(agents).map(a => a.sid), ['new', 'old', 'done', 'idle'])
})

test('a turn just done is shown before one idle a while', () => {
  const agents = [agent('idle', 'idle', NOW - 10), agent('done', 'done', NOW - 30_000)]
  assert.equal(choose(agents, null, NOW).agent.sid, 'done')
})

test('nobody at all shows nobody', () => {
  assert.deepEqual(choose([], null, NOW), { agent: null, pin: null })
  assert.equal(nextAgent([], 'a'), null)
})

test('a tap around him goes through the agents by seat and round again', () => {
  const agents = [agent('b', 'idle', 1, { seat: 1 }), agent('c', 'idle', 1, { seat: 2 }), agent('a', 'idle', 1, { seat: 0 })]
  assert.equal(nextAgent(agents, 'a').sid, 'b')
  assert.equal(nextAgent(agents, 'b').sid, 'c')
  assert.equal(nextAgent(agents, 'c').sid, 'a')
  assert.equal(nextAgent(agents, 'gone').sid, 'a')
})

test('the agent a tap picked stays until someone starts asking', () => {
  const pin = { sid: 'b', at: NOW - 1000 }
  const agents = [agent('a', 'working', NOW - 100), agent('b', 'idle', NOW - 90_000)]
  assert.deepEqual(choose(agents, pin, NOW), { agent: agents[1], pin })
  // One asking since before the tap: the tap still wins.
  const before = [...agents, agent('c', 'ask', NOW - 5000)]
  assert.equal(choose(before, pin, NOW).agent.sid, 'b')
  // A new ask: he is shown, and the pin is dropped.
  const after = [...agents, agent('c', 'ask', NOW - 10)]
  assert.deepEqual(choose(after, pin, NOW), { agent: after[2], pin: null })
})

test('the agent a tap picked goes back to the usual choice when he leaves or in time', () => {
  const agents = [agent('a', 'working', NOW - 100), agent('b', 'idle', NOW - 90_000)]
  assert.equal(choose([agents[0]], { sid: 'b', at: NOW - 1000 }, NOW).agent.sid, 'a')
  const late = choose(agents, { sid: 'b', at: NOW - PIN_MS }, NOW)
  assert.equal(late.agent.sid, 'a')
  assert.equal(late.pin, null)
})

test("an agent's line carries what the board shows of him", () => {
  const agents = [
    agent('s0', 'idle', NOW - 1, { seat: 0 }),
    agent('s1', 'ask', NOW - 1500, {
      seat: 1,
      ask: 'question',
      pct: 41.6,
      title: 'Fix the login',
      folder: 'web',
      look: { body: 1, species: 'clawd', hat: 'cap' },
    }),
    agent('s2', 'ask', NOW - 9, { seat: 2, ask: 'permission' }),
  ]
  assert.deepEqual(agentMessage(agents[1], agents, NOW), {
    v: 2,
    sid: 's1',
    kind: 'ask',
    ask: 'question',
    sinceMs: 1500,
    sinceAt: NOW - 1500,
    pct: 42,
    title: 'Fix the login',
    folder: 'web',
    body: '5f9bf5',
    species: 'clawd',
    place: 1,
    agents: 3,
    asking: 2,
  })
})

test('with nobody to show, the line says there are no agents', () => {
  assert.deepEqual(agentMessage(null, [], NOW), { v: 2, agents: 0 })
})

test('a line leaves out what an agent does not have, and is one line of JSON', () => {
  const msg = agentMessage(agent('s', 'working', undefined), [agent('s', 'working')], NOW)
  assert.deepEqual(msg, { v: 2, sid: 's', kind: 'working', sinceMs: 0, sinceAt: NOW, place: 0, agents: 1, asking: 0 })
  const line = encode(msg)
  assert.ok(line.endsWith('\n'))
  assert.equal(line.indexOf('\n'), line.length - 1)
  assert.equal(line.split('{').length, 2, 'no nested objects: the board starts a line over at a "{"')
})

test("names become the board's plain capitals-ready text, without braces", () => {
  assert.equal(plainText('Café {déjà} vu 🚀 now', 40), 'Cafe deja vu now')
  assert.equal(plainText('a'.repeat(50), 32).length, 32)
  assert.equal(plainText(undefined, 10), '')
})

test("his body's colour comes from his look", () => {
  assert.equal(bodyHex({ body: 0 }), 'd97757')
  assert.equal(bodyHex({}), null)
  assert.equal(bodyHex(undefined), null)
})

test('only the time since a stretch began changing is not a change', () => {
  const a = agentMessage(agent('s', 'working', NOW - 10), [agent('s', 'working', NOW - 10)], NOW)
  const later = agentMessage(agent('s', 'working', NOW - 10), [agent('s', 'working', NOW - 10)], NOW + 5000)
  assert.ok(sameMessage(a, later))
  assert.ok(!sameMessage(a, { ...a, pct: 50 }))
  assert.ok(!sameMessage(a, null))
})

test("the board's taps are read, and everything else it says is not", () => {
  assert.deepEqual(decodeLine('{"v":2,"tap":"open","sid":"s1"}'), { tap: 'open', sid: 's1' })
  assert.deepEqual(decodeLine('{"v":2,"tap":"next","sid":"s1"}\r'), { tap: 'next', sid: 's1' })
  assert.deepEqual(decodeLine('scene ready'), { ready: true })
  for (const line of ['fps=50 draw=1', '{"fw":"0.3.0","mode":"idle"}', '{"v":2,"tap":"dance","sid":"s"}', '{"v":2,', ''])
    assert.equal(decodeLine(line), null, line)
})

test('bytes from the board come out as whole lines', () => {
  let got = takeLines('', Buffer.from('fps=5\r\n{"v":2,"ta'))
  assert.deepEqual(got.lines, ['fps=5'])
  got = takeLines(got.rest, Buffer.from('p":"open","sid":"s"}\n'))
  assert.deepEqual(got.lines, ['{"v":2,"tap":"open","sid":"s"}'])
  assert.equal(got.rest, '')
})

test('a tap names his agent, even with his id cut short on the board', () => {
  const long = 'grokbot-28eafa4d-7e7a-430b-904f-d5b9f5822510-and-then-some-more'
  const agents = [agent('s1', 'idle'), agent(long, 'idle')]
  assert.equal(tappedAgent(agents, 's1').sid, 's1')
  assert.equal(tappedAgent(agents, long.slice(0, 63)).sid, long)
  assert.equal(tappedAgent(agents, 's'), null, 'a short id must match whole')
  assert.equal(tappedAgent(agents, ''), null)
})

test("the board is found by Espressif's id and the C6's own USB port, nothing else", () => {
  const ports = [
    { path: '/dev/tty.Bluetooth-Incoming-Port' },
    { path: '/dev/tty.usbserial-1', vendorId: '0403', productId: '6001' },
    { path: '/dev/tty.usbmodem2101', vendorId: '303A', productId: '1001' },
  ]
  assert.equal(findBoard(ports, 'darwin'), '/dev/cu.usbmodem2101')
  assert.equal(findBoard([{ path: '/dev/ttyACM0', vendorId: '303a', productId: '1001' }], 'linux'), '/dev/ttyACM0')
  assert.equal(findBoard([{ path: 'COM3', vendorId: '303a', productId: '0002' }], 'win32'), null)
  assert.equal(findBoard([], 'darwin'), null)
})

// ---- The driver, with a fake board ----

function fakePort() {
  const port = new EventEmitter()
  port.written = []
  port.isOpen = true
  port.write = line => port.written.push(JSON.parse(line))
  port.close = cb => {
    if (port.isOpen) {
      port.isOpen = false
      port.emit('close')
    }
    cb?.()
  }
  return port
}

function fakeHub(agents) {
  const hub = new EventEmitter()
  hub.agents = agents
  hub.opened = []
  hub.open = sid => hub.opened.push(sid)
  return hub
}

const settle = () => new Promise(r => setTimeout(r, 30))

test('with no board plugged in, it waits and stops cleanly', async () => {
  const logs = []
  let looked = 0
  const driver = startBoard(fakeHub([]), m => logs.push(m), {
    list: async () => (looked++, []),
    open: async () => assert.fail('nothing to open'),
  })
  await settle()
  await driver.stop()
  assert.equal(looked, 1)
  assert.deepEqual(logs, ['waiting for the desk board'])
})

test('a serial module that will not load leaves it waiting, not crashed', async () => {
  const logs = []
  const driver = startBoard(fakeHub([]), m => logs.push(m), {
    list: async () => {
      throw new Error('no bindings')
    },
  })
  await settle()
  await driver.stop()
  assert.deepEqual(logs, ['waiting for the desk board (no bindings)'])
})

test('plugged in, the board is sent its agent, again on a change, and taps open or move on', async () => {
  const port = fakePort()
  const hub = fakeHub([agent('a', 'working', Date.now() - 1000, { seat: 0 }), agent('b', 'idle', 1, { seat: 1 })])
  const driver = startBoard(hub, () => {}, {
    list: async () => [{ path: '/dev/ttyACM0', vendorId: '303a', productId: '1001' }],
    open: async () => port,
  })
  await settle()
  assert.equal(port.written.at(-1).sid, 'a')

  // Nothing changed: nothing sent.
  const before = port.written.length
  hub.emit('change')
  assert.equal(port.written.length, before)

  hub.agents = [...hub.agents, agent('c', 'ask', Date.now(), { seat: 2, ask: 'permission' })]
  hub.emit('change')
  assert.equal(port.written.at(-1).sid, 'c')

  port.emit('data', Buffer.from('{"v":2,"tap":"open","sid":"c"}\n'))
  assert.deepEqual(hub.opened, ['c'])

  port.emit('data', Buffer.from('{"v":2,"tap":"next","sid":"c"}\n'))
  assert.equal(port.written.at(-1).sid, 'a')
  port.emit('data', Buffer.from('{"v":2,"tap":"next","sid":"a"}\n'))
  assert.equal(port.written.at(-1).sid, 'b')

  // The board restarted: it hears again at once.
  const count = port.written.length
  port.emit('data', Buffer.from('scene ready\n'))
  assert.equal(port.written.length, count + 1)

  await driver.stop()
  assert.equal(port.isOpen, false)
})

test('a board unplugged is looked for again', async () => {
  const ports = [fakePort(), fakePort()]
  let opens = 0
  const logs = []
  const driver = startBoard(fakeHub([]), m => logs.push(m), {
    list: async () => [{ path: '/dev/ttyACM0', vendorId: '303a', productId: '1001' }],
    open: async () => ports[opens++],
  })
  await settle()
  ports[0].close()
  await new Promise(r => setTimeout(r, 2200))
  assert.equal(opens, 2)
  assert.deepEqual(ports[1].written.at(-1), { v: 2, agents: 0 })
  await driver.stop()
  assert.ok(logs.includes('desk board gone'))
})
