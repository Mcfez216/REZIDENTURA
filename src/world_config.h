// world_config.h - THE ONE WORLD. The game connects to this server and no other, and the server calls its world
// by this name. Change the lines below, rebuild the game (build.bat / build_win.sh) and the server, and hand out
// the new Rezidentura.exe.
//
//   WORLD_HOST   the address players' games connect to: a domain name ("rez.example.org") or an IP address.
//                For a server at home, use your public address or a dynamic-DNS name, and forward the port.
//   WORLD_PORT   the TCP port the server listens on (rezserver --port must match; 7468 is the default).
//   WORLD_NAME   the world's name, shown on the launcher and on every Online screen.
//
// For testing only, the environment variable REZ_SERVER=host:port makes a game connect somewhere else.
#pragma once

#define WORLD_HOST "127.0.0.1"
#define WORLD_PORT 7468
#define WORLD_NAME "Rezidentura"

// The world's calendar: it opens on Monday 3 January 1955 and runs, one real day to one game week, to the end of the
// Soviet Union on 25 December 1991 (about five real years). Then the war is over, the result is entered in the hall
// of fame, and the world begins again in 1955.
#define WORLD_FROM_Y 1955
#define WORLD_FROM_M 1
#define WORLD_FROM_D 3
#define WORLD_TO_Y 1991
#define WORLD_TO_M 12
#define WORLD_TO_D 25
