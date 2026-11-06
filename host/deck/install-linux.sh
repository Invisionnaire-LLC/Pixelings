#!/bin/sh
# Installs Pixelings from its Linux download: the app in ~/.local/share/pixelings,
# a launcher in your applications menu, and the udev rule that lets it use
# the Stream Deck without root (asks for your password once, for sudo).
#
#   ./install-linux.sh              install, then start it
#   ./install-linux.sh --uninstall  remove it (the udev rule stays)
set -e

here="$(cd "$(dirname "$0")" && pwd)"
dest="${XDG_DATA_HOME:-$HOME/.local/share}/pixelings"
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
rule=/etc/udev/rules.d/70-pixelings-streamdeck.rules

pkill -x Pixelings 2>/dev/null || true

if [ "$1" = "--uninstall" ]; then
  rm -rf "$dest" "$apps/pixelings.desktop" "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/pixelings.desktop"
  echo "Pixelings removed. The Stream Deck rule stays in $rule (sudo rm it if you like)."
  exit 0
fi

rm -rf "$dest"
mkdir -p "$dest" "$apps"
cp -R "$here/Pixelings-linux-"*/. "$dest/"

cat > "$apps/pixelings.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Pixelings
Comment=Every agent you run as a little pixel character
Exec="$dest/Pixelings"
Terminal=false
Categories=Development;
DESKTOP

if [ ! -f "$rule" ] || ! cmp -s "$here/70-pixelings-streamdeck.rules" "$rule"; then
  echo "Adding the Stream Deck rule ($rule), so Pixelings can use it without root:"
  sudo cp "$here/70-pixelings-streamdeck.rules" "$rule"
  sudo udevadm control --reload-rules
  sudo udevadm trigger
  echo "Unplug the Stream Deck and plug it back in."
fi

nohup "$dest/Pixelings" >/dev/null 2>&1 &
echo "Pixelings installed in $dest, and started."
