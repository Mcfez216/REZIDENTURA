// ui.cpp - GENSEK's screens: the title, the personal file of a new General Secretary, the desk with its tabs,
// the dossiers of events, and the succession. Pure Dear ImGui and draw lists; the rules live in game.h.
#include "ui.h"
#include "audio.h"
#include "game.h"
#include "gfx.h"
#include "art.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "mapdata.h"
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace gs;
using gfx::rgb;
static gfx::Fonts& FN = gfx::F;
using gfx::operator+; using gfx::operator-; using gfx::operator*;

namespace {

// ---------------------------------------------------------------------------- colours
enum : unsigned {
    K_RED = 0xB3171B, K_REDDK = 0x6E0B0E, K_GOLD = 0xE2B23C, K_PAPER = 0xEFE6CF, K_PAPER2 = 0xE4D7B4, K_CARD = 0xF6F0DF,
    K_INK = 0x23201B, K_FADED = 0x6A6358, K_RULE = 0xB3A685, K_GOOD = 0x2F6B3A, K_BAD = 0xA8231B, K_SEA = 0xB8C4C0, K_BLACK = 0x161412,
    K_USSR = 0xC0262A, K_SAT = 0xDA6A5C, K_ALLY = 0xE9AE9F, K_NEUTRAL = 0xD2C8AC, K_WEST = 0x46658C, K_AXIS = 0x4B4744,
};
ImU32 blocCol(const Str& b) {
    return rgb(b == "ussr" ? K_USSR : b == "sat" ? K_SAT : b == "ally" ? K_ALLY : b == "west" ? K_WEST : b == "axis" ? K_AXIS : K_NEUTRAL);
}
ImU32 unrestCol(int st) { static const unsigned U_[] = {0xC0262A, 0xC9422A, 0xD4602B, 0xDE7E2D, 0xE89A30}; return rgb(U_[std::max(0, std::min(4, st))]); }
Str blocName(const Str& b) {
    return b == "ussr" ? "Soviet republic" : b == "sat" ? "Satellite" : b == "ally" ? "Ally" : b == "west" ? "Western bloc" : b == "axis" ? "Hostile regime" : "Neutral";
}
Str govName(const Str& g) {
    return g == "communist" ? "communist" : g == "democracy" ? "parliamentary" : g == "fascist" ? "fascist" : g == "monarchy" ? "monarchy" : g == "military" ? "military rule" : "colony";
}

// ---------------------------------------------------------------------------- the app's own state
enum Screen { SC_TITLE, SC_CREATE, SC_GAME };
struct UiState {
    Screen screen = SC_TITLE;
    int tab = 0;
    Str sel = "POL";
    struct MapView { float zoom = 0, cx = 0, cy = 0; int overlay = 0; bool dragged = false; } map;
    int polTab = 0;
    Str toast; double toastT = 0;
    bool confirmNew = false, confirmQuit = false, settings = false;
    Str lastFront;                       // the dossier on top last frame, so a new one is heard once
    std::vector<NewLeader> cands; int candsFor = -1;
    // the personal file
    char name[64] = "";
    NewLeader nl;
    bool hasSave = false;
} U;
GenApp* A = nullptr;
float S = 1;
ImDrawList* DL = nullptr;

Str savePath() { return A->saveDir + "/gensek.sav"; }
bool readFile(const Str& p, Str& out) {
    std::ifstream f(std::filesystem::u8path(p), std::ios::binary); if (!f) return false;
    std::stringstream ss; ss << f.rdbuf(); out = ss.str(); return true;
}
bool writeFile(const Str& p, const Str& s) {
    std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(A->saveDir), ec);
    Str tmp = p + ".tmp";
    { std::ofstream f(std::filesystem::u8path(tmp), std::ios::binary); if (!f) return false; f << s; if (!f) return false; }
    std::filesystem::rename(std::filesystem::u8path(tmp), std::filesystem::u8path(p), ec);
    return !ec;
}
void toast(const Str& s) { U.toast = s; U.toastT = ImGui::GetTime(); }
/** A sound effect by name: click, page, stamp, teleprinter, typewriter, phone, morse, static, chime, bell. */
void sfx(const char* n) { if (A && A->cfg.sfxOn) audio::sfx(A->soundDir, n, A->cfg.sfxVol); }
/** Dossiers that need the General Secretary at once: the telephone rings, and the music rises. */
bool urgentEvent(const Str& id) { return id == "plot" || id == "secession" || id == "satRevolt" || id == "collapse" || id == "rivalSpeech" || id == "revolution"; }

// ---------------------------------------------------------------------------- drawing helpers
ImVec2 V(float x, float y) { return ImVec2(x, y); }
float s(float v) { return v * S; }
/** The label in the chosen language. Russian covers the interface (exact labels, or the head of
    "Label  (cost)" and "Label: more"); a string with no translation is drawn as it is. */
Str tr(const Str& t) {
    if (!A || A->cfg.lang != 1 || t.empty()) return t;
    if (const Str* r = russianOf(t)) return *r;
    auto units = [](Str u) {
        static const std::pair<const char*, const char*> U[] = {{" bn rub", " млрд руб."}, {" bn $", " млрд $"}, {" PC", " ПК"},
            {" influence", " влияния"}, {" last quarter", " за квартал"}};
        for (auto& w : U) for (size_t at; (at = u.find(w.first)) != Str::npos; ) u.replace(at, strlen(w.first), w.second);
        return u;
    };
    // "Label  (cost)": the label, then the cost
    size_t k = t.find("  (");
    if (k != Str::npos && k > 0) { Str head = t.substr(0, k); size_t sp = t.find('(', k);
        return tr(head) + "  " + units(t.substr(sp)); }
    // a season or a heading that starts the line, and whatever follows it
    static const std::pair<const char*, const char*> W[] = {
        {"Spring ", "Весна "}, {"Summer ", "Лето "}, {"Autumn ", "Осень "}, {"Winter ", "Зима "}, {"judged ", "итоги в "},
        {"New policy possible: ", "Можно принять: "}, {"A campaign can begin: ", "Можно начать: "}, {"Promise at risk: ", "Обещание под угрозой: "},
        {"Priority: ", "Приоритет: "}};
    for (auto& w : W) if (t.compare(0, strlen(w.first), w.first) == 0) return w.second + tr(t.substr(strlen(w.first)));
    k = t.find(": ");
    if (k != Str::npos) if (const Str* r = russianOf(t.substr(0, k))) return *r + ": " + tr(t.substr(k + 2));
    k = t.rfind(" (");
    if (k != Str::npos && k > 0) if (const Str* r = russianOf(t.substr(0, k))) return *r + units(t.substr(k));
    return units(t);
}
ImVec2 tsize(ImFont* f, const Str& t0, float wrap = 0) { Str t = tr(t0); return f->CalcTextSizeA(f->FontSize, FLT_MAX, wrap, t.c_str()); }
float text(ImFont* f, ImVec2 p, ImU32 c, const Str& t0, float wrap = 0) {
    Str t = tr(t0);
    DL->AddText(f, f->FontSize, p, c, t.c_str(), nullptr, wrap);
    return tsize(f, t, wrap).y;
}
void textC(ImFont* f, ImVec2 c, ImU32 col, const Str& t0) { Str t = tr(t0); ImVec2 z = tsize(f, t); DL->AddText(f, f->FontSize, V(c.x - z.x / 2, c.y - z.y / 2), col, t.c_str()); }
void textR(ImFont* f, ImVec2 p, ImU32 col, const Str& t0) { Str t = tr(t0); ImVec2 z = tsize(f, t); DL->AddText(f, f->FontSize, V(p.x - z.x, p.y), col, t.c_str()); }
void rect(ImVec2 a, ImVec2 b, ImU32 c, float r = 0) { DL->AddRectFilled(a, b, c, r); }
void frame_(ImVec2 a, ImVec2 b, ImU32 c, float t = 1, float r = 0) { DL->AddRect(a, b, c, r, 0, t); }
void line(ImVec2 a, ImVec2 b, ImU32 c, float t = 1) { DL->AddLine(a, b, c, t); }
void paper(ImVec2 a, ImVec2 b, unsigned col = K_PAPER) { gfx::sheet(DL, a, b, rgb(col), S, true); }
void tip(const Str& t) {
    if (t.empty() || !ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort)) return;
    ImGui::BeginTooltip(); ImGui::PushTextWrapPos(s(380)); ImGui::TextUnformatted(tr(t).c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip();
}
/** kind 0: red, 1: paper with ink border, 2: gold on black, 3: quiet (text only, underlined on hover) */
bool button(const char* id, ImVec2 p, ImVec2 z, const Str& label0, int kind = 0, bool on = true, const Str& why = "", ImFont* f = nullptr) {
    Str label = tr(label0);
    ImGui::SetCursorScreenPos(p);
    bool hit = ImGui::InvisibleButton(id, z);
    bool hov = ImGui::IsItemHovered(), down = ImGui::IsItemActive();
    if (!f) f = FN.btn;
    ImU32 bg, fg, br;
    if (kind == 0) { bg = rgb(on ? (down ? 0x8E1114 : hov ? 0xCC2328 : K_RED) : 0xB9A99A); fg = rgb(on ? K_PAPER : 0xEDE5D6); br = bg; }
    else if (kind == 1) { bg = rgb(on ? (hov ? 0xFFF8E6 : K_CARD) : 0xE2DACA); fg = rgb(on ? K_INK : 0x9A9282); br = rgb(on ? (hov ? K_RED : K_RULE) : 0xCFC5B1); }
    else if (kind == 2) { bg = rgb(on ? (down ? 0x000000 : hov ? 0x2C2823 : K_BLACK) : 0x6A645C); fg = rgb(on ? K_GOLD : 0xB0A890); br = rgb(on ? K_GOLD : 0x8A826F); }
    else if (kind == 4) { bg = 0; fg = rgb(on ? (hov ? K_GOLD : 0xF4E6D0) : 0x9A9282); br = 0; }
    else { bg = 0; fg = rgb(on ? (hov ? K_RED : K_INK) : 0x9A9282); br = 0; }
    if (kind < 3) { rect(p, p + z, bg, s(3)); frame_(p, p + z, br, kind == 2 ? s(1.5f) : s(1), s(3)); }
    ImVec2 ts = tsize(f, label, z.x - s(12));
    DL->AddText(f, f->FontSize, V(p.x + (z.x - ts.x) / 2, p.y + (z.y - ts.y) / 2), fg, label.c_str(), nullptr, z.x - s(12));
    if (kind >= 3 && hov && on) line(V(p.x + (z.x - ts.x) / 2, p.y + (z.y + ts.y) / 2), V(p.x + (z.x + ts.x) / 2, p.y + (z.y + ts.y) / 2), fg);
    if (!why.empty()) tip(why);
    if (hit && on) sfx("click");
    if (hov && on) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit && on;
}
void bar(ImVec2 p, float w, float h, double v, double lo, double hi, ImU32 col, bool centre = false) {
    rect(p, p + V(w, h), rgb(0xD9CDAE), s(2));
    double f = (v - lo) / (hi - lo); f = clamp(f, 0, 1);
    if (centre) {
        float mid = p.x + w * (float)((0 - lo) / (hi - lo));
        float x = p.x + w * (float)f;
        rect(V(std::min(mid, x), p.y), V(std::max(mid, x), p.y + h), col, s(2));
        line(V(mid, p.y - s(2)), V(mid, p.y + h + s(2)), rgb(K_INK), s(1));
    } else rect(p, p + V(w * (float)f, h), col, s(2));
}
ImU32 goodCol(double v, bool highGood = true) {
    double g = highGood ? v : 100 - v;
    return rgb(g >= 60 ? 0x3E7C47 : g >= 35 ? 0xC08B2C : K_BAD);
}
Str fnum(double v, int dec = 0) { return dec ? fmt("%.*f", dec, v) : fmt("%.0f", std::round(v)); }
Str signed_(double v, int dec = 0) { Str n = fnum(std::fabs(v), dec); return (v > 0.0001 ? "+" : v < -0.0001 ? "-" : "") + n; }

// chips: small coloured labels for effects
float chips(ImVec2 p, float maxW, const std::vector<Chip>& cs) {
    float x = p.x, y = p.y, h = FN.uiSmall->FontSize + s(4);
    for (auto& c : cs) {
        ImVec2 z = tsize(FN.uiSmall, c.t);
        if (x + z.x + s(10) > p.x + maxW && x > p.x) { x = p.x; y += h + s(4); }
        rect(V(x, y), V(x + z.x + s(10), y + h), rgb(c.good ? 0xDCE8D2 : 0xF0D2CB), s(3));
        text(FN.uiSmall, V(x + s(5), y + s(2)), rgb(c.good ? K_GOOD : K_BAD), c.t);
        x += z.x + s(14);
    }
    return cs.empty() ? 0 : y + h - p.y;
}
Str costStr(const Act& a) {
    std::vector<Str> p;
    if (a.pc > 0) p.push_back(fmt("%.0f PC", a.pc));
    if (a.inf > 0) p.push_back(fmt("%.0f influence", a.inf));
    if (a.rub > 0) p.push_back(fmt("%.0f bn rub", a.rub));
    if (a.hard > 0) p.push_back(fmt("%.1f bn $", a.hard));
    Str o; for (size_t i = 0; i < p.size(); i++) o += (i ? ", " : "") + p[i];
    return o.empty() ? "free" : o;
}

// portraits: the same face for the same seed, aged with the years
ImTextureID portrait(uint32_t seed, bool fem, int ageNow, int yearNow) {
    int ab = std::max(30, std::min(85, ageNow / 5 * 5));
    int era = yearNow < 1965 ? art::ERA_60S : yearNow < 1978 ? art::ERA_70S : art::ERA_80S;
    return gfx::tex(fmt("ld:%u:%d:%d:%d", seed, fem, ab, era), [=] {
        art::Face f; f.seed = seed; f.female = fem; f.age = ab; f.era = era; f.skin = 0.7f + (seed % 10) * 0.012f;
        return art::portrait(f, 240, 320);
    });
}
void drawPortrait(ImVec2 p, ImVec2 z, uint32_t seed, bool fem, int ageNow, int yearNow, bool dead = false) {
    ImTextureID t = portrait(seed, fem, ageNow, yearNow);
    rect(p - V(s(4), s(4)), p + z + V(s(4), s(4)), rgb(dead ? K_BLACK : 0xFBF7EC));
    if (t) DL->AddImage(t, p, p + z); else rect(p, p + z, rgb(0x777777));
    frame_(p - V(s(4), s(4)), p + z + V(s(4), s(4)), rgb(dead ? K_BLACK : K_RULE), dead ? s(3) : s(1));
}

// small pictures heading an event's dossier
void icon(const Str& pic, ImVec2 c, float r, ImU32 col) {
    if (pic == "atom") {
        for (int i = 0; i < 3; i++) {
            float a = i * 3.14159f / 3;
            for (int k = 0; k < 48; k++) {
                float t0 = k * 6.2832f / 48, t1 = (k + 1) * 6.2832f / 48;
                auto P = [&](float t) { float x = std::cos(t) * r, y = std::sin(t) * r * 0.35f; return V(c.x + x * std::cos(a) - y * std::sin(a), c.y + x * std::sin(a) + y * std::cos(a)); };
                line(P(t0), P(t1), col, s(2.5f));
            }
        }
        DL->AddCircleFilled(c, r * 0.16f, col);
    } else if (pic == "space") {
        DL->AddCircle(c, r * 0.55f, col, 40, s(2.5f));
        DL->AddCircleFilled(c, r * 0.3f, col);
        DL->AddCircleFilled(V(c.x + r * 0.8f, c.y - r * 0.45f), r * 0.12f, col);
        for (int k = 0; k < 4; k++) line(V(c.x + r * 0.8f, c.y - r * 0.45f), V(c.x + r * (0.95f + k * 0.04f), c.y - r * (0.1f - k * 0.1f)), col, s(1.5f));
    } else if (pic == "factory") {
        rect(V(c.x - r, c.y), V(c.x + r, c.y + r * 0.7f), col);
        for (int i = 0; i < 3; i++) { float x = c.x - r + i * r * 0.66f; DL->AddTriangleFilled(V(x, c.y), V(x + r * 0.66f, c.y - r * 0.4f), V(x + r * 0.66f, c.y), col); }
        rect(V(c.x + r * 0.55f, c.y - r * 0.95f), V(c.x + r * 0.8f, c.y), col);
    } else if (pic == "chart") {
        frame_(V(c.x - r, c.y - r * 0.8f), V(c.x + r, c.y + r * 0.8f), col, s(2));
        ImVec2 pts[6] = {V(c.x - r * 0.8f, c.y + r * 0.5f), V(c.x - r * 0.4f, c.y), V(c.x, c.y + r * 0.2f), V(c.x + r * 0.3f, c.y - r * 0.5f), V(c.x + r * 0.55f, c.y + r * 0.3f), V(c.x + r * 0.8f, c.y + r * 0.6f)};
        DL->AddPolyline(pts, 6, col, 0, s(3));
    } else if (pic == "famine") {
        for (int i = -1; i <= 1; i++) {
            float x = c.x + i * r * 0.45f;
            line(V(x, c.y + r * 0.9f), V(x + i * r * 0.1f, c.y - r * 0.2f), col, s(2.5f));
            for (int k = 0; k < 4; k++) { float y = c.y - r * 0.2f - k * r * 0.18f; DL->AddEllipseFilled(V(x - r * 0.09f, y), V(r * 0.08f, r * 0.13f), col); DL->AddEllipseFilled(V(x + r * 0.09f, y), V(r * 0.08f, r * 0.13f), col); }
        }
    } else if (pic == "spy") {
        DL->AddEllipse(c, V(r, r * 0.5f), col, 0, 40, s(3));
        DL->AddCircleFilled(c, r * 0.32f, col);
        DL->AddCircleFilled(c, r * 0.12f, rgb(K_PAPER));
    } else if (pic == "kremlin") {
        rect(V(c.x - r * 0.3f, c.y - r * 0.3f), V(c.x + r * 0.3f, c.y + r), col);
        DL->AddTriangleFilled(V(c.x - r * 0.35f, c.y - r * 0.3f), V(c.x, c.y - r), V(c.x + r * 0.35f, c.y - r * 0.3f), col);
        rect(V(c.x - r, c.y + r * 0.3f), V(c.x + r, c.y + r), col);
        for (int i = 0; i < 5; i++) { float x = c.x - r + i * r * 0.45f; rect(V(x, c.y + r * 0.15f), V(x + r * 0.2f, c.y + r * 0.3f), col); }
        gfx::star(DL, V(c.x, c.y - r * 1.08f), r * 0.2f, rgb(K_GOLD));
    } else if (pic == "map") {
        DL->AddQuadFilled(V(c.x - r, c.y - r * 0.6f), V(c.x - r * 0.3f, c.y - r * 0.8f), V(c.x - r * 0.3f, c.y + r * 0.8f), V(c.x - r, c.y + r), col);
        DL->AddQuad(V(c.x - r * 0.3f, c.y - r * 0.8f), V(c.x + r * 0.3f, c.y - r * 0.6f), V(c.x + r * 0.3f, c.y + r), V(c.x - r * 0.3f, c.y + r * 0.8f), col, s(2));
        DL->AddQuadFilled(V(c.x + r * 0.3f, c.y - r * 0.6f), V(c.x + r, c.y - r * 0.8f), V(c.x + r, c.y + r * 0.8f), V(c.x + r * 0.3f, c.y + r), col);
    } else if (pic == "science") {
        DL->AddTriangleFilled(V(c.x - r * 0.75f, c.y + r * 0.9f), V(c.x + r * 0.75f, c.y + r * 0.9f), V(c.x, c.y - r * 0.2f), col);
        rect(V(c.x - r * 0.15f, c.y - r * 0.9f), V(c.x + r * 0.15f, c.y), col);
    } else if (pic == "war") {
        line(V(c.x - r, c.y + r), V(c.x + r * 0.8f, c.y - r * 0.8f), col, s(5));
        line(V(c.x + r, c.y + r), V(c.x - r * 0.8f, c.y - r * 0.8f), col, s(5));
        line(V(c.x - r * 0.75f, c.y + r * 0.45f), V(c.x - r * 0.45f, c.y + r * 0.75f), col, s(4));
        line(V(c.x + r * 0.75f, c.y + r * 0.45f), V(c.x + r * 0.45f, c.y + r * 0.75f), col, s(4));
    } else if (pic == "crowd") {
        for (int i = 0; i < 5; i++) { float x = c.x - r + i * r * 0.5f, y = c.y + (i % 2) * r * 0.15f; DL->AddCircleFilled(V(x, y - r * 0.35f), r * 0.2f, col); DL->AddRectFilled(V(x - r * 0.2f, y - r * 0.12f), V(x + r * 0.2f, y + r * 0.8f), col, r * 0.1f); }
        line(V(c.x + r * 0.5f, c.y - r * 0.1f), V(c.x + r * 0.5f, c.y - r), col, s(2));
        DL->AddTriangleFilled(V(c.x + r * 0.5f, c.y - r), V(c.x + r * 1.05f, c.y - r * 0.82f), V(c.x + r * 0.5f, c.y - r * 0.62f), col);
    } else gfx::star(DL, c, r, col);
}

