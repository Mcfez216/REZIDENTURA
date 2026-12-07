// main_linux.cpp - the Linux program: opens the window with SDL2, draws with OpenGL 3, and calls App::frame() once per
// frame. The same game as main_win32.cpp; only the window system differs. Adapted from Dear ImGui's
// example_sdl2_opengl3 (docking branch: screens lifted off the desk become windows of their own).
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "ui.h"
#include "audio.h"
#include <SDL.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

// --- the few OpenGL calls made here (the rest are the backend's); fetched through SDL so nothing links against libGL
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLenum;
typedef float GLfloat;
typedef unsigned int GLbitfield;
static void (*glGenTextures_)(GLsizei, GLuint*);
static void (*glDeleteTextures_)(GLsizei, const GLuint*);
static void (*glBindTexture_)(GLenum, GLuint);
static void (*glTexParameteri_)(GLenum, GLenum, GLint);
static void (*glPixelStorei_)(GLenum, GLint);
static void (*glTexImage2D_)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
static void (*glViewport_)(GLint, GLint, GLsizei, GLsizei);
static void (*glClearColor_)(GLfloat, GLfloat, GLfloat, GLfloat);
static void (*glClear_)(GLbitfield);
template <class F> static bool gl(const char* name, F& f) { f = (F)SDL_GL_GetProcAddress(name); return f != nullptr; }

static App* g_app = nullptr;
static bool g_launcher = true;               // the window is the small launcher, not the desk
static int g_wake = 0;                       // frames still to draw before the program may idle

/** The launcher has no frame: it is dragged by its top strip, wherever nothing there is a button. */
static SDL_HitTestResult hitTest(SDL_Window*, const SDL_Point* p, void*) {
    if (g_launcher && g_app && g_app->launcherDragAt((float)p->x, (float)p->y)) return SDL_HITTEST_DRAGGABLE;
    return SDL_HITTEST_NORMAL;
}

