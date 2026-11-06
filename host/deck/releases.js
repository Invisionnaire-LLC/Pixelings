// The names of the GitHub release's downloads, shared by the build that
// makes them (build-app.js) and the app that updates itself from them
// (updates.js, updater.js).

// The download's file name, the same for every version, so the README can
// link to the latest release's.
export function releaseName(platform, arch) {
  if (platform === 'darwin') return `Pixelings-mac-${arch}.dmg`
  if (platform === 'win32') return `Pixelings-windows-${arch}-setup.exe`
  return `Pixelings-linux-${arch}.tar.gz`
}

// The release's list of each download's sha256, as `sha256sum` writes it.
export const SUMS_NAME = 'SHA256SUMS'
