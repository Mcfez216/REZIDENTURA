// ui_launch.cpp - the launcher: the small window the game opens in. Continue, a new career (where to begin,
// background, rules), saved games, the service records of past careers, settings, the handbook.
// When a career is begun or loaded the window grows into the desk (main_win32.cpp does the resizing).
#include "records.h"
#include "ui.h"
#include "casefiles.h"
#include "world_config.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace gfx;

bool menuRow(const char* id, const char* titleIn, const char* subIn, float w, float S, bool enabled = true, int ic = -1);

namespace {
const char* const DIFF_LABEL[] = {"Forgiving", "Standard", "Unforgiving"};
const char* const DIFF_TEXT[] = {
    "The watchers are fewer and slower, and agents forgive a missed meeting.",
    "The game as it is meant to be played.",
    "More watchers, sharper counter-intelligence, and less patience at Centre."};
const int STARTS[] = {TH_MOSCOW, TH_LONDON, TH_VIENNA, TH_HELSINKI, TH_ROME, TH_DELHI, TH_WASHINGTON, TH_PARIS, TH_BERLIN1, TH_BONN};
const char* const ROLE_TITLE[] = {"case officer", "senior case officer", "head of line", "Rezident"};
const char* const MONTHS[] = {"", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};

std::string startLabel(int th) {
    const Theatre& t = THEATRES[th];
    if (t.training) return "Moscow, June 1968: the training course";
    return std::string(th == TH_BERLIN1 ? "East Berlin" : t.city) + ", " + MONTHS[t.sm] + " " + std::to_string(t.sy) + ", " + ROLE_TITLE[t.role];
}
std::string startText(int th) {
    const Theatre& t = THEATRES[th];
    if (t.training) return "Three weeks of field exercises. After each one the instructor explains what happened and what you missed. Then London. Recommended for a first career.";
    std::string s = std::string("You arrive as ") + RANK[Sim::startRank(th)] + ", " + t.cover + ". ";
    if (t.slot == 0) s += "The whole career lies ahead: four postings, each decided by how the last one went.";
    else if (t.slot == 3) s += "The last posting of a career, and the end of the state you serve. Experienced, and expected to deliver.";
    else s += "The earlier postings are behind you; you start with the experience they would have given you. Later postings follow from how this one goes.";
    if (t.role >= 2) s += fstr(" You command %d officers of your own.", t.subs);
    else if (t.role == 1) s += " One junior officer works under you.";
    return s;
}


/** A heading in brass capitals with a rule to the right. */
void caption(const char* t, float S) { (void)S; uiSection(t); }
void hint(const std::string& t) {
    ImGui::PushFont(F.uiSmall);
    ImGui::PushStyleColor(ImGuiCol_Text, rgb4(skin::K_DIM));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
    ImGui::TextUnformatted(t.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> v;
    std::string cur;
    for (char c : s) { if (c == sep) { v.push_back(cur); cur.clear(); } else cur += c; }
    v.push_back(cur);
    return v;
}
}  // namespace

/** A row of a menu: an icon in a brass ring, a title in capitals and a line under it, the whole row clickable. */
bool menuRow(const char* id, const char* titleIn, const char* subIn, float w, float S, bool enabled, int ic) {
    using namespace skin;
    const char* title = tr(titleIn);
    const char* sub = subIn ? tr(subIn) : nullptr;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = (sub && *sub ? 50 : 38) * S;
    ImGui::BeginDisabled(!enabled);
    bool r = ImGui::InvisibleButton(id, ImVec2(w, h));
    ImGui::EndDisabled();
    uiRec(id);
    bool hov = enabled && ImGui::IsItemHovered();
    bool held = hov && ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float al = enabled ? 1 : 0.45f;
    // each row is a card of its own: a raised panel with a thin brass edge, a red wash and a brass bar when hovered
    ImVec2 q = p + ImVec2(w, h);
    float rr = 4 * S;
    dl->AddRectFilledMultiColor(p, q, rgb(held ? K_PANEL_LO : K_ROW), rgb(held ? K_PANEL_LO : K_ROW), rgb(K_PANEL_LO), rgb(K_PANEL_LO));
    if (hov) dl->AddRectFilledMultiColor(p, q, rgb(K_RED_LO, 0.85f), rgb(K_RED_LO, 0.0f), rgb(K_RED_LO, 0.0f), rgb(K_RED_LO, 0.85f));
    dl->AddRect(p, q, rgb(hov ? K_BRASS : K_BRASS_LO, hov ? 0.9f : 0.45f), rr, 0, 1);
    if (hov) dl->AddRectFilled(p + ImVec2(1, 1), ImVec2(p.x + 4 * S, q.y - 1), rgb(K_BRASS_HI));
    // the icon in a brass ring
    float x = p.x + 16 * S;
    if (ic >= 0) {
        ImVec2 c(p.x + 30 * S, p.y + h / 2);
        dl->AddCircleFilled(c, 15 * S, rgb(hov ? K_RED : K_INSET, al), 32);
        dl->AddCircle(c, 15 * S, rgb(hov ? K_BRASS_HI : K_BRASS, 0.8f * al), 32, 1.3f * S);
        icon(dl, ic, c, 17 * S, rgb(hov ? K_BRASS_HI : K_BRASS, al));
        x = p.x + 58 * S;
    }
    float ty = p.y + (sub && *sub ? 7 * S : (h - F.uiMed->FontSize) / 2);
    dl->AddText(F.uiMed, F.uiMed->FontSize, ImVec2(x, ty), rgb(hov ? K_BRASS_HI : K_TEXT, al), title);
    if (sub && *sub) {
        ImGui::PushClipRect(ImVec2(x, p.y), ImVec2(q.x - 36 * S, q.y), true);
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, ImVec2(x, ty + F.uiMed->FontSize + 4 * S), rgb(K_DIM, al), sub);
        ImGui::PopClipRect();
    }
    // a chevron on the right
    ImVec2 c(q.x - 20 * S + (hov ? 3 * S : 0), p.y + h / 2);
    dl->AddLine(c + ImVec2(-4 * S, -6 * S), c + ImVec2(2 * S, 0), rgb(hov ? K_BRASS_HI : K_BRASS_LO, al), 1.8f * S);
    dl->AddLine(c + ImVec2(2 * S, 0), c + ImVec2(-4 * S, 6 * S), rgb(hov ? K_BRASS_HI : K_BRASS_LO, al), 1.8f * S);
    return r && enabled;
}

/** A small heading over a group of menu rows. */
static void menuHead(const char* label, float S) {
    using namespace skin;
    ImGui::Dummy(ImVec2(1, 4 * S));
    ImVec2 p = ImGui::GetCursorScreenPos();
    std::string t = upper(tr(label));
    tracked(ImGui::GetWindowDrawList(), F.uiCaps, F.uiCaps->FontSize, p + ImVec2(2 * S, 0), rgb(K_BRASS), t.c_str(), 2 * S);
    ImGui::Dummy(ImVec2(1, F.uiCaps->FontSize + 2 * S));
}

// ---------------------------------------------------------------------------- the service records
void App::readArchive() {
    archive.clear();
    std::ifstream f(std::filesystem::u8path(saveDir + "/service-records.txt"));
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto v = split(line, '\t');
        if (v.size() < 14 || v[0] != "1") continue;
        Record r;
        r.officer = v[1]; r.rank = v[2]; r.background = atoi(v[3].c_str()); r.start = atoi(v[4].c_str());
        r.difficulty = atoi(v[5].c_str()); r.ironman = v[6] == "1"; r.seed = v[7]; r.ended = v[8]; r.ending = v[9];
        r.postings = v[10]; r.recruited = atoi(v[11].c_str()); r.awards = atoi(v[13].c_str());
        if (!v[12].empty()) for (auto& c : split(v[12], ',')) { int k = atoi(c.c_str()); if (k >= 0 && k < N_CITATION) r.cites.push_back(k); }
        if (r.start < 0 || r.start >= (int)THEATRES.size()) r.start = TH_LONDON;
        archive.push_back(r);
    }
    archiveRead = true;
}

