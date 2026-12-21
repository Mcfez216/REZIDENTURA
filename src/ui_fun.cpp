// ui_fun.cpp - the day on the map, the brush pass played by hand, tradecraft, and the daily challenge.
#include "ui.h"
#include "imgui_internal.h"
#include <cmath>
#include <ctime>
#include <fstream>
#include <filesystem>

using namespace gfx;
using skin::bi; using skin::tr; using skin::trn; using skin::g_lang;
bool menuRow(const char* id, const char* titleIn, const char* subIn, float w, float S, bool enabled = true, int ic = -1);

// ============================================================================ pixel people and rooms
namespace {
/** A pixel passer-by with the feet at `feet`, each art pixel `px` screen pixels, facing left if `flip`. */
void drawWalker(ImDrawList* dl, const art::Walker& w, int era, ImVec2 feet, float px, bool flip) {
    ImTextureID t = tex(fstr("wk:%u:%06x:%d:%d:%d:%d:%d:%d", w.seed, w.coat, (int)w.female, w.hat, w.carry, w.pose, w.phase, era),
                        [w, era] { return art::pixelWalker(w, era, 4); });
    ImVec2 tl(feet.x - 8.5f * px, feet.y - 30.5f * px), br = tl + ImVec2(17 * px, 32 * px);
    dl->AddImage(t, tl, br, flip ? ImVec2(1, 0) : ImVec2(0, 0), flip ? ImVec2(0, 1) : ImVec2(1, 1));
}
/** A pixel room or street the size of the box, at two screen pixels to an art pixel. */
void drawBackdrop(ImDrawList* dl, int kind, uint32_t seed, int era, int theatre, ImVec2 a, ImVec2 b, float S) {
    int w = std::max(40, (int)((b.x - a.x) / (2 * S))), h = std::max(20, (int)((b.y - a.y) / (2 * S)));
    ImTextureID t = tex(fstr("bd:%d:%u:%d:%d:%d:%d", kind, seed, era, theatre, w, h),
                        [kind, seed, era, theatre, w, h] { art::city = theatre; return art::pixelBackdrop(kind, seed, era, w, h); });
    dl->AddImage(t, a, b);
}
// The moving scenes (brush pass, reception, drop, walk) are always drawn in pixels: a photograph cannot walk.
bool pixelArt() { return true; }
}  // namespace

// ============================================================================ the day on the map
bool App::replayReady() const { return sim.trailDay >= 0 && sim.trailDay == sim.g.day - 1 && !sim.trail.empty(); }