// ---------------------------------------------------------------------------- the theme
void theme() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 0; st.FrameRounding = s(3); st.GrabRounding = s(3); st.ScrollbarRounding = s(4); st.PopupRounding = s(3);
    st.FramePadding = V(s(8), s(5)); st.ItemSpacing = V(s(8), s(6)); st.ScrollbarSize = s(14); st.GrabMinSize = s(14); st.WindowPadding = V(s(10), s(10));
    st.WindowBorderSize = 0; st.ChildBorderSize = 0; st.PopupBorderSize = s(1);
    ImVec4* c = st.Colors;
    auto C4 = [](unsigned h, float a = 1) { return gfx::rgb4(h, a); };
    c[ImGuiCol_Text] = C4(K_INK); c[ImGuiCol_TextDisabled] = C4(K_FADED);
    c[ImGuiCol_WindowBg] = C4(0x2A2320); c[ImGuiCol_ChildBg] = C4(0, 0); c[ImGuiCol_PopupBg] = C4(0xFBF6E8);
    c[ImGuiCol_Border] = C4(K_RULE); c[ImGuiCol_FrameBg] = C4(0xFBF6E8); c[ImGuiCol_FrameBgHovered] = C4(0xFFFFFF); c[ImGuiCol_FrameBgActive] = C4(0xFFFFFF);
    c[ImGuiCol_SliderGrab] = C4(K_RED); c[ImGuiCol_SliderGrabActive] = C4(0x8E1114);
    c[ImGuiCol_Button] = C4(K_RED); c[ImGuiCol_ButtonHovered] = C4(0xCC2328); c[ImGuiCol_ButtonActive] = C4(0x8E1114);
    c[ImGuiCol_Header] = C4(0xE4D7B4); c[ImGuiCol_HeaderHovered] = C4(0xF0E4C4); c[ImGuiCol_HeaderActive] = C4(0xE4D7B4);
    c[ImGuiCol_ScrollbarBg] = C4(0, 0); c[ImGuiCol_ScrollbarGrab] = C4(K_RULE); c[ImGuiCol_ScrollbarGrabHovered] = C4(0x948463); c[ImGuiCol_ScrollbarGrabActive] = C4(0x7D6E50);
    c[ImGuiCol_CheckMark] = C4(K_RED); c[ImGuiCol_TextSelectedBg] = C4(K_GOLD, 0.5f); c[ImGuiCol_NavHighlight] = C4(K_GOLD);
    c[ImGuiCol_ModalWindowDimBg] = C4(0x000000, 0.55f);
}

// ---------------------------------------------------------------------------- game helpers
void save() { if (A && U.screen == SC_GAME) writeFile(savePath(), saveText()); }
void doEndQuarter() {
    if (!G.queue.empty() || G.over.on) return;
    endQuarter(); save();
    sfx(qtr() == 1 ? "chime" : "page");
}
// make a choice and tell the player, briefly, what it did
void chooseToast(int i) {
    auto st0 = G.st; double r0 = G.rub, h0 = G.hard, p0 = G.pc, f0 = G.inf;
    choose(i);
    sfx("stamp");
    Str out; int n = 0;
    auto add = [&](const Str& name, double d, int dec) { if (std::fabs(d) < (dec ? 0.05 : 0.5) || n >= 6) return; out += (out.empty() ? "" : ",  ") + name + " " + (dec ? fmt("%+.1f", d) : fmt("%+.0f", d)); n++; };
    add("Political capital", G.pc - p0, 0); add("Influence", G.inf - f0, 0); add("Treasury", G.rub - r0, 0); add("Hard currency", G.hard - h0, 1);
    for (auto& kv : G.st) { auto it = st0.find(kv.first); double d = kv.second - (it == st0.end() ? 0 : it->second); add(statName(kv.first), d, 0); }
    if (!out.empty()) toast(out);
}
// play a year, stopping for anything that needs the General Secretary
void playYear() {
    for (int k = 0; k < 4; k++) { if (!G.queue.empty() || G.over.on) break; endQuarter(); }
    save(); sfx("chime");
}
Str lawEffectText(const LawOpt& o) {
    static const std::map<Str,std::pair<Str,int>> L = {   // name, 1 = multiplier, 2 = target, 3 = drift
        {"ind",{"Industrial growth",1}},{"agr",{"Farm growth",1}},{"con",{"Consumer goods",1}},{"tech",{"Science",1}},{"rev",{"Revenue",1}},
        {"trade",{"Trade income",1}},{"army",{"Army fighting strength",1}},{"foodX",{"Food supply",1}},
        {"moraleT",{"Morale",2}},{"fearT",{"Fear",2}},{"culT",{"Culture",2}},{"tensionT",{"World tension",2}},{"counterT",{"Counter-intelligence",2}},
        {"natD",{"Nationalism in the republics",3}},{"corruptD",{"Corruption",3}},{"redD",{"Communists abroad",3}},{"prestigeD",{"Prestige",3}},
        {"infraD",{"Infrastructure",3}},{"inflD",{"Influence",3}},{"satStab",{"Satellite stability",3}},{"popG",{"Birth rate",1}}};
    Str out;
    for (auto& m : o.m) {
        auto i = L.find(m.first); if (i == L.end()) continue;
        Str line_;
        if (i->second.second == 1) line_ = i->second.first + fmt(" %+.0f%%", (m.second - 1) * 100);
        else if (i->second.second == 2) line_ = i->second.first + " " + signed_(m.second);
        else line_ = i->second.first + " " + signed_(m.second, 2) + " a quarter";
        out += "  " + line_ + "\n";
    }
    Str fac;
    for (auto& f : o.f) fac += "  " + FACTIONS[f.first].first + " " + signed_(f.second) + "\n";
    return o.d + "\n\n" + (out.empty() ? "" : "Effects:\n" + out) + (fac.empty() ? "" : "\nHow the factions feel:\n" + fac);
}

// ---------------------------------------------------------------------------- the top bar
void topBar(ImVec2 o, float W) {
    float H = s(62);
    rect(o, V(o.x + W, o.y + H), rgb(K_RED));
    rect(V(o.x, o.y + H - s(4)), V(o.x + W, o.y + H), rgb(K_REDDK));
    gfx::hammerSickle(DL, V(o.x + s(34), o.y + s(30)), s(40), rgb(K_GOLD));
    text(FN.uiBig, V(o.x + s(62), o.y + s(10)), rgb(K_PAPER), "GENSEK");
    float x = o.x + s(200);
    text(FN.uiCaps, V(x, o.y + s(8)), rgb(0xF4C9C0), "Date");
    text(FN.uiTitle, V(x, o.y + s(26)), rgb(K_PAPER), dateStr());
    x += s(150);
    struct R { Str l, v, t; };
    std::vector<R> rs = {
        {"Treasury", fmt("%.0f bn rub", G.rub), "Rubles saved in the treasury, for great projects, aid and emergencies. Fed by the reserve share of the budget."},
        {"Hard currency", fmt("%.1f bn $", G.hard), "Foreign money from exports and trade agreements. Buys machinery, technology, grain and goods abroad."},
        {"Political capital", fmt("%.0f  (+%.1f)", G.pc, pcIncome()), "Your power to act at home: laws, purges, projects, campaigns. Grows faster when your authority is high. At most 15."},
        {"Influence", fmt("%.0f  (+%.1f)", G.inf, infIncome()), "Your weight abroad: overtures, treaties, trade deals, funding communists. Grows with prestige, culture and allies."},
        {"Revenue", fmt("%.0f bn rub", revenue()), "What the state takes in each quarter, shared out by the budget."},
    };
    for (auto& r : rs) {
        float w = s(r.l == "Political capital" || r.l == "Influence" ? 150 : 125);
        ImGui::SetCursorScreenPos(V(x, o.y + s(4))); ImGui::InvisibleButton(("##r" + r.l).c_str(), V(w, s(52))); tip(r.t);
        text(FN.uiCaps, V(x, o.y + s(8)), rgb(0xF4C9C0), r.l);
        text(FN.figure, V(x, o.y + s(27)), rgb(K_PAPER), r.v);
        x += w;
    }
    bool can = G.queue.empty() && !G.over.on;
    if (button("##end", V(o.x + W - s(200), o.y + s(9)), V(s(184), s(42)), "End quarter", 2, can, can ? "Space bar" : "Answer the dossier first")) doEndQuarter();
    if (button("##year", V(o.x + W - s(268), o.y + s(9)), V(s(62), s(42)), "+1 year", 1, can, "Play four quarters, stopping at the first dossier", FN.uiCaps)) playYear();
    if (button("##menu", V(o.x + W - s(326), o.y + s(9)), V(s(50), s(42)), "Menu", 4, true, "Save, new game, quit", FN.uiCaps)) ImGui::OpenPopup("menu");
    if (ImGui::BeginPopup("menu")) {
        ImGui::PushFont(FN.ui);
        if (ImGui::MenuItem(tr("Save now").c_str())) { save(); toast("Saved."); }
        if (ImGui::MenuItem(tr(A->fullscreen ? "Leave full screen  (F11)" : "Full screen  (F11)").c_str())) A->fullscreen = !A->fullscreen;
        if (ImGui::MenuItem(tr("Settings...").c_str())) U.settings = true;
        if (ImGui::MenuItem(tr("New game...").c_str())) U.confirmNew = true;
        if (ImGui::MenuItem(tr("Save and quit").c_str())) { save(); A->wantQuit = true; }
        ImGui::PopFont();
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------------------- the left column: you, and the state of the Union
static const char* TABS[] = {"World", "State", "Republics", "Economy", "Policy", "Projects", "Politburo", "Intelligence", "War", "Chronicle"};
void goTo(const Str& go) {
    size_t k = go.find(':'); if (k == Str::npos) return;
    Str kind = go.substr(0, k), what = go.substr(k + 1);
    if (kind == "tab") { for (int i = 0; i < 10; i++) if (what == TABS[i]) U.tab = i; }
    else if (kind == "rep") { U.sel = what; U.tab = 2; }
    else if (kind == "map") { U.sel = what; U.tab = 0; }
}
void leftColumn(ImVec2 o, float w, float h) {
    paper(o, V(o.x + w, o.y + h), K_PAPER);
    float x = o.x + s(16), y = o.y + s(14), iw = w - s(32);
    drawPortrait(V(x + s(4), y + s(4)), V(s(96), s(128)), G.L.seed, G.L.fem, age(), year());
    float tx = x + s(116);
    text(FN.uiCaps, V(tx, y), rgb(K_FADED), "General Secretary");
    float nh = text(FN.uiTitle, V(tx, y + s(18)), rgb(K_INK), G.L.name, x + iw - tx);
    text(FN.uiSmall, V(tx, y + s(22) + nh), rgb(K_FADED), fmt("Aged %d. In office since %d.", age(), G.L.start / 4));
    Str bgN; for (auto& b : BACKGROUNDS) if (b.fac == G.L.bg) bgN = b.n;
    text(FN.uiSmall, V(tx, y + s(40) + nh), rgb(K_FADED), bgN);
    text(FN.uiCaps, V(tx, y + s(70) + nh), rgb(K_FADED), "Health");
    bar(V(tx, y + s(88) + nh), x + iw - tx, s(8), G.L.health, 0, 100, goodCol(G.L.health));
    ImGui::SetCursorScreenPos(V(tx, y + s(66) + nh)); ImGui::InvisibleButton("##hl", V(x + iw - tx, s(32)));
    tip(fmt("Health %.0f of 100. It falls faster with age; at nothing, you die. Rest at the Black Sea (Politburo tab) restores some.", G.L.health));
    y += s(144);
    // traits
    float tx2 = x;
    for (auto& id : G.L.traits) {
        const Trait* t = trait(id); if (!t) continue;
        ImVec2 z = tsize(FN.uiSmall, t->n);
        if (tx2 + z.x + s(12) > x + iw) { tx2 = x; y += s(24); }
        ImVec2 a = V(tx2, y), b = V(tx2 + z.x + s(12), y + s(20));
        rect(a, b, rgb(t->v > 0 ? 0xDCE8D2 : 0xF0D2CB), s(3));
        text(FN.uiSmall, V(tx2 + s(6), y + s(2)), rgb(t->v > 0 ? K_GOOD : K_BAD), t->n);
        ImGui::SetCursorScreenPos(a); ImGui::InvisibleButton(("##t" + id).c_str(), b - a); tip(t->n + ": " + t->d);
        tx2 = b.x + s(6);
    }
    y += s(34);
    line(V(x, y), V(x + iw, y), rgb(K_RULE)); y += s(10);
    struct G_ { Str n; double v; bool high; Str t; };
    double stab = stability(), auth = authority();
    std::vector<G_> gs = {
        {"Stability", stab, true, "Will the state hold? Built from morale, fear and prestige. Below 18 for six quarters and the Union starts to come apart."},
        {"Your authority", auth, true, "How firmly the Politburo backs you: each faction's support, weighted by its power. Below about 28, plots begin."},
        {"Morale", G.st["morale"], true, "How the people feel: food, goods, homes, health, glory; less fear, corruption and war."},
        {"Food", G.st["food"], true, "Grain for the people. Under 35 there are queues; under 22 there is famine and people die."},
        {"Fear", G.st["fear"], false, "How afraid people are of the state. It keeps order but chills morale and culture."},
        {"World tension", G.st["tension"], false, "How close the world is to war. Above 75 the West embargoes trade; near 100 the missiles may fly."},
    };
    for (auto& g : gs) {
        text(FN.label, V(x, y), rgb(K_INK), g.n);
        textR(FN.figure, V(x + iw, y - s(1)), goodCol(g.v, g.high), fnum(g.v));
        bar(V(x, y + s(24)), iw, s(6), g.v, 0, 100, goodCol(g.v, g.high));
        ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton(("##g" + g.n).c_str(), V(iw, s(32))); tip(g.t);
        y += s(40);
    }
    line(V(x, y), V(x + iw, y), rgb(K_RULE)); y += s(10);
    // the promises made to the last Congress
    const Congress& K = G.cong;
    if (!K.pr.empty()) {
        text(FN.label, V(x, y), rgb(K_INK), "Promises to the Party");
        textR(FN.uiSmall, V(x + iw, y + s(2)), rgb(K_FADED), fmt("judged %d", K.next / 4));
        ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton("##prom", V(iw, s(20)));
        tip("Made at the " + congressName(K.held) + fmt(" in %d. The ", K.at / 4) + congressName(K.num) + fmt(" will judge them in %d.", K.next / 4)
            + " Each kept brings political capital, prestige and goodwill; each broken costs you the support of those who wanted it.");
        y += s(24);
        for (auto& p : K.pr) {
            bool ok = promiseKept(p);
            double now = promiseNow(p);
            ImU32 col = ok ? rgb(K_GOOD) : rgb(K_BAD);
            DL->AddCircleFilled(V(x + s(6), y + s(9)), s(5), col);
            if (ok) textC(FN.uiSmall, V(x + s(6), y + s(8)), rgb(K_PAPER), "v");
            Str pt = promiseText(p);
            Str val = (p.id == "loyal") ? "" : (p.id == "union" || p.id == "bloc" || p.id == "peace") ? fmt("%.0f", now) : fmt("%.0f", now);
            text(FN.uiSmall, V(x + s(18), y), rgb(K_INK), pt, iw - s(48));
            if (!val.empty()) textR(FN.uiBold, V(x + iw, y), col, val);
            ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton(("##pr" + p.id).c_str(), V(iw, s(20)));
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsItemClicked()) { sfx("page"); goTo("tab:" + promiseWhere(p)); }
            tip(ok ? "On course. Click to go where it is decided." : "Not yet met. Click to go where it is decided.");
            y += s(22);
        }
        y += s(6); line(V(x, y), V(x + iw, y), rgb(K_RULE)); y += s(10);
    }
    // what now
    text(FN.label, V(x, y), rgb(K_INK), "What now"); y += s(24);
    auto ag = agenda();
    if (ag.empty()) text(FN.uiItalic, V(x, y), rgb(K_FADED), "Nothing urgent on your desk. End the quarter.", iw);
    for (size_t i = 0; i < ag.size(); i++) {
        auto& a = ag[i];
        float th = tsize(FN.uiSmall, a.text, iw - s(30)).y;
        if (y + th > o.y + h - s(12)) break;
        ImVec2 p0 = V(x - s(4), y - s(3)), p1 = V(x + iw + s(4), y + th + s(3));
        ImGui::SetCursorScreenPos(p0); bool hit = ImGui::InvisibleButton(fmt("##ag%d", (int)i).c_str(), p1 - p0);
        bool hov = ImGui::IsItemHovered();
        if (hov) { rect(p0, p1, rgb(0xF8EFD6), s(3)); ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }
        ImU32 col = a.level == 2 ? rgb(K_BAD) : a.level == 1 ? rgb(0xA0661A) : rgb(K_GOOD);
        if (a.level == 2) gfx::star(DL, V(x + s(6), y + s(8)), s(6), col);
        else DL->AddCircleFilled(V(x + s(6), y + s(8)), s(a.level == 1 ? 4.5f : 3.5f), col);
        text(FN.uiSmall, V(x + s(18), y), a.level == 0 ? rgb(K_INK) : col, a.text, iw - s(30));
        textR(FN.uiSmall, V(x + iw, y), rgb(hov ? K_RED : 0xB3A685), ">");
        tip(a.why + "\n\nClick to go there.");
        if (hit) { sfx("page"); goTo(a.go); }
        y += th + s(9);
    }
}

// ---------------------------------------------------------------------------- a country's file
void countryFile(ImVec2 o, float w, float h) {
    Country* c = C(U.sel); if (!c || c->hidden) { U.sel = "POL"; c = C(U.sel); }
    paper(o, V(o.x + w, o.y + h), K_CARD);
    float x = o.x + s(16), y = o.y + s(12), iw = w - s(32);
    rect(V(o.x, o.y), V(o.x + s(6), o.y + h), blocCol(c->b));
    y += text(FN.uiTitle, V(x, y), rgb(K_INK), c->n, iw);
    Str sub = blocName(c->b) + ", " + govName(c->g) + (c->a.empty() ? "" : " (" + c->a + ")") + fmt(". %.1f million people.", c->pop);
    y += text(FN.uiSmall, V(x, y + s(2)), rgb(K_FADED), sub, iw) + s(12);
    auto row = [&](const Str& n, double v, double lo, double hi, ImU32 col, bool ctr, const Str& t) {
        text(FN.label, V(x, y), rgb(K_INK), n);
        textR(FN.bar, V(x + iw, y + s(1)), rgb(K_INK), ctr ? signed_(v) : fnum(v));
        bar(V(x, y + s(23)), iw, s(5), v, lo, hi, col, ctr);
        ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton(("##cr" + n).c_str(), V(iw, s(30))); tip(t);
        y += s(34);
    };
    bool isRep = c->b == "ussr" && !c->core && c->hasNat, isSat = c->b == "sat";
    if (isSat) {
        row("Relations", c->r, -100, 100, c->r >= 0 ? rgb(0x3E7C47) : rgb(K_BAD), true, "What their government thinks of us, from -100 to 100.");
        row("Stability", c->stab, 0, 100, goodCol(c->stab), false, "How firmly their government holds power. Below 18, or in open revolt, it may fall.");
    }
    if (isRep || isSat) {
        // the road to the door, as a track of five steps
        text(FN.uiCaps, V(x, y), rgb(K_FADED), "Mood"); textR(FN.uiBold, V(x + iw, y - s(2)), unrestCol(c->unrest), moodName(*c)); y += s(20);
        float sw = (iw - s(8)) / 5;
        for (int k = 0; k < 5; k++) {
            ImVec2 a = V(x + k * (sw + s(2)), y), b = V(a.x + sw, y + s(8));
            rect(a, b, k <= c->unrest ? unrestCol(k) : rgb(0xDDD2B6), s(2));
            ImGui::SetCursorScreenPos(V(a.x, a.y - s(4))); ImGui::InvisibleButton(fmt("##ut%d", k).c_str(), V(sw, s(16)));
            { Country tmp; tmp.b = c->b; tmp.unrest = k; tip(moodName(tmp) + (k == 4 ? (isSat ? ": it will leave the bloc." : ": independence is next.") : "")); }
        }
        y += s(14);
        y += text(FN.uiSmall, V(x, y), rgb(K_INK), unrestText(*c), iw) + s(10);
        row(isSat ? "National feeling" : "Nationalism", c->nat, 0, 100, goodCol(c->nat, false), false, "The wish to be free of Moscow. It climbs when the republic's needs go unmet and old wrongs are remembered; fear and good times hold it down.\n\nRestless from 45, protests from 58, a popular front from 70, sovereignty from 82.");
        double ct = contentment(*c);
        row("Contentment", ct, 0, 100, goodCol(ct), false, "How well its needs are met, less its grievances. Under 50, nationalism grows.");
        if (c->griev >= 1) row("Grievance", c->griev, 0, 100, rgb(0x6E3B32), false, "The memory of what was done to it: famine, deportations, crackdowns, a governor sent from Moscow. Fades slowly; rehabilitation helps.");
        y += s(4);
        text(FN.uiCaps, V(x, y), rgb(K_FADED), "What the " + adjOf(c->id) + " people need"); y += s(20);
        for (auto& nw : needsOf(c->id)) {
            const NeedDef* nd = needDef(nw.first); if (!nd) continue;
            double v = c->need.count(nw.first) ? c->need.at(nw.first) : 50, to = needTarget(*c, nw.first);
            text(FN.label, V(x, y), rgb(K_INK), Str(nd->n) + (nw.second >= 1.2 ? "  *" : ""));
            Str arrow = std::fabs(to - v) >= 2 ? fmt("  >  %.0f", to) : "";
            float aw = tsize(FN.uiBold, arrow).x;
            if (!arrow.empty()) textR(FN.uiBold, V(x + iw, y + s(1)), to > v ? rgb(K_GOOD) : rgb(K_BAD), arrow);
            textR(FN.bar, V(x + iw - aw, y + s(1)), rgb(K_INK), fnum(v));
            bar(V(x, y + s(23)), iw, s(5), v, 0, 100, goodCol(v), false);
            ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton(("##nd" + nw.first).c_str(), V(iw, s(30)));
            tip(Str(nd->n) + (nw.second >= 1.2 ? " (what matters most here)" : "") + "\n\n" + nd->d + fmt("\n\nNow %.0f, heading for %.0f.", v, to));
            y += s(34);
        }
        if (isRep) {
            Str sec = c->cadre ? "First Secretary: a man sent from Moscow." : "First Secretary: one of their own.";
            y += text(FN.uiSmall, V(x, y), rgb(K_FADED), sec + fmt(" %.0f%% of its wealth reaches Moscow.", unrestRevenue(*c) * 100), iw) + s(6);
        } else y += text(FN.uiSmall, V(x, y), rgb(K_FADED), fmt("Its tribute to the bloc: %.1f bn rubles a quarter.", c->e * 0.22 * (c->stab / 60) * unrestRevenue(*c)), iw) + s(6);
        if (c->occ) { y += text(FN.uiBold, V(x, y), rgb(K_BAD), "Occupied by the enemy.", iw) + s(8); }
    }
    if (isRep) {
    } else if (c->b == "ussr") {
        row("Stability", c->stab, 0, 100, goodCol(c->stab), false, "How calm the republic is.");
        y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "The heart of the Union. Russia will not leave it.", iw) + s(8);
    } else {
        if (!isSat) {
            row("Relations", c->r, -100, 100, c->r >= 0 ? rgb(0x3E7C47) : rgb(K_BAD), true, "What their government thinks of us, from -100 to 100.");
            row("Stability", c->stab, 0, 100, goodCol(c->stab), false, "How firmly their government holds power. Unstable countries are open to revolutions and coups.");
        }
        row("Communists", c->red, 0, 100, rgb(K_RED), false, "The strength of the communist movement there. Over about 62, in an unstable country, revolution can break out.");
        row("Our network", c->net, 0, 100, rgb(0x4A3E8E), false, "Our agents there. Needed for intelligence operations. Decays slowly.");
        row("Military power", c->p, 0, 100, rgb(0x6A6358), false, "Their armed strength, as a war would test it.");
        if (false) row("National feeling", c->nat, 0, 100, goodCol(c->nat, false), false, "Resentment of Moscow. It erodes the satellite's stability.");
        if (c->trade) { y += text(FN.uiSmall, V(x, y), rgb(K_GOOD), fmt("Trade agreement: about %.2f bn $ a quarter.", c->e * 0.02 * lawMul("trade")), iw) + s(6); }
    }
    y += s(4);
    auto acts = countryActions(c->id);
    if (!acts.empty()) { text(FN.uiCaps, V(x, y), rgb(K_FADED), c->b == "ussr" ? "The republic" : "Diplomacy"); y += s(20); }
    for (auto& a : acts) {
        bool on = a.why.empty();
        Str lab = a.n + "   (" + costStr(a) + ")";
        if (button(("##ca" + a.id).c_str(), V(x, y), V(iw, s(30)), lab, 1, on, a.d + (on ? "" : "\n\n" + a.why))) {
            if (doCountry(a.id, c->id)) save();
        }
        y += s(34);
    }
    if (c->b != "ussr" && c->b != "sat") {
        y += s(6); text(FN.uiCaps, V(x, y), rgb(K_FADED), "Intelligence operations"); y += s(20);
        for (auto& op : SPY) {
            Str why = spyAvail(op.id, c->id); bool on = why.empty();
            Str lab = op.n + "   (" + costStr(op) + ")";
            Str t = op.d + (op.id == "coup" ? fmt("\n\nChance of success: %.0f%%.", coupChance(*c) * 100) : fmt("\n\nChance of exposure: %.0f%%.", spyExposure(*c, op.id) * 100));
            if (button(("##sp" + op.id).c_str(), V(x, y), V(iw, s(30)), lab, 1, on, t + (on ? "" : "\n\n" + why))) { Str r = spyOp(op.id, c->id); if (!r.empty()) { sfx("morse"); toast(r); save(); } }
            y += s(34);
        }
    }
}