void App::recordCareer() {
    GameState& g = sim.g;
    if (g.archived || g.phase != PH_OVER) return;
    g.archived = true;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(saveDir), ec);
    std::string path = saveDir + "/service-records.txt";
    bool fresh = !std::filesystem::exists(std::filesystem::u8path(path), ec);
    std::ofstream f(std::filesystem::u8path(path), std::ios::app);
    if (fresh) f << "# Rezidentura: service records. One line per finished career; the game reads this file. Delete it to start the records afresh.\n";
    f << sim.archiveLine() << "\n";
    archiveRead = false;
    autosave();
}

/** Citations earned across all careers (and "Every road", which only the records as a whole can earn). */
std::vector<bool> App::citationsEarned() {
    if (!archiveRead) readArchive();
    std::vector<bool> got(N_CITATION, false);
    bool bg[4] = {};
    for (auto& r : archive) {
        for (int c : r.cites) got[c] = true;
        if (r.background >= 0 && r.background < 4) bg[r.background] = true;
    }
    got[CI_ALLBACK] = bg[0] && bg[1] && bg[2] && bg[3];
    return got;
}

// ---------------------------------------------------------------------------- the launcher
ImVec2 App::launcherSize() const { return ImVec2(std::floor(1040 * S), std::floor(650 * S)); }

bool App::launcherDragAt(float x, float y) const {
    ImVec2 sz = launcherSize();
    return !inGame && y >= 0 && y < 46 * S && x < sz.x - 96 * S && !ImGui::IsAnyItemHovered();
}

void App::peekAutosave() {
    peekDone = true;
    peekOk = false;
    std::ifstream f(std::filesystem::u8path(saveDir + "/autosave.rez"), std::ios::binary);
    if (!f) return;
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    Sim t;
    if (!t.load(buf)) { peekLine1 = "The last game could not be read"; peekLine2 = "It may be from an older version of the game."; return; }
    const GameState& g = t.g;
    const Theatre& th = THEATRES[g.theatre];
    peekOk = true;
    if (g.phase == PH_OVER) {
        peekLine1 = std::string(RANK[g.rank]) + " " + g.officer + ", the career is over";
        peekLine2 = "Open it to read the final record.";
        return;
    }
    peekLine1 = (th.training ? std::string("Senior Lieutenant ") : std::string(RANK[g.rank]) + " ") + g.officer + ": " + th.city;
    peekLine2 = fmtDay(g.day) + "   -   " + DIFF_LABEL[std::max(0, std::min(2, g.difficulty))] + "   -   world " + std::to_string(g.seed) + (g.ironman ? "   -   ironman" : "");
}

void App::titleScreen() {
    using namespace skin;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize(), b = a + sz;
    if (!peekDone) peekAutosave();
    pushInk(true);
    float M = std::floor(14 * S);
    // ---- the poster on the left, in a brass frame: the banner field, rays, and the emblem in gold
    float PWD = std::floor(std::min(372 * S, sz.x * 0.36f));
    ImVec2 pa(a.x + M, a.y + M), pb(a.x + M + PWD, b.y - M);
    dl->AddRectFilled(pa + ImVec2(4 * S, 6 * S), pb + ImVec2(4 * S, 6 * S), rgb(0, 0.45f));
    dl->AddRectFilledMultiColor(pa, pb, rgb(0x9A120E), rgb(0x7E0D0A), rgb(0x3A0505), rgb(0x540808));
    dl->PushClipRect(pa, pb, true);
    ImVec2 em = (pa + pb) * 0.5f + ImVec2(0, -sz.y * 0.03f);
    float E = std::min(PWD * 0.6f, sz.y * 0.4f);
    for (int i = 0; i < 40; i++) {
        float a0 = i * 6.2831853f / 40, a1 = a0 + 6.2831853f / 80;
        dl->AddTriangleFilled(em, em + ImVec2(std::cos(a0), std::sin(a0)) * (sz.y * 1.2f), em + ImVec2(std::cos(a1), std::sin(a1)) * (sz.y * 1.2f), rgb(0xFFD27A, 0.03f));
    }
    dl->AddCircleFilled(em, E * 0.66f, rgb(0xFFD27A, 0.04f), 64);
    hammerSickle(dl, em + ImVec2(5 * S, 7 * S), E, rgb(0x200000, 0.45f));
    hammerSickle(dl, em, E, rgb(0xE9B73A));
    ImVec2 st = em + ImVec2(E * 0.06f, -E * 0.64f);
    star(dl, st + ImVec2(3 * S, 4 * S), E * 0.10f, rgb(0, 0), 0, rgb(0x200000, 0.45f), 3 * S);
    star(dl, st, E * 0.10f, rgb(0, 0), 0, rgb(0xE9B73A), 3 * S);
    // a vignette, so the poster sits back in its frame
    dl->AddRectFilledMultiColor(pa, ImVec2(pb.x, pa.y + 90 * S), rgb(0, 0.35f), rgb(0, 0.35f), rgb(0, 0), rgb(0, 0));
    dl->AddRectFilledMultiColor(ImVec2(pa.x, pb.y - 120 * S), pb, rgb(0, 0), rgb(0, 0), rgb(0, 0.5f), rgb(0, 0.5f));
    {
        const char* yrs = "1968  \xC2\xB7  1991";
        float tw = trackedWidth(F.bar, F.bar->FontSize, yrs, 3 * S);
        float yy = pb.y - 50 * S;
        tracked(dl, F.bar, F.bar->FontSize, ImVec2((pa.x + pb.x - tw) / 2, yy), rgb(0xF2D58A, 0.9f), yrs, 3 * S);
        divider(dl, ImVec2(pa.x + 40 * S, yy - 16 * S), PWD - 80 * S, S, 0.8f);
    }
    dl->PopClipRect();
    trim(dl, pa, pb, S);
    // ---- the panel on the right
    ImVec2 ra(pb.x + M, a.y + M), rb(b.x - M, b.y - M);
    skin::frame(dl, ra, rb, S);
    // window controls (the window has no frame of its own)
    {
        auto ctl = [&](const char* id, ImVec2 c, bool close) {
            ImGui::SetCursorScreenPos(c - ImVec2(17 * S, 14 * S));
            bool hit = ImGui::InvisibleButton(id, ImVec2(34 * S, 28 * S));
            uiRec(id);
            bool hov = ImGui::IsItemHovered();
            if (hov) dl->AddRectFilled(c - ImVec2(17 * S, 14 * S), c + ImVec2(17 * S, 14 * S), rgb(close ? K_RED : K_ROW));
            icon(dl, close ? IC_CLOSE : IC_MIN, c, 16 * S, rgb(hov ? K_TEXT : K_DIM));
            return hit;
        };
        if (ctl("window:close", ImVec2(rb.x - 26 * S, ra.y + 24 * S), true)) wantQuit = true;
        if (ctl("window:minimise", ImVec2(rb.x - 62 * S, ra.y + 24 * S), false)) wantMinimise = true;
    }
    float L = ra.x + 36 * S, R = rb.x - 36 * S;
    // the title
    float tsize = std::floor(F.title->FontSize * 0.64f);
    float ty = ra.y + 40 * S;
    dl->AddText(F.title, tsize, ImVec2(L + 2 * S, ty + 3 * S), rgb(0, 0.6f), "РЕЗИДЕНТУРА");
    dl->AddText(F.title, tsize, ImVec2(L, ty), rgb(K_BRASS_HI), "РЕЗИДЕНТУРА");
    dl->AddText(F.uiSmall, F.uiSmall->FontSize, ImVec2(L + 2 * S, ty + tsize * 1.22f), rgb(K_DIM), "A KGB officer's career, 1968-1991");
    float top = ty + tsize * 1.22f + F.uiCaps->FontSize + 18 * S;
    divider(dl, ImVec2(L, top), R - L, S, 0.9f);
    top += 18 * S;
    ImGui::SetCursorScreenPos(ImVec2(L - 4 * S, top));
    ImGui::BeginChild("##launch", ImVec2(R - L + 8 * S, rb.y - top - 40 * S), 0, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * S, 6 * S));
    if (page == 1) launchNew();
    else if (page == 2) launchLoad();
    else if (page == 3) launchRecords();
    else if (page == 4) launchOnline();
    else if (page == 6) launchCase();
    else launchHome();
    ImGui::PopStyleVar();
    ImGui::EndChild();
    // the footer
    std::string foot = "Version " REZ_VERSION;
    dl->AddLine(ImVec2(L, rb.y - 34 * S), ImVec2(R, rb.y - 34 * S), rgb(K_BRASS, 0.12f), 1);
    if (!musicPath.empty()) foot = "Version " REZ_VERSION "   \xC2\xB7   Music: 'Soviet March', Shane Ivers (CC BY 4.0)";
    dl->PushClipRect(ImVec2(L, rb.y - 34 * S), ImVec2(musicPath.empty() ? R : R - 220 * S, rb.y), true);
    dl->AddText(F.uiSmall, F.uiSmall->FontSize, ImVec2(L, rb.y - 26 * S), rgb(K_FAINT), foot.c_str());
    dl->PopClipRect();
    if (!musicPath.empty()) {                  // the music: pause it, or turn it down, without leaving the title screen
        ImGui::SetCursorScreenPos(ImVec2(R - 210 * S, rb.y - 30 * S));
        ImGui::PushFont(F.uiSmall);
        bool changed = false;
        if (uiBtn(cfg.musicOn ? "Pause music##mus" : "Play music##mus", ImVec2(90 * S, 0))) { cfg.musicOn = !cfg.musicOn; changed = true; }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110 * S);
        ImGui::SliderInt("##musvol", &cfg.musicVol, 0, 100, "vol %d%%");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Music: \"Soviet March\" by Shane Ivers, silvermansound.com (CC BY 4.0)");
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        ImGui::PopFont();
        if (changed) saveSettings();
    }
    popInk();
}

