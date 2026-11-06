import { test } from 'node:test'
import assert from 'node:assert/strict'

import { ico, macSigning, notaryArgs, shrink } from './build-app.js'
import { releaseName } from './releases.js'

test('shrinking averages what each pixel covers, and keeps clear clear', () => {
  const src = new Uint8Array(4 * 4 * 4)
  for (let i = 0; i < 16; i++) src.set(i < 8 ? [200, 0, 0, 255] : [0, 0, 0, 0], i * 4)
  const out = shrink(src, 4, 2)
  assert.deepEqual([...out.subarray(0, 4)], [200, 0, 0, 255])
  assert.equal(out[(1 * 2 + 0) * 4 + 3], 0)
})

test('an .ico lists each image with its size and where it is', () => {
  const file = ico([
    { size: 16, png: Buffer.from('aa') },
    { size: 256, png: Buffer.from('bbb') },
  ])
  assert.equal(file.readUInt16LE(4), 2)
  assert.equal(file.readUInt8(6), 16)
  assert.equal(file.readUInt8(22), 0, '256 is written as 0')
  assert.equal(file.readUInt32LE(6 + 8), 2)
  assert.equal(file.subarray(file.readUInt32LE(22 + 12)).toString(), 'bbb')
})

test('the downloads keep one name per system, whatever the version', () => {
  assert.equal(releaseName('darwin', 'arm64'), 'Pixelings-mac-arm64.dmg')
  assert.equal(releaseName('win32', 'x64'), 'Pixelings-windows-x64-setup.exe')
  assert.equal(releaseName('linux', 'x64'), 'Pixelings-linux-x64.tar.gz')
})

test('the Mac app is signed with a Developer ID when one is given, and notarized with an Apple ID too', () => {
  assert.deepEqual(macSigning({}), {})
  const identity = 'Developer ID Application: Invisionnaire LLC (ABCDE12345)'
  assert.deepEqual(macSigning({ APPLE_SIGN_IDENTITY: identity }), { osxSign: { identity } })
  assert.deepEqual(
    macSigning({ APPLE_SIGN_IDENTITY: identity, APPLE_ID: 'me@example.com', APPLE_TEAM_ID: 'ABCDE12345', APPLE_APP_PASSWORD: 'pw' }),
    { osxSign: { identity }, osxNotarize: { appleId: 'me@example.com', appleIdPassword: 'pw', teamId: 'ABCDE12345' } },
  )
  assert.equal(macSigning({ APPLE_SIGN_IDENTITY: identity, APPLE_ID: 'me@example.com' }).osxNotarize, undefined, 'half an Apple ID')
  assert.deepEqual(
    macSigning({ APPLE_SIGN_IDENTITY: identity, APPLE_API_KEY: '/k/AuthKey_X.p8', APPLE_API_KEY_ID: 'X', APPLE_API_ISSUER: 'iss' }).osxNotarize,
    { appleApiKey: '/k/AuthKey_X.p8', appleApiKeyId: 'X', appleApiIssuer: 'iss' },
    'an App Store Connect API key',
  )
})

test('the disk image is notarized with the same key or Apple ID as the app', () => {
  const identity = 'Developer ID Application: X (T)'
  assert.equal(notaryArgs({}), null)
  assert.equal(notaryArgs({ APPLE_SIGN_IDENTITY: identity }), null)
  assert.deepEqual(notaryArgs({ APPLE_SIGN_IDENTITY: identity, APPLE_API_KEY: '/k.p8', APPLE_API_KEY_ID: 'K', APPLE_API_ISSUER: 'I' }), [
    '--key', '/k.p8', '--key-id', 'K', '--issuer', 'I',
  ])
  assert.deepEqual(notaryArgs({ APPLE_SIGN_IDENTITY: identity, APPLE_ID: 'a@b.c', APPLE_TEAM_ID: 'T', APPLE_APP_PASSWORD: 'p' }), [
    '--apple-id', 'a@b.c', '--team-id', 'T', '--password', 'p',
  ])
})
