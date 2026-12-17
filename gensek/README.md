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

The left column always shows where you stand: your leader, the vital signs, **Promises to the Party** and **What now**.
What now lists what needs you this quarter, most urgent first (a famine, a rival ready to move, a republic declaring
sovereignty, a plan waiting, a law newly possible). Click a line to go straight to the place where you deal with it.

- **Party Congresses** meet on the real calendar (the XIV in 1925, the XVII "Congress of Victors" in 1934, the XX in
  1956, the XXVII in 1986...). At each one you choose a programme: Steel and tanks, Bread and flats, The unbreakable
  Union, or Our place in the world. Each programme is a set of promises with targets, such as industry up to 30 or no
  republic beyond protests. The next Congress judges them. Kept promises bring political capital, prestige and the
  goodwill of every faction, above all the one whose programme it was. Broken ones cost you that faction and lift your
  rival.
- **Your rival**: one ambitious comrade in the Politburo wants your chair. Their standing grows when your authority is
  weak, your health fails or their faction is strong. Past 55 they criticise you in public; past 75 they may plot. Make
  them your deputy, gather a dossier and expose them, send them as ambassador to Mongolia, or have them arrested if
  fear is high enough. When you die, a strong rival is first in line to succeed you.

- **World**: a real world map (Natural Earth borders, Robinson projection). Over 100 countries in play, from the
  Baltic states to Argentina. Drag to pan, scroll to zoom. Overlays show blocs, relations, communist strength, your spy
  networks, stability and nationalism. Click a country for diplomacy (overtures, trade agreements, funding communists,
  invasion), intelligence operations (networks, stealing technology, disinformation, arming insurgents, coups), and for
  your own republics, concessions or a crackdown. Borders change with history:
  - Germany and Korea are partitioned, and Vietnam splits and is reunited.
  - India gives birth to Pakistan.
  - The empires in Africa and Asia break up, colony by colony, into revolution or independence.
- **State**: the condition of the country, charts and the last quarter's report.
- **Republics**: every Soviet republic in its own right, with a card for each and its file beside them.
  - Each republic has three needs of its own, drawn from its history. Ukraine wants bread and its language, the Baltic
    states self-rule, Uzbekistan and Turkmenistan their land and water back, Armenia security, Central Asia its faith.
    Union-wide policy moves them (food, consumer goods, the nationalities and religion laws, the Aral Sea, Chernobyl),
    and so does what you do in the republic itself.
  - Unmet needs and old wrongs (the famine, the deportations, crackdowns, a governor sent from Moscow) feed
    nationalism. Nationalism climbs through Restless, Protests, a Popular Front (Rukh, Sajudis, Birlik...) and
    Sovereignty, with less of the republic's wealth reaching Moscow at each step, until it declares independence.
  - In each republic you can meet its needs, choose a native First Secretary or send a man from Moscow, crack down,
    rehabilitate the victims of the past, or let it go. Republics also petition you directly for what they lack.
  - On the map, republics shade from red to orange as unrest grows and carry a mark when there is trouble. The
    Contentment view shows how well each one's needs are met.
- **The socialist bloc**: the satellites have needs too. Poland wants its faith and bread, Hungary and Czechoslovakia
  self-rule, East Germany goods. Their unrest runs Loyal, Restless, Protests, Reform movement (Solidarity, the
  Prague Spring, New Forum) and Revolt, and less tribute reaches Moscow at each step. Meet their needs with influence,
  loosen the reins, or crush the opposition and see the grievance it leaves.
- **Economy**: the Five-Year Plan, the budget across nine sectors (each slider shows where its sector is heading),
  exports for hard currency, and purchases abroad.
  - Under a planned economy, Gosplan asks for a plan: a priority (heavy industry, agriculture, the people's welfare,
    defence or science) and an ambition (Cautious, Balanced, or "The Plan in Four Years").
  - Fulfil 90% of its targets and you are rewarded. Fall under 60% and the plan has failed.
- **Policy**:
  - **Laws**: 62 real Soviet policies in 15 areas, from War Communism and the NEP through Article 58, the propiska,
    Lysenkoism and the Zhdanov Doctrine to Glasnost, New Thinking and a New Union Treaty. Each policy becomes available
    from its historical year, has real effects, and each faction has its feelings about it. Its tooltip gives its
    history.
  - **Campaigns**: 18 great drives of Soviet history, each run once in its era. Among them: Likbez, the Shakhty trial,
    Torgsin, the Stakhanovite movement, the deportations, the corn campaign, the Food Programme, Andropov's discipline
    raids and uskoreniye.