void App::launchHome() {
    using namespace skin;
    float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // continue: the last game, described
    if (peekOk || !peekLine1.empty()) {
        ImVec2 p = ImGui::GetCursorScreenPos() + ImVec2(4 * S, 0);
        float cw = w - 8 * S, h = 78 * S;
        ImGui::SetCursorScreenPos(p);
        ImGui::BeginDisabled(!peekOk);
        bool hit = ImGui::InvisibleButton("Continue", ImVec2(cw, h));
        ImGui::EndDisabled();
        uiRec("Continue");
        bool hov = peekOk && ImGui::IsItemHovered();
        ImVec2 q = p + ImVec2(cw, h);
        dl->AddRectFilled(p + ImVec2(3 * S, 4 * S), q + ImVec2(3 * S, 4 * S), rgb(0, 0.4f));
        dl->AddRectFilledMultiColor(p, q, rgb(hov ? 0x3C2F24 : 0x32281F), rgb(hov ? 0x3C2F24 : 0x32281F), rgb(0x1F1914), rgb(0x1F1914));
        dl->AddRect(p, q, rgb(hov ? K_BRASS : K_BRASS_LO), 0, 0, 1.2f * S);
        dl->AddRect(p + ImVec2(4 * S, 4 * S), q - ImVec2(4 * S, 4 * S), rgb(K_BRASS, hov ? 0.3f : 0.15f), 0, 0, 1);
        dl->AddRectFilled(p, ImVec2(p.x + 4 * S, q.y), rgb(K_RED));
        tracked(dl, F.uiCaps, F.uiCaps->FontSize, p + ImVec2(22 * S, 10 * S), rgb(K_BRASS), "CONTINUE", 2.2f * S);
        dl->AddText(F.uiTitle, F.uiTitle->FontSize, p + ImVec2(22 * S, 27 * S), rgb(K_TEXT), peekLine1.c_str());
        dl->AddText(F.uiSmall, F.uiSmall->FontSize, p + ImVec2(22 * S, 27 * S + F.uiTitle->FontSize + 3 * S), rgb(K_DIM), peekLine2.c_str());
        if (peekOk) {
            ImVec2 c(q.x - 42 * S, p.y + h / 2);
            dl->AddCircleFilled(c + ImVec2(0, 2 * S), 20 * S, rgb(0, 0.5f), 32);
            dl->AddCircleFilled(c, 20 * S, rgb(hov ? 0xC8402A : K_RED), 32);
            dl->AddCircle(c, 20 * S, rgb(hov ? K_BRASS_HI : K_BRASS), 32, 1.5f * S);
            dl->AddCircle(c, 16 * S, rgb(0, 0.25f), 32, 1);
            dl->AddTriangleFilled(c + ImVec2(-5 * S, -8 * S), c + ImVec2(-5 * S, 8 * S), c + ImVec2(9 * S, 0), rgb(0xFBF3E2));
        }
        if (hit && peekOk && !loadFrom(saveDir + "/autosave.rez")) note = "The last game could not be read (it may be from an older version of the game).";
        ImGui::Dummy(ImVec2(1, 12 * S));
    }
    if (!archiveRead) readArchive();
    auto got = citationsEarned();
    int n = 0;
    for (bool x : got) n += x;
    std::string rec = archive.empty() ? std::string("No career has ended yet") : fstr("%d career%s on file  \xC2\xB7  %d of %d citations", (int)archive.size(), archive.size() == 1 ? "" : "s", n, N_CITATION);
    if (!peekOk && peekLine1.empty() && archive.empty()) {          // nobody has played on this machine: one clear way in
        menuHead("First time?", S);
        if (menuRow("Start here", "Start here", "Training in Moscow with a guide at every step, then your first posting", w, S, true, IC_BOOK)) {
            newStart = TH_MOSCOW; newInternal = 0; newScenario = 0; quickGo = false; page = 1;
        }
    }
    menuHead("Play", S);
    if (menuRow("New career", "New career", "Choose where to begin, your background and the rules", w, S, true, IC_NEW)) { page = 1; }
    if (menuRow("One evening", "One evening  (20-30 minutes)", "A short case in one city: one operation, a few weeks, a score out of 100. The quickest way in", w, S, true, IC_SKIP)) {
        newScenario = 1 + (int)((uint64_t)(ImGui::GetTime() * 1000) % (uint64_t)std::max(1, N_SCENARIO - 1));
        quickGo = true; page = 1;
    }
    challengeRow(w);
    weekRow(w);
    if (menuRow("Make a case", "Make a case", "Choose a city, an operation and the odds; share it with a friend as a short code, or play one they sent", w, S, true, IC_PEN)) { page = 6; caseErr.clear(); }
    if (menuRow("Play online", "Play online", "The shared world, 1955-1991: other officers, every city, one calendar", w, S, true, IC_CABLE)) { page = 4; }
    menuHead("Your files", S);
    if (menuRow("Load a saved game", "Load a saved game", "Named saves, quick saves and the monthly backups", w, S, true, IC_LOAD)) { page = 2; loadList.clear(); }
    if (menuRow("Service records", "Service records", rec.c_str(), w, S, true, IC_RECORDS)) { page = 3; readArchive(); }
    {
        int done = 0, nf = (int)caseFiles().size();
        for (int i = 0; i < nf; i++) if (caseBest(i) == (int)caseFiles()[(size_t)i].qs.size()) done++;
        std::string sub = done ? fstr("Training drills: %d of %d files marked in full", done, nf) : std::string("Training drills: short cases to read and solve, one system at a time");
        if (menuRow("Case files", "Case files", sub.c_str(), w, S, true, IC_SURV)) openCases = true;
    }
    menuHead("Help and settings", S);
    if (menuRow("Settings", "Settings", "Display, windows and keys", w, S, true, IC_GEAR)) openSettings = true;
    if (!pdfPath.empty() && openFile && menuRow("Handbook", "Officer's Handbook", "The manual, as a PDF", w, S, true, IC_BOOK)) openFile(pdfPath);
    if (menuRow("Quit", "Quit", nullptr, w, S, true, IC_QUIT)) wantQuit = true;
}

