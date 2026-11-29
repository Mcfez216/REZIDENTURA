// ui_online.cpp - the game as a client of a world server (rezserver). The career is kept on the server: the game takes
// it at login, plays it on the real clock as always, and uploads it as it goes; while the game is closed the server
// plays it on. Around it, the shared world: who is in the city and where, the channels, factions and corporations.
#include "ui.h"
#include "imgui.h"
#include <ctime>
using namespace gfx;

static double nowSec() { return ImGui::GetTime(); }

void App::onlineSend(const std::vector<std::string>& req, std::function<void(const std::vector<std::string>&)> cb) {
    if (on.state < 2) return;
    on.c.send(req);
    on.waiting.push_back(cb ? cb : [](const std::vector<std::string>&) {});
}

void App::onlineDrop(const std::string& why) {
    net::closeSock(on.c.s);
    on.c = net::Conn();
    bool was = on.state == 4;
    on.state = 0;
    on.waiting.clear();
    on.status = why;
    if (was) note = "The connection to the world server was lost: " + why + "\n\nYour career goes on here on the clock; reconnect from the Online screen and it is sent up again.";
}

void App::onlineConnect(bool reg) {
    std::string hp = on.hostBuf;
    size_t colon = hp.rfind(':');
    on.host = colon == std::string::npos ? hp : hp.substr(0, colon);
    on.port = colon == std::string::npos ? 7468 : atoi(hp.c_str() + colon + 1);
    if (on.host.empty()) on.host = "localhost";
    on.user = on.userBuf; on.pass = on.passBuf; on.reg = reg;
    if (!net::validName(on.user)) { on.status = "A name is 3 to 16 letters, digits, - or _."; return; }
    if (on.pass.size() < 4) { on.status = "The password must be at least 4 characters."; return; }
    if (on.c.s != net::BAD) net::closeSock(on.c.s);
    on.c = net::Conn();
    on.waiting.clear();
    std::string e;
    on.c.s = net::connectTo(on.host, on.port, e);
    if (on.c.s == net::BAD) { on.state = 0; on.status = e; return; }
    on.state = 1; on.t0 = nowSec();
    on.status = "Connecting to " + on.host + "...";
}

/** The career from the server, or a new one on the world's calendar. */
void App::onlineEnterWorld(const std::vector<uint8_t>& save, int ver) {
    int64_t now = nowReal();
    bool resume = on.inWorld && inGame && sim.g.officer == on.user;          // a reconnection: the career on the desk is the newer
    if (resume) { on.saveVer = ver; onlineUpload(); on.status = "Reconnected."; return; }
    if (ver > 0 && !save.empty()) {
        Sim t;
        if (!t.load(save)) { on.status = "The server's copy of your career could not be read."; return; }
        sim = t;
    } else {
        Sim::CareerOpts o;
        o.start = on.theatre;
        sim.newCareer((uint64_t)(now % 1000000) + 1, on.user, o);
        sim.g.wantRealtime = true;
        sim.startRealtime(now);
        // the world's calendar: everybody in this city lives in the same week
        if (on.worldStart > 0 && on.worldStart < now) { sim.g.rtStart = on.worldStart; sim.g.rtMin0 = (int64_t)sim.g.postStart * 1440 + 8 * 60; }
        ver = 0;
    }
    on.saveVer = ver;
    on.inWorld = true;
    inGame = true;
    page = 0;
    resetSelection();
    forgetTextures("p");
    wantTab = T_ONLINE;
    on.status = "In the world: " + on.world + ".";
    if (ver == 0) onlineUpload();
}

void App::onlineUpload() {
    if (!online() || on.uploading || !on.inWorld || !inGame) return;
    on.uploading = true;
    on.lastUp = nowSec();
    on.lastUpDay = sim.g.day;
    onlineSend({"PUTSAVE", std::to_string(on.saveVer), net::base64(sim.save())}, [this](const std::vector<std::string>& r) {
        on.uploading = false;
        if (r.size() > 2 && r[0] == "OK") on.saveVer = atoi(r[2].c_str());
        else if (r.size() > 3 && r[2] == "stale") { on.saveVer = atoi(r[3].c_str()); onlineUpload(); }    // ours is the career being played
    });
}

