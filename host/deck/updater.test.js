import { test } from 'node:test'
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

import { appPathFor, canInstall, download, installUpdate } from './updater.js'

const BYTES = Buffer.from('the new pixelings, pretend')
const SHA = createHash('sha256').update(BYTES).digest('hex')
const base = 'https://github.com/Invisionnaire-LLC/Pixelings/releases/download/v0.3.0/'

const updateFor = (name, extra = {}) => ({
  version: '0.3.0',
  url: 'https://github.com/Invisionnaire-LLC/Pixelings/releases/tag/v0.3.0',
  asset: { name, url: base + name, size: BYTES.length, sha256: SHA, ...extra },
})

// GitHub, pretend: the download in a few pieces.
function fakeFetch(bytes = BYTES, { ok = true, length } = {}) {
  const calls = []
  const fetchFn = async url => {
    calls.push(url)
    return {
      ok,
      status: ok ? 200 : 404,
      headers: { get: h => (h === 'content-length' && length != null ? String(length) : null) },
      body: (async function* () {
        for (let i = 0; i < bytes.length; i += 8) yield bytes.subarray(i, i + 8)
      })(),
    }
  }
  return Object.assign(fetchFn, { calls })
}

function tempDir(name) {
  return fs.mkdtempSync(path.join(os.tmpdir(), `updater-${name}-`))
}

// A pretend app: a folder with a version file in it.
function makeApp(dir, version) {
  fs.mkdirSync(dir, { recursive: true })
  fs.writeFileSync(path.join(dir, 'version'), version)
}

// macOS, pretend: hdiutil mounts a Pixelings.app, codesign verifies (or
// not) and gives each bundle a team, ditto copies.
function fakeMac({ teams = {}, verify = () => true, attach = true, swap } = {}) {
  const calls = []
  const exec = async (cmd, args) => {
    calls.push([cmd, ...args])
    if (cmd === 'hdiutil' && args[0] === 'attach') {
      if (!attach) throw Object.assign(new Error('attach failed'), { stderr: 'hdiutil: attach failed - corrupt image' })
      if (attach !== 'empty') makeApp(path.join(args[args.indexOf('-mountpoint') + 1], 'Pixelings.app'), 'new')
    } else if (cmd === 'codesign' && args[0] === '--verify') {
      if (!verify(args.at(-1))) throw Object.assign(new Error('codesign failed'), { stderr: 'invalid signature' })
    } else if (cmd === 'codesign' && args[0] === '-dv') {
      const bundle = args.at(-1)
      const team = bundle.includes('/mount/') ? teams.fresh : teams.mine
      if (team === undefined) throw new Error('code object is not signed at all')
      return { stdout: '', stderr: `Executable=${bundle}\nIdentifier=com.invisionnaire.pixelings\nTeamIdentifier=${team}\n` }
    } else if (cmd === 'ditto') {
      fs.cpSync(args[0], args[1], { recursive: true })
      swap?.()
    }
    return { stdout: '', stderr: '' }
  }
  return Object.assign(exec, { calls })
}

function macSetup() {
  const root = tempDir('mac')
  const apps = path.join(root, 'Applications')
  const appPath = path.join(apps, 'Pixelings.app')
  makeApp(appPath, 'old')
  const tmpDir = path.join(root, 'tmp')
  fs.mkdirSync(tmpDir)
  return { root, apps, appPath, tmpDir }
}

const mac = (setup, exec, extra = {}) =>
  installUpdate({ update: updateFor('Pixelings-mac-arm64.dmg'), platform: 'darwin', appPath: setup.appPath, exec, fetch: fakeFetch(), tmpDir: setup.tmpDir, ...extra })

const version = dir => fs.readFileSync(path.join(dir, 'version'), 'utf8')

test('the app to replace is the .app bundle on a Mac and the app folder elsewhere', () => {
  assert.equal(appPathFor('darwin', '/Applications/Pixelings.app/Contents/MacOS/Pixelings'), '/Applications/Pixelings.app')
  assert.equal(appPathFor('linux', '/home/me/.local/share/pixelings/Pixelings'), '/home/me/.local/share/pixelings')
  assert.equal(appPathFor('win32', 'C:\\Programs\\Pixelings\\Pixelings.exe'), 'C:\\Programs\\Pixelings')
  assert.equal(appPathFor('darwin', '/Users/me/Desktop/Pixelings'), '/Users/me/Desktop')
})

test('only an update with a download and its sha256 can be installed in one click', () => {
  assert.equal(canInstall(updateFor('Pixelings-mac-arm64.dmg')), true)
  assert.equal(canInstall({ version: '0.3.0', url: 'https://github.com/x' }), false)
  assert.equal(canInstall(updateFor('Pixelings-mac-arm64.dmg', { sha256: '' })), false)
  assert.equal(canInstall(null), false)
})

test('a download streams to its file, with its sha256 and its progress', async () => {
  const file = path.join(tempDir('download'), 'x.dmg')
  const seen = []
  const sha = await download({ url: base + 'x.dmg', file, size: BYTES.length, fetch: fakeFetch(), onProgress: f => seen.push(f) })
  assert.equal(sha, SHA)
  assert.deepEqual(fs.readFileSync(file), BYTES)
  assert.equal(seen.at(-1), 1)
  assert.ok(seen.every((f, i) => i === 0 || f >= seen[i - 1]))
})

