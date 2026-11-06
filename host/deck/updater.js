// Installs a newer Pixelings in one click, from the download checkForUpdate
// (updates.js) found: downloaded, checked against the release's sha256,
// then put in place of this one. No Squirrel (it rejects the ad-hoc Mac app
// and would replace the Inno installer), so each system its own way:
//
//   macOS    the .dmg's Pixelings.app, checked with codesign (and the same
//            Team ID as this one, when this one has a team), copied over
//            this app: copied beside it first, then swapped in with renames,
//            so a failure leaves the old app as it was. Then it relaunches.
//   Windows  the Setup .exe, run silently; this app quits so its files can
//            be replaced, and the installer starts the new one
//            (pixelings.iss).
//   Linux    the .tar.gz's app folder, swapped in for this one (usually
//            ~/.local/share/pixelings) the same safe way. Then it relaunches.
//
// Everything that touches the system (commands, the network, temp folders)
// can be swapped out, so the tests run none of it for real.
import { execFile, spawn } from 'node:child_process'
import { createHash, randomBytes } from 'node:crypto'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

import { DOWNLOADS } from './updates.js'

// No Pixelings download comes near this; a bigger one isn't ours.
export const MAX_DOWNLOAD_BYTES = 600 * 1024 * 1024

// How long a download may take, end to end.
const DOWNLOAD_TIMEOUT_MS = 20 * 60_000

// The download takes this much of the progress; checking and swapping in,
// the rest.
const DOWNLOADED = 0.9

// Runs `cmd` with `args` and resolves to { stdout, stderr }, or rejects
// (with them on the error) when it fails. With `detached`, it is started on
// its own, outliving this app, and resolves once it has started.
export function run(cmd, args, { detached = false } = {}) {
  if (detached) {
    return new Promise((resolve, reject) => {
      const child = spawn(cmd, args, { detached: true, stdio: 'ignore', windowsHide: true })
      child.once('error', reject)
      child.once('spawn', () => {
        child.unref()
        resolve({ stdout: '', stderr: '' })
      })
    })
  }
  return new Promise((resolve, reject) => {
    execFile(cmd, args, { maxBuffer: 16 * 1024 * 1024 }, (err, stdout, stderr) => {
      if (err) reject(Object.assign(err, { stdout, stderr }))
      else resolve({ stdout: String(stdout), stderr: String(stderr) })
    })
  })
}

// What gets replaced, from the running executable: the .app bundle on a
// Mac, the app's folder elsewhere.
export function appPathFor(platform, execPath) {
  const p = platform === 'win32' ? path.win32 : path.posix
  if (platform === 'darwin') {
    for (let dir = p.dirname(execPath); dir !== p.dirname(dir); dir = p.dirname(dir)) {
      if (dir.endsWith('.app')) return dir
    }
  }
  return p.dirname(execPath)
}

// Whether `update` (from checkForUpdate) can be installed in one click; if
// not, its page is the way.
export function canInstall(update) {
  return Boolean(update?.asset?.url && update.asset.sha256)
}

// An error the app can show as it is, with what went wrong underneath.
function fail(message, cause) {
  return Object.assign(cause ? new Error(message, { cause }) : new Error(message), { shown: true })
}

// `fn`, its failure turned into `message` (and logged in full), unless it
// already says something showable.
async function step(message, log, fn) {
  try {
    return await fn()
  } catch (err) {
    if (err?.shown) throw err
    log(`Update: ${message} (${String(err?.stderr || err?.message || err).trim()})`)
    throw fail(message, err)
  }
}

// The download, streamed to `file`: its sha256 worked out on the way, the
// progress reported, and stopped if it grows past `max`.
export async function download({ url, file, size = 0, fetch: fetchFn = globalThis.fetch, max = MAX_DOWNLOAD_BYTES, onProgress = () => {} }) {
  if (!String(url).startsWith(DOWNLOADS)) throw fail('The update isn’t from Pixelings’ releases, so it wasn’t downloaded.')
  let res
  try {
    res = await fetchFn(url, { headers: { 'User-Agent': 'Pixelings' }, signal: AbortSignal.timeout(DOWNLOAD_TIMEOUT_MS) })
  } catch (err) {
    throw fail('The update couldn’t be downloaded. Check your connection and try again.', err)
  }
  if (!res.ok || !res.body) throw fail(`The update couldn’t be downloaded (GitHub said ${res.status ?? 'no'}). Try again later.`)
  const told = Number(res.headers?.get?.('content-length')) || 0
  if (told > max || size > max) throw fail('The update is far bigger than Pixelings should be, so it wasn’t downloaded.')
  const total = size || told
  const hash = createHash('sha256')
  const out = await fs.promises.open(file, 'w')
  let got = 0
  try {
    for await (const chunk of res.body) {
      got += chunk.length
      if (got > max) throw fail('The update is far bigger than Pixelings should be, so it wasn’t downloaded.')
      hash.update(chunk)
      await out.write(chunk)
      if (total) onProgress(Math.min(got / total, 1))
    }
  } catch (err) {
    if (err?.shown) throw err
    throw fail('The download stopped partway. Check your connection and try again.', err)
  } finally {
    await out.close()
  }
  return hash.digest('hex')
}