static bool fileThere(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

static std::string programDir() {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return ".";
    std::string s(buf, (size_t)n);
    return s.substr(0, s.find_last_of('/'));
}

static SDL_Rect workArea(SDL_Window* w) {
    int d = w ? SDL_GetWindowDisplayIndex(w) : 0;
    if (d < 0) d = 0;
    SDL_Rect r{0, 0, 1600, 1000};
    if (SDL_GetDisplayUsableBounds(d, &r) != 0) SDL_GetDisplayBounds(d, &r);
    return r;
}

/** The launcher: a small frameless window in the middle of the screen. The desk: an ordinary window, maximised. */
static void setLauncher(SDL_Window* w, bool on, ImVec2 size) {
    SDL_Rect wa = workArea(w);
    if (on) {
        SDL_RestoreWindow(w);
        SDL_SetWindowMinimumSize(w, 1, 1);
        SDL_SetWindowResizable(w, SDL_FALSE);
        SDL_SetWindowBordered(w, SDL_FALSE);
        SDL_SetWindowSize(w, (int)size.x, (int)size.y);
        SDL_SetWindowPosition(w, wa.x + (wa.w - (int)size.x) / 2, wa.y + (wa.h - (int)size.y) / 2);
    } else {
        SDL_SetWindowBordered(w, SDL_TRUE);
        SDL_SetWindowResizable(w, SDL_TRUE);
        SDL_SetWindowMinimumSize(w, 1100, 650);
        SDL_SetWindowPosition(w, wa.x, wa.y);
        SDL_SetWindowSize(w, wa.w, wa.h);          // (so the desk fills the screen even where "maximise" is not honoured)
        SDL_MaximizeWindow(w);
    }
}

static std::string quoted(const std::string& s) {
    std::string q = "'";
    for (char c : s) { if (c == '\'') q += "'\\''"; else q += c; }
    return q + "'";
}

int main(int, char**) {
#ifdef SDL_HINT_IME_SHOW_UI
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");
#endif
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0 && SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "Rezidentura: the window system could not be started: %s\n", SDL_GetError());
        return 1;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;               // set below, once we know where the saved games are
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.ConfigViewportsNoTaskBarIcon = true;
    io.ConfigDockingTransparentPayload = true;

    // --- where the program lives: the manual, fonts and sounds sit beside it
    std::string dir = programDir();
    App app;
    // saved games go to ~/.local/share/Rezidentura; a file called portable.txt beside the program keeps them beside it instead
    app.saveDir = dir + "/saves";
    if (!fileThere(dir + "/portable.txt")) {
        const char* xdg = getenv("XDG_DATA_HOME");
        const char* home = getenv("HOME");
        if (xdg && *xdg) app.saveDir = std::string(xdg) + "/Rezidentura";
        else if (home && *home) app.saveDir = std::string(home) + "/.local/share/Rezidentura";
    }
    app.loadSettings();
    app.iniPath = app.saveDir + "/windows.ini";
    std::error_code ec;
    std::filesystem::create_directories(app.saveDir, ec);
    app.openFile = [](const std::string& path) {
        std::string cmd = "xdg-open " + quoted(path) + " >/dev/null 2>&1 &";
        if (system(cmd.c_str()) != 0) {}
    };
    if (fileThere(dir + "/Officer's Handbook.pdf")) app.pdfPath = dir + "/Officer's Handbook.pdf";
    if (fileThere(dir + "/music/title.mp3")) app.musicPath = dir + "/music/title.mp3";
    app.soundDir = dir + "/sounds";
    app.photoDir = dir + "/photos";

    // --- how big everything is drawn: the desk is laid out for 1600 x 1000 pixels and scaled to the screen
    SDL_Rect wa = workArea(nullptr);
    float scale = std::min((float)wa.w / 1600.f, (float)(wa.h - 30) / 1000.f);
    scale = std::max(0.6f, std::min(2.6f, scale * app.cfg.uiScale));
    app.S = scale;
    g_app = &app;

    // --- OpenGL 3.0, GLSL 130
    const char* glsl = "#version 130";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    // --- the window: it opens as the launcher, and becomes the desk when a career is begun or loaded
    ImVec2 ls = app.launcherSize();
    SDL_Window* win = SDL_CreateWindow("Rezidentura", wa.x + (wa.w - (int)ls.x) / 2, wa.y + (wa.h - (int)ls.y) / 2, (int)ls.x, (int)ls.y,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_GLContext glc = win ? SDL_GL_CreateContext(win) : nullptr;
    if (!glc && win) {                       // an older driver: ask for whatever it has
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        glsl = "#version 120";
        glc = SDL_GL_CreateContext(win);
    }
    if (!win || !glc || !gl("glGenTextures", glGenTextures_) || !gl("glDeleteTextures", glDeleteTextures_) || !gl("glBindTexture", glBindTexture_) ||
        !gl("glTexParameteri", glTexParameteri_) || !gl("glPixelStorei", glPixelStorei_) || !gl("glTexImage2D", glTexImage2D_) ||
        !gl("glViewport", glViewport_) || !gl("glClearColor", glClearColor_) || !gl("glClear", glClear_)) {
        std::string why = std::string("OpenGL could not be started on this computer.\n\n") + SDL_GetError();
        fprintf(stderr, "Rezidentura: %s\n", why.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Rezidentura", why.c_str(), win);
        return 1;
    }
    SDL_GL_MakeCurrent(win, glc);
    SDL_GL_SetSwapInterval(1);
    SDL_SetWindowHitTest(win, hitTest, nullptr);
    if (SDL_Surface* icon = SDL_LoadBMP((dir + "/rezidentura.bmp").c_str())) { SDL_SetWindowIcon(win, icon); SDL_FreeSurface(icon); }
    // screens lifted off the desk need a window system that can place windows; Wayland cannot, so they stay on the desk there
    const char* driver = SDL_GetCurrentVideoDriver();
    app.viewportsOk = !(driver && std::string(driver) == "wayland");

    app.theme();
    // --- the game's own typefaces (in the fonts folder beside the program); DejaVu Sans Mono if they are missing
    std::string fallback;
    for (const char* f : {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", "/usr/share/fonts/TTF/DejaVuSansMono.ttf", "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
                          "/usr/share/fonts/dejavu-sans-mono-fonts/DejaVuSansMono.ttf", "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf"})
        if (fallback.empty() && fileThere(f)) fallback = f;
    gfx::loadFonts(dir + "/fonts", scale, fallback);
    // --- pictures: the program paints them, OpenGL keeps them (Img's pixels are R, G, B, A in memory)
    gfx::texApi.create = [](const Img& im) -> ImTextureID {
        if (im.w <= 0 || im.h <= 0) return (ImTextureID)0;
        GLuint t = 0;
        glGenTextures_(1, &t);
        glBindTexture_(0x0DE1, t);                                   // GL_TEXTURE_2D
        glTexParameteri_(0x0DE1, 0x2801, 0x2601);                    // MIN_FILTER  LINEAR
        glTexParameteri_(0x0DE1, 0x2800, 0x2601);                    // MAG_FILTER  LINEAR
        glTexParameteri_(0x0DE1, 0x2802, 0x812F);                    // WRAP_S      CLAMP_TO_EDGE
        glTexParameteri_(0x0DE1, 0x2803, 0x812F);                    // WRAP_T
        glPixelStorei_(0x0CF5, 1);                                   // UNPACK_ALIGNMENT
        glTexImage2D_(0x0DE1, 0, 0x1908, im.w, im.h, 0, 0x1908, 0x1401, im.px.data());   // RGBA, UNSIGNED_BYTE
        return (ImTextureID)(intptr_t)t;
    };
    gfx::texApi.destroy = [](ImTextureID id) { if (id) { GLuint t = (GLuint)(intptr_t)id; glDeleteTextures_(1, &t); } };

    {
        std::ifstream f(dir + "/manual.txt", std::ios::binary);
        if (f) app.manual.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }

    ImGui_ImplSDL2_InitForOpenGL(win, glc);
    ImGui_ImplOpenGL3_Init(glsl);
    SDL_ShowWindow(win);

    bool done = false, full = false;
    std::string iniNow;
    Uint32 mainId = SDL_GetWindowID(win);
    while (!done) {
        // When nothing is happening, sleep until something comes instead of redrawing 60 times a second.
        SDL_Event ev;
        if (g_wake <= 0 && SDL_WaitEventTimeout(&ev, 250)) {
            g_wake = 10;
            ImGui_ImplSDL2_ProcessEvent(&ev);
            if (ev.type == SDL_QUIT || (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE && ev.window.windowID == mainId)) done = true;
        }
        while (SDL_PollEvent(&ev)) {
            g_wake = 10;
            ImGui_ImplSDL2_ProcessEvent(&ev);
            if (ev.type == SDL_QUIT || (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE && ev.window.windowID == mainId)) done = true;
        }
        if (done) break;
        if ((SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) && ImGui::GetPlatformIO().Viewports.Size <= 1) { SDL_Delay(10); continue; }
        // launcher or desk: the window follows the game
        if (g_launcher != !app.inGame) {
            if (full) { SDL_SetWindowFullscreen(win, 0); full = false; }
            g_launcher = !app.inGame;
            setLauncher(win, g_launcher, app.launcherSize());
        }
        if (app.wantMinimise) { app.wantMinimise = false; SDL_MinimizeWindow(win); }
        if (app.cfg.multiMonitor && app.viewportsOk) io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable; else io.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
        std::string wantIni = app.cfg.rememberWindows ? app.iniPath : std::string();
        if (wantIni != iniNow) {
            iniNow = wantIni;
            io.IniFilename = iniNow.empty() ? nullptr : iniNow.c_str();
        }
        if ((app.cfg.fullscreen && !g_launcher) != full) {
            full = app.cfg.fullscreen && !g_launcher;
            SDL_SetWindowFullscreen(win, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        app.frame();
        ImGui::Render();
        glViewport_(0, 0, (int)(io.DisplaySize.x * io.DisplayFramebufferScale.x), (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
        glClearColor_(0.16f, 0.12f, 0.09f, 1.0f);
        glClear_(0x00004000);                                          // GL_COLOR_BUFFER_BIT
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {        // the windows that have left the main one
            SDL_Window* w = SDL_GL_GetCurrentWindow();
            SDL_GLContext c = SDL_GL_GetCurrentContext();
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
            SDL_GL_MakeCurrent(w, c);
        }
        SDL_GL_SwapWindow(win);
        if (g_wake > 0) g_wake--;
        if (io.WantTextInput) g_wake = 2;   // keep the text cursor blinking
        if (app.wantQuit) done = true;
    }
    if (app.inGame && app.sim.g.phase == PH_PLAY && !app.on.ciMode) app.autosave();
    app.saveSettings();
    audio::shutdown();
    gfx::forgetTextures("");

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(glc);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
