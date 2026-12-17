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
#include "../third_party/stb_image.h"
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
/** A mood as a badge colour: green when loyal, through amber, to deep red at the break. */
ImU32 moodCol(int st) { static const unsigned M_[] = {0x3E7C47, 0xB8862A, 0xCF6A26, 0xB3171B, 0x6E0B0E}; return rgb(M_[std::max(0, std::min(4, st))]); }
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
    bool file = false;                   // the chosen country's file open over the map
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
    if (t.size() > 3 && t.compare(t.size() - 3, 3, "  *") == 0) return tr(t.substr(0, t.size() - 3)) + "  *";
    auto units = [](Str u) {
        static const std::pair<const char*, const char*> U[] = {{" bn rubles", " млрд руб."}, {" bn rub", " млрд руб."}, {" bn $", " млрд $"}, {" PC", " ПК"},
            {" influence", " влияния"}, {" last quarter", " за квартал"}};
        for (auto& w : U) for (size_t at; (at = u.find(w.first)) != Str::npos; ) u.replace(at, strlen(w.first), w.second);
        return u;
    };
    // "Label  (cost)": the label, then the cost
    size_t k = t.find("  (");
    if (k != Str::npos && k > 0) { Str head = t.substr(0, k); while (!head.empty() && head.back() == ' ') head.pop_back(); size_t sp = t.find('(', k);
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
/** A person's name in the player's language: the names the game deals out, then a letter-by-letter guess for one typed in. */
Str who(const Str& n) {
    if (!A || A->cfg.lang != 1) return n;
    static const std::map<Str,Str> M = {{"Aleksandr","Александр"},{"Andrei","Андрей"},{"Anatoly","Анатолий"},{"Boris","Борис"},{"Dmitry","Дмитрий"},{"Fyodor","Фёдор"},{"Georgy","Георгий"},{"Grigory","Григорий"},{"Ivan","Иван"},{"Konstantin","Константин"},{"Lavrenty","Лаврентий"},{"Leonid","Леонид"},{"Mikhail","Михаил"},{"Nikita","Никита"},{"Nikolai","Николай"},{"Oleg","Олег"},{"Pavel","Павел"},{"Pyotr","Пётр"},{"Semyon","Семён"},{"Sergei","Сергей"},{"Valentin","Валентин"},{"Vasily","Василий"},{"Viktor","Виктор"},{"Vladimir","Владимир"},{"Vyacheslav","Вячеслав"},{"Yakov","Яков"},{"Yegor","Егор"},{"Yuri","Юрий"},{"Zurab","Зураб"},{"Avtandil","Автандил"},{"Bogdan","Богдан"},{"Taras","Тарас"},{"Nurlan","Нурлан"},{"Rustam","Рустам"},{"Arkady","Аркадий"},{"Aleksandra","Александра"},{"Anna","Анна"},{"Galina","Галина"},{"Lyudmila","Людмила"},{"Nadezhda","Надежда"},{"Olga","Ольга"},{"Valentina","Валентина"},{"Yekaterina","Екатерина"},{"Zoya","Зоя"},{"Raisa","Раиса"},{"Tamara","Тамара"},{"Larisa","Лариса"},{"Abramov","Абрамов"},{"Andreyev","Андреев"},{"Arkhipov","Архипов"},{"Belov","Белов"},{"Bogdanov","Богданов"},{"Chernov","Чернов"},{"Danilov","Данилов"},{"Durov","Дуров"},{"Fedotov","Федотов"},{"Glebov","Глебов"},{"Gorshkov","Горшков"},{"Ignatov","Игнатов"},{"Kalinin","Калинин"},{"Kirillov","Кириллов"},{"Kovalenko","Коваленко"},{"Kozlov","Козлов"},{"Kuznetsov","Кузнецов"},{"Lebedev","Лебедев"},{"Lukin","Лукин"},{"Makarov","Макаров"},{"Morozov","Морозов"},{"Nikitin","Никитин"},{"Orlov","Орлов"},{"Panin","Панин"},{"Petrenko","Петренко"},{"Polyakov","Поляков"},{"Rybakov","Рыбаков"},{"Savin","Савин"},{"Sokolov","Соколов"},{"Tarasov","Тарасов"},{"Tikhonov","Тихонов"},{"Ustinov","Устинов"},{"Vasiliev","Васильев"},{"Volkov","Волков"},{"Yegorov","Егоров"},{"Zaitsev","Зайцев"},{"Zhukovsky","Жуковский"},{"Gvishiani","Гвишиани"},{"Kunayev","Кунаев"},{"Rashidov","Рашидов"},{"Shevchuk","Шевчук"},{"Melnyk","Мельник"},{"Aliyev","Алиев"},{"Petrosyan","Петросян"},{"Zhukovskaya","Жуковская"}};
    Str out, w; std::istringstream in(n);
    while (in >> w) {
        if (!out.empty()) out += " ";
        auto it = M.find(w);
        if (it != M.end()) { out += it->second; continue; }
        if (w.size() > 1 && w.back() == 'a' && (it = M.find(w.substr(0, w.size() - 1))) != M.end()) { out += it->second + "а"; continue; }
        out += gfx::ru(w);
    }
    return out;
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
ImU32 goodCol(double v, bool highGood = true);
Str fnum(double v, int dec = 0);
// ---------------------------------------------------------------------------- the widget kit
/** A colour lightened (f > 0) or darkened (f < 0), keeping its alpha. */
ImU32 shade(ImU32 c, float f) {
    int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, a = c >> 24;
    auto m = [&](int v) { return (int)std::clamp(f >= 0 ? v + (255 - v) * f : v * (1 + f), 0.0f, 255.0f); };
    return IM_COL32(m(r), m(g), m(b), a);
}
void vgrad(ImVec2 a, ImVec2 b, ImU32 top, ImU32 bot) { DL->AddRectFilledMultiColor(a, b, top, top, bot, bot); }
/** A soft shadow under a rectangle, as if it lay on the desk. */
void softShadow(ImVec2 a, ImVec2 b, float r, float depth = 1) {
    for (int i = 3; i >= 1; i--) DL->AddRectFilled(a + V(0, s(i * depth)), b + V(s(i * 0.6f * depth), s(i * 1.4f * depth)), IM_COL32(40, 25, 10, (int)(22 * depth)), r + s(i));
}
/** A card: a printed slip lying on the sheet. accent paints a strip down its left edge. */
void card(ImVec2 a, ImVec2 b, unsigned fill = K_CARD, unsigned edge = 0xCDBF9C, float edgeW = 1, unsigned accent = 0) {
    softShadow(a, b, s(3), 0.8f);
    ImU32 f = rgb(fill);
    DL->AddRectFilled(a, b, f, s(3));
    vgrad(a + V(s(1), s(1)), V(b.x - s(1), a.y + std::min(s(26), (b.y - a.y) * 0.5f)), shade(f, 0.35f), f);
    DL->AddLine(a + V(s(3), s(1)), V(b.x - s(3), a.y + s(1)), IM_COL32(255, 255, 255, 150));
    if (accent) DL->AddRectFilled(a, V(a.x + s(4), b.y), rgb(accent), s(3), ImDrawFlags_RoundCornersLeft);
    DL->AddRect(a, b, rgb(edge), s(3), 0, edgeW);
}
/** kind 0: red enamel, 1: card with an ink edge, 2: black lacquer and gold, 3: quiet (text only, underlined on hover),
    4: light text on the dark header. Raised, with a shadow; pressed, it sinks. */
bool button(const char* id, ImVec2 p, ImVec2 z, const Str& label0, int kind = 0, bool on = true, const Str& why = "", ImFont* f = nullptr) {
    Str label = tr(label0);
    ImGui::SetCursorScreenPos(p);
    bool hit = ImGui::InvisibleButton(id, z);
    bool hov = ImGui::IsItemHovered() && on, down = ImGui::IsItemActive() && on;
    if (!f) f = FN.btn;
    float r = s(3);
    ImVec2 q = down ? p + V(0, s(1)) : p;
    ImU32 fg;
    if (kind < 3) {
        if (on && !down) { DL->AddRectFilled(p + V(0, s(1)), p + z + V(0, s(3)), IM_COL32(30, 15, 5, kind == 1 ? 40 : 70), r + s(1)); }
        ImU32 base, edge, top;
        if (kind == 0) { base = rgb(on ? (hov ? 0xC41E23 : K_RED) : 0xB8A898); edge = rgb(on ? 0x6E0B0E : 0x9C8D7E); fg = rgb(on ? 0xFFF4E0 : 0xEFE6D6); }
        else if (kind == 1) { base = rgb(on ? (hov ? 0xFFFBEF : 0xF8F1DF) : 0xE6DECD); edge = rgb(on ? (hov ? K_RED : 0xA8977A) : 0xD0C6B2); fg = rgb(on ? (hov ? K_RED : K_INK) : 0xA0978A); }
        else { base = rgb(on ? (hov ? 0x2E2924 : 0x1B1815) : 0x5E5850); edge = rgb(on ? K_GOLD : 0x8A826F); fg = rgb(on ? (hov ? 0xFFD873 : K_GOLD) : 0xB0A890); }
        top = shade(base, kind == 1 ? 0.6f : 0.18f);
        DL->AddRectFilled(q, q + z, base, r);
        vgrad(q + V(s(1), s(1)), V(q.x + z.x - s(1), q.y + z.y * 0.55f), top, base);
        if (on) DL->AddLine(q + V(r, s(1.5f)), V(q.x + z.x - r, q.y + s(1.5f)), IM_COL32(255, 255, 255, kind == 1 ? 200 : 60));
        DL->AddRect(q, q + z, edge, r, 0, kind == 2 ? s(1.5f) : s(1));
        if (kind == 2 && on) DL->AddRect(q + V(s(3), s(3)), q + z - V(s(3), s(3)), rgb(K_GOLD, 0.35f), r);
    } else if (kind == 4) fg = rgb(on ? (hov ? K_GOLD : 0xF4E6D0) : 0x9A9282);
    else fg = rgb(on ? (hov ? K_RED : K_INK) : 0x9A9282);
    ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, z.x - s(12), label.c_str());
    ImVec2 tp = V(std::round(q.x + (z.x - ts.x) / 2), std::round(q.y + (z.y - ts.y) / 2));
    if (kind == 0 && on) DL->AddText(f, f->FontSize, tp + V(0, s(1)), IM_COL32(60, 0, 0, 140), label.c_str(), nullptr, z.x - s(12));
    if (kind == 2 && on) DL->AddText(f, f->FontSize, tp + V(0, s(1)), IM_COL32(0, 0, 0, 200), label.c_str(), nullptr, z.x - s(12));
    DL->AddText(f, f->FontSize, tp, fg, label.c_str(), nullptr, z.x - s(12));
    if (kind >= 3 && hov) line(V(tp.x, tp.y + ts.y), V(tp.x + ts.x, tp.y + ts.y), fg);
    if (!why.empty()) tip(why);
    if (hit && on) sfx("click");
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return hit && on;
}
/** A gauge: an inset trough with a lit fill and tick marks at every tenth. */
void bar(ImVec2 p, float w, float h, double v, double lo, double hi, ImU32 col, bool centre = false) {
    h = std::max(h, s(6));
    ImVec2 e = p + V(w, h);
    DL->AddRectFilled(p, e, rgb(0xD6C9A8), s(2));
    DL->AddRectFilledMultiColor(p, V(e.x, p.y + h * 0.5f), IM_COL32(90, 70, 40, 70), IM_COL32(90, 70, 40, 70), IM_COL32(90, 70, 40, 0), IM_COL32(90, 70, 40, 0));
    double f = (v - lo) / (hi - lo); f = clamp(f, 0, 1);
    auto fill = [&](float x0, float x1) {
        if (x1 - x0 < 0.5f) return;
        DL->AddRectFilled(V(x0, p.y), V(x1, e.y), col, s(2));
        vgrad(V(x0, p.y), V(x1, p.y + h * 0.45f), shade(col, 0.35f), col);
        DL->AddLine(V(x0 + s(1), e.y - s(0.5f)), V(x1 - s(1), e.y - s(0.5f)), shade(col, -0.35f));
    };
    if (centre) {
        float mid = p.x + w * (float)((0 - lo) / (hi - lo)), x = p.x + w * (float)f;
        fill(std::min(mid, x), std::max(mid, x));
        line(V(mid, p.y - s(3)), V(mid, e.y + s(3)), rgb(K_INK), s(1.5f));
    } else fill(p.x, p.x + w * (float)f);
    if (w > s(60)) for (int i = 1; i < 10; i++) { float x = std::round(p.x + w * i / 10); DL->AddLine(V(x, p.y), V(x, p.y + h * (i == 5 ? 0.7f : 0.4f)), IM_COL32(60, 40, 20, 60)); }
    DL->AddRect(p, e, IM_COL32(110, 90, 60, 90), s(2));
}
/** A heading: Oswald, a red block before it, and a double rule out to `w` (or under the words alone). */
float heading(ImVec2 p, const Str& t, float w = 0, ImU32 col = 0) {
    ImFont* f = FN.disp;
    ImVec2 z = tsize(f, t);
    DL->AddRectFilled(V(p.x, p.y + s(3)), V(p.x + s(4), p.y + z.y - s(3)), rgb(K_RED));
    text(f, V(p.x + s(10), p.y - s(1)), col ? col : rgb(K_INK), t);
    float y = p.y + z.y * 0.5f + s(1), x0 = p.x + s(18) + z.x, x1 = w > 0 ? p.x + w : x0 + s(40);
    if (x1 > x0) { line(V(x0, y - s(1.5f)), V(x1, y - s(1.5f)), rgb(0xB9A985)); line(V(x0, y + s(1.5f)), V(x1, y + s(1.5f)), rgb(0xB9A985)); }
    return z.y;
}
/** A banner: a crimson ribbon across the sheet, a gold edge beneath, its name in cream. */
float banner(ImVec2 p, float w, const Str& t) {
    float h = s(30);
    ImVec2 a = p, b = V(p.x + w, p.y + h);
    DL->AddRectFilled(a + V(0, s(2)), b + V(0, s(3)), IM_COL32(40, 10, 5, 50), s(2));
    vgrad(a, b, rgb(0xA8161B), rgb(0x7E0E11));
    DL->AddLine(V(a.x, a.y + s(0.5f)), V(b.x, a.y + s(0.5f)), IM_COL32(255, 210, 190, 70));
    rect(V(a.x, b.y - s(2)), b, rgb(0xC9982E));
    gfx::star(DL, V(a.x + s(16), a.y + h / 2), s(6), rgb(K_GOLD));
    text(FN.disp, V(a.x + s(30), a.y + s(3)), IM_COL32(0, 0, 0, 90), t);
    text(FN.disp, V(a.x + s(30), a.y + s(2)), rgb(0xFFF1D8), t);
    return h;
}
/** A dial: an instrument face with green, amber and red sectors, its needle and its number. */
void dial(ImVec2 c, float r, double v, bool highGood, const Str& label) {
    const float PI = 3.14159265f, a0 = PI * 0.82f, a1 = PI * 2.18f;
    DL->AddCircleFilled(c + V(0, s(2)), r + s(4), IM_COL32(40, 25, 10, 50), 48);
    DL->AddCircleFilled(c, r + s(3), rgb(0x8C7A5A), 48);
    DL->AddCircleFilled(c, r + s(1.5f), rgb(0xD9C9A2), 48);
    DL->AddCircleFilled(c, r, rgb(0xF7F0DC), 48);
    auto ang = [&](double t) { return a0 + (a1 - a0) * (float)clamp(t, 0, 1); };
    auto arc = [&](double t0, double t1, ImU32 col) {
        DL->PathClear(); DL->PathArcTo(c, r * 0.80f, ang(t0), ang(t1), 20); DL->PathStroke(col, 0, r * 0.13f);
    };
    unsigned good = 0x4E8A55, mid = 0xD3A03A, bad = 0xC03A2E;
    if (highGood) { arc(0, 0.35, rgb(bad, 0.85f)); arc(0.35, 0.6, rgb(mid, 0.85f)); arc(0.6, 1, rgb(good, 0.85f)); }
    else { arc(0, 0.4, rgb(good, 0.85f)); arc(0.4, 0.65, rgb(mid, 0.85f)); arc(0.65, 1, rgb(bad, 0.85f)); }
    for (int i = 0; i <= 10; i++) {
        float a = ang(i / 10.0), r0 = r * (i % 5 == 0 ? 0.56f : 0.64f);
        line(c + V(std::cos(a) * r0, std::sin(a) * r0), c + V(std::cos(a) * r * 0.70f, std::sin(a) * r * 0.70f), rgb(K_INK, 0.7f), s(i % 5 == 0 ? 1.5f : 1));
    }
    float a = ang(v / 100.0);
    ImVec2 tipP = c + V(std::cos(a) * r * 0.86f, std::sin(a) * r * 0.86f), side = V(-std::sin(a), std::cos(a)) * s(2.5f);
    DL->AddTriangleFilled(c + side + V(0, s(1.5f)), c - side + V(0, s(1.5f)), tipP + V(0, s(1.5f)), IM_COL32(0, 0, 0, 50));
    DL->AddTriangleFilled(c + side, c - side, tipP, rgb(0x2A1A12));
    DL->AddCircleFilled(c, s(4), rgb(K_RED)); DL->AddCircleFilled(c, s(1.6f), rgb(K_GOLD));
    textC(FN.figure, V(c.x, c.y + r * 0.46f), goodCol(v, highGood), fnum(v));
    textC(FN.dispSm, V(c.x, c.y + r + s(14)), rgb(K_INK), label);
}
ImU32 goodCol(double v, bool highGood) {
    double g = highGood ? v : 100 - v;
    return rgb(g >= 60 ? 0x3E7C47 : g >= 35 ? 0xC08B2C : K_BAD);
}
Str fnum(double v, int dec) { return dec ? fmt("%.*f", dec, v) : fmt("%.0f", std::round(v)); }
Str signed_(double v, int dec = 0) { Str n = fnum(std::fabs(v), dec); return (v > 0.0001 ? "+" : v < -0.0001 ? "-" : "") + n; }

/** How tall a row of chips will be, wrapped to maxW. */
float chipsH(float maxW, const std::vector<Chip>& cs) {
    if (cs.empty()) return 0;
    float x = 0, y = 0, h = FN.uiSmall->FontSize + s(4);
    for (auto& c : cs) { float zx = tsize(FN.uiSmall, c.t).x; if (x + zx + s(10) > maxW && x > 0) { x = 0; y += h + s(4); } x += zx + s(14); }
    return y + h;
}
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
    } else if (pic == "rail") {
        line(V(c.x - r * 0.55f, c.y + r), V(c.x - r * 0.15f, c.y - r), col, s(2.5f)); line(V(c.x + r * 0.55f, c.y + r), V(c.x + r * 0.15f, c.y - r), col, s(2.5f));
        for (int k = 0; k < 5; k++) { float t = k / 4.0f, yy = c.y + r - t * r * 2, hw = r * (0.75f - t * 0.45f); line(V(c.x - hw, yy), V(c.x + hw, yy), col, s(2)); }
    } else if (pic == "rocket") {
        DL->AddTriangleFilled(V(c.x, c.y - r), V(c.x - r * 0.28f, c.y - r * 0.35f), V(c.x + r * 0.28f, c.y - r * 0.35f), col);
        rect(V(c.x - r * 0.28f, c.y - r * 0.35f), V(c.x + r * 0.28f, c.y + r * 0.55f), col);
        DL->AddTriangleFilled(V(c.x - r * 0.28f, c.y + r * 0.1f), V(c.x - r * 0.65f, c.y + r * 0.75f), V(c.x - r * 0.28f, c.y + r * 0.55f), col);
        DL->AddTriangleFilled(V(c.x + r * 0.28f, c.y + r * 0.1f), V(c.x + r * 0.65f, c.y + r * 0.75f), V(c.x + r * 0.28f, c.y + r * 0.55f), col);
        DL->AddTriangleFilled(V(c.x - r * 0.18f, c.y + r * 0.6f), V(c.x + r * 0.18f, c.y + r * 0.6f), V(c.x, c.y + r), col);
    } else if (pic == "wave") {
        rect(V(c.x - r, c.y - r * 0.8f), V(c.x + r, c.y - r * 0.2f), col);
        for (int k = 0; k < 3; k++) { float yy = c.y + k * r * 0.35f; for (int j = 0; j < 4; j++) { float x0 = c.x - r + j * r * 0.5f; DL->AddBezierQuadratic(V(x0, yy), V(x0 + r * 0.125f, yy - r * 0.2f), V(x0 + r * 0.25f, yy), col, s(2)); DL->AddBezierQuadratic(V(x0 + r * 0.25f, yy), V(x0 + r * 0.375f, yy + r * 0.2f), V(x0 + r * 0.5f, yy), col, s(2)); } }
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

/** A medallion: a crimson disc in a gold ring, its picture struck in gold. Faded when its work is done. */
void medallion(ImVec2 c, float r, const Str& pic, bool faded = false) {
    DL->AddCircleFilled(c + V(0, s(2)), r + s(2), IM_COL32(40, 20, 10, 60), 40);
    DL->AddCircleFilled(c, r, rgb(faded ? 0x9C8F72 : 0xC9982E), 40);
    DL->AddCircleFilled(c, r - s(3), rgb(faded ? 0x5E574C : 0x8E1014), 40);
    DL->AddCircle(c, r - s(6), rgb(faded ? 0xB8AE98 : K_GOLD, 0.45f), 40, s(1));
    DL->AddCircleFilled(c - V(r * 0.25f, r * 0.35f), r * 0.55f, IM_COL32(255, 255, 255, 14), 24);
    icon(pic, c, r * 0.5f, rgb(faded ? 0xD8D0BE : K_GOLD));
}
Str imageDir();
/** A photograph for a great project, from the same prints as the dossiers. */
Str projPhoto(const Str& id) {
    static const std::map<Str,Str> P = {{"goelro","factory"},{"turksib","rail"},{"dnepro","factory"},{"magnit","factory"},{"tractor","farm"},{"canal","rail"},
        {"metro","kremlin"},{"stalinline","war"},{"evac","factory"},{"tank","war"},{"abomb","atom"},{"hbomb","atom"},{"icbm","atom"},{"sputnik","space"},
        {"vostok","space"},{"moon","space"},{"station","space"},{"virgin","farm"},{"housing","kremlin"},{"oil","factory"},{"pipeline","rail"},{"gas","rail"},
        {"rbmk","atom"},{"safety","atom"},{"ogas","science"},{"bam","rail"},{"aral","farm"},{"univ","science"},{"olymp","crowd"},{"consumer","factory"}};
    auto i = P.find(id); if (i == P.end()) return "";
    static std::map<Str, int> have; static bool scanned = false;
    if (!scanned) {
        scanned = true; std::error_code ec;
        for (auto& f : std::filesystem::directory_iterator(std::filesystem::u8path(imageDir() + "/photos"), ec)) {
            Str n = f.path().filename().u8string(); size_t u = n.rfind('_');
            if (u != Str::npos && n.size() > 4 && n.substr(n.size() - 4) == ".jpg") have[n.substr(0, u)]++;
        }
    }
    if (!have.count(i->second)) return "";
    uint32_t h = 2166136261u; for (unsigned char c : id) { h ^= c; h *= 16777619u; }
    return fmt("photos/%s_%d.jpg", i->second.c_str(), (int)((h >> 3) % (uint32_t)have[i->second]));
}
Str projPic(const Str& id) {
    static const std::map<Str,Str> P = {{"goelro","science"},{"turksib","rail"},{"dnepro","wave"},{"magnit","factory"},{"tractor","famine"},{"canal","wave"},
        {"metro","kremlin"},{"stalinline","war"},{"evac","factory"},{"tank","war"},{"abomb","atom"},{"hbomb","atom"},{"icbm","rocket"},{"sputnik","space"},
        {"vostok","rocket"},{"moon","space"},{"station","space"},{"virgin","famine"},{"housing","kremlin"},{"oil","factory"},{"pipeline","rail"},{"gas","rail"},
        {"rbmk","atom"},{"safety","atom"},{"ogas","chart"},{"bam","rail"},{"aral","wave"},{"univ","science"},{"olymp","crowd"},{"consumer","factory"}};
    auto i = P.find(id); return i == P.end() ? "star" : i->second;
}

// ---------------------------------------------------------------------------- the theme
void tabGlyph(int i, ImVec2 c, float r, ImU32 col);
// ---------------------------------------------------------------------------- pictures from the images folder
Str imageDir() { return A && !A->soundDir.empty() ? A->soundDir + "/../images" : Str("images"); }
ImTextureID imageTex(const Str& file) {
    return gfx::tex("img:" + file, [file] {
        Img im; Str bytes;
        if (!readFile(imageDir() + "/" + file, bytes)) return im;
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
        if (!px) return im;
        im.w = w; im.h = h; im.px.resize((size_t)w * h);
        std::memcpy(im.px.data(), px, (size_t)w * h * 4);
        stbi_image_free(px);
        return im;
    });
}

// ---------------------------------------------------------------------------- the war room's metalwork
/** A rivet: a dome of steel catching the light from the top left. */
void rivet(ImVec2 c, float r) {
    DL->AddCircleFilled(c + V(s(0.6f), s(0.9f)), r, IM_COL32(0, 0, 0, 120), 12);
    DL->AddCircleFilled(c, r, rgb(0x5B5D52), 12);
    DL->AddCircleFilled(c - V(r * 0.3f, r * 0.3f), r * 0.5f, rgb(0x9A9C8A), 10);
}
/** Gunmetal: a frame of dark painted steel `t` thick around a..b, bevelled, with rivets and a brass line inside. */
void chrome(ImVec2 a, ImVec2 b, float t) {
    DL->AddRectFilled(a + V(s(3), s(5)), b + V(s(5), s(8)), IM_COL32(0, 0, 0, 90), s(4));
    DL->AddRectFilled(a + V(s(1), s(2)), b + V(s(2), s(3)), IM_COL32(0, 0, 0, 110), s(4));
    vgrad(a, b, rgb(0x3A3D34), rgb(0x23251F));
    gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), a, b, 256 * S, IM_COL32(255, 255, 255, 14));
    // the bevel: lit on top and left, dark below and right
    line(V(a.x, a.y + s(0.5f)), V(b.x, a.y + s(0.5f)), rgb(0x6E7262)); line(V(a.x + s(0.5f), a.y), V(a.x + s(0.5f), b.y), rgb(0x5A5E50));
    line(V(a.x, b.y - s(0.5f)), V(b.x, b.y - s(0.5f)), rgb(0x0E0F0C)); line(V(b.x - s(0.5f), a.y), V(b.x - s(0.5f), b.y), rgb(0x0E0F0C));
    ImVec2 ia = a + V(t, t), ib = b - V(t, t);
    line(V(ia.x - s(1), ia.y - s(1)), V(ib.x + s(1), ia.y - s(1)), rgb(0x0E0F0C)); line(V(ia.x - s(1), ia.y - s(1)), V(ia.x - s(1), ib.y + s(1)), rgb(0x0E0F0C));
    line(V(ia.x - s(1), ib.y + s(1)), V(ib.x + s(1), ib.y + s(1)), rgb(0x5A5E50)); line(V(ib.x + s(1), ia.y - s(1)), V(ib.x + s(1), ib.y + s(1)), rgb(0x5A5E50));
    DL->AddRect(ia - V(s(3), s(3)), ib + V(s(3), s(3)), rgb(0xB08A3E, 0.55f), 0, 0, s(1));
    float rr = std::max(s(2.2f), t * 0.22f);
    for (ImVec2 c : {V(a.x + t / 2, a.y + t / 2), V(b.x - t / 2, a.y + t / 2), V(a.x + t / 2, b.y - t / 2), V(b.x - t / 2, b.y - t / 2)}) rivet(c, rr);
    for (float x = a.x + s(150); x < b.x - s(80); x += s(170)) { rivet(V(x, a.y + t / 2), rr * 0.8f); rivet(V(x, b.y - t / 2), rr * 0.8f); }
    for (float y = a.y + s(150); y < b.y - s(80); y += s(170)) { rivet(V(a.x + t / 2, y), rr * 0.8f); rivet(V(b.x - t / 2, y), rr * 0.8f); }
}
/** A name plate of red enamel in brass, with a glyph: the title of a window. Returns its width. */
float plaque(ImVec2 p, float h, const Str& title, int glyphTab) {
    float tw = tsize(FN.disp, title).x, w = tw + s(glyphTab >= 0 ? 58 : 34);
    ImVec2 a = p, b = p + V(w, h);
    DL->AddRectFilled(a + V(s(2), s(3)), b + V(s(2), s(3)), IM_COL32(0, 0, 0, 110), s(2));
    vgrad(a, b, rgb(0xC9982E), rgb(0x8A6420));
    ImVec2 ia = a + V(s(2), s(2)), ib = b - V(s(2), s(2));
    vgrad(ia, ib, rgb(0xA3161B), rgb(0x6E0B0E));
    DL->AddRectFilledMultiColor(ia, V(ib.x, ia.y + (ib.y - ia.y) * 0.45f), IM_COL32(255, 255, 255, 40), IM_COL32(255, 255, 255, 40), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
    DL->AddRect(ia + V(s(2), s(2)), ib - V(s(2), s(2)), rgb(0xE2B23C, 0.5f), 0, 0, s(1));
    float x = a.x + s(16);
    if (glyphTab >= 0) { tabGlyph(glyphTab, V(x + s(6), a.y + h / 2), s(7), rgb(0xF2CF6A)); x += s(24); }
    text(FN.disp, V(x, a.y + (h - FN.disp->FontSize) / 2 + s(1)), IM_COL32(0, 0, 0, 120), title);
    text(FN.disp, V(x, a.y + (h - FN.disp->FontSize) / 2 - s(0.5f)), rgb(0xFBE7B5), title);
    return w;
}
/** A round brass button with a cross, for closing a window. */
bool closeKnob(const char* id, ImVec2 c) {
    float r = s(12);
    ImGui::SetCursorScreenPos(c - V(r, r));
    bool hit = ImGui::InvisibleButton(id, V(2 * r, 2 * r));
    bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    DL->AddCircleFilled(c + V(s(1), s(2)), r, IM_COL32(0, 0, 0, 110), 20);
    DL->AddCircleFilled(c, r, rgb(hov ? 0xE2B23C : 0xB08A3E), 20);
    DL->AddCircleFilled(c, r - s(2.5f), rgb(hov ? 0xA3161B : 0x2B2D26), 20);
    float k = r * 0.38f;
    line(c - V(k, k), c + V(k, k), rgb(0xF2CF6A), s(2)); line(c + V(-k, k), c + V(k, -k), rgb(0xF2CF6A), s(2));
    if (hit) sfx("click");
    return hit;
}
/** A window of the war room over the map: steel frame, red plate, paper inside. Returns the paper's corners. */
void warWindow(ImVec2 a, ImVec2 b, const Str& title, int glyphTab, ImVec2& ia, ImVec2& ib, bool* closed = nullptr) {
    float t = s(12);
    chrome(a, b, t);
    ia = a + V(t, t); ib = b - V(t, t);
    rect(ia, ib, rgb(K_PAPER));
    gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), ia, ib, 256 * S, IM_COL32(255, 255, 255, 60));
    vgrad(ia, V(ib.x, ia.y + s(10)), IM_COL32(0, 0, 0, 50), IM_COL32(0, 0, 0, 0));
    if (!title.empty()) plaque(V(a.x + s(22), a.y - s(14)), s(34), title, glyphTab);
    if (closed && closeKnob(("##x" + title).c_str(), V(b.x - s(22), a.y + s(2)))) *closed = true;
}

