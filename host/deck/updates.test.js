import { test } from 'node:test'
import assert from 'node:assert/strict'

import { checkForUpdate, isNewer, parseDigest, parseVersion, sumFor } from './updates.js'

test('a version is three numbers, with or without its v', () => {
  assert.deepEqual(parseVersion('v0.2.0'), [0, 2, 0])
  assert.deepEqual(parseVersion('1.10.3'), [1, 10, 3])
  for (const bad of ['', null, 'v1.2', 'v1.2.3-beta.1', 'latest']) assert.equal(parseVersion(bad), null, String(bad))
})

test('newer goes by each number in turn, not by the text', () => {
  assert.equal(isNewer('v0.2.0', '0.1.3'), true)
  assert.equal(isNewer('v0.1.10', '0.1.9'), true)
  assert.equal(isNewer('v1.0.0', '0.9.9'), true)
  assert.equal(isNewer('v0.1.3', '0.1.3'), false)
  assert.equal(isNewer('v0.1.2', '0.1.3'), false)
  assert.equal(isNewer('nonsense', '0.1.3'), false)
})

const reply = (body, ok = true) => async () => ({ ok, json: async () => body })
const release = { tag_name: 'v0.2.0', html_url: 'https://github.com/Invisionnaire-LLC/Pixelings/releases/tag/v0.2.0' }

test('a newer release is offered with its page', async () => {
  assert.deepEqual(await checkForUpdate('0.1.3', reply(release)), { version: '0.2.0', url: release.html_url })
})

test('the same release, a draft, a pre-release, an odd page or no GitHub: nothing offered', async () => {
  assert.equal(await checkForUpdate('0.2.0', reply(release)), null)
  assert.equal(await checkForUpdate('0.1.3', reply({ ...release, draft: true })), null)
  assert.equal(await checkForUpdate('0.1.3', reply({ ...release, prerelease: true })), null)
  assert.equal(await checkForUpdate('0.1.3', reply({ ...release, html_url: 'https://evil.example/' })), null)
  assert.equal(await checkForUpdate('0.1.3', reply({}, false)), null)
  assert.equal(
    await checkForUpdate('0.1.3', async () => {
      throw new Error('offline')
    }),
    null,
  )
})

const SHA = 'ab'.repeat(32)
const download = name => `https://github.com/Invisionnaire-LLC/Pixelings/releases/download/v0.2.0/${name}`
const asset = (name, extra = {}) => ({ name, browser_download_url: download(name), size: 1234, ...extra })
const mac = { platform: 'darwin', arch: 'arm64' }

test('a release with GitHub digests offers this system’s download and its sha256', async () => {
  const body = {
    ...release,
    assets: [
      asset('Pixelings-windows-x64-setup.exe', { digest: `sha256:${'cd'.repeat(32)}` }),
      asset('Pixelings-mac-arm64.dmg', { digest: `sha256:${SHA.toUpperCase()}` }),
    ],
  }
  assert.deepEqual(await checkForUpdate('0.1.3', reply(body), mac), {
    version: '0.2.0',
    url: release.html_url,
    asset: { name: 'Pixelings-mac-arm64.dmg', url: download('Pixelings-mac-arm64.dmg'), size: 1234, sha256: SHA },
  })
  const win = await checkForUpdate('0.1.3', reply(body), { platform: 'win32', arch: 'x64' })
  assert.equal(win.asset.sha256, 'cd'.repeat(32))
})

test('without digests, the sha256 comes from the release’s SHA256SUMS', async () => {
  const body = { ...release, assets: [asset('Pixelings-linux-x64.tar.gz'), asset('SHA256SUMS')] }
  const sums = `${'ef'.repeat(32)}  Pixelings-mac-arm64.dmg\n${SHA} *Pixelings-linux-x64.tar.gz\n`
  const seen = []
  const fetchFn = async url => {
    seen.push(url)
    return url.endsWith('/SHA256SUMS') ? { ok: true, text: async () => sums } : { ok: true, json: async () => body }
  }
  const update = await checkForUpdate('0.1.3', fetchFn, { platform: 'linux', arch: 'x64' })
  assert.equal(update.asset.sha256, SHA)
  assert.equal(update.asset.name, 'Pixelings-linux-x64.tar.gz')
  assert.deepEqual(seen.slice(1), [download('SHA256SUMS')])
})

test('no sha256, no download for this system, or one from elsewhere: just the page', async () => {
  const page = { version: '0.2.0', url: release.html_url }
  const noSums = { ...release, assets: [asset('Pixelings-mac-arm64.dmg')] }
  assert.deepEqual(await checkForUpdate('0.1.3', reply(noSums), mac), page)
  const badDigest = { ...release, assets: [asset('Pixelings-mac-arm64.dmg', { digest: 'md5:abc' })] }
  assert.deepEqual(await checkForUpdate('0.1.3', reply(badDigest), mac), page)
  const otherArch = { ...release, assets: [asset('Pixelings-mac-x64.dmg', { digest: `sha256:${SHA}` })] }
  assert.deepEqual(await checkForUpdate('0.1.3', reply(otherArch), mac), page)
  const elsewhere = {
    ...release,
    assets: [{ ...asset('Pixelings-mac-arm64.dmg', { digest: `sha256:${SHA}` }), browser_download_url: 'https://evil.example/x.dmg' }],
  }
  assert.deepEqual(await checkForUpdate('0.1.3', reply(elsewhere), mac), page)
  const sumsDown = { ...release, assets: [asset('Pixelings-mac-arm64.dmg'), asset('SHA256SUMS')] }
  const failing = async url => {
    if (url.endsWith('/SHA256SUMS')) throw new Error('offline')
    return { ok: true, json: async () => sumsDown }
  }
  assert.deepEqual(await checkForUpdate('0.1.3', failing, mac), page)
})

test('a sha256 reads from a digest or a SHA256SUMS line, and nothing else', () => {
  assert.equal(parseDigest(`sha256:${SHA}`), SHA)
  assert.equal(parseDigest(SHA.toUpperCase()), SHA)
  for (const bad of [null, '', 'sha256:abc', `sha512:${SHA}`, `${SHA}00`]) assert.equal(parseDigest(bad), null, String(bad))
  const sums = `${SHA}  a.dmg\r\n${'cd'.repeat(32)} *b.exe\nnot a line\n`
  assert.equal(sumFor(sums, 'a.dmg'), SHA)
  assert.equal(sumFor(sums, 'b.exe'), 'cd'.repeat(32))
  assert.equal(sumFor(sums, 'c.tar.gz'), null)
  assert.equal(sumFor(null, 'a.dmg'), null)
})
