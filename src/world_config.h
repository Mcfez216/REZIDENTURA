// world_config.h - THE ONE WORLD. The game connects to this server and no other, and the server calls its world
// by this name. Change the lines below, rebuild the game (build.bat / build_win.sh) and the server, and hand out
// the new Rezidentura.exe.
//
//   WORLD_HOST       the address players' games connect to: a domain name or an IP address.
//   WORLD_PORT       the port they connect to.
//   WORLD_WEBSOCKET  1: through a web proxy - a Cloudflare Tunnel - as a WebSocket on port 80. The tunnel's public
//                    hostname (WORLD_HOST) points at the server, http://localhost:7468; no port is forwarded, and
//                    the server's own address is never seen. 0: plain TCP straight to the server (WORLD_PORT is then
//                    the port rezserver listens on, normally 7468, forwarded on the router).
//   WORLD_NAME       the world's name, shown on the launcher and on every Online screen.
//
// For testing only, the environment variable REZ_SERVER makes a game connect somewhere else:
//   REZ_SERVER=192.168.1.57:7468            plain TCP
//   REZ_SERVER=ws://play.example.org:80     a WebSocket, through a web proxy
//   REZ_SERVER=wss://play.example.org:443   the same, encrypted
#pragma once

#define WORLD_HOST "play.rezidentura.online"
#define WORLD_PORT 80
#define WORLD_WEBSOCKET 1
#define WORLD_TLS 1           // 1: wss:// on port 443 (encrypted to Cloudflare), falling back to ws:// on port 80 if it cannot be made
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
