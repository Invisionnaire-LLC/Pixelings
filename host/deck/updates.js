// A newer Pixelings, from the project's GitHub releases: the menu bar app
// looks now and then (main.js) and offers it in its menu and Settings.
// Nothing is downloaded or installed here. With this system's download and
// its sha256 the offer can be installed in one click (updater.js); without
// them, the release's page opens.
import { releaseName, SUMS_NAME } from './releases.js'

export const RELEASES = 'https://api.github.com/repos/Invisionnaire-LLC/Pixelings/releases/latest'

// "v1.2.3" or "1.2.3" as [1, 2, 3]; null when it is not such a version
// (a pre-release's "-beta.1" and the like never count as newer).
export function parseVersion(v) {
  const m = /^v?(\d+)\.(\d+)\.(\d+)$/.exec(String(v ?? '').trim())
  return m ? m.slice(1).map(Number) : null
}

// Whether `latest` is a later version than `current`.
export function isNewer(latest, current) {
  const a = parseVersion(latest)
  const b = parseVersion(current)
  if (!a || !b) return false
  for (let i = 0; i < 3; i++) if (a[i] !== b[i]) return a[i] > b[i]
  return false
}

// Where the release's downloads must come from: this project's releases,
// nowhere else.
export const DOWNLOADS = 'https://github.com/Invisionnaire-LLC/Pixelings/releases/download/'

// A sha256 as 64 lowercase hex digits, from "sha256:<hex>" (GitHub's
// `digest`) or bare; null when it is neither.
export function parseDigest(digest) {
  const m = /^(?:sha256:)?([0-9a-fA-F]{64})$/.exec(String(digest ?? '').trim())
  return m ? m[1].toLowerCase() : null
}

// The sha256 of `name` in a SHA256SUMS file (`sha256sum`'s "<hex>  <name>",
// or "<hex> *<name>" for binary mode); null when it isn't listed.
export function sumFor(text, name) {
  for (const line of String(text ?? '').split(/\r?\n/)) {
    const m = /^([0-9a-fA-F]{64}) [ *](.+)$/.exec(line.trim())
    if (m && m[2].trim() === name) return m[1].toLowerCase()
  }
  return null
}

// SHA256SUMS is a few lines; anything much bigger isn't it.
const SUMS_MAX_BYTES = 64 * 1024

async function fetchSums(asset, fetchFn) {
  const url = String(asset?.browser_download_url ?? '')
  if (!url.startsWith(DOWNLOADS)) return ''
  const res = await fetchFn(url, { headers: { 'User-Agent': 'Pixelings' }, signal: AbortSignal.timeout(10_000) })
  if (!res.ok) return ''
  const text = await res.text()
  return text.length > SUMS_MAX_BYTES ? '' : text
}

// This system's download in `release`: { name, url, size, sha256 }, or null
// when there isn't one, it isn't from this project, or nothing says its
// sha256 (GitHub's digest first, then the release's SHA256SUMS).
export async function assetFor(release, platform, arch, fetchFn = globalThis.fetch) {
  const assets = Array.isArray(release?.assets) ? release.assets : []
  const name = releaseName(platform, arch)
  const asset = assets.find(a => a?.name === name)
  const url = String(asset?.browser_download_url ?? '')
  if (!asset || !url.startsWith(DOWNLOADS)) return null
  let sha256 = parseDigest(asset.digest)
  if (!sha256) {
    try {
      sha256 = sumFor(await fetchSums(assets.find(a => a?.name === SUMS_NAME), fetchFn), name)
    } catch {}
  }
  if (!sha256) return null
  return { name, url, size: Number(asset.size) || 0, sha256 }
}

// The latest release if it is newer than `current`: { version, url } (its
// page), with `asset` (assetFor) when it can be installed in one click on
// `platform` and `arch`; or null (none newer, or GitHub not reachable now).
export async function checkForUpdate(current, fetchFn = globalThis.fetch, { platform = process.platform, arch = process.arch } = {}) {
  try {
    const res = await fetchFn(RELEASES, {
      headers: { Accept: 'application/vnd.github+json', 'User-Agent': 'Pixelings' },
      signal: AbortSignal.timeout(10_000),
    })
    if (!res.ok) return null
    const release = await res.json()
    if (release.draft || release.prerelease || !isNewer(release.tag_name, current)) return null
    const url = String(release.html_url ?? '')
    if (!url.startsWith('https://github.com/')) return null
    const update = { version: parseVersion(release.tag_name).join('.'), url }
    const asset = await assetFor(release, platform, arch, fetchFn)
    return asset ? { ...update, asset } : update
  } catch {
    return null
  }
}
