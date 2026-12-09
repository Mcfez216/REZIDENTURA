// ui_coach.cpp - the guide: on the course, each exercise broken into steps, with the very control to use outlined
// and pulsing and a short instruction beside it; and, for a career begun without the course, a short tour of the desk.
//
// A step names the control it points at (the same key the game records for the tests: "tab:Planner", "plan:0:1",
// "combo:##type", "OK", ...), says what to do in one plain sentence, and knows when it is done. The guide shows the first
// step not yet done. If its control is not on the screen (a form not open yet, another screen), the instruction still
// shows, at the top of the desk. Settings -> "Guide me through the course" turns it off; "Show the tour again" replays it.
#include "ui.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <cmath>
#include <functional>

using namespace gfx;

std::map<std::string, int> App::rectFrame;
std::map<std::string, void*> App::rectRoot;
std::map<std::string, std::array<float, 4>> App::rectClip;
int App::comboOpenFrame = -1;

namespace {
struct Step { std::string key, text; std::function<bool()> done; };
}

static const char* const BLOCK_NAME[] = {"morning", "afternoon", "evening"};

/** How the thing in this step works, in a sentence or two. Steps that need no explanation (or that were explained in an
 *  earlier lesson) get none, so the box stays short. */
static std::string coachWhy(const std::string& key, int tut, int activity) {
    bool first = tut <= 1;                                   // the general steps are explained once, in the first lesson
    if (key == "tab:Planner") return first ? "The Planner is your week: three parts to each day, one order each." : "";
    if (key.rfind("plan:", 0) == 0) return activity == O_SDR ? "The tail-check goes just before the risky errand: it protects only the next part of the day." : "";
    if (key == "combo:##type" && activity == O_SDR) return "A long winding walk that makes anyone following you show himself.";
    if (key == "combo:##kind" && first) return "Agents need three kinds of place: a meeting place, a hiding place and a chalk-mark place.";
    if (key == "More actions") return "The clue is in a line beginning 'Note:' in one of the files.";
    if (key == "END DAY >" && first) return "The day plays out. The Daily report then tells you whether you passed.";
    return "";
}