// ---------------------------------------------------------------------------- the world map
// Real borders (mapdata.cpp), drawn as triangles; each piece is coloured by the country that holds it.
ImU32 lerpCol(unsigned a, unsigned b, double t) {
    t = std::max(0.0, std::min(1.0, t));
    auto ch = [&](int sh) { return (int)(((a >> sh) & 255) * (1 - t) + ((b >> sh) & 255) * t); };
    return rgb((unsigned)((ch(16) << 16) | (ch(8) << 8) | ch(0)));
}
struct PieceInfo { float x0, y0, x1, y1; };
const std::vector<PieceInfo>& pieceBoxes() {
    static std::vector<PieceInfo> v;
    if (v.empty())
        for (int i = 0; i < geo::NPIECES; i++) {
            auto& p = geo::PIECES[i]; PieceInfo b{1e9f, 1e9f, -1e9f, -1e9f};
            for (int k = p.v0; k < p.v0 + p.nv; k++) {
                float x = geo::VX[2 * k] / 65535.f * geo::MAP_W, y = geo::VX[2 * k + 1] / 65535.f * geo::MAP_H;
                b.x0 = std::min(b.x0, x); b.y0 = std::min(b.y0, y); b.x1 = std::max(b.x1, x); b.y1 = std::max(b.y1, y);
            }
            v.push_back(b);
        }
    return v;
}
int pieceIndex(const Str& id) {
    static std::map<Str,int> m;
    if (m.empty()) for (int i = 0; i < geo::NPIECES; i++) m[geo::PIECES[i].id] = i;
    auto i = m.find(id); return i == m.end() ? -1 : i->second;
}
static const char* OVERLAYS[] = {"Blocs", "Relations", "Communists", "Our network", "Stability", "Nationalism", "Contentment"};
static const char* OVERLAY_TIP[] = {
    "Who belongs to whom: the Union, its satellites and allies, the West, hostile regimes, the rest.",
    "What each government thinks of us, from -100 (red) to +100 (green).",
    "How strong the communists are. Above about 62, in an unstable country, there may be a revolution.",
    "Our agents abroad. Operations need a network.",
    "How firmly each government, or each republic, holds power.",
    "National feeling in our republics and satellites. In a republic, protests start at 58 and sovereignty at 82.",
    "How well each Soviet republic's own needs are met: bread, goods, work, its language, its faith, its land, self-rule, security."};
ImU32 overlayCol(const Country& c, int ov) {
    switch (ov) {
        case 1: if (c.b == "ussr") return rgb(K_USSR); return c.r >= 0 ? lerpCol(0xE6DCC2, 0x3E7C47, c.r / 100) : lerpCol(0xE6DCC2, 0xA8231B, -c.r / 100);
        case 2: if (c.b == "ussr") return rgb(K_USSR); return lerpCol(0xEDE3C9, 0x8E1114, (c.g == "communist" ? 100 : c.red) / 100);
        case 3: if (c.b == "ussr") return rgb(0x9C8F82); return lerpCol(0xEDE3C9, 0x3D2E7C, c.net / 70);
        case 4: return c.stab >= 50 ? lerpCol(0xE6DCC2, 0x3E7C47, (c.stab - 50) / 50) : lerpCol(0xE6DCC2, 0xA8231B, (50 - c.stab) / 50);
        case 5: if (!c.hasNat || (c.b != "ussr" && c.b != "sat")) return rgb(0xD8D0BC); return lerpCol(0xEDE3C9, 0xC2410C, c.nat / 90);
        case 6: { if (c.b != "ussr" || c.core || !c.hasNat) return rgb(c.b == "ussr" ? 0xB9A99A : 0xD8D0BC); double ct = contentment(c);
                  return ct >= 50 ? lerpCol(0xE6DCC2, 0x3E7C47, (ct - 50) / 25) : lerpCol(0xE6DCC2, 0xA8231B, (50 - ct) / 25); }
    }
    if (c.b == "ussr" && !c.core && c.hasNat && !c.occ) return unrestCol(c.unrest);
    if (c.occ) return rgb(0x6E3B32);
    return blocCol(c.b);
}
bool lightOn(ImU32 col) {   // whether text on this colour should be light
    int r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255;
    return r * 0.3 + g * 0.59 + b * 0.11 < 140;
}