// Puts the next radio button or checkbox on the same line if it fits, else starts a new line at x.
static void flowNext(const char* label, float x) {
    ImGuiStyle& st = ImGui::GetStyle();
    float w = ImGui::GetFrameHeight() + st.ItemInnerSpacing.x + ImGui::CalcTextSize(tr(label)).x;
    float lastEnd = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetScrollX();
    if (lastEnd + st.ItemSpacing.x + w <= ImGui::GetWindowContentRegionMax().x) ImGui::SameLine();
    else ImGui::SetCursorPosX(x);
}

static bool backLink(float S) {
    using namespace skin;
    const char* id = "\xE2\x80\xB9 Back";
    ImVec2 p = ImGui::GetCursorScreenPos();
    float tw = trackedWidth(F.uiCaps, F.uiCaps->FontSize, "BACK", 2 * S);
    ImVec2 sz(tw + 30 * S, 24 * S);
    bool r = ImGui::InvisibleButton(id, sz);
    uiRec(id);
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 c = rgb(hov ? K_BRASS_HI : K_BRASS);
    ImVec2 m(p.x + 7 * S, p.y + sz.y / 2);
    dl->AddLine(m + ImVec2(4 * S, -5 * S), m + ImVec2(-1 * S, 0), c, 1.6f * S);
    dl->AddLine(m + ImVec2(-1 * S, 0), m + ImVec2(4 * S, 5 * S), c, 1.6f * S);
    tracked(dl, F.uiCaps, F.uiCaps->FontSize, ImVec2(p.x + 20 * S, p.y + (sz.y - F.uiCaps->FontSize) / 2), c, "BACK", 2 * S);
    return r;
}

/** The heading of a page of the launcher. */
static void pageTitle(const char* t) {
    using namespace skin;
    ImVec2 p = ImGui::GetCursorScreenPos();
    std::string u = upper(tr(t));
    tracked(ImGui::GetWindowDrawList(), F.uiTitle, F.uiTitle->FontSize, p + ImVec2(2 * scale, 0), rgb(K_BRASS_HI), u.c_str(), 1.5f * scale);
    ImGui::Dummy(ImVec2(1, F.uiTitle->FontSize + 6 * scale));
}

/** The first page of the officer's personnel file, worked out from the choices on the New career page by starting the career in private. */
std::string App::careerPreview(uint64_t seed) {
    Sim t;
    Sim::CareerOpts o;
    o.start = newStart; o.background = newBackground; o.difficulty = newDifficulty; o.scenario = newScenario;
    o.agency = newAgency; o.illegal = newIllegal; o.nature = newNature; o.kids = newKids;
    o.delegate = depthPreset(newDepth); o.sbWatch = newSbWatch; o.sbBudget = newSbBudget; o.sbEvents = newSbEvents;
    if (newInternal && !newScenario) { o.internal = newInternal; o.agency = 0; o.illegal = false; }
    if (o.agency == 2 && o.start != TH_MOSCOW && o.start != TH_BONN && o.start != TH_BERLIN1 && o.start != TH_BERLIN2 && !o.scenario) o.start = TH_BERLIN1;
    t.newCareer(seed, newName.empty() ? std::string("Sokolov") : newName, o);
    const GameState& g = t.g;
    const Theatre& th = t.T();
    static const char* const SKILL[] = {"raw", "fair", "good", "strong", "outstanding"};
    if (g.internal) {
        return std::string(RANK[g.rank]) + " " + g.officer + ", Second Chief Directorate. " + BACKGROUND_LABEL[g.background] + "; " + NATURE_LABEL[g.nature] + ".\n"
               + "Appointed " + t.iPost() + ", from " + fmtDay(g.day) + ".\n"
               + fstr("Watch teams: %d. Officers for inquiries: %d. Department funds: %d roubles a month and more.\n", t.iTeams(), t.iStaff(), g.funds)
               + fstr("Foreigners in the three embassies: %d. Cases open on the first day: %d.", (int)g.in.fx.size(), (int)g.in.cases.size());
    }
    std::string out = std::string(RANK[g.rank]) + " " + g.officer + (g.agency == 2 ? ", Main Directorate A (HVA)" : ", First Chief Directorate") + ". "
                      + BACKGROUND_LABEL[g.background] + "; " + NATURE_LABEL[g.nature] + ".\n";
    out += std::string(th.training ? "First: the training course in Moscow, from " : "First posting: ") + (th.training ? "" : std::string(th.city) + ", from ") + fmtDay(g.day)
           + (g.illegal ? ", as an illegal under the name " + g.legendName : std::string("")) + ".\n";
    out += "Street craft: " + word(g.you.tradecraft, SKILL, 5) + ".   Judging people: " + word(g.assessment + 10, SKILL, 5)
           + ".   English: " + word(g.langs[0], SKILL, 5) + ".   German: " + word(g.langs[1], SKILL, 5) + ".\n";
    out += "Centre's opinion of you: " + word(g.standCentre, W_STAND, 5) + ".   Station funds: " + (std::string(th.currency) == "pounds" ? fstr("\xC2\xA3%d", g.funds) : std::string(th.currency) == "dollars" ? fstr("$%d", g.funds) : fstr("%d %s", g.funds, th.currency)) + ".\n";
    out += "Family: your wife";
    if (g.kids.empty()) out += ", no children";
    else for (size_t i = 0; i < g.kids.size(); i++)
        out += std::string(i + 1 == g.kids.size() ? " and " : ", ") + (g.kids[i].girl ? "a daughter, " : "a son, ") + g.kids[i].name + fstr(" (%d)", t.kidAge(g.kids[i]));
    out += ".";
    return out;
}