std::vector<App::CoachStep> App::coachSteps() {
    std::vector<CoachStep> v;
    GameState& g = sim.g;
    bool orderOpen = orderShown;
    auto isOrder = [this, &g](int row, int block, int type) { return sim.isSet(g.day + row, block) && sim.order(g.day + row, block).type == type; };
    auto day = [](int row) { return std::string(row == 0 ? "today's" : "tomorrow's"); };
    // one order, step by step: the Planner, the block, the activity, its details, OK
    auto order = [&](int row, int block, int type, const char* detailKey, const std::string& detail, std::function<bool()> detailDone,
                     const char* detail2Key = nullptr, const std::string& detail2 = "", std::function<bool()> detail2Done = nullptr) {
        auto set = [=]() { return isOrder(row, block, type); };
        auto editing = [=]() { return orderOpen && edDay == g.day + row && edBlock == block; };
        if (!set() && tab != T_PLAN && !orderOpen)          // (only when you are on another screen: the course starts on the Planner)
            v.push_back({"tab:Planner", "Open the Planner (the first tab on the left).", [=]() { return set() || tab == T_PLAN || orderOpen; }});
        v.push_back({fstr("plan:%d:%d", row, block), std::string(cfg.oneClickPlan ? "Click " : "Double-click ") + day(row) + " " + BLOCK_NAME[block] + " (the outlined box)."
                                                         + (v.empty() ? " Or press \"Fill in today's orders for me\" on the card." : ""), [=]() { return set() || editing(); }});
        v.push_back({"combo:##type", std::string("Set the Activity to \"") + OTYPE_LABEL[type] + "\".", [=]() { return set() || (editing() && ed.type == type); }});
        if (detailKey) v.push_back({detailKey, detail, [=]() { return set() || (editing() && detailDone()); }});
        if (detail2Key) v.push_back({detail2Key, detail2, [=]() { return set() || (editing() && detailDone() && detail2Done()); }});
        v.push_back({"OK", "Press OK to give the order.", set});
    };
    auto endDay = [&](const std::string& why) { v.push_back({"END DAY >", why.empty() ? "Press End day (top right)." : why, []() { return false; }}); };
    if (sim.training()) {
        const Theatre& t = sim.T();
        switch (g.tut) {
            case 1:
                order(0, 1, O_SCOUT, "combo:##district", "Set the District to " + std::string(t.district[4]) + ".", [this]() { return ed.district == 4; },
                      "combo:##kind", "Set \"Looking for\" to Meeting place.", [this]() { return ed.siteType == ST_MEET; });
                endDay("");
                break;
            case 2:
                order(0, 1, O_CASE, "combo:##site", "Choose the meeting site you found yesterday.", [this]() { return ed.site >= 0; });
                endDay("");
                break;
            case 3:
                order(0, 0, O_SCOUT, "combo:##district", "Set the District to " + std::string(t.district[6]) + ".", [this]() { return ed.district == 6; },
                  "combo:##kind", "Set \"Looking for\" to Hiding place (dead drop).", [this]() { return ed.siteType == ST_DROP; });
                order(0, 1, O_SCOUT, "combo:##district", "Set the District to " + std::string(t.district[1]) + ".", [this]() { return ed.district == 1; },
                  "combo:##kind", "Set \"Looking for\" to Chalk-mark place (signal site).", [this]() { return ed.siteType == ST_SIGNAL; });
                endDay("Press End day (top right).");
                break;
            case 4:
                order(0, 1, O_SDR, nullptr, "", nullptr);
                order(0, 2, O_CASE, "combo:##site", "Choose your hiding place. Leave the other settings as they are.", [this, &g]() { return ed.site == g.tutDrop || ed.site >= 0; });
                endDay("");
                break;
            case 5:
                order(0, 1, O_MEET_OVERT, "combo:##person", "Choose the contact you met at the reception.", [this, &g]() { return ed.person == g.tutA; });
                endDay("Press End day (top right).");
                break;
            case 6: {
                Person* b = sim.person(g.tutB);
                bool filmAsked = g.film > 0;
                for (auto& x : g.pending) if (x.kind == P_FILM) filmAsked = true;
                v.push_back({"tab:Material", "Open the Material screen.", [=]() { return filmAsked || tab == T_MAT; }});
                v.push_back({"Requisition film (5)", "Press \"Requisition film\": your agent needs fresh cassettes.", [=]() { return filmAsked; }});
                int owed = b ? b->owed : 0;
                auto agenda = [this, &g, owed]() { Order o = sim.order(g.day + 1, 2); return o.pay >= owed && o.train; };
                v.push_back({"tab:Planner", "Open the Planner.", [=]() { return agenda() || tab == T_PLAN || orderOpen; }});
                v.push_back({"plan:1:2", std::string(cfg.oneClickPlan ? "Click" : "Double-click") + " tomorrow evening's meeting (in red, marked MEET*) to set its agenda.", [=]() { return agenda() || (orderOpen && edDay == g.day + 1 && edBlock == 2); }});
                v.push_back({"Give instruction (long meetings only)", fstr("Set Money to %d (what he is owed) and tick \"Give instruction\". Then press OK.", owed), agenda});
                order(1, 1, O_SDR, nullptr, "", nullptr);
                order(0, 1, O_OFFICE, nullptr, "", nullptr);
                endDay("");
                break;
            }
            case 7:
                order(0, 1, O_SDR, nullptr, "", nullptr);
                endDay("Press End day (top right).");
                break;
            case 8:
                order(0, 0, O_READ_SIGNAL, "combo:##site", "Choose your chalk-mark place.", [this]() { return ed.site >= 0; });
                order(0, 1, O_SDR, nullptr, "", nullptr);
                order(0, 2, O_UNLOAD_DROP, "combo:##site", "Choose your hiding place.", [this]() { return ed.site >= 0; });
                endDay("");
                break;
            case 9: {
                bool decided = false;
                for (auto& p : g.persons) if ((p.id == g.tutA || p.id == g.tutB) && !p.live()) decided = true;
                v.push_back({"tab:Contacts", "Open Contacts and read both files. Look for lines beginning 'Note:'.", [=]() { return decided || tab == T_PEOPLE; }});
                // (three small steps, so that the guide never sits over the menu it is pointing into)
                int fr = ImGui::GetFrameCount();
                bool menuOpen = rectFrame.count("Terminate contact") && rectFrame["Terminate contact"] >= fr - 1;
                bool asking = confirmText.rfind("Terminate all contact", 0) == 0;
                v.push_back({"More actions", "Click the one you think is false, then press More actions.", [=]() { return decided || menuOpen || asking; }});
                v.push_back({"Terminate contact", "Choose \"Terminate contact\".", [=]() { return decided || asking; }});
                v.push_back({"Yes", "Press Yes.", [=]() { return decided; }});
                endDay("Press End day (top right) for the verdict.");
                break;
            }
            default: break;
        }
        int act = -1;                                       // the activity each step belongs to: the last one named before it
        for (auto& s : v) {
            if (s.key == "combo:##type") {
                size_t q = s.text.find('"');
                std::string lbl = q == std::string::npos ? "" : s.text.substr(q + 1, s.text.rfind('"') - q - 1);
                for (int k = 0; k < N_OTYPE; k++) if (lbl == OTYPE_LABEL[k]) act = k;
            }
            if (s.why.empty()) s.why = coachWhy(s.key, g.tut, act);
        }
        // the Planner and the block steps come before the activity is named: give them the activity that follows
        for (size_t i = 0; i < v.size(); i++)
            if (v[i].key == "tab:Planner" || v[i].key.rfind("plan:", 0) == 0)
                for (size_t j = i + 1; j < v.size(); j++)
                    if (v[j].key == "combo:##type") {
                        size_t q = v[j].text.find('"');
                        std::string lbl = q == std::string::npos ? "" : v[j].text.substr(q + 1, v[j].text.rfind('"') - q - 1);
                        int a2 = -1;
                        for (int k = 0; k < N_OTYPE; k++) if (lbl == OTYPE_LABEL[k]) a2 = k;
                        if (v[i].key.rfind("plan:", 0) == 0) v[i].why = coachWhy(v[i].key, g.tut, a2);
                        break;
                    }
        return v;
    }
    // the tour: a career begun without the course
    if (!cfg.tourDone) {
        static const char* const T[][2] = {
            {"calendar", "The date and the weather. Each day has three blocks (morning, afternoon and evening) and each block takes one order."},
            {"fig:Funds", "Your key figures: station funds, fatigue, the state of your cover, reports outstanding, and how your chief and Centre rate you. Hover over any of them for an explanation."},
            {"tab:Centre", "Centre: cables from Moscow (your orders, Centre's requirements and the replies to your requests). Read the first cable now."},
            {"tab:Planner", "The Planner: click any block to give an order for it."},
            {"tab:Contacts", "Contacts: everyone you know and every agent you run, each with a file."},
            {"tab:Checklist", "The Checklist lists what needs attention today and in the coming days. If you are unsure what to do next, start here."},
            {"END DAY >", "End day plays the day out; the Daily report then shows what happened. In a real-time career the day ends on its own at midnight."}};
        int n = 7;
        for (int i = 0; i < n; i++) {
            std::string key = T[i][0];
            if (sim.g.realtime && key == "END DAY >") key = "calendar";
            v.push_back({key, T[i][1], [this, i]() { return tourStep > i; }});
        }
        tourLen = n;
    }
    return v;
}

