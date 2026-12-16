// ui.h - the interface of GENSEK, drawn with Dear ImGui. The platform (main_win32.cpp, main_sdl.cpp) opens the
// window, loads the fonts and calls frame() once per frame.
#pragma once
#include <functional>
#include <string>

#define GENSEK_VERSION "0.1"

/** The player's settings, kept in gensek.cfg beside the saves. */
struct Settings {
    bool sfxOn = true; int sfxVol = 70;          // clicks, stamps, the teleprinter
    bool musicOn = true; int musicVol = 45;      // the title music, and the music that answers the game
    bool musicInGame = true;
    bool ambOn = true; int ambVol = 30;          // Moscow outside the window, the typists in the Secretariat
    int lang = 0;                                // 0 English, 1 Russian (the interface)
};
struct GenApp {
    float S = 1;                         // everything is laid out for 1600 x 1000 and scaled by S
    std::string saveDir;                 // where gensek.sav goes
    std::string soundDir, musicPath;     // sounds/ and music/title.mp3 beside the program
    Settings cfg;
    void loadSettings(); void saveSettings();
    bool wantQuit = false;
    bool fullscreen = false;             // asked for by F11; the platform follows it
    void init();
    void frame();
    void autosave();
    /** For scripted screenshots: "new" starts a game, "tab N", "quarters N" plays on choosing the first choice, "create", "title". */
    void debug(const std::string& cmd);
};
