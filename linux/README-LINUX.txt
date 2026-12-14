REZIDENTURA FOR LINUX
The same game as the Windows version, for 64-bit (x86-64) Linux. Saved games can be copied
between the two.

TO PLAY
  Unpack the folder anywhere you like, open it, and run Rezidentura (double-click it, or
  ./Rezidentura in a terminal). Keep the folder together: the program reads manual.txt,
  "Officer's Handbook.pdf" and the fonts, music and sounds folders beside it.

  To put it in your application menu, run ./add-to-menu.sh once (./add-to-menu.sh --remove
  takes it away again). Run it again if you move the folder.

WHAT IT NEEDS
  - glibc 2.31 or later: Ubuntu 20.04, Debian 11, Fedora 32, Mint 20 or anything newer.
  - SDL2 and OpenGL 3, which nearly every desktop already has. If the game does not start,
    and ./Rezidentura in a terminal says libSDL2-2.0.so.0 cannot be found, install SDL2:
        Ubuntu, Debian, Mint ... sudo apt install libsdl2-2.0-0
        Fedora ................. sudo dnf install SDL2
        Arch ................... sudo pacman -S sdl2
  - For the secure (wss://) connection to the online world: OpenSSL 3 or 1.1, again on every
    desktop already. Without it the game offers the unencrypted connection instead.
  - Sound goes through SDL (PulseAudio, PipeWire or ALSA). With no sound device the game is
    simply silent.

SAVED GAMES
  While portable.txt is in this folder, saved games go into the "saves" folder here. Delete
  portable.txt to keep them in ~/.local/share/Rezidentura instead (or $XDG_DATA_HOME/Rezidentura).
  To move a career from Windows, copy the .rez files from your Saved Games\Rezidentura folder.

WINDOWS AND WAYLAND
  The game opens as a small launcher and becomes a full-screen desk when a career begins.
  "Screens in windows of their own" (Settings) works under X11. Under Wayland, where a program
  may not place its own windows, those screens stay on the desk. To use them under a Wayland
  desktop anyway, start the game with SDL_VIDEODRIVER=x11 ./Rezidentura.

  Everything else, the career, the desk and the online world, is described in README.txt
  and in the Officer's Handbook (F1 in the game).