// A temp name beside `target`, so a rename to it never crosses disks.
function sibling(target, what) {
  return `${target}.${what}-${randomBytes(4).toString('hex')}`
}

// `fresh` (already beside `target`) swapped in for `target` with two
// renames; if the second fails, the old one goes back.
function swapIn(fresh, target) {
  const old = sibling(target, 'old')
  const had = fs.existsSync(target)
  if (had) fs.renameSync(target, old)
  try {
    fs.renameSync(fresh, target)
  } catch (err) {
    if (had) fs.renameSync(old, target)
    throw err
  }
  if (had) fs.rmSync(old, { recursive: true, force: true })
}

// Whether this user can write in `dir`.
function writable(dir) {
  try {
    fs.accessSync(dir, fs.constants.W_OK)
    return true
  } catch {
    return false
  }
}

// What `codesign -dv` says of `bundle`: { team, identifier } (team null
// when it is signed ad hoc), or null when it isn't signed at all.
async function signatureOf(bundle, exec) {
  try {
    const { stdout, stderr } = await exec('codesign', ['-dv', '--verbose=2', bundle])
    const text = `${stdout}\n${stderr}`
    const team = /^TeamIdentifier=(.+)$/m.exec(text)?.[1]?.trim()
    const identifier = /^Identifier=(.+)$/m.exec(text)?.[1]?.trim() ?? null
    return { team: team && team !== 'not set' ? team : null, identifier }
  } catch {
    return null
  }
}

async function installMac({ file, appPath, work, exec, log }) {
  if (!appPath.endsWith('.app')) throw fail('Pixelings isn’t running as an app, so it can’t update itself.')
  if (appPath.includes('/AppTranslocation/') || appPath.startsWith('/Volumes/')) {
    throw fail('Move Pixelings to your Applications folder first, then update it there.')
  }
  const parent = path.dirname(appPath)
  if (!writable(parent)) throw fail(`Pixelings can’t write to ${parent}. Install the update from its page instead.`)

  const mount = path.join(work, 'mount')
  fs.mkdirSync(mount)
  await step('The update’s disk image couldn’t be opened. It may be damaged; try again.', log, () =>
    exec('hdiutil', ['attach', '-nobrowse', '-readonly', '-noautoopen', '-mountpoint', mount, file]),
  )
  try {
    const fresh = path.join(mount, 'Pixelings.app')
    if (!fs.existsSync(fresh)) throw fail('The update’s disk image has no Pixelings in it.')
    await step('The new Pixelings isn’t signed properly, so it wasn’t installed.', log, () =>
      exec('codesign', ['--verify', '--deep', '--strict', fresh]),
    )
    const mine = await signatureOf(appPath, exec)
    if (mine?.team) {
      const theirs = await signatureOf(fresh, exec)
      if (theirs?.team !== mine.team) {
        log(`Update: this app is signed by ${mine.team}, the new one by ${theirs?.team ?? 'no one'}`)
        throw fail('The new Pixelings isn’t signed by the same developer as this one, so it wasn’t installed.')
      }
    }
    const staged = sibling(appPath, 'new')
    try {
      await step(`The new Pixelings couldn’t be copied into ${parent}.`, log, async () => {
        await exec('ditto', [fresh, staged])
        await exec('codesign', ['--verify', '--deep', '--strict', staged])
      })
      await step('The new Pixelings couldn’t be put in place of this one. Nothing was changed.', log, () => swapIn(staged, appPath))
    } finally {
      fs.rmSync(staged, { recursive: true, force: true })
    }
  } finally {
    try {
      await exec('hdiutil', ['detach', mount])
    } catch {
      await exec('hdiutil', ['detach', '-force', mount]).catch(err => log(`Update: the disk image stayed open (${err?.message})`))
    }
  }
  return { relaunch: true }
}

async function installWindows({ file, exec, log }) {
  // Started on its own: the installer closes this app (pixelings.iss), then
  // starts the new one when it's done. Its log goes beside it, in case.
  await step('The update’s installer couldn’t be started.', log, () =>
    exec(file, ['/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', `/LOG=${file}.log`], { detached: true }),
  )
  return { quit: true }
}

