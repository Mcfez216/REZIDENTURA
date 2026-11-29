// ui_realtime.cpp - the wall clock drives the world. Each frame the game minute is read from the clock; when it
// passes midnight the day is ended as End Day would end it. After time away, the days that passed are played out
// at once: your deputy has run the routine, a decision nobody was there to take is taken as a sensible officer
// would take it, and what happened is listed for you.
#include "ui.h"
#include <ctime>

int64_t App::nowReal() const { return (int64_t)std::time(nullptr) + clockOffset; }

bool App::blockLocked(int day, int block) const {
    if (!sim.g.realtime) return false;
    static const int START[3] = {8 * 60, 12 * 60, 18 * 60};
    return nowGameMin() >= (int64_t)day * 1440 + START[std::max(0, std::min(2, block))];
}

void App::realtimeTick() {
    if (!inGame || sim.g.phase != PH_PLAY || sim.training()) return;
    // a real-time career begun with the course goes on the clock in London; each new posting (the years at Centre
    // between them pass in a moment) starts the clock again at eight in the morning of the first day
    if (sim.g.wantRealtime && !sim.g.realtime) sim.startRealtime(nowReal());
    if (!sim.g.realtime) return;
    if (nowGameMin() < (int64_t)sim.g.day * 1440 - 60) { sim.startRealtime(nowReal()); autosave(); }
    int64_t nm = nowGameMin();
    sim.updatePosition(nm);
    int target = (int)(nm / 1440);
    if (sim.g.day >= target) return;
    int day0 = sim.g.day, autos = 0, steps = 0;
    size_t cables0 = sim.g.cables.size();
    while (sim.g.phase == PH_PLAY && sim.g.day < target && steps < 40) {
        bool away = target > sim.g.day + 1;            // more than a day behind: you were not here
        if (!sim.g.decisions.empty()) {
            if (!away) break;                          // you are here: it waits for you (the clock runs on)
            Decision d = sim.g.decisions[0];
            sim.decide(d.id, sim.defaultOption(d));    // nobody was there: the sensible thing was done
            autos++;
            continue;
        }
        sim.askInStreet = cfg.streetChoices && !away;
        sim.askScenes = cfg.scenes && !away;
        sim.attention = false;
        sim.endDay();
        steps++;
    }
    if (sim.g.phase == PH_PLAY || sim.g.phase == PH_INTERLUDE) autosave();
    if (sim.g.day == day0) return;
    reportDay = sim.g.day - 1;
    selRow = 0;
    if (sim.g.phase != PH_PLAY) return;
    pushToasts(day0, cables0);
    int n = sim.g.day - day0;
    if (n > 1) {
        awayNote = fstr("While you were away, %d days passed in %s (%s to %s).", n, sim.T().city, fmtShort(day0).c_str(), fmtShort(sim.g.day - 1).c_str());
        if (sim.g.deputy) awayNote += " Your deputy kept the routine.";
        if (autos) awayNote += fstr(" %d decision%s nobody was there to take %s taken as a sensible officer would have taken %s.", autos, autos == 1 ? "" : "s", autos == 1 ? "was" : "were", autos == 1 ? "it" : "them");
        awayNote += " The daily reports and Centre's cables are waiting.";
        note = awayNote;
    }
    if (cfg.jumpAfterDay) wantTab = sim.unread() > 0 ? T_CENTRE : T_REPORT;
}

#include "imgui.h"
using namespace gfx;

