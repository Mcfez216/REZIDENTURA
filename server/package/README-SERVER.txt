REZIDENTURA WORLD SERVER
========================

This package is the world server only: one small program (rezserver) and the scripts to run it.
The game itself, its fonts, music and handbook are not in it, and are not needed on the server.

rezserver keeps the one shared world that every copy of the game connects to: accounts, careers
(played on the real clock while their players are away), the channels, the officers the server
plays itself, and the admin pages. It needs no database and no other software; everything is kept
in plain files in one data folder.

The server and the game must be the same version (see the file VERSION). Update the server first,
then hand out the new game: an older server refuses careers saved by a newer game.


LINUX (UBUNTU, DEBIAN, OR ANY LINUX WITH SYSTEMD)
-------------------------------------------------
  tar -xzf Rezidentura-Server-*-linux-x64.tar.gz
  cd rezidentura-server
  sudo sh install.sh            (or: sudo sh install.sh 8000   for another port; 7468 if none)

That installs rezserver to /opt/rezidentura, keeps the world in /opt/rezidentura/data, runs it as
the system user "rezidentura", starts it now and at every boot, and opens the port in ufw if ufw is
on. rezserver is a single self-contained program: nothing is compiled and no libraries are needed.
curl is installed if it is missing (the server sends e-mail through it).

  Set the admin password:  sudo /opt/rezidentura/rezserver --set-admin-password --data /opt/rezidentura/data
  Admin pages:             http://<the server's address>:7468/admin   (from your own network)
  Status:                  systemctl status rezserver
  Log:                     journalctl -u rezserver -f
  Back up:                 the folder /opt/rezidentura/data

TO UPDATE: unpack the newer package and run  sudo sh install.sh  from it again. The world is kept,
and a copy of it is saved first to /opt/rezidentura/backup-before-update-<date>.tar.gz. Your service
settings (port and options) are kept too, unless you give a port, which writes them afresh.

TO REMOVE:  sudo sh uninstall.sh                  (the world is kept)
            sudo sh uninstall.sh --delete-world   (everything goes)


WINDOWS
-------
Unzip Rezidentura-Server-*-windows.zip into a folder of its own and double-click start-server.bat.
Keep that window open while people play; the world is kept in the "data" folder beside it.
Windows Firewall will ask whether to allow rezserver: allow it on private networks (and public ones
too if players connect from outside). To start it with Windows, put a shortcut to start-server.bat in
the Startup folder (Win+R, type  shell:startup , Enter).

  Set the admin password:  open a command prompt in the folder and run
                           rezserver.exe --set-admin-password --data data
  Admin pages:             http://localhost:7468/admin

TO UPDATE: close the window, replace rezserver.exe with the newer one, start it again.


OPTIONS
-------
  --port N              the port players connect to (7468)
  --data DIR            where the world is kept
  --bots N              officers the server plays itself, per side and city (2; 0 for none)
  --name TEXT           the world's name, if not the one built into the game
  --motd TEXT           a line of news shown at login
  --admin-remote        let the admin pages answer through the Cloudflare Tunnel as well
                        (off: only from your own network)
  --export-mailing FILE append the mailing list to FILE, empty the server's copy, and stop
  --help                all of them

On Linux the options are in /etc/systemd/system/rezserver.service (the ExecStart line); after
changing them:  sudo systemctl daemon-reload && sudo systemctl restart rezserver
On Windows they are in start-server.bat.


CONNECTING THE GAME TO YOUR SERVER
----------------------------------
The game's server address is built in (src/world_config.h in the source). To point the game at
your own server, change it there and rebuild the game; while testing, the environment variable
REZ_SERVER does the same for one copy (for example  set REZ_SERVER=192.168.1.57:7468 ).
Players can reach the server through a Cloudflare Tunnel (no port forwarding: point the tunnel's
public hostname at http://localhost:7468) or by forwarding TCP port 7468 on the router.
docs/SERVER.md in the game's source has the details.