// The app folder in an unpacked Linux download: Pixelings-linux-<arch>,
// directly or one folder down, with its Pixelings executable.
function findLinuxApp(dir, depth = 2) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (!entry.isDirectory()) continue
    const sub = path.join(dir, entry.name)
    const exe = path.join(sub, 'Pixelings')
    if (entry.name.startsWith('Pixelings-linux-') && fs.statSync(exe, { throwIfNoEntry: false })?.isFile()) return sub
    if (depth > 1) {
      const found = findLinuxApp(sub, depth - 1)
      if (found) return found
    }
  }
  return null
}

async function installLinux({ file, appPath, work, exec, log }) {
  const parent = path.dirname(appPath)
  if (!writable(parent) || (fs.existsSync(appPath) && !writable(appPath))) {
    throw fail(`Pixelings can’t write to ${appPath}. Install the update from its page instead.`)
  }
  const { stdout } = await step('The update’s archive couldn’t be read. It may be damaged; try again.', log, () =>
    exec('tar', ['-tzf', file]),
  )
  const names = stdout.split('\n').filter(Boolean)
  if (!names.length || names.some(n => n.startsWith('/') || n.split('/').includes('..'))) {
    throw fail('The update’s archive has files outside its own folder, so it wasn’t installed.')
  }
  const unpacked = path.join(work, 'unpacked')
  fs.mkdirSync(unpacked)
  await step('The update’s archive couldn’t be unpacked.', log, () =>
    exec('tar', ['-xzf', file, '-C', unpacked, '--no-same-owner']),
  )
  const fresh = findLinuxApp(unpacked)
  if (!fresh) throw fail('The update’s archive has no Pixelings in it.')
  const staged = sibling(appPath, 'new')
  try {
    await step(`The new Pixelings couldn’t be copied into ${parent}.`, log, () => {
      fs.cpSync(fresh, staged, { recursive: true, verbatimSymlinks: true })
      fs.accessSync(path.join(staged, 'Pixelings'), fs.constants.X_OK)
    })
    await step('The new Pixelings couldn’t be put in place of this one. Nothing was changed.', log, () => swapIn(staged, appPath))
  } finally {
    fs.rmSync(staged, { recursive: true, force: true })
  }
  return { relaunch: true }
}

// Downloads `update` (from checkForUpdate, with its asset), checks it and
// installs it over the app at `appPath` (appPathFor). Resolves to
// { relaunch: true } (relaunch the app now) or { quit: true } (quit now; the
// installer starts the new one). Rejects with an Error whose message can be
// shown as it is; this app is left as it was.
export async function installUpdate({
  update,
  platform = process.platform,
  appPath,
  exec = run,
  fetch: fetchFn = globalThis.fetch,
  tmpDir = os.tmpdir(),
  log = () => {},
  onProgress = () => {},
}) {
  if (!canInstall(update)) throw fail('This update can’t be installed from here. Get it from its page instead.')
  if (!['darwin', 'win32', 'linux'].includes(platform)) throw fail('Pixelings can’t update itself on this system.')
  if (platform !== 'win32' && !appPath) throw fail('Pixelings couldn’t tell where it is installed, so it can’t update itself.')

  const { asset } = update
  const work = fs.mkdtempSync(path.join(tmpDir, 'pixelings-update-'))
  const file = path.join(work, path.basename(asset.name))
  // The Windows installer still runs after this, so its folder stays.
  let keep = false
  try {
    log(`Update: downloading Pixelings ${update.version} (${asset.name})`)
    onProgress(0)
    const sha256 = await download({
      url: asset.url,
      file,
      size: asset.size,
      fetch: fetchFn,
      onProgress: f => onProgress(f * DOWNLOADED),
    })
    if (sha256 !== asset.sha256.toLowerCase()) {
      log(`Update: expected sha256 ${asset.sha256}, got ${sha256}`)
      throw fail('The download didn’t match the release’s checksum, so it wasn’t installed. Try again.')
    }
    onProgress(DOWNLOADED)
    log('Update: downloaded and checked, installing')
    let result
    if (platform === 'darwin') result = await installMac({ file, appPath, work, exec, log })
    else if (platform === 'linux') result = await installLinux({ file, appPath, work, exec, log })
    else {
      result = await installWindows({ file, exec, log })
      keep = true
    }
    onProgress(1)
    log(`Update: Pixelings ${update.version} installed`)
    return result
  } finally {
    if (!keep) fs.rmSync(work, { recursive: true, force: true })
  }
}
