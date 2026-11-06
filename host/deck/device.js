// Drives the Stream Deck from the hub's state: finds the deck (and again
// whenever it is unplugged, or held by the Elgato app), draws every key
// about nine times a second (only the keys that changed go over USB),
// opens a session when its key is pressed, pages with the overflow key,
// starts a new agent from the "+" key, opens the sessions waiting for you
// on a long press, and follows the brightness setting. Used by the app (main.js) and by the
// plain script (deck.js).
import { listStreamDecks, openStreamDeck } from '@elgato-stream-deck/node'

import { isAgentSlot, layout } from './layout.js'
import { renderKey } from './render.js'

const FRAME_MS = 110
const RETRY_MS = 2000
const PRESS_MS = 300
// Held this long, a press is a long press.
export const LONG_MS = 700

// What a press on `slot` does: { page } for the overflow key, or the hub's
// action to call ('open' with a sid, 'openNew', 'openWaiting'), or null.
// A long press on an agent's key opens the sessions waiting for you.
export function pressAction(slot, long) {
  if (!slot) return null
  if ('more' in slot) return long ? null : { page: slot.page + 1 }
  if (slot.plus) return long ? null : { call: 'openNew' }
  if (!isAgentSlot(slot)) return null
  return long ? { call: 'openWaiting' } : { call: 'open', sid: slot.sid }
}

async function run(deck, hub, log, stopped) {
  const keys = deck.CONTROLS.filter(c => c.type === 'button' && c.feedbackType === 'lcd')
  let page = 0
  let slots = []
  const sent = new Map()
  const pressedAt = new Map()

  await deck.setBrightness(hub.settings.brightness)
  await deck.clearPanel()
  const brightness = value => deck.setBrightness(value).catch(() => {})
  hub.on('brightness', brightness)

  // A key acts when let go, or once held LONG_MS: on the slot it showed
  // when pressed.
  const held = new Map()
  const act = (slot, long) => {
    const action = pressAction(slot, long)
    if (!action) return
    if ('page' in action) page = action.page
    else {
      log(`${action.call} ${slot.title ?? ''}`.trim())
      hub[action.call](action.sid)
    }
  }
  deck.on('down', control => {
    if (control.type !== 'button') return
    pressedAt.set(control.index, Date.now())
    const slot = slots[control.index]
    const timer = setTimeout(() => {
      held.delete(control.index)
      act(slot, true)
    }, LONG_MS)
    held.set(control.index, { slot, timer })
  })
  deck.on('up', control => {
    const press = held.get(control.index)
    if (!press) return
    clearTimeout(press.timer)
    held.delete(control.index)
    act(press.slot, false)
  })

  return new Promise(resolve => {
    let busy = false
    const stop = () => {
      clearInterval(timer)
      for (const press of held.values()) clearTimeout(press.timer)
      hub.off('brightness', brightness)
      resolve()
    }
    const timer = setInterval(async () => {
      if (busy) return
      if (stopped()) return stop()
      busy = true
      try {
        const now = Date.now()
        const laid = layout(hub.agents, keys.length, page, hub.deckExtras?.() ?? [])
        page = laid.page
        slots = laid.slots
        for (const key of keys) {
          const pressed = now - (pressedAt.get(key.index) ?? 0) < PRESS_MS
          const px = renderKey(slots[key.index] ?? null, now, { pressed, flash: hub.flash() })
          const last = sent.get(key.index)
          if (last && Buffer.compare(last, px) === 0) continue
          await deck.fillKeyBuffer(key.index, px, { format: 'rgb' })
          sent.set(key.index, px)
        }
      } catch (e) {
        log(`deck lost: ${e.message}`)
        stop()
      } finally {
        busy = false
      }
    }, FRAME_MS)

    deck.on('error', e => {
      log(`deck error: ${e.message}`)
      stop()
    })
  })
}

// Keeps a Stream Deck driven until stop(), which resolves once the deck is
// handed back showing the Elgato logo (for quitting, or another mode).
export function startDeck(hub, log = console.log, { list = listStreamDecks, open = openStreamDeck } = {}) {
  let stopped = false
  let wake = () => {}

  const loop = (async () => {
    while (!stopped) {
      let current = null
      try {
        const [found] = await list()
        if (found && !stopped) {
          current = await open(found.path)
          log(`${current.PRODUCT_NAME} connected`)
          hub.setDeck(true, current.PRODUCT_NAME)
          await run(current, hub, log, () => stopped)
          // Its last frame is drawn: nothing draws over the logo.
          if (stopped) await current.resetToLogo().catch(() => {})
        }
      } catch (e) {
        log(`waiting for a Stream Deck (${e.message})`)
      }
      if (current) {
        await current.close().catch(() => {})
        hub.setDeck(false)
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
      await loop
    },
  }
}
