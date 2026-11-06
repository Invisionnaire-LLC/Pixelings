// Drives the ESP32 desk board (the Waveshare ESP32-C6-Touch-AMOLED-2.16,
// firmware in ../../firmware) from the hub's state: finds the board on USB
// (and again whenever it is unplugged or reset), sends it the one agent it
// shows whenever that changes, and opens a session or shows the next agent
// when the board is tapped. The board shows one agent at a time, full
// screen: the one asking you first, else the one busy most recently. A tap
// on him opens his session; a tap around him shows the next agent, who
// stays until someone starts asking, he leaves, or PIN_MS goes by. The
// cycling is done here, not on the board: only here are all the agents.
// The line protocol is in ../../docs/board.md.
import { BODIES } from './wardrobe.js'

// Espressif's vendor id, and the ESP32-C6's own USB serial port (its
// USB-Serial/JTAG). Nothing else is ever opened: opening some serial
// devices resets them.
export const BOARD_VID = '303a'
export const BOARD_PID = '1001'

const RETRY_MS = 2000
// How often the choice is looked at again (a pin running out), and how
// long the board may go without a line: it falls back to idle after 20
// minutes of silence.
const TICK_MS = 5000
const KEEPALIVE_MS = 60_000
// How long an agent picked by tapping stays on the board.
export const PIN_MS = 5 * 60_000
// What the board's name tags can hold.
const TITLE_MAX = 32
const FOLDER_MAX = 32

// ---- Which agent the board shows ----

const BUSY = new Set(['working', 'compacting'])
const QUIET = new Set(['done', 'waiting'])

// How soon one is shown: asking you first, then busy now, then a turn
// just done, then idle.
function tier(agent) {
  if (agent.kind === 'ask') return 0
  if (BUSY.has(agent.kind)) return 1
  if (QUIET.has(agent.kind)) return 2
  return 3
}

// The agents in the order the board would pick them: those asking you,
// the one asking longest first; then the rest, the most recently busy
// first.
export function byNeed(agents) {
  return [...agents].sort((a, b) => {
    const t = tier(a) - tier(b)
    if (t) return t
    if (tier(a) === 0) return (a.since ?? 0) - (b.since ?? 0)
    return (b.since ?? 0) - (a.since ?? 0)
  })
}

// The order taps go through them: by seat (their key on the deck), which
// never changes while they live, so a tap always moves one along.
export function bySeat(agents) {
  const seat = a => (Number.isInteger(a.seat) ? a.seat : Infinity)
  return agents.map((a, i) => ({ a, i })).sort((x, y) => seat(x.a) - seat(y.a) || x.i - y.i).map(x => x.a)
}

// The agent after `sid` in seat order, round to the first; the first if
// `sid` is gone. Null with none.
export function nextAgent(agents, sid) {
  const order = bySeat(agents)
  if (!order.length) return null
  const at = order.findIndex(a => a.sid === sid)
  return order[(at + 1) % order.length]
}

// Who the board shows at `now`: { agent, pin }. `pin` ({ sid, at }) is the
// one a tap picked; it holds until he leaves, PIN_MS goes by, or someone
// starts asking after it was picked (then the pin is dropped, null).
export function choose(agents, pin, now = Date.now()) {
  if (pin) {
    const pinned = agents.find(a => a.sid === pin.sid)
    const newAsk = agents.some(a => a.kind === 'ask' && a.sid !== pin.sid && (a.since ?? 0) > pin.at)
    if (pinned && !newAsk && now - pin.at < PIN_MS) return { agent: pinned, pin }
  }
  return { agent: byNeed(agents)[0] ?? null, pin: null }
}

// ---- The line protocol (v2) ----