test('a download that is too big, missing or from elsewhere stops with a plain message', async () => {
  const file = path.join(tempDir('download'), 'x.dmg')
  await assert.rejects(download({ url: base + 'x.dmg', file, fetch: fakeFetch(), max: 10 }), /far bigger/)
  await assert.rejects(download({ url: base + 'x.dmg', file, fetch: fakeFetch(BYTES, { length: 1e12 }) }), /far bigger/)
  await assert.rejects(download({ url: base + 'x.dmg', file, fetch: fakeFetch(BYTES, { ok: false }) }), /GitHub said 404/)
  await assert.rejects(download({ url: 'https://evil.example/x.dmg', file, fetch: fakeFetch() }), /isn’t from Pixelings’ releases/)
  const offline = async () => {
    throw new Error('ENOTFOUND')
  }
  await assert.rejects(download({ url: base + 'x.dmg', file, fetch: offline }), /Check your connection/)
})

test('on a Mac the .dmg’s app replaces this one, checked, and the app relaunches', async () => {
  const setup = macSetup()
  const exec = fakeMac({ teams: { mine: 'ABCDE12345', fresh: 'ABCDE12345' } })
  const progress = []
  assert.deepEqual(await mac(setup, exec, { onProgress: f => progress.push(f) }), { relaunch: true })
  assert.equal(version(setup.appPath), 'new')
  assert.deepEqual(fs.readdirSync(setup.apps), ['Pixelings.app'])
  assert.deepEqual(fs.readdirSync(setup.tmpDir), [])
  assert.equal(progress[0], 0)
  assert.equal(progress.at(-1), 1)
  const attach = exec.calls.find(c => c[0] === 'hdiutil' && c[1] === 'attach')
  assert.deepEqual(attach.slice(1, 5), ['attach', '-nobrowse', '-readonly', '-noautoopen'])
  assert.ok(exec.calls.some(c => c.join(' ').startsWith('codesign --verify --deep --strict') && c.at(-1).includes('/mount/')))
  assert.deepEqual(exec.calls.at(-1).slice(0, 2), ['hdiutil', 'detach'])
})

test('a download that doesn’t match its sha256 is never opened', async () => {
  const setup = macSetup()
  const exec = fakeMac()
  const update = updateFor('Pixelings-mac-arm64.dmg', { sha256: 'ab'.repeat(32) })
  await assert.rejects(
    installUpdate({ update, platform: 'darwin', appPath: setup.appPath, exec, fetch: fakeFetch(), tmpDir: setup.tmpDir }),
    /didn’t match the release’s checksum/,
  )
  assert.deepEqual(exec.calls, [])
  assert.equal(version(setup.appPath), 'old')
  assert.deepEqual(fs.readdirSync(setup.tmpDir), [])
})

test('a new app signed by another team, or not signed properly, is not installed', async () => {
  const other = macSetup()
  await assert.rejects(mac(other, fakeMac({ teams: { mine: 'ABCDE12345', fresh: 'ZZZZZ99999' } })), /same developer/)
  assert.equal(version(other.appPath), 'old')
  const adhoc = macSetup()
  await assert.rejects(mac(adhoc, fakeMac({ teams: { mine: 'ABCDE12345', fresh: 'not set' } })), /same developer/)
  assert.equal(version(adhoc.appPath), 'old')
  const broken = macSetup()
  const exec = fakeMac({ verify: () => false })
  await assert.rejects(mac(broken, exec), /isn’t signed properly/)
  assert.equal(version(broken.appPath), 'old')
  assert.ok(exec.calls.some(c => c[0] === 'hdiutil' && c[1] === 'detach'), 'the disk image is still closed')
})

test('an ad-hoc signed app takes any new one that verifies', async () => {
  const setup = macSetup()
  assert.deepEqual(await mac(setup, fakeMac({ teams: { mine: 'not set', fresh: 'not set' } })), { relaunch: true })
  assert.equal(version(setup.appPath), 'new')
  const unsigned = macSetup()
  assert.deepEqual(await mac(unsigned, fakeMac()), { relaunch: true })
  assert.equal(version(unsigned.appPath), 'new')
})

test('if the new app can’t be swapped in, the old one stays where it was', async () => {
  const setup = macSetup()
  // After the copy, the second rename (the new app into place) fails.
  const exec = fakeMac({
    swap: () => {
      const realRename = fs.renameSync
      let n = 0
      fs.renameSync = (a, b) => {
        if (++n === 2) {
          fs.renameSync = realRename
          throw new Error('EXDEV')
        }
        return realRename(a, b)
      }
    },
  })
  await assert.rejects(mac(setup, exec), /Nothing was changed/)
  assert.equal(version(setup.appPath), 'old')
  assert.deepEqual(fs.readdirSync(setup.apps), ['Pixelings.app'])
})

