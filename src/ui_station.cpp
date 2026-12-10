// ui_station.cpp - Station management: the second page of the Station screen. The month's development grant and how it
// is split, the technical projects, what your deputy decides for you, and the rules of the sandbox.
// Everything here can be left to the deputy; a player who wants the detail can take any of it back.
#include "ui.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <cfloat>
#include <cmath>

using namespace gfx;

namespace {
const ImGuiTableFlags TBLS = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersInnerH
                             | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
void cellS(const std::string& s) { ImGui::TableNextColumn(); ImGui::TextUnformatted(s.c_str()); }
void barS(float f, float w, float h, ImU32 col) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float y = p.y + (ImGui::GetFrameHeight() - h) / 2;
    dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + w, y + h), rgb(0x8E8062, 0.25f), 2);
    dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + w * std::max(0.f, std::min(1.f, f)), y + h), col, 2);
    ImGui::Dummy(ImVec2(w, ImGui::GetFrameHeight()));
}
const int DL_STANDARD = DL_ROUTINE | DL_STORES | DL_ROUTES | DL_BUDGET | DL_PROJECTS | DL_SITES;
}  // namespace

const char* App::depthName(int mask) {
    if (mask == DL_ALL) return "Light: your deputy runs the station";
    if (mask == DL_STANDARD) return "Standard: you run the agents, he runs the rest";
    if (mask == 0) return "Full control: you run everything";
    return "Your own mix";
}
int App::depthPreset(int i) { return i == 0 ? DL_ALL : i == 1 ? DL_STANDARD : 0; }

void App::setDelegate(int mask) {
    GameState& g = sim.g;
    bool was = g.deputy;
    g.delegate = mask & DL_ALL;
    g.deputy = (g.delegate & (DL_ROUTINE | DL_STORES | DL_AGENDA | DL_ROUTES | DL_SITES)) != 0;
    if (g.deputy && !was) { g.deputyDay = -1; sim.deputyPlan(); }
}