void App::replayWindow() {
    GameState& g = sim.g;
    if (openReplay && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) {
        ImGui::OpenPopup("Day replay");
        openReplay = false;
        replayT0 = ImGui::GetTime();
        replayStep = 0;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!uiModal("Day replay", nullptr, ImGuiWindowFlags_AlwaysAutoResize, ("The day on the map: " + fmtDay(std::max(0, sim.trailDay))).c_str())) return;
    if (sim.trail.empty() || !inGame) { ImGui::CloseCurrentPopup(); uiEndModal(); return; }
    const Theatre& t = sim.T();
    int n = (int)sim.trail.size();
    replayStep = std::max(0, std::min(n - 1, replayStep));
    const Sim::Trail& tr = sim.trail[(size_t)replayStep];
    float MW = std::floor(std::min(vp->WorkSize.x * 0.62f, 940 * S)), MH = std::floor(std::min(MW * 0.6f, vp->WorkSize.y * 0.55f));
    ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2(MW, MH);
    mapReplay = true;
    drawMap(a, b);
    mapReplay = false;
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(ImVec2(MW, MH));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(a, b, true);
    auto P = [&](float x, float y) { return ImVec2(a.x + x * MW, a.y + y * MH); };
    int home = 0;
    for (int i = 0; i < 8; i++) if (t.dist[i] == 0) { home = i; break; }
    ImVec2 emb = P(t.at[home].x, t.at[home].y) + ImVec2(0, 6 * S);
    const Site* dst = sim.site(tr.site >= 0 ? tr.site : tr.route);
    ImVec2 to = dst ? [&]() { Pt q = sim.sitePt(*dst); return P(q.x, q.y); }() : P(t.at[tr.district].x, t.at[tr.district].y);
    if (to.x == emb.x && to.y == emb.y) to = to + ImVec2(40 * S, -30 * S);
    ImVec2 mid = (emb + to) * 0.5f + ImVec2((to.y - emb.y) * 0.18f, (emb.x - to.x) * 0.18f);
    auto at = [&](float u) { u = clampf(u, 0, 1); return emb * ((1 - u) * (1 - u)) + mid * (2 * u * (1 - u)) + to * (u * u); };
    // the timing of one trip: the walk out (with what you noticed), then the truth
    const float DUR = 6.5f, WALK = 3.4f;
    float lt = (float)(ImGui::GetTime() - replayT0);
    float u = clampf(lt / WALK, 0, 1);
    float reveal = clampf((lt - WALK - 0.2f) / 0.8f, 0, 1);
    // the road taken, in pencil
    ImVec2 prev = emb;
    for (int k = 1; k <= 48; k++) {
        float uu = k / 48.f;
        if (uu > u) break;
        ImVec2 q = at(uu);
        if (k % 2 == 0) dl->AddLine(prev, q, rgb(C_PENCIL_BLUE, 0.9f), 2.2f * S);
        prev = q;
    }
    // what you noticed on the way: a question mark where you thought you saw them
    if (tr.signs > 0 && u > 0.45f) {
        ImVec2 q = at(0.45f) + ImVec2(10 * S, -26 * S);
        dl->AddCircleFilled(q, 11 * S, rgb(0xF4EEDA));
        dl->AddCircle(q, 11 * S, rgb(tr.signs == 2 ? C_RED : 0xB07A1A), 0, 2 * S);
        const char* qm = tr.signs == 2 ? "!" : "?";
        ImVec2 ts = F.uiBold->CalcTextSizeA(F.uiBold->FontSize, FLT_MAX, 0, qm);
        dl->AddText(F.uiBold, F.uiBold->FontSize, q - ts * 0.5f, rgb(tr.signs == 2 ? C_RED : 0xB07A1A), qm);
    }
    // the truth: the team behind you, if there was one
    if (tr.cov && reveal > 0) {
        float ub = tr.abort ? std::min(u, 0.55f) : u;
        for (int k = 0; k < tr.team; k++) {
            float lag = 0.07f * (k + 1);
            ImVec2 q = at(std::max(0.f, ub - lag)) + ImVec2(std::sin(k * 2.1f) * 9 * S, std::cos(k * 1.7f) * 9 * S);
            dl->AddCircleFilled(q + ImVec2(1, 1.5f), 6 * S, rgb(0, 0.3f * reveal));
            dl->AddCircleFilled(q, 6 * S, rgb(0xB3171B, reveal));
            dl->AddCircle(q, 6 * S, rgb(0xFFFFFF, reveal), 0, 1.5f * S);
        }
        ImVec2 lab = at(std::max(0.f, ub - 0.07f)) + ImVec2(12 * S, 10 * S);
        dl->AddText(F.uiBold, F.uiBold->FontSize, lab, rgb(0x8C1E1E, reveal), fstr("their team (%d)", tr.team).c_str());
    } else if (!tr.cov && !tr.home && reveal > 0) {
        dl->AddText(F.uiBold, F.uiBold->FontSize, to + ImVec2(14 * S, 8 * S), rgb(0x2F6B3A, reveal), "nobody behind you");
    }
    // you
    ImVec2 me = at(tr.abort ? std::min(u, 0.55f) : u);
    float pulse = 1.f + 0.12f * std::sin((float)ImGui::GetTime() * 6);
    dl->AddCircleFilled(me + ImVec2(1, 2), 8 * S * pulse, rgb(0, 0.35f));
    dl->AddCircleFilled(me, 8 * S * pulse, rgb(C_PENCIL_BLUE));
    dl->AddCircle(me, 8 * S * pulse, rgb(0xFFFFFF), 0, 2 * S);
    dl->AddText(F.uiBold, F.uiBold->FontSize * 0.9f, me + ImVec2(11 * S, -9 * S), rgb(0x1E3360), "you");
    if (tr.abort && u >= 0.55f) dl->AddText(F.uiBold, F.uiBold->FontSize, me + ImVec2(11 * S, 8 * S), rgb(0x8C1E1E), "broke off");
    dl->PopClipRect();
    // the trips of the day, and what this one was
    ImGui::Dummy(ImVec2(1, 6 * S));
    for (int i = 0; i < n; i++) {
        const Sim::Trail& x = sim.trail[(size_t)i];
        std::string lbl = fstr("%d. ", i + 1) + BLOCK_LABEL[std::max(0, std::min(2, x.block))] + fstr("##trip%d", i);
        if (i == replayStep ? uiPrimary(lbl.c_str()) : uiBtn(lbl.c_str())) { replayStep = i; replayT0 = ImGui::GetTime(); }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    std::string cap = reveal > 0 ? sim.trailCaption(tr)
                                 : std::string(BLOCK_LABEL[std::max(0, std::min(2, tr.block))]) + ": " + tr.act + (tr.where.empty() ? "" : ", " + tr.where) + ".";
    if (reveal <= 0 && !cap.empty()) cap[0] = (char)toupper((unsigned char)cap[0]);
    ImU32 col = reveal <= 0 ? rgb(skin::K_TEXT) : tr.home ? rgb(skin::K_TEXT) : tr.cov ? (tr.abort ? rgb(0xE0B060) : rgb(0xFF8A80)) : rgb(0xA8D8A0);
    ImGui::PushFont(F.uiMed ? F.uiMed : F.ui);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + MW);
    ImGui::TextWrapped("%s", cap.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::PushFont(F.uiSmall);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(0xA89A7E)), "%s", "Your route, then the truth: where their team really was. Nobody in the field ever sees this part; the replay is for learning.");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(1, 4 * S));
    if (lt > DUR && replayStep + 1 < n) { replayStep++; replayT0 = ImGui::GetTime(); }      // on to the next trip by itself
    if (uiBtn("Play again##replay")) { replayStep = 0; replayT0 = ImGui::GetTime(); }
    uiRec("replay:again");
    ImGui::SameLine();
    if (uiPrimary("Close##replay", ImVec2(120 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    uiRec("Close##replay");
    ImGui::SameLine();
    {
        bool every = cfg.dayReplay;
        if (uiCheckbox("Open this by itself after each day##replayauto", &every)) { cfg.dayReplay = every; saveSettings(); }
        if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s", "Untick and the day on the map waits in the Daily report until you ask for it.");
    }
    (void)g;
    uiEndModal();
}

// ============================================================================ the brush pass, by hand
// A street from the side: people walking both ways, your agent coming towards you from the right with the package.
// Some of the walkers are theirs: now and then one of them looks your way (an eye, and a line to you). Make the pass
// while he is beside you and nobody is looking; or walk past him. Waiting too long is walking past.
int App::brushGame(const Decision& d, float PW) {
    if (brushDec != d.id) { brushDec = d.id; brushT0 = ImGui::GetTime(); }
    float T = (float)(ImGui::GetTime() - brushT0);
    const float LEN = 10.f;                                   // seconds for him to cross the street
    float W = PW, H = 190 * S;
    ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2(W, H);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // the street: a pavement, shop fronts, the kerb
    bool pix = pixelArt();
    int er = era();
    if (pix) drawBackdrop(dl, art::BD_STREET, (uint32_t)d.id * 7919u, er, sim.g.theatre, a, b, S);
    else {
        dl->AddRectFilled(a, ImVec2(b.x, a.y + H * 0.45f), rgb(0x3B342C));
        for (int i = 0; i < 9; i++) {
            float x0 = a.x + i * W / 9 + 6 * S;
            dl->AddRectFilled(ImVec2(x0, a.y + 14 * S), ImVec2(x0 + W / 9 - 12 * S, a.y + H * 0.40f), rgb(i % 3 == 0 ? 0x5A4A36 : i % 3 == 1 ? 0x4A5058 : 0x54443A));
            dl->AddRectFilled(ImVec2(x0 + 6 * S, a.y + 24 * S), ImVec2(x0 + W / 9 - 18 * S, a.y + H * 0.30f), rgb(0xB8C4C8, 0.25f));
        }
        dl->AddRectFilled(ImVec2(a.x, a.y + H * 0.45f), b, rgb(0x8A8174));
        dl->AddLine(ImVec2(a.x, b.y - 10 * S), ImVec2(b.x, b.y - 10 * S), rgb(0x5E574D), 3 * S);
    }
    float cx = a.x + W * 0.42f, ground = a.y + H * 0.86f;
    float headUp = pix ? 38 * S : 52 * S;                    // from the feet to the eyes
    auto person = [&](float x, float yb, unsigned coatHex, float hgt, uint32_t who = 0, bool left = false, int carry = -1, bool still = false) {
        if (pix) {
            art::Walker w; w.seed = who ? who : (uint32_t)(coatHex * 31u + (unsigned)hgt); w.coat = coatHex; w.female = (w.seed >> 5) % 4 == 0;
            w.carry = carry; w.pose = still ? 0 : 1; w.phase = still ? 0 : ((int)(ImGui::GetTime() * 3 + (w.seed & 7)) & 1);
            drawWalker(dl, w, er, ImVec2(x, yb), 2 * S, left);
            return;
        }
        ImU32 coat = rgb(coatHex);
        dl->AddRectFilled(ImVec2(x - 7 * S, yb - hgt), ImVec2(x + 7 * S, yb - 6 * S), coat, 3 * S);
        dl->AddCircleFilled(ImVec2(x, yb - hgt - 7 * S), 6.5f * S, rgb(0xD8B89A));
        dl->AddRectFilled(ImVec2(x - 6 * S, yb - 6 * S), ImVec2(x - 2 * S, yb), rgb(0x2A2622));
        dl->AddRectFilled(ImVec2(x + 2 * S, yb - 6 * S), ImVec2(x + 6 * S, yb), rgb(0x2A2622));
    };
    // the crowd (theirs among them), from the decision's own number so that it is the same street each time
    uint32_t seed = (uint32_t)d.id * 2654435761u;
    auto rnd = [&seed]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFF) / 65535.f; };
    bool looking = false;
    std::vector<ImVec2> eyes;
    for (int i = 0; i < 13; i++) {
        float sp = (0.05f + rnd() * 0.06f) * (rnd() < 0.5f ? -1.f : 1.f);
        float x0 = rnd();
        float lane = 0.55f + rnd() * 0.32f;
        bool theirs = i < 3;
        float x = a.x + W * std::fmod(std::fmod(x0 + sp * T, 1.f) + 1.f, 1.f);
        float yb = a.y + H * lane + 18 * S;
        unsigned coat = theirs ? 0x4A463E : (i % 4 == 0 ? 0x6E3B2E : i % 4 == 1 ? 0x37465A : i % 4 == 2 ? 0x5B5A3A : 0x4E3E55);
        person(x, yb, coat, (34 + rnd() * 8) * S, (uint32_t)d.id * 131u + (uint32_t)i * 7u + 1u, sp < 0);
        if (theirs) {                                         // looks your way for a second or so, now and then
            float period = 2.6f + rnd() * 1.8f, ph = rnd() * period;
            bool look = std::fmod(T + ph, period) < 1.05f;
            if (look) { looking = true; eyes.push_back(ImVec2(x, yb - headUp)); }
        }
    }
    // you, standing at a shop window; him, walking towards you
    person(cx, ground, 0x2D4C8A, 42 * S, 4242u, false, 0, true);
    dl->AddText(F.uiBold, F.uiBold->FontSize * 0.85f, ImVec2(cx - 12 * S, ground + 2 * S), rgb(0x1E3360), "you");
    float ax = b.x - (W * 1.05f) * (T / LEN);
    person(ax, ground, 0x7A2E14, 40 * S, (uint32_t)d.id * 17u + 5u, true, 3);
    if (!pix) dl->AddRectFilled(ImVec2(ax - 13 * S, ground - 26 * S), ImVec2(ax - 5 * S, ground - 18 * S), rgb(0xC9B48A));
    dl->AddText(F.uiBold, F.uiBold->FontSize * 0.85f, ImVec2(ax - 10 * S, ground + 2 * S), rgb(0x5A1A0E), "him");
    bool inWindow = std::fabs(ax - cx) < 34 * S;
    if (inWindow) dl->AddRect(ImVec2(cx - 40 * S, ground - 70 * S), ImVec2(cx + 40 * S, ground + 4 * S), rgb(0xE8B44A, 0.9f), 6 * S, 0, 2.5f * S);
    for (auto& e : eyes) {
        dl->AddLine(e, ImVec2(cx, ground - headUp), rgb(0xE8B44A, 0.55f), 1.5f * S);
        dl->AddEllipseFilled(e, ImVec2(8 * S, 5 * S), rgb(0xFFF2C0));
        dl->AddCircleFilled(e, 2.6f * S, rgb(0x1A1A1A));
    }
    ImGui::Dummy(ImVec2(W, H + 6 * S));
    ImGui::PushFont(F.uiSmall);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(0xA89A7E)), "%s",
                       inWindow ? (looking ? "He is beside you, but somebody is looking your way." : "He is beside you. Nobody is looking. Now.")
                                : ax > cx ? "He is coming. Watch the crowd: an eye means one of them is looking your way."
                                          : "He has gone past.");
    ImGui::PopFont();
    int out = -1;
    if (uiPrimary("Make the pass  (Space)##brush", ImVec2(230 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Space, false)) out = inWindow && !looking ? 1 : 2;
    uiRec("brush:pass");
    ImGui::SameLine();
    if (uiBtn("Walk past him##brush", ImVec2(170 * S, 0))) out = 0;
    uiRec("decision:0");
    if (out < 0 && ax < cx - 60 * S) out = 0;                // he has gone by: the pass was not made
    return out;
}