/** The red flag, waving: a mesh of strips that ripple away from the staff, lit by their slope. */
void flag(ImVec2 p, float w, float h, float t) {
    const int N = 28;
    auto Y = [&](float u) { return std::sin(u * 6.0f - t * 3.1f) * h * 0.07f * u + std::sin(u * 11.0f - t * 4.3f) * h * 0.025f * u; };
    auto slope = [&](float u) { return std::cos(u * 6.0f - t * 3.1f) * 0.6f * u + std::cos(u * 11.0f - t * 4.3f) * 0.3f * u; };
    // the staff
    rect(V(p.x - s(4), p.y - s(4)), V(p.x - s(1), p.y + h + s(14)), rgb(0x8A6420));
    DL->AddCircleFilled(V(p.x - s(2.5f), p.y - s(5)), s(3), rgb(0xE2B23C));
    for (int i = 0; i < N; i++) {
        float u0 = (float)i / N, u1 = (float)(i + 1) / N;
        float x0 = p.x + u0 * w, x1 = p.x + u1 * w;
        float y0 = Y(u0), y1 = Y(u1);
        float l = 1.0f + slope((u0 + u1) / 2) * 0.35f;
        int r = std::min(255, (int)(196 * l)), g = std::min(255, (int)(22 * l)), bb = std::min(255, (int)(26 * l));
        ImVec2 q[4] = {V(x0, p.y + y0), V(x1, p.y + y1), V(x1, p.y + h + y1 * 0.8f), V(x0, p.y + h + y0 * 0.8f)};
        DL->AddConvexPolyFilled(q, 4, IM_COL32(r, g, bb, 255));
    }
    // the hammer, sickle and star near the staff, where the cloth barely moves
    float cy = p.y + h * 0.3f + Y(0.18f);
    gfx::hammerSickle(DL, V(p.x + w * 0.2f, cy + h * 0.05f), h * 0.42f, rgb(0xF2CF6A));
    gfx::star(DL, V(p.x + w * 0.2f, p.y + h * 0.1f + Y(0.2f)), h * 0.08f, IM_COL32(0, 0, 0, 0), 0, rgb(0xF2CF6A), s(1));
    // a shadow along the lower edge
    for (int i = 0; i < N; i++) {
        float u0 = (float)i / N, u1 = (float)(i + 1) / N;
        line(V(p.x + u0 * w, p.y + h + Y(u0) * 0.8f), V(p.x + u1 * w, p.y + h + Y(u1) * 0.8f), IM_COL32(60, 0, 0, 160), s(1));
    }
}

/** A layer over the map: a child window, so the map below takes no clicks meant for it. */
void beginLayer(const char* id, ImVec2 a, ImVec2 b) {
    ImGui::SetCursorScreenPos(a);
    ImGui::BeginChild(id, b - a, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
}
void endLayer() { ImGui::EndChild(); DL = ImGui::GetWindowDrawList(); }

/** Text in spaced capitals with a halo, as an atlas letters its countries. */
void mapText(ImFont* f, ImVec2 c, ImU32 col, ImU32 halo, const Str& t0, float spacing) {
    Str t = tr(t0);
    // capitals: Latin by toupper, Cyrillic by its fixed offsets
    std::vector<unsigned> cps;
    for (const char* q = t.c_str(); *q;) { unsigned cp = 0; int n = ImTextCharFromUtf8(&cp, q, nullptr); if (n <= 0) break; q += n;
        if (cp < 128) cp = (unsigned)toupper((int)cp); else if (cp >= 0x430 && cp <= 0x44F) cp -= 0x20; else if (cp == 0x451) cp = 0x401;
        cps.push_back(cp); }
    float sz = f->FontSize, total = 0;
    for (unsigned cp : cps) total += f->GetCharAdvance((ImWchar)cp) + spacing;
    total -= spacing;
    float x = c.x - total / 2, y = c.y - sz / 2;
    char buf[8];
    for (unsigned cp : cps) {
        ImTextCharToUtf8(buf, cp);
        if (halo & IM_COL32_A_MASK)
            for (int k = 0; k < 8; k++) { float a = k * 0.785398f; DL->AddText(f, sz, V(x + std::cos(a) * s(1.4f), y + std::sin(a) * s(1.4f)), halo, buf); }
        DL->AddText(f, sz, V(x, y), col, buf);
        x += f->GetCharAdvance((ImWchar)cp) + spacing;
    }
}
float mapTextW(ImFont* f, const Str& t0, float spacing) {
    Str t = tr(t0); float total = 0; int k = 0;
    for (const char* q = t.c_str(); *q; k++) { unsigned cp = 0; int n = ImTextCharFromUtf8(&cp, q, nullptr); if (n <= 0) break; q += n;
        if (cp < 128) cp = (unsigned)toupper((int)cp); else if (cp >= 0x430 && cp <= 0x44F) cp -= 0x20; total += f->GetCharAdvance((ImWchar)cp) + spacing; }
    return total - (k ? spacing : 0);
}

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

/** A lever: a slotted track, the share filled in red, and a brass knob to drag. Returns true when moved. */
bool lever(const char* id, ImVec2 p, float w, int& v, int lo, int hi, const Str& why = "") {
    float h = s(26), ty = p.y + h / 2;
    ImGui::SetCursorScreenPos(p); ImGui::InvisibleButton(id, V(w, h));
    bool act = ImGui::IsItemActive(), hov = ImGui::IsItemHovered(), moved = false;
    if (act) {
        int nv = lo + (int)std::round(std::clamp((ImGui::GetIO().MousePos.x - p.x - s(8)) / (w - s(16)), 0.0f, 1.0f) * (hi - lo));
        if (nv != v) { v = nv; moved = true; }
    }
    if (hov) { ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); float wh = ImGui::GetIO().MouseWheel; if (wh != 0) { v = std::clamp(v + (wh > 0 ? 1 : -1), lo, hi); moved = true; } }
    if (ImGui::IsItemDeactivated()) sfx("click");
    if (!why.empty()) tip(why);
    float x0 = p.x + s(8), x1 = p.x + w - s(8), kx = x0 + (x1 - x0) * (v - lo) / float(hi - lo);
    // the slot
    DL->AddRectFilled(V(x0 - s(3), ty - s(5)), V(x1 + s(3), ty + s(5)), rgb(0x4A3B2A), s(5));
    DL->AddRectFilled(V(x0 - s(2), ty - s(4)), V(x1 + s(2), ty + s(4)), rgb(0x2A2018), s(4));
    if (kx > x0) { DL->AddRectFilled(V(x0 - s(2), ty - s(3)), V(kx, ty + s(3)), rgb(0xB3171B), s(3)); DL->AddLine(V(x0, ty - s(2)), V(kx, ty - s(2)), rgb(0xE05A50, 0.8f)); }
    for (int i = 0; i <= 12; i++) { float x = x0 + (x1 - x0) * i / 12; DL->AddLine(V(x, ty + s(7)), V(x, ty + s(i % 3 == 0 ? 11 : 9)), rgb(0x8C7A5A, 0.8f)); }
    // the knob
    ImVec2 kc = V(kx, ty);
    DL->AddCircleFilled(kc + V(s(1), s(2.5f)), s(9), IM_COL32(0, 0, 0, 70), 24);
    DL->AddCircleFilled(kc, s(9), rgb(0x8A6A24), 24);
    DL->AddCircleFilled(kc - V(s(0.5f), s(1)), s(7.5f), rgb(act || hov ? 0xF0CC6A : 0xD9AE4A), 24);
    DL->AddCircleFilled(kc - V(s(2), s(3)), s(3), IM_COL32(255, 250, 220, 120), 12);
    DL->AddLine(kc - V(0, s(4)), kc + V(0, s(4)), rgb(0x6A4E18), s(1.5f));
    return moved;
}
/** A row of joined switches: one lit at a time. Returns the choice, or -1. */
int segmented(const char* id, ImVec2 p, float w, float h, const std::vector<Str>& labels, int cur, bool on = true, std::function<Str(int)> why = nullptr) {
    int n = (int)labels.size(), pick = -1; float sw = w / n;
    softShadow(p, p + V(w, h), s(3), 0.5f);
    DL->AddRectFilled(p, p + V(w, h), rgb(on ? 0xEFE6CF : 0xE2DACA), s(3));
    for (int i = 0; i < n; i++) {
        ImVec2 a = V(p.x + i * sw, p.y), b = V(p.x + (i + 1) * sw, p.y + h);
        ImGui::SetCursorScreenPos(a); bool hit = ImGui::InvisibleButton(fmt("%s%d", id, i).c_str(), b - a);
        bool hov = ImGui::IsItemHovered() && on;
        if (why) tip(why(i));
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImDrawFlags fl = i == 0 ? ImDrawFlags_RoundCornersLeft : i == n - 1 ? ImDrawFlags_RoundCornersRight : ImDrawFlags_RoundCornersNone;
        if (i == cur) {
            DL->AddRectFilled(a, b, rgb(on ? 0x9E1418 : 0xA89A8A), s(3), fl);
            vgrad(a, V(b.x, a.y + h * 0.5f), IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 0));
        } else {
            vgrad(a + V(0, s(1)), V(b.x, a.y + h * 0.5f), IM_COL32(255, 255, 255, hov ? 160 : 110), IM_COL32(255, 255, 255, 0));
        }
        if (i > 0) DL->AddLine(V(a.x, a.y + s(3)), V(a.x, b.y - s(3)), rgb(0xA8977A, 0.8f));
        textC(FN.uiCaps, (a + b) * 0.5f + V(0, i == cur ? s(1) : 0), rgb(i == cur ? 0xFFF4E0 : on ? (hov ? K_RED : K_INK) : 0xA0978A), labels[i]);
        if (hit && on && i != cur) { pick = i; sfx("click"); }
    }
    DL->AddRect(p, p + V(w, h), rgb(on ? 0x8C7A5A : 0xCFC5B1), s(3));
    return pick;
}