void App::launchNew() {
    if (backLink(S)) { page = 0; return; }
    float w = ImGui::GetContentRegionAvail().x, LW = 150 * S, FW = w - LW - 10 * S;
    {
        float y0 = ImGui::GetCursorPosY();
        pageTitle("New career");
        float y1 = ImGui::GetCursorPosY();
        float bw = ImGui::CalcTextSize(tr("Surprise me")).x + ImGui::GetStyle().FramePadding.x * 2 + 4 * S;
        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + w - bw, y0 - 4 * S));
        if (uiBtn("Surprise me")) {                       // a whole officer, drawn at random
            uint64_t h = (uint64_t)(ImGui::GetTime() * 1000003.0) + (uint64_t)ImGui::GetFrameCount() * 7919;
            auto pick = [&](int n) { h = h * 6364136223846793005ull + 1442695040888963407ull; return (int)((h >> 33) % (uint64_t)n); };
            newName = RU_LAST[pick((int)RU_LAST.size())];
            newScenario = 0;
            newStart = STARTS[pick(10)];
            newBackground = pick(4);
            newNature = pick(5);
            newKids = pick(3);
            newAgency = pick(5) == 0 ? 2 : 0;
            newIllegal = newStart != TH_MOSCOW && pick(6) == 0;
        }
        uiRec("Surprise me");
        ImGui::SetCursorPosY(y1);
    }
    ImGui::BeginChild("##newform", ImVec2(w, ImGui::GetContentRegionAvail().y - 48 * S), 0, ImGuiWindowFlags_NoBackground);
    auto row = [&](const char* label) {
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(F.label);
        ImGui::TextColored(rgb4(skin::K_BRASS), "%s", tr(label));
        ImGui::PopFont();
        ImGui::SameLine(LW);
    };
    row("Surname");
    uiText("##name", newName, ImVec2(220 * S, 0));
    ImGui::SameLine();
    if (uiBtn("Suggest another name")) newName = RU_LAST[(size_t)(ImGui::GetTime() * 1000) % RU_LAST.size()];
    row("Play");
    {
        std::vector<Opt> o;
        for (int i = 0; i < N_SCENARIO; i++) o.push_back({i == 0 ? std::string("A full career, 1968-1991") : std::string("Scenario: ") + SCENARIOS[i].name, i});
        uiCombo("##scenario", newScenario, o, FW);
        if (newScenario > 0) {
            ImGui::SetCursorPosX(LW);
            ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
            hint(std::string(SCENARIOS[newScenario].blurb) + "  A few months, one operation, a score out of 100.");
            ImGui::PopTextWrapPos(); ImGui::EndGroup();
        }
    }
    if (newScenario == 0) {
        row("Begin in");
        std::vector<Opt> o;
        for (int th : STARTS) o.push_back({startLabel(th), th});
        o.push_back({"Moscow, September 1968: internal security (Second Chief Directorate)", 1968});
        o.push_back({"Moscow, September 1975: internal security, senior officer", 1975});
        o.push_back({"Moscow, September 1982: internal security, deputy head of section", 1982});
        int sel = newInternal ? newInternal : newStart;
        if (uiCombo("##start", sel, o, FW)) { if (sel >= 1968) newInternal = sel; else { newInternal = 0; newStart = sel; } }
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
        hint(newInternal ? std::string("You stay at home. The Second Chief Directorate hunts the Western services in Moscow: you watch the diplomats of the American, British and West German embassies, "
                                       "follow the leads to the Soviet citizens they have recruited, and arrest them, or play them back to catch their handlers at the drop. "
                                       "Around the hunt: the leadership's sanctions, the Fifth Directorate's claims on your teams, and the letters of denunciation that arrive every week. A whole career, to August 1991.")
                         : startText(newStart));
        ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    row("Background");
    {
        std::vector<Opt> o;
        for (int i = 0; i < 4; i++) o.push_back({BACKGROUND_LABEL[i], i});
        uiCombo("##background", newBackground, o, FW);
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); hint(BACKGROUND_TEXT[newBackground]); ImGui::EndGroup();
    }
    row("Temperament");
    {
        std::vector<Opt> o;
        for (int i = 0; i < 5; i++) o.push_back({NATURE_LABEL[i], i});
        uiCombo("##nature", newNature, o, FW);
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW); hint(NATURE_TEXT[newNature]); ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    row("Children");
    {
        static const char* const KIDS[] = {"As it falls", "None", "One", "Two"};
        for (int i = 0; i < 4; i++) {
            if (i) flowNext(KIDS[i], LW);
            int v = newKids + 1;
            if (ImGui::RadioButton(tr(KIDS[i]), &v, i)) newKids = v - 1;
            uiRec(std::string("kids:") + KIDS[i]);
        }
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
        hint("You are married, and your wife goes with you. Children bring their own events: schools, illnesses, a birthday you are away for. \"As it falls\" lets the world number decide.");
        ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    row("How much you run");
    {
        static const char* const DEPTH[] = {"Light", "Standard", "Full control"};
        static const char* const DEPTH_TEXT[] = {
            "Your deputy keeps the routine and runs the station's budget and projects: you make the decisions that matter. The best way to start.",
            "You run the agents' meetings yourself; your deputy keeps the routine, the stores, the routes and the station's development.",
            "Everything is yours: every report, every requisition, every route, the grant split line by line and each technical project chosen."};
        for (int i = 0; i < 3; i++) {
            if (i) flowNext(DEPTH[i], LW);
            if (ImGui::RadioButton(tr(DEPTH[i]), &newDepth, i)) {}
            uiRec(std::string("depth:") + DEPTH[i]);
        }
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
        hint(std::string(DEPTH_TEXT[newDepth]) + " Each part can be changed later, one by one, under Station > Station management.");
        ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    row("Sandbox rules");
    {
        ImGui::BeginGroup();
        float sw = std::min(FW * 0.5f, 240 * S);
        ImGui::SetNextItemWidth(sw); ImGui::SliderInt(tr("The watchers##nsw"), &newSbWatch, 25, 200, "%d%%"); uiRec("sb:watch");
        ImGui::SetNextItemWidth(sw); ImGui::SliderInt(tr("Centre's purse##nsb"), &newSbBudget, 25, 300, "%d%%");
        ImGui::SetNextItemWidth(sw); ImGui::SliderInt(tr("Events##nse"), &newSbEvents, 0, 300, "%d%%");
        if (newSbWatch != 100 || newSbBudget != 100 || newSbEvents != 100) { if (uiBtn("Usual rules##sbreset")) newSbWatch = newSbBudget = newSbEvents = 100; }
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
        hint("How often surveillance is out, how much Centre grants for the station's development, and how often the unexpected happens, as shares of the usual. 100% is the game as designed.");
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
    }
    row("Your file");
    {
        uint64_t pseed = (uint64_t)strtoull(newSeed.c_str(), nullptr, 10);
        std::string key = newName + "|" + std::to_string(newScenario) + "|" + std::to_string(newStart) + "|" + std::to_string(newBackground) + "|" + std::to_string(newNature)
                          + "|" + std::to_string(newKids) + "|" + std::to_string(newAgency) + "|" + std::to_string(newIllegal) + "|" + std::to_string(newDifficulty) + "|" + std::to_string(newInternal) + "|" + std::to_string(pseed);
        if (key != previewKey) { previewKey = key; previewText = careerPreview(pseed ? pseed : 7); }
        ImGui::BeginGroup();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(1, 6 * S));
        ImGui::Indent(10 * S);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW - 20 * S);
        ImGui::PushFont(F.small);
        ImGui::TextColored(rgb4(skin::K_TEXT), "%s", previewText.c_str());
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        ImGui::Unindent(10 * S);
        ImGui::Dummy(ImVec2(FW, 6 * S));
        ImGui::EndGroup();
        ImVec2 p1 = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(p0, ImVec2(p0.x + FW, p1.y), rgb(skin::K_BRASS_LO), 0, 0, 1);
        uiRec("careerpreview");
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); hint("Your officer as Centre's personnel directorate sees him on the first day. It changes as you change the choices above."); ImGui::EndGroup();
    }
    row("Service");
    {
        ImGui::RadioButton(tr("The KGB (First Chief Directorate)"), &newAgency, 0); uiRec("agency:kgb");
        flowNext("East German intelligence (Stasi HVA)", LW);
        ImGui::RadioButton(tr("East German intelligence (Stasi HVA)"), &newAgency, 2); uiRec("agency:hva");
        ImGui::SetCursorPosX(LW);
        uiCheck("An illegal: a false name and a business, no Embassy, no colleagues, no diplomatic passport", &newIllegal); uiRec("illegal");
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW + 200 * S);
        hint(std::string(newAgency == 2 ? "The GDR's foreign intelligence (HVA). The same work under its own terms, native German, and a head start in Bonn and Berlin. The career ends in October 1990. " : "")
             + (newIllegal ? "An illegal lives under his legend and reports to Centre by radio. Surveillance is rare, but if he is caught there is no expulsion: he is arrested, tried, and with luck exchanged later." : ""));
        ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    row("Time");
    {
        int rt = newRealtime ? 1 : 0;
        ImGui::RadioButton(tr("Real time"), &rt, 1); uiRec("Real time");
        flowNext("Turn by turn", LW);
        ImGui::RadioButton(tr("Turn by turn"), &rt, 0); uiRec("Turn by turn");
        newRealtime = rt == 1;
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
        hint(newRealtime ? "One real day is one game week, and the world runs while the game is closed: a posting takes about seven months. Move about the city on the grid; check in a few times a day."
                         : "The classic game: the world waits while you plan, and moves when you press End Day.");
        ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    if (newRealtime) {
        row("Pace");
        static const char* const PACE[] = {"Several times a day", "Once a day", "Unhurried"};
        static const char* const PACE_HINT[] = {
            "One real day is a game week. Decisions wait for you while you are here; when you are away a sensible default is taken.",
            "One real day is a game week, and your deputy keeps the routine (reports, routes, signal sites, rest) whenever you are away. Check in once a day to plan and decide.",
            "One real day is three game days: a posting takes about a year and a half. For a slow game in odd moments."};
        for (int i = 0; i < 3; i++) {
            if (i) flowNext(PACE[i], LW);
            ImGui::RadioButton(tr(PACE[i]), &newRtPace, i);
            uiRec(PACE[i]);
        }
        ImGui::SetCursorPosX(LW);
        ImGui::BeginGroup(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FW);
        hint(PACE_HINT[std::max(0, std::min(2, newRtPace))]);
        ImGui::PopTextWrapPos(); ImGui::EndGroup();
    }
    row("Opposition");
    for (int i = 0; i < 3; i++) {
        if (i) flowNext(DIFF_LABEL[i], LW);
        ImGui::RadioButton(tr(DIFF_LABEL[i]), &newDifficulty, i);
        uiRec(DIFF_LABEL[i]);
    }
    ImGui::SetCursorPosX(LW);
    ImGui::BeginGroup(); hint(DIFF_TEXT[newDifficulty]); ImGui::EndGroup();
    row("World number");
    uiText("##seed", newSeed, ImVec2(120 * S, 0), false, "random");
    {
        std::string digits;
        for (char c : newSeed) if (isdigit((unsigned char)c)) digits += c;
        if (digits.size() > 9) digits.resize(9);
        newSeed = digits;
    }
    ImGui::SameLine();
    hint("The same number gives the same people, places and Rezidents.");
    row("Rules");
    uiCheck("Ironman", &newIronman);
    ImGui::SetCursorPosX(LW);
    ImGui::BeginGroup(); hint("One career, one file: no named saves, no quick load."); ImGui::EndGroup();
    ImGui::Dummy(ImVec2(1, 18 * S));                 // room below the last row, so nothing sits on the edge of the scroll
    ImGui::EndChild();
    // begin
    float bw = 200 * S;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w - bw);
    bool quick = quickGo && newScenario > 0;
    quickGo = false;
    if (uiPrimary(newScenario ? "Begin scenario" : "Begin career", ImVec2(bw, 38 * S)) || quick) {
        uint64_t seed = (uint64_t)strtoull(newSeed.c_str(), nullptr, 10);
        if (seed == 0) seed = (uint64_t)(ImGui::GetTime() * 1000003.0) % 1000000 + (uint64_t)ImGui::GetFrameCount() % 997 + 1;
        Sim::CareerOpts o;
        o.start = newStart; o.background = newBackground; o.difficulty = newDifficulty; o.ironman = newIronman; o.scenario = newScenario;
        o.agency = newAgency; o.illegal = newIllegal; o.nature = newNature; o.kids = newKids;
    o.delegate = depthPreset(newDepth); o.sbWatch = newSbWatch; o.sbBudget = newSbBudget; o.sbEvents = newSbEvents;
        if (newInternal && !newScenario) { o.internal = newInternal; o.agency = 0; o.illegal = false; }
        if (o.agency == 2 && o.start != TH_MOSCOW && o.start != TH_BONN && o.start != TH_BERLIN1 && o.start != TH_BERLIN2 && !o.scenario) o.start = TH_BERLIN1;      // the friends work the Germanies
        if (quick && quickChallenge > 0) {         // today's challenge: the same case, the same seed and the same rules for everybody
            o = Sim::CareerOpts();
            o.challenge = quickChallenge; o.scenario = newScenario; o.difficulty = 1;
            seed = (uint64_t)quickChallenge;
        }
        quickChallenge = 0;
        chalRecorded = false;
        sim.newCareer(seed, newName.empty() ? std::string("Sokolov") : newName, o);
        bool rt = newRealtime && !sim.g.internal && !quick;        // the internal career and the one-evening case are played a day at a time
        sim.g.wantRealtime = rt;
        sim.g.rtPace = rt ? newRtPace : 0;
        if (rt && !sim.training()) sim.startRealtime(nowReal());
        inGame = true;
        page = 0;
        resetSelection();
        forgetTextures("p");
        wantTab = newScenario ? T_PLAN : (newStart == TH_MOSCOW || sim.g.internal) ? T_PLAN : T_CENTRE;
        autosave();
    }
}

