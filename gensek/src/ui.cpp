// ui.cpp - GENSEK's screens: the title, the personal file of a new General Secretary, the desk with its tabs,
// the dossiers of events, and the succession. Pure Dear ImGui and draw lists; the rules live in game.h.
#include "ui.h"
#include "game.h"
#include "gfx.h"
#include "art.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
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
    Str toast; double toastT = 0;
    bool confirmNew = false, confirmQuit = false;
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

// ---------------------------------------------------------------------------- drawing helpers
ImVec2 V(float x, float y) { return ImVec2(x, y); }
float s(float v) { return v * S; }
ImVec2 tsize(ImFont* f, const Str& t, float wrap = 0) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, wrap, t.c_str()); }
float text(ImFont* f, ImVec2 p, ImU32 c, const Str& t, float wrap = 0) {
    DL->AddText(f, f->FontSize, p, c, t.c_str(), nullptr, wrap);
    return tsize(f, t, wrap).y;
}
void textC(ImFont* f, ImVec2 c, ImU32 col, const Str& t) { ImVec2 z = tsize(f, t); DL->AddText(f, f->FontSize, V(c.x - z.x / 2, c.y - z.y / 2), col, t.c_str()); }
void textR(ImFont* f, ImVec2 p, ImU32 col, const Str& t) { ImVec2 z = tsize(f, t); DL->AddText(f, f->FontSize, V(p.x - z.x, p.y), col, t.c_str()); }
void rect(ImVec2 a, ImVec2 b, ImU32 c, float r = 0) { DL->AddRectFilled(a, b, c, r); }
void frame_(ImVec2 a, ImVec2 b, ImU32 c, float t = 1, float r = 0) { DL->AddRect(a, b, c, r, 0, t); }
void line(ImVec2 a, ImVec2 b, ImU32 c, float t = 1) { DL->AddLine(a, b, c, t); }
void paper(ImVec2 a, ImVec2 b, unsigned col = K_PAPER) { gfx::sheet(DL, a, b, rgb(col), S, true); }
void tip(const Str& t) {
    if (t.empty() || !ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort)) return;
    ImGui::BeginTooltip(); ImGui::PushTextWrapPos(s(380)); ImGui::TextUnformatted(t.c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip();
}
/** kind 0: red, 1: paper with ink border, 2: gold on black, 3: quiet (text only, underlined on hover) */
bool button(const char* id, ImVec2 p, ImVec2 z, const Str& label, int kind = 0, bool on = true, const Str& why = "", ImFont* f = nullptr) {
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
}
Str lawEffectText(const LawOpt& o) {
    static const std::map<Str,std::pair<Str,int>> L = {   // name, 1 = multiplier, 2 = target, 3 = drift
        {"ind",{"Industrial growth",1}},{"agr",{"Farm growth",1}},{"con",{"Consumer goods",1}},{"tech",{"Science",1}},{"rev",{"Revenue",1}},
        {"trade",{"Trade income",1}},{"army",{"Army fighting strength",1}},{"foodX",{"Food supply",1}},
        {"moraleT",{"Morale",2}},{"fearT",{"Fear",2}},{"culT",{"Culture",2}},{"tensionT",{"World tension",2}},{"counterT",{"Counter-intelligence",2}},
        {"natD",{"Nationalism in the republics",3}},{"corruptD",{"Corruption",3}},{"redD",{"Communists abroad",3}},{"prestigeD",{"Prestige",3}},
        {"infraD",{"Infrastructure",3}},{"inflD",{"Influence",3}},{"satStab",{"Satellite stability",3}}};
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
    text(FN.uiCaps, V(x, o.y + s(8)), rgb(0xF4C9C0), "DATE");
    text(FN.uiTitle, V(x, o.y + s(26)), rgb(K_PAPER), dateStr());
    x += s(150);
    struct R { Str l, v, t; };
    std::vector<R> rs = {
        {"TREASURY", fmt("%.0f bn rub", G.rub), "Rubles saved in the treasury, for great projects, aid and emergencies. Fed by the reserve share of the budget."},
        {"HARD CURRENCY", fmt("%.1f bn $", G.hard), "Foreign money from exports and trade agreements. Buys machinery, technology, grain and goods abroad."},
        {"POLITICAL CAPITAL", fmt("%.0f  (+%.1f)", G.pc, pcIncome()), "Your power to act at home: laws, purges, projects, campaigns. Grows faster when your authority is high. At most 15."},
        {"INFLUENCE", fmt("%.0f  (+%.1f)", G.inf, infIncome()), "Your weight abroad: overtures, treaties, trade deals, funding communists. Grows with prestige, culture and allies."},
        {"REVENUE", fmt("%.0f bn rub", revenue()), "What the state takes in each quarter, shared out by the budget."},
    };
    for (auto& r : rs) {
        float w = s(r.l == "POLITICAL CAPITAL" || r.l == "INFLUENCE" ? 150 : 125);
        ImGui::SetCursorScreenPos(V(x, o.y + s(4))); ImGui::InvisibleButton(("##r" + r.l).c_str(), V(w, s(52))); tip(r.t);
        text(FN.uiCaps, V(x, o.y + s(8)), rgb(0xF4C9C0), r.l);
        text(FN.figure, V(x, o.y + s(27)), rgb(K_PAPER), r.v);
        x += w;
    }
    bool can = G.queue.empty() && !G.over.on;
    if (button("##end", V(o.x + W - s(200), o.y + s(9)), V(s(184), s(42)), "END QUARTER", 2, can, can ? "Space bar" : "Answer the dossier first")) doEndQuarter();
    if (button("##menu", V(o.x + W - s(258), o.y + s(9)), V(s(50), s(42)), "MENU", 4, true, "Save, new game, quit", FN.uiCaps)) ImGui::OpenPopup("menu");
    if (ImGui::BeginPopup("menu")) {
        ImGui::PushFont(FN.ui);
        if (ImGui::MenuItem("Save now")) { save(); toast("Saved."); }
        if (ImGui::MenuItem(A->fullscreen ? "Leave full screen  (F11)" : "Full screen  (F11)")) A->fullscreen = !A->fullscreen;
        if (ImGui::MenuItem("New game...")) U.confirmNew = true;
        if (ImGui::MenuItem("Save and quit")) { save(); A->wantQuit = true; }
        ImGui::PopFont();
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------------------- the left column: you, and the state of the Union
void leftColumn(ImVec2 o, float w, float h) {
    paper(o, V(o.x + w, o.y + h), K_PAPER);
    float x = o.x + s(16), y = o.y + s(14), iw = w - s(32);
    drawPortrait(V(x + s(4), y + s(4)), V(s(96), s(128)), G.L.seed, G.L.fem, age(), year());
    float tx = x + s(116);
    text(FN.uiCaps, V(tx, y), rgb(K_FADED), "GENERAL SECRETARY");
    float nh = text(FN.uiTitle, V(tx, y + s(18)), rgb(K_INK), G.L.name, x + iw - tx);
    text(FN.uiSmall, V(tx, y + s(22) + nh), rgb(K_FADED), fmt("Aged %d. In office since %d.", age(), G.L.start / 4));
    Str bgN; for (auto& b : BACKGROUNDS) if (b.fac == G.L.bg) bgN = b.n;
    text(FN.uiSmall, V(tx, y + s(40) + nh), rgb(K_FADED), bgN);
    text(FN.uiCaps, V(tx, y + s(70) + nh), rgb(K_FADED), "HEALTH");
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
    auto ws = warnings();
    if (ws.empty()) text(FN.uiItalic, V(x, y), rgb(K_FADED), "Nothing urgent on your desk.", iw);
    for (auto& wn : ws) {
        if (y > o.y + h - s(40)) break;
        gfx::star(DL, V(x + s(6), y + s(9)), s(6), rgb(K_RED));
        y += text(FN.uiSmall, V(x + s(18), y), rgb(K_BAD), wn, iw - s(18)) + s(6);
    }
}

// ---------------------------------------------------------------------------- the map and a country's file
struct MapGeo { ImVec2 o; float cell; };
MapGeo drawMap(ImVec2 o, float w, float h) {
    float CW = w / 25.f, CH = std::min((h - s(34)) / 12.f, CW * 1.3f); CW = std::min(CW, CH * 1.6f);
    ImVec2 m = V(o.x + (w - CW * 25) / 2, o.y + (h - s(34) - CH * 12) / 2);
    rect(m, V(m.x + CW * 25, m.y + CH * 12), rgb(K_SEA), s(4));
    for (int i = 1; i < 25; i++) line(V(m.x + i * CW, m.y), V(m.x + i * CW, m.y + CH * 12), rgb(0xAAB7B3), 1);
    for (int i = 1; i < 12; i++) line(V(m.x, m.y + i * CH), V(m.x + CW * 25, m.y + i * CH), rgb(0xAAB7B3), 1);
    std::map<std::pair<int,int>, Country*> at;
    for (auto& c : G.C) if (!c.hidden) for (auto& x : c.cells) at[x] = &c;
    Str hover;
    ImVec2 mp = ImGui::GetIO().MousePos;
    bool inMap = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && mp.x >= m.x && mp.y >= m.y && mp.x < m.x + CW * 25 && mp.y < m.y + CH * 12;
    if (inMap) { auto i = at.find({(int)((mp.x - m.x) / CW), (int)((mp.y - m.y) / CH)}); if (i != at.end()) hover = i->second->id; }
    for (auto& kv : at) {
        Country* c = kv.second; ImVec2 a = V(m.x + kv.first.first * CW, m.y + kv.first.second * CH), b = a + V(CW, CH);
        ImU32 col = blocCol(c->b);
        rect(a, b, col);
        if (c->id == hover) rect(a, b, IM_COL32(255, 255, 255, 60));
        if (c->occ) for (float d = -CW; d < CW; d += CW / 4) line(V(a.x + std::max(0.f, d), a.y + std::max(0.f, -d) * CH / CW), V(a.x + std::min(CW, CW + d), a.y + std::min(CW, CW - d) * CH / CW), rgb(K_BLACK), s(1.5f));
    }
    // borders between countries, the Union's frontier in gold
    for (auto& kv : at) {
        Country* c = kv.second; int cx = kv.first.first, cy = kv.first.second;
        ImVec2 a = V(m.x + cx * CW, m.y + cy * CH);
        auto edge = [&](int dx, int dy, ImVec2 p0, ImVec2 p1) {
            auto j = at.find({cx + dx, cy + dy}); Country* n = j == at.end() ? nullptr : j->second;
            if (n == c) return;
            bool union_ = c->b == "ussr" && (!n || n->b != "ussr");
            if (union_) line(p0, p1, rgb(K_GOLD), s(3));
            else line(p0, p1, rgb(0x3A332C, 0.8f), s(1.2f));
        };
        edge(-1, 0, a, a + V(0, CH)); edge(1, 0, a + V(CW, 0), a + V(CW, CH));
        edge(0, -1, a, a + V(CW, 0)); edge(0, 1, a + V(0, CH), a + V(CW, CH));
    }
    // names, stars, wars
    for (auto& c : G.C) {
        if (c.hidden || c.cells.empty()) continue;
        float sx = 0, sy = 0; for (auto& x : c.cells) { sx += x.first; sy += x.second; }
        ImVec2 ctr = V(m.x + (sx / c.cells.size() + 0.5f) * CW, m.y + (sy / c.cells.size() + 0.5f) * CH);
        if (c.id == "RUS") ctr = V(m.x + 17.5f * CW, m.y + 1.6f * CH);
        Str nm = c.id == "RUS" ? "U N I O N   O F   S O V I E T   S O C I A L I S T   R E P U B L I C S" : c.n;
        bool light = c.b == "ussr" || c.b == "west" || c.b == "axis";
        ImFont* f = c.id == "RUS" ? FN.uiCaps : FN.uiSmall;
        ImVec2 z = tsize(f, nm);
        float maxw = c.cells.size() * CW;
        if (c.id == "RUS") { textC(f, ctr, rgb(0xF6D9A0), nm); textC(FN.uiSmall, V(ctr.x, ctr.y + s(18)), rgb(0xF6D9A0), "Russia (RSFSR)"); }
        else if (z.x < maxw + CW * 0.3f) textC(f, ctr, rgb(light ? 0xF7EEDB : K_INK), nm);
        else { Str ab = c.id; textC(FN.uiCaps, ctr, rgb(light ? 0xF7EEDB : K_INK), ab); }
        if (c.g == "communist" && c.b != "ussr") gfx::star(DL, V(ctr.x, ctr.y - s(14)), s(5), rgb(c.b == "sat" || c.b == "ally" ? K_REDDK : K_RED));
        for (auto& w : G.wars) if (w.foe == c.id) { icon("war", V(ctr.x + s(20), ctr.y - s(14)), s(8), rgb(K_BLACK)); }
        if (c.id == U.sel) for (auto& x : c.cells) frame_(V(m.x + x.first * CW, m.y + x.second * CH) + V(1, 1), V(m.x + (x.first + 1) * CW, m.y + (x.second + 1) * CH) - V(1, 1), rgb(K_GOLD), s(2.5f));
    }
    if (!hover.empty()) {
        Country* c = C(hover);
        ImGui::BeginTooltip();
        ImGui::PushFont(FN.uiBold); ImGui::TextUnformatted(c->n.c_str()); ImGui::PopFont();
        ImGui::Text("%s, %s", blocName(c->b).c_str(), govName(c->g).c_str());
        if (c->b == "ussr") ImGui::Text("Population %.1f million. Nationalism %.0f.%s", c->pop, c->nat, c->occ ? " Occupied by the enemy." : "");
        else ImGui::Text("Relations %+.0f. Communists %.0f. Our network %.0f.", c->r, c->red, c->net);
        ImGui::EndTooltip();
        if (ImGui::IsMouseClicked(0)) U.sel = hover;
    }
    // legend
    float lx = m.x + s(8), ly = m.y + CH * 12 + s(12);
    for (auto b : {"ussr", "sat", "ally", "neutral", "west", "axis"}) {
        rect(V(lx, ly), V(lx + s(14), ly + s(14)), blocCol(b)); frame_(V(lx, ly), V(lx + s(14), ly + s(14)), rgb(K_INK), 1);
        Str n = blocName(b); text(FN.uiSmall, V(lx + s(18), ly - s(1)), rgb(K_INK), n);
        lx += s(28) + tsize(FN.uiSmall, n).x;
    }
    return {m, CW};
}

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
    if (c->b == "ussr") {
        if (c->hasNat && !c->core) row("Nationalism", c->nat, 0, 100, goodCol(c->nat, false), false, "Over 78, with the republic unsettled and the Union unstable, it will demand independence.");
        row("Stability", c->stab, 0, 100, goodCol(c->stab), false, "How calm the republic is.");
        if (c->occ) { y += text(FN.uiBold, V(x, y), rgb(K_BAD), "Occupied by the enemy.", iw) + s(8); }
    } else {
        row("Relations", c->r, -100, 100, c->r >= 0 ? rgb(0x3E7C47) : rgb(K_BAD), true, "What their government thinks of us, from -100 to 100.");
        row("Stability", c->stab, 0, 100, goodCol(c->stab), false, "How firmly their government holds power. Unstable countries are open to revolutions and coups.");
        row("Communists", c->red, 0, 100, rgb(K_RED), false, "The strength of the communist movement there. Over about 62, in an unstable country, revolution can break out.");
        row("Our network", c->net, 0, 100, rgb(0x4A3E8E), false, "Our agents there. Needed for intelligence operations. Decays slowly.");
        row("Military power", c->p, 0, 100, rgb(0x6A6358), false, "Their armed strength, as a war would test it.");
        if (c->hasNat && c->b == "sat") row("National feeling", c->nat, 0, 100, goodCol(c->nat, false), false, "Resentment of Moscow. It erodes the satellite's stability.");
        if (c->trade) { y += text(FN.uiSmall, V(x, y), rgb(K_GOOD), fmt("Trade agreement: about %.2f bn $ a quarter.", c->e * 0.02 * lawMul("trade")), iw) + s(6); }
    }
    y += s(4);
    auto acts = countryActions(c->id);
    if (!acts.empty()) { text(FN.uiCaps, V(x, y), rgb(K_FADED), c->b == "ussr" ? "THE REPUBLIC" : "DIPLOMACY"); y += s(20); }
    for (auto& a : acts) {
        bool on = a.why.empty();
        Str lab = a.n + "   (" + costStr(a) + ")";
        if (button(("##ca" + a.id).c_str(), V(x, y), V(iw, s(30)), lab, 1, on, a.d + (on ? "" : "\n\n" + a.why))) {
            if (doCountry(a.id, c->id)) save();
        }
        y += s(34);
    }
    if (c->b != "ussr" && c->b != "sat") {
        y += s(6); text(FN.uiCaps, V(x, y), rgb(K_FADED), "INTELLIGENCE OPERATIONS"); y += s(20);
        for (auto& op : SPY) {
            Str why = spyAvail(op.id, c->id); bool on = why.empty();
            Str lab = op.n + "   (" + costStr(op) + ")";
            Str t = op.d + (op.id == "coup" ? fmt("\n\nChance of success: %.0f%%.", coupChance(*c) * 100) : fmt("\n\nChance of exposure: %.0f%%.", spyExposure(*c, op.id) * 100));
            if (button(("##sp" + op.id).c_str(), V(x, y), V(iw, s(30)), lab, 1, on, t + (on ? "" : "\n\n" + why))) { Str r = spyOp(op.id, c->id); if (!r.empty()) { toast(r); save(); } }
            y += s(34);
        }
    }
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
    chart(V(x, y), cw2, s(130), "REVENUE (BN RUB)", [](const Hist& h) { return h.rev; }, rgb(K_RED), 0, -1);
    chart(V(x + cw2 + s(10), y), cw2, s(130), "POPULATION (MILLIONS)", [](const Hist& h) { return h.pop; }, rgb(0x46658C), 0, -1);
    chart(V(x + 2 * (cw2 + s(10)), y), cw2, s(130), "MORALE", [](const Hist& h) { return h.mor; }, rgb(0x3E7C47), 0, 100);
    chart(V(x + 3 * (cw2 + s(10)), y), cw2, s(130), "STABILITY", [](const Hist& h) { return h.stab; }, rgb(0xC08B2C), 0, 100);
    y += s(146);
    // the last quarter
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "LAST QUARTER"); y += s(20);
    if (G.report.on) {
        Str r = fmt("Revenue %.0f bn rubles. Hard currency earned %.2f bn $. Treasury %+.0f bn. Population %+.2f million.", G.report.rev, G.report.earned, G.rub - G.report.rub0, G.report.pop1 - G.report.pop0);
        y += text(FN.ui, V(x, y), rgb(K_INK), r, w) + s(4);
        for (auto& n : G.report.notes) y += text(FN.ui, V(x, y), rgb(K_BAD), n, w) + s(4);
    } else y += text(FN.uiItalic, V(x, y), rgb(K_FADED), "Your first quarter in office. Set the budget, look at the laws, then end the quarter.", w) + s(4);
    y += s(10);
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "RECENT EVENTS"); y += s(20);
    int n = 0;
    for (auto& l : G.log) {
        if (n++ >= 8) break;
        text(FN.uiSmall, V(x, y + s(2)), rgb(K_FADED), dateStr(l.t));
        y += text(FN.ui, V(x + s(110), y), rgb(l.k == "bad" ? K_BAD : l.k == "good" ? K_GOOD : K_INK), l.txt, w - s(110)) + s(4);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y + s(10)));
}