// ---------------------------------------------------------------------------- the top bar
Str partyName() {
    int y = year();
    return y < 1925 ? "Russian Communist Party (Bolsheviks)" : y < 1952 ? "All-Union Communist Party (Bolsheviks)" : "Communist Party of the Soviet Union";
}
Str partyAbbr() {
    int y = year(); bool ru = A && A->cfg.lang == 1;
    return y < 1925 ? (ru ? "РКП(б)" : "RCP(b)") : y < 1952 ? (ru ? "ВКП(б)" : "VKP(b)") : (ru ? "КПСС" : "CPSU");
}
/** Small glyphs for the header's figures: 0 treasury, 1 hard currency, 2 political capital, 3 influence, 4 revenue. */
void glyph(int k, ImVec2 c, float r, ImU32 col) {
    if (k == 0) { for (int i = 0; i < 3; i++) { ImVec2 e = c + V(0, r * 0.55f - i * r * 0.45f); DL->AddEllipseFilled(e, V(r, r * 0.38f), col); DL->AddEllipse(e, V(r, r * 0.38f), rgb(0x7A0D10), 0, 16, s(1)); } }
    else if (k == 1) { DL->AddRectFilled(c - V(r * 1.1f, r * 0.62f), c + V(r * 1.1f, r * 0.62f), col, s(1.5f)); DL->AddCircle(c, r * 0.4f, rgb(0x7A0D10), 12, s(1.2f)); }
    else if (k == 2) gfx::star(DL, c, r, col);
    else if (k == 3) { DL->AddCircle(c, r, col, 20, s(1.6f)); DL->AddEllipse(c, V(r * 0.42f, r), col, 0, 16, s(1.2f)); line(c - V(r, 0), c + V(r, 0), col, s(1.2f)); }
    else { DL->AddTriangleFilled(c + V(-r * 0.8f, -r * 0.2f), c + V(r * 0.8f, -r * 0.2f), c + V(0, r * 0.9f), col); DL->AddRectFilled(c + V(-r * 0.3f, -r), c + V(r * 0.3f, -r * 0.15f), col); }
}
void topBar(ImVec2 o, float W) {
    float H = s(74);
    // dark steel, a red enamel band at the foot, a brass rule, and its shadow on the map
    vgrad(o, V(o.x + W, o.y + H), rgb(0x34372F), rgb(0x1B1C18));
    gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), o, V(o.x + W, o.y + H), 256 * S, IM_COL32(255, 255, 255, 16));
    line(V(o.x, o.y + s(0.5f)), V(o.x + W, o.y + s(0.5f)), rgb(0x6E7262));
    vgrad(V(o.x, o.y + H), V(o.x + W, o.y + H + s(10)), IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 0));
    vgrad(V(o.x, o.y + H - s(7)), V(o.x + W, o.y + H - s(1)), rgb(0x9E1418), rgb(0x6E0B0E));
    line(V(o.x, o.y + H - s(7)), V(o.x + W, o.y + H - s(7)), rgb(0xE2B23C));
    line(V(o.x, o.y + H - s(0.5f)), V(o.x + W, o.y + H - s(0.5f)), rgb(0xB08A3E));
    for (float rx = o.x + s(12); rx < o.x + W; rx += s(240)) rivet(V(rx, o.y + s(8)), s(2.2f));
    // the flag over the Kremlin, and under it the Party's name
    flag(V(o.x + s(20), o.y + s(11)), s(70), s(44), (float)ImGui::GetTime());
    text(FN.dispBig, V(o.x + s(104), o.y + s(9)), IM_COL32(0, 0, 0, 120), partyAbbr());
    text(FN.dispBig, V(o.x + s(104), o.y + s(7)), rgb(0xF2CF6A), partyAbbr());
    text(FN.dispSm, V(o.x + s(105), o.y + s(40)), rgb(0xA8A08A), "Central Committee");
    ImGui::SetCursorScreenPos(V(o.x + s(10), o.y + s(6))); ImGui::InvisibleButton("##party", V(s(190), s(60))); tip("The General Secretary of the Central Committee of the " + partyName() + ".");
    // the desk calendar: a page torn off each quarter
    float x = o.x + s(214);
    {
        ImVec2 a = V(x, o.y + s(9)), b = V(x + s(92), o.y + H - s(13));
        DL->AddRectFilled(a + V(s(2), s(3)), b + V(s(2), s(3)), IM_COL32(0, 0, 0, 80), s(3));
        DL->AddRectFilled(a, b, rgb(0xF6EFDC), s(3));
        DL->AddRectFilled(a, V(b.x, a.y + s(17)), rgb(0x2A2320), s(3), ImDrawFlags_RoundCornersTop);
        static const char* SEASON[] = {"Winter", "Spring", "Summer", "Autumn"};
        textC(FN.dispSm, V((a.x + b.x) / 2, a.y + s(8)), rgb(0xF6E3B4), SEASON[qtr() - 1]);
        textC(FN.calSm, V((a.x + b.x) / 2, a.y + s(17) + (b.y - a.y - s(17)) / 2), rgb(K_INK), std::to_string(year()));
        for (int i = 0; i < 4; i++) DL->AddCircleFilled(V(b.x - s(8), a.y + s(23) + i * s(7)), s(2), i < qtr() ? rgb(K_RED) : rgb(0xCDBF9C));
        DL->AddCircleFilled(V(a.x + s(18), a.y), s(3), rgb(0x9A9080)); DL->AddCircleFilled(V(b.x - s(18), a.y), s(3), rgb(0x9A9080));
        ImGui::SetCursorScreenPos(a); ImGui::InvisibleButton("##cal", b - a); tip(dateStr() + fmt(". Quarter %d of the year.", qtr()));
    }
    x += s(116);
    struct R { Str l, v, d, t; };
    std::vector<R> rs = {
        {"Treasury", fmt("%.0f", G.rub), "bn rub", "Rubles saved in the treasury, for great projects, aid and emergencies. Fed by the reserve share of the budget."},
        {"Hard currency", fmt("%.1f", G.hard), "bn $", "Foreign money from exports and trade agreements. Buys machinery, technology, grain and goods abroad."},
        {"Political capital", fmt("%.0f", G.pc), fmt("+%.1f", pcIncome()), "Your power to act at home: laws, purges, projects, campaigns. Grows faster when your authority is high. At most 15."},
        {"Influence", fmt("%.0f", G.inf), fmt("+%.1f", infIncome()), "Your weight abroad: overtures, treaties, trade deals, funding communists. Grows with prestige, culture and allies."},
        {"Revenue", fmt("%.0f", revenue()), "bn rub", "What the state takes in each quarter, shared out by the budget."},
    };
    for (size_t i = 0; i < rs.size(); i++) {
        auto& r = rs[i];
        float w = s(i == 2 ? 150 : 128);
        ImGui::SetCursorScreenPos(V(x, o.y + s(6))); ImGui::InvisibleButton(("##r" + r.l).c_str(), V(w - s(8), s(60))); tip(r.t);
        bool hov = ImGui::IsItemHovered();
        glyph((int)i, V(x + s(9), o.y + s(20)), s(6.5f), rgb(hov ? 0xFFE08A : K_GOLD));
        text(FN.dispSm, V(x + s(22), o.y + s(10)), rgb(0xA8A08A), r.l);
        float vw = tsize(FN.dispBig, r.v).x;
        text(FN.dispBig, V(x, o.y + s(28)), IM_COL32(0, 0, 0, 80), r.v);
        text(FN.dispBig, V(x, o.y + s(26)), rgb(0xFFF3DC), r.v);
        text(FN.uiCaps, V(x + vw + s(5), o.y + s(38)), rgb(r.d[0] == '+' ? 0x9FCB7A : 0xA8A08A), r.d);
        if (i + 1 < rs.size()) { float sx = x + w - s(12); line(V(sx, o.y + s(14)), V(sx, o.y + H - s(18)), IM_COL32(0, 0, 0, 120)); line(V(sx + s(1), o.y + s(14)), V(sx + s(1), o.y + H - s(18)), IM_COL32(255, 255, 255, 22)); }
        x += w;
    }
    bool can = G.queue.empty() && !G.over.on;
    if (button("##end", V(o.x + W - s(206), o.y + s(12)), V(s(190), s(46)), "End quarter", 2, can, can ? "Space bar" : "Answer the dossier first", FN.disp)) doEndQuarter();
    if (can) gfx::star(DL, V(o.x + W - s(186), o.y + s(35)), s(6), rgb(K_GOLD));
    if (button("##year", V(o.x + W - s(282), o.y + s(12)), V(s(68), s(46)), "+1 year", 1, can, "Play four quarters, stopping at the first dossier", FN.disp)) playYear();
    if (button("##menu", V(o.x + W - s(346), o.y + s(12)), V(s(56), s(46)), "Menu", 4, true, "Save, settings, new game, quit", FN.disp)) ImGui::OpenPopup("menu");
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
    // a manila folder, and the personal file clipped inside it
    {
        ImVec2 fa = o, fb = V(o.x + w, o.y + h);
        chrome(fa, fb, s(8));
        ImVec2 ma = fa + V(s(8), s(8)), mb = fb - V(s(8), s(8));
        DL->AddRectFilled(ma, mb, rgb(0xCDB27A));
        gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), ma, mb, 256 * S, IM_COL32(255, 255, 255, 60));
        paper(ma + V(s(6), s(6)), mb - V(s(6), s(6)), K_PAPER);
    }
    float x = o.x + s(30), y = o.y + s(26), iw = w - s(60);
    text(FN.tiny, V(x, y), rgb(K_FADED), tr("CC") + " " + partyAbbr() + "  ·  " + tr("Personal file"));
    textR(FN.tiny, V(x + iw, y), rgb(K_RED), fmt("No. %d", (int)G.past.size() + 1));
    y += s(26);
    ImVec2 pz = V(s(84), s(112));
    gfx::photo(DL, portrait(G.L.seed, G.L.fem, age(), year()), V(x + s(6), y + s(6)), pz, -2.5f, S, true);
    float tx = x + s(108);
    text(FN.uiCaps, V(tx, y + s(2)), rgb(K_RED), "General Secretary");
    float nh = text(FN.uiTitle, V(tx, y + s(18)), rgb(K_INK), who(G.L.name), x + iw - tx);
    text(FN.small, V(tx, y + s(24) + nh), rgb(K_FADED), tr("Aged") + fmt(" %d", age()));
    text(FN.tiny, V(tx, y + s(43) + nh), rgb(K_FADED), tr("In office since") + fmt(" %d", G.L.start / 4));
    Str bgN; for (auto& b : BACKGROUNDS) if (b.fac == G.L.bg) bgN = b.n;
    text(FN.uiItalic, V(tx, y + s(62) + nh), rgb(K_INK), bgN);
    float hy = y + pz.y + s(34);
    text(FN.uiCaps, V(x, hy - s(19)), rgb(K_FADED), "Health");
    textR(FN.uiCaps, V(x + iw, hy - s(19)), goodCol(G.L.health), fnum(G.L.health));
    bar(V(x, hy), iw, s(7), G.L.health, 0, 100, goodCol(G.L.health));
    ImGui::SetCursorScreenPos(V(x, hy - s(20))); ImGui::InvisibleButton("##hl", V(iw, s(30)));
    tip(fmt("Health %.0f of 100. It falls faster with age; at nothing, you die. Rest at the Black Sea (Politburo tab) restores some.", G.L.health));
    y += pz.y + s(54);
    // traits, stamped into the file
    float tx2 = x;
    int k = 0;
    for (auto& id : G.L.traits) {
        const Trait* t = trait(id); if (!t) continue;
        ImVec2 z = tsize(FN.uiCaps, t->n);
        if (tx2 + z.x + s(14) > x + iw) { tx2 = x; y += s(26); }
        ImVec2 a = V(tx2, y), b = V(tx2 + z.x + s(14), y + s(21));
        ImU32 ink = rgb(t->v > 0 ? 0x2F6B3A : 0xA8231B, 0.85f);
        int st = DL->VtxBuffer.Size;
        DL->AddRect(a, b, ink, s(2), 0, s(1.5f));
        DL->AddRect(a + V(s(2), s(2)), b - V(s(2), s(2)), rgb(t->v > 0 ? 0x2F6B3A : 0xA8231B, 0.35f), s(1));
        text(FN.uiCaps, V(tx2 + s(7), y + s(2)), ink, t->n);
        gfx::rotateSince(DL, st, (a + b) * 0.5f, (k++ % 2 ? 1.2f : -1.0f));
        ImGui::SetCursorScreenPos(a); ImGui::InvisibleButton(("##t" + id).c_str(), b - a); tip(t->n + ": " + t->d);
        tx2 = b.x + s(8);
    }
    y += s(34);
    // the vital signs, on six instruments
    heading(V(x, y), "The state of the Union", iw); y += s(32);
    struct G_ { Str n; double v; bool high; Str t; };
    double stab = stability(), auth = authority();
    std::vector<G_> gs = {
        {"Stability", stab, true, "Will the state hold? Built from morale, fear and prestige. Below 18 for six quarters and the Union starts to come apart."},
        {"Authority", auth, true, "How firmly the Politburo backs you: each faction's support, weighted by its power. Below about 28, plots begin."},
        {"Morale", G.st["morale"], true, "How the people feel: food, goods, homes, health, glory; less fear, corruption and war."},
        {"Food", G.st["food"], true, "Grain for the people. Under 35 there are queues; under 22 there is famine and people die."},
        {"Fear", G.st["fear"], false, "How afraid people are of the state. It keeps order but chills morale and culture."},
        {"Tension", G.st["tension"], false, "World tension: how close the world is to war. Above 75 the West embargoes trade; near 100 the missiles may fly."},
    };
    float cw = iw / 3, r = std::min(cw * 0.5f - s(9), s(33));
    for (size_t i = 0; i < gs.size(); i++) {
        auto& g = gs[i];
        ImVec2 c = V(x + cw * (i % 3) + cw / 2, y + r + s(2) + (i / 3) * (r * 2 + s(34)));
        dial(c, r, g.v, g.high, g.n);
        ImGui::SetCursorScreenPos(c - V(cw / 2, r)); ImGui::InvisibleButton(("##g" + g.n).c_str(), V(cw, r * 2 + s(22))); tip(g.n + fmt(": %.0f. ", g.v) + g.t);
    }
    y += (r * 2 + s(34)) * 2 + s(4);
    // the promises made to the last Congress
    const Congress& K = G.cong;
    if (!K.pr.empty()) {
        heading(V(x, y), "Promises to the Party", iw - s(70));
        textR(FN.uiSmall, V(x + iw, y + s(3)), rgb(K_FADED), fmt("judged %d", K.next / 4));
        ImGui::SetCursorScreenPos(V(x, y)); ImGui::InvisibleButton("##prom", V(iw, s(20)));
        tip("Made at the " + congressName(K.held) + fmt(" in %d. The ", K.at / 4) + congressName(K.num) + fmt(" will judge them in %d.", K.next / 4)
            + " Each kept brings political capital, prestige and goodwill; each broken costs you the support of those who wanted it.");
        y += s(30);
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
        y += s(10);
    }
    // what now
    heading(V(x, y), "What now", iw); y += s(30);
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
bool lightOn(ImU32 col);
void countryFile(ImVec2 o, float w, float h) {
    Country* c = C(U.sel); if (!c || c->hidden) { U.sel = "POL"; c = C(U.sel); }
    paper(o, V(o.x + w, o.y + h), K_CARD);
    float x = o.x + s(16), y = o.y + s(12), iw = w - s(32);
    {   // the file's cover band, in the colour of its bloc
        ImU32 bc = blocCol(c->b); ImVec2 a = o, b = V(o.x + w, o.y + s(58));
        vgrad(a, b, shade(bc, 0.12f), shade(bc, -0.18f));
        DL->PushClipRect(a, b, true);
        for (float hx = a.x - s(58); hx < b.x; hx += s(6)) line(V(hx, b.y), V(hx + s(58), a.y), IM_COL32(0, 0, 0, 14));
        DL->PopClipRect();
        rect(V(a.x, b.y), V(b.x, b.y + s(3)), rgb(0xC9982E));
        bool light = lightOn(bc);
        text(FN.uiBig, V(x, a.y + s(9)), IM_COL32(0, 0, 0, light ? 70 : 0), c->n);
        text(FN.uiBig, V(x, a.y + s(8)), light ? rgb(0xFFF4E0) : rgb(K_INK), c->n);
        if (c->b == "ussr" || c->b == "sat") gfx::star(DL, V(b.x - s(26), a.y + s(29)), s(11), rgb(K_GOLD));
        y = b.y + s(10);
    }
    Str sub = tr(blocName(c->b)) + ", " + tr(govName(c->g)) + (c->a.empty() ? "" : " (" + c->a + ")") + fmt(tr(". %.1f million people.").c_str(), c->pop);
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
        heading(V(x, y), "Mood"); textR(FN.uiBold, V(x + iw, y - s(2)), unrestCol(c->unrest), moodName(*c)); y += s(30);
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
        heading(V(x, y), A && A->cfg.lang == 1 ? Str("Нужды народа") : "What the " + adjOf(c->id) + " people need"); y += s(30);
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
            y += text(FN.uiSmall, V(x, y), rgb(K_FADED), tr(sec) + fmt(tr(" %.0f%% of its wealth reaches Moscow.").c_str(), unrestRevenue(*c) * 100), iw) + s(6);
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
    if (!acts.empty()) { heading(V(x, y), c->b == "ussr" ? "The republic" : "Diplomacy"); y += s(30); }
    for (auto& a : acts) {
        bool on = a.why.empty();
        Str lab = a.n + "   (" + costStr(a) + ")";
        if (button(("##ca" + a.id).c_str(), V(x, y), V(iw, s(30)), lab, 1, on, a.d + (on ? "" : "\n\n" + a.why))) {
            if (doCountry(a.id, c->id)) save();
        }
        y += s(34);
    }
    if (c->b != "ussr" && c->b != "sat") {
        y += s(6); heading(V(x, y), "Intelligence operations"); y += s(30);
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

// the map's projection (Robinson, centred on 10 E, 56 S to 84 N), as tools/make_map.py builds it
static float robX(float lat) {
    static const float RX[] = {1.0000f, 0.9986f, 0.9954f, 0.9900f, 0.9822f, 0.9730f, 0.9600f, 0.9427f, 0.9216f, 0.8962f, 0.8679f, 0.8350f, 0.7986f, 0.7597f, 0.7186f, 0.6732f, 0.6213f, 0.5722f, 0.5322f};
    float a = std::min(std::fabs(lat), 90.f) / 5; int i = std::min((int)a, 17); return RX[i] + (RX[i + 1] - RX[i]) * (a - i);
}
static float robY(float lat) {
    static const float RY[] = {0.0000f, 0.0620f, 0.1240f, 0.1860f, 0.2480f, 0.3100f, 0.3720f, 0.4340f, 0.4958f, 0.5571f, 0.6176f, 0.6769f, 0.7346f, 0.7903f, 0.8435f, 0.8936f, 0.9394f, 0.9761f, 1.0000f};
    float a = std::min(std::fabs(lat), 90.f) / 5; int i = std::min((int)a, 17); return -1.3523f * (RY[i] + (RY[i + 1] - RY[i]) * (a - i)) * (lat < 0 ? -1.f : 1.f);
}
static const float RAD = 3.14159265f / 180;
static float geoSpan() { return 0.8487f * (181.5f + 180) * RAD; }
float geoX(float lon, float lat) { return (0.8487f * robX(lat) * (lon - 10) * RAD + 0.8487f * 180 * RAD) / geoSpan(); }
float geoY(float lat) { return (robY(lat) - robY(84)) / geoSpan(); }

void drawWorld(ImVec2 o, float w, float h, bool live = true, float ctlL = -1, float ctlR = -1) {
    if (ctlL < 0) ctlL = o.x; if (ctlR < 0) ctlR = o.x + w;
    auto& M = U.map;
    float base = w / geo::MAP_W;
    if (M.zoom <= 0) {   // first view: the map fills the height, centred between Germany and China
        M.zoom = std::max(1.0f, h / (geo::MAP_H * base));
        int a = pieceIndex("GER"), b = pieceIndex("CHN");
        M.cx = (geo::PIECES[a].lx + geo::PIECES[b].lx) / 2; M.cy = (geo::PIECES[a].ly + geo::PIECES[b].ly) / 2 - 0.02f;
        M.cx -= ((ctlL + ctlR) / 2 - (o.x + w / 2)) / (base * M.zoom);   // centred in the open sea between the side panels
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
    bool hov = false;
    if (live) { ImGui::InvisibleButton("##world", V(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight); hov = ImGui::IsItemHovered(); }
    ImGuiIO& io = ImGui::GetIO();
    if (live && ImGui::IsItemActive() && (ImGui::IsMouseDragging(0, 4) || ImGui::IsMouseDragging(1, 2))) { M.cx -= io.MouseDelta.x / Z; M.cy -= io.MouseDelta.y / Z; M.dragged = true; }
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
    if (hov && ImGui::IsMouseReleased(0) && !M.dragged && hoverC) { if (U.sel != hoverC->id) sfx("click"); U.sel = hoverC->id; U.file = true; }
    if (!ImGui::IsMouseDown(0) && !ImGui::IsMouseDown(1)) M.dragged = false;

    DL->PushClipRect(o, o + V(w, h), true);
    // the old atlas sheet: relief, shallows and the sea, baked by tools/make_relief.py
    ImTextureID baseT = imageTex("map_base.jpg"), shadeT = imageTex("map_shade.png");
    rect(o, o + V(w, h), rgb(0x1E2422));
    if (baseT) DL->AddImage(baseT, toS(0, 0), toS(geo::MAP_W, geo::MAP_H));
    else DL->AddRectFilledMultiColor(toS(0, 0), toS(geo::MAP_W, geo::MAP_H), rgb(0xA9BEC0), rgb(0xA9BEC0), rgb(0x9DB3B6), rgb(0x9DB3B6));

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
        if (!owner[i]) return IM_COL32(0, 0, 0, 0);
        ImU32 c = overlayCol(*owner[i], M.overlay);
        c = (c & 0x00FFFFFF) | ((ImU32)(baseT ? 212 : 255) << 24);   // the relief shows through the colour
        if (i == hoverP) { ImVec4 f = ImGui::ColorConvertU32ToFloat4(c); f.x = std::min(1.f, f.x * 1.12f + 0.05f); f.y = std::min(1.f, f.y * 1.12f + 0.05f); f.z = std::min(1.f, f.z * 1.12f + 0.05f); c = ImGui::ColorConvertFloat4ToU32(f); }
        return c;
    };
    float thin = std::max(0.6f, std::min(1.4f, 0.45f * M.zoom)) * S;
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i]) fill(i, colOf(i));
    if (shadeT) DL->AddImage(shadeT, toS(0, 0), toS(geo::MAP_W, geo::MAP_H));
    for (int i = 1; i < 36; i++) { ImVec2 a = toS(geo::MAP_W * i / 36, 0), b = toS(geo::MAP_W * i / 36, geo::MAP_H); line(a, b, IM_COL32(40, 50, 52, 22)); }
    for (int i = 1; i < 14; i++) { ImVec2 a = toS(0, geo::MAP_H * i / 14), b = toS(geo::MAP_W, geo::MAP_H * i / 14); line(a, b, IM_COL32(40, 50, 52, 22)); }
    for (int i = 0; i < geo::NPIECES; i++) outline(i, owner[i] ? IM_COL32(52, 44, 38, 150) : IM_COL32(120, 110, 95, 110), thin);
    // the frontier of the Union in gold, and the chosen country: a thick line, then the land filled again over its inner half
    // the frontier of the Union: a dark line with gold beside it; the chosen country lit in pale gold, pulsing
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->b == "ussr") outline(i, IM_COL32(60, 8, 8, 200), s(2.6f));
    for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->b == "ussr") outline(i, rgb(K_GOLD, 0.9f), s(1.1f));
    {   float pulse = 0.55f + 0.45f * std::sin((float)ImGui::GetTime() * 3.0f);
        for (int i = 0; i < geo::NPIECES; i++) if (owner[i] && owner[i]->id == U.sel && (U.tab != 0 || U.file)) { outline(i, IM_COL32(255, 243, 196, (int)(90 * pulse)), s(6)); outline(i, rgb(0xFFF3C4), s(2)); } }

    // where each country's name goes
    struct Lab { Country* c; int best; ImVec2 at; float room; };
    std::vector<Lab> labs;
    for (auto& c : G.C) {
        if (c.hidden || c.pieces.empty()) continue;
        int best = -1; for (auto& p : c.pieces) { int i = pieceIndex(p); if (i >= 0 && (best < 0 || geo::PIECES[i].mainArea > geo::PIECES[best].mainArea)) best = i; }
        if (best < 0) continue;
        auto& P = geo::PIECES[best];
        labs.push_back({&c, best, toS(P.lx, P.ly), std::sqrt(P.mainArea) * Z * 1.5f});
    }
    std::sort(labs.begin(), labs.end(), [](const Lab& x, const Lab& y) { return (x.c->id == "RUS") != (y.c->id == "RUS") ? x.c->id == "RUS" : x.room > y.room; });
    ImVec2 moscow = toS(geoX(37.6f, 55.75f), geoY(55.75f));
    float tm = (float)ImGui::GetTime();

    // trade routes: gold dashes running out from Moscow to every partner
    if (M.overlay == 0) for (auto& L : labs) if (L.c->trade && L.c->b != "ussr") {
        ImVec2 p0 = moscow, p2 = L.at, d = p2 - p0;
        float len = std::sqrt(d.x * d.x + d.y * d.y); if (len < s(20)) continue;
        ImVec2 p1 = (p0 + p2) * 0.5f + V(d.y, -d.x) * (0.22f * (d.x >= 0 ? 1.f : -1.f));
        auto B = [&](float t) { float u = 1 - t; return p0 * (u * u) + p1 * (2 * u * t) + p2 * (t * t); };
        int n = std::max(12, (int)(len / s(7)));
        float ph = std::fmod(tm * 0.9f, 1.0f);
        for (int k = 0; k < n; k++) {
            if ((k & 1) == 0) continue;
            float t0 = (k + ph) / n, t1 = std::min(1.f, (k + 0.7f + ph) / n);
            line(B(t0), B(t1), IM_COL32(40, 20, 0, 110), s(3)); line(B(t0), B(t1), rgb(0xF2CF6A, 0.9f), s(1.4f));
        }
        DL->AddCircleFilled(p2, s(3.5f), rgb(0xF2CF6A)); DL->AddCircle(p2, s(3.5f), IM_COL32(40, 20, 0, 160), 12, s(1));
    }

    // the names, the biggest first, none laid over another
    std::vector<ImVec4> placed;
    auto freeAt = [&](ImVec2 c, float hw, float hh) {
        for (auto& r : placed) if (c.x - hw < r.z && c.x + hw > r.x && c.y - hh < r.w && c.y + hh > r.y) return false;
        placed.push_back(ImVec4(c.x - hw, c.y - hh, c.x + hw, c.y + hh)); return true;
    };
    for (auto& L : labs) {
        Country& c = *L.c; ImVec2 at = L.at; float room = L.room;
        ImU32 bg = colOf(L.best) | IM_COL32_A_MASK; bool lit = lightOn(bg);
        ImU32 fg = lit ? rgb(0xFBF1DA) : rgb(0x2A221A), halo = lit ? IM_COL32(30, 10, 8, 150) : IM_COL32(250, 242, 222, 150);
        if (c.id == "RUS") {
            Str t = "Union of Soviet Socialist Republics";
            ImFont* f = FN.mapMd; float sp = s(5);
            if (mapTextW(f, t, sp) > room * 1.25f) { t = "U.S.S.R."; f = FN.mapBig; sp = s(14); }
            freeAt(at, mapTextW(f, t, sp) / 2, f->FontSize / 2);
            mapText(f, at, rgb(0xFBE3A8), IM_COL32(60, 6, 6, 190), t, sp);
            if (M.zoom > 1.8f) { mapText(FN.mapSm, V(at.x, at.y + s(20)), rgb(0xFBE3A8), IM_COL32(60, 6, 6, 160), "Russia (RSFSR)", s(2)); freeAt(V(at.x, at.y + s(20)), s(60), s(8)); }
        } else {
            Str t = c.n; ImFont* f = room > s(190) ? FN.mapMd : FN.mapSm; float sp = room > s(190) ? s(3) : s(1.5f);
            if (mapTextW(f, t, sp) > room) { f = FN.mapSm; sp = s(1); if (mapTextW(f, t, sp) > room) { if (M.zoom > 1.3f && mapTextW(FN.mapSm, c.id, sp) < room * 1.6f) t = c.id; else t.clear(); } }
            if (!t.empty() && freeAt(at, mapTextW(f, t, sp) / 2 + s(2), f->FontSize / 2)) mapText(f, at, fg, halo, t, sp);
        }
        if (c.g == "communist" && c.b != "ussr") gfx::star(DL, V(at.x, at.y - s(13)), s(5), rgb(lit ? K_GOLD : K_RED), 0, IM_COL32(40, 10, 0, 160), s(1));
        if (c.b == "ussr" && !c.core && c.unrest >= 2) {   // trouble in a republic: a beacon that pulses faster the worse it is
            bool small = room < s(60);
            ImVec2 m = small ? V(at.x, at.y) : V(at.x, at.y - s(15));
            float sp = 0.8f + c.unrest * 0.5f, f = std::fmod(tm * sp, 1.0f);
            DL->AddCircle(m, s(6) + f * s(16), rgb(c.unrest >= 4 ? 0xF2CF6A : 0xE8705F, 1 - f), 24, s(2));
            DL->AddCircleFilled(m, small ? s(4.5f) : s(7), c.unrest >= 4 ? rgb(K_GOLD) : rgb(K_BLACK));
            if (!small) textC(FN.uiCaps, V(m.x, m.y - s(0.5f)), c.unrest >= 4 ? rgb(K_REDDK) : rgb(K_GOLD), c.unrest >= 4 ? "!!" : "!");
        }
        for (auto& wr : G.wars) if (wr.foe == c.id) {   // at war: crossed swords in a red ring that flares
            ImVec2 m = V(at.x + s(24), at.y - s(14));
            float f = std::fmod(tm * 1.3f, 1.0f);
            DL->AddCircle(m, s(10) + f * s(14), IM_COL32(200, 30, 20, (int)(200 * (1 - f))), 24, s(2.5f));
            DL->AddCircleFilled(m, s(10), rgb(0x8E1114)); DL->AddCircle(m, s(10), rgb(K_GOLD), 20, s(1));
            icon("war", m, s(6.5f), rgb(0xFBE7B5));
        }
    }

    // cities: Moscow's star always; the others as the zoom allows, under the names they had that year
    {
        int y = year();
        struct City { float lon, lat; const char* n; int kind; };
        static const City CITIES[] = {
            {30.3f, 59.95f, "Leningrad", 1}, {30.5f, 50.45f, "Kiev", 1}, {27.56f, 53.9f, "Minsk", 1}, {44.8f, 41.7f, "Tiflis", 1}, {49.87f, 40.4f, "Baku", 1},
            {69.24f, 41.3f, "Tashkent", 1}, {76.9f, 43.25f, "Alma-Ata", 1}, {82.9f, 55.0f, "Novosibirsk", 1}, {60.6f, 56.84f, "Sverdlovsk", 1},
            {44.5f, 48.7f, "Stalingrad", 1}, {131.9f, 43.1f, "Vladivostok", 1}, {33.1f, 68.97f, "Murmansk", 1}, {59.0f, 53.4f, "Magnitogorsk", 1}, {104.3f, 52.3f, "Irkutsk", 1},
            {13.4f, 52.5f, "Berlin", 2}, {-0.13f, 51.5f, "London", 2}, {2.35f, 48.86f, "Paris", 2}, {12.5f, 41.9f, "Rome", 2}, {21.0f, 52.23f, "Warsaw", 2},
            {-77.0f, 38.9f, "Washington", 2}, {116.4f, 39.9f, "Peking", 2}, {139.7f, 35.7f, "Tokyo", 2}, {77.2f, 28.6f, "Delhi", 2}, {31.2f, 30.0f, "Cairo", 2},
            {-82.4f, 23.1f, "Havana", 2}, {32.85f, 39.93f, "Ankara", 2}, {51.4f, 35.7f, "Tehran", 2}, {69.2f, 34.5f, "Kabul", 2}, {105.85f, 21.0f, "Hanoi", 2},
            {14.4f, 50.1f, "Prague", 2}, {19.04f, 47.5f, "Budapest", 2}, {20.46f, 44.8f, "Belgrade", 2}, {26.1f, 44.43f, "Bucharest", 2}, {24.94f, 60.17f, "Helsinki", 2},
        };
        auto nameOf = [&](const char* n) -> Str {
            Str k = n;
            if (k == "Leningrad") return y < 1924 ? "Petrograd" : "Leningrad";
            if (k == "Stalingrad") return y < 1925 ? "Tsaritsyn" : y < 1961 ? "Stalingrad" : "Volgograd";
            if (k == "Sverdlovsk") return y < 1924 ? "Yekaterinburg" : "Sverdlovsk";
            if (k == "Tiflis") return y < 1936 ? "Tiflis" : "Tbilisi";
            if (k == "Kiev" && y < 1934) return "Kharkov";
            if (k == "Magnitogorsk" && y < 1931) return "";
            if (k == "Novosibirsk" && y < 1926) return "Novonikolayevsk";
            if (k == "Peking") return y >= 1928 && y < 1949 ? "Peiping" : "Peking";
            return k;
        };
        for (auto& ct : CITIES) {
            if (ct.kind == 1 ? M.zoom < 1.25f : M.zoom < 1.9f) continue;
            float lon = ct.lon, lat = ct.lat;
            if (Str(ct.n) == "Kiev" && y < 1934) { lon = 36.23f; lat = 49.99f; }   // the capital of Ukraine was Kharkov until 1934
            Str n = nameOf(ct.n); if (n.empty()) continue;
            ImVec2 p = toS(geoX(lon, lat), geoY(lat));
            if (p.x < o.x || p.x > o.x + w || p.y < o.y || p.y > o.y + h) continue;
            ImFont* f = FN.uiSmall; Str tn = tr(n); ImVec2 tz = f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, tn.c_str());
            ImVec2 tp = V(p.x + s(6), p.y - tz.y / 2);
            if (!freeAt(tp + tz * 0.5f, tz.x / 2 + s(3), tz.y / 2)) continue;
            DL->AddCircleFilled(p, s(3.2f), rgb(0x23201B)); DL->AddCircleFilled(p, s(1.8f), rgb(ct.kind == 1 ? 0xF2CF6A : 0xEDE3C9));
            for (int k = 0; k < 8; k++) { float an = k * 0.785398f; DL->AddText(f, f->FontSize, tp + V(std::cos(an), std::sin(an)) * s(1.2f), IM_COL32(250, 242, 222, 130), tn.c_str()); }
            DL->AddText(f, f->FontSize, tp, rgb(0x23201B), tn.c_str());
        }
        // Moscow
        float pr = s(8) + std::sin(tm * 2.2f) * s(0.6f);
        DL->AddCircleFilled(moscow, s(11), IM_COL32(60, 6, 6, 120), 24);
        gfx::star(DL, moscow, pr, rgb(0xC0262A), 0, rgb(0xF2CF6A), s(1.5f));
        mapText(FN.mapSm, V(moscow.x, moscow.y + s(16)), rgb(0xFBE3A8), IM_COL32(60, 6, 6, 200), "Moscow", s(2));
    }

    // the edge of the glass: a darkening towards the frame
    {   float e = s(70); ImU32 d = IM_COL32(10, 12, 10, 150), z0 = IM_COL32(10, 12, 10, 0);
        DL->AddRectFilledMultiColor(o, V(o.x + w, o.y + e), d, d, z0, z0);
        DL->AddRectFilledMultiColor(V(o.x, o.y + h - e), o + V(w, h), z0, z0, d, d);
        DL->AddRectFilledMultiColor(o, V(o.x + e, o.y + h), d, z0, z0, d);
        DL->AddRectFilledMultiColor(V(o.x + w - e, o.y), o + V(w, h), z0, d, d, z0); }
    DL->PopClipRect();
    if (!live) return;

    // the map's controls on a steel plate along the bottom: the map modes, the zoom, and the key
    float pl = ctlL, pr = ctlR, ph = s(84), py = o.y + h - ph - s(10);
    if (pr - pl > s(500)) {
        beginLayer("##mapctl", V(pl, py - s(4)), V(pr, py + ph + s(6)));
        chrome(V(pl, py), V(pr, py + ph), s(8));
        ImVec2 ia = V(pl + s(8), py + s(8)), ib = V(pr - s(8), py + ph - s(8));
        vgrad(ia, ib, rgb(0x2A2C26), rgb(0x1C1D19));
        float bx = ia.x + s(8), by = ia.y + s(6);
        for (int i = 0; i < 7; i++) {
            float bw = tsize(FN.uiCaps, OVERLAYS[i]).x + s(18);
            if (bx + bw > ib.x - s(140)) break;
            if (button(fmt("##ov%d", i).c_str(), V(bx, by), V(bw, s(26)), OVERLAYS[i], M.overlay == i ? 0 : 2, true, OVERLAY_TIP[i], FN.uiCaps)) M.overlay = i;
            bx += bw + s(4);
        }
        float zx = ib.x - s(8);
        if (button("##zw", V(zx - s(64), by), V(s(64), s(26)), "World", 2, true, "See the whole world", FN.uiCaps)) M.zoom = 1;
        if (button("##zo", V(zx - s(98), by), V(s(30), s(26)), "-", 2, M.zoom > 1, "Zoom out (mouse wheel)", FN.btn)) M.zoom = std::max(1.0f, M.zoom / 1.4f);
        if (button("##zi", V(zx - s(132), by), V(s(30), s(26)), "+", 2, M.zoom < 12, "Zoom in (mouse wheel). Drag to move the map.", FN.btn)) M.zoom = std::min(12.0f, M.zoom * 1.4f);
        float lx = ia.x + s(10), ly = by + s(36);
        ImU32 ink = rgb(0xD8CDB2);
        if (M.overlay == 0) {
            for (auto b : {"ussr", "sat", "ally", "neutral", "west", "axis"}) {
                rect(V(lx, ly), V(lx + s(14), ly + s(14)), blocCol(b)); frame_(V(lx, ly), V(lx + s(14), ly + s(14)), rgb(0xB08A3E), 1);
                Str n = blocName(b); text(FN.uiSmall, V(lx + s(19), ly - s(1)), ink, n); lx += s(30) + tsize(FN.uiSmall, n).x;
            }
            if (lx + s(330) < ib.x) {
                DL->AddCircleFilled(V(lx + s(6), ly + s(7)), s(3.5f), rgb(K_GOLD)); text(FN.uiSmall, V(lx + s(14), ly - s(1)), ink, "trade agreement"); lx += s(130);
                for (int k = 0; k < 5; k++) rect(V(lx + k * s(9), ly), V(lx + k * s(9) + s(8), ly + s(14)), unrestCol(k));
                text(FN.uiSmall, V(lx + s(50), ly - s(1)), ink, "republics: loyal to sovereign");
            }
        } else {
            bool two = M.overlay == 1 || M.overlay == 4 || M.overlay == 6;
            unsigned lo = two ? 0xA8231B : 0xEDE3C9, md = 0xE6DCC2;
            unsigned hi = two ? 0x3E7C47 : M.overlay == 2 ? 0x8E1114 : M.overlay == 3 ? 0x3D2E7C : 0xC2410C;
            float gw = s(200);
            for (int k = 0; k < 44; k++) {
                double t = k / 43.0;
                ImU32 col = two ? (t < 0.5 ? lerpCol(lo, md, t * 2) : lerpCol(md, hi, (t - 0.5) * 2)) : lerpCol(lo, hi, t);
                rect(V(lx + gw * k / 44, ly), V(lx + gw * (k + 1) / 44 + 1, ly + s(14)), col);
            }
            const char* L0[] = {"", "hostile", "none", "none", "shaky", "calm", "angry"}; const char* L1[] = {"", "friendly", "strong", "deep", "firm", "seething", "content"};
            Str lg = tr(L0[M.overlay]) + "  " + tr("to") + "  " + tr(L1[M.overlay]);
            text(FN.uiSmall, V(lx + gw + s(8), ly - s(1)), ink, lg);
            float tx = lx + gw + s(20) + tsize(FN.uiSmall, lg).x;
            DL->PushClipRect(V(tx, ly - s(4)), V(ib.x, ly + s(20)), true);
            text(FN.uiItalic, V(tx, ly - s(1)), rgb(0xA89C80), OVERLAY_TIP[M.overlay]);
            DL->PopClipRect();
        }
        endLayer();
    }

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
            ImGui::Text("%s, %s%s", tr(blocName(c->b)).c_str(), tr(govName(c->g)).c_str(), c->a.empty() ? "" : (" (" + c->a + ")").c_str());
            if (c->b == "ussr" && !c->core && c->hasNat) {
                ImGui::Text("%.1f million people. %s. Nationalism %.0f, contentment %.0f.%s", c->pop, unrestName(c->unrest).c_str(), c->nat, contentment(*c), c->occ ? " Occupied by the enemy." : "");
                Str w = worstNeed(*c); if (const NeedDef* nd = needDef(w)) ImGui::TextDisabled("Most lacking: %s (%.0f)", nd->n.c_str(), c->need.count(w) ? c->need.at(w) : 50.0);
            } else if (c->b == "ussr") ImGui::Text("%.1f million people.%s", c->pop, c->occ ? " Occupied by the enemy." : "");
            else ImGui::Text(tr("Relations %+.0f. Stability %.0f. Communists %.0f. Our network %.0f.").c_str(), c->r, c->stab, c->red, c->net);
            for (auto& wr : G.wars) if (wr.foe == c->id) ImGui::TextColored(gfx::rgb4(K_BAD), "At war with us: %s", wr.n.c_str());
            ImGui::TextDisabled("%s", tr("Click for its file.").c_str());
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
    card(p, p + V(w, h), sel ? 0xFFF9EA : hov ? 0xFCF6E6 : 0xF8F1DE, sel ? K_RED : hov ? 0xC9A26A : 0xCDBF9C, sel ? s(2) : 1);
    DL->AddRectFilled(p, V(p.x + s(5), p.y + h), moodCol(c.unrest), s(3), ImDrawFlags_RoundCornersLeft);
    float x = p.x + s(18), y = p.y + s(8), iw = w - s(30);
    text(FN.disp, V(x, y - s(1)), rgb(K_INK), c.n);
    {   // the mood, as a small enamel badge
        Str m = c.occ ? Str("Occupied") : moodName(c);
        ImVec2 mz = tsize(FN.uiCaps, m), b1 = V(x + iw, y + s(19)), b0 = V(b1.x - mz.x - s(14), y + s(1));
        DL->AddRectFilled(b0, b1, moodCol(c.unrest), s(9));
        DL->AddRectFilledMultiColor(b0 + V(s(4), s(1)), V(b1.x - s(4), b0.y + s(8)), IM_COL32(255, 255, 255, 60), IM_COL32(255, 255, 255, 60), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
        textC(FN.uiCaps, (b0 + b1) * 0.5f, rgb(0xFFF4E0), m);
    }
    y += s(24);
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
/** Graph paper: a fine grid with every fifth line darker. */
void graphPaper(ImVec2 a, ImVec2 b) {
    DL->AddRectFilled(a, b, rgb(0xF5F2E4));
    float g = s(8); int k = 0;
    for (float x = a.x; x <= b.x; x += g, k++) line(V(std::round(x), a.y), V(std::round(x), b.y), rgb(0x7FA39A, k % 5 ? 0.16f : 0.34f));
    k = 0;
    for (float y = b.y; y >= a.y; y -= g, k++) line(V(a.x, std::round(y)), V(b.x, std::round(y)), rgb(0x7FA39A, k % 5 ? 0.16f : 0.34f));
    DL->AddRect(a, b, rgb(0x7FA39A, 0.6f));
}
float chart(ImVec2 p, float w, float h, const Str& title, std::function<float(const Hist&)> f, ImU32 col, float lo, float hi) {
    ImVec2 a = V(p.x, p.y + s(26)), b = V(p.x + w, p.y + h);
    softShadow(a, b, 0, 0.6f);
    graphPaper(a, b);
    text(FN.disp, V(p.x, p.y), rgb(K_INK), title);
    auto& H = G.hist;
    if (H.size() >= 2) {
        if (hi <= lo) { lo = 1e9f; hi = -1e9f; for (auto& x : H) { lo = std::min(lo, f(x)); hi = std::max(hi, f(x)); } float pad = (hi - lo) * 0.1f + 1; lo -= pad; hi += pad; if (lo < 0) lo = 0; }
        std::vector<ImVec2> pts;
        for (size_t i = 0; i < H.size(); i++) pts.push_back(V(a.x + (b.x - a.x) * i / (H.size() - 1), b.y - (b.y - a.y) * (f(H[i]) - lo) / (hi - lo)));
        ImU32 c0 = (col & 0x00FFFFFF) | (60u << 24), c1 = (col & 0x00FFFFFF);
        for (size_t i = 1; i < pts.size(); i++)
            DL->AddQuadFilled(pts[i - 1], pts[i], V(pts[i].x, b.y), V(pts[i - 1].x, b.y), c0), (void)c1;
        DL->AddPolyline(pts.data(), (int)pts.size(), shade(col, -0.2f), 0, s(2.2f));
        DL->AddCircleFilled(pts.back(), s(4), rgb(0xF5F2E4)); DL->AddCircleFilled(pts.back(), s(3), col);
        text(FN.uiSmall, V(a.x + s(5), b.y - s(17)), rgb(K_FADED), dateStr(H.front().t).substr(dateStr(H.front().t).size() - 4));
        textR(FN.dispBig, V(p.x + w, p.y - s(6)), shade(col, -0.15f), fnum(f(H.back()), hi - lo < 20 ? 1 : 0));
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
    static const char* ROWS[] = {"Production", "The people and the army", "Standing and secrets"};
    float cw = (w - s(36)) / 4, ch = s(76);
    for (size_t i = 0; i < ts.size(); i++) {
        if (i % 4 == 0) { heading(V(x, y), ROWS[i / 4], w); y += s(32); }
        float cx = x + (i % 4) * (cw + s(12)), cy = y;
        double v = G.st[ts[i].k];
        ImU32 gc = goodCol(v, ts[i].high);
        card(V(cx, cy), V(cx + cw, cy + ch), 0xFAF5E6, 0xD3C5A2, 1, 0);
        DL->AddRectFilled(V(cx, cy), V(cx + s(4), cy + ch), gc, s(3), ImDrawFlags_RoundCornersLeft);
        text(FN.disp, V(cx + s(14), cy + s(8)), rgb(K_INK), ts[i].n);
        textR(FN.dispHuge, V(cx + cw - s(12), cy + s(2)), gc, fnum(v));
        if (G.report.on && G.report.before.count(ts[i].k)) {
            double d = v - G.report.before[ts[i].k];
            if (std::fabs(d) >= 0.05) {
                bool good = (d > 0) == ts[i].high; ImU32 dc = rgb(good ? K_GOOD : K_BAD);
                ImVec2 c = V(cx + s(20), cy + s(42));
                if (d > 0) DL->AddTriangleFilled(c + V(-s(5), s(3)), c + V(s(5), s(3)), c + V(0, -s(5)), dc);
                else DL->AddTriangleFilled(c + V(-s(5), -s(3)), c + V(s(5), -s(3)), c + V(0, s(5)), dc);
                text(FN.uiSmall, V(cx + s(30), cy + s(34)), dc, signed_(d, 1));
            }
        }
        bar(V(cx + s(14), cy + ch - s(17)), cw - s(28), s(7), v, 0, 100, gc);
        ImGui::SetCursorScreenPos(V(cx, cy)); ImGui::InvisibleButton(fmt("##st%d", (int)i).c_str(), V(cw, ch)); tip(ts[i].t);
        if (i % 4 == 3) y += ch + s(16);
    }
    // the Union in figures: a row of plates
    {
        double pop = ussrPop();
        struct F_ { Str l, v; };
        std::vector<F_> fs = {
            {"People", fmt("%.0f", pop) + (A && A->cfg.lang == 1 ? " млн" : " m")}, {"Republics", std::to_string(ssrs().size())}, {"Satellites", std::to_string(sats().size())},
            {"Allies", std::to_string(allies().size())},
            {"The bomb", G.st["nuclear"] >= 3 ? "Missiles" : G.st["nuclear"] >= 2 ? "Hydrogen" : G.st["nuclear"] >= 1 ? "Atomic" : "None"},
            {"In space", G.st["space"] >= 3 ? "The Moon" : G.st["space"] >= 2 ? "Cosmonauts" : G.st["space"] >= 1 ? "Sputnik" : "Not yet"},
        };
        float pw = (w - s(10) * (fs.size() - 1)) / fs.size(), ph = s(56);
        for (size_t i = 0; i < fs.size(); i++) {
            ImVec2 a = V(x + i * (pw + s(10)), y), b = a + V(pw, ph);
            softShadow(a, b, s(3), 0.6f);
            vgrad(a, b, rgb(0x2E2722), rgb(0x1E1916));
            DL->AddRect(a, b, rgb(0xC9982E, 0.7f), s(2));
            DL->AddRect(a + V(s(3), s(3)), b - V(s(3), s(3)), rgb(0xC9982E, 0.25f), s(1));
            textC(FN.dispSm, V((a.x + b.x) / 2, a.y + s(14)), rgb(0xC9B58C), fs[i].l);
            textC(FN.dispBig, V((a.x + b.x) / 2, a.y + s(35)), rgb(0xF6E3B4), fs[i].v);
        }
        y += ph + s(20);
    }
    float cw2 = (w - s(36)) / 4;
    chart(V(x, y), cw2, s(150), "Revenue (bn rub)", [](const Hist& h) { return h.rev; }, rgb(K_RED), 0, -1);
    chart(V(x + cw2 + s(12), y), cw2, s(150), "Population (millions)", [](const Hist& h) { return h.pop; }, rgb(0x2F5C8C), 0, -1);
    chart(V(x + 2 * (cw2 + s(12)), y), cw2, s(150), "Morale", [](const Hist& h) { return h.mor; }, rgb(0x3E7C47), 0, 100);
    chart(V(x + 3 * (cw2 + s(12)), y), cw2, s(150), "Stability", [](const Hist& h) { return h.stab; }, rgb(0xB07A1C), 0, 100);
    y += s(172);
    // the last quarter, and the record
    float hw = (w - s(30)) / 2, rx = x + hw + s(30), ry = y;
    heading(V(x, y), "Last quarter", hw); y += s(32);
    if (G.report.on) {
        Str r = fmt("Revenue %.0f bn rubles. Hard currency earned %.2f bn $. Treasury %+.0f bn. Population %+.2f million.", G.report.rev, G.report.earned, G.rub - G.report.rub0, G.report.pop1 - G.report.pop0);
        y += text(FN.ui, V(x, y), rgb(K_INK), r, hw) + s(6);
        for (auto& n : G.report.notes) {
            DL->AddCircleFilled(V(x + s(4), y + s(9)), s(3), rgb(K_BAD));
            y += text(FN.ui, V(x + s(14), y), rgb(K_BAD), n, hw - s(14)) + s(4);
        }
    } else y += text(FN.uiItalic, V(x, y), rgb(K_FADED), "Your first quarter in office. Set the budget, look at the laws, then end the quarter.", hw) + s(4);
    heading(V(rx, ry), "Recent events", hw); ry += s(32);
    int n = 0; float ly0 = ry;
    for (auto& l : G.log) {
        if (n++ >= 9) break;
        ImU32 dc = rgb(l.k == "bad" ? K_BAD : l.k == "good" ? K_GOOD : 0x8C7A5A);
        DL->AddCircleFilled(V(rx + s(5), ry + s(9)), s(4), dc);
        DL->AddCircle(V(rx + s(5), ry + s(9)), s(4), rgb(K_PAPER), 12, s(1.5f));
        text(FN.uiCaps, V(rx + s(18), ry + s(1)), rgb(K_FADED), dateStr(l.t));
        ry += text(FN.ui, V(rx + s(108), ry), rgb(l.k == "bad" ? K_BAD : K_INK), l.txt, hw - s(108)) + s(6);
    }
    if (ry > ly0 + s(20)) line(V(rx + s(5), ly0 + s(13)), V(rx + s(5), ry - s(10)), rgb(0xB9A985), s(1));
    y = std::max(y, ry);
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y + s(10)));
}