void App::launchLoad() {
    if (backLink(S)) { page = 0; return; }
    pageTitle("Load a saved game");
    if (loadList.empty()) {
        std::error_code ec;
        std::vector<std::pair<std::filesystem::file_time_type, std::string>> files;
        for (auto& e : std::filesystem::directory_iterator(std::filesystem::u8path(saveDir), ec))
            if (e.path().extension() == ".rez") files.push_back({e.last_write_time(ec), e.path().filename().u8string()});
        std::sort(files.begin(), files.end(), [](auto& x, auto& y) { return x.first > y.first; });      // newest first
        loadInfo.clear();
        for (auto& f : files) {
            loadList.push_back(f.second);
            std::ifstream in(std::filesystem::u8path(saveDir + "/" + f.second), std::ios::binary);
            std::vector<uint8_t> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            Sim t;
            if (!t.load(buf)) loadInfo.push_back("cannot be read by this version");
            else if (t.g.phase == PH_OVER) loadInfo.push_back(t.g.officer + ": the career is over");
            else loadInfo.push_back(std::string(THEATRES[t.g.theatre].training ? "Senior Lieutenant" : RANK[t.g.rank]) + " " + t.g.officer + ": " + THEATRES[t.g.theatre].city + ": " + fmtDay(t.g.day));
        }
        if (loadList.empty()) loadList.push_back("");
    }
    if (loadList.size() == 1 && loadList[0].empty()) { hint("There are no saved games yet. The game saves itself every night; named copies are made with Save, or F5."); return; }
    ImGui::BeginChild("##files", ImVec2(0, 0), 0, ImGuiWindowFlags_NoBackground);
    float w = ImGui::GetContentRegionAvail().x;
    for (size_t i = 0; i < loadList.size(); i++) {
        std::string name = loadList[i].substr(0, loadList[i].size() - 4);
        if (name == "autosave") name = "Autosave (last night)";
        else if (name == "quicksave") name = "Quick save";
        else if (name.rfind("autosave-month-", 0) == 0) name = "Backup from the end of a month (" + name.substr(15) + ")";
        if (menuRow(("file:" + loadList[i]).c_str(), name.c_str(), i < loadInfo.size() ? loadInfo[i].c_str() : "", w, S, true, skin::IC_SAVE)) {
            if (loadFrom(saveDir + "/" + loadList[i])) page = 0;
            else note = loadList[i] + " could not be read (it may be from an older version of the game).";
        }
    }
    ImGui::EndChild();
}