// ============================================================================ the reception, worked by hand
static std::vector<std::string> splitTab(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) { size_t t = s.find('\t', a); v.push_back(s.substr(a, t == std::string::npos ? std::string::npos : t - a)); if (t == std::string::npos) break; a = t + 1; }
    return v;
}
int App::receptionGame(const Decision& d, float PW) {
    if (recDec != d.id) { recDec = d.id; recMask = 0; }
    const int BUDGET = 120;
    int n = std::min(5, (int)d.opts.size()), used = 0;
    std::vector<std::vector<std::string>> g;
    for (int i = 0; i < n; i++) {
        g.push_back(splitTab(d.opts[(size_t)i]));
        while (g.back().size() < 4) g.back().push_back("30");
        if (recMask & (1 << i)) used += atoi(g.back()[3].c_str());
    }
    // the room: a long salon, a chandelier, the guests standing about it
    float W = PW, H = 120 * S;
    ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2(W, H);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool pix = pixelArt();
    if (pix) drawBackdrop(dl, art::BD_SALON, (uint32_t)d.id * 2654435761u, era(), sim.g.theatre, a, b, S);
    else dl->AddRectFilledMultiColor(a, b, rgb(0x4A3A2A), rgb(0x4A3A2A), rgb(0x2A2018), rgb(0x2A2018));
    for (int i = 0; i < 6 && !pix; i++) {                 // tall windows with the evening in them
        float x0 = a.x + (i + 0.5f) * W / 6 - 18 * S;
        dl->AddRectFilled(ImVec2(x0, a.y + 12 * S), ImVec2(x0 + 36 * S, a.y + H * 0.62f), rgb(0x23304A));
        dl->AddRect(ImVec2(x0, a.y + 12 * S), ImVec2(x0 + 36 * S, a.y + H * 0.62f), rgb(skin::K_BRASS, 0.6f), 0, 0, 2 * S);
    }
    if (!pix) {
        dl->AddRectFilled(ImVec2(a.x, a.y + H * 0.7f), b, rgb(0x5A2A22));          // the carpet
        ImVec2 ch(a.x + W / 2, a.y + 16 * S);
        for (int k = 0; k < 7; k++) dl->AddCircleFilled(ch + ImVec2((k - 3) * 9 * S, 6 * S + std::abs(k - 3) * -2 * S), 3 * S, rgb(0xFFE7A0));
        dl->AddCircle(ch + ImVec2(0, 6 * S), 30 * S, rgb(0xFFE7A0, 0.15f), 24, 10 * S);
    }
    for (int i = 0; i < n; i++) {                         // the guests, those you talk to lit
        float x = a.x + (i + 0.6f) * W / (n + 0.2f), yb = b.y - 10 * S;
        bool on = recMask & (1 << i);
        if (pix) {
            // each guest as they are: a dinner jacket or a dress, a glass in hand
            art::Walker w; w.seed = (uint32_t)d.id * 977u + (uint32_t)i * 31u + 3u;
            w.female = g[(size_t)i][0].find("Ruth") != std::string::npos || (w.seed >> 3) % 4 == 0;
            static const unsigned DRESS[] = {0x6A2A4A, 0x2A3A6A, 0x1E1E24, 0x4A6A5A, 0x8A2A2A};
            w.coat = w.female ? DRESS[w.seed % 5] : (w.seed % 3 == 0 ? 0x2A2A30 : w.seed % 3 == 1 ? 0x1E1E24 : 0x3A3A44);
            w.hat = 0; w.carry = 0; w.pose = 0;
            drawWalker(dl, w, era(), ImVec2(x, yb), 2 * S, i >= n / 2);
        } else {
            ImU32 coat = on ? rgb(0x7A2E14) : rgb(0x30302C);
            dl->AddRectFilled(ImVec2(x - 8 * S, yb - 44 * S), ImVec2(x + 8 * S, yb - 6 * S), coat, 3 * S);
            dl->AddCircleFilled(ImVec2(x, yb - 51 * S), 7 * S, rgb(0xD8B89A));
        }
        if (on) dl->AddCircle(ImVec2(x, yb - 30 * S), 26 * S, rgb(skin::K_BRASS_HI, 0.7f), 24, 2 * S);
        std::string nm = fstr("%d", i + 1);
        dl->AddText(F.uiBold, F.uiBold->FontSize, ImVec2(x - 4 * S, yb - 80 * S), rgb(skin::K_BRASS_HI), nm.c_str());
    }
    ImGui::Dummy(ImVec2(W, H + 6 * S));
    // the guests, as cards: what anybody at a reception can see
    int out = -1;
    for (int i = 0; i < n; i++) {
        ImGui::PushID(i);
        int mins = atoi(g[(size_t)i][3].c_str());
        bool on = recMask & (1 << i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = 58 * S;
        skin::button(dl, p, p + ImVec2(PW, h), S, false, false, on ? skin::B_PRIMARY : skin::B_QUIET);
        dl->AddText(F.uiBold, F.uiBold->FontSize, p + ImVec2(12 * S, 6 * S), rgb(skin::K_TEXT), (fstr("%d. ", i + 1) + g[(size_t)i][0]).c_str());
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, p + ImVec2(12 * S, 24 * S), rgb(0xD9C9A2), g[(size_t)i][1].c_str());
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, p + ImVec2(12 * S, 39 * S), rgb(0xA89A7E), g[(size_t)i][2].c_str(), nullptr, PW - 150 * S);
        ImGui::SetCursorScreenPos(p + ImVec2(PW - 128 * S, (h - ImGui::GetFrameHeight()) / 2));
        bool can = on || used + mins <= BUDGET;
        if (!can) ImGui::BeginDisabled();
        std::string lb = on ? fstr("Talking (%d min)", mins) : fstr("Talk (%d min)", mins);
        if (uiBtn(lb.c_str(), ImVec2(120 * S, 0)) || (can && ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i), false))) recMask ^= 1 << i;
        uiRec(fstr("rec:guest:%d", i));
        if (!can) ImGui::EndDisabled();
        ImGui::SetCursorScreenPos(p + ImVec2(0, h + 4 * S));
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(1, 4 * S));
    ImGui::PushFont(F.uiSmall);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(0xA89A7E)), "Time taken: %d of %d minutes. A conversation that seeks you out may not be what it seems.", used, BUDGET);
    ImGui::PopFont();
    if (uiPrimary("Leave the reception##rec", ImVec2(220 * S, 0))) out = 100 + recMask;
    uiRec("rec:leave");
    return out;
}

// ============================================================================ the dead drop, serviced by hand
int App::dropGame(const Decision& d, float PW) {
    if (dropDec != d.id) { dropDec = d.id; dropT0 = ImGui::GetTime(); }
    float T = (float)(ImGui::GetTime() - dropT0);
    const float LEN = 12.f;
    float W = PW, H = 170 * S;
    ImVec2 a = ImGui::GetCursorScreenPos(), b = a + ImVec2(W, H);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // a park wall, a bench, the path
    bool pix = pixelArt();
    int er = era();
    float cx = a.x + W * 0.5f, ground = a.y + H * 0.84f;
    if (pix) drawBackdrop(dl, art::BD_PARK, (uint32_t)d.id * 40503u, er, sim.g.theatre, a, b, S);
    else {
        dl->AddRectFilled(a, ImVec2(b.x, a.y + H * 0.5f), rgb(0x3E4A36));
        for (int i = 0; i < 7; i++) dl->AddCircleFilled(ImVec2(a.x + (i + 0.5f) * W / 7, a.y + H * 0.22f), 26 * S, rgb(i % 2 ? 0x2E3E2A : 0x35462F));
        dl->AddRectFilled(ImVec2(a.x, a.y + H * 0.42f), ImVec2(b.x, a.y + H * 0.52f), rgb(0x7A6E5E));            // the wall
        for (int i = 0; i < 24; i++) dl->AddLine(ImVec2(a.x + i * W / 24, a.y + H * 0.42f), ImVec2(a.x + i * W / 24, a.y + H * 0.52f), rgb(0x5E544A), 1 * S);
        dl->AddRectFilled(ImVec2(a.x, a.y + H * 0.52f), b, rgb(0x9A8E78));
        dl->AddRectFilled(ImVec2(cx - 6 * S, a.y + H * 0.46f), ImVec2(cx + 6 * S, a.y + H * 0.50f), rgb(0x1A1A1A));   // the loose brick
    }
    float headUp = pix ? 38 * S : 48 * S;
    auto person = [&](float x, float yb, unsigned coatHex, float hgt, uint32_t who = 0, bool left = false, bool still = false) {
        if (pix) {
            art::Walker w; w.seed = who ? who : coatHex * 7u + 1u; w.coat = coatHex; w.female = (w.seed >> 4) % 3 == 0;
            w.pose = still ? 0 : 1; w.phase = still ? 0 : ((int)(ImGui::GetTime() * 3 + (w.seed & 7)) & 1);
            drawWalker(dl, w, er, ImVec2(x, yb), 2 * S, left);
            return;
        }
        ImU32 coat = rgb(coatHex);
        dl->AddRectFilled(ImVec2(x - 7 * S, yb - hgt), ImVec2(x + 7 * S, yb - 6 * S), coat, 3 * S);
        dl->AddCircleFilled(ImVec2(x, yb - hgt - 7 * S), 6.5f * S, rgb(0xD8B89A));
        dl->AddRectFilled(ImVec2(x - 6 * S, yb - 6 * S), ImVec2(x - 2 * S, yb), rgb(0x2A2622));
        dl->AddRectFilled(ImVec2(x + 2 * S, yb - 6 * S), ImVec2(x + 6 * S, yb), rgb(0x2A2622));
    };
    uint32_t seed = (uint32_t)d.id * 2246822519u + 7;
    auto rnd = [&seed]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFF) / 65535.f; };
    bool looking = false;
    std::vector<ImVec2> eyes;
    for (int i = 0; i < 7; i++) {                         // walkers on the path: a dog walker, a woman with a pram, and theirs
        float sp = (0.04f + rnd() * 0.05f) * (rnd() < 0.5f ? -1.f : 1.f);
        float x = a.x + W * std::fmod(std::fmod(rnd() + sp * T, 1.f) + 1.f, 1.f);
        float yb = a.y + H * (0.70f + rnd() * 0.2f) + 14 * S;
        bool theirs = i < 2;
        person(x, yb, theirs ? 0x4A463E : (i % 3 == 0 ? 0x6E3B2E : i % 3 == 1 ? 0x37465A : 0x5B5A3A), (32 + rnd() * 8) * S, (uint32_t)d.id * 61u + (uint32_t)i * 13u + 2u, sp < 0);
        float period = 2.4f + rnd() * 1.6f, ph = rnd() * period;
        bool near = std::fabs(x - cx) < W * 0.28f;          // anybody near enough to see your hand at the wall
        if (near && (theirs || i % 3 == 0) && std::fmod(T + ph, period) < 1.0f) { looking = true; eyes.push_back(ImVec2(x, yb - headUp)); }
    }
    person(cx, ground, 0x2D4C8A, 42 * S, 4242u, false, true);
    dl->AddText(F.uiBold, F.uiBold->FontSize * 0.85f, ImVec2(cx - 12 * S, ground + 2 * S), rgb(0x1E3360), "you");
    for (auto& e : eyes) {
        dl->AddLine(e, ImVec2(cx, ground - headUp), rgb(0xE8B44A, 0.55f), 1.5f * S);
        dl->AddEllipseFilled(e, ImVec2(8 * S, 5 * S), rgb(0xFFF2C0));
        dl->AddCircleFilled(e, 2.6f * S, rgb(0x1A1A1A));
    }
    float left = std::max(0.f, 1.f - T / LEN);                // how long you can stand here before it looks odd
    dl->AddRectFilled(ImVec2(a.x, b.y - 5 * S), ImVec2(a.x + W * left, b.y), rgb(left > 0.3f ? skin::K_BRASS : 0xC0392B));
    ImGui::Dummy(ImVec2(W, H + 6 * S));
    ImGui::PushFont(F.uiSmall);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(0xA89A7E)), "%s",
                       looking ? "Somebody near is looking your way. Wait." : "Nobody near is looking. Now. (The bar is how long you can stand here before it looks odd.)");
    ImGui::PopFont();
    int out = -1;
    if (uiPrimary("Do it now  (Space)##drop", ImVec2(220 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Space, false)) out = looking ? 2 : 1;
    uiRec("drop:go");
    ImGui::SameLine();
    if (uiBtn("Walk on##drop", ImVec2(150 * S, 0))) out = 0;
    uiRec("decision:0");
    if (out < 0 && T > LEN) out = 0;                          // you stood too long: walk on
    return out;
}

