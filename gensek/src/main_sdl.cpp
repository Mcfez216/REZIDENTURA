// main_sdl.cpp - GENSEK on Linux: SDL2 opens the window, OpenGL 3 draws. The same game as main_win32.cpp.
// GENSEK_SHOTS="cmd;cmd;shot file.ppm;..." runs a script of GenApp::debug commands and screenshots, then quits.
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "gfx.h"
#include "ui.h"
#include "audio.h"
#include <SDL.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits.h>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

typedef unsigned int GLuint; typedef int GLint; typedef int GLsizei; typedef unsigned int GLenum; typedef float GLfloat; typedef unsigned int GLbitfield;
static void (*glGenTextures_)(GLsizei, GLuint*);
static void (*glDeleteTextures_)(GLsizei, const GLuint*);
static void (*glBindTexture_)(GLenum, GLuint);
static void (*glTexParameteri_)(GLenum, GLenum, GLint);
static void (*glPixelStorei_)(GLenum, GLint);
static void (*glTexImage2D_)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
static void (*glViewport_)(GLint, GLint, GLsizei, GLsizei);
static void (*glClearColor_)(GLfloat, GLfloat, GLfloat, GLfloat);
static void (*glClear_)(GLbitfield);
static void (*glReadPixels_)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*);
template <class F> static bool gl(const char* name, F& f) { f = (F)SDL_GL_GetProcAddress(name); return f != nullptr; }

