#!/bin/sh
# Builds rezserver and installs it as a service on Ubuntu (20.04 or later). Run from the game's source folder:
#   sudo sh server/install-ubuntu.sh [port]
# Run it again after a git pull to update: the world in /opt/rezidentura/data is kept.
set -e
PORT="${1:-7468}"
cd "$(dirname "$0")/.."
command -v g++ >/dev/null 2>&1 || { apt-get update && apt-get install -y g++; }
sh build_server.sh
id rezidentura >/dev/null 2>&1 || useradd --system --home /opt/rezidentura --shell /usr/sbin/nologin rezidentura
mkdir -p /opt/rezidentura/data
install -m 755 build/rezserver /opt/rezidentura/rezserver
chown -R rezidentura:rezidentura /opt/rezidentura
sed -e "s/--port 7468/--port $PORT/" server/rezserver.service > /etc/systemd/system/rezserver.service
systemctl daemon-reload
systemctl enable rezserver
systemctl restart rezserver
if command -v ufw >/dev/null 2>&1 && ufw status | grep -q active; then ufw allow "$PORT"/tcp; fi
echo
echo "rezserver is running on port $PORT."
echo "  admin:   sudo /opt/rezidentura/rezserver --set-admin-password --data /opt/rezidentura/data"
echo "           then open http://$(hostname -I | awk '{print $1}'):$PORT/admin in a browser on your network"
echo "  status:  systemctl status rezserver"
echo "  log:     journalctl -u rezserver -f"
echo "  data:    /opt/rezidentura/data   (back this folder up)"
