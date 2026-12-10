// ui_internal.cpp - the screens of the internal career (the Second Chief Directorate in Moscow): the operations room
// (the watch teams and what is in hand), the foreigners, the cases (the leads, the list of names, the checks, the
// arrest), the informers, and the service record. The simulation is in sim_internal.cpp.
#include "ui.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace gfx;

namespace {
const ImGuiTableFlags TBL = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersInnerH
                            | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
const char* const NATION_SHORT[] = {"US", "UK", "FRG"};
void bar(float f, float w, ImU32 col) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 7, y = p.y + (ImGui::GetTextLineHeight() - h) / 2;
    dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + w, y + h), rgb(0x8E8062, 0.25f), 2);
    dl->AddRectFilled(ImVec2(p.x, y), ImVec2(p.x + w * std::max(0.f, std::min(1.f, f)), y + h), col, 2);
    ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeight()));
}
ImU32 suspCol(float v) { return rgb(v >= 70 ? 0xC0503A : v >= 40 ? 0xD09A3A : 0x7F9A6A); }
std::string lines(const std::vector<std::string>& v, int max) {
    std::string s;
    int n = 0;
    for (int i = (int)v.size() - 1; i >= 0 && n < max; i--, n++) s += v[(size_t)i] + "\n";
    return s.empty() ? std::string("(nothing yet)") : s;
}
}  // namespace

bool App::internalTab(int t) {
    return t == T_PLAN || t == T_NOTES || t == T_PEOPLE || t == T_SITES || t == T_BOARD || t == T_CENTRE || t == T_REPORT || t == T_CAREER || t == T_MANUAL;
}
const char* App::internalTabLabel(int t) {
    switch (t) {
        case T_PLAN: return "Operations room";
        case T_NOTES: return "Checklist";
        case T_PEOPLE: return "Foreigners";
        case T_SITES: return "Informers";
        case T_BOARD: return "Cases";
        case T_CENTRE: return "Cables";
        case T_REPORT: return "Day report";
        case T_CAREER: return "Service record";
        case T_MANUAL: return "Handbook";
        default: return "";
    }
}
const char* App::internalGroup(int t) {
    switch (t) {
        case T_PLAN: return "Today";
        case T_PEOPLE: return "The hunt";
        case T_CENTRE: return "Communications";
        case T_CAREER: return "Personal";
        default: return nullptr;
    }
}

bool App::drawInternalTab(int t) {
    switch (t) {
        case T_PLAN: tabIOps(); return true;
        case T_PEOPLE: tabIForeigners(); return true;
        case T_BOARD: tabICases(); return true;
        case T_SITES: tabIInformers(); return true;
        case T_CAREER: tabIRecord(); return true;
        default: return false;
    }
}

std::string App::iTeamText(const ITeam& t) {
    switch (t.kind) {
        case 1: { IForeigner* f = sim.iFx(t.target); return f ? f->name + (t.close ? " (close)" : " (at a distance)") : std::string("-"); }
        case 2: { ISuspect* s = sim.iSus(t.target); return (s ? "on " + s->name : std::string("on a suspect")) + " until " + fmtShort(t.until); }
        case 3: { ICase* c = sim.iCase(t.target); return c ? "lying up on the drop in " + std::string(QA_VALUE[QA_DISTRICT][std::max(0, c->drop)]) + " (" + c->code + ")" : std::string("-"); }
        case 4: return "lent to the Fifth Directorate until " + fmtShort(t.until);
        default: return "standing by";
    }
}

