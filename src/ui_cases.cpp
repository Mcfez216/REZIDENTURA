// ui_cases.cpp - the training files (casefiles.cpp) as a window: the list of files, a file's documents on paper, its
// questions, and the instructor's marks. Opened from the title screen and from the Handbook at the desk.
#include "ui.h"
#include "casefiles.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <cmath>

using namespace gfx;

int App::caseBest(int i) const {
    if (i < 0 || i >= (int)cfg.cases.size() || cfg.cases[(size_t)i] == '-') return -1;
    return cfg.cases[(size_t)i] - '0';
}

void App::casesWindow(ImVec2 centre) {
    if (openCases) { ImGui::OpenPopup("Case files"); openCases = false; }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 size(std::min(vp->WorkSize.x - 40 * S, 1500 * S), std::min(vp->WorkSize.y - 40 * S, 940 * S));
    ImGui::SetNextWindowPos(centre, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    bool keep = true;
    if (!uiModal("Case files", &keep, ImGuiWindowFlags_NoResize, "Case files: training drills")) return;
    const auto& files = caseFiles();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float listW = std::floor(std::min(300 * S, avail.x * 0.24f));
    float bottom = ImGui::GetFrameHeight() + 10 * S;
    // ---- the list
    ImGui::BeginChild("##caselist", ImVec2(listW, avail.y - bottom), ImGuiChildFlags_Borders);
    ImGui::PushFont(F.uiSmall);
    ImGui::TextWrapped("Short cases from the instructors' files. Read the documents, answer the questions, and see how an experienced officer would have read them. Each teaches one part of the work.");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(1, 6 * S));
    for (int i = 0; i < (int)files.size(); i++) {
        const CaseFile& c = files[(size_t)i];
        int best = caseBest(i);
        ImGui::PushID(i);
        std::string label = std::string(c.code) + "  " + c.title;
        ImGui::PushFont(caseSel == i ? F.uiBold : F.ui);
        if (ImGui::Selectable(label.c_str(), caseSel == i)) { caseSel = i; caseDoc = 0; caseAns.assign(c.qs.size(), -1); caseGraded = false; }
        ImGui::PopFont();
        uiRec(fstr("case:%d", i));
        ImGui::PushFont(F.uiSmall);
        ImGui::TextDisabled("%s", (std::string("     ") + c.teaches + (best >= 0 ? fstr("   ·  best %d/%d", best, (int)c.qs.size()) : std::string())).c_str());
        ImGui::PopFont();
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine(0, 12 * S);
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    if (caseSel < 0 || caseSel >= (int)files.size()) {
        ImGui::BeginChild("##caseintro", ImVec2(rw, avail.y - bottom), 0, ImGuiWindowFlags_NoBackground);
        if (docPanel("caseIntro", ImVec2(rw, 0), C_PAPER, 22, "How the files work")) {
            uiTyped("TRAINING FILES\n\n"
                    "Each file is a small case: a surveillance log, a letter through the door, an agent's file, the station's ledger.\n\n"
                    "Read the documents on the left. Answer the questions on the right. Hand in your answers, and the instructor marks each one "
                    "and says why. Nothing here touches your career: try a file as often as you like.\n\n"
                    "The files follow the order of the work: seeing surveillance, walk-ins, controlled agents, dead drops, the station's money, "
                    "the cipher room, writing up material, and a traitor in the station. Each ends with where the same thing is found at the desk.\n\n"
                    "Choose a file on the left.",
                    rgb(C_INK), F.body, [](const std::string& l, ImU32&, ImFont*& f) { if (l == "TRAINING FILES") f = F.bold; }, 901);
        }
        docEnd();
        ImGui::EndChild();
    } else {
        const CaseFile& c = files[(size_t)caseSel];
        if ((int)caseAns.size() != (int)c.qs.size()) caseAns.assign(c.qs.size(), -1);
        float docW = std::floor(rw * 0.55f);
        float h = avail.y - bottom;
        // ---- the documents
        ImGui::BeginGroup();
        ImGui::PushFont(F.uiBold);
        ImGui::TextUnformatted((std::string("FILE ") + c.code + ": " + c.title).c_str());
        ImGui::PopFont();
        ImGui::PushFont(F.uiSmall);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + docW);
        ImGui::TextWrapped("%s", c.brief);
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        for (int d = 0; d < (int)c.docs.size(); d++) {
            if (d) ImGui::SameLine();
            std::string lab = std::string(c.docs[(size_t)d].title) + fstr("##cd%d", d);
            if (caseDoc == d ? uiPrimary(lab.c_str()) : uiBtn(lab.c_str())) caseDoc = d;
            uiRec(fstr("casedoc:%d", d));
        }
        if (docPanel("caseDoc", ImVec2(docW, std::max(120 * S, ImGui::GetContentRegionAvail().y - bottom)), C_PAPER, 18,
                     c.docs[(size_t)std::max(0, std::min((int)c.docs.size() - 1, caseDoc))].title)) {
            uiTyped(c.docs[(size_t)std::max(0, std::min((int)c.docs.size() - 1, caseDoc))].text, rgb(C_INK), F.body, nullptr, 911u + (uint32_t)caseSel * 13u + (uint32_t)caseDoc);
        }
        docEnd();
        ImGui::EndGroup();
        ImGui::SameLine(0, 12 * S);
        // ---- the questions
        ImGui::BeginChild("##caseqs", ImVec2(rw - docW - 12 * S, h), ImGuiChildFlags_Borders);
        ImGui::PushFont(F.uiSmall); ImGui::TextDisabled("%s", (std::string("Teaches: ") + c.teaches).c_str()); ImGui::PopFont();
        int right = 0, answered = 0;
        for (int q = 0; q < (int)c.qs.size(); q++) {
            const CaseQ& Q = c.qs[(size_t)q];
            ImGui::Dummy(ImVec2(1, 6 * S));
            ImGui::PushFont(F.uiBold);
            ImGui::TextWrapped("%s", fstr("%d. %s", q + 1, Q.ask).c_str());
            ImGui::PopFont();
            for (int o = 0; o < (int)Q.opts.size(); o++) {
                ImGui::PushID(q * 10 + o);
                bool sel = caseAns[(size_t)q] == o;
                if (caseGraded && o == Q.right) ImGui::PushStyleColor(ImGuiCol_Text, rgb4(0x7FB04A));
                else if (caseGraded && sel) ImGui::PushStyleColor(ImGuiCol_Text, rgb4(0xD0553C));
                else ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_Text));
                ImGui::BeginDisabled(caseGraded);
                if (ImGui::RadioButton("##r", sel)) caseAns[(size_t)q] = o;
                ImGui::EndDisabled();
                uiRec(fstr("caseq:%d:%d", q, o));
                ImGui::SameLine();
                ImGui::TextWrapped("%s", Q.opts[(size_t)o]);
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            if (caseAns[(size_t)q] >= 0) answered++;
            if (caseAns[(size_t)q] == Q.right) right++;
            if (caseGraded) {
                ImGui::PushFont(F.uiSmall);
                ImGui::PushStyleColor(ImGuiCol_Text, rgb4(caseAns[(size_t)q] == Q.right ? 0xB9D48F : 0xE8B44A));
                ImGui::TextWrapped("%s", ((caseAns[(size_t)q] == Q.right ? std::string("Right. ") : std::string("Not so. ")) + Q.why).c_str());
                ImGui::PopStyleColor();
                ImGui::PopFont();
            }
        }
        if (caseGraded) {
            ImGui::Dummy(ImVec2(1, 10 * S));
            ImGui::TextWrapped("%s", (std::string("The instructor: ") + c.debrief).c_str());
            ImGui::Dummy(ImVec2(1, 4 * S));
            ImGui::PushFont(F.uiSmall); ImGui::TextWrapped("%s", c.desk); ImGui::PopFont();
        }
        caseRight = right; caseAnswered = answered;
        ImGui::EndChild();
    }
    ImGui::EndGroup();
    // ---- the foot: hand in, the marks, the next file
    int done = 0;
    for (int i = 0; i < (int)files.size(); i++) if (caseBest(i) == (int)files[(size_t)i].qs.size()) done++;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", fstr("%d of %d files marked in full", done, (int)files.size()).c_str());
    if (caseSel >= 0 && caseSel < (int)files.size()) {
        const CaseFile& c = files[(size_t)caseSel];
        int nq = (int)c.qs.size();
        ImGui::SameLine(listW + 12 * S);
        if (!caseGraded) {
            ImGui::BeginDisabled(caseAnswered < nq);
            if (uiPrimary("Hand in the answers")) {
                caseGraded = true;
                while ((int)cfg.cases.size() < (int)files.size()) cfg.cases += '-';
                if (caseRight > caseBest(caseSel)) { cfg.cases[(size_t)caseSel] = (char)('0' + caseRight); saveSettings(); }
                sfx(caseRight == nq ? "stamp" : "page");
            }
            ImGui::EndDisabled();
            uiRec("case:handin");
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", caseAnswered < nq ? fstr("%d of %d answered", caseAnswered, nq).c_str() : "all answered");
        } else {
            ImGui::PushFont(F.uiBold);
            ImGui::TextColored(rgb4(caseRight == nq ? 0x7FB04A : 0xE8B44A), "%s", fstr("Marked: %d of %d", caseRight, nq).c_str());
            ImGui::PopFont();
            ImGui::SameLine(0, 16 * S);
            if (uiBtn("Try it again")) { caseAns.assign(c.qs.size(), -1); caseGraded = false; }
            uiRec("case:again");
            if (caseSel + 1 < (int)files.size()) {
                ImGui::SameLine();
                if (uiPrimary("Next file")) { caseSel++; caseDoc = 0; caseAns.assign(files[(size_t)caseSel].qs.size(), -1); caseGraded = false; }
                uiRec("case:next");
            }
        }
    }
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 120 * S);
    if (uiBtn("Close##cases", ImVec2(120 * S, 0))) { keep = false; }
    uiRec("case:close");
    if (!keep) ImGui::CloseCurrentPopup();
    uiEndModal();
}
