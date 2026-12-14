#!/bin/sh
# Stops and removes the Rezidentura world server. The world itself (/opt/rezidentura/data) is kept
# unless you add --delete-world.
#   sudo sh uninstall.sh [--delete-world]
set -e
[ "$(id -u)" = 0 ] || { echo "Run it as root:  sudo sh uninstall.sh"; exit 1; }
systemctl disable --now rezserver 2>/dev/null || true
rm -f /etc/systemd/system/rezserver.service /opt/rezidentura/rezserver
systemctl daemon-reload
if [ "$1" = "--delete-world" ]; then
  rm -rf /opt/rezidentura
  userdel rezidentura 2>/dev/null || true
  echo "rezserver and its world have been removed."
else
  echo "rezserver has been removed. The world is still in /opt/rezidentura/data."
fi
