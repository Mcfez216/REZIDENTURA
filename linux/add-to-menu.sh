#!/bin/sh
# Puts Rezidentura in your desktop's application menu (for your account only), pointing at this folder.
# Run it again if you move the folder; "./add-to-menu.sh --remove" takes the entry away.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
icons="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/256x256/apps"
if [ "$1" = "--remove" ]; then
  rm -f "$apps/rezidentura.desktop" "$icons/rezidentura.png"
  echo "Rezidentura is no longer in the menu."
  exit 0
fi
mkdir -p "$apps" "$icons"
cp "$here/rezidentura.png" "$icons/rezidentura.png"
cat > "$apps/rezidentura.desktop" <<END
[Desktop Entry]
Type=Application
Name=Rezidentura
Comment=A KGB case officer's career, 1968-1991
Exec="$here/Rezidentura"
Path=$here
Icon=rezidentura
Terminal=false
Categories=Game;StrategyGame;
END
chmod +x "$apps/rezidentura.desktop"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$apps" >/dev/null 2>&1 || true
echo "Rezidentura is now in your application menu (under Games)."