// ============================================================================ agents' letters
void App::lettersWindow() {
    GameState& g = sim.g;
    static bool opened = false;
    if (lettersPerson >= 0 && !opened && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) { ImGui::OpenPopup("Letters"); opened = true; }
    Person* p = nullptr;
    for (auto& q : g.persons) if (q.id == lettersPerson) p = &q;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(760 * S, vp->Size.x - 40 * S), std::min(620 * S, vp->Size.y - 60 * S)), ImGuiCond_Appearing);
    bool open = true;
    if (!uiModal("Letters", &open, 0, p ? ("In his own words: " + p->name).c_str() : "Letters")) { if (opened) { opened = false; lettersPerson = -1; } return; }
    if (!p || !open) { ImGui::CloseCurrentPopup(); uiEndModal(); opened = false; lettersPerson = -1; return; }
    ImGui::PushFont(F.uiSmall);
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
    ImGui::TextColored(rgb4(0xA89A7E), "%s", "What he writes with his material, in his own voice. Read them as Centre would: a man run by the other side is often too eager; "
                                         "one inventing his reports is vague about where they come from; a frightened one says so, if not in so many words. "
                                         "Mark a letter that worries you, and Centre will look at him.");
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(1, 6 * S));
    if (p->letters.empty()) ImGui::TextUnformatted("No letters yet. He writes now and then, with the material he hands over.");
    float w = ImGui::GetContentRegionAvail().x;
    for (int i = (int)p->letters.size() - 1; i >= 0; i--) {
        const Letter& L = p->letters[(size_t)i];
        ImGui::PushID(i);
        ImVec2 q = ImGui::GetCursorScreenPos();
        ImFont* hf = F.hand ? F.hand : F.body;               // in his own hand
        ImVec2 ts = hf->CalcTextSizeA(hf->FontSize, FLT_MAX, w - 40 * S, L.text.c_str());
        float h = ts.y + 64 * S;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(q, q + ImVec2(w, h), rgb(0xEFE6D2), 3 * S);                 // a sheet of cheap paper
        for (float y = q.y + 34 * S; y < q.y + h - 8 * S; y += hf->FontSize) dl->AddLine(ImVec2(q.x + 10 * S, y), ImVec2(q.x + w - 10 * S, y), rgb(0xBFD0DE, 0.35f), 1);
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, q + ImVec2(16 * S, 8 * S), rgb(0x6A5A44), fmtDay(L.day).c_str());
        dl->AddText(hf, hf->FontSize, q + ImVec2(20 * S, 30 * S), rgb(0x1E2A44), L.text.c_str(), nullptr, w - 40 * S);
        if (L.flagged) stamp(dl, q + ImVec2(w - 80 * S, 26 * S), "FLAGGED", rgb(0xC0392B, 0.8f), -6, F.stamp, 20 * S, 1);
        else {
            ImGui::SetCursorScreenPos(q + ImVec2(w - 210 * S, 4 * S));
            if (uiBtn("Mark as suspect for Centre", ImVec2(200 * S, 0))) { note = sim.flagLetter(p->id, i); sfx("stamp"); autosave(); }
            uiRec(fstr("letter:flag:%d", i));
        }
        ImGui::SetCursorScreenPos(q + ImVec2(0, h + 8 * S));
        ImGui::Dummy(ImVec2(1, 1));
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(1, 6 * S));
    if (uiBtn("Close##letters", ImVec2(120 * S, 0))) { ImGui::CloseCurrentPopup(); opened = false; lettersPerson = -1; }
    uiRec("letters:close");
    uiEndModal();
}

// ============================================================================ tradecraft
void App::perkPanel(float h) {
    GameState& g = sim.g;
    std::string hint = fstr("%d point%s to spend", g.perkPts, g.perkPts == 1 ? "" : "s");
    if (docPanel("tradecraft", ImVec2(0, h), C_CARD, 14, "Tradecraft", hint.c_str())) {
        ImGui::PushFont(F.uiSmall);
        ImGui::TextColored(rgb4(C_INK_FADED), "%s", "Points come with results: a recruitment (1), a top monthly grade (1), an operation won (2), a promotion (2).");
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(1, 4 * S));
        float w = ImGui::GetContentRegionAvail().x;
        for (int k = 0; k < Sim::N_PERK; k++) {
            const Sim::Perk& pk = Sim::PERKS[k];
            ImGui::PushID(k);
            bool have = sim.hasPerk(k);
            ImGui::BeginGroup();
            ImGui::PushFont(F.uiBold);
            ImGui::TextColored(have ? rgb4(0x2F6B3A) : rgb4(C_INK), "%s%s", have ? "\xE2\x9C\x93 " : "", pk.name);
            ImGui::PopFont();
            ImGui::PushFont(F.uiSmall);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 120 * S);
            ImGui::TextColored(rgb4(C_INK_FADED), "%s", pk.what);
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            ImGui::EndGroup();
            ImGui::SameLine(w - 104 * S);
            if (have) ImGui::TextColored(rgb4(0x2F6B3A), "learned");
            else {
                std::string lb = fstr("Learn (%d)", pk.cost);
                if (uiBtn(lb.c_str(), ImVec2(100 * S, 0))) { std::string e = sim.buyPerk(k); if (!e.empty()) note = e; else { sfx("stamp"); autosave(); } }
                uiRec(fstr("perk:%d", k));
            }
            ImGui::PopID();
            ImGui::Dummy(ImVec2(1, 3 * S));
        }
    }
    docEnd();
}

// ============================================================================ the daily challenge
int App::todayUnix() { return (int)(std::time(nullptr) / 86400); }

void App::readChallenges() {
    chalRead = true;
    chalBest.clear();
    std::ifstream f(std::filesystem::u8path(saveDir + "/challenges.tsv"));
    std::string l;
    while (std::getline(f, l)) {
        size_t t = l.find('\t');
        if (t == std::string::npos) continue;
        int d = atoi(l.substr(0, t).c_str()), s = atoi(l.substr(t + 1).c_str());
        if (d > 0) chalBest[d] = std::max(chalBest[d], s);
    }
}

void App::recordChallenge() {
    GameState& g = sim.g;
    int key = g.week > 0 ? 1000000 + g.week : g.challenge;        // a weekly challenge is kept under 1000000 + its week
    if (chalRecorded || key <= 0 || g.phase != PH_OVER) return;
    chalRecorded = true;
    if (!chalRead) readChallenges();
    int score = (int)std::lround(sim.scenarioScore());
    if (g.overTitle.find("LOST") != std::string::npos && g.overText.find("SCORE:") != std::string::npos) {
        size_t k = g.overText.find("SCORE: ");
        score = atoi(g.overText.c_str() + k + 7);
    } else if (g.overText.find("SCORE: ") != std::string::npos) score = atoi(g.overText.c_str() + g.overText.find("SCORE: ") + 7);
    chalBest[key] = std::max(chalBest[key], score);
    std::ofstream f(std::filesystem::u8path(saveDir + "/challenges.tsv"), std::ios::app);
    f << key << "\t" << score << "\n";
    if (on.state >= 4) onlineSend({"CHAL", std::to_string(key), std::to_string(score)}, nullptr);
}

void App::challengeRow(float w) {
    if (!chalRead) readChallenges();
    int day = todayUnix();
    int sc = Sim::challengeScenario(day);
    auto it = chalBest.find(day);
    std::string name = SCENARIOS[sc].name;
    std::string sub = "Today's case for everybody: " + name + (it != chalBest.end() ? fstr(".  Your best today: %d / 100", it->second) : std::string(". Same city, same seed, one score"));
    if (on.state >= 4 && chalBoardDay != day) {
        chalBoardDay = day;
        onlineSend({"CHALTOP", std::to_string(day)}, [this](const std::vector<std::string>& r) { chalBoard.clear(); for (size_t i = 2; i < r.size(); i++) chalBoard.push_back(net::splitSub(r[i])); });
    }
    if (!chalBoard.empty()) {
        sub += "   \xC2\xB7   Leading online: ";
        for (size_t i = 0; i < chalBoard.size() && i < 3; i++) if (chalBoard[i].size() >= 2) sub += (i ? ", " : "") + chalBoard[i][0] + " " + chalBoard[i][1];
    }
    if (menuRow("Daily challenge", "Daily challenge", sub.c_str(), w, S, true, skin::IC_RECORDS)) {
        newScenario = sc;
        quickChallenge = day;
        quickGo = true; page = 1;
    }
}

// ============================================================================ the weekly challenge
void App::startCase(const Sim::CareerOpts& o, uint64_t seed) {
    chalRecorded = false;
    sim.newCareer(seed, newName.empty() ? std::string("Sokolov") : newName, o);
    sim.g.wantRealtime = false;                               // a case is played a day at a time
    sim.g.rtPace = 0;
    inGame = true;
    page = 0;
    resetSelection();
    forgetTextures("p");
    wantTab = T_PLAN;
    autosave();
}

void App::weekRow(float w) {
    if (!chalRead) readChallenges();
    int week = thisWeek();
    int th, op; uint32_t seed;
    Sim::weekCase(week, th, op, seed);
    auto it = chalBest.find(1000000 + week);
    int daysLeft = 7 - (todayUnix() + 3) % 7;
    std::string sub = fstr("This week, harder and the same for everybody: %s in %s.  ", Sim::CASE_OP_NAME[op], THEATRES[th].city)
                    + (it != chalBest.end() ? fstr("Your best: %d / 100", it->second) : fstr("%d day%s left", daysLeft, daysLeft == 1 ? "" : "s"));
    if (on.state >= 4 && weekBoardWeek != week) {
        weekBoardWeek = week;
        onlineSend({"CHALTOP", std::to_string(1000000 + week)}, [this](const std::vector<std::string>& r) { weekBoard.clear(); for (size_t i = 2; i < r.size(); i++) weekBoard.push_back(net::splitSub(r[i])); });
    }
    if (!weekBoard.empty()) {
        sub += "   \xC2\xB7   Leading: ";
        for (size_t i = 0; i < weekBoard.size() && i < 3; i++) if (weekBoard[i].size() >= 2) sub += (i ? ", " : "") + weekBoard[i][0] + " " + weekBoard[i][1];
    }
    if (menuRow("Weekly challenge", "Weekly challenge", sub.c_str(), w, S, true, skin::IC_CHIEF)) {
        Sim::CareerOpts o;
        o.week = week; o.difficulty = 2;
        startCase(o, seed);
    }
}