/** Beside the map: where you stand, how you travel, the square you chose, and what you can do here. */
void App::whereYouAre() {
    GameState& g = sim.g;
    int64_t nm = nowGameMin();
    const Theatre& t = sim.T();
    auto line = [&](const std::string& s, ImU32 c) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(c)); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(s.c_str()); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); };
    ImGui::PushFont(F.uiBold);
    int here = sim.cellDistrict(g.posX, g.posY);
    if (g.goX >= 0) {
        int arr = (int)(g.goEnd % 1440);
        line(fstr("On your way to %s - arriving %02d:%02d", t.district[sim.cellDistrict(g.goX, g.goY)], arr / 60, arr % 60), rgb(C_PENCIL_RED));
    } else line(std::string(t.district[here]) + (sim.cellDistrict(g.posX, g.posY) == here && sim.T().dist[here] == 0 ? " - near the Embassy" : ""), rgb(C_INK));
    ImGui::PopFont();
    bool busy = nm < g.busyUntilMin;
    if (busy) { int u = (int)(g.busyUntilMin % 1440); line(fstr("Busy until %02d:%02d: ", u / 60, u % 60) + g.busyWhat + ".", rgb(C_INK_FADED)); }
    ImGui::Dummy(ImVec2(1, 4 * S));
    // how you travel
    ImGui::PushFont(F.uiSmall);
    static const char* const MODE[] = {"On foot", "Embassy car", "Taxi"};
    for (int i = 0; i < 3; i++) { if (i) ImGui::SameLine(); ImGui::RadioButton(MODE[i], &mapMode, i); uiRec(std::string("mode:") + MODE[i]); }
    line(mapMode == 0 ? "Slow, tiring over distance, and the easiest way to see who is behind you." : mapMode == 1 ? "Quick and free - and its diplomatic plates are known to every team in the city."
                                                                                                   : "Quick, costs money, and changing vehicles breaks a team's contact. Some drivers talk.", rgb(C_INK_FADED));
    ImGui::PopFont();
    // the chosen square
    if (selCellX >= 0) {
        int fx = g.goX >= 0 ? g.goX : g.posX, fy = g.goX >= 0 ? g.goY : g.posY;
        int mins = sim.travelMinutes(fx, fy, selCellX, selCellY, mapMode);
        ImGui::Dummy(ImVec2(1, 4 * S));
        line(fstr("Chosen: a square in %s - %d min game time, %d min real.", t.district[sim.cellDistrict(selCellX, selCellY)], mins, std::max(1, mins * 60 / Sim::RT_SPEED / 60)), rgb(C_INK));
        ImGui::BeginDisabled(g.goX >= 0 || busy || (selCellX == g.posX && selCellY == g.posY));
        if (uiBtn("Go there")) { std::string e = sim.moveTo(selCellX, selCellY, mapMode, nm); if (!e.empty()) note = e; }
        ImGui::EndDisabled();
    } else line("Click a square on the plan to choose it; double-click to set off.", rgb(C_INK_FADED));
    // what you can do here
    ImGui::Dummy(ImVec2(1, 6 * S));
    ImGui::PushFont(F.uiBold); line("HERE", rgb(C_INK)); ImGui::PopFont();
    bool can = g.goX < 0 && !busy && g.phase == PH_PLAY && g.decisions.empty();
    ImGui::BeginDisabled(!can);
    if (uiBtn("Look about you  (10 min)")) { lastHere = sim.actHere(0, 0, nm); }
    if (uiBtn("Sit in a cafe and watch  (1 h)")) { lastHere = sim.actHere(3, 0, nm); }
    if (uiBtn("Search here for a new site  (1 h)")) { lastHere = sim.actHere(1, lookType, nm); }
    ImGui::SameLine();
    {
        std::vector<Opt> o;
        for (int i = 0; i < N_SITETYPE; i++) o.push_back({SITETYPE_LABEL[i], i});
        uiCombo("##looktype", lookType, o, 150 * S);
    }
    for (auto& s : g.sites) {
        if (s.retired) continue;
        int sx, sy;
        sim.cellOf(sim.sitePt(s), sx, sy);
        if (sx != g.posX || sy != g.posY || g.goX >= 0) continue;
        ImGui::PushID(s.id);
        if (uiBtn(("Case " + sim.shortSite(&s) + "  (40 min)").c_str())) lastHere = sim.actHere(2, s.id, nm);
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (!lastHere.empty()) {
        ImGui::Dummy(ImVec2(1, 4 * S));
        ImGui::PushFont(F.small);
        line(lastHere, rgb(lastHere.find("***") != std::string::npos ? C_RED : C_INK));
        ImGui::PopFont();
    }
    ImGui::Dummy(ImVec2(1, 6 * S));
    ImVec2 r0 = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(r0, r0 + ImVec2(ImGui::GetContentRegionAvail().x, 0), rgb(C_RULE), 1);
    ImGui::Dummy(ImVec2(1, 6 * S));
}