void App::coachDraw() {
    if (!inGame || sim.g.phase != PH_PLAY || on.ciMode) return;
    bool course = sim.training();
    if (course && !cfg.coach) return;
    if (!course && cfg.tourDone) return;
    auto steps = coachSteps();
    int cur = -1;
    for (size_t i = 0; i < steps.size(); i++) if (!steps[i].done()) { cur = (int)i; break; }
    if (cur < 0) { if (!course) { cfg.tourDone = true; saveSettings(); } return; }
    const CoachStep& st = steps[(size_t)cur];
    // a note or a decision on the screen comes first
    bool note2 = !note.empty();
    std::string text = note2 ? std::string("Read the note, then press OK.") : st.text;
    std::string why = note2 ? std::string() : st.why;
    std::string key = note2 ? std::string("OK##note") : st.key;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* fg = ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp));
    float t = (float)ImGui::GetTime();
    float pulse = 0.5f + 0.5f * std::sin(t * 5.5f);
    auto it = rects.find(key);
    bool visible = it != rects.end() && rectFrame.count(key) && rectFrame[key] >= ImGui::GetFrameCount() - 1;
    // a window over the desk (Settings, the Handbook, any form) that does not hold the control: the guide waits until it
    // is closed, rather than pointing through it at something hidden underneath
    ImGuiWindow* over = nullptr;                             // the guide is drawn before the windows of this frame: look at the last one's
    for (int i = GImGui->OpenPopupStack.Size - 1; i >= 0 && !over; i--) {
        ImGuiWindow* w = GImGui->OpenPopupStack[i].Window;
        if (w && (w->Active || w->WasActive) && (w->Flags & ImGuiWindowFlags_Modal)) over = w;
    }
    if (over) {
        bool inside = visible && rectRoot.count(key) && rectRoot[key] == (void*)over->RootWindow;
        if (!inside && !note2) return;
    }
    ImVec2 a, b;
    if (visible) {
        a = ImVec2(it->second[0], it->second[1]) - ImVec2(5 * S, 5 * S);
        b = ImVec2(it->second[2], it->second[3]) + ImVec2(5 * S, 5 * S);
        if (course && !note2) {      // a spotlight: everything else dimmed, so that there is no doubt where to look
            ImVec2 v0 = vp->Pos, v1 = vp->Pos + vp->Size;
            ImU32 dim = rgb(0, 0.26f);
            fg->AddRectFilled(v0, ImVec2(v1.x, a.y), dim);
            fg->AddRectFilled(ImVec2(v0.x, b.y), v1, dim);
            fg->AddRectFilled(ImVec2(v0.x, a.y), ImVec2(a.x, b.y), dim);
            fg->AddRectFilled(ImVec2(b.x, a.y), ImVec2(v1.x, b.y), dim);
        }
        // the control itself: an outline that pulses, and a glow round it
        for (int k = 3; k >= 1; k--) fg->AddRect(a - ImVec2(k * 3 * S, k * 3 * S), b + ImVec2(k * 3 * S, k * 3 * S), rgb(0xE8B44A, 0.12f * pulse / k), 6 * S, 0, 2 * S);
        fg->AddRect(a, b, rgb(0xFFD36A, 0.55f + 0.45f * pulse), 5 * S, 0, 3 * S);
    }
    // the instruction: beside the control if it is there, otherwise at the top of the desk
    std::string head = course ? fstr("STEP %d OF %d", cur + 1, (int)steps.size()) : fstr("TOUR  %d / %d", cur + 1, (int)steps.size());
    float bw = (course ? 420 : 360) * S;
    ImFont* f = course && F.uiTitle ? F.uiTitle : F.ui;
    ImVec2 ts = f->CalcTextSizeA(f->FontSize, FLT_MAX, bw - 24 * S, text.c_str());
    ImVec2 wsz = why.empty() ? ImVec2(0, 0) : F.uiSmall->CalcTextSizeA(F.uiSmall->FontSize, FLT_MAX, bw - 24 * S, why.c_str());
    float bh = ts.y + 42 * S + (course ? 0 : 30 * S) + (why.empty() ? 0 : wsz.y + 8 * S);
    ImVec2 pos;
    bool listOpen = comboOpenFrame >= ImGui::GetFrameCount() - 1;
    int side = 0;                                            // the box beside the control: 1 on its right, -1 on its left; 0 below or above it
    ImGuiWindow* form = ImGui::GetTopMostPopupModal();
    ImGuiWindow* menu = nullptr;                             // an open menu (not a form): the box must not cover it either
    {
        ImGuiContext& gc = *GImGui;
        for (int i = gc.OpenPopupStack.Size - 1; i >= 0 && !menu; i--) {
            ImGuiWindow* w = gc.OpenPopupStack[i].Window;
            if (w && w->Active && !(w->Flags & ImGuiWindowFlags_Modal) && !(w->Flags & ImGuiWindowFlags_ChildWindow)) menu = w;
        }
        if (menu && form) menu = nullptr;
    }
    if (visible && (form || menu)) {
        // in a form, beside the control and never under it, so that the next field down stays in view;
        // with a menu open, beside the whole menu
        ImGuiWindow* box = form ? form : menu;
        float right = vp->WorkPos.x + vp->WorkSize.x - 10 * S, left = vp->WorkPos.x + 10 * S;
        float from = menu ? std::max(b.x, menu->Pos.x + menu->Size.x) : b.x;
        if (from + 16 * S + bw <= right) { side = 1; pos.x = from + 16 * S; }
        else if (box->Pos.x - 16 * S - bw >= left) { side = -1; pos.x = box->Pos.x - 16 * S - bw; }
        else if (!menu && a.x - 16 * S - bw >= left) { side = -1; pos.x = a.x - 16 * S - bw; }
        if (side) pos.y = std::max(vp->WorkPos.y + 10 * S, std::min((a.y + b.y) / 2 - 28 * S, vp->WorkPos.y + vp->WorkSize.y - bh - 10 * S));
    }
    if (side) {}
    else if (visible) {
        pos = ImVec2(std::min(a.x, vp->WorkPos.x + vp->WorkSize.x - bw - 10 * S), b.y + 12 * S);
        if (listOpen || pos.y + bh > vp->WorkPos.y + vp->WorkSize.y - 10 * S) pos.y = a.y - bh - 12 * S;     // above it: an open list hangs below
        pos.x = std::max(pos.x, vp->WorkPos.x + 10 * S);
    } else pos = ImVec2(vp->WorkPos.x + (vp->WorkSize.x - bw) / 2, vp->WorkPos.y + 80 * S);
    bool modal = form != nullptr;
    if (modal || course) {
        // drawn over everything, even an open form; it asks nothing of the mouse
        fg->AddRectFilled(pos + ImVec2(3 * S, 4 * S), pos + ImVec2(bw, bh) + ImVec2(3 * S, 4 * S), rgb(0, 0.5f), 6 * S);
        fg->AddRectFilled(pos, pos + ImVec2(bw, bh), rgb(0x2A2117), 6 * S);
        fg->AddRect(pos, pos + ImVec2(bw, bh), rgb(0xE8B44A, 0.6f + 0.4f * pulse), 6 * S, 0, 2 * S);
        if (visible && side) {      // a small pointer towards the control, from the side of the box
            float py = std::min(std::max((a.y + b.y) / 2, pos.y + 14 * S), pos.y + bh - 14 * S), ex = side > 0 ? pos.x : pos.x + bw;
            fg->AddTriangleFilled(ImVec2(ex, py - 8 * S), ImVec2(ex, py + 8 * S), ImVec2(ex - side * 9 * S, py), rgb(0xE8B44A, 0.6f + 0.4f * pulse));
        } else if (visible) {      // a small pointer towards the control
            float px = std::min(std::max((a.x + b.x) / 2, pos.x + 20 * S), pos.x + bw - 20 * S);
            bool below = pos.y > b.y;
            ImVec2 tip(px, below ? pos.y - 9 * S : pos.y + bh + 9 * S);
            fg->AddTriangleFilled(ImVec2(px - 8 * S, below ? pos.y : pos.y + bh), ImVec2(px + 8 * S, below ? pos.y : pos.y + bh), tip, rgb(0xE8B44A, 0.6f + 0.4f * pulse));
        }
        fg->AddText(F.uiCaps, F.uiCaps->FontSize, pos + ImVec2(12 * S, 10 * S), rgb(0xE8B44A), head.c_str());
        fg->AddText(f, f->FontSize, pos + ImVec2(12 * S, 30 * S), rgb(0xF2EAD8), text.c_str(), nullptr, bw - 24 * S);
        if (!why.empty()) fg->AddText(F.uiSmall, F.uiSmall->FontSize, pos + ImVec2(12 * S, 30 * S + ts.y + 8 * S), rgb(0xD9B870), why.c_str(), nullptr, bw - 24 * S);
        return;
    }
    // the tour: a window of its own, with Next and Skip
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(ImVec2(bw, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(rgb(0x2A2117)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(rgb(0xE8B44A, 0.6f + 0.4f * pulse)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2 * S);
    ImGui::Begin("##coach", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking);
    ImGui::PushFont(F.uiCaps); ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(0xE8B44A)), "%s", head.c_str()); ImGui::PopFont();
    ImGui::PushTextWrapPos(bw - 16 * S);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    if (uiPrimary(cur + 1 == (int)steps.size() ? "Finish the tour##coach" : "Next##coach")) { tourStep = cur + 1; if (tourStep >= (int)steps.size()) { cfg.tourDone = true; saveSettings(); } }
    ImGui::SameLine();
    if (uiBtn("Skip the tour##coach")) { cfg.tourDone = true; saveSettings(); }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}