// Text for the board's pixel font: plain ASCII (accents dropped, anything
// else a space), no braces (a "{" inside a line makes the board start the
// line over), at most `max` characters.
export function plainText(text, max) {
  if (typeof text !== 'string') return ''
  return text
    .normalize('NFKD')
    .replace(/[̀-ͯ]/g, '')
    .replace(/[^\x20-\x7e]/g, ' ')
    .replace(/[{}]/g, '')
    .replace(/\s+/g, ' ')
    .trim()
    .slice(0, max)
    .trim()
}

// His body's colour as "rrggbb", from his look; null without one.
export function bodyHex(look) {
  const rgb = BODIES[look?.body]
  if (!rgb) return null
  return rgb.map(v => v.toString(16).padStart(2, '0')).join('')
}

// The line for the board: `agent` (null for none) among `agents`, at
// `now`. Times are sent as how long ago (sinceMs), so neither side needs
// the other's clock; sinceAt only tells one stretch from the next.
export function agentMessage(agent, agents, now = Date.now()) {
  if (!agent) return { v: 2, agents: 0 }
  const since = typeof agent.since === 'number' && agent.since > 0 ? agent.since : now
  const msg = { v: 2, sid: agent.sid, kind: agent.kind }
  if (agent.kind === 'ask' && agent.ask) msg.ask = agent.ask
  msg.sinceMs = Math.max(0, Math.round(now - since))
  msg.sinceAt = Math.round(since)
  if (typeof agent.pct === 'number') msg.pct = Math.max(0, Math.min(100, Math.round(agent.pct)))
  const title = plainText(agent.title, TITLE_MAX)
  if (title) msg.title = title
  const folder = plainText(agent.folder, FOLDER_MAX)
  if (folder) msg.folder = folder
  const body = bodyHex(agent.look)
  if (body) msg.body = body
  if (agent.look?.species) msg.species = agent.look.species
  msg.place = Math.max(0, bySeat(agents).findIndex(a => a.sid === agent.sid))
  msg.agents = agents.length
  msg.asking = agents.filter(a => a.kind === 'ask').length
  return msg
}

// One line on the wire.
export const encode = msg => `${JSON.stringify(msg)}\n`

// Whether two messages show the same: all but how long ago, which grows
// by itself.
export function sameMessage(a, b) {
  if (!a || !b) return false
  return JSON.stringify({ ...a, sinceMs: 0 }) === JSON.stringify({ ...b, sinceMs: 0 })
}

// What a line from the board means: { tap: 'open' | 'next', sid }, a tap;
// { ready: true }, it just started (and shows nothing of ours); or null,
// anything else (its log, replies to a serial monitor).
export function decodeLine(line) {
  const text = String(line).trim()
  if (text === 'scene ready') return { ready: true }
  if (!text.startsWith('{')) return null
  let msg
  try {
    msg = JSON.parse(text)
  } catch {
    return null
  }
  if (msg?.v !== 2 || (msg.tap !== 'open' && msg.tap !== 'next') || typeof msg.sid !== 'string') return null
  return { tap: msg.tap, sid: msg.sid }
}

// Bytes from the board into whole lines: { lines, rest }, `rest` the start
// of a line still coming.
export function takeLines(rest, chunk) {
  const parts = (rest + chunk.toString('latin1')).split('\n')
  return { lines: parts.slice(0, -1).map(l => l.replace(/\r$/, '')), rest: parts.at(-1).slice(-1024) }
}

// The agent a tap names: his sid as the board sent it back (cut short if
// it was long), null if he is gone.
export function tappedAgent(agents, sid) {
  if (!sid) return null
  return agents.find(a => a.sid === sid) ?? (sid.length >= 16 ? agents.find(a => a.sid.startsWith(sid)) : null) ?? null
}

// The board among the serial ports (SerialPort.list()'s), or null. On a
// Mac its call-out device (cu.), which never waits for a carrier.
export function findBoard(ports, platform = process.platform) {
  const port = ports.find(
    p => p.vendorId?.toLowerCase() === BOARD_VID && (p.productId ?? BOARD_PID).toLowerCase() === BOARD_PID,
  )
  if (!port) return null
  return platform === 'darwin' ? port.path.replace(/^\/dev\/tty\./, '/dev/cu.') : port.path
}

