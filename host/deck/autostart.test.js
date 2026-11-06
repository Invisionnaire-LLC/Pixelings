import { test } from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

import { autostartEntry, autostartFile, setAutostart } from './autostart.js'

test('the autostart entry goes in the XDG autostart folder', () => {
  assert.equal(autostartFile({}, '/home/me'), '/home/me/.config/autostart/pixelings.desktop')
  assert.equal(autostartFile({ XDG_CONFIG_HOME: '/cfg' }, '/home/me'), '/cfg/autostart/pixelings.desktop')
})

test('it starts the app hidden, its path quoted even with odd characters', () => {
  const entry = autostartEntry('/opt/Pixelings "new"/pixelings')
  assert.match(entry, /^\[Desktop Entry\]\n/)
  assert.match(entry, /\nExec="\/opt\/Pixelings \\"new\\"\/pixelings" --hidden\n/)
})

test('on writes the entry, off removes it', () => {
  const file = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'autostart-')), 'autostart', 'pixelings.desktop')
  setAutostart(true, '/opt/pixelings/pixelings', file)
  assert.match(fs.readFileSync(file, 'utf8'), /Exec="\/opt\/pixelings\/pixelings" --hidden/)
  setAutostart(false, '/opt/pixelings/pixelings', file)
  assert.equal(fs.existsSync(file), false)
  setAutostart(false, '/opt/pixelings/pixelings', file)
})
