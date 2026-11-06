// Starts the real app once, in its screenshot mode (main.js: the demo
// deck, no Stream Deck, menu bar or login item), and fails unless it
// draws the window and quits cleanly: what the unit tests can't see, such
// as main.js failing to load. CI runs it on every system (`npm run smoke`).
import { spawn } from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

import electron from 'electron'

const TIMEOUT_MS = 90_000
const shot = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'pixelings-smoke-')), 'window.png')
const here = path.dirname(fileURLToPath(import.meta.url))

const child = spawn(electron, [here, ...(process.platform === 'linux' ? ['--no-sandbox'] : [])], {
  env: { ...process.env, PIXELINGS_SNAPSHOT: shot, PIXELINGS_PORT: '47797', ELECTRON_ENABLE_LOGGING: '1' },
  stdio: 'inherit',
})
const timer = setTimeout(() => {
  console.error(`smoke: no screenshot after ${TIMEOUT_MS / 1000}s`)
  child.kill()
  process.exit(1)
}, TIMEOUT_MS)
child.on('exit', code => {
  clearTimeout(timer)
  const size = fs.existsSync(shot) ? fs.statSync(shot).size : 0
  if (code !== 0 || size < 1000) {
    console.error(`smoke: the app exited ${code}, screenshot ${size} bytes`)
    process.exit(1)
  }
  console.log(`smoke: the app started and drew its window (${size} bytes)`)
})