// ============================================================================ the walk to an act, played by hand
// A grid of streets between the Embassy and the place. Nobody is seen except when you stop at a shop window or look back;
// a person seen in two different streets is following you. The metro and a department store with two doors can lose them.
namespace {
const int WG_W = 8, WG_H = 5;
const unsigned WALK_COAT[6] = {0x3A3A3A, 0x6B4A2E, 0x2E4A6B, 0x9A8A62, 0x3E5A3A, 0x7A2E2E};
const char* const WALK_COAT_N[6] = {"charcoal", "brown", "navy", "fawn", "green", "maroon"};
const char* const WALK_HAT_N[3] = {"bare-headed", "a trilby", "a flat cap"};
const char* const WALK_EXTRA_N[3] = {"", ", a newspaper", ", a briefcase"};
int lookKey(const App::WalkPed& p) { return p.coat * 9 + p.hat * 3 + p.extra; }
static const char* const WALK_COAT_RU[6] = {"тёмно-серое", "коричневое", "тёмно-синее", "бежевое", "зелёное", "бордовое"};
static const char* const WALK_HAT_RU[3] = {"без шляпы", "шляпа", "кепка"};
static const char* const WALK_EXTRA_RU[3] = {"", ", газета", ", портфель"};
std::string lookName(const App::WalkPed& p) {
    if (g_lang) return std::string(WALK_COAT_RU[p.coat]) + " пальто, " + WALK_HAT_RU[p.hat] + WALK_EXTRA_RU[p.extra];
    return std::string(WALK_COAT_N[p.coat]) + " coat, " + WALK_HAT_N[p.hat] + WALK_EXTRA_N[p.extra];
}

void walkFigure(ImDrawList* dl, ImVec2 f, float h, const App::WalkPed& p, bool mark, bool tick, float S, int era = 0) {
    float w = h * 0.34f;
    if (pixelArt()) {
        // the same look is always the same figure: that is the whole game
        art::Walker wk; wk.seed = (uint32_t)lookKey(p) * 2654435761u + 11u; wk.coat = WALK_COAT[p.coat];
        wk.hat = p.hat; wk.carry = p.extra; wk.pose = 0;
        drawWalker(dl, wk, era, f, h / 19.f, false);
        if (mark) dl->AddRect(ImVec2(f.x - w * 1.1f, f.y - h * 1.08f), ImVec2(f.x + w * 1.25f, f.y + 2 * S), rgb(0xC0392B), 3 * S, 0, 2.2f * S);
        if (tick) dl->AddText(ImVec2(f.x - w, f.y - h * 1.30f), rgb(0xC0392B), "!");
        return;
    }
    dl->AddRectFilled(ImVec2(f.x - w * 0.42f, f.y - h * 0.22f), ImVec2(f.x - w * 0.08f, f.y), rgb(0x24201C));            // legs
    dl->AddRectFilled(ImVec2(f.x + w * 0.08f, f.y - h * 0.22f), ImVec2(f.x + w * 0.42f, f.y), rgb(0x24201C));
    dl->AddRectFilled(ImVec2(f.x - w * 0.5f, f.y - h * 0.80f), ImVec2(f.x + w * 0.5f, f.y - h * 0.18f), rgb(WALK_COAT[p.coat]), 3 * S);   // the coat
    ImVec2 hd(f.x, f.y - h * 0.89f);
    dl->AddCircleFilled(hd, h * 0.10f, rgb(0xD9B99A));
    if (p.hat == 1) {                                     // a trilby
        dl->AddRectFilled(ImVec2(hd.x - h * 0.16f, hd.y - h * 0.07f), ImVec2(hd.x + h * 0.16f, hd.y - h * 0.04f), rgb(0x2A2622));
        dl->AddRectFilled(ImVec2(hd.x - h * 0.09f, hd.y - h * 0.15f), ImVec2(hd.x + h * 0.09f, hd.y - h * 0.05f), rgb(0x2A2622), 2 * S);
    } else if (p.hat == 2) {                              // a flat cap
        dl->AddRectFilled(ImVec2(hd.x - h * 0.11f, hd.y - h * 0.12f), ImVec2(hd.x + h * 0.15f, hd.y - h * 0.05f), rgb(0x6A5E4A), 3 * S);
    }
    if (p.extra == 1) dl->AddRectFilled(ImVec2(f.x + w * 0.35f, f.y - h * 0.62f), ImVec2(f.x + w * 0.85f, f.y - h * 0.40f), rgb(0xEDE8DA));   // a newspaper under the arm
    if (p.extra == 2) dl->AddRectFilled(ImVec2(f.x + w * 0.45f, f.y - h * 0.34f), ImVec2(f.x + w * 1.05f, f.y - h * 0.16f), rgb(0x5A3A1E), 1.5f * S);   // a briefcase
    if (mark) dl->AddRect(ImVec2(f.x - w * 1.1f, f.y - h * 1.08f), ImVec2(f.x + w * 1.25f, f.y + 2 * S), rgb(0xC0392B), 3 * S, 0, 2.2f * S);
    if (tick) dl->AddText(ImVec2(f.x - w, f.y - h * 1.30f), rgb(0xC0392B), "!");
}
}