void drawWorld(ImVec2 o, float w, float h) {
    auto& M = U.map;
    float base = w / geo::MAP_W;
    if (M.zoom <= 0) {   // first view: the map fills the height, centred between Germany and China
        M.zoom = std::max(1.0f, h / (geo::MAP_H * base));
        int a = pieceIndex("GER"), b = pieceIndex("CHN");
        M.cx = (geo::PIECES[a].lx + geo::PIECES[b].lx) / 2; M.cy = (geo::PIECES[a].ly + geo::PIECES[b].ly) / 2 - 0.02f;
    }
    float Z = base * M.zoom;
    auto clampView = [&] {
        float hw = w / 2 / Z, hh = h / 2 / Z;
        M.cx = geo::MAP_W > 2 * hw ? std::max(hw, std::min(geo::MAP_W - hw, M.cx)) : geo::MAP_W / 2;
        M.cy = geo::MAP_H > 2 * hh ? std::max(hh, std::min(geo::MAP_H - hh, M.cy)) : geo::MAP_H / 2;
    };
    clampView();
    ImVec2 mid = V(o.x + w / 2, o.y + h / 2);
    auto toS = [&](float x, float y) { return V(mid.x + (x - M.cx) * Z, mid.y + (y - M.cy) * Z); };
    auto vx = [&](int k) { return toS(geo::VX[2 * k] / 65535.f * geo::MAP_W, geo::VX[2 * k + 1] / 65535.f * geo::MAP_H); };

    // input: drag to move, wheel to zoom about the cursor, click to choose a country
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("##world", V(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(0, 4) || ImGui::IsMouseDragging(1, 2))) { M.cx -= io.MouseDelta.x / Z; M.cy -= io.MouseDelta.y / Z; M.dragged = true; }
    if (hov && io.MouseWheel != 0) {
        float mx = M.cx + (io.MousePos.x - mid.x) / Z, my = M.cy + (io.MousePos.y - mid.y) / Z;
        M.zoom = std::max(1.0f, std::min(12.0f, M.zoom * (io.MouseWheel > 0 ? 1.18f : 1 / 1.18f)));
        Z = base * M.zoom;
        M.cx = mx - (io.MousePos.x - mid.x) / Z; M.cy = my - (io.MousePos.y - mid.y) / Z;
    }
    clampView();

    // who holds each piece
    std::vector<Country*> owner(geo::NPIECES, nullptr);
    for (auto& c : G.C) if (!c.hidden) for (auto& p : c.pieces) { int i = pieceIndex(p); if (i >= 0) owner[i] = &c; }

    // what is under the mouse
    int hoverP = -1;
    if (hov) {
        float mx = M.cx + (io.MousePos.x - mid.x) / Z, my = M.cy + (io.MousePos.y - mid.y) / Z;
        auto& bx = pieceBoxes();
        auto P = [&](int k) { return V(geo::VX[2 * k] / 65535.f * geo::MAP_W, geo::VX[2 * k + 1] / 65535.f * geo::MAP_H); };
        for (int i = 0; i < geo::NPIECES && hoverP < 0; i++) {
            if (mx < bx[i].x0 || mx > bx[i].x1 || my < bx[i].y0 || my > bx[i].y1) continue;
            auto& p = geo::PIECES[i];
            for (int t = p.i0; t < p.i0 + p.ni; t += 3) {
                ImVec2 a = P(geo::IDX[t]), b = P(geo::IDX[t + 1]), c = P(geo::IDX[t + 2]);
                float d1 = (mx - b.x) * (a.y - b.y) - (a.x - b.x) * (my - b.y), d2 = (mx - c.x) * (b.y - c.y) - (b.x - c.x) * (my - c.y), d3 = (mx - a.x) * (c.y - a.y) - (c.x - a.x) * (my - a.y);
                bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
                if (!(neg && pos)) { hoverP = i; break; }
            }
        }
    }
    Country* hoverC = hoverP >= 0 ? owner[hoverP] : nullptr;
    if (hov && ImGui::IsMouseReleased(0) && !M.dragged && hoverC) { if (U.sel != hoverC->id) sfx("click"); U.sel = hoverC->id; }
    if (!ImGui::IsMouseDown(0) && !ImGui::IsMouseDown(1)) M.dragged = false;

    DL->PushClipRect(o, o + V(w, h), true);
    // the sea, with a faint graticule
    DL->AddRectFilledMultiColor(o, o + V(w, h), rgb(0xA9BEC0), rgb(0xA9BEC0), rgb(0x9DB3B6), rgb(0x9DB3B6));
    for (int i = 1; i < 36; i++) { ImVec2 a = toS(geo::MAP_W * i / 36, 0), b = toS(geo::MAP_W * i / 36, geo::MAP_H); line(a, b, IM_COL32(255, 255, 255, 18)); }
    for (int i = 1; i < 14; i++) { ImVec2 a = toS(0, geo::MAP_H * i / 14), b = toS(geo::MAP_W, geo::MAP_H * i / 14); line(a, b, IM_COL32(255, 255, 255, 18)); }

    auto fill = [&](int i, ImU32 col) {
        auto& p = geo::PIECES[i];
        DL->PrimReserve(p.ni, p.nv);
        ImVec2 uv = DL->_Data->TexUvWhitePixel;
        for (int k = p.v0; k < p.v0 + p.nv; k++) DL->PrimWriteVtx(vx(k), uv, col);
        unsigned base0 = DL->_VtxCurrentIdx - p.nv;
        for (int t = p.i0; t < p.i0 + p.ni; t++) DL->PrimWriteIdx((ImDrawIdx)(base0 + geo::IDX[t] - p.v0));
    };
    auto outline = [&](int i, ImU32 col, float th) {
        auto& p = geo::PIECES[i]; std::vector<ImVec2> pts;
        for (int r = p.r0; r < p.r0 + p.nr; r++) {
            int s0 = geo::RINGS[2 * r], n = geo::RINGS[2 * r + 1]; pts.clear();
            for (int k = 0; k < n; k++) pts.push_back(vx(s0 + k));
            DL->AddPolyline(pts.data(), n, col, ImDrawFlags_Closed, th);
        }
    };
    auto colOf = [&](int i) -> ImU32 {
        if (!owner[i]) return rgb(0xCFC7B1);
        ImU32 c = overlayCol(*owner[i], M.overlay);
        if (i == hoverP) { ImVec4 f = ImGui::ColorConvertU32ToFloat4(c); f.x = std::min(1.f, f.x * 1.12f + 0.05f); f.y = std::min(1.f, f.y * 1.12f + 0.05f); f.z = std::min(1.f, f.z * 1.12f + 0.05f); c = ImGui::ColorConvertFloat4ToU32(f); }
        return c;
    };
    float thin = std::max(0.6f, std::min(1.4f, 0.45f * M.zoom)) * S;
    for (int i = 0; i < geo::NPIECES; i++) fill(i, colOf(i));
    for (int i = 0; i < geo::NPIECES; i++) outline(i, owner[i] ? IM_COL32(52, 44, 38, 150) : IM_COL32(120, 110, 95, 110), thin);
    // the frontier of the Union in gold, and the chosen country: a thick line, then the land filled again over its inner half
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->b == "ussr") outline(i, rgb(K_GOLD), s(3.2f));
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->b == "ussr") { fill(i, colOf(i)); outline(i, IM_COL32(250, 226, 170, 170), thin * 1.25f); }
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->id == U.sel) outline(i, rgb(0xFFF3C4), s(4.5f));
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->id == U.sel) { fill(i, colOf(i)); outline(i, IM_COL32(52, 44, 38, 160), thin); }

    // names
    for (auto& c : G.C) {
        if (c.hidden || c.pieces.empty()) continue;
        int best = -1; for (auto& p : c.pieces) { int i = pieceIndex(p); if (i >= 0 && (best < 0 || geo::PIECES[i].mainArea > geo::PIECES[best].mainArea)) best = i; }
        if (best < 0) continue;
        auto& P = geo::PIECES[best];
        ImVec2 at = toS(P.lx, P.ly);
        float room = std::sqrt(P.mainArea) * Z * 1.5f;
        ImU32 bg = colOf(best); ImU32 fg = lightOn(bg) ? rgb(0xF7EEDB) : rgb(K_INK);
        if (c.id == "RUS") {
            Str t = "U N I O N   O F   S O V I E T   S O C I A L I S T   R E P U B L I C S";
            ImFont* f = tsize(FN.uiCaps, t).x < room * 1.1f ? FN.uiCaps : FN.uiSmall;
            if (tsize(f, t).x > room * 1.3f) t = "U  S  S  R";
            textC(f, at, rgb(0xF6D9A0), t);
            if (M.zoom > 1.6f) textC(FN.uiSmall, V(at.x, at.y + s(17)), rgb(0xF6D9A0), "Russia (RSFSR)");
        } else {
            ImFont* f = room > s(150) ? FN.label : FN.uiSmall;
            Str t = c.n;
            if (tsize(f, t).x > room) { f = FN.uiSmall; if (tsize(f, t).x > room) { if (tsize(FN.uiCaps, c.id).x < room * 1.6f && M.zoom > 1.3f) { f = FN.uiCaps; t = c.id; } else t.clear(); } }
            if (!t.empty()) textC(f, at, fg, t);
        }
        if (c.g == "communist" && c.b != "ussr") gfx::star(DL, V(at.x, at.y - s(13)), s(5), rgb(lightOn(bg) ? K_GOLD : K_RED));
        if (c.b == "ussr" && !c.core && c.unrest >= 2) {   // trouble in a republic
            bool small = room < s(60);
            ImVec2 m = small ? V(at.x, at.y) : V(at.x, at.y - s(15));
            DL->AddCircleFilled(m, small ? s(4.5f) : s(7), c.unrest >= 4 ? rgb(K_GOLD) : rgb(K_BLACK));
            if (!small) textC(FN.uiCaps, V(m.x, m.y - s(0.5f)), c.unrest >= 4 ? rgb(K_REDDK) : rgb(K_GOLD), c.unrest >= 4 ? "!!" : "!");
        }
        for (auto& wr : G.wars) if (wr.foe == c.id) icon("war", V(at.x + s(22), at.y - s(14)), s(8), rgb(K_BLACK));
        if (c.trade && M.overlay == 0) DL->AddCircleFilled(V(at.x - s(20), at.y - s(13)), s(3.5f), rgb(K_GOLD));
    }

    // the legend
    {
        float lx = o.x + s(10), ly = o.y + h - s(30);
        rect(V(lx - s(4), ly - s(6)), V(o.x + w - s(10), ly + s(22)), IM_COL32(245, 238, 220, 215), s(3));
        if (M.overlay == 0) {
            for (auto b : {"ussr", "sat", "ally", "neutral", "west", "axis"}) {
                rect(V(lx, ly), V(lx + s(14), ly + s(14)), blocCol(b)); frame_(V(lx, ly), V(lx + s(14), ly + s(14)), rgb(K_INK), 1);
                Str n = blocName(b); text(FN.uiSmall, V(lx + s(18), ly - s(1)), rgb(K_INK), n); lx += s(28) + tsize(FN.uiSmall, n).x;
            }
            DL->AddCircleFilled(V(lx + s(6), ly + s(7)), s(3.5f), rgb(K_GOLD)); text(FN.uiSmall, V(lx + s(14), ly - s(1)), rgb(K_INK), "trade agreement"); lx += s(130);
            for (int k = 0; k < 5; k++) rect(V(lx + k * s(9), ly), V(lx + k * s(9) + s(8), ly + s(14)), unrestCol(k));
            text(FN.uiSmall, V(lx + s(50), ly - s(1)), rgb(K_INK), "republics: loyal to sovereign");
        } else {
            bool two = M.overlay == 1 || M.overlay == 4 || M.overlay == 6;
            unsigned lo = two ? 0xA8231B : 0xEDE3C9, md = 0xE6DCC2;
            unsigned hi = two ? 0x3E7C47 : M.overlay == 2 ? 0x8E1114 : M.overlay == 3 ? 0x3D2E7C : 0xC2410C;
            float gw = s(220);
            for (int k = 0; k < 44; k++) {
                double t = k / 43.0;
                ImU32 col = two ? (t < 0.5 ? lerpCol(lo, md, t * 2) : lerpCol(md, hi, (t - 0.5) * 2)) : lerpCol(lo, hi, t);
                rect(V(lx + gw * k / 44, ly), V(lx + gw * (k + 1) / 44 + 1, ly + s(14)), col);
            }
            const char* L0[] = {"", "hostile", "none", "none", "shaky", "calm", "angry"}; const char* L1[] = {"", "friendly", "strong", "deep", "firm", "seething", "content"};
            text(FN.uiSmall, V(lx + gw + s(8), ly - s(1)), rgb(K_INK), Str(L0[M.overlay]) + "  to  " + L1[M.overlay]);
            text(FN.uiItalic, V(lx + gw + s(140), ly - s(1)), rgb(K_FADED), OVERLAY_TIP[M.overlay], w - gw - s(170));
        }
    }
    DL->PopClipRect();

    // overlays and zoom
    float bx = o.x + s(10), by = o.y + s(10);
    for (int i = 0; i < 7; i++) {
        float bw = tsize(FN.uiCaps, OVERLAYS[i]).x + s(18);
        if (button(fmt("##ov%d", i).c_str(), V(bx, by), V(bw, s(26)), OVERLAYS[i], M.overlay == i ? 0 : 1, true, OVERLAY_TIP[i], FN.uiCaps)) M.overlay = i;
        bx += bw + s(4);
    }
    float zx = o.x + w - s(10);
    if (button("##zw", V(zx - s(64), by), V(s(64), s(26)), "World", 1, true, "See the whole world", FN.uiCaps)) M.zoom = 1;
    if (button("##zo", V(zx - s(98), by), V(s(30), s(26)), "-", 1, M.zoom > 1, "Zoom out (mouse wheel)", FN.btn)) M.zoom = std::max(1.0f, M.zoom / 1.4f);
    if (button("##zi", V(zx - s(132), by), V(s(30), s(26)), "+", 1, M.zoom < 12, "Zoom in (mouse wheel). Drag to move the map.", FN.btn)) M.zoom = std::min(12.0f, M.zoom * 1.4f);

    // the tooltip
    if (hoverP >= 0 && !M.dragged) {
        ImGui::BeginTooltip();
        if (!hoverC) {
            ImGui::PushFont(FN.uiBold); ImGui::TextUnformatted(*geo::PIECES[hoverP].name ? geo::PIECES[hoverP].name : "Outside the game"); ImGui::PopFont();
            ImGui::TextDisabled("Not in play.");
        } else {
            Country* c = hoverC;
            ImGui::PushFont(FN.uiBold); ImGui::TextUnformatted(c->n.c_str()); ImGui::PopFont();
            Str region = geo::PIECES[hoverP].name;
            if (c->pieces.size() > 1 && region != c->n) ImGui::TextDisabled("%s", region.c_str());
            ImGui::Text("%s, %s%s", blocName(c->b).c_str(), govName(c->g).c_str(), c->a.empty() ? "" : (" (" + c->a + ")").c_str());
            if (c->b == "ussr" && !c->core && c->hasNat) {
                ImGui::Text("%.1f million people. %s. Nationalism %.0f, contentment %.0f.%s", c->pop, unrestName(c->unrest).c_str(), c->nat, contentment(*c), c->occ ? " Occupied by the enemy." : "");
                Str w = worstNeed(*c); if (const NeedDef* nd = needDef(w)) ImGui::TextDisabled("Most lacking: %s (%.0f)", nd->n.c_str(), c->need.count(w) ? c->need.at(w) : 50.0);
            } else if (c->b == "ussr") ImGui::Text("%.1f million people.%s", c->pop, c->occ ? " Occupied by the enemy." : "");
            else ImGui::Text("Relations %+.0f. Stability %.0f. Communists %.0f. Our network %.0f.", c->r, c->stab, c->red, c->net);
            for (auto& wr : G.wars) if (wr.foe == c->id) ImGui::TextColored(gfx::rgb4(K_BAD), "At war with us: %s", wr.n.c_str());
            ImGui::TextDisabled("Click for its file.");
        }
        ImGui::EndTooltip();
    }
}

void tabMap(ImVec2 o, float w, float h) {
    float fw = s(350);
    drawWorld(o, w - fw - s(12), h);
    ImGui::SetCursorScreenPos(V(o.x + w - fw, o.y));
    ImGui::BeginChild("##cfile", V(fw, h), 0);
    ImDrawList* keep = DL; DL = ImGui::GetWindowDrawList();
    ImVec2 co = ImGui::GetCursorScreenPos();
    countryFile(co, fw - s(16), s(1100));
    ImGui::SetCursorScreenPos(co); ImGui::Dummy(V(fw - s(16), s(1100)));
    DL = keep;
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------- the republics, one by one
void republicCard(ImVec2 p, float w, float h, Country& c) {
    bool sel = U.sel == c.id;
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton(("##rc" + c.id).c_str(), V(w, h))) { U.sel = c.id; sfx("click"); }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    bool hov = ImGui::IsItemHovered();
    rect(p, p + V(w, h), rgb(sel ? 0xFFF8E6 : hov ? 0xFBF4E2 : K_CARD), s(3));
    frame_(p, p + V(w, h), rgb(sel ? K_RED : hov ? 0xC9A26A : K_RULE), sel ? s(2) : 1, s(3));
    rect(p, V(p.x + s(6), p.y + h), unrestCol(c.unrest), s(2));
    float x = p.x + s(16), y = p.y + s(8), iw = w - s(28);
    text(FN.uiBold, V(x, y), rgb(K_INK), c.n);
    textR(FN.uiCaps, V(x + iw, y + s(2)), unrestCol(c.unrest), c.occ ? Str("Occupied") : moodName(c));
    y += s(22);
    text(FN.uiSmall, V(x, y), rgb(K_FADED), fmt("%s.  %.1f million.  %s", capitalOf(c.id).c_str(), c.pop, c.b == "sat" ? fmt("Relations %+.0f", c.r).c_str() : c.cadre ? "Ruled from Moscow" : "Ruled by its own"));
    y += s(22);
    double ct = contentment(c);
    float hw = (iw - s(12)) / 2;
    text(FN.uiSmall, V(x, y), rgb(K_INK), "Nationalism"); textR(FN.uiBold, V(x + hw, y), rgb(K_INK), fnum(c.nat));
    bar(V(x, y + s(18)), hw, s(5), c.nat, 0, 100, goodCol(c.nat, false));
    text(FN.uiSmall, V(x + hw + s(12), y), rgb(K_INK), "Contentment"); textR(FN.uiBold, V(x + iw, y), rgb(K_INK), fnum(ct));
    bar(V(x + hw + s(12), y + s(18)), hw, s(5), ct, 0, 100, goodCol(ct));
    y += s(32);
    auto ns = needsOf(c.id); float nw = (iw - s(16)) / 3;
    for (size_t k = 0; k < ns.size() && k < 3; k++) {
        const NeedDef* nd = needDef(ns[k].first); if (!nd) continue;
        double v = c.need.count(ns[k].first) ? c.need.at(ns[k].first) : 50;
        float nx = x + k * (nw + s(8));
        Str lab = nd->n; if (tsize(FN.uiSmall, lab).x > nw - s(24)) lab = lab.substr(0, lab.find(' '));
        text(FN.uiSmall, V(nx, y), rgb(v < 35 ? K_BAD : K_FADED), lab); textR(FN.uiSmall, V(nx + nw, y), rgb(K_INK), fnum(v));
        bar(V(nx, y + s(18)), nw, s(4), v, 0, 100, goodCol(v));
    }
}
void tabRepublics(ImVec2 o, float w, float h) {
    float fw = s(350), lw = w - fw - s(16);
    std::vector<Country*> rs; for (auto c : ssrs()) if (!c->core && c->hasNat) rs.push_back(c);
    std::stable_sort(rs.begin(), rs.end(), [](Country* a, Country* b) { return a->unrest != b->unrest ? a->unrest > b->unrest : a->nat > b->nat; });
    if (!rs.empty() && (!C(U.sel) || (C(U.sel)->b != "ussr" && C(U.sel)->b != "sat") || C(U.sel)->core)) U.sel = rs[0]->id;
    int cnt[5] = {0, 0, 0, 0, 0}; for (auto c : rs) cnt[std::max(0, std::min(4, c->unrest))]++;
    float x = o.x, y = o.y;
    text(FN.uiTitle, V(x, y), rgb(K_INK), fmt("The %d republics of the Union", (int)rs.size() + 1)); y += s(28);
    Str sum = "Russia and ";
    sum += fmt("%d others", (int)rs.size());
    const char* W[] = {"loyal", "restless", "protesting", "with a popular front", "sovereign"};
    for (int k = 0; k < 5; k++) if (cnt[k]) sum += fmt(k == 0 ? ": %d %s" : ", %d %s", cnt[k], W[k]);
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), sum + ". Each has its own needs; unmet needs and old wrongs feed nationalism, and nationalism leads, step by step, to the door. Click a republic for its file.", lw) + s(12);
    ImGui::SetCursorScreenPos(V(x, y));
    ImGui::BeginChild("##reps", V(lw, o.y + h - y), 0);
    ImDrawList* keep = DL; DL = ImGui::GetWindowDrawList();
    ImVec2 co = ImGui::GetCursorScreenPos();
    float cw = (lw - s(30)) / 2, ch = s(130);
    for (size_t i = 0; i < rs.size(); i++) republicCard(V(co.x + (i % 2) * (cw + s(10)), co.y + (i / 2) * (ch + s(10))), cw, ch, *rs[i]);
    if (rs.empty()) text(FN.uiItalic, co, rgb(K_FADED), "Only Russia is left.");
    float yy = co.y + ((rs.size() + 1) / 2) * (ch + s(10)) + s(10);
    auto ss = sats();
    std::stable_sort(ss.begin(), ss.end(), [](Country* a, Country* b) { return a->unrest != b->unrest ? a->unrest > b->unrest : a->nat > b->nat; });
    if (!ss.empty()) {
        text(FN.uiTitle, V(co.x, yy), rgb(K_INK), "The socialist bloc"); yy += s(28);
        yy += text(FN.uiSmall, V(co.x, yy), rgb(K_FADED), "Our satellites have needs of their own. Meet them with influence and money, or hold them with tanks.", lw - s(30)) + s(10);
        for (size_t i = 0; i < ss.size(); i++) republicCard(V(co.x + (i % 2) * (cw + s(10)), yy + (i / 2) * (ch + s(10))), cw, ch, *ss[i]);
        yy += ((ss.size() + 1) / 2) * (ch + s(10));
    }
    ImGui::SetCursorScreenPos(co); ImGui::Dummy(V(lw - s(20), yy - co.y));
    DL = keep;
    ImGui::EndChild();
    ImGui::SetCursorScreenPos(V(o.x + w - fw, o.y));
    ImGui::BeginChild("##rfile", V(fw, h), 0);
    keep = DL; DL = ImGui::GetWindowDrawList();
    co = ImGui::GetCursorScreenPos();
    countryFile(co, fw - s(16), s(1100));
    ImGui::SetCursorScreenPos(co); ImGui::Dummy(V(fw - s(16), s(1100)));
    DL = keep;
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------- tabs
float chart(ImVec2 p, float w, float h, const Str& title, std::function<float(const Hist&)> f, ImU32 col, float lo, float hi) {
    text(FN.uiCaps, p, rgb(K_FADED), title);
    ImVec2 a = V(p.x, p.y + s(20)), b = V(p.x + w, p.y + h);
    rect(a, b, rgb(0xF8F2E2)); frame_(a, b, rgb(K_RULE));
    auto& H = G.hist;
    if (H.size() >= 2) {
        if (hi <= lo) { lo = 1e9f; hi = -1e9f; for (auto& x : H) { lo = std::min(lo, f(x)); hi = std::max(hi, f(x)); } float pad = (hi - lo) * 0.1f + 1; lo -= pad; hi += pad; if (lo < 0) lo = 0; }
        std::vector<ImVec2> pts;
        for (size_t i = 0; i < H.size(); i++) pts.push_back(V(a.x + (b.x - a.x) * i / (H.size() - 1), b.y - (b.y - a.y) * (f(H[i]) - lo) / (hi - lo)));
        DL->AddPolyline(pts.data(), (int)pts.size(), col, 0, s(2));
        text(FN.uiSmall, V(a.x + s(4), a.y + s(2)), rgb(K_FADED), dateStr(H.front().t).substr(dateStr(H.front().t).size() - 4));
        textR(FN.uiSmall, V(b.x - s(4), a.y + s(2)), rgb(K_INK), fnum(f(H.back()), hi - lo < 20 ? 1 : 0));
    } else text(FN.uiItalic, V(a.x + s(8), a.y + s(8)), rgb(K_FADED), "The record begins next quarter.");
    return h;
}

