# GENSEK

The Soviet Union from 1922, run by you. You are the new General Secretary. You set the budget and the laws, build the great
projects, purge or court the factions of the Politburo, trade, spy, fund revolutions and make war, from Lenin's last
years to the Union's hundredth birthday in 2022. Your leader lives a normal life and ages. Ill health, a plot, a lost
war or the collapse of the state can end their time early. When they go, the Politburo offers three successors. Each
has random strengths and weaknesses of exactly equal weight. You can play on as one of them, or start again.

History happens when it can: the Great Break, the famine, the Great Patriotic War, the bomb, Sputnik, Cuba, Prague,
Afghanistan, Chernobyl. Your choices bend it. Germany may go red, the Winter War may be avoided, Afghanistan may never
be invaded, and some disasters (the Aral Sea, the dust bowl of the Virgin Lands, a reactor accident) follow only from
what you built.

## Playing

- **Union**: the state of the country, charts and the last quarter's report.
- **Map**: 60 countries by bloc. Click one for diplomacy (overtures, trade agreements, funding communists, invasion),
  intelligence operations (networks, stealing technology, disinformation, arming insurgents, coups), and for your own
  republics, concessions or a crackdown.
- **Economy**: the budget across nine sectors, exports for hard currency, and purchases abroad.
- **Laws**: nine areas of law (economy, farms, security, labour camps, the arts, religion, nationalities, foreign and
  military doctrine). Each law has effects, and each faction has its feelings about it.
- **Projects**: GOELRO, Magnitogorsk, the bomb, the space race, pipelines, reactors, the Virgin Lands...
- **Politburo**: four factions with power and support. Your authority is their power-weighted support.
- **Intelligence**, **War**, **Chronicle**.

Space or Enter ends the quarter. The number keys pick a choice in a dossier. F1 to F9 change tabs. F11 toggles full screen.
The game saves itself after every quarter: on Windows in `Saved Games\Gensek`, on Linux in `~/.local/share/Gensek`. A
`portable.txt` beside the program keeps saves in a `saves` folder next to it.

## Building

GENSEK uses Rezidentura's drawing code (`../src/gfx.cpp`, `art.cpp`, `pixel.cpp`), its fonts (`../fonts`) and Dear ImGui
(`../third_party/imgui`). Its own code is in `src/`: `data.cpp` (traits, laws, projects, countries), `engine.cpp` (the
simulation), `events.cpp` (over 100 events), `save.cpp`, `ui.cpp` (the interface), and one `main` for each platform.

- Windows, cross-compiled from Linux with Zig (`pip install ziglang`): `./build_win.sh` builds `dist/Gensek.exe`
  and copies the fonts beside it.
- Linux (SDL2 + OpenGL 3; `apt install libsdl2-dev`): `./build_linux.sh` builds `build/linux/gensek`.
- Headless test: `./build.sh [games]` plays whole games with bots from 1922 to 2022. It checks the invariants and
  a save/load round trip, and prints a table of the Union decade by decade.