void App::launchRecords() {
    if (backLink(S)) { page = 0; return; }
    pageTitle("Service records");
    if (!archiveRead) readArchive();
    ImGui::BeginChild("##records", ImVec2(0, 0), 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float w = ImGui::GetContentRegionAvail().x;
    auto got = citationsEarned();
    // endings found
    std::vector<bool> seen(N_ENDING, false);
    for (auto& r : archive) for (int i = 0; i < N_ENDING; i++) if (r.ending == ENDINGS[i].key) seen[i] = true;
    int nEnd = 0, nCit = 0;
    for (bool x : seen) nEnd += x;
    for (bool x : got) nCit += x;
    caption(fstr("CITATIONS: %d OF %d", nCit, N_CITATION).c_str(), S);
    {
        float cw = (w - 8 * S) / 2, ch = 44 * S;
        for (int i = 0; i < N_CITATION; i++) {
            if (i % 2) ImGui::SameLine(0, 8 * S);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(cw, ch));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", CITATIONS[i].text);
            ImVec2 q = p + ImVec2(cw, ch - 4 * S);
            dl->AddRectFilledMultiColor(p, q, rgb(got[i] ? 0x352A1F : 0x221D18), rgb(got[i] ? 0x352A1F : 0x221D18), rgb(got[i] ? 0x271F18 : 0x1A1612), rgb(got[i] ? 0x271F18 : 0x1A1612));
            dl->AddRect(p, q, rgb(got[i] ? skin::K_BRASS : skin::K_BRASS_LO, got[i] ? 0.9f : 0.5f), 0, 0, 1);
            ImVec2 c = p + ImVec2(20 * S, (ch - 4 * S) / 2);
            if (got[i]) { star(dl, c, 10 * S, rgb(0xD8452C), 0, 0, 0); dl->AddCircle(c, 13 * S, rgb(skin::K_BRASS), 24, 1.2f * S); }
            else dl->AddCircle(c, 9 * S, rgb(skin::K_FAINT), 24, 1.2f * S);
            dl->AddText(F.uiBold, F.uiBold->FontSize * 0.92f, p + ImVec2(40 * S, 4 * S), rgb(got[i] ? skin::K_BRASS_HI : skin::K_DIM), CITATIONS[i].title);
            dl->AddText(F.uiSmall, F.uiSmall->FontSize * 0.9f, p + ImVec2(40 * S, 22 * S), rgb(got[i] ? skin::K_TEXT : skin::K_FAINT), CITATIONS[i].text);
        }
    }
    ImGui::Dummy(ImVec2(1, 8 * S));
    caption(fstr("ENDINGS FOUND: %d OF %d", nEnd, N_ENDING).c_str(), S);
    for (int i = 0; i < N_ENDING; i++) {
        ImGui::PushFont(seen[i] ? F.uiMed : F.ui);
        ImVec2 sp = ImGui::GetCursorScreenPos() + ImVec2(8 * S, ImGui::GetTextLineHeight() / 2);
        if (seen[i]) star(dl, sp, 7 * S, rgb(0xD8452C), 0, 0, 0);
        else dl->AddCircle(sp, 4 * S, rgb(skin::K_FAINT), 12, 1);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24 * S);
        ImGui::TextColored(seen[i] ? rgb4(skin::K_TEXT) : rgb4(skin::K_FAINT), "%s", seen[i] ? ENDINGS[i].title : "(not yet found)");
        ImGui::PopFont();
    }
    ImGui::Dummy(ImVec2(1, 8 * S));
    caption(fstr("CAREERS: %d", (int)archive.size()).c_str(), S);
    if (archive.empty()) hint("When a career ends (well or badly) its record is entered here.");
    for (int i = (int)archive.size() - 1; i >= 0; i--) {
        const Record& r = archive[i];
        std::string end;
        for (int k = 0; k < N_ENDING; k++) if (r.ending == ENDINGS[k].key) end = ENDINGS[k].title;
        ImGui::PushFont(F.label);
        ImGui::TextColored(rgb4(skin::K_BRASS_HI), "%s", (r.rank + " " + r.officer + "  \xC2\xB7  " + end).c_str());
        ImGui::PopFont();
        hint(std::string(BACKGROUND_LABEL[std::max(0, std::min(3, r.background))]) + ", from " + startLabel(r.start) + ". " + DIFF_LABEL[std::max(0, std::min(2, r.difficulty))]
             + (r.ironman ? ", ironman" : "") + ", world " + r.seed + ". Ended " + r.ended + ".");
        hint("Postings: " + (r.postings.empty() ? std::string("none completed") : r.postings) + fstr(". Agents recruited: %d. Decorations: %d.", r.recruited, r.awards));
        ImGui::Dummy(ImVec2(1, 6 * S));
    }
    ImGui::EndChild();
}

