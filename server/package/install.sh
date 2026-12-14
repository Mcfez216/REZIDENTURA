#!/bin/sh
# Installs (or updates) the Rezidentura world server from this package, on Ubuntu, Debian or any
# Linux with systemd. Nothing is compiled: rezserver is a single self-contained program.
#   sudo sh install.sh [port]          (port 7468 if you give none)
# Run it again from a newer package to update: the world in /opt/rezidentura/data is kept.
set -e
PORT="${1:-7468}"
cd "$(dirname "$0")"
[ "$(id -u)" = 0 ] || { echo "Run it as root:  sudo sh install.sh"; exit 1; }
[ -f rezserver ] || { echo "rezserver is not in this folder. Unpack the whole package and run install.sh from it."; exit 1; }
# e-mail (password resets, the weekly digest) is sent through curl
if ! command -v curl >/dev/null 2>&1; then
  if command -v apt-get >/dev/null 2>&1; then apt-get update && apt-get install -y curl
  elif command -v dnf >/dev/null 2>&1; then dnf install -y curl
  else echo "Note: curl is not installed; the server runs without it, but cannot send e-mail."; fi
fi
id rezidentura >/dev/null 2>&1 || useradd --system --home /opt/rezidentura --shell /usr/sbin/nologin rezidentura
mkdir -p /opt/rezidentura/data
if [ -d /opt/rezidentura/data ] && [ "$(ls -A /opt/rezidentura/data 2>/dev/null)" ]; then
  # a copy of the world before the new program touches it
  BK="/opt/rezidentura/backup-before-update-$(date +%Y%m%d-%H%M%S).tar.gz"
  tar -czf "$BK" -C /opt/rezidentura data && echo "The world was backed up to $BK"
fi
systemctl stop rezserver 2>/dev/null || true
install -m 755 rezserver /opt/rezidentura/rezserver
chown -R rezidentura:rezidentura /opt/rezidentura
if [ -f /etc/systemd/system/rezserver.service ] && [ -z "$1" ]; then
  echo "Keeping your existing service settings (/etc/systemd/system/rezserver.service)."
  PORT=$(sed -n 's/.*--port \([0-9]*\).*/\1/p' /etc/systemd/system/rezserver.service | head -1); PORT="${PORT:-7468}"
else
  sed -e "s/--port 7468/--port $PORT/" rezserver.service > /etc/systemd/system/rezserver.service
fi
systemctl daemon-reload
systemctl enable rezserver >/dev/null
systemctl restart rezserver
if command -v ufw >/dev/null 2>&1 && ufw status | grep -q active; then ufw allow "$PORT"/tcp >/dev/null; fi
sleep 1
if systemctl is-active --quiet rezserver; then
  echo
  echo "rezserver $(cat VERSION 2>/dev/null) is running on port $PORT."
else
  echo "rezserver did not start. See:  journalctl -u rezserver -n 50"; exit 1
fi
echo "  admin:   sudo /opt/rezidentura/rezserver --set-admin-password --data /opt/rezidentura/data"
echo "           then open http://$(hostname -I 2>/dev/null | awk '{print $1}'):$PORT/admin in a browser on your network"
echo "  status:  systemctl status rezserver"
echo "  log:     journalctl -u rezserver -f"
echo "  data:    /opt/rezidentura/data   (back this folder up)"