- **Projects**: GOELRO, Magnitogorsk, the bomb, the space race, pipelines, reactors, the Virgin Lands...
- **Politburo**: four factions with power and support, and your rival. Your authority is their power-weighted support.
- **Intelligence**, **War**, **Chronicle**.

Space or Enter ends the quarter; **+1 year** plays four quarters, stopping for any dossier. The number keys pick a choice in a dossier. F1 to F10 change tabs. F11 toggles full screen.
The game saves itself after every quarter: on Windows in `Saved Games\Gensek`, on Linux in `~/.local/share/Gensek`. A
`portable.txt` beside the program keeps saves in a `saves` folder next to it.

## Sound, music and language

Every button clicks. A decision is stamped, a new dossier arrives on the teleprinter, and an urgent one (a plot, a
secession, a revolt) rings the telephone. Spy operations tap out in Morse. The Soviet March plays on the title screen.
During play, tense music takes over in a crisis (a war, a breaking state, a rival about to strike, a republic in
revolt), with rising music while an urgent dossier is open. Moscow's street noise and rain play in the background, and
the Secretariat's typists work while you draft laws and budgets.

**Settings** (on the title screen, or Menu, Settings...) turns each of these on or off and sets their volume. It also
chooses the language: English, or Russian (Русский) for the interface: tabs, buttons, headings, the names of laws,
projects, campaigns, countries and factions. The dossiers and the chronicle stay in English. The settings are kept in
`gensek.cfg` beside the saves. The Russian labels are in `tools/ru.txt`. `tools/make_lang.py` turns them into
`src/lang.cpp`.

The pictures are in `images/` with their `CREDITS.txt`. The map's relief is baked by `tools/make_relief.py` from NASA's
Blue Marble topography (public domain). The photographs pinned to the dossiers and the projects come from the Library of
Congress. `tools/fetch_photos.py` reads the list in `tools/photos.txt`, keeps only the pictures the Library marks as
public domain or free of known restrictions, and crops and tones them like old prints.

The sounds are in `sounds/` and the music in `music/`, each with a `CREDITS.txt`. The Soviet March is by Shane Ivers
(silvermansound.com), licensed CC BY 4.0.

## Building

GENSEK is self-contained: everything it needs is in this folder. `src/` holds its own code: `data.cpp` (traits, laws,
projects, countries), `engine.cpp` (the simulation), `republics.cpp` (the republics, the satellites and their needs), `politics.cpp`
(Congresses, the rival and What now), `audio.cpp` (sound), `lang.cpp` (the Russian interface), `events.cpp` (over 100 events), `save.cpp`, `ui.cpp` (the interface),
`mapdata.cpp` (the world map, generated), and one `main` for each platform. `gfx.cpp`, `art.cpp` and `pixel.cpp` (drawing, pixel portraits
and icons) began as copies of Rezidentura's and are now GENSEK's own. `third_party/` holds Dear ImGui (docking branch),
stb_image and minimp3, and `fonts/` the fonts with their licences.

The map is made by `tools/make_map.py` from Natural Earth 1:50m borders, taken from the `world-atlas` npm package:

```
npm pack world-atlas@2 && tar xzf world-atlas-*.tgz
pip install shapely mapbox_earcut
python3 tools/make_map.py package/countries-50m.json
```

The script merges Natural Earth countries into the game's pieces (French West Africa, the Inner German border, the
17th parallel and so on). It simplifies shared borders once so they still meet, projects the map, triangulates it, and
writes `src/mapdata.cpp`.

- Windows, cross-compiled from Linux with Zig (`pip install ziglang`): `./build_win.sh` builds `dist/Gensek.exe`
  and copies the fonts, sounds, music and images beside it.
- Linux (SDL2 + OpenGL 3; `apt install libsdl2-dev`): `./build_linux.sh` builds `build/linux/gensek`.
- Headless test: `./build.sh [games]` plays whole games with bots from 1922 to 2022. It checks the invariants and
  a save/load round trip, and prints a table of the Union decade by decade.