void tabUnion(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    struct T { const char* k; Str n; bool high; Str t; };
    std::vector<T> ts = {
        {"industry","Industry",true,"Heavy industry: steel, coal, machines. The base of revenue and of the army. Grows with its share of the budget, faster under the Five-Year Plans."},
        {"agri","Agriculture",true,"The farms. Feeds the people: food depends on it, the harvest and the size of the population."},
        {"infra","Infrastructure",true,"Railways, roads, power stations. Helps industry, farming and goods reach people."},
        {"tech","Technology",true,"Science and know-how. Raises the army's quality and unlocks great projects. Grows with science spending; can be stolen."},
        {"consumer","Consumer goods",true,"What is in the shops and the housing people live in. The biggest part of morale."},
        {"welfare","Welfare",true,"Hospitals, pensions, schools. Morale, culture, and a healthy population."},
        {"army","Army",true,"The size and readiness of the armed forces. Set by the military budget and industry."},
        {"culture","Culture",true,"Film, books, theatre, sport. Morale at home and influence abroad."},
        {"prestige","Prestige",true,"The Union's standing in the world: victories, satellites, space, the bomb, a strong industry."},
        {"intel","Intelligence",true,"Foreign intelligence: how well our spies abroad work. Set by the security budget."},
        {"counter","Counter-intelligence",true,"How well we catch foreign spies and moles."},
        {"corrupt","Corruption",false,"Bribes, theft, blat. Eats revenue; above 40 it eats morale too. Fear and anti-corruption drives push it down."},
    };
    float cw = (w - s(30)) / 4, ch = s(64);
    for (size_t i = 0; i < ts.size(); i++) {
        float cx = x + (i % 4) * (cw + s(10)), cy = y + (i / 4) * (ch + s(10));
        rect(V(cx, cy), V(cx + cw, cy + ch), rgb(0xF8F2E2), s(3)); frame_(V(cx, cy), V(cx + cw, cy + ch), rgb(0xD8CBAA), 1, s(3));
        double v = G.st[ts[i].k];
        text(FN.label, V(cx + s(10), cy + s(6)), rgb(K_INK), ts[i].n);
        textR(FN.uiBig, V(cx + cw - s(10), cy + s(2)), goodCol(v, ts[i].high), fnum(v));
        if (G.report.on && G.report.before.count(ts[i].k)) {
            double d = v - G.report.before[ts[i].k];
            if (std::fabs(d) >= 0.05) text(FN.uiSmall, V(cx + s(10), cy + s(28)), rgb((d > 0) == ts[i].high ? K_GOOD : K_BAD), signed_(d, 1) + " last quarter");
        }
        bar(V(cx + s(10), cy + ch - s(12)), cw - s(20), s(5), v, 0, 100, goodCol(v, ts[i].high));
        ImGui::SetCursorScreenPos(V(cx, cy)); ImGui::InvisibleButton(fmt("##st%d", (int)i).c_str(), V(cw, ch)); tip(ts[i].t);
    }
    y += 3 * (ch + s(10)) + s(8);
    // the people, in figures
    double pop = ussrPop();
    Str figs = fmt("Population %.1f million in %d republics.   Satellites: %d.   Allies: %d.   Nuclear weapons: %s.   In space: %s.",
                   pop, (int)ssrs().size(), (int)sats().size(), (int)allies().size(),
                   G.st["nuclear"] >= 3 ? "missiles" : G.st["nuclear"] >= 2 ? "hydrogen bombs" : G.st["nuclear"] >= 1 ? "atomic bombs" : "none",
                   G.st["space"] >= 3 ? "on the Moon" : G.st["space"] >= 2 ? "cosmonauts" : G.st["space"] >= 1 ? "satellites" : "not yet");
    y += text(FN.ui, V(x, y), rgb(K_INK), figs, w) + s(12);
    float cw2 = (w - s(30)) / 4;
    chart(V(x, y), cw2, s(130), "Revenue (bn rub)", [](const Hist& h) { return h.rev; }, rgb(K_RED), 0, -1);
    chart(V(x + cw2 + s(10), y), cw2, s(130), "Population (millions)", [](const Hist& h) { return h.pop; }, rgb(0x46658C), 0, -1);
    chart(V(x + 2 * (cw2 + s(10)), y), cw2, s(130), "Morale", [](const Hist& h) { return h.mor; }, rgb(0x3E7C47), 0, 100);
    chart(V(x + 3 * (cw2 + s(10)), y), cw2, s(130), "Stability", [](const Hist& h) { return h.stab; }, rgb(0xC08B2C), 0, 100);
    y += s(146);
    // the last quarter
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "Last quarter"); y += s(20);
    if (G.report.on) {
        Str r = fmt("Revenue %.0f bn rubles. Hard currency earned %.2f bn $. Treasury %+.0f bn. Population %+.2f million.", G.report.rev, G.report.earned, G.rub - G.report.rub0, G.report.pop1 - G.report.pop0);
        y += text(FN.ui, V(x, y), rgb(K_INK), r, w) + s(4);
        for (auto& n : G.report.notes) y += text(FN.ui, V(x, y), rgb(K_BAD), n, w) + s(4);
    } else y += text(FN.uiItalic, V(x, y), rgb(K_FADED), "Your first quarter in office. Set the budget, look at the laws, then end the quarter.", w) + s(4);
    y += s(10);
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "Recent events"); y += s(20);
    int n = 0;
    for (auto& l : G.log) {
        if (n++ >= 8) break;
        text(FN.uiSmall, V(x, y + s(2)), rgb(K_FADED), dateStr(l.t));
        y += text(FN.ui, V(x + s(110), y), rgb(l.k == "bad" ? K_BAD : l.k == "good" ? K_GOOD : K_INK), l.txt, w - s(110)) + s(4);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y + s(10)));
}

// the Five-Year Plan: drafting one, or the one in force
float planPanel(ImVec2 o, float w) {
    float x = o.x + s(14), y = o.y + s(12), iw = w - s(28);
    float h0 = y;
    const Plan& P = G.plan;
    ImDrawListSplitter sp; sp.Split(DL, 2); sp.SetCurrentChannel(DL, 1);
    if (P.on) {
        auto pp = std::find_if(PLAN_PRIOS.begin(), PLAN_PRIOS.end(), [&](const PlanPrio& q) { return q.id == P.prio; });
        int len = P.amb == 2 ? 16 : 20, left = len - (G.t - P.start);
        text(FN.uiTitle, V(x, y), rgb(K_INK), planName(P.num));
        textR(FN.uiSmall, V(x + iw, y + s(4)), rgb(K_FADED), fmt("%d-%d  |  %s  |  %d quarters left", P.start / 4, (P.start + len) / 4, PLAN_AMB[P.amb], left));
        y += s(28);
        if (pp != PLAN_PRIOS.end()) y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "Priority: " + pp->n + ". " + pp->d, iw) + s(8);
        float gx = x;
        float gw = (iw - s(20)) / std::max<size_t>(1, P.goal.size() + 1);
        for (auto& g : P.goal) {
            double b = P.base.at(g.first), now = G.st[g.first], f = clamp((now - b) / std::max(0.5, g.second - b) * 100, 0, 120);
            text(FN.label, V(gx, y), rgb(K_INK), statName(g.first));
            textR(FN.uiSmall, V(gx + gw - s(10), y + s(3)), rgb(K_FADED), fmt("%.0f  >  %.0f   (now %.0f)", b, g.second, now));
            bar(V(gx, y + s(24)), gw - s(10), s(8), f, 0, 100, f >= 90 ? rgb(0x3E7C47) : f >= 60 ? rgb(0xC08B2C) : rgb(K_BAD));
            gx += gw + s(10);
        }
        double sc = planScore() * 100;
        text(FN.label, V(gx, y), rgb(K_INK), "Fulfilled so far");
        textR(FN.figure, V(gx + gw, y - s(2)), sc >= 90 ? rgb(K_GOOD) : sc >= 60 ? rgb(0xC08B2C) : rgb(K_BAD), fmt("%.0f%%", std::max(0.0, sc)));
        y += s(44);
        y += text(FN.uiItalic, V(x, y), rgb(K_FADED), "Fulfil 90% and the Party rewards you; under 60% and the plan has failed. Move the budget towards the plan's targets. The main target counts double.", iw) + s(4);
    } else if (!planEconomy()) {
        text(FN.uiTitle, V(x, y), rgb(K_INK), "No Five-Year Plan"); y += s(28);
        y += text(FN.ui, V(x, y), rgb(K_INK), "Under " + Str(law("econ") ? law("econ")->n : "this system") + " there is no central plan: the market and the peasants decide. Adopt the Five-Year Plans (Policy, Economic system) and Gosplan will set targets for the whole country.", iw) + s(4);
        if (!P.lastResult.empty()) y += text(FN.uiSmall, V(x, y), rgb(K_FADED), P.lastResult, iw) + s(4);
    } else {
        text(FN.uiTitle, V(x, y), rgb(K_INK), "Gosplan awaits the " + planName(P.num + 1));
        y += s(28);
        y += text(FN.uiSmall, V(x, y), rgb(K_FADED), (P.lastResult.empty() ? Str("") : P.lastResult + " ") + "Choose what comes first and how hard to drive the country. The plan speeds up its priority; you must still fund it.", iw) + s(8);
        static int prio = 0, amb = 1;
        float bx = x;
        for (int i = 0; i < (int)PLAN_PRIOS.size(); i++) {
            auto& pp = PLAN_PRIOS[i]; float bw = tsize(FN.uiCaps, pp.n).x + s(24);
            Str t = pp.d + "\n\nTargets:"; for (auto& g : pp.goals) t += fmt("\n  %s +%.0f", statName(g.first).c_str(), g.second * (amb == 0 ? 0.5 : amb == 1 ? 0.8 : 1.15));
            if (button(fmt("##pp%d", i).c_str(), V(bx, y), V(bw, s(30)), pp.n, prio == i ? 0 : 1, true, t, FN.uiCaps)) prio = i;
            bx += bw + s(6);
        }
        y += s(38); bx = x;
        static const char* AMBT[] = {"Modest targets. The people breathe a little easier. Smaller rewards.",
                                     "Ambitious but possible.",
                                     "'The Five-Year Plan in Four Years!' Bigger targets, a shorter plan, the priority sectors driven hard: morale suffers and the reports get padded. Fulfil it and you are a giant; fail and heads roll."};
        for (int i = 0; i < 3; i++) {
            float bw = tsize(FN.uiCaps, PLAN_AMB[i]).x + s(24);
            if (button(fmt("##pa%d", i).c_str(), V(bx, y), V(bw, s(30)), PLAN_AMB[i], amb == i ? 0 : 1, true, AMBT[i], FN.uiCaps)) amb = i;
            bx += bw + s(6);
        }
        if (button("##adopt", V(x + iw - s(200), y), V(s(200), s(30)), "Adopt the plan", 2, true, "", FN.uiCaps)) { adoptPlan(PLAN_PRIOS[prio].id, amb); sfx("stamp"); save(); }
        y += s(40);
    }
    float h = y - h0 + s(14);
    sp.SetCurrentChannel(DL, 0);
    rect(o, V(o.x + w, o.y + h), rgb(P.on ? 0xF6EEDA : 0xF3E9D2), s(4)); frame_(o, V(o.x + w, o.y + h), rgb(P.on ? K_RED : K_RULE), P.on ? s(2) : 1, s(4));
    sp.Merge(DL);
    return h;
}

void tabEconomy(ImVec2 o, float w) {
    float y0 = o.y + planPanel(o, w) + s(18);
    float x = o.x, y = y0, lw = w * 0.52f;
    text(FN.uiTitle, V(x, y), rgb(K_INK), "The budget"); y += s(28);
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), fmt("How this quarter's revenue of %.0f bn rubles is shared out. Each sector moves towards the level its share can hold: the arrow shows where it is heading.", revenue()), lw) + s(10);
    for (auto& b : BUDGET) {
        text(FN.label, V(x, y), rgb(K_INK), b.n);
        Str st = outlookStat(b.id);
        if (!st.empty()) {
            double now = G.st[st], to = outlook(b.id);
            Str a = fmt("%s %.0f", statName(st).c_str(), now), arrow = fmt("  >  %.0f", to);
            float aw = tsize(FN.uiBold, arrow).x;
            textR(FN.uiBold, V(x + lw, y + s(2)), to > now + 1 ? rgb(K_GOOD) : to < now - 1 ? rgb(K_BAD) : rgb(K_FADED), arrow);
            textR(FN.uiSmall, V(x + lw - aw, y + s(3)), rgb(K_FADED), a);
        } else textR(FN.uiSmall, V(x + lw, y + s(3)), rgb(K_FADED), fmt("%.1f bn rubles a quarter to the treasury", revenue() * G.budget[b.id] / 100));
        ImGui::SetCursorScreenPos(V(x, y + s(24)));
        int v = (int)G.budget[b.id];
        ImGui::PushID(b.id.c_str()); ImGui::SetNextItemWidth(lw); ImGui::PushFont(FN.bar);
        if (ImGui::SliderInt("##b", &v, 0, 60, "%d%%")) setBudget(b.id, v);
        ImGui::PopFont(); ImGui::PopID();
        tip(b.d + (st.empty() ? "" : fmt(".\n\nAt this share, %s settles near %.0f (now %.0f).", statName(st).c_str(), outlook(b.id), G.st[st])));
        y += s(62);
    }
    // trade
    float rx = o.x + lw + s(40), rw = w - lw - s(40), ry = y0;
    text(FN.uiTitle, V(rx, ry), rgb(K_INK), "Trade"); ry += s(28);
    ry += text(FN.uiSmall, V(rx, ry), rgb(K_FADED), "Exports earn hard currency; trade agreements (on the map) open markets and earn on their own. "
              + Str(embargo() ? "The West has an embargo while world tension is over 75." : ""), rw) + s(10);
    for (auto& e : EXPORTS) {
        bool ok = e.req();
        int lv = (int)G.exp[e.id];
        text(FN.label, V(rx, ry), rgb(ok ? K_INK : K_FADED), e.n);
        ImGui::SetCursorScreenPos(V(rx, ry)); ImGui::InvisibleButton(("##ex" + e.id).c_str(), V(rw * 0.4f, s(26))); tip(e.d + (ok ? "" : "\n\nNeeds " + e.rq));
        float bx = rx + rw * 0.42f, sw = std::min(s(66), (rw * 0.58f) / 4);
        for (int l = 0; l <= 3; l++) {
            static const char* L[] = {"None", "Some", "Much", "All out"};
            if (button(fmt("##e%s%d", e.id.c_str(), l).c_str(), V(bx + l * sw, ry), V(sw - s(4), s(26)), L[l], lv == l ? 0 : 1, ok, ok ? fmt("Earns about %.2f bn $ a quarter", l * exportEarn(e)) : "Needs " + e.rq, FN.uiCaps)) G.exp[e.id] = l;
        }
        ry += s(34);
    }
    ry += s(10);
    text(FN.uiCaps, V(rx, ry), rgb(K_FADED), fmt("Buy abroad   (you have %.1f bn $)", G.hard)); ry += s(22);
    for (auto& i : IMPORTS) {
        Str why = importAvail(i);
        if (button(("##im" + i.id).c_str(), V(rx, ry), V(rw, s(30)), fmt("%s   (%.1f bn $)", i.n.c_str(), i.hard), 1, why.empty(), i.d + (why.empty() ? "" : "\n\n" + why))) { if (doImport(i.id)) save(); }
        ry += s(34);
    }
    ry += s(10);
    text(FN.uiCaps, V(rx, ry), rgb(K_FADED), "Trade agreements"); ry += s(22);
    auto tr = list([](const Country& c) { return c.trade; });
    if (tr.empty()) ry += text(FN.uiItalic, V(rx, ry), rgb(K_FADED), "None. Sign them on the map, with countries whose relations with us are 15 or better.", rw) + s(4);
    for (auto c : tr) { text(FN.ui, V(rx, ry), rgb(K_INK), c->n); textR(FN.ui, V(rx + rw, ry), rgb(K_GOOD), fmt("%.2f bn $", c->e * 0.02 * lawMul("trade"))); ry += s(22); }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, std::max(y, ry) - o.y + s(10)));
}

// policy: the laws in force, and the campaigns
void lawsView(float x, float& y, float w) {
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "Each law is a real Soviet policy and shapes the country every quarter. Changing one costs political capital, and an area of law cannot change again within the year. Point at a law for its history, its effects and how the factions feel.", w) + s(10);
    Str grp;
    float lab = s(170);
    for (auto& L : LAWS) {
        if (L.grp != grp) {
            grp = L.grp; y += s(6);
            text(FN.uiTitle, V(x, y), rgb(K_RED), grp); y += s(26);
            line(V(x, y), V(x + w, y), rgb(K_RULE)); y += s(8);
        }
        text(FN.label, V(x, y + s(6)), rgb(K_INK), L.n);
        float bx = x + lab, rowY = y;
        for (auto& op : L.o) {
            Str why = lawAvail(L.id, op.id);
            bool cur = G.laws[L.id] == op.id, can = why.empty();
            float bw = tsize(FN.uiCaps, op.n).x + s(26);
            if (bx + bw > x + w) { bx = x + lab; y += s(42); }
            ImVec2 p = V(bx, y), z = V(bw, s(30));
            if (cur) {
                ImGui::SetCursorScreenPos(p); ImGui::InvisibleButton(("##l" + L.id + op.id).c_str(), z);
                rect(p, p + z, rgb(K_RED), s(3)); textC(FN.uiCaps, p + z * 0.5f, rgb(K_PAPER), op.n);
                Str since = G.lawT.count(L.id) ? fmt(" since %d", G.lawT[L.id] / 4) : "";
                tip(op.n + " (in force" + since + ")\n\n" + lawEffectText(op));
            } else {
                Str t = op.n + "\n\n" + lawEffectText(op) + "\n" + (can ? fmt("Enact for %d political capital.", lawCost(L.id, op.id)) : why);
                if (button(("##l" + L.id + op.id).c_str(), p, z, op.n, 1, can, t, FN.uiCaps)) { if (enactLaw(L.id, op.id)) { sfx("stamp"); save(); } }
                if (!can && why.rfind("From ", 0) == 0) text(FN.tiny ? FN.uiSmall : FN.uiSmall, V(p.x + s(2), p.y + z.y), rgb(0x9A8F7C), why);
            }
            bx += bw + s(6);
        }
        (void)rowY;
        y += s(48);
    }
}
void campaignsView(float x, float& y, float w) {
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "Campaigns are the great drives of Soviet history. Each runs for a set time and can be launched once, in its era; at most two at a time. Their effects build up quarter by quarter.", w) + s(12);
    float cw = (w - s(20)) / 3, ch = s(236);
    int i = 0;
    std::vector<const Campaign*> order;
    for (auto& c : CAMPAIGNS) if (G.camp.count(c.id)) order.push_back(&c);
    for (auto& c : CAMPAIGNS) if (!G.camp.count(c.id) && !G.built.count("camp_" + c.id) && year() <= c.until && year() >= c.y - 6) order.push_back(&c);
    for (auto& c : CAMPAIGNS) if (!G.camp.count(c.id) && (G.built.count("camp_" + c.id) || year() > c.until)) order.push_back(&c);
    for (auto c : order) {
        float cx = x + (i % 3) * (cw + s(10)), cy = y + (i / 3) * (ch + s(10)); i++;
        bool run = G.camp.count(c->id), past = !run && (G.built.count("camp_" + c->id) || year() > c->until);
        rect(V(cx, cy), V(cx + cw, cy + ch), rgb(past ? 0xE9E2CF : 0xF8F2E2), s(3));
        frame_(V(cx, cy), V(cx + cw, cy + ch), rgb(run ? K_RED : 0xD8CBAA), run ? s(2) : 1, s(3));
        float ty = cy + s(8), tw = cw - s(20);
        ty += text(FN.uiBold, V(cx + s(10), ty), rgb(past ? K_FADED : K_INK), c->n, tw) + s(2);
        text(FN.uiSmall, V(cx + s(10), ty), rgb(K_FADED), fmt("%d-%d  |  %d quarter%s  |  %.0f PC%s", c->y, c->until, c->t, c->t == 1 ? "" : "s", c->pc, c->rub > 0 ? fmt(", %.0f bn rub", c->rub).c_str() : ""));
        ty += s(19);
        ty += text(FN.uiSmall, V(cx + s(10), ty), rgb(K_INK), c->d, tw) + s(5);
        std::vector<Chip> cs;
        for (auto& ch_ : describe(c->per)) { Chip k = ch_; k.t += c->t > 1 ? " /qtr" : ""; cs.push_back(k); }
        for (auto& ch_ : describe(c->done)) cs.push_back(ch_);
        for (auto& f : c->f) cs.push_back({FACTIONS[f.first].first + " " + signed_(f.second), f.second > 0});
        chips(V(cx + s(10), ty), tw, cs);
        float by = cy + ch - s(36);
        if (run) {
            bar(V(cx + s(10), by + s(10)), tw, s(8), G.camp.at(c->id), 0, c->t, rgb(K_RED));
            text(FN.uiSmall, V(cx + s(10), by - s(8)), rgb(K_FADED), fmt("Under way: %d of %d quarters", G.camp.at(c->id), c->t));
        } else {
            Str why = campaignAvail(*c);
            if (button(("##cp" + c->id).c_str(), V(cx + s(10), by), V(tw, s(28)), why.empty() ? "Launch the campaign" : why, why.empty() ? 0 : 1, why.empty(), "", FN.uiCaps)) { if (startCampaign(c->id)) { sfx("stamp"); save(); } }
        }
    }
    y += ((i + 2) / 3) * (ch + s(10));
}
void tabPolicy(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    static const char* SUB[] = {"Laws", "Campaigns"};
    for (int i = 0; i < 2; i++) {
        Str lab = SUB[i]; if (i == 1 && !G.camp.empty()) lab += fmt(" (%d under way)", (int)G.camp.size());
        if (button(fmt("##pol%d", i).c_str(), V(x + i * s(220), y), V(s(212), s(34)), lab, U.polTab == i ? 0 : 1)) U.polTab = i;
    }
    y += s(48);
    if (U.polTab == 0) lawsView(x, y, w); else campaignsView(x, y, w);
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y + s(10)));
}