// the Five-Year Plan: drafting one, or the one in force
float planPanel(ImVec2 o, float w) {
    float x = o.x + s(22), y = o.y + s(14), iw = w - s(64);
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
        if (button("##adopt", V(x + iw - s(200), y - s(4)), V(s(200), s(38)), "Adopt the plan", 2, true, "", FN.disp)) { adoptPlan(PLAN_PRIOS[prio].id, amb); sfx("stamp"); save(); }
        y += s(40);
    }
    float h = y - h0 + s(14);
    sp.SetCurrentChannel(DL, 0);
    card(o, V(o.x + w, o.y + h), 0xF8F1DE, 0xC9B48A, 1, K_RED);
    gfx::star(DL, V(o.x + w - s(22), o.y + s(22)), s(9), rgb(K_RED, 0.85f));
    sp.Merge(DL);
    return h;
}

void tabEconomy(ImVec2 o, float w) {
    float y0 = o.y + planPanel(o, w) + s(18);
    float x = o.x, y = y0, lw = w * 0.52f;
    text(FN.uiTitle, V(x, y), rgb(K_INK), "The budget"); y += s(28);
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), fmt("How this quarter's revenue of %.0f bn rubles is shared out. Each sector moves towards the level its share can hold: the arrow shows where it is heading.", revenue()), lw) + s(10);
    for (auto& b : BUDGET) {
        text(FN.disp, V(x, y), rgb(K_INK), b.n);
        Str st = outlookStat(b.id);
        if (!st.empty()) {
            double now = G.st[st], to = outlook(b.id);
            Str a = fmt("%s %.0f", statName(st).c_str(), now), arrow = fmt("  >  %.0f", to);
            float aw = tsize(FN.uiBold, arrow).x;
            textR(FN.uiBold, V(x + lw, y + s(2)), to > now + 1 ? rgb(K_GOOD) : to < now - 1 ? rgb(K_BAD) : rgb(K_FADED), arrow);
            textR(FN.uiSmall, V(x + lw - aw, y + s(3)), rgb(K_FADED), a);
        } else textR(FN.uiSmall, V(x + lw, y + s(3)), rgb(K_FADED), fmt("%.1f bn rubles a quarter to the treasury", revenue() * G.budget[b.id] / 100));
        int v = (int)G.budget[b.id];
        Str why = b.d + (st.empty() ? "" : fmt(".\n\nAt this share, %s settles near %.0f (now %.0f).", statName(st).c_str(), outlook(b.id), G.st[st]));
        if (lever(("##b" + b.id).c_str(), V(x, y + s(26)), lw - s(64), v, 0, 60, why)) setBudget(b.id, v);
        textR(FN.dispBig, V(x + lw, y + s(22)), rgb(K_RED), fmt("%d%%", (int)G.budget[b.id]));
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
        int pick = segmented(("##e" + e.id).c_str(), V(bx, ry), sw * 4, s(26), {"None", "Some", "Much", "All out"}, lv, ok,
                             [&](int l) { return ok ? fmt("Earns about %.2f bn $ a quarter", l * exportEarn(e)) : "Needs " + e.rq; });
        if (pick >= 0) G.exp[e.id] = pick;
        ry += s(34);
    }
    ry += s(10);
    heading(V(rx, ry), fmt("Buy abroad   (you have %.1f bn $)", G.hard)); ry += s(30);
    for (auto& i : IMPORTS) {
        Str why = importAvail(i);
        if (button(("##im" + i.id).c_str(), V(rx, ry), V(rw, s(30)), fmt("%s   (%.1f bn $)", i.n.c_str(), i.hard), 1, why.empty(), i.d + (why.empty() ? "" : "\n\n" + why))) { if (doImport(i.id)) save(); }
        ry += s(34);
    }
    ry += s(10);
    heading(V(rx, ry), "Trade agreements"); ry += s(30);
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
            grp = L.grp; y += s(8);
            y += banner(V(x, y), w, grp) + s(14);
        }
        text(FN.disp, V(x, y + s(4)), rgb(K_INK), L.n);
        float bx = x + lab, rowY = y;
        for (auto& op : L.o) {
            Str why = lawAvail(L.id, op.id);
            bool cur = G.laws[L.id] == op.id, can = why.empty();
            float bw = tsize(FN.uiCaps, op.n).x + s(26);
            if (bx + bw > x + w) { bx = x + lab; y += s(42); }
            ImVec2 p = V(bx, y), z = V(bw, s(30));
            if (cur) {
                ImGui::SetCursorScreenPos(p); ImGui::InvisibleButton(("##l" + L.id + op.id).c_str(), z);
                DL->AddRectFilled(p + V(0, s(2)), p + z + V(0, s(3)), IM_COL32(40, 10, 5, 60), s(3));
                vgrad(p, p + z, rgb(0xC41E23), rgb(0x8E1114)); frame_(p, p + z, rgb(0x5E080B), s(1), s(3));
                frame_(p + V(s(2), s(2)), p + z - V(s(2), s(2)), rgb(K_GOLD, 0.6f), s(1), s(2));
                textC(FN.uiCaps, p + z * 0.5f + V(0, s(1)), IM_COL32(60, 0, 0, 150), op.n); textC(FN.uiCaps, p + z * 0.5f, rgb(0xFFF1D8), op.n);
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
        card(V(cx, cy), V(cx + cw, cy + ch), past ? 0xE9E2CF : 0xF8F1DE, run ? K_RED : 0xCDBF9C, run ? s(2) : 1, past ? 0 : run ? K_RED : 0xB8862A);
        float ty = cy + s(8), tw = cw - s(24); cx += s(4);
        ty += text(FN.disp, V(cx + s(10), ty), rgb(past ? K_FADED : K_INK), c->n, tw) + s(2);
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
    float cw = (w - s(20)) / 3, ch = s(182);
    std::vector<const Proj*> order;
    for (auto& p : PROJECTS) if (G.proj.count(p.id)) order.push_back(&p);
    for (auto& p : PROJECTS) if (!G.proj.count(p.id) && !G.built.count(p.id) && year() >= p.y - 4) order.push_back(&p);
    for (auto& p : PROJECTS) if (G.built.count(p.id)) order.push_back(&p);
    int i = 0;
    for (auto p : order) {
        float cx = x + (i % 3) * (cw + s(10)), cy = y + (i / 3) * (ch + s(10)); i++;
        bool run = G.proj.count(p->id), done = G.built.count(p->id);
        Str why = run || done ? "" : projAvail(*p);
        card(V(cx, cy), V(cx + cw, cy + ch), done ? 0xEDE6D2 : 0xF8F1DE, run ? K_RED : 0xCDBF9C, run ? s(2) : 1);
        Str ph = projPhoto(p->id); ImTextureID pt = ph.empty() ? (ImTextureID)0 : imageTex(ph);
        if (pt) {   // a print of the works, clipped to the card; faded once it is built
            gfx::photo(DL, pt, V(cx + s(14), cy + s(14)), V(s(104), s(78)), (i % 2) ? 1.6f : -1.8f, S, true);
            if (done) rect(V(cx + s(10), cy + s(10)), V(cx + s(124), cy + s(98)), IM_COL32(237, 230, 210, 90));
        } else medallion(V(cx + s(40), cy + s(42)), s(28), projPic(p->id), done);
        if (done) gfx::stamp(DL, V(cx + cw - s(62), cy + s(30)), tr("Built") + fmt(" %d", G.built.at(p->id) / 4), rgb(0x2F6B3A, 0.7f), -7, FN.stamp, FN.stamp->FontSize, 1);
        float tx = cx + s(pt ? 136 : 80), tw = cx + cw - s(12) - tx, ty = cy + s(10);
        ty += text(FN.disp, V(tx, ty), rgb(done ? K_FADED : K_INK), p->n, tw - (done ? s(90) : 0)) + s(2);
        ty += text(FN.uiSmall, V(tx, ty), rgb(K_INK), p->d, tw) + s(6);
        ty = std::max(ty, cy + s(pt ? 104 : 78));
        std::vector<Chip> cs = describe(p->done);
        for (auto& pr : p->per) {
            static const std::map<Str,Str> PN = {{"natCA","Calmer Central Asia"},{"army","Army +3 lasting"},{"defence","Stronger defence"},{"evac","Industry safe from invasion"},
                {"armyQ","Better tanks"},{"oil","Oil to export"},{"satStab","Steadier satellites"},{"gas","Gas to export"},{"rbmk","Nuclear power"},{"rbmkSafe","Safe reactors"},{"rev","Revenue up"}};
            if (PN.count(pr.first)) cs.push_back({PN.at(pr.first), true});
        }
        if (p->id == "rbmk" ) cs.push_back({"Risk of accident", false});
        if (!p->ev2.empty()) cs.push_back({"Consequences later", false});
        chips(V(cx + s(14), ty), cw - s(28), cs);
        float by = cy + ch - s(38);
        line(V(cx + s(12), by - s(8)), V(cx + cw - s(12), by - s(8)), rgb(0xD8CBAA));
        if (run) {
            text(FN.uiCaps, V(cx + s(14), by - s(2)), rgb(K_RED), fmt("Under way: %d of %d quarters", G.proj.at(p->id), p->t));
            bar(V(cx + s(14), by + s(18)), cw - s(124), s(8), G.proj.at(p->id), 0, p->t, rgb(K_RED));
            if (button(("##pc" + p->id).c_str(), V(cx + cw - s(96), by + s(2)), V(s(82), s(28)), "Abandon", 1, true, "Stop work. What has been spent is lost.", FN.uiCaps)) cancelProject(p->id);
        } else if (done) text(FN.uiItalic, V(cx + s(14), by + s(4)), rgb(K_FADED), "In service.");
        else {
            text(FN.figure, V(cx + s(14), by + s(1)), rgb(K_INK), fmt("%.0f", projCost(*p)));
            float nw = tsize(FN.figure, fmt("%.0f", projCost(*p))).x;
            text(FN.uiSmall, V(cx + s(18) + nw, by + s(8)), rgb(K_FADED), tr("bn rub") + ",  " + (A && A->cfg.lang == 1 ? fmt("кварталов: %d", p->t) : fmt("%d quarters", p->t)));
            float bw = why.empty() ? s(130) : std::min(cw * 0.55f, tsize(FN.uiCaps, why).x + s(26));
            if (button(("##ps" + p->id).c_str(), V(cx + cw - s(14) - bw, by + s(2)), V(bw, s(28)), why.empty() ? "Begin work" : why, why.empty() ? 0 : 1, why.empty(), "", FN.uiCaps)) { if (startProject(p->id)) { sfx("stamp"); save(); } }
        }
    }
    y += ((i + 2) / 3) * (ch + s(10));
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y));
}

