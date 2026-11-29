# Hosting a Rezidentura world

`rezserver` is one small program. It keeps a shared world: accounts, factions, corporations, the
channels, where everybody is on the city grid, and every player's career, which it plays on the
real clock (one real day = one game week) while the player is away. It runs on **Windows** or
**Ubuntu** (any Linux), needs no database and no other software, and keeps everything in plain
files in one folder.

Players need only the game: on the launcher, **Play online**, type the server's address, and sign
in (or **New officer** the first time).

---

## On Ubuntu (a VPS or a home server)

The quickest way, from the game's source folder:

```sh
sudo sh server/install-ubuntu.sh            # port 7468, city London
sudo sh server/install-ubuntu.sh 7468 bonn  # or another port and city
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
./build/rezserver --port 7468 --data ./data --city london --name "My world"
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

If the server runs at home, players outside your network connect to your **public** address
(search "what is my IP"), and your router must forward **TCP port 7468** to the PC running the
server ("port forwarding" in the router's settings). On a VPS there is nothing to forward.

## Settings

| Option | Default | What it does |
|---|---|---|
| `--port N` | 7468 | the TCP port players connect to |
| `--data DIR` | `./data` | where the world is kept |
| `--city NAME` | `london` | the city new officers are posted to: `london vienna delhi washington berlin bonn` |
| `--name TEXT` | Rezidentura | the world's name, shown to players |
| `--motd TEXT` | | a line of news shown on the Online screen |
| `--tick SECS` | 300 | how often the careers of absent players are brought up to time |
| `--lease SECS` | 60 | how long after a player disconnects before the server plays on for him |

## The data folder - back it up

```
data/world.tsv       the moment the world's calendar began (delete it to start a new calendar)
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

* **One calendar.** The world's calendar starts when the server is first run. Everybody who joins
  arrives in the same week of that city, however late they come.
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