test('a broken disk image, an empty one, or an app outside Applications: a plain message', async () => {
  await assert.rejects(mac(macSetup(), fakeMac({ attach: false })), /disk image couldn’t be opened/)
  await assert.rejects(mac(macSetup(), fakeMac({ attach: 'empty' })), /has no Pixelings in it/)
  const translocated = macSetup()
  await assert.rejects(
    mac(translocated, fakeMac(), { appPath: '/private/var/folders/x/AppTranslocation/1234/d/Pixelings.app' }),
    /Applications folder first/,
  )
  await assert.rejects(mac(macSetup(), fakeMac(), { appPath: '/Applications/Pixelings' }), /isn’t running as an app/)
})

test('on Windows the Setup .exe runs silently on its own and the app quits for it', async () => {
  const tmpDir = tempDir('win')
  const calls = []
  const exec = async (cmd, args, opts) => {
    calls.push({ cmd, args, opts })
    assert.deepEqual(fs.readFileSync(cmd), BYTES)
    return { stdout: '', stderr: '' }
  }
  const update = updateFor('Pixelings-windows-x64-setup.exe')
  assert.deepEqual(await installUpdate({ update, platform: 'win32', exec, fetch: fakeFetch(), tmpDir }), { quit: true })
  assert.equal(calls.length, 1)
  assert.equal(path.basename(calls[0].cmd), 'Pixelings-windows-x64-setup.exe')
  assert.deepEqual(calls[0].args.slice(0, 3), ['/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'])
  assert.deepEqual(calls[0].opts, { detached: true })
  assert.equal(fs.existsSync(calls[0].cmd), true, 'the installer is still there to run')
})

// Linux, pretend: tar lists and unpacks the download's folders.
function fakeTar(names = ['Pixelings-linux-x64/', 'Pixelings-linux-x64/install-linux.sh', 'Pixelings-linux-x64/Pixelings-linux-x64/Pixelings']) {
  const calls = []
  const exec = async (cmd, args) => {
    calls.push([cmd, ...args])
    if (args[0] === '-tzf') return { stdout: names.join('\n') + '\n', stderr: '' }
    if (args[0] === '-xzf') {
      const app = path.join(args[args.indexOf('-C') + 1], 'Pixelings-linux-x64', 'Pixelings-linux-x64')
      makeApp(app, 'new')
      fs.writeFileSync(path.join(app, 'Pixelings'), '#!/bin/sh\n', { mode: 0o755 })
    }
    return { stdout: '', stderr: '' }
  }
  return Object.assign(exec, { calls })
}

function linuxSetup() {
  const root = tempDir('linux')
  const appPath = path.join(root, 'share', 'pixelings')
  makeApp(appPath, 'old')
  const tmpDir = path.join(root, 'tmp')
  fs.mkdirSync(tmpDir)
  return { root, appPath, tmpDir }
}

const linux = (setup, exec) =>
  installUpdate({ update: updateFor('Pixelings-linux-x64.tar.gz'), platform: 'linux', appPath: setup.appPath, exec, fetch: fakeFetch(), tmpDir: setup.tmpDir })

test('on Linux the archive’s app folder replaces this one and the app relaunches', async () => {
  const setup = linuxSetup()
  assert.deepEqual(await linux(setup, fakeTar()), { relaunch: true })
  assert.equal(version(setup.appPath), 'new')
  assert.equal(fs.statSync(path.join(setup.appPath, 'Pixelings')).mode & 0o111, 0o111)
  assert.deepEqual(fs.readdirSync(path.dirname(setup.appPath)), ['pixelings'])
  assert.deepEqual(fs.readdirSync(setup.tmpDir), [])
})

test('an archive with files outside its folder, or without the app, is not installed', async () => {
  const escaping = linuxSetup()
  const exec = fakeTar(['Pixelings-linux-x64/', '../../.bashrc'])
  await assert.rejects(linux(escaping, exec), /outside its own folder/)
  assert.equal(exec.calls.some(c => c[1] === '-xzf'), false)
  assert.equal(version(escaping.appPath), 'old')
  await assert.rejects(linux(linuxSetup(), fakeTar(['/etc/passwd'])), /outside its own folder/)
  const empty = linuxSetup()
  await assert.rejects(linux(empty, async () => ({ stdout: 'x/\n', stderr: '' })), /no Pixelings in it/)
  assert.equal(version(empty.appPath), 'old')
})

test('an update without a sha256, or with nowhere to install, is refused up front', async () => {
  const tmpDir = tempDir('refused')
  const fetchFn = fakeFetch()
  const noSha = updateFor('Pixelings-mac-arm64.dmg', { sha256: undefined })
  await assert.rejects(installUpdate({ update: noSha, platform: 'darwin', appPath: '/Applications/Pixelings.app', fetch: fetchFn, tmpDir }), /from its page/)
  await assert.rejects(installUpdate({ update: updateFor('Pixelings-mac-arm64.dmg'), platform: 'darwin', fetch: fetchFn, tmpDir }), /where it is installed/)
  await assert.rejects(installUpdate({ update: updateFor('x'), platform: 'aix', appPath: '/x', fetch: fetchFn, tmpDir }), /on this system/)
  assert.deepEqual(fetchFn.calls, [])
})
