// Starting at login on Linux, where Electron's login items do nothing: a
// desktop entry in ~/.config/autostart (the XDG way every desktop reads).
// It starts the app with --hidden, so it stays in the tray at login.
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

export const HIDDEN_ARG = '--hidden'

export function autostartFile(env = process.env, home = os.homedir()) {
  return path.join(env.XDG_CONFIG_HOME ?? path.join(home, '.config'), 'autostart', 'pixelings.desktop')
}

// The entry that starts `execPath`, quoted as desktop entries quote.
export function autostartEntry(execPath) {
  const quoted = `"${execPath.replace(/(["`$\\])/g, '\\$1')}"`
  return [
    '[Desktop Entry]',
    'Type=Application',
    'Name=Pixelings',
    'Comment=Every agent you run as a little pixel character',
    `Exec=${quoted} ${HIDDEN_ARG}`,
    'Terminal=false',
    'X-GNOME-Autostart-enabled=true',
    '',
  ].join('\n')
}

// On: the entry written (again, so a moved app still starts). Off: gone.
export function setAutostart(on, execPath, file = autostartFile()) {
  if (!on) {
    fs.rmSync(file, { force: true })
    return
  }
  fs.mkdirSync(path.dirname(file), { recursive: true })
  fs.writeFileSync(file, autostartEntry(execPath))
}