static bool fileThere(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static std::string programDir() {
    char buf[PATH_MAX]; ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return ".";
    std::string s(buf, (size_t)n); return s.substr(0, s.find_last_of('/'));
}
static void screenshot(int w, int h, const std::string& path) {
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei_(0x0D05, 1);                          // PACK_ALIGNMENT
    glReadPixels_(0, 0, w, h, 0x1907, 0x1401, px.data()); // RGB, UNSIGNED_BYTE
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; y--) fwrite(&px[(size_t)y * w * 3], 1, (size_t)w * 3, f);
    fclose(f);
}

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) { fprintf(stderr, "Gensek: %s\n", SDL_GetError()); return 1; }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    std::string dir = programDir();
    GenApp app;
    app.saveDir = dir + "/saves";
    if (!fileThere(dir + "/portable.txt")) {
        const char* xdg = getenv("XDG_DATA_HOME"); const char* home = getenv("HOME");
        if (xdg && *xdg) app.saveDir = std::string(xdg) + "/Gensek";
        else if (home && *home) app.saveDir = std::string(home) + "/.local/share/Gensek";
    }
    const char* script = getenv("GENSEK_SHOTS");
    if (script) app.saveDir = dir + "/shot-saves";
    SDL_Rect wa{0, 0, 1600, 1000};
    if (SDL_GetDisplayUsableBounds(0, &wa) != 0) SDL_GetDisplayBounds(0, &wa);
    int W = wa.w, H = wa.h;
    if (const char* sz = getenv("GENSEK_SIZE")) sscanf(sz, "%dx%d", &W, &H);
    float scale = std::max(0.6f, std::min(2.6f, std::min((float)W / 1600.f, (float)(H - 30) / 1000.f)));
    app.S = scale;
    const char* glsl = "#version 130";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window* win = SDL_CreateWindow("Gensek", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_GLContext glc = win ? SDL_GL_CreateContext(win) : nullptr;
    if (!glc && win) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        glsl = "#version 120"; glc = SDL_GL_CreateContext(win);
    }
    if (!win || !glc || !gl("glGenTextures", glGenTextures_) || !gl("glDeleteTextures", glDeleteTextures_) || !gl("glBindTexture", glBindTexture_) ||
        !gl("glTexParameteri", glTexParameteri_) || !gl("glPixelStorei", glPixelStorei_) || !gl("glTexImage2D", glTexImage2D_) || !gl("glViewport", glViewport_) ||
        !gl("glClearColor", glClearColor_) || !gl("glClear", glClear_) || !gl("glReadPixels", glReadPixels_)) {
        fprintf(stderr, "Gensek: OpenGL could not be started: %s\n", SDL_GetError()); return 1;
    }
    SDL_GL_MakeCurrent(win, glc);
    SDL_GL_SetSwapInterval(1);
    if (!script) SDL_MaximizeWindow(win);
    std::string fallback;
    for (const char* f : {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"}) if (fallback.empty() && fileThere(f)) fallback = f;
    std::string fonts = dir + "/fonts";
    for (const char* up : {"/../fonts", "/../../fonts"}) if (!fileThere(fonts) && fileThere(dir + up)) fonts = dir + up;
    gfx::loadFonts(fonts, scale, fallback);
    gfx::texApi.create = [](const Img& im) -> ImTextureID {
        if (im.w <= 0 || im.h <= 0) return (ImTextureID)0;
        GLuint t = 0; glGenTextures_(1, &t); glBindTexture_(0x0DE1, t);
        glTexParameteri_(0x0DE1, 0x2801, 0x2601); glTexParameteri_(0x0DE1, 0x2800, 0x2601);
        glTexParameteri_(0x0DE1, 0x2802, 0x812F); glTexParameteri_(0x0DE1, 0x2803, 0x812F);
        glPixelStorei_(0x0CF5, 1);
        glTexImage2D_(0x0DE1, 0, 0x1908, im.w, im.h, 0, 0x1908, 0x1401, im.px.data());
        return (ImTextureID)(intptr_t)t;
    };
    gfx::texApi.destroy = [](ImTextureID id) { if (id) { GLuint t = (GLuint)(intptr_t)id; glDeleteTextures_(1, &t); } };
    // sounds and music beside the program, or one folder up when run from the build folder
    for (const char* up : {"", "/..", "/../.."}) {
        if (app.soundDir.empty() && fileThere(dir + up + "/sounds/click.wav")) app.soundDir = dir + up + "/sounds";
        if (app.musicPath.empty() && fileThere(dir + up + "/music/title.mp3")) app.musicPath = dir + up + "/music/title.mp3";
    }
    if (script) app.cfg.sfxOn = app.cfg.musicOn = app.cfg.ambOn = false;
    app.init();
    ImGui_ImplSDL2_InitForOpenGL(win, glc);
    ImGui_ImplOpenGL3_Init(glsl);
    // the screenshot script
    std::vector<std::string> steps;
    if (script) { std::stringstream ss(script); std::string s; while (std::getline(ss, s, ';')) if (!s.empty()) steps.push_back(s); }
    size_t step = 0; int wait = 0;
    bool done = false, full = false;
    while (!done) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL2_ProcessEvent(&ev);
            if (ev.type == SDL_QUIT) done = true;
        }
        if (app.fullscreen != full) { full = app.fullscreen; SDL_SetWindowFullscreen(win, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        app.frame();
        ImGui::Render();
        glViewport_(0, 0, (int)(io.DisplaySize.x * io.DisplayFramebufferScale.x), (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
        glClearColor_(0.16f, 0.12f, 0.09f, 1.0f);
        glClear_(0x00004000);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (script && wait-- <= 0) {
            if (step >= steps.size()) done = true;
            else {
                std::string s = steps[step++];
                if (s.rfind("shot ", 0) == 0) screenshot((int)io.DisplaySize.x, (int)io.DisplaySize.y, s.substr(5));
                else if (s.rfind("mouse ", 0) == 0) { float x = 0, y = 0; sscanf(s.c_str() + 6, "%f %f", &x, &y); io.AddMousePosEvent(x, y); }
                else app.debug(s);
                wait = 3;
            }
        }
        SDL_GL_SwapWindow(win);
        if (app.wantQuit) done = true;
    }
    if (!script) app.autosave();
    audio::shutdown();
    gfx::forgetTextures("");
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplSDL2_Shutdown(); ImGui::DestroyContext();
    SDL_GL_DeleteContext(glc); SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
