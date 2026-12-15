// ui.h - the interface of GENSEK, drawn with Dear ImGui. The platform (main_win32.cpp, main_sdl.cpp) opens the
// window, loads the fonts and calls frame() once per frame.
#pragma once
#include <functional>
#include <string>

#define GENSEK_VERSION "0.1"

struct GenApp {
    float S = 1;                         // everything is laid out for 1600 x 1000 and scaled by S
    std::string saveDir;                 // where gensek.sav goes
    bool wantQuit = false;
    bool fullscreen = false;             // asked for by F11; the platform follows it
    void init();
    void frame();
    void autosave();
    /** For scripted screenshots: "new" starts a game, "tab N", "quarters N" plays on choosing the first choice, "create", "title". */
    void debug(const std::string& cmd);
};