void tabProjects(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), fmt("Great projects are paid from the treasury, a part each quarter (now %.0f bn rubles). Starting one costs 1 political capital; at most four at once. A project stalls when the treasury cannot pay.", G.rub), w) + s(12);
    float cw = (w - s(20)) / 3, ch = s(170);
    std::vector<const Proj*> order;
    for (auto& p : PROJECTS) if (G.proj.count(p.id)) order.push_back(&p);
    for (auto& p : PROJECTS) if (!G.proj.count(p.id) && !G.built.count(p.id) && year() >= p.y - 4) order.push_back(&p);
    for (auto& p : PROJECTS) if (G.built.count(p.id)) order.push_back(&p);
    int i = 0;
    for (auto p : order) {
        float cx = x + (i % 3) * (cw + s(10)), cy = y + (i / 3) * (ch + s(10)); i++;
        bool run = G.proj.count(p->id), done = G.built.count(p->id);
        rect(V(cx, cy), V(cx + cw, cy + ch), rgb(done ? 0xE9E2CF : 0xF8F2E2), s(3)); frame_(V(cx, cy), V(cx + cw, cy + ch), rgb(run ? K_RED : 0xD8CBAA), run ? s(2) : 1, s(3));
        float ty = cy + s(8);
        ty += text(FN.uiBold, V(cx + s(10), ty), rgb(done ? K_FADED : K_INK), p->n, cw - s(20)) + s(2);
        text(FN.uiSmall, V(cx + s(10), ty), rgb(K_FADED), fmt("%.0f bn rubles over %d quarters", projCost(*p), p->t)); ty += s(18);
        ty += text(FN.uiSmall, V(cx + s(10), ty), rgb(K_INK), p->d, cw - s(20)) + s(4);
        std::vector<Chip> cs = describe(p->done);
        for (auto& pr : p->per) {
            static const std::map<Str,Str> PN = {{"natCA","Calmer Central Asia"},{"army","Army +3 lasting"},{"defence","Stronger defence"},{"evac","Industry safe from invasion"},
                {"armyQ","Better tanks"},{"oil","Oil to export"},{"satStab","Steadier satellites"},{"gas","Gas to export"},{"rbmk","Nuclear power"},{"rbmkSafe","Safe reactors"},{"rev","Revenue up"}};
            if (PN.count(pr.first)) cs.push_back({PN.at(pr.first), true});
        }
        if (p->id == "rbmk" ) cs.push_back({"Risk of accident", false});
        if (!p->ev2.empty()) cs.push_back({"Consequences later", false});
        chips(V(cx + s(10), ty), cw - s(20), cs);
        float by = cy + ch - s(36);
        if (run) {
            bar(V(cx + s(10), by + s(10)), cw - s(110), s(8), G.proj.at(p->id), 0, p->t, rgb(K_RED));
            text(FN.uiSmall, V(cx + s(10), by - s(8)), rgb(K_FADED), fmt("%d of %d quarters", G.proj.at(p->id), p->t));
            if (button(("##pc" + p->id).c_str(), V(cx + cw - s(90), by), V(s(80), s(28)), "Abandon", 1, true, "Stop work. What has been spent is lost.", FN.uiCaps)) cancelProject(p->id);
        } else if (done) text(FN.uiCaps, V(cx + s(10), by + s(6)), rgb(K_GOOD), fmt("Completed %d", G.built.at(p->id) / 4));
        else {
            Str why = projAvail(*p);
            if (button(("##ps" + p->id).c_str(), V(cx + s(10), by), V(cw - s(20), s(28)), why.empty() ? "Begin work" : why, why.empty() ? 0 : 1, why.empty(), "", FN.uiCaps)) { if (startProject(p->id)) { sfx("stamp"); save(); } }
        }
    }
    y += ((i + 2) / 3) * (ch + s(10));
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y));
}

void tabPolitburo(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    text(FN.uiTitle, V(x, y), rgb(K_INK), fmt("Your authority: %.0f", authority()));
    y += s(30);
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "Each faction's support for you drifts towards how satisfied it is with your laws and your budget. Weighted by power, it makes your authority, and your political capital. A faction that turns against you may plot. Every year in office wears your welcome thinner.", w) + s(12);
    float cw = (w - s(30)) / 4, ch = s(300);
    int i = 0;
    for (auto& fk : {"hard", "reform", "mil", "sec"}) {
        Fac& f = G.fac[fk]; float cx = x + i * (cw + s(10)), cy = y; i++;
        rect(V(cx, cy), V(cx + cw, cy + ch), rgb(0xF8F2E2), s(3)); frame_(V(cx, cy), V(cx + cw, cy + ch), rgb(0xD8CBAA), 1, s(3));
        float ty = cy + s(10);
        Str nm = Str(fk) == "sec" ? "The Organs (" + secName(year()) + ")" : FACTIONS[fk].first;
        text(FN.uiTitle, V(cx + s(10), ty), rgb(K_INK), nm); ty += s(28);
        ty += text(FN.uiSmall, V(cx + s(10), ty), rgb(K_FADED), FACTIONS[fk].second, cw - s(20)) + s(10);
        text(FN.label, V(cx + s(10), ty), rgb(K_INK), "Power"); textR(FN.bar, V(cx + cw - s(10), ty), rgb(K_INK), fmt("%.0f%%", f.pow)); ty += s(24);
        bar(V(cx + s(10), ty), cw - s(20), s(6), f.pow, 0, 70, rgb(0x6A6358)); ty += s(14);
        text(FN.label, V(cx + s(10), ty), rgb(K_INK), "Support for you"); textR(FN.bar, V(cx + cw - s(10), ty), goodCol(f.sup), fnum(f.sup)); ty += s(24);
        bar(V(cx + s(10), ty), cw - s(20), s(6), f.sup, 0, 100, goodCol(f.sup)); ty += s(12);
        double tg = facTarget(fk);
        text(FN.uiSmall, V(cx + s(10), ty), rgb(tg >= f.sup ? K_GOOD : K_BAD), tg >= f.sup + 1 ? "Warming to you" : tg <= f.sup - 1 ? "Cooling towards you" : "Steady"); ty += s(24);
        for (auto& a : POLIT) {
            Str why = factionAvail(a.id, fk);
            Act ac = a; ac.pc = politCost(a);
            if (button(fmt("##f%s%s", a.id.c_str(), fk).c_str(), V(cx + s(10), ty), V(cw - s(20), s(28)), a.n + "  (" + costStr(ac) + ")", 1, why.empty(), a.d + (why.empty() ? "" : "\n\n" + why), FN.uiCaps)) { if (factionAct(a.id, fk)) save(); }
            ty += s(32);
        }
    }
    y += ch + s(16);
    // the rival
    {
        Rival& R = G.riv;
        float rh = s(176);
        rect(V(x, y), V(x + w, y + rh), rgb(R.on && R.stand >= 70 ? 0xF6E4DC : 0xF8F2E2), s(3));
        frame_(V(x, y), V(x + w, y + rh), rgb(R.on && R.stand >= 70 ? K_RED : 0xD8CBAA), R.on && R.stand >= 70 ? s(2) : 1, s(3));
        if (!R.on) {
            text(FN.uiTitle, V(x + s(14), y + s(12)), rgb(K_INK), "No rival, for now");
            text(FN.uiSmall, V(x + s(14), y + s(42)), rgb(K_FADED), "Somebody in the Politburo is always counting the votes. Before long, someone will want your chair.", w - s(28));
        } else {
            drawPortrait(V(x + s(14), y + s(14)), V(s(110), s(146)), R.seed, R.fem, year() - R.born, year());
            float rx = x + s(140), rw = w * 0.45f - s(150);
            text(FN.uiCaps, V(rx, y + s(12)), rgb(K_RED), R.deputy ? "Your deputy, and your rival" : "Your rival");
            text(FN.uiTitle, V(rx, y + s(30)), rgb(K_INK), R.name);
            text(FN.uiSmall, V(rx, y + s(60)), rgb(K_FADED), fmt("Of the %s. Aged %d. ", FACTIONS[R.fac].first.c_str(), year() - R.born)
                 + (R.amb > 75 ? "Burning ambition." : R.amb > 50 ? "Ambitious." : "Patient.") + (R.dossier ? " The Organs have a dossier." : ""), rw);
            text(FN.label, V(rx, y + s(88)), rgb(K_INK), "Standing in the Party"); textR(FN.bar, V(rx + rw, y + s(88)), goodCol(R.stand, false), fnum(R.stand));
            bar(V(rx, y + s(112)), rw, s(6), R.stand, 0, 100, goodCol(R.stand, false));
            ImGui::SetCursorScreenPos(V(rx, y + s(86))); ImGui::InvisibleButton("##rivst", V(rw, s(34)));
            tip("It rises when your authority is low, when their faction is strong or unhappy and when your health fails. At 55 they speak against you; at 75, with your authority under 50, they may move to remove you. "
                "When you go, they stand first in line to succeed you.");
            text(FN.uiSmall, V(rx, y + s(128)), rgb(K_FADED), R.stand >= 75 ? "Ready to move against you." : R.stand >= 55 ? "Openly critical." : R.stand >= 35 ? "Gathering friends." : "Biding their time.", rw);
            float bx = x + w * 0.45f, bw = w * 0.55f - s(14), by = y + s(12);
            for (auto& a : rivalActions()) {
                bool on = a.why.empty();
                if (button(("##rv" + a.id).c_str(), V(bx, by), V(bw, s(28)), a.n + "  (" + costStr(a) + ")", 1, on, a.d + (on ? "" : "\n\n" + a.why), FN.uiCaps)) { if (rivalAct(a.id)) save(); }
                by += s(32);
            }
        }
        y += rh + s(16);
    }
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "The state"); y += s(22);
    float bw = (w - s(20)) / 3; i = 0;
    for (auto& a : STATE_ACTS) {
        Str why = stateAvail(a.id);
        float bx = x + (i % 3) * (bw + s(10)), by = y + (i / 3) * s(38); i++;
        Str t = a.d; auto cs = describe(a.fx); if (!cs.empty()) { t += "\n"; for (auto& c : cs) t += "\n" + c.t; }
        if (button(("##sa" + a.id).c_str(), V(bx, by), V(bw, s(32)), a.n + "  (" + costStr(a) + ")", 1, why.empty(), t + (why.empty() ? "" : "\n\n" + why))) { if (stateAct(a.id)) save(); }
    }
    y += ((i + 2) / 3) * s(38) + s(14);
    if (!G.past.empty()) {
        text(FN.uiCaps, V(x, y), rgb(K_FADED), "Your predecessors"); y += s(24);
        float px = x;
        for (auto& p : G.past) {
            if (px + s(200) > x + w) { px = x; y += s(120); }
            drawPortrait(V(px + s(4), y + s(4)), V(s(60), s(80)), p.seed, p.fem, p.to / 4 - p.born, p.to / 4, true);
            text(FN.uiBold, V(px + s(76), y), rgb(K_INK), p.name, s(120));
            text(FN.uiSmall, V(px + s(76), y + s(40)), rgb(K_FADED), fmt("%d-%d", p.from / 4, p.to / 4));
            text(FN.uiSmall, V(px + s(76), y + s(58)), rgb(K_FADED), p.title, s(120));
            px += s(210);
        }
        y += s(110);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y));
}

void tabIntel(ImVec2 o, float w, float h) {
    float fw = s(360), lw = w - fw - s(14);
    ImGui::BeginChild("##intlist", V(lw, h), 0);
    ImDrawList* keep = DL; DL = ImGui::GetWindowDrawList();
    ImVec2 q = ImGui::GetCursorScreenPos(); float x = q.x, y = q.y, iw = lw - s(20);
    text(FN.uiTitle, V(x, y), rgb(K_INK), "Intelligence"); y += s(30);
    Str sum = fmt("Foreign intelligence %.0f, counter-intelligence %.0f, both fed by the security budget (%s). ", G.st["intel"], G.st["counter"], secName(year()).c_str());
    sum += G.st["counter"] < 35 ? "Our counter-intelligence is weak: a mole may be at work, leaking secrets and betraying operations." : "No sign of a mole, but one may be well hidden.";
    y += text(FN.ui, V(x, y), rgb(K_INK), sum, iw) + s(8);
    if (button("##mole", V(x, y), V(s(260), s(32)), "Hunt for a mole  (2 PC)", 1, G.pc >= 2 && !(G.acted.count("mole") && G.acted["mole"] == G.t),
               "Turn the ministries upside down looking for a traitor. If there is one, the better our counter-intelligence the likelier we find him. If there is not, innocent people suffer.")) { Str r = moleHunt(); if (!r.empty()) toast(r); }
    y += s(46);
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "Country"); text(FN.uiCaps, V(x + iw * 0.38f, y), rgb(K_FADED), "Our network"); text(FN.uiCaps, V(x + iw * 0.72f, y), rgb(K_FADED), "Communists");
    y += s(22);
    auto cs = list([](const Country& c) { return c.b != "ussr" && c.b != "sat"; });
    std::sort(cs.begin(), cs.end(), [](Country* a, Country* b) { return a->net != b->net ? a->net > b->net : a->e > b->e; });
    for (auto c : cs) {
        ImVec2 a = V(x, y), b = V(x + iw, y + s(28));
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton(("##il" + c->id).c_str(), b - a)) U.sel = c->id;
        if (c->id == U.sel) rect(a, b, rgb(0xEADFC2)); else if (ImGui::IsItemHovered()) rect(a, b, rgb(0xF3EAD3));
        rect(V(a.x, a.y + s(6)), V(a.x + s(4), a.y + s(22)), blocCol(c->b));
        text(FN.ui, V(x + s(10), y + s(4)), rgb(K_INK), c->n);
        bar(V(x + iw * 0.38f, y + s(11)), iw * 0.28f, s(6), c->net, 0, 100, rgb(0x4A3E8E));
        bar(V(x + iw * 0.72f, y + s(11)), iw * 0.26f, s(6), c->red, 0, 100, rgb(K_RED));
        y += s(30);
    }
    ImGui::SetCursorScreenPos(q); ImGui::Dummy(V(iw, y - q.y));
    DL = keep;
    ImGui::EndChild();
    ImGui::SetCursorScreenPos(V(o.x + lw + s(14), o.y));
    ImGui::BeginChild("##cfile2", V(fw, h), 0);
    keep = DL; DL = ImGui::GetWindowDrawList();
    ImVec2 co = ImGui::GetCursorScreenPos();
    countryFile(co, fw - s(16), s(1100));
    ImGui::SetCursorScreenPos(co); ImGui::Dummy(V(fw - s(16), s(1100)));
    DL = keep;
    ImGui::EndChild();
}

void tabWar(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    text(FN.uiTitle, V(x, y), rgb(K_INK), G.wars.empty() ? "The Union is at peace" : "The Union is at war"); y += s(32);
    Str q = fmt("Army %.0f. Fighting strength %.0f (the army, times doctrine, technology and leadership).", G.st["army"], ourStrength(nullptr));
    y += text(FN.ui, V(x, y), rgb(K_INK), q, w) + s(10);
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "Mobilisation"); y += s(22);
    static const char* M[] = {"", "Peacetime", "Partial", "Total war"};
    static const char* MD[] = {"", "Normal life. The military budget buys what it buys.",
                               "Reservists called up: the military budget goes 20% further; fewer consumer goods.",
                               "Everything for the front: the military budget goes 60% further and the army fights 15% better, but factories switch to shells, the shops empty, morale falls and food runs short. Only in war."};
    for (int m = 1; m <= 3; m++) {
        bool ok = m < 3 || !G.wars.empty();
        if (button(fmt("##mob%d", m).c_str(), V(x + (m - 1) * s(170), y), V(s(160), s(34)), M[m], G.mob == m ? 0 : 1, ok, MD[m])) G.mob = m;
    }
    y += s(50);
    if (G.wars.empty()) {
        y += text(FN.uiItalic, V(x, y), rgb(K_FADED), "Wars come from history, from your choices, and from invasions you order on the map.", w) + s(10);
    }
    std::vector<Str> ids; for (auto& wr : G.wars) ids.push_back(wr.id);
    for (auto& id : ids) {
        War* wp = war(id); if (!wp) continue; War& wr = *wp;
        float ch = s(190);
        rect(V(x, y), V(x + w, y + ch), rgb(0xF8F2E2), s(3)); frame_(V(x, y), V(x + w, y + ch), rgb(K_RED), s(2), s(3));
        float ty = y + s(10);
        text(FN.uiTitle, V(x + s(12), ty), rgb(K_INK), wr.n);
        textR(FN.uiSmall, V(x + w - s(12), ty + s(4)), rgb(K_FADED), fmt("Quarter %d of the war. War weariness %.0f.", wr.t, wr.wear));
        ty += s(34);
        Country* foe = C(wr.foe);
        double ours = ourStrength(&wr), theirs = foeStrength(wr);
        text(FN.ui, V(x + s(12), ty), rgb(K_INK), fmt("Our strength %.0f against %s %.0f.", ours, wr.kind == "guer" ? "the insurgents" : foe ? foe->n.c_str() : "the enemy", theirs)); ty += s(28);
        float bw = w - s(24);
        ImVec2 a = V(x + s(12), ty), b = V(x + s(12) + bw, ty + s(22));
        rect(a, b, rgb(0x46658C), s(3));
        rect(a, V(a.x + bw * (float)(wr.front / 100), b.y), rgb(K_RED), s(3));
        line(V(a.x + bw / 2, a.y - s(4)), V(a.x + bw / 2, b.y + s(4)), rgb(K_INK), s(2));
        textC(FN.bar, V(a.x + bw * (float)(wr.front / 100), a.y + s(11)), rgb(K_PAPER), "|");
        text(FN.uiSmall, V(a.x, b.y + s(4)), rgb(K_FADED), "Defeat");
        textR(FN.uiSmall, V(b.x, b.y + s(4)), rgb(K_FADED), wr.kind == "guer" ? "Pacified" : "Victory");
        ty += s(48);
        float bx = x + s(12);
        for (auto& ac : warActions(wr)) {
            float bww = tsize(FN.btn, ac.n).x + s(30);
            if (button(("##w" + ac.id + id).c_str(), V(bx, ty), V(bww, s(32)), ac.n, ac.id == "offensive" ? 0 : 1, ac.why.empty(), ac.d + (ac.why.empty() ? "" : "\n\n" + ac.why))) { doWar(ac.id, id); save(); }
            bx += bww + s(10);
        }
        y += ch + s(12);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y));
}