void App::onlinePoll() {
    if (on.state == 0) return;
    double t = nowSec();
    if (on.state == 1) {                      // the connection is being made
        std::vector<net::Sock> w;
        net::wait({}, {on.c.s}, 0, &w);
        if (!w.empty()) {
            on.state = 2;
            on.status = "Connected. Greeting the server...";
            onlineSend({"HELLO", REZ_VERSION}, [this](const std::vector<std::string>& r) {
                if (r.size() < 8 || r[0] != "OK") { onlineDrop("this is not a Rezidentura server"); return; }
                on.world = r[2]; on.city = r[3]; on.theatre = atoi(r[4].c_str()); on.worldStart = atoll(r[5].c_str()); on.motd = r[6];
                on.state = 3;
                std::vector<std::string> req = {on.reg ? "REGISTER" : "LOGIN", on.user, on.pass};
                if (on.reg) req.push_back(std::to_string(on.faction));
                onlineSend(req, [this](const std::vector<std::string>& r2) {
                    if (r2.size() < 7 || r2[0] != "OK") { std::string why = r2.size() > 2 ? r2[2] : "no answer"; onlineDrop(why); return; }
                    on.user = r2[2]; on.faction = atoi(r2[3].c_str()); on.title = r2[4]; on.corp = r2[5];
                    on.state = 4;
                    on.lastMsg = 0; on.lastWho = on.lastMsgs = on.lastPres = -99;
                    onlineSend({"GETSAVE"}, [this](const std::vector<std::string>& r3) {
                        int ver = r3.size() > 2 ? atoi(r3[2].c_str()) : 0;
                        onlineEnterWorld(r3.size() > 3 ? net::unbase64(r3[3]) : std::vector<uint8_t>(), ver);
                    });
                });
            });
        } else if (t - on.t0 > 10) onlineDrop("the server did not answer at " + on.host + fstr(":%d", on.port));
    }
    if (on.state >= 2) {
        if (!on.c.pump()) { onlineDrop("the server closed the connection"); return; }
        std::string l;
        while (on.c.line(l)) {
            auto f = net::split(l);
            if (!f.empty() && f[0] == "BYE") { onlineDrop(f.size() > 1 ? f[1] : "disconnected by the server"); return; }
            if (on.waiting.empty()) continue;
            auto cb = on.waiting.front();
            on.waiting.pop_front();
            cb(f);
            if (on.state == 0) return;
        }
    }
    if (on.state != 4) return;
    // keep the world informed, and keep up with it
    if (t - on.lastPres > 20) {
        on.lastPres = t;
        int dist = sim.g.posX >= 0 ? sim.cellDistrict(sim.g.posX, sim.g.posY) : -1;
        onlineSend({"PRESENCE", std::to_string(sim.g.theatre), std::to_string(sim.g.day), std::to_string(sim.g.posX), std::to_string(sim.g.posY), std::to_string(dist),
                    RANK[std::max(0, std::min(4, sim.g.rank))], sim.g.officer});
    }
    if (t - on.lastWho > 15) {
        on.lastWho = t;
        onlineSend({"WHO"}, [this](const std::vector<std::string>& r) {
            on.who.clear();
            for (size_t i = 2; i < r.size(); i++) on.who.push_back(net::splitSub(r[i]));
            for (auto& p : on.who) if (p.size() > 3 && p[0] == on.user) { on.title = p[2]; on.corp = p[3]; }
        });
        onlineSend({"CORPS"}, [this](const std::vector<std::string>& r) { on.corps.clear(); for (size_t i = 2; i < r.size(); i++) on.corps.push_back(net::splitSub(r[i])); });
    }
    if (t - on.lastMsgs > 5) {
        on.lastMsgs = t;
        onlineSend({"MSGS", std::to_string(on.lastMsg)}, [this](const std::vector<std::string>& r) {
            if (r.size() < 3) return;
            bool first = on.lastMsg == 0;
            for (size_t i = 3; i < r.size(); i++) {
                auto m = net::splitSub(r[i]);
                if (m.size() < 5) continue;
                on.msgs.push_back(m);
                if (!first && m[3].rfind("to:", 0) == 0 && m[2] != on.user && cfg.toasts)
                    toastList.push_back({"Cable from " + m[2] + ": " + m[4], T_ONLINE, ImGui::GetTime(), true});
            }
            on.lastMsg = std::max<int64_t>(on.lastMsg, atoll(r[2].c_str()));
            if (on.msgs.size() > 1000) on.msgs.erase(on.msgs.begin(), on.msgs.begin() + (on.msgs.size() - 1000));
        });
    }
    if (on.inWorld && inGame && (t - on.lastUp > 90 || sim.g.day != on.lastUpDay)) onlineUpload();
}

// ============================================================================ the Online screen
static const char* const FAC[] = {"KGB", "GRU", "Security", "Friends"};