void tabPolitburo(ImVec2 o, float w) {
    float x = o.x, y = o.y;
    text(FN.uiTitle, V(x, y), rgb(K_INK), "The Politburo");
    {   // authority, as a figure and a gauge across the head of the page
        double au = authority(); float gw = s(260), gx = x + w - gw;
        text(FN.uiCaps, V(gx, y + s(2)), rgb(K_FADED), "Your authority");
        textR(FN.dispBig, V(x + w, y - s(6)), goodCol(au), fnum(au));
        bar(V(gx, y + s(22)), gw, s(8), au, 0, 100, goodCol(au));
    }
    y += s(36);
    y += text(FN.uiSmall, V(x, y), rgb(K_FADED), "Each faction's support for you drifts towards how satisfied it is with your laws and your budget. Weighted by power, it makes your authority, and your political capital. A faction that turns against you may plot. Every year in office wears your welcome thinner.", w) + s(12);
    float cw = (w - s(30)) / 4, ch = s(326);
    int i = 0;
    for (auto& fk : {"hard", "reform", "mil", "sec"}) {
        Fac& f = G.fac[fk]; float cx = x + i * (cw + s(10)), cy = y; i++;
        card(V(cx, cy), V(cx + cw, cy + ch), 0xF8F1DE, 0xCDBF9C, 1);
        // the faction's colours: the Party red, the reformers' blue, army olive, the Organs' navy
        static const std::map<Str, std::pair<unsigned, const char*>> FC = {{"hard", {0x9E1418, "kremlin"}}, {"reform", {0x2F5C7A, "chart"}}, {"mil", {0x55613A, "war"}}, {"sec", {0x23304A, "spy"}}};
        auto fc = FC.at(fk);
        ImVec2 ha = V(cx, cy), hb = V(cx + cw, cy + s(52));
        DL->AddRectFilled(ha, hb, rgb(fc.first), s(3), ImDrawFlags_RoundCornersTop);
        vgrad(ha, V(hb.x, ha.y + s(20)), IM_COL32(255, 255, 255, 40), IM_COL32(255, 255, 255, 0));
        rect(V(ha.x, hb.y), V(hb.x, hb.y + s(2)), rgb(0xC9982E));
        DL->AddCircleFilled(V(cx + s(28), cy + s(26)), s(17), rgb(0xC9982E)); DL->AddCircleFilled(V(cx + s(28), cy + s(26)), s(15), shade(rgb(fc.first), -0.25f));
        icon(fc.second, V(cx + s(28), cy + s(26)), s(8), rgb(K_GOLD));
        float ty = cy + s(14);
        Str nm = Str(fk) == "sec" ? "The Organs (" + secName(year()) + ")" : FACTIONS[fk].first;
        text(FN.uiTitle, V(cx + s(52), ty - s(1)), rgb(0xFFF1D8), nm); ty = cy + s(62);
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
        float rh = s(180);
        card(V(x, y), V(x + w, y + rh), R.on && R.stand >= 70 ? 0xF6E4DC : 0xF8F1DE, R.on && R.stand >= 70 ? K_RED : 0xCDBF9C, R.on && R.stand >= 70 ? s(2) : 1, K_RED);
        if (!R.on) {
            text(FN.uiTitle, V(x + s(14), y + s(12)), rgb(K_INK), "No rival, for now");
            text(FN.uiSmall, V(x + s(14), y + s(42)), rgb(K_FADED), "Somebody in the Politburo is always counting the votes. Before long, someone will want your chair.", w - s(28));
        } else {
            gfx::photo(DL, portrait(R.seed, R.fem, year() - R.born, year()), V(x + s(24), y + s(20)), V(s(104), s(138)), 2.0f, S, true);
            if (R.stand >= 55) gfx::stamp(DL, V(x + s(80), y + s(140)), tr(R.stand >= 75 ? "Dangerous" : R.fem ? "Watch her" : "Watch him"), rgb(K_RED, 0.75f), -9, FN.stamp, FN.stamp->FontSize, 1);
            float rx = x + s(158), rw = w * 0.45f - s(168);
            text(FN.uiCaps, V(rx, y + s(12)), rgb(K_RED), R.deputy ? "Your deputy, and your rival" : "Your rival");
            text(FN.uiTitle, V(rx, y + s(30)), rgb(K_INK), who(R.name));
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
    heading(V(x, y), "The state"); y += s(30);
    float bw = (w - s(20)) / 3; i = 0;
    for (auto& a : STATE_ACTS) {
        Str why = stateAvail(a.id);
        float bx = x + (i % 3) * (bw + s(10)), by = y + (i / 3) * s(38); i++;
        Str t = a.d; auto cs = describe(a.fx); if (!cs.empty()) { t += "\n"; for (auto& c : cs) t += "\n" + c.t; }
        if (button(("##sa" + a.id).c_str(), V(bx, by), V(bw, s(32)), a.n + "  (" + costStr(a) + ")", 1, why.empty(), t + (why.empty() ? "" : "\n\n" + why))) { if (stateAct(a.id)) save(); }
    }
    y += ((i + 2) / 3) * s(38) + s(14);
    if (!G.past.empty()) {
        heading(V(x, y), "Your predecessors"); y += s(30);
        float px = x;
        for (auto& p : G.past) {
            if (px + s(200) > x + w) { px = x; y += s(120); }
            drawPortrait(V(px + s(4), y + s(4)), V(s(60), s(80)), p.seed, p.fem, p.to / 4 - p.born, p.to / 4, true);
            text(FN.uiBold, V(px + s(76), y), rgb(K_INK), who(p.name), s(120));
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
    {   // the two services, as plates
        text(FN.uiTitle, V(x, y), rgb(K_INK), "Intelligence");
        float pw = s(128), px = x + iw - pw * 2 - s(10);
        for (int k = 0; k < 2; k++) {
            double v = G.st[k ? "counter" : "intel"];
            ImVec2 a = V(px + k * (pw + s(10)), y - s(4)), b = a + V(pw, s(48));
            softShadow(a, b, s(3), 0.6f); vgrad(a, b, rgb(0x283752), rgb(0x18223A));
            DL->AddRect(a, b, rgb(0xC9982E, 0.7f), s(2));
            text(FN.dispSm, a + V(s(10), s(5)), rgb(0xB8C2D8), k ? "Counter" : "Foreign");
            textR(FN.dispBig, V(b.x - s(10), a.y + s(10)), rgb(0xF6E3B4), fnum(v));
            bar(V(a.x + s(10), b.y - s(13)), pw * 0.45f, s(6), v, 0, 100, goodCol(v));
        }
        y += s(56);
    }
    Str sum = fmt("Foreign intelligence %.0f, counter-intelligence %.0f, both fed by the security budget (%s). ", G.st["intel"], G.st["counter"], secName(year()).c_str());
    sum += G.st["counter"] < 35 ? "Our counter-intelligence is weak: a mole may be at work, leaking secrets and betraying operations." : "No sign of a mole, but one may be well hidden.";
    y += text(FN.ui, V(x, y), rgb(K_INK), sum, iw) + s(8);
    if (button("##mole", V(x, y), V(s(260), s(32)), "Hunt for a mole  (2 PC)", 1, G.pc >= 2 && !(G.acted.count("mole") && G.acted["mole"] == G.t),
               "Turn the ministries upside down looking for a traitor. If there is one, the better our counter-intelligence the likelier we find him. If there is not, innocent people suffer.")) { Str r = moleHunt(); if (!r.empty()) toast(r); }
    y += s(46);
    vgrad(V(x, y), V(x + iw, y + s(26)), rgb(0x2A2320), rgb(0x1E1916));
    text(FN.uiCaps, V(x + s(12), y + s(5)), rgb(0xE9DCC0), "Country"); text(FN.uiCaps, V(x + iw * 0.38f, y + s(5)), rgb(0xE9DCC0), "Our network"); text(FN.uiCaps, V(x + iw * 0.72f, y + s(5)), rgb(0xE9DCC0), "Communists");
    y += s(30);
    int row = 0;
    auto cs = list([](const Country& c) { return c.b != "ussr" && c.b != "sat"; });
    std::sort(cs.begin(), cs.end(), [](Country* a, Country* b) { return a->net != b->net ? a->net > b->net : a->e > b->e; });
    for (auto c : cs) {
        ImVec2 a = V(x, y), b = V(x + iw, y + s(28));
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton(("##il" + c->id).c_str(), b - a)) { U.sel = c->id; sfx("click"); }
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (c->id == U.sel) { rect(a, b, rgb(0xEADBB8)); rect(a, V(a.x + s(3), b.y), rgb(K_RED)); }
        else if (hov) rect(a, b, rgb(0xF3EAD3));
        else if (row % 2) rect(a, b, rgb(0x6B5A3A, 0.05f));
        line(V(a.x, b.y), V(b.x, b.y), rgb(0xB59F72, 0.35f));
        DL->AddRectFilled(V(a.x + s(12), a.y + s(9)), V(a.x + s(22), a.y + s(19)), blocCol(c->b), s(2));
        DL->AddRect(V(a.x + s(12), a.y + s(9)), V(a.x + s(22), a.y + s(19)), rgb(K_INK, 0.4f), s(2));
        text(FN.ui, V(x + s(30), y + s(4)), rgb(K_INK), c->n);
        bar(V(x + iw * 0.38f, y + s(11)), iw * 0.24f, s(7), c->net, 0, 100, rgb(0x3B4A8E));
        textR(FN.uiCaps, V(x + iw * 0.66f, y + s(6)), rgb(c->net > 0 ? 0x3B4A8E : 0xA89A80), fnum(c->net));
        bar(V(x + iw * 0.72f, y + s(11)), iw * 0.22f, s(7), c->red, 0, 100, rgb(K_RED));
        textR(FN.uiCaps, V(x + iw, y + s(6)), rgb(K_RED), fnum(c->red));
        y += s(28); row++;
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
    text(FN.uiTitle, V(x, y), rgb(K_INK), "The General Staff");
    y += s(34);
    {   // the forces, on four plates
        struct F_ { Str l, v, t; };
        const LawOpt* doc = lawOpt("mil", G.laws["mil"]);
        std::vector<F_> fs = {
            {"Army", fnum(G.st["army"]), "The size and readiness of the armed forces."},
            {"Fighting strength", fnum(ourStrength(nullptr)), "The army, times doctrine, technology and leadership."},
            {"Technology", fnum(G.st["tech"]), "Better weapons: tanks, aircraft, and in time the bomb."},
            {"Doctrine", doc ? doc->n : "None", "Set in the Policy tab, under Military doctrine."},
        };
        float pw = (w - s(30)) / 4, ph = s(62);
        for (size_t i = 0; i < fs.size(); i++) {
            ImVec2 a = V(x + i * (pw + s(10)), y), b = a + V(pw, ph);
            softShadow(a, b, s(3), 0.6f); vgrad(a, b, rgb(0x4A5232), rgb(0x343A22));
            DL->AddRect(a, b, rgb(0xC9982E, 0.7f), s(2));
            DL->AddRect(a + V(s(3), s(3)), b - V(s(3), s(3)), rgb(0xC9982E, 0.25f), s(1));
            text(FN.dispSm, a + V(s(12), s(7)), rgb(0xCBD0B0), fs[i].l);
            text(i == 3 ? FN.disp : FN.dispBig, a + V(s(12), i == 3 ? s(32) : s(26)), rgb(0xF6E3B4), fs[i].v);
            gfx::star(DL, V(b.x - s(18), a.y + s(18)), s(7), rgb(K_GOLD, 0.8f));
            ImGui::SetCursorScreenPos(a); ImGui::InvisibleButton(fmt("##wf%d", (int)i).c_str(), b - a); tip(fs[i].t);
        }
        y += ph + s(22);
    }
    heading(V(x, y), "Mobilisation", w); y += s(30);
    static const char* M[] = {"", "Peacetime", "Partial", "Total war"};
    static const char* MD[] = {"", "Normal life. The military budget buys what it buys.",
                               "Reservists called up: the military budget goes 20% further; fewer consumer goods.",
                               "Everything for the front: the military budget goes 60% further and the army fights 15% better, but factories switch to shells, the shops empty, morale falls and food runs short. Only in war."};
    for (int m = 1; m <= 3; m++) {
        bool ok = m < 3 || !G.wars.empty();
        if (button(fmt("##mob%d", m).c_str(), V(x + (m - 1) * s(170), y), V(s(160), s(34)), M[m], G.mob == m ? 0 : 1, ok, MD[m])) G.mob = m;
    }
    y += s(54);
    heading(V(x, y), G.wars.empty() ? "The Union is at peace" : "The Union is at war", w); y += s(34);
    if (G.wars.empty()) {
        ImVec2 c = V(x + w / 2, y + s(110));
        medallion(c, s(64), "war", true);
        textC(FN.serif, V(c.x, c.y + s(96)), rgb(K_INK), "No front lines");
        textC(FN.uiItalic, V(c.x, c.y + s(126)), rgb(K_FADED), "Wars come from history, from your choices, and from invasions you order on the map.");
        y += s(270);
    }
    std::vector<Str> ids; for (auto& wr : G.wars) ids.push_back(wr.id);
    for (auto& id : ids) {
        War* wp = war(id); if (!wp) continue; War& wr = *wp;
        float ch = s(190);
        card(V(x, y), V(x + w, y + ch), 0xF8F1DE, K_RED, s(2), K_RED);
        float ty = y + s(10);
        text(FN.uiTitle, V(x + s(12), ty), rgb(K_INK), wr.n);
        textR(FN.uiSmall, V(x + w - s(12), ty + s(4)), rgb(K_FADED), fmt("Quarter %d of the war. War weariness %.0f.", wr.t, wr.wear));
        ty += s(34);
        Country* foe = C(wr.foe);
        double ours = ourStrength(&wr), theirs = foeStrength(wr);
        text(FN.ui, V(x + s(12), ty), rgb(K_INK), fmt("Our strength %.0f against %s %.0f.", ours, wr.kind == "guer" ? "the insurgents" : foe ? foe->n.c_str() : "the enemy", theirs)); ty += s(28);
        float bw = w - s(24);
        ImVec2 a = V(x + s(12), ty), b = V(x + s(12) + bw, ty + s(22));
        {   // the front: our red against their blue, the line where they meet
            float fx = a.x + bw * (float)(wr.front / 100);
            softShadow(a, b, s(3), 0.6f);
            vgrad(a, b, rgb(0x5A7AA6), rgb(0x34507A));
            vgrad(a, V(fx, b.y), rgb(0xD0262B), rgb(0x8E1114));
            for (float hx = a.x + s(6); hx < b.x; hx += s(12)) line(V(hx, a.y + s(3)), V(hx, b.y - s(3)), IM_COL32(255, 255, 255, 18));
            line(V(a.x + bw / 2, a.y - s(5)), V(a.x + bw / 2, b.y + s(5)), rgb(K_INK), s(1.5f));
            DL->AddTriangleFilled(V(fx - s(7), a.y - s(8)), V(fx + s(7), a.y - s(8)), V(fx, a.y), rgb(K_GOLD));
            line(V(fx, a.y), V(fx, b.y), rgb(K_GOLD), s(2.5f));
            DL->AddRect(a, b, rgb(K_INK, 0.5f), s(3));
        }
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
    // a masthead, as on the front of a newspaper
    textC(FN.title, V(x + w / 2, y + s(30)), rgb(K_INK), A->cfg.lang == 1 ? "ЛЕТОПИСЬ" : "THE CHRONICLE");
    line(V(x, y + s(62)), V(x + w, y + s(62)), rgb(K_INK), s(2.5f));
    line(V(x, y + s(66)), V(x + w, y + s(66)), rgb(K_INK), s(1));
    text(FN.uiCaps, V(x, y + s(72)), rgb(K_FADED), "The record of the Union, quarter by quarter");
    textR(FN.uiCaps, V(x + w, y + s(72)), rgb(K_FADED), "From 1922 to " + dateStr());
    line(V(x, y + s(94)), V(x + w, y + s(94)), rgb(K_INK), s(1));
    y += s(112);
    int lastY = -1; float gx = x + s(86);
    std::vector<std::pair<float, float>> spans;
    for (auto& l : G.log) {
        int yr = l.t / 4;
        if (yr != lastY) {
            if (lastY >= 0) { y += s(8); line(V(x, y), V(x + w, y), rgb(0xB9A985, 0.6f)); y += s(10); }
            text(FN.calSm, V(x, y - s(4)), rgb(K_RED), std::to_string(yr));
            lastY = yr; y += s(4);
        }
        ImU32 dc = rgb(l.k == "bad" ? K_BAD : l.k == "good" ? K_GOOD : l.k == "big" ? K_RED : 0x8C7A5A);
        DL->AddCircleFilled(V(gx, y + s(10)), s(l.k == "big" ? 5 : 3.5f), dc);
        static const char* SEASON[] = {"Winter", "Spring", "Summer", "Autumn"};
        text(FN.uiCaps, V(gx + s(14), y + s(3)), rgb(K_FADED), SEASON[l.t % 4]);
        ImFont* f = l.k == "big" ? FN.uiBold : FN.ui;
        y += text(f, V(gx + s(78), y), rgb(l.k == "bad" ? K_BAD : l.k == "good" ? K_GOOD : K_INK), l.txt, w - (gx - x) - s(78)) + s(6);
    }
    ImGui::SetCursorScreenPos(o); ImGui::Dummy(V(w, y - o.y + s(10)));
}

// ---------------------------------------------------------------------------- an event's dossier
/** The photograph for an event: one of its category's prints in images/photos, the same one each time it comes. */
Str eventPhoto(const Event& e) {
    static std::map<Str, int> have; static bool scanned = false;
    if (!scanned) {
        scanned = true; std::error_code ec;
        for (auto& f : std::filesystem::directory_iterator(std::filesystem::u8path(imageDir() + "/photos"), ec)) {
            Str n = f.path().filename().u8string(); size_t u = n.rfind('_');
            if (u != Str::npos && n.size() > 4 && n.substr(n.size() - 4) == ".jpg") have[n.substr(0, u)]++;
        }
    }
    Str id = e.id, p = e.pic, cat = p;
    auto has = [&](const char* k) { return id.find(k) != Str::npos; };
    if (p == "famine") cat = (has("famine") || has("harvest") || has("shortages") || has("grain")) ? "famine" : "farm";
    else if (p == "rocket") cat = "space";
    else if (p == "wave") cat = "factory";
    else if (p == "atom" && (e.y >= 1955 || !e.y) && id != "chernobyl" && have.count("parade")) cat = "parade";   // the arms race: missiles on Red Square
    if (id == "lenin" || id == "congress" || id == "intro") cat = "kremlin";
    if (id == "stakhanov" || id == "greatbreak") cat = "factory";
    if (!have.count(cat)) { if (p == "victory" && have.count("war")) cat = "war"; else return ""; }
    uint32_t h = 2166136261u; for (unsigned char c : id) { h ^= c; h *= 16777619u; }
    return fmt("photos/%s_%d.jpg", cat.c_str(), (int)(h % (uint32_t)have[cat]));
}
void eventDossier(ImVec2 D0, ImVec2 DZ) {
    if (G.queue.empty()) return;
    QEv q = G.queue.front(); const Event* e = event(q.id); if (!e) { G.queue.erase(G.queue.begin()); return; }
    ImGui::SetNextWindowPos(D0); ImGui::SetNextWindowSize(DZ);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##dossier", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
    rect(D0, D0 + DZ, IM_COL32(20, 12, 10, 170));
    Str photo = eventPhoto(*e);
    ImTextureID pt = photo.empty() ? (ImTextureID)0 : imageTex(photo);
    float w = std::min(DZ.x - s(40), s(pt ? 980 : 860));
    float lx = s(pt ? 318 : 200), tw = w - lx - s(30), minH = s(pt ? 272 : 210);
    auto chs = e->ch(q.ctx);
    Str body = e->text(q.ctx), title = eventTitle(*e, q.ctx);
    float th = tsize(FN.body, body, tw).y + tsize(FN.serif, title, tw - s(10)).y;
    float chh = 0;
    for (auto& c : chs) { auto cs = describe(c.fx); chh += tsize(FN.uiBold, c.t, w - s(126)).y + (cs.empty() ? 0 : chipsH(w - s(126), cs) + s(6)) + s(18) + s(10); }
    float h = std::max(minH, th + s(84)) + chh + s(30);
    h = std::min(h, DZ.y - s(30));
    ImVec2 a = V(D0.x + (DZ.x - w) / 2, D0.y + (DZ.y - h) / 2);
    {   // a manila folder lies open under the sheet; its tab names the sender
        ImVec2 fa = a - V(s(16), s(14)), fb = a + V(w + s(12), h + s(16));
        softShadow(fa, fb, s(5), 2.2f);
        DL->AddRectFilled(fa, fb, rgb(0xC9AE76), s(5));
        gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), fa, fb, 256 * S, IM_COL32(255, 255, 255, 60));
        ImVec2 ta = V(fa.x + s(40), fa.y - s(26)), tb = V(fa.x + s(270), fa.y + s(4));
        DL->AddRectFilled(ta, tb, rgb(0xC9AE76), s(5), ImDrawFlags_RoundCornersTop);
        text(FN.uiCaps, ta + V(s(14), s(6)), rgb(0x5A4422), "Central Committee  ·  Special file");
        DL->AddRect(fa, fb, rgb(0x8A7146), s(5));
    }
    paper(a, a + V(w, h), K_PAPER);
    rect(a, V(a.x + w, a.y + s(6)), rgb(e->big ? K_RED : K_INK));
    // the picture, the stamp and the clip
    if (pt) gfx::photo(DL, pt, V(a.x + s(30), a.y + s(36)), V(s(256), s(192)), -2.2f, S, true);
    else medallion(V(a.x + s(100), a.y + s(112)), s(68), e->pic);
    gfx::paperclip(DL, V(a.x + w * 0.62f, a.y - s(16)), S * 1.3f, 4);
    float tx = a.x + lx, ty = a.y + s(30);
    text(FN.uiCaps, V(tx, ty), rgb(K_RED), dateStr() + (G.queue.size() > 1 ? fmt("   ·   %d more waiting", (int)G.queue.size() - 1) : "")); ty += s(22);
    ty += text(FN.serif, V(tx, ty), rgb(K_INK), title, tw - s(10)) + s(6);
    line(V(tx, ty), V(tx + s(60), ty), rgb(K_RED), s(2)); ty += s(12);
    ty += text(FN.body, V(tx, ty), rgb(K_INK), body, tw) + s(20);
    ty = std::max(ty, a.y + minH);
    gfx::stamp(DL, V(a.x + w - s(110), a.y + s(44)), tr(e->big ? "Top secret" : "Secret"), rgb(K_RED, 0.75f), -8, FN.stamp, FN.stamp->FontSize, 1);
    float cy = ty;
    for (size_t i = 0; i < chs.size(); i++) {
        auto& c = chs[i];
        bool ok = choiceOK(c, q.ctx);
        auto cs = describe(c.fx);
        float bh = tsize(FN.uiBold, c.t, w - s(126)).y + (cs.empty() ? 0 : chipsH(w - s(126), cs) + s(6)) + s(18);
        ImVec2 p = V(a.x + s(30), cy), z = V(w - s(60), bh);
        ImGui::SetCursorScreenPos(p);
        bool hit = ImGui::InvisibleButton(fmt("##ch%d", (int)i).c_str(), z);
        bool hov = ImGui::IsItemHovered();
        card(p, p + z, !ok ? 0xE2DACA : hov ? 0xFFF9EA : 0xF8F1DE, !ok ? 0xCFC5B1 : hov ? K_RED : 0xC4B48E, hov && ok ? s(2) : s(1), ok && hov ? K_RED : 0);
        {   // the number, on a red disc
            ImVec2 nc = V(p.x + s(22), p.y + s(19));
            DL->AddCircleFilled(nc, s(12), rgb(ok ? (hov ? 0xC41E23 : 0x9E1418) : 0xB8A898));
            DL->AddCircle(nc, s(10), rgb(ok ? K_GOLD : 0xD8D0BE, 0.6f), 20, s(1));
            textC(FN.disp, nc, rgb(0xFFF1D8), std::to_string(i + 1));
        }
        float yy = p.y + s(8);
        yy += text(FN.uiBold, V(p.x + s(46), yy), rgb(ok ? (hov ? K_RED : K_INK) : 0x9A9282), c.t, z.x - s(66));
        if (!cs.empty()) chips(V(p.x + s(46), yy + s(4)), z.x - s(66), cs);
        if (!c.tip.empty() && hov) { ImGui::SetCursorScreenPos(p); ImGui::Dummy(z); tip(c.tip); }
        if (!ok) { ImVec2 rq = tsize(FN.uiSmall, "Needs " + c.rq); text(FN.uiSmall, V(p.x + z.x - rq.x - s(10), p.y + s(8)), rgb(K_BAD), "Needs " + c.rq); }
        if ((hit || (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + (int)i)) && i < 9)) && ok) { chooseToast((int)i); save(); break; }
        cy += bh + s(10);
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------- the desk
/** The little pictures on the folder tabs. */
void tabGlyph(int i, ImVec2 c, float r, ImU32 col) {
    float t = s(1.6f);
    switch (i) {
        case 0: DL->AddCircle(c, r, col, 20, t); DL->AddEllipse(c, V(r * 0.45f, r), col, 0, 16, t * 0.8f); line(c - V(r, 0), c + V(r, 0), col, t * 0.8f); break;
        case 1: rect(c + V(-r * 0.25f, -r * 0.2f), c + V(r * 0.25f, r), col); DL->AddTriangleFilled(c + V(-r * 0.3f, -r * 0.2f), c + V(0, -r), c + V(r * 0.3f, -r * 0.2f), col);
                rect(c + V(-r, r * 0.35f), c + V(r, r), col); break;
        case 2: gfx::star(DL, c, r * 1.1f, col); break;
        case 3: { ImVec2 pts[5] = {c + V(-r, r * 0.6f), c + V(-r * 0.4f, 0), c + V(0, r * 0.3f), c + V(r * 0.5f, -r * 0.5f), c + V(r, -r * 0.8f)}; DL->AddPolyline(pts, 5, col, 0, t * 1.2f);
                line(c + V(-r, r), c + V(r, r), col, t * 0.8f); break; }
        case 4: frame_(c - V(r * 0.75f, r), c + V(r * 0.75f, r), col, t); for (int k = 0; k < 3; k++) line(c + V(-r * 0.4f, -r * 0.45f + k * r * 0.4f), c + V(r * 0.4f, -r * 0.45f + k * r * 0.4f), col, t * 0.7f); break;
        case 5: rect(c + V(-r, r * 0.1f), c + V(r, r), col); for (int k = 0; k < 3; k++) DL->AddTriangleFilled(c + V(-r + k * r * 0.66f, r * 0.1f), c + V(-r + (k + 1) * r * 0.66f, -r * 0.35f), c + V(-r + (k + 1) * r * 0.66f, r * 0.1f), col);
                rect(c + V(r * 0.5f, -r), c + V(r * 0.8f, 0), col); break;
        case 6: for (int k = -1; k <= 1; k++) { DL->AddCircleFilled(c + V(k * r * 0.7f, -r * 0.35f), r * 0.32f, col); DL->AddRectFilled(c + V(k * r * 0.7f - r * 0.32f, r * 0.05f), c + V(k * r * 0.7f + r * 0.32f, r), col, r * 0.2f); } break;
        case 7: DL->AddEllipse(c, V(r, r * 0.55f), col, 0, 20, t); DL->AddCircleFilled(c, r * 0.32f, col); break;
        case 8: line(c + V(-r, r), c + V(r, -r), col, t * 1.3f); line(c + V(-r, -r), c + V(r, r), col, t * 1.3f); line(c + V(r * 0.45f, -r), c + V(r, -r * 0.45f), col, t); line(c + V(-r * 0.45f, -r), c + V(-r, -r * 0.45f), col, t); break;
        default: DL->AddRectFilled(c - V(r, r * 0.8f), c + V(-r * 0.05f, r * 0.8f), col, s(1)); DL->AddRectFilled(c + V(r * 0.05f, -r * 0.8f), c + V(r, r * 0.8f), col, s(1)); break;
    }
}
/** The content sheet: paper with a printed double rule inside its edge. */
void formSheet(ImVec2 a, ImVec2 b) {
    paper(a, b, K_PAPER);
    float i0 = s(6), i1 = s(9);
    frame_(a + V(i0, i0), b - V(i0, i0), rgb(0xB59F72, 0.55f), s(1));
    frame_(a + V(i1, i1), b - V(i1, i1), rgb(0xB59F72, 0.30f), s(1));
}
void desk(ImVec2 o, ImVec2 z) {
    DL = ImGui::GetWindowDrawList();
    float barH = s(74), top = o.y + barH, bot = o.y + z.y;
    float lw = s(304), lx = o.x + s(12);
    bool world = U.tab == 0;
    Country* fc = C(U.sel);
    bool showFile = world && U.file && fc && !fc->hidden;
    float fileW = s(372);
    float ctlL = lx + lw + s(14), ctlR = o.x + z.x - (showFile ? fileW + s(26) : s(12));
    // the map is the room: always there, the windows of the other tabs laid over it
    drawWorld(V(o.x, top), z.x, z.y - barH, world && G.queue.empty() && !G.over.on, ctlL, ctlR);
    if (!world) rect(V(o.x, top), o + z, IM_COL32(10, 11, 9, 150));
    topBar(o, z.x);
    // the tabs: a row of steel buttons along the top of the map
    float tabsY = top + s(16), th = s(36);
    beginLayer("##tabs", V(ctlL - s(2), tabsY - s(2)), V(o.x + z.x - s(10), tabsY + th + s(6)));
    {
        float tx = ctlL;
        for (int i = 0; i < 10; i++) {
            Str lab = TABS[i];
            if (i == 8 && !G.wars.empty()) lab += fmt(" (%d)", (int)G.wars.size());
            float tw = tsize(FN.btn, lab).x + s(42);
            ImVec2 p = V(tx, tabsY), zz = V(tw, th);
            ImGui::SetCursorScreenPos(p);
            if (ImGui::InvisibleButton(fmt("##tab%d", i).c_str(), zz)) { sfx("page"); U.tab = (U.tab == i && i != 0) ? 0 : i; }
            bool hov = ImGui::IsItemHovered(), on = U.tab == i;
            if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            DL->AddRectFilled(p + V(s(1), s(3)), p + zz + V(s(1), s(3)), IM_COL32(0, 0, 0, 130), s(3));
            vgrad(p, p + zz, rgb(on ? 0xA3161B : hov ? 0x4D5145 : 0x383B32), rgb(on ? 0x6E0B0E : hov ? 0x2E3029 : 0x20221D));
            line(V(p.x + s(2), p.y + s(1)), V(p.x + tw - s(2), p.y + s(1)), on ? IM_COL32(255, 220, 200, 70) : IM_COL32(255, 255, 255, 30));
            DL->AddRect(p, p + zz, on ? rgb(0xE2B23C) : rgb(0x0E0F0C), s(3), 0, s(1));
            bool alarm = i == 8 && !G.wars.empty();
            ImU32 tc = on ? rgb(0xFBE7B5) : alarm ? rgb(0xE8705F) : hov ? rgb(0xF2CF6A) : rgb(0xCFC4A8);
            tabGlyph(i, V(p.x + s(17), p.y + th / 2), s(6), on ? rgb(0xF2CF6A) : tc);
            text(FN.btn, V(p.x + s(30), p.y + (th - FN.btn->FontSize) / 2), tc, lab);
            tx += tw + s(4);
            if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_F1 + i))) { if (U.tab != i) sfx("page"); U.tab = i; }
        }
    }
    endLayer();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) && G.queue.empty()) { if (!world) U.tab = 0; else U.file = false; }
    // the General Secretary's own file, down the left
    float ly0 = top + s(16);
    beginLayer("##left", V(lx - s(2), ly0 - s(2)), V(lx + lw + s(10), bot - s(2)));
    leftColumn(V(lx, ly0), lw, bot - s(14) - ly0);
    endLayer();
    // a country's file, open over the map on the right
    if (showFile) {
        ImVec2 a = V(o.x + z.x - fileW - s(12), tabsY + th + s(24)), b = V(o.x + z.x - s(12), bot - s(12));
        beginLayer("##cfileL", a - V(s(4), s(4)), b + V(s(10), s(10)));
        ImVec2 ia, ib; bool closed = false;
        warWindow(a, b, "", -1, ia, ib, &closed);
        if (closed) U.file = false;
        ImGui::SetCursorScreenPos(ia);
        ImGui::BeginChild("##cfile", ib - ia, 0, ImGuiWindowFlags_NoBackground);
        DL = ImGui::GetWindowDrawList();
        ImVec2 co = ImGui::GetCursorScreenPos();
        countryFile(co, ib.x - ia.x - s(14), s(1100));
        ImGui::SetCursorScreenPos(co); ImGui::Dummy(V(ib.x - ia.x - s(14), s(1100)));
        ImGui::EndChild();
        endLayer();
    }
    // the open tab, as a window of the war room
    if (!world) {
        ImVec2 a = V(ctlL, tabsY + th + s(30)), b = V(o.x + z.x - s(12), bot - s(12));
        beginLayer("##panel", a - V(s(6), s(18)), b + V(s(10), s(10)));
        ImVec2 ia, ib; bool closed = false;
        Str title = TABS[U.tab];
        warWindow(a, b, title, U.tab, ia, ib, &closed);
        if (closed) U.tab = 0;
        ImVec2 io = ia + V(s(18), s(26)), iz = ib - ia - V(s(26), s(34));
        ImGui::SetCursorScreenPos(io);
        bool noScroll = U.tab == 2 || U.tab == 7;
        ImGui::BeginChild("##content", iz, 0, ImGuiWindowFlags_NoBackground | (noScroll ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse : 0));
        DL = ImGui::GetWindowDrawList();
        ImVec2 co = ImGui::GetCursorScreenPos();
        float cw = iz.x - (noScroll ? 0 : s(18));
        switch (U.tab) {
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
        endLayer();
    }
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
/** A Soviet star in relief: each point split down its ridge, one half lit and one in shadow. */
void reliefStar(ImVec2 c, float r, unsigned lit, unsigned dark, unsigned edge) {
    ImVec2 pts[10];
    for (int i = 0; i < 10; i++) { float rr = (i % 2) ? r * 0.382f : r, a = -3.14159265f / 2 + i * 3.14159265f / 5; pts[i] = c + V(std::cos(a), std::sin(a)) * rr; }
    for (int i = 0; i < 10; i++) DL->AddTriangleFilled(c, pts[i], pts[(i + 1) % 10], rgb(i % 2 == 0 ? lit : dark));
    for (int i = 0; i < 10; i += 2) line(c, pts[i], rgb(0xFFF0B0, 0.35f), s(1));
    DL->AddPolyline(pts, 10, rgb(edge), ImDrawFlags_Closed, s(3));
}
void titleScreen(ImVec2 o, ImVec2 z) {
    DL = ImGui::GetWindowDrawList();
    vgrad(o, o + z, rgb(0xB5161C), rgb(0x8A0F13));
    // rays from the star
    ImVec2 c = V(o.x + z.x * 0.3f, o.y + z.y * 0.55f);
    for (int i = 0; i < 32; i++) {
        float a0 = i * 6.2832f / 32, a1 = a0 + 6.2832f / 64;
        DL->AddTriangleFilled(c, V(c.x + std::cos(a0) * z.x * 1.5f, c.y + std::sin(a0) * z.x * 1.5f), V(c.x + std::cos(a1) * z.x * 1.5f, c.y + std::sin(a1) * z.x * 1.5f), IM_COL32(0, 0, 0, 34));
    }
    // printed on poster paper: grain, and the ink thinning at the edges
    gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), o, o + z, 256 * S, IM_COL32(255, 230, 200, 70));
    float e = z.y * 0.35f;
    DL->AddRectFilledMultiColor(o, V(o.x + z.x, o.y + e), IM_COL32(20, 0, 0, 120), IM_COL32(20, 0, 0, 120), IM_COL32(20, 0, 0, 0), IM_COL32(20, 0, 0, 0));
    DL->AddRectFilledMultiColor(V(o.x, o.y + z.y - e), o + z, IM_COL32(20, 0, 0, 0), IM_COL32(20, 0, 0, 0), IM_COL32(20, 0, 0, 140), IM_COL32(20, 0, 0, 140));
    float R = std::min(z.x, z.y) * 0.3f;
    reliefStar(c, R, 0xF2C64E, 0xC9952A, 0x6E0B0E);
    gfx::hammerSickle(DL, c + V(s(3), s(4)), R * 0.53f, IM_COL32(60, 0, 0, 90));
    gfx::hammerSickle(DL, c, R * 0.53f, rgb(0xB3171B));
    // the black band of the poster, across the right
    float x = o.x + z.x * 0.55f, y = o.y + z.y * 0.2f;
    {
        ImVec2 q[4] = {V(x - s(70), o.y + z.y * 0.14f), V(o.x + z.x, o.y + z.y * 0.10f), V(o.x + z.x, o.y + z.y * 0.80f), V(x - s(40), o.y + z.y * 0.84f)};
        ImVec2 qs[4] = {q[0] + V(s(10), s(12)), q[1] + V(s(10), s(12)), q[2] + V(s(10), s(12)), q[3] + V(s(10), s(12))};
        DL->AddConvexPolyFilled(qs, 4, IM_COL32(30, 0, 0, 90));
        DL->AddConvexPolyFilled(q, 4, rgb(0x1B1714));
        DL->AddLine(q[0], q[1], rgb(0xC9982E), s(3)); DL->AddLine(q[3], q[2], rgb(0xC9982E), s(3));
        DL->AddLine(q[0] + V(0, s(7)), q[1] + V(0, s(7)), rgb(0xC9982E, 0.4f), s(1)); DL->AddLine(q[3] - V(0, s(7)), q[2] - V(0, s(7)), rgb(0xC9982E, 0.4f), s(1));
    }
    y += s(10);
    text(FN.calSm, V(x, y), rgb(K_GOLD), "1922  ·  2022"); y += s(40);
    float big = FN.titleBig->FontSize;
    DL->AddText(FN.titleBig, big, V(x + s(4), y + s(5)), rgb(0xB3171B), "GENSEK");
    DL->AddText(FN.titleBig, big, V(x, y), rgb(0xF6E3B4), "GENSEK"); y += big + s(14);
    rect(V(x, y), V(x + s(120), y + s(4)), rgb(0xB3171B)); y += s(18);
    y += text(FN.dispBig, V(x, y), rgb(0xF6D9A0), "The Soviet Union from 1922. Run it, or ruin it.", z.x * 0.38f) + s(12);
    y += text(FN.ui, V(x, y), rgb(0xE9DCC6), "You are the new General Secretary of the Communist Party. Set the budget and the laws, build, purge, "
              "spy, trade and make war, from the death of Lenin to the Union's hundredth birthday. When you die, or are made to go, "
              "play on as your successor.", z.x * 0.36f) + s(30);
    float bw = s(300);
    if (U.hasSave) {
        if (button("##cont", V(x, y), V(bw, s(48)), "Continue", 0, true, "", FN.disp)) {
            Str t; if (readFile(savePath(), t) && loadText(t)) { U.screen = SC_GAME; U.tab = 0; } else { toast("The saved game could not be read."); U.hasSave = false; }
        }
        y += s(60);
    }
    if (button("##new", V(x, y), V(bw, s(48)), "New game", U.hasSave ? 1 : 0, true, "", FN.disp)) {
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
    gfx::desk(DL, o, o + z, S);
    float w = std::min(z.x - s(40), s(1240)), h = std::min(z.y - s(40), s(930));
    ImVec2 a = V(o.x + (z.x - w) / 2, o.y + (z.y - h) / 2);
    {   // the file's manila cover, open beneath the form
        ImVec2 fa = a - V(s(12), s(10)), fb = a + V(w + s(10), h + s(12));
        softShadow(fa, fb, s(5), 2.2f);
        DL->AddRectFilled(fa, fb, rgb(0xC9AE76), s(5));
        gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), fa, fb, 256 * S, IM_COL32(255, 255, 255, 60));
        DL->AddRect(fa, fb, rgb(0x8A7146), s(5));
    }
    formSheet(a, a + V(w, h));
    rect(a, V(a.x + w, a.y + s(6)), rgb(K_RED));
    float x = a.x + s(36), y = a.y + s(30);
    text(FN.uiCaps, V(x, y), rgb(K_RED), "Central Committee of the Russian Communist Party (Bolsheviks)   ·   Personal file"); y += s(24);
    text(FN.serif, V(x, y), rgb(K_INK), "The new General Secretary, April 1922"); y += s(46);
    gfx::stamp(DL, V(a.x + w - s(140), a.y + s(60)), tr("Approved"), rgb(K_RED, 0.7f), -10, FN.stamp, FN.stamp->FontSize, 1, tr("Politburo"));
    // the portrait
    int ageNow = 1922 - U.nl.born;
    gfx::photo(DL, portrait(U.nl.pseed, U.nl.fem, ageNow, 1922), V(x + s(8), y + s(10)), V(s(172), s(228)), -1.5f, S, true);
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
    lever("##born", V(fx + s(220), y + s(20)), fw - s(220), U.nl.born, 1862, 1892,
          "Older leaders have less time; younger ones, more. Health declines faster after 60, and much faster after 70.");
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
/** How a reign ended, for the stamp across the obituary. */
Str fateWord(const Str& f) {
    static const std::map<Str,Str> m = {{"died", "Died in office"}, {"deposed", "Deposed"}, {"retired", "Retired"}, {"resigned", "Resigned"},
        {"conquered", "Conquered"}, {"centenary", "A hundred years"}, {"dissolved", "Dissolved"}};
    auto it = m.find(f); return it == m.end() ? Str("Removed") : it->second;
}
void overScreen(ImVec2 o, ImVec2 z) {
    ImGui::SetNextWindowPos(o); ImGui::SetNextWindowSize(z); ImGui::SetNextWindowFocus();
    ImGui::Begin("##over", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    DL = ImGui::GetWindowDrawList();
    rect(o, o + z, IM_COL32(14, 9, 7, 225));
    bool end = G.over.kind == "end";
    const PastLeader& p = G.past.back();
    bool died = p.fate == "died" || p.fate == "deposed";
    float w = std::min(z.x - s(40), s(1320)), h = std::min(z.y - s(40), s(880));
    ImVec2 a = V(o.x + (z.x - w) / 2, o.y + (z.y - h) / 2), b = a + V(w, h);
    gfx::sheet(DL, a, b, rgb(K_PAPER), S, true);
    gfx::tile(DL, gfx::tex("tx:grain", [] { return art::paperGrain(256, 5); }), a, b, 256 * S, IM_COL32(255, 255, 255, 60));
    float lw = w * 0.42f, x = a.x + s(40);

    // the masthead: a heavy rule, the heading in poster capitals, a thin rule
    float y = a.y + s(28);
    rect(V(x, y), V(a.x + lw + s(14), y + s(5)), rgb(K_BLACK)); y += s(14);
    Str head = end ? tr("The end of the Union") : died ? tr("In memory") : tr("From the Central Committee");
    textC(FN.dispBig, V(x + (lw - s(26)) / 2, y + s(16)), rgb(K_BLACK), head); y += s(38);
    line(V(x, y), V(a.x + lw + s(14), y), rgb(K_BLACK), s(1)); line(V(x, y + s(3)), V(a.x + lw + s(14), y + s(3)), rgb(K_BLACK), s(1));
    y += s(22);

    // the portrait: a mourning frame for the dead, the plain clip for the rest
    ImVec2 pz = V(s(158), s(210));
    ImTextureID pt = portrait(p.seed, p.fem, p.to / 4 - p.born, p.to / 4);
    if (died) {
        ImVec2 fa = V(x, y), fb = fa + pz + V(s(20), s(20));
        softShadow(fa, fb, s(2), s(6));
        rect(fa, fb, rgb(K_BLACK));
        frame_(fa + V(s(5), s(5)), fb - V(s(5), s(5)), rgb(0x5A5248), s(1));
        if (pt) DL->AddImage(pt, fa + V(s(10), s(10)), fa + V(s(10), s(10)) + pz, V(0, 0), V(1, 1), IM_COL32(226, 222, 214, 255));
        // the black ribbon across the corner
        ImVec2 c0 = V(fb.x - s(46), fa.y), c1 = V(fb.x, fa.y), c2 = V(fb.x, fa.y + s(46));
        DL->AddQuadFilled(V(c0.x - s(14), c0.y), c0, c2, V(c2.x, c2.y + s(14)), rgb(0x0B0A09)); (void)c1;
    } else {
        gfx::photo(DL, pt, V(x + s(4), y + s(4)), pz, -2.0f, S, true);
    }
    float tx = x + pz.x + s(40), tw = a.x + lw + s(14) - tx;
    float ty = y + s(2);
    textC(FN.calSm, V(tx + tw / 2, ty + s(14)), rgb(K_RED), fmt("%d · %d", p.from / 4, p.to / 4)); ty += s(36);
    line(V(tx + tw / 2 - s(30), ty), V(tx + tw / 2 + s(30), ty), rgb(K_RED), s(2)); ty += s(10);
    {   Str pn = who(p.name); ImVec2 nz = tsize(FN.serif, pn, tw); text(FN.serif, V(tx + std::max(0.f, (tw - nz.x) / 2), ty), rgb(K_INK), pn, tw); ty += nz.y + s(2); }
    {   ImVec2 nz = tsize(FN.disp, p.title, tw); text(FN.disp, V(tx + std::max(0.f, (tw - nz.x) / 2), ty), rgb(K_RED), p.title, tw); ty += nz.y + s(12); }
    if (!end) gfx::stamp(DL, V(tx + tw / 2, ty + s(40)), tr(fateWord(p.fate)), rgb(died ? K_BLACK : K_RED, 0.72f), -6, FN.stamp, FN.stamp->FontSize * 1.7f, 1);
    y += pz.y + (died ? s(54) : s(34));
    y += text(FN.body, V(x, y), rgb(K_INK), G.over.text, lw - s(26)) + s(18);

    // the verdict, as a ledger
    y += heading(V(x, y), "The verdict of history", lw - s(26));
    y += s(4);
    float rw0 = lw - s(26);
    int row = 0;
    for (auto& pt2 : G.over.lg.parts) {
        if (row++ % 2 == 0) rect(V(x, y - s(3)), V(x + rw0, y + s(23)), rgb(0xE6DBBF, 0.55f));
        text(FN.ui, V(x + s(8), y), rgb(K_INK), pt2.first);
        textR(FN.disp, V(x + rw0 - s(8), y - s(1)), rgb(pt2.second >= 0 ? K_GOOD : K_BAD), signed_(pt2.second));
        y += s(26);
    }
    line(V(x, y + s(2)), V(x + rw0, y + s(2)), rgb(K_INK), s(2)); y += s(12);
    double sc = G.over.lg.score;
    text(FN.disp, V(x + s(8), y + s(8)), rgb(K_INK), "Legacy");
    textR(FN.dispHuge, V(x + rw0 - s(8), y - s(4)), rgb(sc >= 0 ? K_GOOD : K_BAD), signed_(sc));
    Str verdict = sc >= 30 ? "Honoured" : sc >= 0 ? "Remembered" : sc >= -30 ? "Disgraced" : "Condemned";
    gfx::stamp(DL, V(x + rw0 * 0.45f, y + s(24)), tr(verdict), rgb(sc >= 0 ? K_GOOD : K_BAD, 0.7f), 5, FN.stamp, FN.stamp->FontSize * 1.7f, 1);

    // the column rule
    float sx = a.x + lw + s(40);
    line(V(sx, a.y + s(30)), V(sx, b.y - s(30)), rgb(K_RULE), s(1));
    line(V(sx + s(4), a.y + s(30)), V(sx + s(4), b.y - s(30)), rgb(K_RULE), s(1));

    float rx = sx + s(36), rw = b.x - s(40) - rx, ry = a.y + s(28);
    if (!end) {
        rect(V(rx, ry), V(rx + rw, ry + s(5)), rgb(K_BLACK)); ry += s(14);
        textC(FN.dispBig, V(rx + rw / 2, ry + s(16)), rgb(K_BLACK), tr("The Politburo meets")); ry += s(38);
        line(V(rx, ry), V(rx + rw, ry), rgb(K_BLACK), s(1)); line(V(rx, ry + s(3)), V(rx + rw, ry + s(3)), rgb(K_BLACK), s(1)); ry += s(18);
        ry += text(FN.ui, V(rx, ry), rgb(K_FADED), "Three candidates. Each has strengths and weaknesses of equal weight. Choose who will carry on, or begin a new game.", rw) + s(16);
        if (U.candsFor != (int)G.past.size()) { U.cands = candidates(); U.candsFor = (int)G.past.size(); }
        float avail = b.y - s(90) - ry;
        float ch = std::min(s(176), (avail - s(14) * 2) / 3);
        for (size_t i = 0; i < U.cands.size(); i++) {
            auto& c = U.cands[i];
            ImVec2 ca = V(rx, ry), cb = V(rx + rw, ry + ch);
            card(ca, cb, K_CARD, 0xC4B48E, 1, K_RED);
            float ph = ch - s(34), pw = ph * 0.75f;
            gfx::photo(DL, portrait(c.pseed, c.fem, year() - c.born, year()), V(rx + s(22), ry + s(16)), V(pw, ph), i % 2 ? 1.5f : -1.5f, S, true);
            float cx = rx + s(22) + pw + s(26);
            {   ImVec2 nc = V(rx + rw - s(26), ry + s(26));
                DL->AddCircleFilled(nc, s(13), rgb(0x9E1418));
                DL->AddCircle(nc, s(11), rgb(K_GOLD, 0.6f), 20, s(1));
                textC(FN.disp, nc, rgb(0xFFF1D8), std::to_string(i + 1)); }
            text(FN.dispBig, V(cx, ry + s(12)), rgb(K_INK), who(c.name));
            Str bgn; for (auto& bb : BACKGROUNDS) if (bb.fac == c.bg) bgn = bb.n;
            Str og; for (auto& x2 : ORIGINS) if (x2.first == c.origin) og = x2.second;
            text(FN.body, V(cx, ry + s(48)), rgb(K_FADED), tr("Aged") + fmt(" %d.  ", year() - c.born) + tr(og) + ", " + tr(bgn) + ".");
            float qx = cx, qy = ry + s(76);
            for (auto& id : c.traits) {
                const Trait* t = trait(id); ImVec2 tz = tsize(FN.uiSmall, t->n);
                if (qx + tz.x + s(14) > rx + rw - s(150)) { qx = cx; qy += s(26); }
                ImU32 ink = rgb(t->v > 0 ? K_GOOD : K_BAD);
                rect(V(qx, qy), V(qx + tz.x + s(14), qy + s(21)), rgb(t->v > 0 ? 0xDCE8D2 : 0xF0D2CB), s(2));
                frame_(V(qx, qy), V(qx + tz.x + s(14), qy + s(21)), rgb(t->v > 0 ? K_GOOD : K_BAD, 0.45f), s(1), s(2));
                text(FN.uiSmall, V(qx + s(7), qy + s(2)), ink, t->n);
                ImGui::SetCursorScreenPos(V(qx, qy)); ImGui::InvisibleButton(fmt("##ct%d%s", (int)i, id.c_str()).c_str(), V(tz.x + s(14), s(21))); tip(t->n + ": " + t->d);
                qx += tz.x + s(20);
            }
            if (button(fmt("##pick%d", (int)i).c_str(), V(rx + rw - s(150), ry + ch - s(52)), V(s(130), s(38)), "Choose", 0, true, "", FN.disp)) {
                NewLeader n = c; takeOver(n); U.cands.clear(); U.candsFor = -1; save();
            }
            ry += ch + s(14);
        }
    } else {
        rect(V(rx, ry), V(rx + rw, ry + s(5)), rgb(K_BLACK)); ry += s(14);
        textC(FN.dispBig, V(rx + rw / 2, ry + s(16)), rgb(K_BLACK), tr("The History of the Union")); ry += s(38);
        line(V(rx, ry), V(rx + rw, ry), rgb(K_BLACK), s(1)); line(V(rx, ry + s(3)), V(rx + rw, ry + s(3)), rgb(K_BLACK), s(1)); ry += s(24);
        double tot = 0; int k = 0;
        for (auto& pl : G.past) {
            if (k++ % 2 == 0) rect(V(rx, ry - s(6)), V(rx + rw, ry + s(42)), rgb(0xE6DBBF, 0.55f));
            text(FN.calSm, V(rx + s(10), ry + s(2)), rgb(K_RED), fmt("%d", pl.from / 4));
            float nx = rx + s(96);
            text(FN.disp, V(nx, ry), rgb(K_INK), who(pl.name));
            float nwx = tsize(FN.disp, who(pl.name)).x;
            text(FN.disp, V(nx + nwx + s(8), ry), rgb(K_RED), pl.title);
            text(FN.uiSmall, V(nx, ry + s(22)), rgb(K_FADED), fmt("%d · %d.  ", pl.from / 4, pl.to / 4) + tr(fateWord(pl.fate)));
            textR(FN.dispBig, V(rx + rw - s(10), ry + s(2)), rgb(pl.legacy >= 0 ? K_GOOD : K_BAD), signed_(pl.legacy));
            ry += s(50); tot += pl.legacy;
            if (ry > b.y - s(170)) break;
        }
        line(V(rx, ry), V(rx + rw, ry), rgb(K_INK), s(2)); ry += s(12);
        text(FN.disp, V(rx + s(10), ry + s(8)), rgb(K_INK), tr("The Union lasted until") + fmt(" %d.", year()));
        textR(FN.dispHuge, V(rx + rw - s(10), ry - s(4)), rgb(tot >= 0 ? K_GOOD : K_BAD), signed_(tot));
        gfx::stamp(DL, V(rx + rw * 0.55f, ry + s(80)), tr(fateWord(G.over.fate)), rgb(K_RED, 0.75f), -7, FN.stamp, FN.stamp->FontSize * 1.7f, 1);
    }
    if (button("##newg", V(b.x - s(40) - s(240), b.y - s(66)), V(s(240), s(42)), "Start a new game", end ? 0 : 1, true, "", FN.disp)) {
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
    else if (w == "event") { Str id, ctx; std::istringstream e(cmd.substr(6)); e >> id >> ctx; G.queue.insert(G.queue.begin(), QEv{id, ctx}); }
    else if (w == "lang") A->cfg.lang = n;
    else if (w == "overlay") U.map.overlay = n;
    else if (w == "plan") { G.laws["econ"] = "plan"; setBudget("ind", 30); adoptPlan(PLAN_PRIOS[n].id, 1); }
    else if (w == "sel") { U.sel = cmd.substr(4); U.file = true; }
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
    } else if (w == "endgame") { Str k; std::istringstream e(cmd.substr(7)); e >> k; gameOver(k.empty() ? "centenary" : k);
    } else if (w == "zoom") { U.map.zoom = (float)std::atof(cmd.substr(5).c_str());
    } else if (w == "die") { endLeader("died", "Died at the dacha after a short illness.");
    }
}