void tabChronicle(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    text(FN.uiTitle, V(x, y), rgb(K_INK), "The Chronicle"); y += s(34);
    int lastY = -1;
    for (auto& l : G.log) {
        int yr = l.t / 4;
        if (yr != lastY) { y += s(6); text(FN.uiCaps, V(x, y), rgb(K_RED), std::to_string(yr)); y += s(20); lastY = yr; }
        ImFont* f = l.k == "big" ? FN.uiBold : FN.ui;
        y += text(f, V(x + s(60), y), rgb(l.k == "bad" ? K_BAD : l.k == "good" ? K_GOOD : K_INK), l.txt, w - s(60)) + s(4);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y + s(10)));
}

// ---------------------------------------------------------------------------- an event's dossier
void eventDossier(ImVec2 D0, ImVec2 DZ) {
    if (G.queue.empty()) return;
    QEv q = G.queue.front(); const Event* e = event(q.id); if (!e) { G.queue.erase(G.queue.begin()); return; }
    ImGui::SetNextWindowPos(D0); ImGui::SetNextWindowSize(DZ);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##dossier", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
    rect(D0, D0 + DZ, IM_COL32(20, 12, 10, 170));
    float w = std::min(DZ.x - s(40), s(860));
    auto chs = e->ch(q.ctx);
    Str body = e->text(q.ctx), title = eventTitle(*e, q.ctx);
    float th = tsize(FN.ui, body, w - s(220)).y;
    float chh = 0;
    for (auto& c : chs) chh += tsize(FN.uiBold, c.t, w - s(100)).y + (describe(c.fx).empty() ? 0 : s(26)) + s(30);
    float h = std::max(s(250), th + s(110)) + chh + s(50);
    h = std::min(h, DZ.y - s(30));
    ImVec2 a = V(D0.x + (DZ.x - w) / 2, D0.y + (DZ.y - h) / 2);
    paper(a, a + V(w, h), K_PAPER);
    rect(a, V(a.x + w, a.y + s(10)), rgb(e->big ? K_RED : K_INK));
    // the picture and the stamp
    ImVec2 pc = V(a.x + s(100), a.y + s(110));
    DL->AddCircleFilled(pc, s(70), rgb(e->big ? K_RED : 0x3A332C));
    DL->AddCircle(pc, s(64), rgb(K_GOLD), 48, s(2));
    icon(e->pic, pc, s(38), rgb(K_GOLD));
    float tx = a.x + s(200), ty = a.y + s(30);
    text(FN.uiCaps, V(tx, ty), rgb(K_RED), dateStr() + (G.queue.size() > 1 ? fmt("   ·   %d more waiting", (int)G.queue.size() - 1) : "")); ty += s(22);
    ty += text(FN.serif, V(tx, ty), rgb(K_INK), title, w - s(220)) + s(10);
    ty += text(FN.ui, V(tx, ty), rgb(K_INK), body, w - s(220)) + s(20);
    ty = std::max(ty, a.y + s(200));
    gfx::stamp(DL, V(a.x + w - s(110), a.y + s(40)), e->big ? "Top secret" : "Secret", rgb(K_RED, 0.75f), -8, FN.stamp, FN.stamp->FontSize, 1);
    float cy = ty;
    for (size_t i = 0; i < chs.size(); i++) {
        auto& c = chs[i];
        bool ok = choiceOK(c, q.ctx);
        auto cs = describe(c.fx);
        float bh = tsize(FN.uiBold, c.t, w - s(100)).y + (cs.empty() ? 0 : s(26)) + s(18);
        ImVec2 p = V(a.x + s(30), cy), z = V(w - s(60), bh);
        ImGui::SetCursorScreenPos(p);
        bool hit = ImGui::InvisibleButton(fmt("##ch%d", (int)i).c_str(), z);
        bool hov = ImGui::IsItemHovered();
        rect(p, p + z, rgb(!ok ? 0xE2DACA : hov ? 0xFFF8E6 : K_CARD), s(3));
        frame_(p, p + z, rgb(!ok ? 0xCFC5B1 : hov ? K_RED : K_RULE), hov && ok ? s(2) : s(1), s(3));
        textC(FN.figure, V(p.x + s(20), p.y + s(18)), rgb(ok ? K_RED : 0xA09684), std::to_string(i + 1));
        float yy = p.y + s(8);
        yy += text(FN.uiBold, V(p.x + s(40), yy), rgb(ok ? K_INK : 0x9A9282), c.t, z.x - s(60));
        if (!cs.empty()) chips(V(p.x + s(40), yy + s(4)), z.x - s(60), cs);
        if (!c.tip.empty() && hov) { ImGui::SetCursorScreenPos(p); ImGui::Dummy(z); tip(c.tip); }
        if (!ok) { ImVec2 rq = tsize(FN.uiSmall, "Needs " + c.rq); text(FN.uiSmall, V(p.x + z.x - rq.x - s(10), p.y + s(8)), rgb(K_BAD), "Needs " + c.rq); }
        if ((hit || (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + (int)i)) && i < 9)) && ok) { chooseToast((int)i); save(); break; }
        cy += bh + s(10);
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------- the desk
void desk(ImVec2 o, ImVec2 z) {
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, rgb(0x2A2320));
    topBar(o, z.x);
    float top = o.y + s(70), lw = s(300);
    leftColumn(V(o.x + s(8), top), lw, z.y - (top - o.y) - s(8));
    // tabs
    float tx = o.x + lw + s(20), tyy = top;
    for (int i = 0; i < 10; i++) {
        Str lab = TABS[i];
        if (i == 8 && !G.wars.empty()) lab += fmt(" (%d)", (int)G.wars.size());
        float tw = tsize(FN.btn, lab).x + s(30);
        ImVec2 p = V(tx, tyy), zz = V(tw, s(36));
        ImGui::SetCursorScreenPos(p);
        if (ImGui::InvisibleButton(fmt("##tab%d", i).c_str(), zz)) { if (U.tab != i) sfx("page"); U.tab = i; }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bool hov = ImGui::IsItemHovered();
        rect(p, p + zz + V(0, U.tab == i ? s(6) : 0), rgb(U.tab == i ? K_PAPER : hov ? 0x5A4B40 : 0x43372F), s(4));
        textC(FN.btn, p + zz * 0.5f, rgb(U.tab == i ? K_RED : i == 8 && !G.wars.empty() ? 0xF08A7E : 0xE9DFC9), lab);
        tx += tw + s(4);
        if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_F1 + i))) { if (U.tab != i) sfx("page"); U.tab = i; }
    }
    ImVec2 ca = V(o.x + lw + s(20), top + s(40)), cb = V(o.x + z.x - s(8), o.y + z.y - s(8));
    paper(ca, cb, K_PAPER);
    ImVec2 io = ca + V(s(20), s(16));
    ImVec2 iz = cb - ca - V(s(30), s(26));
    ImGui::SetCursorScreenPos(io);
    bool noScroll = U.tab == 0 || U.tab == 2 || U.tab == 7;
    ImGui::BeginChild("##content", iz, 0, noScroll ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse : 0);
    DL = ImGui::GetWindowDrawList();
    ImVec2 co = ImGui::GetCursorScreenPos();
    float cw = iz.x - (noScroll ? 0 : s(18));
    switch (U.tab) {
        case 0: tabMap(co, cw, iz.y); break;
        case 1: tabUnion(co, cw); break;
        case 2: tabRepublics(co, cw, iz.y); break;
        case 3: tabEconomy(co, cw); break;
        case 4: tabPolicy(co, cw); break;
        case 5: tabProjects(co, cw); break;
        case 6: tabPolitburo(co, cw); break;
        case 7: tabIntel(co, cw, iz.y); break;
        case 8: tabWar(co, cw); break;
        case 9: tabChronicle(co, cw); break;
    }
    ImGui::EndChild();
    DL = ImGui::GetWindowDrawList();
    // a passing message
    if (!U.toast.empty() && ImGui::GetTime() - U.toastT < 5) {
        ImVec2 tz = tsize(FN.uiBold, U.toast, s(600));
        ImVec2 p = V(o.x + z.x / 2 - tz.x / 2 - s(16), o.y + z.y - tz.y - s(50));
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled(p, p + tz + V(s(32), s(20)), rgb(K_BLACK, 0.92f), s(4));
        fg->AddRect(p, p + tz + V(s(32), s(20)), rgb(K_GOLD), s(4));
        fg->AddText(FN.uiBold, FN.uiBold->FontSize, p + V(s(16), s(10)), rgb(K_PAPER), U.toast.c_str(), nullptr, s(600));
    }
    if (G.queue.empty() && !G.over.on && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Space)) doEndQuarter();
}

// ---------------------------------------------------------------------------- the title
void titleScreen(ImVec2 o, ImVec2 z) {
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, rgb(K_RED));
    // rays from the star
    ImVec2 c = V(o.x + z.x * 0.3f, o.y + z.y * 0.55f);
    for (int i = 0; i < 24; i++) {
        float a0 = i * 6.2832f / 24, a1 = a0 + 6.2832f / 48;
        DL->AddTriangleFilled(c, V(c.x + std::cos(a0) * z.x * 1.5f, c.y + std::sin(a0) * z.x * 1.5f), V(c.x + std::cos(a1) * z.x * 1.5f, c.y + std::sin(a1) * z.x * 1.5f), rgb(0xA3141A));
    }
    gfx::star(DL, c, std::min(z.x, z.y) * 0.3f, rgb(K_GOLD), 0, rgb(K_REDDK), s(3));
    gfx::hammerSickle(DL, c, std::min(z.x, z.y) * 0.16f, rgb(K_RED));
    float x = o.x + z.x * 0.55f, y = o.y + z.y * 0.22f;
    text(FN.title, V(x, y), rgb(K_PAPER), "GENSEK"); y += FN.title->FontSize + s(14);
    y += text(FN.uiTitle, V(x, y), rgb(0xF6D9A0), "The Soviet Union from 1922. Run it, or ruin it.", z.x * 0.4f) + s(10);
    y += text(FN.ui, V(x, y), rgb(0xF4E6D0), "You are the new General Secretary of the Communist Party. Set the budget and the laws, build, purge, "
              "spy, trade and make war, from the death of Lenin to the Union's hundredth birthday. When you die, or are made to go, "
              "play on as your successor.", z.x * 0.38f) + s(30);
    float bw = s(300);
    if (U.hasSave) {
        if (button("##cont", V(x, y), V(bw, s(48)), "Continue", 2)) {
            Str t; if (readFile(savePath(), t) && loadText(t)) { U.screen = SC_GAME; U.tab = 0; } else { toast("The saved game could not be read."); U.hasSave = false; }
        }
        y += s(60);
    }
    if (button("##new", V(x, y), V(bw, s(48)), "New game", U.hasSave ? 1 : 2)) {
        U.nl = NewLeader{}; G.seed = (uint32_t)(ImGui::GetTime() * 1e6) ^ 0x9E3779B9u;
        U.nl.name = randomName(false); snprintf(U.name, sizeof U.name, "%s", U.nl.name.c_str());
        U.nl.born = 1878; U.nl.traits = randomTraits(); U.nl.pseed = (uint32_t)(rnd() * 4e9); U.nl.bg = "hard"; U.nl.origin = "RUS";
        U.screen = SC_CREATE;
    }
    y += s(60);
    if (button("##set", V(x, y), V(bw, s(40)), "Settings", 4, true, "Sound, music and language", FN.btn)) U.settings = true;
    y += s(44);
    if (button("##quit", V(x, y), V(bw, s(40)), "Quit", 4, true, "", FN.btn)) A->wantQuit = true;
    text(FN.uiSmall, V(o.x + s(16), o.y + z.y - s(26)), rgb(0xE9B5A8), "Version " GENSEK_VERSION ". A game of alternative history: real events may come, or not, depending on you.");
    if (!U.toast.empty() && ImGui::GetTime() - U.toastT < 5) text(FN.uiBold, V(x, y + s(50)), rgb(K_GOLD), U.toast);
}

// ---------------------------------------------------------------------------- settings
void settingsWindow(ImVec2 o, ImVec2 z) {
    ImGui::SetNextWindowPos(o); ImGui::SetNextWindowSize(z); ImGui::SetNextWindowFocus();
    ImGui::Begin("##settings", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, IM_COL32(16, 10, 8, 180));
    float w = s(600), h = s(480);
    ImVec2 a = V(o.x + (z.x - w) / 2, o.y + (z.y - h) / 2);
    paper(a, a + V(w, h));
    float x = a.x + s(34), y = a.y + s(28), iw = w - s(68), cx = x + s(250);
    text(FN.serif, V(x, y), rgb(K_INK), "Settings"); y += s(56);
    Settings& c = A->cfg; bool changed = false;
    // a row: its name on the left, On and Off on the right
    auto toggle = [&](const char* id, const Str& label, bool& v, const Str& t) {
        text(FN.ui, V(x, y + s(5)), rgb(K_INK), label);
        ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton((Str("##tl") + id).c_str(), V(s(240), s(30))); tip(t);
        if (button((Str("##on") + id).c_str(), V(cx, y), V(s(80), s(30)), "On", v ? 0 : 1)) { v = true; changed = true; }
        if (button((Str("##of") + id).c_str(), V(cx + s(86), y), V(s(80), s(30)), "Off", v ? 1 : 0)) { v = false; changed = true; }
    };
    // a volume: a bar to click or drag along, beside the switch
    auto volume = [&](const char* id, int& v, bool on) {
        float bx = cx + s(186), bw = x + iw - bx, by = y + s(11);
        ImGui::SetCursorScreenPos(V(bx - s(4), y)); ImGui::InvisibleButton((Str("##vol") + id).c_str(), V(bw + s(8), s(30)));
        bool act = ImGui::IsItemActive() && on;
        if (act) { int nv = (int)std::round(std::clamp((ImGui::GetIO().MousePos.x - bx) / bw, 0.0f, 1.0f) * 100); if (nv != v) { v = nv; changed = true; } }
        if (ImGui::IsItemDeactivated() && on) sfx("click");
        if (ImGui::IsItemHovered() && on) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImU32 col = on ? rgb(K_RED) : rgb(0xB9A99A);
        rect(V(bx, by), V(bx + bw, by + s(8)), rgb(0xD8CCB4), s(3));
        rect(V(bx, by), V(bx + bw * v / 100.0f, by + s(8)), col, s(3));
        DL->AddCircleFilled(V(bx + bw * v / 100.0f, by + s(4)), s(act ? 9 : 7), col);
        textR(FN.uiSmall, V(bx + bw, by + s(12)), rgb(K_FADED), fmt("%d%%", v));
    };
    toggle("sfx", "Sound effects", c.sfxOn, "Clicks, the stamp on a decision, the teleprinter when a dossier arrives, the telephone when it is urgent.");
    volume("sfx", c.sfxVol, c.sfxOn); y += s(50);
    toggle("mus", "Music", c.musicOn, "The Soviet March on the title screen.");
    volume("mus", c.musicVol, c.musicOn); y += s(50);
    toggle("musg", "Music during play", c.musicInGame, "The march while you govern, tense music in a crisis, and rising music when a dossier cannot wait.");
    y += s(50);
    toggle("amb", "The sounds of Moscow", c.ambOn, "The street outside the Kremlin, rain in its season, and the typists of the Secretariat while you draft laws.");
    volume("amb", c.ambVol, c.ambOn); y += s(50);
    line(V(x, y), V(x + iw, y), rgb(K_RULE)); y += s(18);
    text(FN.ui, V(x, y + s(5)), rgb(K_INK), "Language");
    if (button("##len", V(cx, y), V(s(120), s(30)), "English", c.lang == 0 ? 0 : 1)) { c.lang = 0; changed = true; }
    if (button("##lru", V(cx + s(126), y), V(s(120), s(30)), "Русский", c.lang == 1 ? 0 : 1)) { c.lang = 1; changed = true; }
    y += s(42);
    text(FN.uiSmall, V(x, y), rgb(K_FADED), c.lang == 1 ? "Интерфейс на русском языке; донесения и летопись остаются на английском." : "The buttons, tabs and headings in English or Russian. The dossiers stay in English.", iw);
    if (changed) A->saveSettings();
    if (button("##setok", V(a.x + w - s(194), a.y + h - s(64)), V(s(160), s(40)), "Done", 2) || ImGui::IsKeyPressed(ImGuiKey_Escape)) U.settings = false;
    ImGui::End();
}