void App::tabOnline() {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float leftW = std::floor(avail.x * 0.44f);
    auto text = [](const std::string& s, ImU32 c) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(c)); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(s.c_str()); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); };
    if (!online()) {
        if (docPanel("onlOff", avail, C_CARD, 18, "Online", on.inWorld ? "disconnected" : "not connected")) {
            text(on.inWorld ? "You are not connected to the world server. Your career goes on here on the clock; reconnect and it is sent up again." :
                              "This career is played alone. To play in a shared world, choose 'Play online' on the launcher and sign in to a world server.", rgb(C_INK));
            if (!on.status.empty()) text(on.status, rgb(C_RED));
            if (on.inWorld && on.state == 0 && uiBtn("Reconnect")) onlineConnect(false);
        }
        docEnd();
        return;
    }
    // ---- left: who is in the world, and the corporations
    ImGui::BeginGroup();
    float whoH = std::floor(avail.y * 0.58f);
    std::string hint = on.world + "  -  " + std::string(THEATRES[std::max(0, std::min(N_THEATRE - 1, on.theatre))].city);
    if (docPanel("onlWho", ImVec2(leftW, whoH), C_LEDGER, 12, "In the world", hint.c_str())) {
        ImGui::PushFont(F.ui);
        if (ImGui::BeginTable("who", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, ImVec2(0, ImGui::GetContentRegionAvail().y - 70 * S))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Officer", 0, 2.2f);
            ImGui::TableSetupColumn("Side", 0, 0.9f);
            ImGui::TableSetupColumn("Post", 0, 1.5f);
            ImGui::TableSetupColumn("Corporation", 0, 1.7f);
            ImGui::TableSetupColumn("Where", 0, 1.8f);
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < on.who.size(); i++) {
                auto& p = on.who[i];
                if (p.size() < 13) continue;
                bool live = p[4] == "1";
                int th = atoi(p[5].c_str()), dist = atoi(p[9].c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID((int)i);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(live ? rgb(C_INK) : rgb(C_INK_FADED)));
                ImVec2 dp = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable(("    " + p[0]).c_str(), on.sel == (int)i, ImGuiSelectableFlags_SpanAllColumns)) on.sel = (int)i;
                {   // a dot: green for signed in, hollow for away
                    ImDrawList* wdl = ImGui::GetWindowDrawList();
                    ImVec2 c = dp + ImVec2(6 * S, ImGui::GetTextLineHeight() / 2);
                    if (live) wdl->AddCircleFilled(c, 4 * S, rgb(0x3E8E4A)); else wdl->AddCircle(c, 4 * S, rgb(C_INK_FADED), 0, 1.2f * S);
                }
                uiRec("who:" + p[0]);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(FAC[std::max(0, std::min(3, atoi(p[1].c_str())))]);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(p[2].c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(p[3].c_str());
                ImGui::TableNextColumn();
                std::string where = th >= 0 && th < N_THEATRE ? std::string(THEATRES[th].city) : "?";
                if (th == sim.g.theatre && dist >= 0 && dist < 8) where = sim.T().district[dist];
                ImGui::TextUnformatted(where.c_str());
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopFont();
        // posts: the head of a faction appoints
        auto* selp = on.sel >= 0 && on.sel < (int)on.who.size() ? &on.who[on.sel] : nullptr;
        if (on.title == "Head" && selp && selp->size() > 1 && atoi((*selp)[1].c_str()) == on.faction && (*selp)[0] != on.user) {
            uiText("##post", on.post, ImVec2(180 * S, 0), false, on.faction == 0 ? "Rezident, Head of Line PR..." : "a post");
            ImGui::SameLine();
            if (uiBtn("Appoint") && !on.post.empty()) { onlineSend({"APPOINT", (*selp)[0], on.post}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastWho = -99; }); on.post.clear(); }
        } else text(fstr("You: %s, %s", FAC[std::max(0, std::min(3, on.faction))], on.title.c_str()) + (on.corp.empty() ? "" : ", " + on.corp) + ".  Select an officer to write to him.", rgb(C_INK_FADED));
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 8 * S));
    if (docPanel("onlCorp", ImVec2(leftW, avail.y - whoH - 18 * S), C_MANILA, 12, "Corporations", on.corp.empty() ? "you belong to none" : on.corp.c_str())) {
        for (auto& c : on.corps) {
            if (c.size() < 5) continue;
            bool mine = c[0] == on.corp, invited = c[4] == "1";
            text(c[0] + "  -  " + c[1] + (c[2].empty() ? "" : ":  " + c[2]), rgb(mine ? C_RED : C_INK));
            text("   members: " + c[3], rgb(C_INK_FADED));
            if (invited && on.corp.empty()) {
                ImGui::PushID(c[0].c_str());
                if (uiBtn("Accept the invitation")) onlineSend({"CORP", "JOIN", c[0]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastWho = -99; });
                ImGui::PopID();
            }
        }
        if (on.corp.empty()) {
            uiText("##corpname", on.newCorp, ImVec2(170 * S, 0), false, "name");
            ImGui::SameLine();
            uiText("##corpdesc", on.newCorpDesc, ImVec2(200 * S, 0), false, "what it does");
            ImGui::SameLine();
            if (uiBtn("Found it")) onlineSend({"CORP", "CREATE", on.newCorp, on.newCorpDesc}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; else { on.newCorp.clear(); on.newCorpDesc.clear(); } on.lastWho = -99; });
        } else {
            auto* selp = on.sel >= 0 && on.sel < (int)on.who.size() ? &on.who[on.sel] : nullptr;
            if (selp && (*selp)[0] != on.user && uiBtn(("Invite " + (*selp)[0]).c_str()))
                onlineSend({"CORP", "INVITE", (*selp)[0]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; });
            if (selp) ImGui::SameLine();
            if (uiBtn("Leave the corporation")) onlineSend({"CORP", "LEAVE"}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastWho = -99; });
        }
    }
    docEnd();
    ImGui::EndGroup();
    ImGui::SameLine(0, 16 * S);
    // ---- right: the channels
    ImGui::BeginGroup();
    float rw = ImGui::GetContentRegionAvail().x;
    if (docPanel("onlMsgs", ImVec2(rw, avail.y), C_TELETYPE, 14, "Channels", on.motd.empty() ? nullptr : on.motd.c_str())) {
        static const char* const CH[] = {"Everything", "World", "Faction", "Corporation", "Private"};
        for (int i = 0; i < 5; i++) { if (i) ImGui::SameLine(); ImGui::RadioButton(CH[i], &on.chan, i); uiRec(std::string("chan:") + CH[i]); }
        float inH = 40 * S;
        ImGui::BeginChild("##msgs", ImVec2(0, ImGui::GetContentRegionAvail().y - inH), 0);
        ImGui::PushFont(F.small);
        std::string facCh = "faction:" + std::to_string(on.faction);
        for (auto& m : on.msgs) {
            const std::string& ch = m[3];
            int kind = ch == "world" ? 1 : ch.rfind("faction:", 0) == 0 ? 2 : ch.rfind("corp:", 0) == 0 ? 3 : 4;
            if (on.chan != 0 && on.chan != kind) continue;
            time_t tt = (time_t)atoll(m[1].c_str());
            char hm[16];
            strftime(hm, sizeof hm, "%d %b %H:%M", localtime(&tt));
            std::string tag = kind == 1 ? "" : kind == 2 ? "[faction] " : kind == 3 ? "[" + ch.substr(5) + "] " : (m[2] == on.user ? "[to " + ch.substr(3) + "] " : "[private] ");
            ImU32 col = m[2] == "server" ? rgb(C_INK_FADED) : kind == 4 ? rgb(C_RED) : kind == 2 ? rgb(C_PENCIL_BLUE) : kind == 3 ? rgb(C_VIOLET) : rgb(C_INK);
            text(std::string(hm) + "  " + tag + m[2] + ": " + m[4], col);
        }
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20) ImGui::SetScrollHereY(1.0f);
        ImGui::PopFont();
        ImGui::EndChild();
        // where a line goes: the channel shown, or the officer selected for a private cable
        auto* selp = on.sel >= 0 && on.sel < (int)on.who.size() ? &on.who[on.sel] : nullptr;
        std::string dest = on.chan == 2 ? "faction" : on.chan == 3 ? "corp" : on.chan == 4 && selp ? "to:" + (*selp)[0] : "world";
        std::string destLabel = dest == "world" ? "to everybody" : dest == "faction" ? "to your faction" : dest == "corp" ? "to your corporation" : "to " + dest.substr(3) + " only";
        bool send = uiText("##say", on.input, ImVec2(rw - 230 * S, 0), false, destLabel.c_str());
        send = send && ImGui::IsKeyPressed(ImGuiKey_Enter);
        ImGui::SameLine();
        if ((uiBtn("Send") || send) && !on.input.empty()) {
            onlineSend({"SAY", dest, on.input}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastMsgs = -99; });
            on.input.clear();
        }
    }
    docEnd();
    ImGui::EndGroup();
}