// ============================================================================ the operations room
void App::tabIOps() {
    GameState& g = sim.g;
    IState& in = g.in;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.58f);
    if (docPanel("iteams", ImVec2(leftW, avail.y), C_CARD, 14, "The watch teams", "the Seventh Directorate's brigades at your disposal")) {
        ImGui::PushFont(F.ui);
        ImGui::TextWrapped("%s", "Each team follows one foreigner, lies up on a drop site you have found, or stands by. At a distance it is rarely noticed but often loses a careful man; close, it keeps him, and he may see it. A man who sees your team stops working for a while, and so does his agent.");
        ImGui::Dummy(ImVec2(1, 6 * S));
        bool autoT = g.delegate & DL_ROUTINE;
        if (uiCheck("Your deputy deploys the teams each morning", &autoT)) setDelegate(autoT ? (g.delegate | DL_ROUTINE) : (g.delegate & ~DL_ROUTINE));
        uiRec("iops:auto");
        ImGui::Dummy(ImVec2(1, 6 * S));
        std::vector<Opt> opts;
        opts.push_back({"Standing by", 0});
        for (auto& f : in.fx) if (!f.gone && f.arrived <= g.day) opts.push_back({f.name + "  (" + NATION_SHORT[f.nation] + fstr(", %d)", (int)f.susp), 1000000 + f.id});
        for (auto& c : in.cases) if (c.state == 0 && c.drop >= 0) opts.push_back({"The drop in " + std::string(QA_VALUE[QA_DISTRICT][c.drop]) + " (" + c.code + ")", 2000000 + c.id});
        if (ImGui::BeginTable("teams", 4, TBL, ImVec2(0, std::min(avail.y * 0.55f, (in.teams.size() + 1.5f) * (ImGui::GetFrameHeight() + 8 * S))))) {
            ImGui::TableSetupColumn("Team", 0, 0.6f);
            ImGui::TableSetupColumn("Now", 0, 2.6f);
            ImGui::TableSetupColumn("Put it on", 0, 2.6f);
            ImGui::TableSetupColumn("Close", 0, 0.7f);
            uiHeaders();
            for (int i = 0; i < (int)in.teams.size(); i++) {
                ITeam& t = in.teams[(size_t)i];
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", i + 1);
                ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(iTeamText(t).c_str());
                ImGui::TableNextColumn();
                bool fixed = t.kind == 2 || t.kind == 4;
                ImGui::BeginDisabled(fixed);
                int v = t.kind == 1 ? 1000000 + t.target : t.kind == 3 ? 2000000 + t.target : 0;
                if (!fixed && uiCombo("##assign", v, opts, -1)) {
                    note = v >= 2000000 ? sim.iAssign(i, 3, v - 2000000, false) : v >= 1000000 ? sim.iAssign(i, 1, v - 1000000, t.close) : sim.iAssign(i, 0, -1, false);
                    if (g.delegate & DL_ROUTINE) setDelegate(g.delegate & ~DL_ROUTINE);
                }
                uiRec(fstr("iteam:%d", i));
                ImGui::EndDisabled();
                ImGui::TableNextColumn();
                if (t.kind == 1) { bool c = t.close; if (ImGui::Checkbox("##close", &c)) { t.close = c; if (g.delegate & DL_ROUTINE) setDelegate(g.delegate & ~DL_ROUTINE); } uiRec(fstr("iclose:%d", i)); }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Dummy(ImVec2(1, 8 * S));
        uiSection("Evenings out");
        bool any = false;
        for (auto& f : in.fx) {
            int nx = sim.iNextOut(f);
            if (f.gone || nx < 0) continue;
            any = true;
            ImGui::BulletText("%s", (f.name + ": about every " + std::to_string(f.pattern) + " days; next due " + (nx == g.day ? std::string("TODAY") : fmtShort(nx)) + ".").c_str());
        }
        if (!any) ImGui::TextDisabled("%s", "Nobody's rhythm is known yet. An informer in a household may notice when a man goes out.");
        ImGui::PopFont();
    }
    docEnd();
    ImGui::SameLine(0, 12 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    if (docPanel("ibrief", ImVec2(rw, avail.y * 0.42f), C_PAPER, 18, "The morning", sim.iPost().c_str())) {
        uiTyped(g.brief, rgb(C_INK), F.body, nullptr, 77);
    }
    docEnd();
    if (docPanel("ihand", ImVec2(rw, ImGui::GetContentRegionAvail().y), C_CARD, 14, "In hand", fstr("%d of %d officers busy", sim.iStaffBusy(), sim.iStaff()).c_str())) {
        ImGui::PushFont(F.ui);
        bool any = false;
        for (auto& s : in.sus) if (s.state == 0 && s.busy >= 0) {
            any = true;
            ImGui::BulletText("%s", (s.name + ": " + QK_LABEL[s.busy] + ", until " + fmtShort(s.busyUntil)).c_str());
        }
        if (!any) ImGui::TextDisabled("%s", "No inquiry is in hand. The Cases screen is where they begin.");
        ImGui::Dummy(ImVec2(1, 6 * S));
        ImGui::TextDisabled("%s", fstr("Department funds: %d roubles. Open cases: %d.", g.funds, (int)std::count_if(in.cases.begin(), in.cases.end(), [](const ICase& c) { return c.state == 0; })).c_str());
        ImGui::PopFont();
    }
    docEnd();
    ImGui::EndGroup();
}

// ============================================================================ the foreigners
void App::tabIForeigners() {
    GameState& g = sim.g;
    IState& in = g.in;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.46f);
    if (iFxSel < 0 || !sim.iFx(iFxSel)) for (auto& f : in.fx) if (!f.gone) { iFxSel = f.id; break; }
    if (docPanel("ifxlist", ImVec2(leftW, avail.y), C_CARD, 12, "Foreigners in Moscow", "the diplomats of the three embassies")) {
        if (ImGui::BeginTable("fx", 4, TBL)) {
            ImGui::TableSetupColumn("Name", 0, 2.2f);
            ImGui::TableSetupColumn("", 0, 0.5f);
            ImGui::TableSetupColumn("Post", 0, 2.6f);
            ImGui::TableSetupColumn("Suspicion", 0, 1.3f);
            uiHeaders();
            for (int pass = 0; pass < 2; pass++) for (auto& f : in.fx) {
                if ((pass == 0) != (f.gone == 0)) continue;
                if (f.gone && g.day - std::max(f.leaves, f.arrived) > 400 && f.id != iFxSel) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(f.id);
                std::string lab = f.name + (f.arrived > g.day ? " (arriving)" : f.gone == 2 ? " (expelled)" : f.gone ? " (gone home)" : "");
                if (f.gone) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                if (ImGui::Selectable(lab.c_str(), iFxSel == f.id, ImGuiSelectableFlags_SpanAllColumns)) iFxSel = f.id;
                if (f.gone) ImGui::PopStyleColor();
                uiRec(fstr("ifx:%d", f.id));
                ImGui::PopID();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(NATION_SHORT[f.nation]);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(f.post.c_str());
                ImGui::TableNextColumn(); bar(f.susp / 100, 80 * S, suspCol(f.susp));
            }
            ImGui::EndTable();
        }
    }
    docEnd();
    ImGui::SameLine(0, 12 * S);
    IForeigner* f = sim.iFx(iFxSel);
    if (docPanel("ifx", ImVec2(ImGui::GetContentRegionAvail().x, avail.y), C_PAPER, 18, f ? f->name.c_str() : "Nobody selected")) {
        if (f) {
            static const char* const EMB[] = {"the American Embassy", "the British Embassy", "the West German Embassy"};
            std::string head = f->post + ", " + EMB[f->nation] + ".\nIn Moscow since " + fmtShort(f->arrived) + (f->gone ? "" : "; his tour ends about " + fmtShort(f->leaves)) + ".\n";
            head += fstr("The department's view: %d of 100 that he is an intelligence officer.\n", (int)f->susp);
            int nx = sim.iNextOut(*f);
            if (nx >= 0) head += "His evenings out: about every " + std::to_string(f->pattern) + " days. The next is due " + fmtShort(nx) + ".\n";
            for (auto& x : in.inf) if (!x.gone && x.target == f->id) head += "Informer in the household: " + x.name + " (" + x.cover + ").\n";
            for (int i = 0; i < (int)in.teams.size(); i++) if (in.teams[(size_t)i].kind == 1 && in.teams[(size_t)i].target == f->id) head += fstr("Watched by team %d", i + 1) + (in.teams[(size_t)i].close ? ", close.\n" : ", at a distance.\n");
            ImGui::PushFont(F.body);
            ImGui::PushStyleColor(ImGuiCol_Text, rgb4(C_INK));
            ImGui::TextWrapped("%s", head.c_str());
            ImGui::PopStyleColor();
            ImGui::PopFont();
            if (!f->gone && f->arrived <= g.day) {
                int idle = -1;
                for (int i = 0; i < (int)in.teams.size(); i++) if (in.teams[(size_t)i].kind == 0) { idle = i; break; }
                ImGui::BeginDisabled(idle < 0);
                if (uiBtn("Put a team on him, at a distance")) { note = sim.iAssign(idle, 1, f->id, false); setDelegate(g.delegate & ~DL_ROUTINE); }
                uiRec("ifx:watch");
                ImGui::SameLine();
                if (uiBtn("Put a team on him, close")) { note = sim.iAssign(idle, 1, f->id, true); setDelegate(g.delegate & ~DL_ROUTINE); }
                uiRec("ifx:close");
                ImGui::EndDisabled();
                if (idle < 0) { ImGui::SameLine(); ImGui::TextDisabled("%s", "(no team is standing by)"); }
            }
            ImGui::Dummy(ImVec2(1, 6 * S));
            uiTyped("THE WATCH LOG\n\n" + lines(f->log, 40), rgb(C_INK), F.body, [](const std::string& l, ImU32&, ImFont*& fo) { if (l == "THE WATCH LOG") fo = F.bold; }, 300u + (uint32_t)f->id);
        }
    }
    docEnd();
}

// ============================================================================ the cases
void App::tabICases() {
    GameState& g = sim.g;
    IState& in = g.in;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float listW = std::floor(std::min(280 * S, avail.x * 0.22f));
    if (iCaseSel < 0 || !sim.iCase(iCaseSel)) { iCaseSel = -1; for (auto& c : in.cases) if (c.state == 0) { iCaseSel = c.id; break; } }
    if (docPanel("icases", ImVec2(listW, avail.y), C_CARD, 12, "Cases")) {
        for (int pass = 0; pass < 2; pass++) for (int i = (int)in.cases.size() - 1; i >= 0; i--) {
            ICase& c = in.cases[(size_t)i];
            if ((pass == 0) != (c.state == 0)) continue;
            ImGui::PushID(c.id);
            std::string lab = c.code + (c.state == 1 ? "  (solved)" : c.state == 2 ? "  (shelved)" : "");
            if (c.state) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            if (ImGui::Selectable(lab.c_str(), iCaseSel == c.id)) { iCaseSel = c.id; iSusSel = -1; }
            if (c.state) ImGui::PopStyleColor();
            uiRec(fstr("icase:%d", c.id));
            ImGui::PushFont(F.uiSmall);
            ImGui::TextDisabled("%s", fstr("   opened %s, %d lead%s", fmtShort(c.opened).c_str(), (int)c.clues.size(), c.clues.size() == 1 ? "" : "s").c_str());
            ImGui::PopFont();
            ImGui::PopID();
        }
        if (in.cases.empty()) ImGui::TextDisabled("%s", "No case is open.");
    }
    docEnd();
    ImGui::SameLine(0, 12 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    ICase* c = sim.iCase(iCaseSel);
    if (!c) {
        if (docPanel("icasenone", ImVec2(rw, avail.y), C_PAPER, 18, "How a case works")) {
            uiTyped("A CASE\n\nA case begins with a lead: a source abroad, the post, the radio, a watch team. Each lead says one thing about the man: his age, where he works, "
                    "where he lives, whether he has a car, whether he has been abroad. Some leads are reliable, some are not, and a wrong one will keep the right man off your list.\n\n"
                    "When the leads narrow the field to a handful, the records department draws up a list of names. Your officers then work on the names: the post, the telephone, "
                    "a team, a search, an informer in his office. Each adds to his file, or does not.\n\nWhen the file would carry an arrest, arrest him. If you are wrong, an innocent man "
                    "spends three weeks in Lefortovo and the leadership remembers it.",
                    rgb(C_INK), F.body, [](const std::string& l, ImU32&, ImFont*& fo) { if (l == "A CASE") fo = F.bold; }, 501);
        }
        docEnd();
        ImGui::EndGroup();
        return;
    }
    float topH = std::floor(avail.y * 0.40f);
    if (docPanel("icase", ImVec2(rw, topH), C_CARD, 14, c->code.c_str(), c->state == 0 ? "open" : c->state == 1 ? "solved" : "shelved")) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("clues", 4, TBL, ImVec2(0, topH - 130 * S))) {
            ImGui::TableSetupColumn("Lead", 0, 3.2f);
            ImGui::TableSetupColumn("Source", 0, 3.0f);
            ImGui::TableSetupColumn("When", 0, 1.0f);
            ImGui::TableSetupColumn("Count it", 0, 0.8f);
            uiHeaders();
            for (int i = 0; i < (int)c->clues.size(); i++) {
                IClue& k = c->clues[(size_t)i];
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (k.ignored) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", sim.iClueText(k).c_str());
                if (k.ignored) ImGui::PopStyleColor();
                ImGui::TableNextColumn(); ImGui::TextWrapped("%s", k.source.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(fmtShort(k.day).c_str());
                ImGui::TableNextColumn();
                bool use = !k.ignored;
                if (c->state == 0 && ImGui::Checkbox("##use", &use)) note = sim.iIgnoreClue(c->id, i, !use);
                uiRec(fstr("iclue:%d", i));
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (c->state == 0) {
            int fits = sim.iFitCount(*c);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(fstr("About %d people fit the leads you count.", fits).c_str());
            ImGui::SameLine();
            if (uiPrimary("Draw up the list of names")) note = sim.iDrawList(c->id);
            uiRec("icase:draw");
            ImGui::SameLine();
            if (uiBtn("Shelve the case")) { confirmText = "Shelve " + c->code + "? Its suspects are set aside, and if there is a man behind it he goes on working."; int id = c->id; confirmAction = [this, id]() { note = sim.iShelve(id); }; }
            uiRec("icase:shelve");
            std::string known;
            if (c->handler >= 0) { IForeigner* h = sim.iFx(c->handler); if (h) known += "Handler seen: " + h->name + ". "; }
            if (c->drop >= 0) {
                known += "A drop site is known in " + std::string(QA_VALUE[QA_DISTRICT][c->drop]) + ". ";
                bool on = false;
                for (auto& t : in.teams) if (t.kind == 3 && t.target == c->id) on = true;
                known += on ? "A team is lying up on it." : "Nobody is lying up on it.";
            }
            if (!known.empty()) {
                ImGui::TextWrapped("%s", known.c_str());
                bool on = false;
                for (auto& t : in.teams) if (t.kind == 3 && t.target == c->id) on = true;
                if (c->drop >= 0 && !on) {
                    int idle = -1;
                    for (int i = 0; i < (int)in.teams.size(); i++) if (in.teams[(size_t)i].kind == 0) { idle = i; break; }
                    if (idle < 0) for (int i = 0; i < (int)in.teams.size(); i++) if (in.teams[(size_t)i].kind == 1) { idle = i; break; }
                    ImGui::BeginDisabled(idle < 0);
                    if (uiBtn("Put a team on the drop, day and night")) { note = sim.iAssign(idle, 3, c->id, false); setDelegate(g.delegate & ~DL_ROUTINE); }
                    uiRec("icase:stake");
                    ImGui::EndDisabled();
                }
            }
        }
        ImGui::PopFont();
    }
    docEnd();
    // ---- the list of names
    float h2 = ImGui::GetContentRegionAvail().y;
    float tw = std::floor(rw * 0.60f);
    if (docPanel("isus", ImVec2(tw, h2), C_CARD, 12, "The list of names", "red: does not fit a lead you count")) {
        if (ImGui::BeginTable("sus", 8, TBL)) {
            ImGui::TableSetupColumn("Name", 0, 2.0f);
            for (int q = 0; q < QA_N; q++) ImGui::TableSetupColumn(QA_LABEL[q], 0, q == QA_SECTOR || q == QA_DISTRICT ? 1.2f : 0.6f);
            ImGui::TableSetupColumn("File", 0, 1.2f);
            ImGui::TableSetupColumn("", 0, 0.9f);
            uiHeaders();
            for (auto& s : in.sus) {
                if (s.caseId != c->id) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(s.id);
                if (s.state) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                if (ImGui::Selectable(s.name.c_str(), iSusSel == s.id, ImGuiSelectableFlags_SpanAllColumns)) iSusSel = s.id;
                if (s.state) ImGui::PopStyleColor();
                uiRec(fstr("isus:%d", s.id));
                ImGui::PopID();
                for (int q = 0; q < QA_N; q++) {
                    ImGui::TableNextColumn();
                    bool any = false, ok = false;
                    for (auto& k : c->clues) if (!k.ignored && k.attr == q) { any = true; if (k.val == s.attr[(size_t)q]) ok = true; }
                    if (any && !ok) ImGui::TextColored(rgb4(0xD0553C), "%s", QA_SHORT[q][s.attr[(size_t)q]]);
                    else ImGui::TextUnformatted(QA_SHORT[q][s.attr[(size_t)q]]);
                }
                ImGui::TableNextColumn(); bar(s.evid / 100, 60 * S, s.evid >= 60 ? rgb(0xC0503A) : rgb(0xD09A3A));
                ImGui::TableNextColumn(); ImGui::TextUnformatted(s.busy >= 0 ? "in hand" : QSTATE_LABEL[std::max(0, std::min(3, s.state))]);
            }
            ImGui::EndTable();
        }
    }
    docEnd();
    ImGui::SameLine(0, 12 * S);
    ISuspect* s = sim.iSus(iSusSel);
    if (s && s->caseId != c->id) s = nullptr;
    if (docPanel("isusone", ImVec2(ImGui::GetContentRegionAvail().x, h2), C_PAPER, 16, s ? s->name.c_str() : "Choose a name")) {
        if (s) {
            ImGui::PushFont(F.body);
            ImGui::PushStyleColor(ImGuiCol_Text, rgb4(C_INK));
            ImGui::TextWrapped("%s", (s->job + ". " + QA_VALUE[QA_AGE][s->attr[QA_AGE]] + ", lives in " + QA_VALUE[QA_DISTRICT][s->attr[QA_DISTRICT]] + ", " +
                                      QA_VALUE[QA_CAR][s->attr[QA_CAR]] + ", " + QA_VALUE[QA_ABROAD][s->attr[QA_ABROAD]] + fstr(".\nThe file: %d of 100.", (int)s->evid)).c_str());
            ImGui::PopStyleColor();
            ImGui::PopFont();
            if (s->state == 0) {
                ImGui::PushFont(F.ui);
                for (int k = 0; k < QK_N; k++) {
                    bool done = s->checks & (1 << k);
                    bool can = !done && s->busy < 0 && sim.iSanction(*s, k);
                    ImGui::BeginDisabled(!can);
                    if (uiBtn((std::string(QK_LABEL[k]) + (done ? " (done)" : "") + fstr("##qk%d", k)).c_str(), ImVec2(std::min(260 * S, ImGui::GetContentRegionAvail().x), 0))) note = sim.iCheck(s->id, k);
                    ImGui::EndDisabled();
                    uiRec(fstr("icheck:%d", k));
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && cfg.tooltips) ImGui::SetTooltip("%s", (std::string(QK_HINT[k]) + (!done && !sim.iSanction(*s, k) ? "\n\nThe leadership will not sanction it yet." : "")).c_str());
                }
                ImGui::Dummy(ImVec2(1, 4 * S));
                if (uiPrimary(s->evid >= 60 ? "Arrest him" : "Arrest him on your own authority")) {
                    int id = s->id;
                    if (s->evid >= 60) note = sim.iArrest(id);
                    else { confirmText = "The file holds too little for the leadership to sanction an arrest. Arrest " + s->name + " on your own authority? If he is not the man, it will be remembered."; confirmAction = [this, id]() { note = sim.iArrest(id); }; }
                }
                uiRec("isus:arrest");
                ImGui::PopFont();
            }
            ImGui::Dummy(ImVec2(1, 4 * S));
            uiTyped(lines(s->file, 30), rgb(C_INK), F.body, nullptr, 700u + (uint32_t)s->id);
        } else {
            ImGui::PushFont(F.ui);
            ImGui::TextWrapped("%s", "Choose a name in the list to see his file and put an inquiry in hand.");
            ImGui::PopFont();
        }
    }
    docEnd();
    ImGui::EndGroup();
}

// ============================================================================ the informers
void App::tabIInformers() {
    GameState& g = sim.g;
    IState& in = g.in;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (docPanel("iinf", avail, C_CARD, 14, "Informers in the foreigners' households", fstr("department funds: %d roubles", g.funds).c_str())) {
        ImGui::PushFont(F.ui);
        ImGui::TextWrapped("%s", "Every foreign household in Moscow takes its drivers, cooks and maids from the Service Bureau for the Diplomatic Corps, and the Bureau works with you. An informer reports once a week: whether the man goes out alone, and when, and what he burns. Some of them are honest. The Bureau offers a place now and then; it arrives as a decision.");
        ImGui::Dummy(ImVec2(1, 6 * S));
        if (ImGui::BeginTable("inf", 5, TBL)) {
            ImGui::TableSetupColumn("Name", 0, 1.6f);
            ImGui::TableSetupColumn("In the household as", 0, 1.6f);
            ImGui::TableSetupColumn("Of", 0, 2.0f);
            ImGui::TableSetupColumn("Pay a month", 0, 0.9f);
            ImGui::TableSetupColumn("", 0, 1.0f);
            uiHeaders();
            bool any = false;
            for (auto& x : in.inf) {
                if (x.gone) continue;
                any = true;
                IForeigner* f = sim.iFx(x.target);
                ImGui::TableNextRow();
                ImGui::PushID(x.id);
                ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(x.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(x.cover.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(f ? f->name.c_str() : "-");
                ImGui::TableNextColumn(); ImGui::Text("%d", x.pay);
                ImGui::TableNextColumn();
                if (uiBtn("Let her go")) { x.gone = 1; note = x.name + " will not be asked again."; }
                uiRec(fstr("iinf:drop:%d", x.id));
                ImGui::PopID();
            }
            ImGui::EndTable();
            if (!any) ImGui::TextDisabled("%s", "No informers yet.");
        }
        ImGui::PopFont();
    }
    docEnd();
}

// ============================================================================ the service record
void App::tabIRecord() {
    GameState& g = sim.g;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.55f);
    if (docPanel("irec", ImVec2(leftW, avail.y), C_PAPER, 20, "Personal file")) {
        std::string t = std::string(RANK[g.rank]) + " " + g.officer + "\n" + sim.iPost() + "\nSecond Chief Directorate, the Lubyanka\n\n" + sim.internalSummary();
        uiTyped(t, rgb(C_INK), F.body, nullptr, 909);
    }
    docEnd();
    ImGui::SameLine(0, 12 * S);
    if (docPanel("idep", ImVec2(ImGui::GetContentRegionAvail().x, avail.y), C_CARD, 14, "What your deputy does", depthName(g.delegate))) {
        ImGui::PushFont(F.ui);
        ImGui::TextWrapped("%s", "Your deputy can keep the routine of the section, so that you need only decide what matters: whom to arrest, whom to play back, what to tell the Fifth Directorate.");
        ImGui::Dummy(ImVec2(1, 6 * S));
        struct D { int bit; const char* label; const char* hint; };
        static const D DS[] = {{DL_ROUTINE, "Deploy the watch teams each morning", "On the most suspicious foreigners, close on a known evening out, and on any drop site found."},
                               {DL_ROUTES, "Draw up the lists of names when new leads come in", "Each time a case has new leads, he asks the records department for the list again."},
                               {DL_AGENDA, "Put inquiries in hand on the names", "He starts the post, the informer at work, the telephone and the search, in that order, as officers come free."}};
        for (int i = 0; i < 3; i++) {
            bool on = g.delegate & DS[i].bit;
            if (uiCheck(DS[i].label, &on)) setDelegate(on ? (g.delegate | DS[i].bit) : (g.delegate & ~DS[i].bit));
            uiRec(fstr("idl:%d", i));
            if (ImGui::IsItemHovered() && cfg.tooltips) ImGui::SetTooltip("%s", DS[i].hint);
        }
        ImGui::PopFont();
    }
    docEnd();
}
