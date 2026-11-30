# Rezidentura Online — design for the shared world (phases 2 and 3)

Status: **phases 1, 2 and 3 are built, and the world is now one open world** (below). See
docs/SERVER.md for hosting. Still to come: the friends (Eastern allies) as a playable faction, and
corporations with money and premises.

**The one world.** The game connects to one server, built in (`src/world_config.h`), and that server
holds every city at once on a single calendar: it opens on 3 January 1955 and runs, one real day to a
game week, to 25 December 1991 - about five real years. A new officer chooses a side and a city; his
postings begin on the world's date, last a little over three years, and lead on to other cities. The
dated events of the Cold War (Budapest, Sputnik, the U-2, the Wall, Cuba, Prague, Afghanistan, the
KAL airliner, Chernobyl, the Wall coming down, the August coup) reach every station. When the Soviet
Union ends, the side with most to show for the war (material for the KGB and GRU; expulsions, arrests
and turned officers for the security service) wins it, the result goes into the hall of fame, and the
world begins again in 1955. The server keeps officers of its own in every city (`--bots`), with real
careers, so a world of three players is not an empty one.

## What it is

A persistent Cold War city, in the spirit of Star Wars Combine: one real day is one game week, the
world runs whether you are logged in or not, things take real time, and you play a single officer
for months. Multiplayer is optional: the single-player game stays as it is, and joining a world is
a choice on the launcher.

## The shape of a world

* **A world is every city and 1955–1991**, hosted by one server. Real time: 1 real day = 1 game
  week, so the whole war runs about five real years before the world begins again.
* **The server is the authority.** It runs the same simulation code as the game (`src/sim_*.cpp`),
  owns the clock, and resolves each game day at midnight game time. Clients send *orders* and
  *moves*; the server sends back what each player is allowed to know. A client never sees a hidden
  field (`HIDDEN` in `core.h`) that is not its own.
* **NPCs fill the gaps.** Every role a player does not take is played by the existing AI: the
  watchers, the Rezident, contacts and agents, Centre. A world works with one player or fifty.

## Factions (the SWC "factions")

| Faction | Who plays it | What they do |
|---|---|---|
| **The rezidentura** (KGB, First Chief Directorate) | officers, one **player Rezident** | recruit and run agents, service drops, report to Centre |
| **The neighbours** (GRU) | military intelligence officers | the same work, rival for the same sources and money |
| **The security service** (MI5 / BfV / FBI by city) | counter-intelligence officers and watcher-team leaders | put teams on diplomats, run investigations at offices, turn caught agents, dangle provocations |
| **The friends** (StB, Stasi …) | allied officers | traces, illegals' support, their own sources (and their own interests) |

Ranks and posts inside a faction are held by players where players want them (the Rezident, the
head of Line KR, the head of the watchers) and by NPCs where they do not. A player Rezident gives
other players their assignments, sanctions recruitments, approves the countersurveillance rota and
answers to Centre for all of them — exactly what the NPC Rezident does now.

## Corporations (the SWC "corporations")

Player-run organisations that live *inside* the city and that every faction needs:

* **Trading companies and joint ventures** (Anglo-Soviet trade, the Moscow Narodny Bank's
  customers): cover jobs, money moving where it can be explained, a reason to visit the docks.
* **Newspapers and agencies**: Service A wants them; the security service watches them; they sell
  "influence" to whoever pays.
* **Travel and shipping**: the routes exfiltrations need, and the routes the watchers check.
* **Private detectives and "consultants"**: freelance surveillance and countersurveillance, for hire.

A corporation has members, money, premises on the city grid, and contracts with factions. It can be
neutral, or quietly owned by one side.

## Double agents

A player of one faction can be **recruited by another** — through the same pitch, money, ideology,
ego and coercion as an NPC. If he accepts, he stays in his own faction (his teammates see nothing
different) and gets a second, secret channel: tasks from his real masters, a dead drop, and a
handler who is another player or an NPC. What he passes is real: his faction's sites, cases and
plans as he knows them (the "Also witting" lists already model exactly this). His own side can
catch him the ways the game already supports — marked cards, Directorate K, the Case board, an
unexplained burned site.

## The city grid, shared

Phase 1's grid becomes a shared map. Everyone has a position. On a square you can see other
players who are there *if your tradecraft beats their cover* — a diplomat is easy to see, a
watcher-team leader much harder. Meetings, brush passes and drops happen at a place and a time, and
the other side can be there. Counter-intelligence players *move their teams* on the same grid.

## Server and protocol

* One program, `rezserver`, C++17, no dependencies beyond the game's own `sim_*.cpp`. Runs on any
  small VPS or a home PC; the world is saved to disk with the existing save format.
* Clients connect over TCP (WebSocket, so a browser client is possible later) with a login.
  Messages are small JSON: `order`, `move`, `act`, `decide`, `chat`; the server pushes `report`,
  `cable`, `position`, `decision`, `tick`.
* Each officer's state is the single-player `GameState` viewpoint, cut down to what he may know;
  the shared world (sites, people, watchers, the clock) is held once.
* Anti-cheat by design: the client never receives hidden truth, so there is nothing to read out of
  memory.

## Phases

* **Phase 1 — done:** real time (1 day = 1 week), offline catch-up, decision defaults, the city grid
  with travel times and actions on the spot.
* **Phase 2 — the server:** `rezserver`, accounts, one shared city, the rezidentura as a player
  faction with an NPC adversary; positions shared on the grid; chat and cables between players;
  corporations as player organisations.
* **Phase 3 — the other side:** counter-intelligence players (teams, investigations, provocations),
  player Rezidents and heads of line, and double agents.