// ---- The port ----

// Only loaded once there is a board to look for, so a missing or broken
// serial module never stops the app.
async function listPorts() {
  const { SerialPort } = await import('serialport')
  return SerialPort.list()
}

async function openPort(path) {
  const { SerialPort } = await import('serialport')
  return new Promise((resolve, reject) => {
    // hupcl off: closing the port must not drop DTR, which can reset the board.
    const port = new SerialPort({ path, baudRate: 115200, hupcl: false, autoOpen: false })
    port.open(e => (e ? reject(e) : resolve(port)))
  })
}

async function run(port, hub, log, stopped) {
  let pin = null
  let sent = null
  let sentAt = 0
  let rest = ''
  let shown = null

  const send = force => {
    const now = Date.now()
    const agents = hub.agents ?? []
    const picked = choose(agents, pin, now)
    pin = picked.pin
    shown = picked.agent
    const msg = agentMessage(shown, agents, now)
    if (!force && sameMessage(msg, sent) && now - sentAt < KEEPALIVE_MS) return
    sent = msg
    sentAt = now
    port.write(encode(msg))
  }

  return new Promise(resolve => {
    const stop = () => {
      clearInterval(timer)
      hub.off('change', onChange)
      port.off('data', onData)
      resolve()
    }
    const onChange = () => {
      try {
        send(false)
      } catch (e) {
        log(`desk board lost: ${e.message}`)
        stop()
      }
    }
    const onData = chunk => {
      const got = takeLines(rest, chunk)
      rest = got.rest
      for (const line of got.lines) {
        const msg = decodeLine(line)
        if (!msg) continue
        if (msg.ready) {
          send(true)
          continue
        }
        const agents = hub.agents ?? []
        const agent = tappedAgent(agents, msg.sid)
        if (msg.tap === 'open') {
          if (!agent) continue
          log(`open ${agent.title ?? agent.folder ?? agent.sid} (${agent.kind}) from the desk board`)
          hub.open(agent.sid)
        } else {
          const next = nextAgent(agents, agent?.sid ?? shown?.sid)
          pin = next && { sid: next.sid, at: Date.now() }
          send(true)
        }
      }
    }
    const timer = setInterval(() => (stopped() ? stop() : onChange()), TICK_MS)
    hub.on('change', onChange)
    port.on('data', onData)
    port.on('close', stop)
    port.on('error', e => {
      log(`desk board error: ${e.message}`)
      stop()
    })
    onChange()
  })
}

// Keeps the desk board driven until stop(), which resolves once its port
// is closed (for quitting, or the board being turned off).
export function startBoard(hub, log = console.log, { list = listPorts, open = openPort } = {}) {
  let stopped = false
  let wake = () => {}
  let current = null
  let waiting = null

  const loop = (async () => {
    while (!stopped) {
      try {
        const path = findBoard(await list())
        if (path && !stopped) {
          current = await open(path)
          waiting = null
          log(`desk board connected (${path})`)
          hub.setBoard?.(true, path)
          await run(current, hub, log, () => stopped)
        } else if (waiting !== 'none') {
          waiting = 'none'
          log('waiting for the desk board')
        }
      } catch (e) {
        const why = `waiting for the desk board (${e.message})`
        if (waiting !== why) log(why)
        waiting = why
      }
      if (current) {
        const port = current
        current = null
        if (port.isOpen !== false) await new Promise(r => port.close(() => r()))
        hub.setBoard?.(false)
        if (!stopped) log('desk board gone')
      }
      if (!stopped) {
        await new Promise(r => {
          const timer = setTimeout(r, RETRY_MS)
          wake = () => {
            clearTimeout(timer)
            r()
          }
        })
      }
    }
  })()

  return {
    async stop() {
      stopped = true
      wake()
      // Closing the port ends its run at once.
      current?.close?.(() => {})
      await loop
    },
  }
}
