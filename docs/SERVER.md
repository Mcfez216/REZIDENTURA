# Hosting the Rezidentura world

`rezserver` is one small program. It keeps **the** world - the one every copy of the game connects
to: accounts, factions, corporations, the channels, where everybody is on the city grids, and every
player's career, which it plays on the real clock (one real day = one game week) while the player is
away. It holds every city at once, on one calendar that opens in January 1955 and ends with the Soviet
Union in December 1991 (about five real years); then the war's result goes into the hall of fame and
the world begins again in 1955. It also plays officers of its own in every city, so that a world of a
few players is never an empty one. It runs on **Windows** or **Ubuntu** (any Linux), needs no
database and no other software, and keeps everything in plain files in one folder.

## Pointing the game at your server

There is no address box in the game: the address is built in, in `src/world_config.h`.

```c
#define WORLD_HOST "play.rezidentura.online"   // the address players' games connect to
#define WORLD_PORT 80
#define WORLD_WEBSOCKET 1                      // 1: through a Cloudflare Tunnel; 0: plain TCP, port forwarded
#define WORLD_NAME "Rezidentura"
```

Change those lines, rebuild the game (`build.bat`, `build_win.sh` or CMake) and hand out the new
`Rezidentura.exe`. While testing, the environment variable `REZ_SERVER` makes one copy connect
elsewhere: `set REZ_SERVER=192.168.1.57:7468` (plain TCP, on your own network) or
`set REZ_SERVER=ws://play.example.org:80` (through a tunnel), then start the game from that window.

### Through a Cloudflare Tunnel (no port forwarding)

The game speaks to the server inside a WebSocket on port 80, which a Cloudflare Tunnel carries like
any web traffic: nothing is forwarded on your router and your own address is never seen. The server
tells for itself whether a connection is a WebSocket or plain TCP, so nothing changes on its side.