void tabMap(ImVec2 o, float w, float h) {
    float fw = s(360);
    drawMap(o, w - fw - s(14), h);
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w - fw - s(14), h));
    ImGui::SetCursorScreenPos(V(o.x + w - fw, o.y));
    ImGui::BeginChild("##cfile", V(fw, h), 0);
    ImDrawList* keep = DL; DL = ImGui::GetWindowDrawList();
    ImVec2 co = ImGui::GetCursorScreenPos();
    countryFile(co, fw - s(16), s(1100));
    ImGui::SetCursorScreenPos(co); ImGui::Dummy(V(fw - s(16), s(1100)));
    DL = keep;
    ImGui::EndChild();
}

void tabEconomy(ImVec2 o, float w) {
    float x = o.x, y = o.y, lw = w * 0.52f;
    text(FN.uiTitle, V(x, y), rgb(K_INK), "The budget"); y += s(28);
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), fmt("How this quarter's revenue of %.0f bn rubles is shared out. Each sector settles at the level its share can hold.", revenue()), lw) + s(10);
    std::map<Str,Str> stat = {{"mil","army"},{"ind","industry"},{"agr","agri"},{"con","consumer"},{"inf","infra"},{"sci","tech"},{"sec","counter"},{"soc","welfare"}};
    for (auto& b : BUDGET) {
        text(FN.label, V(x, y), rgb(K_INK), b.n);
        Str now = stat.count(b.id) ? fmt("%s %.0f", statName(stat[b.id]).c_str(), G.st[stat[b.id]]) : fmt("%.1f bn a quarter", revenue() * G.budget[b.id] / 100);
        textR(FN.uiSmall, V(x + lw, y + s(3)), rgb(K_FADED), now);
        ImGui::SetCursorScreenPos(V(x, y + s(24)));
        int v = (int)G.budget[b.id];
        ImGui::PushID(b.id.c_str()); ImGui::SetNextItemWidth(lw); ImGui::PushFont(FN.bar);
        if (ImGui::SliderInt("##b", &v, 0, 60, "%d%%")) setBudget(b.id, v);
        ImGui::PopFont(); ImGui::PopID();
        tip(b.d);
        y += s(62);
    }
    // trade
    float rx = o.x + lw + s(40), rw = w - lw - s(40), ry = o.y;
    text(FN.uiTitle, V(rx, ry), rgb(K_INK), "Trade"); ry += s(28);
    ry += text(FN.uiSmall, V(rx, ry), rgb(K_FADED), "Exports earn hard currency; trade agreements (on the map) open markets and earn on their own. "
              + Str(embargo() ? "The West has an embargo while world tension is over 75." : ""), rw) + s(10);
    for (auto& e : EXPORTS) {
        bool ok = e.req();
        int lv = (int)G.exp[e.id];
        text(FN.label, V(rx, ry), rgb(ok ? K_INK : K_FADED), e.n);
        ImGui::SetCursorScreenPos(V(rx, ry)); ImGui::InvisibleButton(("##ex" + e.id).c_str(), V(rw * 0.4f, s(26))); tip(e.d + (ok ? "" : "\n\nNeeds " + e.rq));
        float bx = rx + rw * 0.42f;
        for (int l = 0; l <= 3; l++) {
            static const char* L[] = {"None", "Some", "Much", "All out"};
            if (button(fmt("##e%s%d", e.id.c_str(), l).c_str(), V(bx + l * s(66), ry), V(s(62), s(26)), L[l], lv == l ? 0 : 1, ok, ok ? fmt("Earns about %.2f bn $ a quarter", l * exportEarn(e)) : "Needs " + e.rq, FN.uiCaps)) G.exp[e.id] = l;
        }
        ry += s(34);
    }
    ry += s(10);
    text(FN.uiCaps, V(rx, ry), rgb(K_FADED), fmt("BUY ABROAD   (you have %.1f bn $)", G.hard)); ry += s(22);
    for (auto& i : IMPORTS) {
        Str why = importAvail(i);
        if (button(("##im" + i.id).c_str(), V(rx, ry), V(rw, s(30)), fmt("%s   (%.1f bn $)", i.n.c_str(), i.hard), 1, why.empty(), i.d + (why.empty() ? "" : "\n\n" + why))) { if (doImport(i.id)) save(); }
        ry += s(34);
    }
    ry += s(10);
    text(FN.uiCaps, V(rx, ry), rgb(K_FADED), "TRADE AGREEMENTS"); ry += s(22);
    auto tr = list([](const Country& c) { return c.trade; });
    if (tr.empty()) ry += text(FN.uiItalic, V(rx, ry), rgb(K_FADED), "None. Sign them on the map, with countries whose relations with us are 15 or better.", rw) + s(4);
    for (auto c : tr) { text(FN.ui, V(rx, ry), rgb(K_INK), c->n); textR(FN.ui, V(rx + rw, ry), rgb(K_GOOD), fmt("%.2f bn $", c->e * 0.02 * lawMul("trade"))); ry += s(22); }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, std::max(y, ry) - o.y + s(10)));
}