int App::walkGame(const Decision& d, float PW) {
    Sim::Walk wk = Sim::walkOf(d.ref);
    WalkState& W = walk;
    auto R = [&W](int n) { W.rng ^= W.rng << 13; W.rng ^= W.rng >> 17; W.rng ^= W.rng << 5; return n <= 0 ? 0 : (int)(W.rng % (uint32_t)n); };
    auto at = [](int x, int y) { return y * WG_W + x; };
    auto inGrid = [](int x, int y) { return x >= 0 && y >= 0 && x < WG_W && y < WG_H; };
    auto edge = [&](int a1, int a2) { return std::min(a1, a2) * 64 + std::max(a1, a2); };
    auto open = [&](int x0, int y0, int x1, int y1) { return inGrid(x1, y1) && !W.blocked.count(edge(at(x0, y0), at(x1, y1))); };
    int GX = W.gx, GY = W.gy;
    if (W.dec != d.id) {
        W = WalkState();
        W.dec = d.id;
        W.rng = (wk.seed * 2654435761u) ^ ((uint32_t)d.id * 97u) ^ 0x9E3779B9u;
        if (!W.rng) W.rng = 1;
        W.x = 0; W.y = WG_H - 1; W.fromX = W.x; W.fromY = W.y;
        W.gx = WG_W - 1; W.gy = R(WG_H - 1);              // the place, on the far side; the Embassy bottom left
        W.path = {{W.x, W.y}};
        W.node.assign(WG_W * WG_H, 0);
        auto freeNode = [&](int x0, int x1) {
            for (int k = 0; k < 200; k++) {
                int x = x0 + R(x1 - x0 + 1), y = R(WG_H);
                if ((x == 0 && y == WG_H - 1) || (x == W.gx && y == W.gy) || W.node[(size_t)at(x, y)]) continue;
                return at(x, y);
            }
            return -1;
        };
        for (int i = 0; i < (wk.sdr ? 4 : 2); i++) { int n = freeNode(0, WG_W - 2); if (n >= 0) W.node[(size_t)n] = 1; }
        int m1 = freeNode(0, WG_W / 2 - 1), m2 = freeNode(WG_W / 2, WG_W - 1);
        if (m1 >= 0 && m2 >= 0) { W.node[(size_t)m1] = 2; W.node[(size_t)m2] = 2; }
        int st = freeNode(1, WG_W - 2);
        if (st >= 0) W.node[(size_t)st] = 3;
        // roadworks: a few streets closed, never so that the place, a station or the store cannot be reached
        auto reachAll = [&]() {
            std::vector<int> seen((size_t)(WG_W * WG_H), 0), q{at(0, WG_H - 1)};
            seen[(size_t)q[0]] = 1;
            for (size_t i = 0; i < q.size(); i++) {
                int x = q[i] % WG_W, y = q[i] / WG_W;
                static const int DX[] = {1, -1, 0, 0}, DY[] = {0, 0, 1, -1};
                for (int j = 0; j < 4; j++) if (open(x, y, x + DX[j], y + DY[j]) && !seen[(size_t)at(x + DX[j], y + DY[j])]) { seen[(size_t)at(x + DX[j], y + DY[j])] = 1; q.push_back(at(x + DX[j], y + DY[j])); }
            }
            if (!seen[(size_t)at(W.gx, W.gy)]) return false;
            for (int i = 0; i < WG_W * WG_H; i++) if (W.node[(size_t)i] && !seen[(size_t)i]) return false;
            return true;
        };
        for (int k = 0, n = 0; k < 40 && n < 6; k++) {
            int x = R(WG_W), y = R(WG_H), dx = R(2), dy = 1 - dx;
            if (!inGrid(x + dx, y + dy)) continue;
            int e = edge(at(x, y), at(x + dx, y + dy));
            if (W.blocked.count(e)) continue;
            W.blocked.insert(e);
            if (!reachAll()) W.blocked.erase(e); else n++;
        }
        W.limit = (WG_W - 1) + (WG_H - 1) + 7 + (wk.sdr ? 2 : 0);
        for (int i = 0; i < 12; i++) {                     // the people in the street
            WalkPed p; p.x = R(WG_W); p.y = R(WG_H); p.coat = R(6); p.hat = R(3); p.extra = R(3);
            W.peds.push_back(p);
        }
        for (int i = 0; i < wk.watchers; i++) {            // and theirs, if there are any: behind you from the Embassy door
            WalkPed p; p.watcher = true; p.x = 0; p.y = WG_H - 1; p.coat = (R(6) + i * 2) % 6; p.hat = R(3); p.extra = R(3);   // no two of them dressed alike
            p.base = 1 + i + (wk.skill >= 2 ? 1 : 0);
            W.peds.push_back(p);
        }
        W.msg = bi("You leave the Embassy. Nobody is seen unless you stop at a shop window or look back.", "Вы выходите из посольства. Никого не видно, пока не остановитесь у витрины или не оглянетесь.");
        GX = W.gx; GY = W.gy;
    }
    auto activeTeam = [&]() { int n = 0; for (auto& p : W.peds) if (p.watcher && !p.lost) n++; return n; };
    auto stepWorld = [&](int cost) {
        W.steps += cost;
        int L = (int)W.path.size();
        int wi = 0;
        for (auto& p : W.peds) {
            if (p.watcher && !p.lost) {
                int k = p.base + (wk.watchers >= 2 ? (((W.steps + wi * 2) / 3) % 2) * 2 : 0);      // a team takes turns: one close, the others back
                k = std::max(1, std::min(k, L - 1));
                auto q = W.path[(size_t)std::max(0, L - 1 - k)];
                if (wk.skill >= 2 && R(100) < 35) {         // a good team walks the parallel street
                    static const int DX[] = {1, -1, 0, 0}, DY[] = {0, 0, 1, -1};
                    int j = R(4);
                    if (inGrid(q.first + DX[j], q.second + DY[j])) { q.first += DX[j]; q.second += DY[j]; }
                }
                p.x = q.first; p.y = q.second;
                if (wk.skill >= 2 && wi == 0 && W.steps >= 6 && W.steps - cost < 6) p.hat = (p.hat + 1) % 3;    // a hat into a pocket: the look changes
                wi++;
            } else {
                if (p.watcher) wi++;
                if (R(100) < 60) {
                    static const int DX[] = {1, -1, 0, 0}, DY[] = {0, 0, 1, -1};
                    int j = R(4);
                    if (open(p.x, p.y, p.x + DX[j], p.y + DY[j])) { p.x += DX[j]; p.y += DY[j]; }
                }
            }
        }
    };
    auto glimpse = [&](int kind) {                         // kind: 1 a shop window, 0 a look back
        WalkSeen s; s.step = W.steps; s.kind = kind;
        std::vector<std::pair<int, int>> near;
        for (size_t i = 0; i < W.peds.size(); i++) {
            const WalkPed& p = W.peds[i];
            int dist = std::abs(p.x - W.x) + std::abs(p.y - W.y);
            if (dist > 2) continue;
            if (p.watcher && !p.lost && R(100) >= 100 - wk.skill * 15 + (kind == 1 ? 15 : 0)) continue;    // a good team keeps out of sight
            near.push_back({dist, (int)i});
        }
        std::sort(near.begin(), near.end());
        for (size_t i = 0; i < near.size() && i < 5; i++) s.who.push_back(near[i].second);
        if (wk.cs && W.csLeft > 0)
            for (int i : s.who) if (W.peds[(size_t)i].watcher && !W.peds[(size_t)i].lost) { W.flagged.insert(i); W.csLeft = 0; W.msg = bi("Your own team, across the street, signals: the one marked ! is theirs.", "Ваша группа контрнаблюдения с другой стороны улицы подаёт знак: отмеченный ! из наружки."); break; }
        W.seen.push_back(s);
    };
    auto finish = [&](int res) { W.result = res; W.phase = 2; };
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float S_ = S;
    // ---- what to do, and the clock
    ImGui::PushFont(F.uiSmall);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + PW);
    ImGui::TextColored(rgb4(0xA89A7E), "%s", bi("Walk to the red pin: click a corner next to you, or use the arrow keys. You see people only at a shop window (blue) or when you look back (L). "
                                             "The same person in two different streets is following you: click a figure to mark that look. "
                                             "Lose them in the metro (M), a department store (S), or by doubling back; or turn back.",
                                             "Идите к красной булавке: щёлкните по соседнему перекрёстку или нажимайте стрелки. Людей видно только у витрины (синие) или когда вы оглядываетесь (L). "
                                             "Один и тот же человек на двух разных улицах идёт за вами: щёлкните по фигуре, чтобы отметить этот облик. "
                                             "Оторваться можно в метро (M), в универмаге (S) или вернувшись назад; или повернуть домой."));
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    {
        int left = (W.limit - W.steps) * 5;
        std::string clock = wk.meet ? (left >= 0 ? fstr(bi("He waits %d more minutes", "Он ждёт ещё %d мин."), left) : fstr(bi("LATE by %d minutes: he will not wait", "ОПОЗДАНИЕ на %d мин.: он не дождётся"), -left)) : fstr(bi("%d minutes in the street", "%d мин. на улице"), W.steps * 5);
        ImGui::TextColored(rgb4(wk.meet && left < 10 ? 0xE0603A : skin::K_BRASS_HI), "%s", clock.c_str());
        ImGui::SameLine(0, 24 * S);
        ImGui::TextDisabled(bi("Looks back left: %d   Marked: %d", "Можно оглянуться: %d   Отмечено: %d"), 3 - W.looks, (int)W.marked.size());
        if (wk.meet) {                                    // how long he waits, as a bar that runs down
            ImVec2 q = ImGui::GetCursorScreenPos();
            float f = std::max(0.f, std::min(1.f, (float)(W.limit - W.steps) / (float)W.limit));
            dl->AddRectFilled(q, q + ImVec2(PW, 4 * S), rgb(0x3A3028));
            dl->AddRectFilled(q, q + ImVec2(PW * f, 4 * S), rgb(f > 0.3f ? skin::K_BRASS : 0xC0392B));
            ImGui::Dummy(ImVec2(PW, 6 * S));
        }
    }
    // ---- the map
    float MW = PW, MH = 250 * S, mg = 26 * S;
    ImVec2 a = ImGui::GetCursorScreenPos();
    float sx = (MW - 2 * mg) / (WG_W - 1), sy = (MH - 2 * mg) / (WG_H - 1);
    auto P = [&](int x, int y) { return a + ImVec2(mg + x * sx, mg + y * sy); };
    dl->AddRectFilled(a, a + ImVec2(MW, MH), rgb(0xCFC3A6), 4 * S);
    for (int x = 0; x < WG_W - 1; x++) for (int y = 0; y < WG_H - 1; y++) {      // the blocks of houses
        ImVec2 p0 = P(x, y) + ImVec2(9 * S, 9 * S), p1 = P(x + 1, y + 1) - ImVec2(9 * S, 9 * S);
        dl->AddRectFilled(p0, p1, rgb(((x * 7 + y * 3) % 3) ? 0xB3A485 : 0xA99A7B), 2 * S);
        dl->AddRect(p0, p1, rgb(0x8E8064), 2 * S, 0, 1);
    }
    for (int y = 0; y < WG_H; y++) dl->AddLine(P(0, y), P(WG_W - 1, y), rgb(0xE8DFC8), 9 * S);
    for (int x = 0; x < WG_W; x++) dl->AddLine(P(x, 0), P(x, WG_H - 1), rgb(0xE8DFC8), 9 * S);
    for (int e : W.blocked) {                               // roadworks: a red and white barrier across the street
        int a1 = e / 64, a2 = e % 64;
        ImVec2 c0 = P(a1 % WG_W, a1 / WG_W), c1 = P(a2 % WG_W, a2 / WG_W), m = (c0 + c1) * 0.5f;
        bool horiz = std::fabs(c1.x - c0.x) > 1;
        ImVec2 h2 = horiz ? ImVec2(3 * S, 9 * S) : ImVec2(9 * S, 3 * S);
        dl->AddRectFilled(m - h2, m + h2, rgb(0xF2EEE6));
        for (int k = -1; k <= 1; k++) {
            ImVec2 o = horiz ? ImVec2(0, k * 6 * S) : ImVec2(k * 6 * S, 0);
            dl->AddRectFilled(m + o - (horiz ? ImVec2(3 * S, 1.5f * S) : ImVec2(1.5f * S, 3 * S)), m + o + (horiz ? ImVec2(3 * S, 1.5f * S) : ImVec2(1.5f * S, 3 * S)), rgb(0xC0392B));
        }
        dl->AddRect(m - h2, m + h2, rgb(0x7A1E14), 0, 0, 1);
    }
    for (size_t i = 1; i < W.path.size(); i++) {           // where you have walked, in pencil
        auto p0 = W.path[i - 1], p1 = W.path[i];
        bool jump = std::abs(p0.first - p1.first) + std::abs(p0.second - p1.second) > 1;
        if (!jump) dl->AddLine(P(p0.first, p0.second), P(p1.first, p1.second), rgb(0x3A5A9A, 0.6f), 2.5f * S);
    }
    for (int y = 0; y < WG_H; y++) for (int x = 0; x < WG_W; x++) {
        int k = W.node[(size_t)at(x, y)];
        ImVec2 c = P(x, y);
        if (k == 1) { dl->AddRectFilled(c - ImVec2(8 * S, 6 * S), c + ImVec2(8 * S, 6 * S), rgb(0x5A86B8)); dl->AddRect(c - ImVec2(8 * S, 6 * S), c + ImVec2(8 * S, 6 * S), rgb(0x1E3A5A), 0, 0, 1.5f * S); }
        if (k == 2) { dl->AddCircleFilled(c, 10 * S, rgb(0xB0281A)); ImVec2 ts = ImGui::CalcTextSize("M"); dl->AddText(c - ts * 0.5f, rgb(0xFFFFFF), "M"); }
        if (k == 3) { dl->AddRectFilled(c - ImVec2(10 * S, 8 * S), c + ImVec2(10 * S, 8 * S), rgb(0x6A4A2A), 2 * S); dl->AddText(F.uiSmall, F.uiSmall->FontSize * 0.8f, c - ImVec2(9 * S, 6 * S), rgb(0xF0E6D0), bi("shop", "маг.")); }
    }
    {   // the Embassy and the place
        ImVec2 e = P(0, WG_H - 1);
        dl->AddRectFilled(e - ImVec2(10 * S, 10 * S), e + ImVec2(10 * S, 10 * S), rgb(0x8A1E14), 2 * S);
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, e + ImVec2(-20 * S, 11 * S), rgb(0x3A2A1A), bi("Embassy", "Посольство"));
        ImVec2 g = P(GX, GY);
        dl->AddCircleFilled(g - ImVec2(0, 8 * S), 8 * S, rgb(0xC0392B));
        dl->AddTriangleFilled(g - ImVec2(6 * S, 5 * S), g + ImVec2(6 * S, -5 * S), g + ImVec2(0, 6 * S), rgb(0xC0392B));
        bool gone = wk.meet && W.steps > W.limit;
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, g + ImVec2(GX == WG_W - 1 ? -64 * S : -30 * S, 8 * S), rgb(gone ? 0xA0281A : 0x3A2A1A), gone ? bi("he has gone", "он ушёл") : wk.meet ? bi("he is waiting", "он ждёт") : bi("the place", "место"));
        if (wk.meet && !gone) { WalkPed ag; ag.coat = 3; ag.hat = 1; ag.extra = 1; walkFigure(dl, g + ImVec2(-16 * S, 6 * S), 22 * S, ag, false, false, S_, era()); }
    }
    // the people you saw at the last look, where they stood (or, at the end, where theirs really were)
    if (W.phase == 2) {
        for (auto& p : W.peds) if (p.watcher) {
            ImVec2 c = P(p.x, p.y) + ImVec2(12 * S, -2 * S);
            walkFigure(dl, c, 24 * S, p, true, false, S_, era());
        }
    } else if (!W.seen.empty() && W.seen.back().step == W.steps) {
        int n = 0;
        for (int i : W.seen.back().who) {
            const WalkPed& p = W.peds[(size_t)i];
            walkFigure(dl, P(p.x, p.y) + ImVec2((n % 3 - 1) * 9 * S + 12 * S, -2 * S + (n / 3) * 6 * S), 22 * S, p, W.marked.count(lookKey(p)) > 0, W.flagged.count(i) > 0, S_, era());
            n++;
        }
    }
    {   // you
        float tt = std::min(1.f, (float)((ImGui::GetTime() - W.moveT0) / 0.22));
        bool jumped = std::abs(W.fromX - W.x) + std::abs(W.fromY - W.y) > 1;
        ImVec2 c = jumped ? P(W.x, W.y) : P(W.fromX, W.fromY) + (P(W.x, W.y) - P(W.fromX, W.fromY)) * (tt * tt * (3 - 2 * tt));
        float pulse = 0.5f + 0.5f * std::sin((float)ImGui::GetTime() * 4);
        dl->AddCircleFilled(c, 9 * S, rgb(0x2D4C8A));
        dl->AddCircle(c, 12 * S + 2 * S * pulse, rgb(0x2D4C8A, 0.6f), 0, 2 * S);
    }
    int moveTo = -1;
    if (W.phase == 0) {                                     // the corners you can walk to
        static const int DX[] = {1, -1, 0, 0}, DY[] = {0, 0, 1, -1};
        static const ImGuiKey KEY[] = {ImGuiKey_RightArrow, ImGuiKey_LeftArrow, ImGuiKey_DownArrow, ImGuiKey_UpArrow};
        for (int j = 0; j < 4; j++) {
            int nx = W.x + DX[j], ny = W.y + DY[j];
            if (!open(W.x, W.y, nx, ny)) continue;
            ImVec2 c = P(nx, ny);
            ImGui::SetCursorScreenPos(c - ImVec2(14 * S, 14 * S));
            ImGui::PushID(j + 900);
            bool hit = uiInvisibleButton("##wk", ImVec2(28 * S, 28 * S));
            ImGui::PopID();
            uiRec(fstr("walk:%d:%d", nx, ny));
            bool hov = ImGui::IsItemHovered();
            dl->AddCircle(c, 13 * S, rgb(0x2D4C8A, hov ? 0.95f : 0.45f), 0, hov ? 3 * S : 2 * S);
            if (hit || ImGui::IsKeyPressed(KEY[j], false)) moveTo = at(nx, ny);
        }
    }
    {   // what the marks on the map are
        ImVec2 mp = ImGui::GetIO().MousePos;
        if (mp.x >= a.x && mp.y >= a.y && mp.x < a.x + MW && mp.y < a.y + MH && cfg.tooltips && ImGui::IsWindowHovered())
            for (int y = 0; y < WG_H; y++) for (int x = 0; x < WG_W; x++) {
                ImVec2 c = P(x, y);
                if (std::fabs(mp.x - c.x) > 11 * S || std::fabs(mp.y - c.y) > 11 * S) continue;
                int k = W.node[(size_t)at(x, y)];
                const char* tip = k == 1 ? bi("A shop window: stopping here shows you the street behind you, in the glass. Nobody notices.", "Витрина: остановившись здесь, вы видите в стекле улицу за спиной. Никто не замечает.")
                                : k == 2 ? bi("The metro: down, on to a train, off as the doors close, and up at the other station.\nThe surest way to lose them. A team that is lost this way writes it down.", "Метро: вниз, в вагон, наружу, когда закрываются двери, и наверх на другой станции.\nВернейший способ оторваться. Бригада, которую так сбросили, это запишет.")
                                : k == 3 ? bi("A department store with doors on two streets: in one, out the other. Loses some teams; looks innocent.", "Универмаг с дверями на две улицы: вошли в одну, вышли в другую. Сбрасывает часть бригад и выглядит невинно.")
                                : (x == GX && y == GY) ? (wk.meet ? bi("The meeting place.", "Место встречи.") : bi("The place.", "Место.")) : (x == 0 && y == WG_H - 1) ? bi("The Embassy.", "Посольство.") : nullptr;
                if (tip) ImGui::SetTooltip("%s", tip);
            }
    }
    ImGui::SetCursorScreenPos(a + ImVec2(0, MH + 6 * S));
    if (moveTo >= 0) {
        bool back = W.path.size() >= 2 && at(W.path[W.path.size() - 2].first, W.path[W.path.size() - 2].second) == moveTo;
        W.fromX = W.x; W.fromY = W.y; W.moveT0 = ImGui::GetTime();
        W.x = moveTo % WG_W; W.y = moveTo / WG_W;
        W.path.push_back({W.x, W.y});
        stepWorld(1);
        sfx("step");
        int k = W.node[(size_t)moveTo];
        if (back) {                                     // doubling back: anyone close behind must walk past you, and drop off
            W.doubles++;
            for (auto& p : W.peds) if (p.watcher && !p.lost && std::abs(p.x - W.x) + std::abs(p.y - W.y) <= 1) { p.lost = true; W.metroHot = true; p.x = R(WG_W); p.y = R(WG_H); }
            glimpse(0);
            W.msg = bi("You turn on your heel and walk back the way you came, face to face with whoever was behind you. Anyone following that close has to walk past you and drop off. A team notes a man who does that.", "Вы разворачиваетесь и идёте назад, лицом к тем, кто шёл за вами. Кто шёл вплотную, вынужден пройти мимо и отстать. Наружка запоминает того, кто так делает.");
        } else if (k == 1) { glimpse(1); sfx("bell"); W.msg = bi("A shop window. You look at the hats in it, and at the street behind you in the glass.", "Витрина. Вы разглядываете шляпы, а в стекле улицу за спиной."); }
        else if (k == 2) W.msg = bi("A metro station. Go down, and change at the last moment: anyone behind you must show himself or lose you.", "Станция метро. Спуститесь и пересядьте в последний момент: тот, кто идёт за вами, должен либо выдать себя, либо потерять вас.");
        else if (k == 3) W.msg = bi("A department store with a door on two streets.", "Универмаг с выходами на две улицы.");
        else W.msg.clear();
        if (W.x == GX && W.y == GY) { W.phase = 1; W.msg = wk.meet ? bi("You are at the place. He is waiting. Go through with it, or walk past and go home?", "Вы на месте. Он ждёт. Идти на встречу или пройти мимо и вернуться?") : bi("You are at the place. Do it, or walk past and go home?", "Вы на месте. Выполнить или пройти мимо и вернуться?"); }
    }
    if (!W.msg.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + PW);
        ImGui::TextColored(rgb4(0xE8D9B0), "%s", W.msg.c_str());
        ImGui::PopTextWrapPos();
    }
    // ---- what you have seen: the latest look first
    if (W.phase < 2) {
        ImGui::PushFont(F.uiSmall);
        ImGui::TextDisabled("%s", W.seen.empty() ? bi("Nobody seen yet.", "Пока никого не видно.") : bi("What you have seen (click a figure to mark that look):", "Кого вы видели (щёлкните по фигуре, чтобы отметить облик):"));
        ImGui::PopFont();
        float fh = 44 * S;
        int rows = 0;
        for (int r = (int)W.seen.size() - 1; r >= 0 && rows < 3; r--, rows++) {
            const WalkSeen& s = W.seen[(size_t)r];
            ImVec2 q = ImGui::GetCursorScreenPos();
            std::string lab = fstr(bi("%d min, %s", "%d мин., %s"), s.step * 5, s.kind == 1 ? bi("shop window", "витрина") : bi("looking back", "оглянулись"));
            dl->AddText(F.uiSmall, F.uiSmall->FontSize, q + ImVec2(0, fh * 0.3f), rgb(0xA89A7E), lab.c_str());
            if (s.who.empty()) dl->AddText(F.uiSmall, F.uiSmall->FontSize, q + ImVec2(150 * S, fh * 0.3f), rgb(0x8A7E66), bi("nobody near", "рядом никого"));
            for (size_t j = 0; j < s.who.size(); j++) {
                const WalkPed& p = W.peds[(size_t)s.who[j]];
                ImVec2 c = q + ImVec2(160 * S + j * 46 * S, fh);
                ImGui::SetCursorScreenPos(c - ImVec2(16 * S, fh));
                ImGui::PushID(r * 16 + (int)j + 2000);
                if (uiInvisibleButton("##fig", ImVec2(32 * S, fh))) { int k = lookKey(p); if (!W.marked.erase(k)) W.marked.insert(k); }
                ImGui::PopID();
                if (rows == 0) uiRec(fstr("walkfig:%d", (int)j));
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", lookName(p).c_str());
                walkFigure(dl, c, fh - 4 * S, p, W.marked.count(lookKey(p)) > 0, W.flagged.count(s.who[j]) > 0, S_, era());
            }
            ImGui::SetCursorScreenPos(q + ImVec2(0, fh + 6 * S));
        }
        ImGui::Dummy(ImVec2(PW, 4 * S));
    }
    // ---- what you can do
    int out = -1;
    if (W.phase == 0) {
        ImGui::BeginDisabled(W.looks >= 3);
        if (uiBtn("Look back (L)##walk", ImVec2(130 * S, 0)) || (W.looks < 3 && ImGui::IsKeyPressed(ImGuiKey_L, false))) {
            W.looks++;
            glimpse(0);
            for (auto& p : W.peds) if (p.watcher && !p.lost) p.base = std::min(4, p.base + 1);      // if they are there, they drop back
            W.msg = bi("You turn round, as if to read a street sign. If anyone is behind you, he knows now that you look.", "Вы оборачиваетесь, будто читаете табличку с названием улицы. Если кто-то идёт следом, теперь он знает, что вы проверяетесь.");
        }
        ImGui::EndDisabled();
        uiRec("walk:back");
        int k = W.node[(size_t)at(W.x, W.y)];
        if (k == 2) {
            ImGui::SameLine();
            if (uiBtn("Take the metro (M)##walk", ImVec2(170 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_M, false)) {
                int other = -1;
                for (int i = 0; i < WG_W * WG_H; i++) if (W.node[(size_t)i] == 2 && i != at(W.x, W.y)) other = i;
                if (other >= 0) {
                    if (activeTeam() > 0) W.metroHot = true;
                    int lost = 0;
                    for (auto& p : W.peds) if (p.watcher && !p.lost && R(100) < 62 - wk.skill * 12) { p.lost = true; lost++; }
                    W.fromX = W.x; W.fromY = W.y; W.moveT0 = ImGui::GetTime();
                    W.x = other % WG_W; W.y = other / WG_W;
                    W.path.push_back({W.x, W.y});
                    stepWorld(2);
                    sfx("car");
                    for (auto& p : W.peds) if (p.watcher && p.lost) { p.x = R(WG_W); p.y = R(WG_H); }
                    W.msg = bi("Down the escalator, on to the train, off again as the doors close. You come up at the other station.", "Вниз по эскалатору, в вагон, и наружу, когда двери уже закрываются. Вы выходите на другой станции.");
                    (void)lost;
                }
            }
            uiRec("walk:metro");
        }
        if (k == 3) {
            ImGui::SameLine();
            if (uiBtn("Through the store (S)##walk", ImVec2(190 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_S, false)) {
                for (auto& p : W.peds) if (p.watcher && !p.lost && R(100) < 40 - wk.skill * 8) { p.lost = true; p.x = R(WG_W); p.y = R(WG_H); }
                stepWorld(1);
                W.msg = bi("In through the perfume counter, out through the door on the other street.", "Внутрь мимо парфюмерного отдела, наружу через дверь на другую улицу.");
            }
            uiRec("walk:store");
        }
        ImGui::SameLine();
        if (uiBtn("Turn back, go home##walk", ImVec2(170 * S, 0))) finish(0);
        uiRec("walk:home");
    } else if (W.phase == 1) {
        if (uiPrimary(wk.meet ? "Go through with it (Enter)##walk" : "Do it (Enter)##walk", ImVec2(240 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) finish(wk.meet && W.steps > W.limit ? 3 : activeTeam() > 0 ? 2 : 1);
        uiRec("walk:go");
        ImGui::SameLine();
        if (uiBtn("Walk past, go home##walk", ImVec2(180 * S, 0))) finish(0);
        uiRec("walk:past");
    } else {
        // the truth, at once: what was really behind you
        int n = 0, still = 0;
        for (auto& p : W.peds) if (p.watcher) { n++; if (!p.lost) still++; }
        std::string t;
        if (n == 0) t = W.result == 0 ? bi("Nobody was following you. You turned back for nothing: the errand waits for another day.", "За вами никто не шёл. Вы повернули зря: дело ждёт другого дня.") : W.result == 3 ? bi("Nobody was following you, but you were too late: he had gone.", "За вами никто не шёл, но вы опоздали: он ушёл.") : bi("Nobody was following you. Clean.", "За вами никто не шёл. Чисто.");
        else {
            t = g_lang ? fstr("За вами шли: %d (отмечены на карте):\n", n) : fstr("There %s %d of them (marked on the map):\n", n == 1 ? "was" : "were", n);
            for (auto& p : W.peds) if (p.watcher) t += "  - " + lookName(p) + (p.lost ? bi(": lost on the way.\n", ": отстал по дороге.\n") : bi(": with you to the end.\n", ": шёл до конца.\n"));
            if (W.result == 0) t += bi("\nYou turned back. They learned nothing: the agent and the place are safe.", "\nВы повернули назад. Они ничего не узнали: агент и место в безопасности.");
            else if (W.result == 2) t += wk.meet ? bi("\nThey saw the meeting. Your agent's face is in their files now.", "\nОни видели встречу. Лицо вашего агента теперь в их картотеке.") : bi("\nThey saw where you went. The place is known to them.", "\nОни видели, куда вы шли. Место им известно.");
            else if (W.result == 1) t += bi("\nYou shook them off and went on alone. Nobody saw it.", "\nВы оторвались и пошли дальше один. Никто ничего не видел.");
            else t += bi("\nYou were too late: he had gone.", "\nВы опоздали: он ушёл.");
        }
        if (W.metroHot) t += bi("\nYour tricks (the metro, doubling back) will be in their report on you.", "\nВаши приёмы (метро, возврат назад) попадут в их отчёт о вас.");
        if (n > 0) {                                        // where they could have been seen: the lesson for next time
            int seenN = 0, twice = 0;
            for (auto& p : W.peds) if (p.watcher) {
                int c = 0;
                for (auto& sn : W.seen) for (int i : sn.who) if (&W.peds[(size_t)i] == &p) c++;
                seenN += c > 0; twice += c >= 2;
            }
            if (W.seen.empty()) t += bi("\n\nYou never stopped to look. A shop window or two on the way would have shown them.", "\n\nВы ни разу не остановились посмотреть. Пара витрин по дороге показала бы их.");
            else if (seenN == 0) t += bi("\n\nThey never came into sight: a good team. More shop windows, or a tail check before, give you more chances.", "\n\nОни ни разу не попались на глаза: хорошая бригада. Больше витрин или проверочный маршрут перед этим дают больше шансов.");
            else if (twice > 0) t += fstr(bi("\n\n%d of them could be seen twice, in different streets: that is the sign. Below, ringed in red.", "\n\nВидно дважды, на разных улицах: %d. Это и есть признак. Ниже они обведены красным."), twice);
            else t += bi("\n\nEach was seen only once: not enough to be sure. One more look would have told you.", "\n\nКаждого видели только раз: этого мало, чтобы быть уверенным. Ещё один взгляд всё бы прояснил.");
        }
        // the account scrolls if it is long, so that Continue stays on the screen
        {
            const ImGuiViewport* vp = ImGui::GetMainViewport();
            float room = vp->WorkPos.y + vp->WorkSize.y - ImGui::GetCursorScreenPos().y - ImGui::GetFrameHeight() - 48 * S;
            ImGui::SetNextWindowSizeConstraints(ImVec2(PW, 40 * S), ImVec2(PW, std::max(120 * S, room)));
            ImGui::BeginChild("walktruth", ImVec2(PW, 0), ImGuiChildFlags_AutoResizeY);
            dl = ImGui::GetWindowDrawList();
        }
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + PW - 14 * S);
        ImGui::PushFont(F.uiBold);
        ImGui::TextColored(rgb4(W.result == 2 ? 0xE0603A : W.result == 0 || W.result == 1 ? 0x8BC08B : 0xE8D9B0), "%s", W.result == 2 ? bi("FOLLOWED", "СЛЕЖКА") : W.result == 1 ? bi("CLEAN", "ЧИСТО") : W.result == 0 ? bi("TURNED BACK", "ПОВЕРНУЛИ НАЗАД") : bi("TOO LATE", "ОПОЗДАЛИ"));
        ImGui::PopFont();
        ImGui::TextUnformatted(t.c_str());
        ImGui::PopTextWrapPos();
        if (n > 0 && !W.seen.empty()) {                     // your looks again, with theirs ringed
            float fh = 40 * S;
            int rows = 0;
            for (int r = (int)W.seen.size() - 1; r >= 0 && rows < 4; r--) {
                const WalkSeen& sn = W.seen[(size_t)r];
                bool any = false;
                for (int i : sn.who) if (W.peds[(size_t)i].watcher) any = true;
                if (!any) continue;
                rows++;
                ImVec2 q = ImGui::GetCursorScreenPos();
                dl->AddText(F.uiSmall, F.uiSmall->FontSize, q + ImVec2(0, fh * 0.3f), rgb(0xA89A7E), fstr(bi("%d min, %s", "%d мин., %s"), sn.step * 5, sn.kind == 1 ? bi("shop window", "витрина") : bi("looking back", "оглянулись")).c_str());
                for (size_t j = 0; j < sn.who.size(); j++) {
                    const WalkPed& p = W.peds[(size_t)sn.who[j]];
                    walkFigure(dl, q + ImVec2(160 * S + j * 44 * S, fh), fh - 4 * S, p, p.watcher, false, S_, era());
                }
                ImGui::Dummy(ImVec2(PW - 20 * S, fh + 4 * S));
            }
        }
        ImGui::EndChild();
        dl = ImGui::GetWindowDrawList();
        if (uiPrimary("Continue##walk", ImVec2(160 * S, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) out = W.result + (W.metroHot ? 4 : 0);
        uiRec("walk:continue");
    }
    return out;
}