// ============================================================================ play online
void App::launchOnline() {
    if (backLink(S)) { page = 0; return; }
    if (!on.credsRead) { on.credsRead = true; onlineCreds(false); if (!on.userBuf[0]) on.newMode = true; }
    pageTitle(WORLD_NAME);
    float w = ImGui::GetContentRegionAvail().x, LW = 150 * S, FW = std::min(w - LW - 10 * S, 320 * S);
    auto row = [&](const char* label) {
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(F.label);
        ImGui::TextColored(rgb4(skin::K_BRASS), "%s", tr(label));
        ImGui::PopFont();
        ImGui::SameLine(LW);
    };
    bool busy = on.state > 0 && on.state < 4;
    ImGui::BeginDisabled(busy);
    ImGui::SetCursorPosX(LW);
    int mode = on.newMode ? 1 : 0;
    if (ImGui::RadioButton(tr("I have an officer"), &mode, 0)) on.newMode = false;
    uiRec("online:signin");
    ImGui::SameLine();
    if (ImGui::RadioButton(tr("New officer"), &mode, 1)) on.newMode = true;
    uiRec("online:new");
    row("Name");
    ImGui::SetNextItemWidth(FW);
    ImGui::InputText("##user", on.userBuf, sizeof on.userBuf);
    uiRec("online:user");
    if (!on.newMode) {
        row("Password");
        ImGui::SetNextItemWidth(FW);
        ImGui::InputText("##pass", on.passBuf, sizeof on.passBuf, passPeek ? 0 : ImGuiInputTextFlags_Password);
        uiRec("online:pass");
        ImGui::SameLine();
        ImGui::Checkbox("Show", &passPeek);
        if (on.passBuf[0]) {
            ImGui::SameLine();
            if (uiBtn("Copy##lpass")) ImGui::SetClipboardText(on.passBuf);
        }
        ImGui::SetCursorPosX(LW);
        ImGui::Checkbox(tr("Remember me on this computer"), &on.remember);
        ImGui::Dummy(ImVec2(1, 8 * S));
        ImGui::SetCursorPosX(LW);
        if (uiPrimary("Sign in", ImVec2(160 * S, 34 * S))) onlineConnect(false);
        ImGui::SameLine();
        if (uiBtn(on.forgot ? "Never mind##forgot" : "Forgotten your password?##forgot")) on.forgot = !on.forgot;
        if (on.forgot) {
            row("Your e-mail");
            ImGui::SetNextItemWidth(FW);
            ImGui::InputText("##remail", on.emailBuf, sizeof on.emailBuf);
            uiRec("online:remail");
            ImGui::SetCursorPosX(LW);
            if (uiBtn("Send me a new password", ImVec2(220 * S, 0))) { on.resetting = true; onlineConnect(false); }
            ImGui::SetCursorPosX(LW);
            hint("The address you joined with. If it matches, a new password goes to it; the old one stops working.");
        }
    } else {
        row("E-mail");
        ImGui::SetNextItemWidth(FW);
        ImGui::InputText("##email", on.emailBuf, sizeof on.emailBuf);
        uiRec("online:email");
        ImGui::SetCursorPosX(LW);
        ImGui::Checkbox(tr("Send me news of the world (the mailing list)"), &on.mailing);
        uiRec("online:mailing");
        ImGui::SetCursorPosX(LW);
        hint("Your address is kept on the mailing list and nowhere else, not with your officer, not with your name. Untick the box and it is not kept at all.");
        row("Your side");
        ImGui::RadioButton(tr("KGB rezidentura"), &on.faction, 0); uiRec("KGB rezidentura");
        flowNext("GRU", LW);
        ImGui::RadioButton(tr("GRU"), &on.faction, 1); uiRec("GRU");
        flowNext("Security service", LW);
        ImGui::RadioButton(tr("Security service"), &on.faction, 2); uiRec("Security service");
        flowNext("East German intelligence (Stasi)", LW);
        ImGui::RadioButton(tr("East German intelligence (Stasi)"), &on.faction, 3); uiRec("Stasi");
        if (on.faction != 2) { ImGui::SetCursorPosX(LW); uiCheck("As an illegal: a false name, no Embassy, arrest if caught", &on.illegal); uiRec("online:illegal"); }
        row("Your city");
        static const char* const CITY[] = {"London", "Vienna", "Helsinki", "Rome", "New Delhi", "Washington", "Paris", "Berlin", "Bonn"};    // the order of CITY in ui_online.cpp
        for (int i = 0; i < 9; i++) {
            if (i == 5) ImGui::SetCursorPosX(LW);
            else if (i) ImGui::SameLine(LW + (i % 5) * 110 * S);
            ImGui::RadioButton(tr(CITY[i]), &on.cityIdx, i);
            uiRec(std::string("city:") + CITY[i]);
        }
        ImGui::SetCursorPosX(LW);
        hint(on.faction == 2 ? "The security service of the city you choose: a desk, three surveillance teams, and the Soviet officers of that city to watch."
           : on.faction == 3 ? "The GDR's foreign intelligence (HVA). Native German and a head start in Bonn and Berlin. The career ends with the GDR in October 1990."
                             : "Your first posting. Later postings follow from how your tours go. The first officer of each side heads it, and gives the posts.");
        ImGui::Dummy(ImVec2(1, 8 * S));
        ImGui::SetCursorPosX(LW);
        if (uiPrimary("Join the world", ImVec2(160 * S, 34 * S))) onlineConnect(true);
        ImGui::SameLine();
        hint("The server makes your password and shows it once.");
    }
    ImGui::EndDisabled();
    ImGui::Dummy(ImVec2(1, 6 * S));
    ImGui::SetCursorPosX(LW);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - LW - 20 * S);
    hint(on.status.empty() ? "One world, every city, on one calendar: it opens in January 1955 and runs (one real day to a game week) to the end of the Soviet Union in December 1991. "
                             "Your career is kept on the server and goes on whether you are signed in or not. When the war ends, the side with most to show for it wins, and the world begins again in 1955."
                           : on.status);
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
}

// ============================================================================ a case of your own making
void App::launchCase() {
    if (backLink(S)) { page = 0; return; }
    pageTitle("Make a case");
    float w = ImGui::GetContentRegionAvail().x, LW = 150 * S, FW = std::min(w - LW - 10 * S, 420 * S);
    hint("A short case like 'One evening': one city, one operation, a few weeks and a score out of 100. "
         "The code holds the city, the operation, the odds and the seed, so a friend who types it in plays exactly the same case.");
    ImGui::Dummy(ImVec2(1, 6 * S));
    auto row = [&](const char* label) {
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(F.label);
        ImGui::TextColored(rgb4(skin::K_BRASS), "%s", tr(label));
        ImGui::PopFont();
        ImGui::SameLine(LW);
    };
    std::vector<Opt> cities;
    for (int t = 1; t < N_THEATRE; t++) if (!THEATRES[t].training) cities.push_back({fstr("%s, %d", THEATRES[t].city, THEATRES[t].sy), t});
    if (caseTh <= 0 || caseTh >= N_THEATRE || THEATRES[caseTh].training) caseTh = cities.empty() ? 1 : cities[0].value;
    row("City");
    uiCombo("##casecity", caseTh, cities, FW);
    uiRec("case:city");
    row("Operation");
    {
        std::vector<Opt> ops;
        for (int i = 0; i < 4; i++) ops.push_back({Sim::CASE_OP_NAME[i], i});
        uiCombo("##caseop", caseOpIdx, ops, FW);
        uiRec("case:op");
    }
    row("Odds");
    {
        std::vector<Opt> d = {{"Forgiving", 0}, {"Fair", 1}, {"Hard", 2}};
        uiCombo("##casediff", caseDiff, d, FW);
    }
    row("Seed");
    uiText("##caseseed", caseSeedText, ImVec2(160 * S, 0), false, "any number");
    ImGui::SameLine();
    if (uiBtn("Roll")) caseSeedText = std::to_string(1 + (int)((uint64_t)(ImGui::GetTime() * 7919.0) % 0xFFFFE));
    uint32_t seed = (uint32_t)strtoul(caseSeedText.c_str(), nullptr, 10) & 0xFFFFF;
    if (seed == 0) seed = 1 + (uint32_t)(caseTh * 131 + caseOpIdx * 17 + caseDiff) % 0xFFFFE;
    std::string code = Sim::caseCode(caseTh, caseOpIdx, caseDiff, seed);
    row("Code");
    ImGui::PushFont(F.uiBig ? F.uiBig : F.uiBold);
    ImGui::TextColored(rgb4(skin::K_BRASS_HI), "%s", code.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    if (uiBtn("Copy##code")) { ImGui::SetClipboardText(code.c_str()); caseErr = "Copied: " + code; }
    uiRec("case:copy");
    ImGui::Dummy(ImVec2(1, 8 * S));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + LW);
    if (uiPrimary("Play this case", ImVec2(200 * S, 36 * S))) {
        Sim::CareerOpts o;
        o.caseTheatre = caseTh; o.caseOp = Sim::caseOpKind(caseOpIdx); o.difficulty = caseDiff;
        startCase(o, seed);
        return;
    }
    uiRec("case:play");
    ImGui::Dummy(ImVec2(1, 14 * S));
    skin::divider(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), w, S);
    ImGui::Dummy(ImVec2(1, 10 * S));
    row("A friend's code");
    uiText("##casepaste", casePaste, ImVec2(160 * S, 0), false, "XXXX-XXX");
    uiRec("case:paste");
    ImGui::SameLine();
    if (uiBtn("Paste")) { const char* c = ImGui::GetClipboardText(); if (c) casePaste = c; }
    ImGui::SameLine();
    if (uiBtn("Open the case")) {
        int th, op, df; uint32_t sd;
        if (Sim::parseCaseCode(casePaste, th, op, df, sd)) { caseTh = th; caseOpIdx = op; caseDiff = df; caseSeedText = std::to_string(sd); caseErr = "Opened: " + Sim::caseCode(th, op, df, sd) + ". Press Play this case."; }
        else caseErr = "That code does not read. A code is seven letters and digits, like 4KQ2-M7B.";
    }
    uiRec("case:open");
    if (!caseErr.empty()) { ImGui::Dummy(ImVec2(1, 4 * S)); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + LW); hint(caseErr); }
}