void App::stationMgmt() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.46f);
    auto cur = [&](int v) { return fstr("%d %s", v, sim.T().currency); };
    auto tip = [&](const char* t) { if (ImGui::IsItemHovered() && cfg.tooltips) { ImGui::SetNextWindowSize(ImVec2(420 * S, 0)); ImGui::BeginTooltip(); ImGui::TextWrapped("%s", t); ImGui::EndTooltip(); } };

    // ---- the grant, and how it is split
    if (docPanel("grant", ImVec2(leftW, avail.y), C_CARD, 14, "The development grant", "money from Centre beyond the operational advance")) {
        ImGui::PushFont(F.ui);
        ImGui::TextWrapped("%s", fstr("Last grant: %s.   Next month, as things stand: %s (more when Centre thinks well of you).",
                                        g.devGrant > 0 ? cur(g.devGrant).c_str() : "none yet", cur(sim.devGrantNext()).c_str()).c_str());
        ImGui::Dummy(ImVec2(1, 4 * S));
        bool autoB = g.delegate & DL_BUDGET;
        if (uiCheck("Your deputy splits the grant each month", &autoB)) setDelegate(autoB ? (g.delegate | DL_BUDGET) : (g.delegate & ~DL_BUDGET));
        uiRec("mgmt:autobudget");
        tip(DELEGATE_HINT[4]);
        ImGui::Dummy(ImVec2(1, 6 * S));
        std::array<int, AL_N> show = autoB ? sim.autoAlloc() : g.alloc;
        if (ImGui::BeginTable("alloc", 4, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("line", 0, 2.2f);
            ImGui::TableSetupColumn("share", 0, 2.6f);
            ImGui::TableSetupColumn("built up", 0, 1.6f);
            ImGui::TableSetupColumn("pct", 0, 0.7f);
            for (int i = 0; i < AL_N; i++) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(ALLOC_LABEL[i]);
                tip(ALLOC_HINT[i]);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                ImGui::BeginDisabled(autoB);
                int v = show[(size_t)i];
                if (ImGui::SliderInt(fstr("##al%d", i).c_str(), &v, 0, 100, "%d%%") && !autoB) {
                    // the other lines give way, the reserve first, so that the split always comes to 100
                    int delta = v - g.alloc[(size_t)i];
                    g.alloc[(size_t)i] = v;
                    static const int ORDER[] = {AL_RESERVE, AL_TRAIN, AL_REP, AL_CS, AL_TECH};
                    for (int k : ORDER) {
                        if (k == i || delta == 0) continue;
                        int take = delta > 0 ? std::min(delta, g.alloc[(size_t)k]) : std::max(delta, g.alloc[(size_t)k] - 100);
                        g.alloc[(size_t)k] -= take;
                        delta -= take;
                    }
                    if (delta != 0) g.alloc[(size_t)i] -= delta;
                }
                uiRec(fstr("mgmt:alloc:%d", i));
                ImGui::EndDisabled();
                ImGui::TableNextColumn();
                float eff = i == AL_TECH ? (g.projNow >= 0 ? std::min(1.f, g.projBank / std::max(1, sim.P(Sim::project(g.projNow).cost))) : 0.f)
                          : i == AL_RESERVE ? 0.f : sim.lineEffect(i);
                if (i == AL_RESERVE) { ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("to the safe"); }
                else barS(eff, ImGui::GetContentRegionAvail().x, 8 * S, rgb(i == AL_TECH ? 0x3E6B8A : 0x6E8B3D));
                if (i == AL_TECH) tip("How much of the project in hand is paid for.");
                else if (i != AL_RESERVE) tip("How far the line has been built up by its recent money. It wears down by a quarter each month it is starved.");
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (i != AL_RESERVE) ImGui::TextDisabled("%s", fstr("%d%%", (int)std::lround(eff * 100)).c_str());
            }
            ImGui::EndTable();
        }
        ImGui::Dummy(ImVec2(1, 8 * S));
        ImGui::PushFont(F.uiBold); ImGui::TextUnformatted("What the station has now"); ImGui::PopFont();
        if (ImGui::BeginTable("bonus", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("what", 0, 3);
            ImGui::TableSetupColumn("much", 0, 1);
            for (int k = 0; k < BN_N; k++) {
                float b = sim.bonus(k);
                ImGui::TableNextRow();
                cellS(BONUS_LABEL[k]);
                ImGui::TableNextColumn();
                if (b <= 0.05f) ImGui::TextDisabled("-");
                else ImGui::TextUnformatted(k == BN_LAB ? fstr("+%d", (int)b).c_str() : fstr("+%.0f%s", b, BONUS_UNIT[k]).c_str());
            }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        if (!g.devLog.empty()) {
            ImGui::Dummy(ImVec2(1, 8 * S));
            uiTyped("LAST MONTH\n" + g.devLog, rgb(C_INK), F.small, [](const std::string& l, ImU32&, ImFont*& f) { if (l == "LAST MONTH" || l.rfind("FINISHED", 0) == 0) f = F.bold; }, 331);
        }
    }
    docEnd();
    ImGui::SameLine(0, 16 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    float projH = std::floor(avail.y * 0.52f);
    // ---- the technical projects
    if (docPanel("projects", ImVec2(rw, projH), C_CARD, 12, "Technical projects", "paid for by the technical line, one at a time")) {
        ImGui::PushFont(F.ui);
        bool autoP = g.delegate & DL_PROJECTS;
        if (uiCheck("Your deputy chooses the next project", &autoP)) setDelegate(autoP ? (g.delegate | DL_PROJECTS) : (g.delegate & ~DL_PROJECTS));
        uiRec("mgmt:autoproj");
        tip(DELEGATE_HINT[5]);
        if (g.projNow >= 0) {
            const Sim::Project& p = Sim::project(g.projNow);
            ImGui::SameLine(0, 18 * S);
            ImGui::TextDisabled("%s", fstr("In hand: %s, %d%% paid", p.name, (int)std::min(99.f, g.projBank * 100 / std::max(1, sim.P(p.cost)))).c_str());
        } else if (g.projBank > 0) { ImGui::SameLine(0, 18 * S); ImGui::TextDisabled("%s", ("Nothing in hand: " + cur((int)g.projBank) + " waiting").c_str()); }
        if (ImGui::BeginTable("projT", 5, TBLS, ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Project", 0, 3.4f);
            ImGui::TableSetupColumn("From", 0, 0.7f);
            ImGui::TableSetupColumn("Cost", 0, 1.1f);
            ImGui::TableSetupColumn("What it gives", 0, 3.2f);
            ImGui::TableSetupColumn("", 0, 1.5f);
            uiHeaders();
            int year = dateOf(g.day).y;
            for (int i = 0; i < Sim::projectCount(); i++) {
                const Sim::Project& p = Sim::project(i);
                bool done = sim.projectIsDone(i), open = sim.projectOpen(i), now = g.projNow == i;
                int queued = 0;
                for (size_t q = 0; q < g.projQueue.size(); q++) if (g.projQueue[q] == i) queued = (int)q + 1;
                ImGui::TableNextRow();
                ImGui::PushID(i);
                ImGui::PushStyleColor(ImGuiCol_Text, done || open ? rgb4(C_INK) : rgb4(C_INK_FADED));
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(p.name);
                tip(p.text);
                cellS(fstr("%d", p.year));
                cellS(cur(sim.P(p.cost)));
                std::string fx = fstr("+%g%s %s", p.a1, BONUS_UNIT[p.b1], BONUS_LABEL[p.b1]);
                if (p.b2 >= 0) fx += fstr("; +%g%s %s", p.a2, BONUS_UNIT[p.b2], BONUS_LABEL[p.b2]);
                cellS(fx);
                ImGui::PopStyleColor();
                ImGui::TableNextColumn();
                if (done) ImGui::TextColored(rgb4(0x4F7A2E), "finished");
                else if (now) ImGui::TextColored(rgb4(0x3E6B8A), "in hand");
                else if (!open) ImGui::TextDisabled("%s", fstr("not before %d", p.year).c_str());
                else if (queued) { if (uiBtn(fstr("No. %d: remove", queued).c_str())) note = sim.startProject(i); }
                else if (uiBtn(g.projNow < 0 ? "Put in hand" : "Add to list")) note = sim.startProject(i);
                uiRec(fstr("mgmt:proj:%d", i));
                (void)year;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopFont();
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 8 * S));
    // ---- the deputy, and the rules
    if (docPanel("deputyDoc", ImVec2(rw, 0), C_CARD, 12, "What your deputy decides", depthName(g.delegate))) {
        ImGui::PushFont(F.ui);
        ImGui::TextWrapped("Tick what he may do without asking. What you leave him is done each morning before you see the day; anything you set yourself he never changes.");
        for (int i = 0; i < 3; i++) {
            int m = depthPreset(i);
            bool on = g.delegate == m;
            if (i) ImGui::SameLine();
            if (on ? uiPrimary(fstr("%s##preset%d", i == 0 ? "Light" : i == 1 ? "Standard" : "Full control", i).c_str()) : uiBtn(fstr("%s##preset%d", i == 0 ? "Light" : i == 1 ? "Standard" : "Full control", i).c_str()))
                setDelegate(m);
            uiRec(fstr("mgmt:preset:%d", i));
            tip(depthName(m));
        }
        ImGui::Dummy(ImVec2(1, 4 * S));
        if (ImGui::BeginTable("dlg", 2, ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 7; i++) {
                if (i == 4 || i == 5) continue;            // the budget and the projects have their own switches above
                ImGui::TableNextColumn();
                bool v = (g.delegate & (1 << i)) != 0;
                if (uiCheck(DELEGATE_LABEL[i], &v)) setDelegate(v ? (g.delegate | (1 << i)) : (g.delegate & ~(1 << i)));
                uiRec(fstr("mgmt:dl:%d", i));
                tip(DELEGATE_HINT[i]);
            }
            ImGui::EndTable();
        }
        ImGui::Dummy(ImVec2(1, 6 * S));
        ImGui::PushFont(F.uiBold); ImGui::TextUnformatted("Sandbox rules"); ImGui::PopFont();
        if (g.ironman) ImGui::TextDisabled("Fixed for an ironman career.");
        ImGui::BeginDisabled(g.ironman);
        float sw = std::min(260 * S, rw * 0.4f);
        ImGui::SetNextItemWidth(sw);
        ImGui::SliderInt("The watchers (how often they are out)##sbw", &g.sbWatch, 25, 200, "%d%%");
        tip("How often the host country's surveillance puts a team on you, as a share of the usual. Under 100 is gentler; over 100, a capital where they never sleep.");
        ImGui::SetNextItemWidth(sw);
        ImGui::SliderInt("Centre's purse (the development grant)##sbb", &g.sbBudget, 25, 300, "%d%%");
        tip("The size of each month's development grant, as a share of the usual.");
        ImGui::SetNextItemWidth(sw);
        ImGui::SliderInt("Events (the unexpected)##sbe", &g.sbEvents, 0, 300, "%d%%");
        tip("How often the events deck deals something: delegations, audits, illnesses, journalists. 0 turns them off.");
        ImGui::EndDisabled();
        ImGui::PopFont();
    }
    docEnd();
    ImGui::EndGroup();
}