// ---------------------------------------------------------------------------- the personal file
void createScreen(ImVec2 o, ImVec2 z) {
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, rgb(0x2A2320));
    float w = std::min(z.x - s(40), s(1240)), h = std::min(z.y - s(40), s(930));
    ImVec2 a = V(o.x + (z.x - w) / 2, o.y + (z.y - h) / 2);
    paper(a, a + V(w, h), K_PAPER);
    rect(a, V(a.x + w, a.y + s(10)), rgb(K_RED));
    float x = a.x + s(36), y = a.y + s(30);
    text(FN.uiCaps, V(x, y), rgb(K_RED), "Central Committee of the Russian Communist Party (Bolsheviks)   ·   Personal file"); y += s(24);
    text(FN.serif, V(x, y), rgb(K_INK), "The new General Secretary, April 1922"); y += s(46);
    gfx::stamp(DL, V(a.x + w - s(140), a.y + s(60)), "Approved", rgb(K_RED, 0.7f), -10, FN.stamp, FN.stamp->FontSize, 1, "Politburo");
    // the portrait
    int ageNow = 1922 - U.nl.born;
    drawPortrait(V(x + s(4), y + s(4)), V(s(180), s(240)), U.nl.pseed, U.nl.fem, ageNow, 1922);
    if (button("##face", V(x, y + s(256)), V(s(188), s(30)), "Another face", 1, true, "", FN.uiCaps)) U.nl.pseed = (uint32_t)(rnd() * 4e9);
    float fx = x + s(220), fw = w * 0.42f;
    // name
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "Name");
    ImGui::SetCursorScreenPos(V(fx, y + s(18))); ImGui::SetNextItemWidth(fw - s(110)); ImGui::PushFont(FN.ui);
    if (ImGui::InputText("##name", U.name, sizeof U.name)) U.nl.name = U.name;
    ImGui::PopFont();
    if (button("##rname", V(fx + fw - s(100), y + s(18)), V(s(100), s(30)), "Random", 1, true, "", FN.uiCaps)) { U.nl.name = randomName(U.nl.fem); snprintf(U.name, sizeof U.name, "%s", U.nl.name.c_str()); }
    y += s(62);
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "Sex");
    if (button("##man", V(fx, y + s(18)), V(s(90), s(30)), "Man", U.nl.fem ? 1 : 0, true, "", FN.uiCaps)) U.nl.fem = 0;
    if (button("##woman", V(fx + s(96), y + s(18)), V(s(90), s(30)), "Woman", U.nl.fem ? 0 : 1, true, "", FN.uiCaps)) U.nl.fem = 1;
    text(FN.uiCaps, V(fx + s(220), y), rgb(K_FADED), fmt("Born %d  (aged %d in 1922)", U.nl.born, ageNow));
    ImGui::SetCursorScreenPos(V(fx + s(220), y + s(18))); ImGui::SetNextItemWidth(fw - s(220)); ImGui::PushFont(FN.bar);
    ImGui::SliderInt("##born", &U.nl.born, 1862, 1892, "%d"); ImGui::PopFont();
    tip("Older leaders have less time; younger ones, more. Health declines faster after 60, and much faster after 70.");
    y += s(62);
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "Nationality"); y += s(18);
    float ox = fx;
    for (auto& og : ORIGINS) {
        float bw = tsize(FN.uiCaps, og.second).x + s(20);
        if (ox + bw > fx + fw) { ox = fx; y += s(34); }
        if (button(("##o" + og.first).c_str(), V(ox, y), V(bw, s(30)), og.second, U.nl.origin == og.first ? 0 : 1, true, "Your home republic starts a little less nationalist.", FN.uiCaps)) U.nl.origin = og.first;
        ox += bw + s(6);
    }
    y += s(46);
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "Background"); y += s(18);
    float bwid = (fw - s(10)) / 2;
    for (size_t i = 0; i < BACKGROUNDS.size(); i++) {
        auto& b = BACKGROUNDS[i];
        if (button(("##bg" + b.fac).c_str(), V(fx + (i % 2) * (bwid + s(10)), y + (i / 2) * s(38)), V(bwid, s(32)), b.n, U.nl.bg == b.fac ? 0 : 1, true, b.d, FN.uiCaps)) U.nl.bg = b.fac;
    }
    y += s(84);
    // traits
    float tx = a.x + s(36), ty = a.y + s(400);
    line(V(tx, ty - s(10)), V(a.x + w - s(36), ty - s(10)), rgb(K_RULE));
    int sum = traitSum(U.nl.traits); Str why; bool valid = traitsValid(U.nl.traits, &why);
    text(FN.uiTitle, V(tx, ty), rgb(K_INK), "Character");
    text(FN.ui, V(tx + s(120), ty + s(4)), rgb(K_FADED), "Every strength must be paid for with weaknesses of the same weight. At most three strengths.");
    ty += s(36);
    for (int side = 0; side < 2; side++) {
        text(FN.uiCaps, V(tx, ty), rgb(side == 0 ? K_GOOD : K_BAD), side == 0 ? "Strengths" : "Weaknesses"); ty += s(20);
        float cx = tx; float colw = (w - s(72) - s(30)) / 4;
        int k = 0;
        for (auto& t : TRAITS) {
            if ((t.v > 0) != (side == 0)) continue;
            float bx = cx + (k % 4) * (colw + s(10)), by = ty + (k / 4) * s(36); k++;
            bool have = std::count(U.nl.traits.begin(), U.nl.traits.end(), t.id) > 0;
            Str lab = t.n + fmt("  (%+d)", t.v);
            if (button(("##tr" + t.id).c_str(), V(bx, by), V(colw, s(30)), lab, have ? 0 : 1, true, t.d, FN.uiCaps)) {
                if (have) U.nl.traits.erase(std::remove(U.nl.traits.begin(), U.nl.traits.end(), t.id), U.nl.traits.end());
                else U.nl.traits.push_back(t.id);
            }
        }
        ty += ((k + 3) / 4) * s(36) + s(10);
    }
    // the balance
    float by = a.y + h - s(70);
    ImU32 bc = rgb(sum == 0 ? K_GOOD : K_BAD);
    text(FN.figure, V(tx, by + s(6)), bc, fmt("Balance %+d", sum));
    text(FN.ui, V(tx + s(130), by + s(8)), rgb(valid ? K_GOOD : K_BAD), valid ? "Balanced." : why, w * 0.45f);
    if (button("##rall", V(a.x + w - s(560), by), V(s(150), s(44)), "Random character", 1, true, "", FN.uiCaps)) U.nl.traits = randomTraits();
    if (button("##back", V(a.x + w - s(400), by), V(s(120), s(44)), "Back", 3)) U.screen = SC_TITLE;
    bool ok = valid && !U.nl.name.empty();
    if (button("##go", V(a.x + w - s(270), by), V(s(234), s(44)), "Take office", 2, ok, ok ? "" : "Give a name and balance the character")) {
        uint32_t seed = (uint32_t)(ImGui::GetTime() * 1e6) ^ U.nl.pseed;
        newGame(U.nl, seed);
        U.screen = SC_GAME; U.tab = 0; U.cands.clear(); U.candsFor = -1; U.sel = "POL";
        save();
    }
}

// ---------------------------------------------------------------------------- succession and the end
void overScreen(ImVec2 o, ImVec2 z) {
    ImGui::SetNextWindowPos(o); ImGui::SetNextWindowSize(z); ImGui::SetNextWindowFocus();
    ImGui::Begin("##over", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, IM_COL32(16, 10, 8, 215));
    bool end = G.over.kind == "end";
    float w = std::min(z.x - s(40), s(1300)), h = std::min(z.y - s(40), s(860));
    ImVec2 a = V(o.x + (z.x - w) / 2, o.y + (z.y - h) / 2);
    paper(a, a + V(w, h), K_PAPER);
    rect(a, V(a.x + w, a.y + s(10)), rgb(K_BLACK));
    const PastLeader& p = G.past.back();
    float x = a.x + s(36), y = a.y + s(34), lw = w * 0.42f;
    drawPortrait(V(x + s(4), y + s(4)), V(s(150), s(200)), p.seed, p.fem, p.to / 4 - p.born, p.to / 4, true);
    float tx = x + s(180);
    text(FN.uiCaps, V(tx, y), rgb(K_FADED), fmt("%d - %d", p.from / 4, p.to / 4));
    y += s(20);
    y += text(FN.serif, V(tx, y), rgb(K_INK), p.name, lw - s(180));
    y += text(FN.uiTitle, V(tx, y + s(2)), rgb(K_RED), p.title, lw - s(180)) + s(10);
    y += text(FN.ui, V(tx, y), rgb(K_INK), G.over.text, lw - s(180));
    y = std::max(y, a.y + s(260));
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "The verdict of history"); y += s(24);
    for (auto& pt : G.over.lg.parts) {
        text(FN.ui, V(x, y), rgb(K_INK), pt.first);
        textR(FN.bar, V(x + lw, y), rgb(pt.second >= 0 ? K_GOOD : K_BAD), signed_(pt.second));
        y += s(24);
    }
    line(V(x, y + s(2)), V(x + lw, y + s(2)), rgb(K_INK)); y += s(8);
    text(FN.uiBold, V(x, y), rgb(K_INK), "Legacy"); textR(FN.figure, V(x + lw, y - s(2)), rgb(G.over.lg.score >= 0 ? K_GOOD : K_BAD), signed_(G.over.lg.score));
    float rx = a.x + lw + s(80), rw = w - lw - s(116), ry = a.y + s(34);
    if (!end) {
        text(FN.serif, V(rx, ry), rgb(K_INK), "The Politburo meets"); ry += s(40);
        ry += text(FN.ui, V(rx, ry), rgb(K_INK), "Three candidates. Each has strengths and weaknesses of equal weight. Choose who will carry on, or begin a new game.", rw) + s(16);
        if (U.candsFor != (int)G.past.size()) { U.cands = candidates(); U.candsFor = (int)G.past.size(); }
        for (size_t i = 0; i < U.cands.size(); i++) {
            auto& c = U.cands[i];
            float ch = s(150);
            ImVec2 ca = V(rx, ry), cb = V(rx + rw, ry + ch);
            rect(ca, cb, rgb(K_CARD), s(3)); frame_(ca, cb, rgb(K_RULE), 1, s(3));
            drawPortrait(V(rx + s(12), ry + s(14)), V(s(90), s(120)), c.pseed, c.fem, year() - c.born, year());
            float cx = rx + s(120);
            text(FN.uiTitle, V(cx, ry + s(10)), rgb(K_INK), c.name);
            Str bgn; for (auto& b : BACKGROUNDS) if (b.fac == c.bg) bgn = b.n;
            Str og; for (auto& x2 : ORIGINS) if (x2.first == c.origin) og = x2.second;
            text(FN.uiSmall, V(cx, ry + s(38)), rgb(K_FADED), fmt("Aged %d. %s, %s.", year() - c.born, og.c_str(), bgn.c_str()));
            float qx = cx, qy = ry + s(62);
            for (auto& id : c.traits) {
                const Trait* t = trait(id); ImVec2 tz = tsize(FN.uiSmall, t->n);
                if (qx + tz.x + s(12) > rx + rw - s(140)) { qx = cx; qy += s(24); }
                rect(V(qx, qy), V(qx + tz.x + s(12), qy + s(20)), rgb(t->v > 0 ? 0xDCE8D2 : 0xF0D2CB), s(3));
                text(FN.uiSmall, V(qx + s(6), qy + s(2)), rgb(t->v > 0 ? K_GOOD : K_BAD), t->n);
                ImGui::SetCursorScreenPos(V(qx, qy)); ImGui::InvisibleButton(fmt("##ct%d%s", (int)i, id.c_str()).c_str(), V(tz.x + s(12), s(20))); tip(t->n + ": " + t->d);
                qx += tz.x + s(18);
            }
            if (button(fmt("##pick%d", (int)i).c_str(), V(rx + rw - s(130), ry + ch - s(46)), V(s(118), s(34)), "Choose", 0)) {
                NewLeader n = c; takeOver(n); U.cands.clear(); U.candsFor = -1; save();
            }
            ry += ch + s(10);
        }
    } else {
        text(FN.serif, V(rx, ry), rgb(K_INK), "The History of the Union"); ry += s(44);
        double tot = 0;
        for (auto& pl : G.past) {
            text(FN.uiBold, V(rx, ry), rgb(K_INK), pl.name + ", " + pl.title);
            textR(FN.bar, V(rx + rw, ry), rgb(pl.legacy >= 0 ? K_GOOD : K_BAD), signed_(pl.legacy));
            text(FN.uiSmall, V(rx, ry + s(22)), rgb(K_FADED), fmt("%d-%d", pl.from / 4, pl.to / 4));
            ry += s(46); tot += pl.legacy;
            if (ry > a.y + h - s(140)) break;
        }
        line(V(rx, ry), V(rx + rw, ry), rgb(K_INK)); ry += s(8);
        text(FN.uiBold, V(rx, ry), rgb(K_INK), fmt("The Union lasted until %d.", year()));
        textR(FN.figure, V(rx + rw, ry - s(2)), rgb(tot >= 0 ? K_GOOD : K_BAD), signed_(tot));
    }
    if (button("##newg", V(a.x + w - s(260), a.y + h - s(60)), V(s(224), s(40)), "Start a new game", end ? 2 : 1)) {
        std::error_code ec; std::filesystem::remove(std::filesystem::u8path(savePath()), ec);
        U.hasSave = false; U.screen = SC_TITLE; G.over = Over{};
    }
    ImGui::End();
}

void confirmNewGame(ImVec2 o, ImVec2 z) {
    ImGui::SetNextWindowPos(o); ImGui::SetNextWindowSize(z); ImGui::SetNextWindowFocus();
    ImGui::Begin("##confirm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, IM_COL32(16, 10, 8, 180));
    ImVec2 a = V(o.x + z.x / 2 - s(260), o.y + z.y / 2 - s(110));
    paper(a, a + V(s(520), s(220)));
    text(FN.serif, a + V(s(30), s(28)), rgb(K_INK), "Abandon this game?");
    text(FN.ui, a + V(s(30), s(76)), rgb(K_INK), "The Union you are running will be lost; a new General Secretary takes office in 1922.", s(460));
    if (button("##cn1", a + V(s(30), s(150)), V(s(200), s(42)), "Keep playing", 1)) U.confirmNew = false;
    if (button("##cn2", a + V(s(290), s(150)), V(s(200), s(42)), "New game", 0)) { U.confirmNew = false; U.screen = SC_TITLE; U.hasSave = false;
        std::error_code ec; std::filesystem::remove(std::filesystem::u8path(savePath()), ec); }
    ImGui::End();
}

}  // namespace

// ---------------------------------------------------------------------------- the app
void GenApp::loadSettings() {
    Str t; if (!readFile(saveDir + "/gensek.cfg", t)) return;
    std::istringstream in(t); Str line;
    while (std::getline(in, line)) {
        size_t k = line.find('='); if (k == Str::npos) continue;
        Str key = line.substr(0, k); int v = atoi(line.c_str() + k + 1);
        if (key == "sfx") cfg.sfxOn = v; else if (key == "sfxVol") cfg.sfxVol = v; else if (key == "music") cfg.musicOn = v; else if (key == "musicVol") cfg.musicVol = v;
        else if (key == "musicInGame") cfg.musicInGame = v; else if (key == "amb") cfg.ambOn = v; else if (key == "ambVol") cfg.ambVol = v; else if (key == "lang") cfg.lang = v;
    }
}
void GenApp::saveSettings() {
    writeFile(saveDir + "/gensek.cfg", fmt("sfx=%d\nsfxVol=%d\nmusic=%d\nmusicVol=%d\nmusicInGame=%d\namb=%d\nambVol=%d\nlang=%d\n",
              cfg.sfxOn, cfg.sfxVol, cfg.musicOn, cfg.musicVol, cfg.musicInGame, cfg.ambOn, cfg.ambVol, cfg.lang));
}
// what should be heard now: the music, the mood, the street and the desk
static void sounds() {
    Settings& c = A->cfg; bool inGame = U.screen == SC_GAME && !G.over.on;
    Str front = inGame && !G.queue.empty() ? G.queue.front().id : "";
    Str key = front.empty() ? "" : front + "|" + G.queue.front().ctx + "|" + std::to_string(G.t);
    if (key != U.lastFront) { if (!key.empty()) sfx(urgentEvent(front) ? "phone" : "teleprinter"); U.lastFront = key; }
    Str mood;
    if (inGame) {
        bool crisis = !G.wars.empty() || stability() < 25 || (G.riv.on && G.riv.stand >= 75);
        for (auto x : ssrs()) if (x->unrest >= 4) crisis = true;
        for (auto x : sats()) if (x->unrest >= 4) crisis = true;
        if (!front.empty() && urgentEvent(front)) mood = "mood_climax"; else if (crisis) mood = "mood_tense";
    }
    audio::mood(A->soundDir, mood, c.musicOn && c.musicInGame && !mood.empty(), c.musicVol * 3 / 4);
    audio::music(A->musicPath, c.musicOn && !A->musicPath.empty() && (!inGame || (c.musicInGame && mood.empty())), c.musicVol);
    bool rain = inGame && ((G.t * 7) % 5 < 2) && qtr() != 3;
    audio::ambience(A->soundDir, inGame ? (rain ? "amb_moscow_rain" : "amb_moscow") : "", c.ambOn && inGame, c.ambVol);
    audio::desk(A->soundDir, "desk_typing", c.ambOn && inGame && (U.tab == 3 || U.tab == 4) && G.queue.empty(), c.ambVol / 2);
}
void GenApp::init() {
    A = this; S = this->S;
    loadSettings();
    initData(); initEvents();
    theme();
    Str t; U.hasSave = readFile(savePath(), t) && !t.empty();
}
void GenApp::autosave() { save(); }
void GenApp::frame() {
    A = this; S = this->S;
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos); ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImVec2 o = vp->Pos, z = vp->Size;
    if (ImGui::IsKeyPressed(ImGuiKey_F11)) fullscreen = !fullscreen;
    if (U.screen == SC_TITLE) titleScreen(o, z);
    else if (U.screen == SC_CREATE) createScreen(o, z);
    else desk(o, z);
    ImGui::End();
    if (U.screen == SC_GAME) {
        if (G.over.on) overScreen(o, z);
        else if (!G.queue.empty()) eventDossier(o, z);
        if (U.confirmNew) confirmNewGame(o, z);
    }
    if (U.settings) settingsWindow(o, z);
    sounds();
}

void GenApp::debug(const std::string& cmd) {
    A = this;
    std::istringstream in(cmd); Str w; int n = 0; in >> w >> n;
    if (w == "title") U.screen = SC_TITLE;
    else if (w == "create") {
        U.nl = NewLeader{}; U.nl.name = "Grigory Orlov"; snprintf(U.name, sizeof U.name, "%s", U.nl.name.c_str());
        U.nl.born = 1879; U.nl.traits = {"ironwill", "paranoid"}; U.nl.pseed = 77; U.screen = SC_CREATE;
    } else if (w == "new") {
        NewLeader nl; nl.name = "Grigory Orlov"; nl.born = 1879; nl.traits = {"ironwill", "paranoid"}; nl.pseed = 77;
        newGame(nl, n ? (uint32_t)n : 1234); U.screen = SC_GAME; U.tab = 0;
    } else if (w == "tab") U.tab = n;
    else if (w == "poltab") U.polTab = n;
    else if (w == "settings") U.settings = n != 0;
    else if (w == "lang") A->cfg.lang = n;
    else if (w == "overlay") U.map.overlay = n;
    else if (w == "plan") { G.laws["econ"] = "plan"; setBudget("ind", 30); adoptPlan(PLAN_PRIOS[n].id, 1); }
    else if (w == "sel") U.sel = cmd.substr(4);
    else if (w == "quarters") {
        for (int i = 0; i < n && !G.over.on; i++) {
            int guard = 0;
            while (!G.queue.empty() && guard++ < 20) {
                const Event* e = event(G.queue.front().id); int pickI = 0;
                if (e) { auto ch = e->ch(G.queue.front().ctx); for (size_t k = 0; k < ch.size(); k++) if (choiceOK(ch[k], G.queue.front().ctx)) { pickI = (int)k; break; } }
                choose(pickI);
            }
            if (G.queue.empty()) endQuarter();
        }
    } else if (w == "flush") {
        int guard = 0;
        while (!G.queue.empty() && guard++ < 20) choose(0);
    }
}