void tabLaws(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "Each law shapes the country every quarter. Changing one costs political capital, and a law cannot be changed again within the year. Point at a law for what it does and how the factions feel.", w) + s(12);
    for (auto& L : LAWS) {
        text(FN.uiCaps, V(x, y), rgb(K_FADED), L.n); y += s(20);
        float bx = x;
        for (auto& op : L.o) {
            Str why = lawAvail(L.id, op.id);
            bool cur = G.laws[L.id] == op.id;
            float bw = tsize(FN.btn, op.n).x + s(28);
            if (bx + bw > x + w) { bx = x; y += s(40); }
            Str label = op.n;
            bool can = why.empty();
            ImVec2 p = V(bx, y), z = V(bw, s(34));
            if (cur) {
                ImGui::SetCursorScreenPos(p); ImGui::InvisibleButton(("##l" + op.id).c_str(), z);
                rect(p, p + z, rgb(K_RED), s(3)); textC(FN.btn, p + z * 0.5f, rgb(K_PAPER), label);
                tip(op.n + " (in force)\n\n" + lawEffectText(op));
            } else {
                Str t = op.n + "\n\n" + lawEffectText(op) + "\n" + (can ? fmt("Enact for %d political capital.", lawCost(L.id, op.id)) : why);
                if (button(("##l" + op.id).c_str(), p, z, label, 1, can, t)) { if (enactLaw(L.id, op.id)) save(); }
                if (!can && why.rfind("From ", 0) == 0) text(FN.uiSmall, V(p.x + s(4), p.y + z.y + s(1)), rgb(K_FADED), why);
            }
            bx += bw + s(8);
        }
        y += s(58);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y));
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
        } else if (done) text(FN.uiCaps, V(cx + s(10), by + s(6)), rgb(K_GOOD), fmt("COMPLETED %d", G.built.at(p->id) / 4));
        else {
            Str why = projAvail(*p);
            if (button(("##ps" + p->id).c_str(), V(cx + s(10), by), V(cw - s(20), s(28)), why.empty() ? "Begin work" : why, why.empty() ? 0 : 1, why.empty(), "", FN.uiCaps)) { if (startProject(p->id)) save(); }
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
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "THE STATE"); y += s(22);
    float bw = (w - s(20)) / 3; i = 0;
    for (auto& a : STATE_ACTS) {
        Str why = stateAvail(a.id);
        float bx = x + (i % 3) * (bw + s(10)), by = y + (i / 3) * s(38); i++;
        Str t = a.d; auto cs = describe(a.fx); if (!cs.empty()) { t += "\n"; for (auto& c : cs) t += "\n" + c.t; }
        if (button(("##sa" + a.id).c_str(), V(bx, by), V(bw, s(32)), a.n + "  (" + costStr(a) + ")", 1, why.empty(), t + (why.empty() ? "" : "\n\n" + why))) { if (stateAct(a.id)) save(); }
    }
    y += ((i + 2) / 3) * s(38) + s(14);
    if (!G.past.empty()) {
        text(FN.uiCaps, V(x, y), rgb(K_FADED), "YOUR PREDECESSORS"); y += s(24);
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
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "COUNTRY"); text(FN.uiCaps, V(x + iw * 0.38f, y), rgb(K_FADED), "OUR NETWORK"); text(FN.uiCaps, V(x + iw * 0.72f, y), rgb(K_FADED), "COMMUNISTS");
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
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "MOBILISATION"); y += s(22);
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
    gfx::stamp(DL, V(a.x + w - s(110), a.y + s(40)), e->big ? "TOP SECRET" : "SECRET", rgb(K_RED, 0.75f), -8, FN.stamp, FN.stamp->FontSize, 1);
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
        if (!ok) { ImVec2 rq = tsize(FN.uiSmall, "Needs " + c.rq); text(FN.uiSmall, V(p.x + z.x - rq.x - s(10), p.y + s(8)), rgb(K_BAD), "Needs " + c.rq); }
        if ((hit || (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + (int)i)) && i < 9)) && ok) { choose((int)i); save(); break; }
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
    static const char* TABS[] = {"Union", "Map", "Economy", "Laws", "Projects", "Politburo", "Intelligence", "War", "Chronicle"};
    float tx = o.x + lw + s(20), tyy = top;
    for (int i = 0; i < 9; i++) {
        Str lab = TABS[i];
        if (i == 7 && !G.wars.empty()) lab += fmt(" (%d)", (int)G.wars.size());
        float tw = tsize(FN.btn, lab).x + s(30);
        ImVec2 p = V(tx, tyy), zz = V(tw, s(36));
        ImGui::SetCursorScreenPos(p);
        if (ImGui::InvisibleButton(fmt("##tab%d", i).c_str(), zz)) U.tab = i;
        bool hov = ImGui::IsItemHovered();
        rect(p, p + zz + V(0, U.tab == i ? s(6) : 0), rgb(U.tab == i ? K_PAPER : hov ? 0x5A4B40 : 0x43372F), s(4));
        textC(FN.btn, p + zz * 0.5f, rgb(U.tab == i ? K_RED : i == 7 && !G.wars.empty() ? 0xF08A7E : 0xE9DFC9), lab);
        tx += tw + s(4);
        if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_F1 + i))) U.tab = i;
    }
    ImVec2 ca = V(o.x + lw + s(20), top + s(40)), cb = V(o.x + z.x - s(8), o.y + z.y - s(8));
    paper(ca, cb, K_PAPER);
    ImVec2 io = ca + V(s(20), s(16));
    ImVec2 iz = cb - ca - V(s(30), s(26));
    ImGui::SetCursorScreenPos(io);
    bool noScroll = U.tab == 1 || U.tab == 6;
    ImGui::BeginChild("##content", iz, 0, noScroll ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse : 0);
    DL = ImGui::GetWindowDrawList();
    ImVec2 co = ImGui::GetCursorScreenPos();
    float cw = iz.x - (noScroll ? 0 : s(18));
    switch (U.tab) {
        case 0: tabUnion(co, cw); break;
        case 1: tabMap(co, cw, iz.y); break;
        case 2: tabEconomy(co, cw); break;
        case 3: tabLaws(co, cw); break;
        case 4: tabProjects(co, cw); break;
        case 5: tabPolitburo(co, cw); break;
        case 6: tabIntel(co, cw, iz.y); break;
        case 7: tabWar(co, cw); break;
        case 8: tabChronicle(co, cw); break;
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
        if (button("##cont", V(x, y), V(bw, s(48)), "CONTINUE", 2)) {
            Str t; if (readFile(savePath(), t) && loadText(t)) { U.screen = SC_GAME; U.tab = 0; } else { toast("The saved game could not be read."); U.hasSave = false; }
        }
        y += s(60);
    }
    if (button("##new", V(x, y), V(bw, s(48)), "NEW GAME", U.hasSave ? 1 : 2)) {
        U.nl = NewLeader{}; G.seed = (uint32_t)(ImGui::GetTime() * 1e6) ^ 0x9E3779B9u;
        U.nl.name = randomName(false); snprintf(U.name, sizeof U.name, "%s", U.nl.name.c_str());
        U.nl.born = 1878; U.nl.traits = randomTraits(); U.nl.pseed = (uint32_t)(rnd() * 4e9); U.nl.bg = "hard"; U.nl.origin = "RUS";
        U.screen = SC_CREATE;
    }
    y += s(60);
    if (button("##quit", V(x, y), V(bw, s(40)), "Quit", 4, true, "", FN.btn)) A->wantQuit = true;
    text(FN.uiSmall, V(o.x + s(16), o.y + z.y - s(26)), rgb(0xE9B5A8), "Version " GENSEK_VERSION ". A game of alternative history: real events may come, or not, depending on you.");
    if (!U.toast.empty() && ImGui::GetTime() - U.toastT < 5) text(FN.uiBold, V(x, y + s(50)), rgb(K_GOLD), U.toast);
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
    text(FN.uiCaps, V(x, y), rgb(K_RED), "CENTRAL COMMITTEE OF THE RUSSIAN COMMUNIST PARTY (BOLSHEVIKS)   ·   PERSONAL FILE"); y += s(24);
    text(FN.serif, V(x, y), rgb(K_INK), "The new General Secretary, April 1922"); y += s(46);
    gfx::stamp(DL, V(a.x + w - s(140), a.y + s(60)), "APPROVED", rgb(K_RED, 0.7f), -10, FN.stamp, FN.stamp->FontSize, 1, "POLITBURO");
    // the portrait
    int ageNow = 1922 - U.nl.born;
    drawPortrait(V(x + s(4), y + s(4)), V(s(180), s(240)), U.nl.pseed, U.nl.fem, ageNow, 1922);
    if (button("##face", V(x, y + s(256)), V(s(188), s(30)), "Another face", 1, true, "", FN.uiCaps)) U.nl.pseed = (uint32_t)(rnd() * 4e9);
    float fx = x + s(220), fw = w * 0.42f;
    // name
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "NAME");
    ImGui::SetCursorScreenPos(V(fx, y + s(18))); ImGui::SetNextItemWidth(fw - s(110)); ImGui::PushFont(FN.ui);
    if (ImGui::InputText("##name", U.name, sizeof U.name)) U.nl.name = U.name;
    ImGui::PopFont();
    if (button("##rname", V(fx + fw - s(100), y + s(18)), V(s(100), s(30)), "Random", 1, true, "", FN.uiCaps)) { U.nl.name = randomName(U.nl.fem); snprintf(U.name, sizeof U.name, "%s", U.nl.name.c_str()); }
    y += s(62);
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "SEX");
    if (button("##man", V(fx, y + s(18)), V(s(90), s(30)), "Man", U.nl.fem ? 1 : 0, true, "", FN.uiCaps)) U.nl.fem = 0;
    if (button("##woman", V(fx + s(96), y + s(18)), V(s(90), s(30)), "Woman", U.nl.fem ? 0 : 1, true, "", FN.uiCaps)) U.nl.fem = 1;
    text(FN.uiCaps, V(fx + s(220), y), rgb(K_FADED), fmt("BORN %d  (AGED %d IN 1922)", U.nl.born, ageNow));
    ImGui::SetCursorScreenPos(V(fx + s(220), y + s(18))); ImGui::SetNextItemWidth(fw - s(220)); ImGui::PushFont(FN.bar);
    ImGui::SliderInt("##born", &U.nl.born, 1862, 1892, "%d"); ImGui::PopFont();
    tip("Older leaders have less time; younger ones, more. Health declines faster after 60, and much faster after 70.");
    y += s(62);
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "NATIONALITY"); y += s(18);
    float ox = fx;
    for (auto& og : ORIGINS) {
        float bw = tsize(FN.uiCaps, og.second).x + s(20);
        if (ox + bw > fx + fw) { ox = fx; y += s(34); }
        if (button(("##o" + og.first).c_str(), V(ox, y), V(bw, s(30)), og.second, U.nl.origin == og.first ? 0 : 1, true, "Your home republic starts a little less nationalist.", FN.uiCaps)) U.nl.origin = og.first;
        ox += bw + s(6);
    }
    y += s(46);
    text(FN.uiCaps, V(fx, y), rgb(K_FADED), "BACKGROUND"); y += s(18);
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
        text(FN.uiCaps, V(tx, ty), rgb(side == 0 ? K_GOOD : K_BAD), side == 0 ? "STRENGTHS" : "WEAKNESSES"); ty += s(20);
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
    if (button("##go", V(a.x + w - s(270), by), V(s(234), s(44)), "TAKE OFFICE", 2, ok, ok ? "" : "Give a name and balance the character")) {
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
    text(FN.uiCaps, V(x, y), rgb(K_FADED), "THE VERDICT OF HISTORY"); y += s(24);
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
            if (button(fmt("##pick%d", (int)i).c_str(), V(rx + rw - s(130), ry + ch - s(46)), V(s(118), s(34)), "CHOOSE", 0)) {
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
void GenApp::init() {
    A = this; S = this->S;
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