1. **On the machine running cloudflared**, give the tunnel a public hostname for the world. In the
   Cloudflare dashboard: *Zero Trust -> Networks -> Tunnels ->* your tunnel *-> Public Hostname -> Add a
   public hostname*:
   * Subdomain `play`, domain `rezidentura.online`
   * Service type **HTTP**, URL **`localhost:7468`** (if cloudflared runs on another machine than
     rezserver, that machine's address instead of `localhost`)

   Or, in a cloudflared `config.yml`:

   ```yaml
   ingress:
     - hostname: play.rezidentura.online
       service: http://localhost:7468
     - service: http_status:404
   ```
2. **Encryption.** The game connects with `wss://` on port 443 - encrypted from the player's PC to
   Cloudflare, with Cloudflare's certificate checked by Windows - and only if that cannot be had does
   it fall back to plain `ws://` on port 80. The admin pages' dashboard shows, for each player signed
   in, whether his connection is *encrypted* or *plain*. Once every player shows *encrypted* you can
   turn **SSL/TLS -> Edge Certificates -> Always Use HTTPS** on (it would stop the plain fallback, which
   by then nobody needs). Until then leave it off.
3. **Check it** with a browser: `http://play.rezidentura.online` should show the line *Rezidentura
   world server. Players connect from the game.* If it redirects to https, step 2 is not done; if it
   shows a Cloudflare error page, the tunnel cannot reach the server (is `rezserver` running, on port
   7468?).

The server can then stay closed to the internet: no port needs to be open on its firewall (the
install script opens 7468 in `ufw` for local players; `sudo ufw delete allow 7468/tcp` closes it).

Between the player and Cloudflare the connection is encrypted (`wss://`, Windows' own TLS); between
Cloudflare and your server it runs inside the tunnel.

### Plain TCP (port forwarding)

Set `WORLD_WEBSOCKET 0`, `WORLD_PORT 7468` and `WORLD_HOST` to a DNS name (in Cloudflare, an A record
with the proxy *off* - the grey cloud) or your public address, and forward TCP 7468 on the router to
the server.

Players need only the game: **Play online**, then **New officer** the first time (a name, an e-mail
address, a side and a city - the server makes the password and shows it once), and **Sign in** after.

## The server on its own (no game on the server)

The server downloads contain only the server: no game, fonts, music or handbook.

* **Linux** - `Rezidentura-Server-<version>-linux-x64.tar.gz`: `rezserver` as one static program
  (runs on any x86-64 Linux, Ubuntu 18.04 or later, Debian, and so on: nothing to compile, no
  libraries), with `install.sh`, `uninstall.sh`, the systemd unit and `README-SERVER.txt`.

  ```sh
  tar -xzf Rezidentura-Server-*-linux-x64.tar.gz && cd rezidentura-server
  sudo sh install.sh            # or: sudo sh install.sh 8000
  ```

  Run `install.sh` from a newer package to update: the world is kept (and backed up first to
  `/opt/rezidentura/backup-before-update-<date>.tar.gz`), and so are your service settings unless
  you give a port. `sudo sh uninstall.sh` removes the server and keeps the world;
  `--delete-world` removes both.
* **Windows** - `Rezidentura-Server-<version>-windows.zip`: `rezserver.exe` and `start-server.bat`.

Both are made by `tools/make_server_package.sh` (after `build_win.sh`), into `dist/`. Update the
server before handing out a new version of the game.

The rest of this section installs from the game's source folder instead, compiling the server there.

## On Ubuntu (a VPS or a home server)

The quickest way, from the game's source folder:

```sh
sudo sh server/install-ubuntu.sh            # port 7468
sudo sh server/install-ubuntu.sh 7500       # or another port (change WORLD_PORT in the game to match)
```

That installs `g++` if needed, builds the server, creates a `rezidentura` system user, puts the
program in `/opt/rezidentura`, the world in `/opt/rezidentura/data`, starts it as a service that
comes back after a reboot, and opens the port in `ufw` if the firewall is on.

```sh
systemctl status rezserver        # is it running?
journalctl -u rezserver -f        # what it is doing (logins, careers played on while away)
sudo systemctl restart rezserver  # after changing its settings in /etc/systemd/system/rezserver.service
```

By hand instead:

```sh
sudo apt install g++
sh build_server.sh                       # -> build/rezserver
./build/rezserver --port 7468 --data ./data
```

**Cloud firewalls:** on AWS, Azure, Google Cloud, Oracle, DigitalOcean and the like, also allow
inbound **TCP 7468** in the provider's security group / firewall settings.

## On Windows

`server\rezserver.exe` is ready built in the game's folder, beside `server\start-server.bat`
(`build_win.sh` / `build.bat` / CMake rebuild it). Copy the `server` folder anywhere, and
double-click `start-server.bat`. Keep the window open while
people play; it prints who signs in. The world is kept in the `data` folder beside it.

* The first time, Windows Firewall asks whether to allow `rezserver.exe` on networks - allow it.
* To run it without a window, as a service that survives reboots, use the free tool **NSSM**
  (`nssm install Rezidentura C:\path\rezserver.exe --port 7468 --data C:\path\data`), or
  Task Scheduler with "Run whether user is logged on or not" and "At startup".

## Letting friends in from outside your home

With the Cloudflare Tunnel (above) there is nothing to do: players reach the server through
Cloudflare wherever they are. Without it, players outside your network connect to your **public**
address and your router must forward **TCP port 7468** to the PC running the server.

## Settings

| Option | Default | What it does |
|---|---|---|
| `--port N` | 7468 | the TCP port players connect to |
| `--data DIR` | `./data` | where the world is kept |
| `--bots N` | 2 | officers the server plays itself, per side (KGB, GRU) in every city, plus one security-service desk per city; 0 for none |
| `--motd TEXT` | | a line of news shown on the Online screen |
| `--name TEXT` | from `world_config.h` | the world's name, if you want another without rebuilding |
| `--tick SECS` | 300 | how often the careers of absent players are brought up to time |
| `--lease SECS` | 60 | how long after a player disconnects before the server plays on for him |
| `--export-mailing FILE` | | append the mailing list to FILE, empty the server's copy, and stop |
| `--set-admin-password [PW]` | | set the admin pages' password (made and printed if not given), and stop |
| `--admin-remote` | off | let the admin pages answer through the Cloudflare Tunnel as well |

(`--city` from earlier versions is accepted and ignored: every city is open.)

## The admin pages

The server has its own admin site: players, bans, mutes, the mailing list, the chat, the log.

1. **Set the admin password**, on the server:

   ```sh
   sudo /opt/rezidentura/rezserver --set-admin-password --data /opt/rezidentura/data
   ```

   It makes a password and prints it (or give your own: `--set-admin-password MyLongPassword`). No
   restart is needed. Run it again whenever you want to change it.
2. **Open the pages** in a browser on your own network: `http://<the VM's address>:7468/admin`
   (the address `hostname -I` shows on the VM, e.g. `http://192.168.1.57:7468/admin`).

They are refused to anybody who comes through Cloudflare, so the public address
(`play.rezidentura.online`) never shows them. If you need them from outside your home, start the
server with `--admin-remote` (add it to the `ExecStart` line in `/etc/systemd/system/rezserver.service`,
then `sudo systemctl daemon-reload && sudo systemctl restart rezserver`) - the password still guards
them, but think twice. Five wrong passwords from one address shut it out for ten minutes.

| Page | What you can do |
|---|---|
| Dashboard | how many players, who is signed in now, the war's date; **announce** something on the world channel; set the **line of news** shown on every Online screen |
| Players | every account: side, city, post, corporation, career, last seen, last address; search by name, address or corporation; tick to include the officers played by the server |
| A player | **ban** (with a reason he is told; optionally bar his address too), **mute** on the channels for an hour, a day, a week or until further notice, **sign him out**, give him a **post**, make a **new password** (shown to you once, to pass on), **delete** the account; what he has said lately |
| Mailing list | every address and when it signed up; **download as CSV** (for Mailchimp, Buttondown, a spreadsheet or the BCC line); remove one; empty the list |
| Chat | the world, faction and corporation channels; **take a message down** (and restore it). Private cables between players are not shown |
| Bans | bar an address by hand, lift a bar; the banned and the muted |
| Reports | messages players have reported (right-click a line on the Online screen): take it down, mute the writer for a day, or dismiss |
| Email | the account the server sends mail from (Gmail with an app password, Outlook, any SMTP); a test message; the **weekly digest** (preview, send now, or every seven days by itself; each copy has its own unsubscribe link); forgotten passwords by e-mail |
| Statistics | players a day, new players, the most signed in at once, lines said; how many come back after their first week; sides and cities |
| Backups | the daily copies of the data folder (the newest 14 are kept, in `data/backups`); back up now; how to restore one |
| Log | the server's last 400 lines |
| Hall of fame | every war fought in this world |

**Mail** goes out through `curl` (installed on Ubuntu; part of Windows 10 and later). The account is
kept in `data/smtp.conf` (readable only by the server's user): make an *app password* for it rather
than using your main password.

A banned officer cannot sign in, and his career stops while he is banned. A barred address can
neither sign in nor join. Bans, barred addresses, taken-down messages and the line of news are kept
in `data/accounts.tsv`, `data/bans.tsv`, `data/deleted.tsv` and `data/motd.txt`.

## Passwords, e-mail addresses and what a break-in would cost

* **The server makes every password** (15 letters and digits) and shows it to the player once; the
  game can remember it. Nobody can reuse a password from elsewhere, so a stolen accounts file gives
  away nothing a player uses anywhere else.
* **Passwords are stored as iterated salted hashes** (SHA-256, 20,000 rounds), never in clear.
* **E-mail addresses are not kept with the accounts.** They go to `data/mailing.tsv` - the address and
  the time, no name - and only if the player ticks the mailing-list box. To keep even that off the
  server, move it off now and then:

  ```sh
  sudo /opt/rezidentura/rezserver --export-mailing ~/mailing.txt --data /opt/rezidentura/data
  ```

  That appends the addresses (each once) to `~/mailing.txt` and empties the server's copy. Keep that
  file somewhere other than the server. If the server were broken into after an export, there would
  be no addresses on it to take.
* **The connection itself is not encrypted.** The password the server makes is used nowhere else, so
  the worst a listener could do is sign in as that officer.

## The data folder - back it up

```
data/world.tsv       the moment this war began, and which war it is (delete it to start a new war now)
data/halloffame.tsv  every war fought in this world: dates, who won, the scores, who is remembered
data/eras/era-N/     the files of a war that is over: careers, desks, events, the gazette
data/mailing.tsv     the mailing list: addresses and times only (see above)
data/accounts.tsv    accounts: name, faction, post, corporation, password hash, where they are
data/corps.tsv       corporations
data/messages.tsv    every channel message, appended
data/events.tsv      what players have done to each other, waiting for careers to take it in
data/targets.tsv     the world's targets, and approaches waiting for an answer
data/ci/*.tsv        each security officer's desk: teams, evidence, what he knows, reports
data/social.tsv      the gazette, the station safe, and each side's monthly plan
data/saves/*.rez     each player's career (with a .bak of the one before)
```

Stop the server (or not - it writes as it goes) and copy the folder. To move a world to another
machine, copy the folder and start the server there with `--data` pointing at it.

**Passwords** are stored as salted SHA-256 hashes, never in clear. The connection itself is not
encrypted: do not let players reuse a password that matters to them.

## How the shared world works (for the host)

* **One world, one calendar.** Every city is open. The calendar starts in January 1955 when the
  server is first run, and everybody who joins arrives on the same date, in the city he chooses,
  however late he comes. His postings last a little over three years and lead to other cities.
* **The end of the war.** On 25 December 1991 the side with most to show for the war wins: the KGB
  and the GRU by the material their officers produced, the security service by its expulsions,
  arrests and turned officers. The result goes into `halloffame.tsv` and the Honour board, the war's
  files go to `data/eras/`, everybody signed in is told, and the world begins again in January 1955.
  Accounts, factions, posts and corporations carry over; careers begin anew.
* **Officers played by the server** (`--bots`). In every city, officers of the KGB and the GRU with
  real careers, played on the clock exactly as an absent player's is, and a security officer whose
  desk puts teams on the Soviet officers of the city (players among them), stakes out what it learns,
  expels the careless and now and then makes an approach. They walk about the grid by day, compete
  for the world's targets, cover colleagues who ask, talk on the channels and answer a private cable
  after a fashion. The Online screen marks them with a small brass square.
* **Careers live on the server.** While a player is signed in, his game plays his career and sends
  it up as it goes (every minute and a half, and every game day). When he signs out, the server
  waits `--lease` seconds and then plays it on the real clock - his deputy keeps the routine and
  any decision is taken as his standing orders say - exactly as the game itself would when he
  came back. When he signs in again he takes up the server's copy.
* **One session per account.** Signing in from a second place takes over from the first.
* **Factions.** New officers choose the KGB rezidentura, the GRU or the security service. The first
  officer of each is its head and appoints the others to posts (Rezident, head of line, ...). The
  friends (Eastern allies) are not open yet.
* **The security service** plays a desk, not a career: three surveillance teams to put on KGB and
  GRU players, reports and evidence from what those players actually do, stake-outs,
  investigations, expulsions and recruitment approaches.
* **Players act on each other through the server.** What one player does to another (a team on
  him, a site staked out, an approach, an expulsion) is queued as an event for that player's
  career: his game applies it when he is signed in, or the server does when it plays his career
  for him. What a team saw of a player is read back from his career whenever the server sees a
  fresh copy of it.
* **Double agents.** An officer who accepts an approach stays in his faction; what he knows reaches
  his handler, and money reaches him. A colleague can report him to Directorate K: right, and he is
  arrested; wrong, and the accuser pays.
* **The social side works with few players.** Favours between colleagues are answered by each
  player's standing setting, signed in or not (cover on a chosen day and block; a contact or agent
  handed over). When an officer's tour ends, his agents go into the station safe and pass to the
  next officer of his side posted to the city. The gazette, the honour board and each side's
  monthly plan (30 points of material per officer) are kept by the server.
* **The world's targets.** Every few real days the server names a man worth knowing; he appears in
  every officer's contacts, and the first to recruit him has him.
* **Corporations** are player organisations: one is founded by a player, who invites others.
* **Who sees whom.** Officers in the same city see their own side on the city grid always, and
  anybody else only when on the same square or the next one.

## Testing a server

`servertest` (built by `build_test.sh`) starts a server on a spare port with an empty world,
connects two players to it and checks accounts, saves, the calendar, presence, the channels,
corporations, factions and the play of an absent player's career:

```sh
sh build_server.sh && sh build_test.sh && ./build/servertest build/rezserver
```
