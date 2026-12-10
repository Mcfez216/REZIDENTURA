// ui_online.cpp - the game as a client of a world server (rezserver). The career is kept on the server: the game takes
// it at login, plays it on the real clock as always, and uploads it as it goes; while the game is closed the server
// plays it on. Around it, the shared world: who is in the city and where, the channels, factions and corporations.
#include "ui.h"
#include "imgui.h"
#include "world_config.h"
#include <fstream>
#include <filesystem>
#include <cstdlib>
#include <ctime>
#include <cfloat>
using namespace gfx;

static double nowSec() { return ImGui::GetTime(); }

void App::onlineSend(const std::vector<std::string>& req, std::function<void(const std::vector<std::string>&)> cb) {
    if (on.state < 2) return;
    on.c.send(req);
    on.waiting.push_back(cb ? cb : [](const std::vector<std::string>&) {});
}

void App::onlineDrop(const std::string& why) {
    if (on.tlsMode && on.state <= 2 && !on.triedPlain) {     // the encrypted connection could not be made: try the plain one, once
        net::closeSock(on.c.s);
        on.c = net::Conn();
        on.state = 0;
        on.waiting.clear();
        on.triedPlain = true;
        on.forceUrl = "ws://" + on.host + fstr(":%d", on.port == 443 ? 80 : on.port);
        bool keepReset = on.resetting;
        onlineConnect(on.reg);
        on.resetting = keepReset || on.resetting;
        return;
    }
    net::closeSock(on.c.s);
    on.c = net::Conn();
    bool was = on.state == 4;
    on.state = 0;
    on.waiting.clear();
    on.status = why;
    if (was) note = "The connection to the world server was lost: " + why + "\n\nYour career goes on here on the clock; reconnect from the Online screen and it is sent up again.";
}

int App::onlineWorldDay() const {
    int64_t mins = 8 * 60 + (nowReal() - on.worldStart) * Sim::RT_SPEED / 60;
    return on.fromDay + (int)(mins / 1440);
}

/** The name and password remembered on this computer, so that the password the server made need not be typed. */
void App::onlineCreds(bool write) {
    std::string path = saveDir + "/online-login.txt";
    if (write) {
        if (!on.remember) { std::remove(path.c_str()); return; }
        std::ofstream f(path, std::ios::binary);
        f << on.user << "\t" << on.pass << "\n";
        return;
    }
    std::ifstream f(path, std::ios::binary);
    std::string l;
    if (std::getline(f, l)) {
        size_t t = l.find('\t');
        if (t != std::string::npos) {
            snprintf(on.userBuf, sizeof on.userBuf, "%s", l.substr(0, t).c_str());
            std::string p = l.substr(t + 1);
            while (!p.empty() && (p.back() == '\r' || p.back() == '\n')) p.pop_back();
            snprintf(on.passBuf, sizeof on.passBuf, "%s", p.c_str());
        }
    }
}

/** The password, in a text file the player can find: the saves folder, beside the game or in Saved Games. */
std::string App::savePasswordFile() {
    std::string name = on.user.empty() ? std::string("officer") : on.user;
    std::string path = saveDir + "/Rezidentura password for " + name + ".txt";
    std::ofstream f(path, std::ios::binary);
    if (!f) return "";
    f << "Rezidentura: " << WORLD_NAME << " (" << WORLD_HOST << ")\r\n\r\nName:      " << name << "\r\nPassword:  " << (passShow.empty() ? on.pass : passShow) << "\r\n";
    f.close();
    std::error_code ec;
    std::string full = std::filesystem::absolute(path, ec).string();
    return full.empty() ? path : full;
}

void App::onlineConnect(bool reg) {
    // the one world: the address is built in; REZ_SERVER=host:port points a test game elsewhere
    std::string hp = WORLD_WEBSOCKET && WORLD_TLS ? std::string("wss://") + WORLD_HOST + ":443" : std::string(WORLD_WEBSOCKET ? "ws://" : "") + WORLD_HOST + fstr(":%d", WORLD_PORT);
    if (const char* e = getenv("REZ_SERVER")) if (*e) hp = e;
    if (!on.forceUrl.empty()) { hp = on.forceUrl; on.forceUrl.clear(); }
    else on.triedPlain = false;
    bool tls = hp.rfind("wss://", 0) == 0;
    bool ws = tls || hp.rfind("ws://", 0) == 0;
    if (tls) hp = hp.substr(6); else if (ws) hp = hp.substr(5);
    on.tlsMode = tls;
    std::string path = "/";
    if (size_t sl = hp.find('/'); sl != std::string::npos) { path = hp.substr(sl); hp = hp.substr(0, sl); }
    size_t colon = hp.rfind(':');
    on.host = colon == std::string::npos ? hp : hp.substr(0, colon);
    on.port = colon == std::string::npos ? (tls ? 443 : ws ? 80 : 7468) : atoi(hp.c_str() + colon + 1);
    if (on.host.empty()) on.host = "localhost";
    on.user = on.userBuf; on.pass = on.passBuf; on.reg = reg;
    if (!net::validName(on.user)) { on.status = "A name is 3 to 16 letters, digits, hyphens or underscores."; return; }
    if (reg) {
        std::string e = on.emailBuf;
        if (e.find('@') == std::string::npos || e.find('.') == std::string::npos || e.size() < 5) { on.status = "Give an e-mail address."; return; }
    } else if (on.resetting) {
        std::string e = on.emailBuf;
        if (e.find('@') == std::string::npos) { on.status = "Give the e-mail address you joined with."; on.resetting = false; return; }
    } else if (on.pass.size() < 4) { on.status = "Type the password the server gave you."; return; }
    if (on.c.s != net::BAD) net::closeSock(on.c.s);
    on.c = net::Conn();
    on.waiting.clear();
    std::string e;
    on.c.s = net::connectTo(on.host, on.port, e);
    if (on.c.s == net::BAD) { on.state = 0; on.status = e; return; }
    if (tls && !on.c.startTls(on.host)) {               // no secure connection to be had: the plain one
        net::closeSock(on.c.s); on.c = net::Conn();
        on.forceUrl = "ws://" + on.host + fstr(":%d", on.port == 443 ? 80 : on.port); on.triedPlain = true;
        onlineConnect(reg);
        return;
    }
    if (ws) on.c.startWs((on.port == 80 && !tls) || (on.port == 443 && tls) ? on.host : on.host + fstr(":%d", on.port), path);     // through the tunnel
    on.state = 1; on.t0 = nowSec();
    on.status = "Connecting to " + on.host + "...";
}

/** The career from the server, or a new one on the world's calendar. */
void App::onlineEnterWorld(const std::vector<uint8_t>& save, int ver) {
    int64_t now = nowReal();
    if (on.faction == 2) {                    // the security service has a desk, not a career
        on.ciMode = true;
        on.inWorld = true;
        sim = Sim();
        sim.g.theatre = on.theatre;
        sim.g.officer = on.user;
        inGame = true;
        page = 0;
        on.lastCi = -99;
        on.status = "At the desk: " + on.world + ".";
        return;
    }
    bool fresh = on.forceNew;
    on.forceNew = false;
    // a reconnection: the career on the desk is the newer - if it belongs to this war
    bool resume = !fresh && on.inWorld && inGame && sim.g.officer == on.user && sim.g.world && sim.g.rtStart == on.worldStart;
    if (resume) { on.saveVer = ver; onlineUpload(); on.status = "Reconnected."; return; }
    Sim t;
    if (!fresh && ver > 0 && !save.empty() && t.load(save) && t.g.world && t.g.rtStart == on.worldStart) sim = t;
    else {
        // a new career: today's date in the world, in the city he chose, on the world's clock
        Sim::CareerOpts o;
        o.start = on.home;
        o.worldDay = onlineWorldDay();
        o.worldEnd = on.toDay;
        o.agency = on.faction == 3 ? 2 : 0;
        o.illegal = on.illegal;
        sim.newCareer((uint64_t)(now % 1000000) + 1, on.user, o);
        sim.g.wantRealtime = true;
        sim.startRealtime(now);
        sim.g.rtStart = on.worldStart;
        sim.g.rtMin0 = (int64_t)on.fromDay * 1440 + 8 * 60;
        if (ver > 0) on.status = "A new career begins.";
    }
    on.saveVer = ver;
    on.inWorld = true;
    inGame = true;
    page = 0;
    resetSelection();
    forgetTextures("p");
    wantTab = T_ONLINE;
    on.status = "In the world: " + on.world + ".";
    if (sim.g.postStart >= onlineWorldDay() - 1) onlineUpload();
}

void App::onlineUpload() {
    if (!online() || on.uploading || !on.inWorld || !inGame || on.ciMode) return;
    on.uploading = true;
    on.lastUp = nowSec();
    on.lastUpDay = sim.g.day;
    onlineSend({"PUTSAVE", std::to_string(on.saveVer), net::base64(sim.save())}, [this](const std::vector<std::string>& r) {
        on.uploading = false;
        if (r.size() > 2 && r[0] == "OK") on.saveVer = atoi(r[2].c_str());
        else if (r.size() > 3 && r[2] == "stale") { on.saveVer = atoi(r[3].c_str()); onlineUpload(); }    // ours is the career being played
        else if (r.size() > 2 && r[2] == "oldworld") { on.forceNew = true; onlineEnterWorld({}, on.saveVer); note = "That career belonged to a war that is over. A new one begins, in the world as it is now."; }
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
                if (r.size() < 11 || r[6] != "2") { onlineDrop("the server is a different version of the game: update the game, or the server"); return; }
                on.world = r[2]; on.era = atoi(r[3].c_str()); on.worldStart = atoll(r[4].c_str()); on.motd = r[5];
                on.fromDay = atoi(r[8].c_str()); on.toDay = atoi(r[9].c_str());
                on.state = 3;
                if (on.resetting) {                   // not signing in: asking for a new password by e-mail
                    on.resetting = false;
                    onlineSend({"RESETPW", on.user, on.emailBuf}, [this](const std::vector<std::string>& r) {
                        std::string m = r.size() > 2 ? r[2] : std::string("No answer.");
                        onlineDrop(m);
                        on.status = m;
                    });
                    return;
                }
                static const int CITY[] = {TH_LONDON, TH_VIENNA, TH_HELSINKI, TH_ROME, TH_DELHI, TH_WASHINGTON, TH_PARIS, TH_BERLIN1, TH_BONN};
                std::vector<std::string> req = on.reg ? std::vector<std::string>{"REGISTER", on.user, on.emailBuf, on.mailing ? "1" : "0", std::to_string(on.faction), std::to_string(CITY[std::max(0, std::min(8, on.cityIdx))])}
                                                      : std::vector<std::string>{"LOGIN", on.user, on.pass};
                onlineSend(req, [this](const std::vector<std::string>& r2) {
                    if (r2.size() < 8 || r2[0] != "OK") { std::string why = r2.size() > 2 ? r2[2] : "no answer"; onlineDrop(why); return; }
                    on.user = r2[2]; on.faction = atoi(r2[3].c_str()); on.title = r2[4]; on.corp = r2[5];
                    on.home = atoi(r2[7].c_str());
                    on.theatre = Sim::worldCity(on.home, onlineWorldDay());
                    if (on.reg && r2.size() > 8) {
                        on.pass = r2[8];
                        snprintf(on.passBuf, sizeof on.passBuf, "%s", on.pass.c_str());
                        on.newMode = false;
                        passShow = on.pass;
                        note = "WELCOME, " + on.user + ".\n\nThe server has made your password (below). Copy it, or save it to a file, and keep it somewhere safe. " + (on.remember ? "This computer remembers it for you, so here you need only 'Sign in'; on another computer you will need to type it." : "You will need it to sign in.")
                               + "\n\nNobody chose it but the server, and it is used nowhere else: if the server were ever broken into, no password of yours from anywhere else would go with it.";
                    }
                    onlineCreds(true);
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
        if (!on.c.pump()) { onlineDrop(on.c.why.empty() ? "the server closed the connection" : on.c.why); return; }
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
    if (t - on.lastPres > 20 && on.ciMode) {
        on.lastPres = t;
        onlineSend({"PRESENCE", std::to_string(on.theatre), std::to_string(on.wd), "-1", "-1", "-1", "Inspector", on.user});
    }
    if (on.ciMode && t - on.lastCi > 6) ciRefresh();
    // what other players have done to this career: applied as it arrives, and sent up again
    if (!on.ciMode && on.inWorld && inGame && t - on.lastEv > 8) {
        on.lastEv = t;
        onlineSend({"EVENTS", std::to_string(sim.g.extSeq)}, [this](const std::vector<std::string>& r) {
            int n = 0;
            for (size_t i = 2; i < r.size(); i++) {
                auto f = net::splitSub(r[i]);
                if (f.size() < 2) continue;
                std::string msg = sim.applyExternal(atoll(f[0].c_str()), std::vector<std::string>(f.begin() + 1, f.end()));
                if (!msg.empty()) note = msg;
                n++;
            }
            if (n) { on.lastUp = -999; autosave(); }        // send the changed career up at once
        });
    }
    if (t - on.lastPres > 20 && !on.ciMode) {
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
    if (t - on.lastGaz > 30) {
        on.lastGaz = t;
        onlineSend({"GAZETTE"}, [this](const std::vector<std::string>& r) { on.gaz.clear(); for (size_t i = 2; i < r.size(); i++) on.gaz.push_back(net::splitSub(r[i])); });
        onlineSend({"BOARD"}, [this](const std::vector<std::string>& r) { on.board.clear(); for (size_t i = 2; i < r.size(); i++) on.board.push_back(net::splitSub(r[i])); });
        onlineSend({"HALL"}, [this](const std::vector<std::string>& r) { on.hall.clear(); for (size_t i = 2; i < r.size(); i++) on.hall.push_back(net::splitSub(r[i])); });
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
    if (on.inWorld && inGame && !on.ciMode && (t - on.lastUp > 90 || sim.g.day != on.lastUpDay)) onlineUpload();
}

// ============================================================================ the Online screen
static const char* const FAC[] = {"KGB", "GRU", "Security", "Stasi"};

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
    std::string hint = on.world + fstr(", war %d, ", on.era) + fmtDay(onlineWorldDay());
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
                    bool ai = p.size() > 13 && p[13] == "1";
                    if (ai) wdl->AddRectFilled(c - ImVec2(3.5f * S, 3.5f * S), c + ImVec2(3.5f * S, 3.5f * S), rgb(skin::K_BRASS));      // played by the server
                    else if (live) wdl->AddCircleFilled(c, 4 * S, rgb(0x3E8E4A)); else wdl->AddCircle(c, 4 * S, rgb(C_INK_FADED), 0, 1.2f * S);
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
        // a colleague you suspect: report him to Directorate K
        if (!on.ciMode && selp && selp->size() > 1 && atoi((*selp)[1].c_str()) == on.faction && (*selp)[0] != on.user && on.faction != 2) {
            ImGui::SameLine();
            if (uiBtn("Report him to Directorate K")) {
                std::string who = (*selp)[0];
                confirmText = "Report " + who + " to Directorate K as working for the other side?\n\nIf you are right he is recalled and arrested, and you are commended. If you are wrong, he is cleared, he learns who named him, and your chief will remember it.";
                confirmAction = [this, who]() { onlineSend({"DENOUNCE", who}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; }); };
            }
        }
        // favours between colleagues: they work whether he is here or not
        if (!on.ciMode && selp && selp->size() > 1 && atoi((*selp)[1].c_str()) == on.faction && (*selp)[0] != on.user && on.faction != 2) {
            std::string col = (*selp)[0];
            static const char* const BL[] = {"morning", "afternoon", "evening"};
            std::vector<Opt> days, blocks;
            for (int k = 0; k <= 6; k++) days.push_back({k == 0 ? std::string("today") : k == 1 ? std::string("tomorrow") : fmtDay(sim.g.day + k), k});
            for (int k = 0; k < 3; k++) blocks.push_back({BL[k], k});
            uiCombo("##favday", on.favOff, days, 150 * S);
            ImGui::SameLine();
            uiCombo("##favblock", on.favBlock, blocks, 110 * S);
            ImGui::SameLine();
            if (uiBtn(("Ask " + col + " to cover you").c_str()))
                onlineSend({"FAVOUR_CS", col, std::to_string(sim.g.day + on.favOff), std::to_string(1 << on.favBlock)}, [this, col](const std::vector<std::string>& r) {
                    note = r.size() > 2 && r[0] == "ERR" ? r[2] : col + " will be behind you. (His standing order answered for him.)";
                    on.lastEv = -99;
                });
            std::vector<Opt> files;
            for (auto& p : sim.g.persons) if (p.live() && p.handler == 0) files.push_back({p.full() + ", " + STAGE_LABEL[p.stage], p.id});
            if (!files.empty()) {
                bool ok = false;
                for (auto& f2 : files) if (f2.value == on.giftSel) ok = true;
                if (!ok) on.giftSel = files[0].value;
                uiCombo("##giftsel", on.giftSel, files, 270 * S);
                ImGui::SameLine();
                if (uiBtn(("Hand the file to " + col).c_str())) {
                    int pid = on.giftSel;
                    Person* gp = sim.person(pid);
                    confirmText = "Hand " + (gp ? gp->full() : std::string("him")) + " over to " + col + "? The file transfers with him, including anything not yet discovered about him.";
                    confirmAction = [this, pid, col]() {
                        auto bytes = sim.exportPerson(pid, col);
                        if (bytes.empty()) { note = "He cannot be handed over."; return; }
                        onlineSend({"GIVE", col, net::base64(bytes)}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : "Handed over."; });
                        on.lastUp = -999;
                    };
                }
            }
        }
        if (!on.ciMode && on.faction != 2) {
            if (uiCheck("Cover colleagues who ask: also while I am away", &on.helpOn)) onlineSend({"SETHELP", on.helpOn ? "1" : "0"});
        }
        if (!on.ciMode && sim.g.turned) text("You also work for the other side. Your handler writes to you on the private channel. Nothing you do must change.", rgb(C_RED));
    }
    docEnd();
    ImGui::Dummy(ImVec2(1, 8 * S));
    if (docPanel("onlCorp", ImVec2(leftW, avail.y - whoH - 18 * S), C_MANILA, 12, "Corporations", on.corp.empty() ? "you belong to none" : on.corp.c_str())) {
        for (auto& c : on.corps) {
            if (c.size() < 5) continue;
            bool mine = c[0] == on.corp, invited = c[4] == "1";
            text(c[0] + ": " + c[1] + (c[2].empty() ? "" : ":  " + c[2]), rgb(mine ? C_RED : C_INK));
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
            if (uiBtn("Found the corporation")) onlineSend({"CORP", "CREATE", on.newCorp, on.newCorpDesc}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; else { on.newCorp.clear(); on.newCorpDesc.clear(); } on.lastWho = -99; });
        } else {
            auto* selp = on.sel >= 0 && on.sel < (int)on.who.size() ? &on.who[on.sel] : nullptr;
            if (selp && (*selp)[0] != on.user && uiBtn(("Invite " + (*selp)[0]).c_str()))
                onlineSend({"CORP", "INVITE", (*selp)[0]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; });
            if (selp) ImGui::SameLine();
            // the treasury: money from your safe in, and (the owner) out to a member
            for (auto& c : on.corps) if (c.size() > 5 && c[0] == on.corp && !c[5].empty()) {
                text("Treasury: " + c[5] + " roubles.", rgb(C_INK));
                if (!on.ciMode && inGame) {
                    ImGui::SetNextItemWidth(90 * S);
                    ImGui::InputInt("##dep", &on.depositAmt, 10, 100);
                    on.depositAmt = std::max(1, std::min(100000, on.depositAmt));
                    ImGui::SameLine();
                    if (uiBtn(fstr("Put %d %s in", on.depositAmt, sim.T().currency).c_str())) {
                        if (!sim.spendOwnFunds(on.depositAmt, "To the treasury of " + on.corp)) note = "Your safe does not hold that much.";
                        else { onlineSend({"CORP", "DEPOSIT", std::to_string(on.depositAmt)}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastWho = -99; }); on.lastUp = -999; }
                    }
                }
                if (c[1] == on.user && selp && (*selp)[0] != on.user) {
                    ImGui::SetNextItemWidth(90 * S);
                    ImGui::InputInt("##pay", &on.payAmt, 10, 100);
                    on.payAmt = std::max(1, on.payAmt);
                    ImGui::SameLine();
                    if (uiBtn(fstr("Pay %s %d roubles", (*selp)[0].c_str(), on.payAmt).c_str()))
                        onlineSend({"CORP", "PAY", (*selp)[0], std::to_string(on.payAmt)}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : std::string("Paid."); on.lastWho = -99; });
                }
            }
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
        static const char* const VIEW[] = {"Channels", "The gazette", "Honour board", "Noticeboard", "Joint operations"};
        // a strip of tabs: the view shown is the red one
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 6 * S));
        for (int i = 0; i < 5; i++) {
            if (i) ImGui::SameLine();
            std::string lab = std::string(VIEW[i]) + "##view";
            if (on.view == i ? uiPrimary(lab.c_str()) : uiBtn(lab.c_str())) on.view = i;
            uiRec(std::string("view:") + VIEW[i]);
        }
        ImGui::PopStyleVar();
        ImGui::Dummy(ImVec2(1, 2 * S));
        if (on.view == 3) {               // the station noticeboard: notes for whoever is posted here next
            if (ImGui::GetTime() - on.lastNotes > 10) {
                on.lastNotes = ImGui::GetTime();
                onlineSend({"NOTES"}, [this](const std::vector<std::string>& r) { on.notes.clear(); for (size_t i = 2; i < r.size(); i++) on.notes.push_back(net::splitSub(r[i])); });
            }
            text("Notes pinned up at your station by officers of your side: for whoever comes next. They stay up from one war to the next.", rgb(C_INK_FADED));
            ImGui::BeginChild("##notes", ImVec2(0, ImGui::GetContentRegionAvail().y - 44 * S), 0);
            for (auto& n : on.notes) {
                if (n.size() < 4) continue;
                time_t tt = (time_t)atoll(n[1].c_str());
                char hm[24];
                strftime(hm, sizeof hm, "%d %b %Y", localtime(&tt));
                ImGui::PushFont(F.uiBold); text(n[2] + ": " + hm, rgb(C_INK)); ImGui::PopFont();
                text(n[3], rgb(C_INK));
                if (n[2] == on.user || on.title == "Head") {
                    ImGui::PushID(n[0].c_str());
                    if (uiBtn("Remove the note")) onlineSend({"NOTE_DEL", n[0]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastNotes = -99; });
                    ImGui::PopID();
                }
                ImGui::Dummy(ImVec2(1, 6 * S));
            }
            if (on.notes.empty()) text("The board is empty.", rgb(C_INK_FADED));
            ImGui::EndChild();
            uiText("##note", on.noteInput, ImVec2(rw - 200 * S, 0), false, "a note for the board");
            ImGui::SameLine();
            if (uiBtn("Post the note") && !on.noteInput.empty()) { onlineSend({"NOTE", on.noteInput}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastNotes = -99; }); on.noteInput.clear(); }
            docEnd();
            ImGui::EndGroup();
            return;
        }
        if (on.view == 4) {               // joint operations: a contact worked by two officers
            if (ImGui::GetTime() - on.lastNotes > 10) {
                on.lastNotes = ImGui::GetTime();
                onlineSend({"JOINTS"}, [this](const std::vector<std::string>& r) { on.joints.clear(); for (size_t i = 2; i < r.size(); i++) on.joints.push_back(net::splitSub(r[i])); });
            }
            text("Work one of your contacts with a colleague of your side in your city. He is behind you at every meeting with the man (it counts as a countersurveillance team), his view of the man goes into the approach, and if the man is recruited the credit is shared.", rgb(C_INK_FADED));
            static const char* const STATE[] = {"offered", "running", "WON", "lost", "declined"};
            for (auto& j : on.joints) {
                if (j.size() < 6) continue;
                int st = std::max(0, std::min(4, atoi(j[4].c_str())));
                bool mineLead = j[1] == on.user;
                text(j[3] + ": " + (mineLead ? "with " + j[2] : "for " + j[1]) + ": " + STATE[st], rgb(st == 2 ? 0x2F6B3A : st >= 3 ? C_INK_FADED : C_INK));
                if (st == 0 && !mineLead) {
                    ImGui::PushID(j[0].c_str());
                    if (uiPrimary("Join the operation")) onlineSend({"JOINT_ACCEPT", j[0]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastNotes = -99; });
                    ImGui::SameLine();
                    if (uiBtn("Decline")) onlineSend({"JOINT_DECLINE", j[0]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastNotes = -99; });
                    ImGui::PopID();
                }
            }
            if (on.joints.empty()) text("You are in no joint operation.", rgb(C_INK_FADED));
            if (!on.ciMode && inGame) {
                ImGui::Dummy(ImVec2(1, 8 * S));
                ImGui::PushFont(F.uiBold); text("PROPOSE ONE", rgb(C_INK)); ImGui::PopFont();
                std::vector<Opt> ps, cs;
                for (auto& p : sim.g.persons) if (p.live() && p.stage != AGENT && p.jointWith.empty() && p.handler == 0) ps.push_back({p.full() + ", " + p.job, p.id});
                for (auto& w : on.who) if (w.size() > 5 && w[0] != on.user && atoi(w[1].c_str()) == on.faction && on.faction != 2 && Sim::worldCity(atoi(w[5].c_str()), sim.g.day) == Sim::worldCity(sim.g.theatre, sim.g.day))
                    cs.push_back({w[0] + (w.size() > 13 && w[13] == "1" ? "  (played by the server)" : ""), (int)cs.size()});
                if (ps.empty() || cs.empty()) text(ps.empty() ? "You have no contact to propose." : "There is no colleague of your side in your city.", rgb(C_INK_FADED));
                else {
                    if (on.jointPerson < 0 || !sim.person(on.jointPerson)) on.jointPerson = ps[0].value;
                    if (on.jointCol < 0 || on.jointCol >= (int)cs.size()) on.jointCol = 0;
                    uiCombo("##jp", on.jointPerson, ps, 360 * S);
                    uiCombo("##jc", on.jointCol, cs, 360 * S);
                    if (uiPrimary("Invite him to the operation")) {
                        std::string col = cs[(size_t)on.jointCol].label;
                        if (size_t sp = col.find("  ("); sp != std::string::npos) col = col.substr(0, sp);
                        Person* jp = sim.person(on.jointPerson);
                        if (jp) onlineSend({"JOINT_OFFER", col, std::to_string(jp->id), jp->name + ", " + jp->job}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : std::string("Asked. You will hear."); on.lastNotes = -99; });
                    }
                }
            }
            if (!on.ciMode && inGame && (sim.g.dfStage == 2 || sim.g.dfStage == 3) && sim.g.dfHelper.empty()) {
                // the Western officer you are bringing out: a colleague in another city can be the other end of the route
                ImGui::Dummy(ImVec2(1, 8 * S));
                ImGui::PushFont(F.uiBold); text("A DEFECTOR ON HIS WAY OUT", rgb(C_INK)); ImGui::PopFont();
                text("Ask a colleague of your side in another city to receive " + sim.g.dfName + " at the far end of the route. With a reception ready the attempt is likelier to succeed, and if he arrives the credit is shared.", rgb(C_INK_FADED));
                std::vector<Opt> cs;
                for (auto& w : on.who) if (w.size() > 5 && w[0] != on.user && atoi(w[1].c_str()) == on.faction && on.faction != 2 && Sim::worldCity(atoi(w[5].c_str()), sim.g.day) != Sim::worldCity(sim.g.theatre, sim.g.day))
                    cs.push_back({w[0] + "  (" + THEATRES[std::max(0, std::min((int)THEATRES.size() - 1, Sim::worldCity(atoi(w[5].c_str()), sim.g.day)))].city + ")", (int)cs.size()});
                if (cs.empty()) text("There is no colleague of your side in another city.", rgb(C_INK_FADED));
                else {
                    if (on.dfCol < 0 || on.dfCol >= (int)cs.size()) on.dfCol = 0;
                    uiCombo("##dfc", on.dfCol, cs, 360 * S);
                    if (uiPrimary("Ask him to receive the defector")) {
                        std::string col = cs[(size_t)on.dfCol].label;
                        if (size_t sp = col.find("  ("); sp != std::string::npos) col = col.substr(0, sp);
                        onlineUpload();                // the server reads the defector from your saved game: send it first
                        onlineSend({"DEFECTOR_ASK", col}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : std::string("Asked. You will hear."); on.lastNotes = -99; });
                    }
                }
            }
            docEnd();
            ImGui::EndGroup();
            return;
        }
        if (on.view == 1) {               // the newspapers, and your side's bulletin
            ImGui::BeginChild("##gaz", ImVec2(0, 0), 0);
            ImGui::PushFont(F.small);
            for (auto& g2 : on.gaz) {
                if (g2.size() < 3) continue;
                time_t tt = (time_t)atoll(g2[0].c_str());
                char hm[16];
                strftime(hm, sizeof hm, "%d %b %H:%M", localtime(&tt));
                bool paper = g2[1] == "-1";
                text(std::string(hm) + "  " + (paper ? "" : "[bulletin] ") + g2[2], paper ? rgb(C_INK) : rgb(C_PENCIL_BLUE));
            }
            if (on.gaz.empty()) text("Nothing in the papers yet, and nothing in the bulletin.", rgb(C_INK_FADED));
            ImGui::PopFont();
            ImGui::EndChild();
            docEnd();
            ImGui::EndGroup();
            return;
        }
        if (on.view == 2) {               // the honour board and the month's plan
            ImGui::BeginChild("##board", ImVec2(0, 0), 0);
            for (auto& b2 : on.board) {
                if (b2.empty()) continue;
                if (b2[0] == "PLAN" && b2.size() >= 4) {
                    float pr = (float)atof(b2[1].c_str()), tg = std::max(1.f, (float)atof(b2[2].c_str()));
                    text(fstr("THE MONTH'S PLAN FOR YOUR SIDE: %d of %d (the month ends ", (int)pr, (int)tg) + fmtDay(atoi(b2[3].c_str())) + ")", rgb(C_INK));
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    float w = ImGui::GetContentRegionAvail().x - 10 * S;
                    ImDrawList* bdl = ImGui::GetWindowDrawList();
                    bdl->AddRectFilled(p0, p0 + ImVec2(w, 10 * S), rgb(C_RULE, 0.3f));
                    bdl->AddRectFilled(p0, p0 + ImVec2(w * std::min(1.f, pr / tg), 10 * S), rgb(pr >= tg ? 0x2F6B3A : 0xA8231B));
                    ImGui::Dummy(ImVec2(1, 16 * S));
                    text("Every officer's graded material counts towards it. Fulfilled, the whole side is thanked; not, the whole side hears of it.", rgb(C_INK_FADED));
                    ImGui::Dummy(ImVec2(1, 8 * S));
                    for (auto& b3 : on.board) if (b3.size() >= 4 && b3[0] == "PRIO")
                        text(std::string("THE MONTH'S PRIORITY: ") + SECTOR_SHORT[std::max(0, std::min(3, atoi(b3[1].c_str())))] + " material counts for a fifth more, until " + fmtDay(atoi(b3[2].c_str())) + " (set by " + b3[3] + ").", rgb(C_RED));
                    if (on.title == "Head" && on.faction != 2) {
                        text("As head of the side, set the month's priority line:", rgb(C_INK_FADED));
                        for (int k = 0; k < 4; k++) {
                            if (k) ImGui::SameLine();
                            ImGui::PushID(k);
                            if (uiBtn(SECTOR_SHORT[k])) onlineSend({"PRIORITY", std::to_string(k)}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; on.lastGaz = -99; });
                            ImGui::PopID();
                        }
                    }
                    ImGui::PushFont(F.uiBold); text("THIS MONTH, BY OFFICER", rgb(C_INK)); ImGui::PopFont();
                } else if (b2[0] == "OFF" && b2.size() >= 6) {
                    text(b2[1] + ": " + b2[2] + fstr(":  %s this month,  %s in all", b2[3].c_str(), b2[4].c_str()) + (b2[5] == "1" ? "  (gone)" : ""), rgb(b2[1] == on.user ? C_RED : C_INK));
                }
            }
            ImGui::Dummy(ImVec2(1, 8 * S));
            ImGui::PushFont(F.uiBold); text("EACH SIDE, THIS MONTH", rgb(C_INK)); ImGui::PopFont();
            for (auto& b2 : on.board) if (b2.size() >= 3 && b2[0] == "SIDE") text(b2[1] + ": " + b2[2] + (b2.size() > 3 ? "   (the whole war: " + b2[3] + ")" : ""), rgb(C_INK));
            ImGui::Dummy(ImVec2(1, 8 * S));
            ImGui::PushFont(F.uiBold); text("THE WAR", rgb(C_INK)); ImGui::PopFont();
            {
                int wd = onlineWorldDay();
                float pct = on.toDay > on.fromDay ? 100.f * (wd - on.fromDay) / (on.toDay - on.fromDay) : 0;
                text(fstr("War %d of this world: ", on.era) + fmtDay(wd) + fstr(", %.0f%% of the way from January 1955 to December 1991. ", pct)
                     + "When the Soviet Union ends, the side with the most to show for the war wins it, the result goes into the hall of fame, and the world begins again in 1955.", rgb(C_INK_FADED));
            }
            ImGui::Dummy(ImVec2(1, 8 * S));
            ImGui::PushFont(F.uiBold); text("THE HALL OF FAME", rgb(C_INK)); ImGui::PopFont();
            if (on.hall.empty()) text("No war has ended in this world yet.", rgb(C_INK_FADED));
            for (auto& h : on.hall) if (h.size() >= 6)
                text("War " + h[0] + ", won by the " + h[3] + ". " + h[4] + "." + (h[5].empty() ? "" : " Remembered: " + h[5] + ".") + (h.size() > 6 && !h[6].empty() ? " The service's best: " + h[6] + "." : ""), rgb(C_INK));
            ImGui::EndChild();
            docEnd();
            ImGui::EndGroup();
            return;
        }
        static const char* const CH[] = {"Everything", "World", "Faction", "Corporation", "Private"};
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4 * S, 6 * S));
        for (int i = 0; i < 5; i++) {
            if (i) ImGui::SameLine();
            std::string lab = std::string(CH[i]) + "##chan";
            if (on.chan == i ? uiPrimary(lab.c_str()) : uiBtn(lab.c_str())) on.chan = i;
            uiRec(std::string("chan:") + CH[i]);
        }
        ImGui::PopStyleVar();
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
            if (m[2] != on.user && m[2] != "server") {      // right-click a line to report it to the administrator
                ImGui::PushID(m[0].c_str());
                if (ImGui::BeginPopupContextItem("rep", ImGuiPopupFlags_MouseButtonRight)) {
                    ImGui::TextDisabled("Report this message to the administrator:");
                    for (const char* why : {"Abuse or harassment", "Spam or advertising", "Cheating", "Something else"})
                        if (ImGui::MenuItem(why)) onlineSend({"REPORT", m[0], why}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : std::string("Reported. The administrator will look at it."); });
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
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

// ============================================================================ the security service's desk
void App::ciRefresh() {
    on.lastCi = ImGui::GetTime();
    onlineSend({"CI_STATE"}, [this](const std::vector<std::string>& r) {
        if (r.size() < 6 || r[0] != "OK") return;
        on.wd = atoi(r[2].c_str()); on.expelled = atoi(r[3].c_str()); on.arrested = atoi(r[4].c_str()); on.turned = atoi(r[5].c_str());
        on.ciOff.clear(); on.ciTeams.clear(); on.ciSites.clear(); on.ciPersons.clear(); on.ciTargets.clear(); on.ciReports.clear();
        for (size_t i = 6; i < r.size(); i++) {
            auto f = net::splitSub(r[i]);
            if (f.empty()) continue;
            auto& dst = f[0] == "O" ? on.ciOff : f[0] == "T" ? on.ciTeams : f[0] == "S" ? on.ciSites : f[0] == "P" ? on.ciPersons : f[0] == "G" ? on.ciTargets : on.ciReports;
            dst.push_back(f);
        }
        if (on.ciSel.empty() && !on.ciOff.empty()) on.ciSel = on.ciOff[0][1];
    });
}

void App::ciScreen() {
    using namespace skin;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = vp->WorkPos, b = a + vp->WorkSize;
    float H = 70 * S;
    // ---- the top bar: who, where, when, and the score
    dl->AddRectFilledMultiColor(a, ImVec2(b.x, a.y + H), rgb(0x1B2230), rgb(0x1B2230), rgb(0x121722), rgb(0x121722));
    dl->AddLine(ImVec2(a.x, a.y + H), ImVec2(b.x, a.y + H), rgb(K_BRASS_LO), 1);
    std::string who = on.user + ": Security Service";
    dl->AddText(F.uiTitle, F.uiTitle->FontSize, a + ImVec2(20 * S, 12 * S), rgb(0xE8E2D0), who.c_str());
    std::string where = std::string(THEATRES[std::max(0, std::min(N_THEATRE - 1, on.theatre))].city) + "   \xC2\xB7   " + (on.wd > 0 ? fmtDay(on.wd) : std::string("...")) + "   \xC2\xB7   " + on.world;
    dl->AddText(F.uiSmall, F.uiSmall->FontSize, a + ImVec2(20 * S, 14 * S + F.uiTitle->FontSize), rgb(K_DIM), where.c_str());
    std::string score = fstr("Expelled %d     Agents arrested %d     Officers turned %d", on.expelled, on.arrested, on.turned);
    ImVec2 ss = F.uiMed->CalcTextSizeA(F.uiMed->FontSize, FLT_MAX, 0, score.c_str());
    dl->AddText(F.uiMed, F.uiMed->FontSize, ImVec2(b.x - ss.x - 150 * S, a.y + (H - ss.y) / 2), rgb(0xF2D58A), score.c_str());
    ImGui::SetCursorScreenPos(ImVec2(b.x - 130 * S, a.y + 18 * S));
    if (uiBtn("Sign out", ImVec2(110 * S, 34 * S))) { onlineDrop("signed out"); on.ciMode = false; on.inWorld = false; inGame = false; note.clear(); return; }
    // ---- the desk and the channels
    ImGui::SetCursorScreenPos(a + ImVec2(14 * S, H + 10 * S));
    ImGui::BeginChild("##cidesk", ImVec2(vp->WorkSize.x - 28 * S, vp->WorkSize.y - H - 22 * S), 0, ImGuiWindowFlags_NoBackground);
    if (ImGui::BeginTabBar("citabs")) {
        if (ImGui::BeginTabItem("Desk")) {
            ImVec2 avail = ImGui::GetContentRegionAvail();
            float c1 = std::floor(avail.x * 0.30f), c2 = std::floor(avail.x * 0.34f);
            auto text = [](const std::string& s, ImU32 c) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(c)); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(s.c_str()); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); };
            // the officers of the other side in this city, and the three teams
            if (docPanel("ciOff", ImVec2(c1, avail.y), C_CARD, 12, "Diplomats of interest", "click to open his file")) {
                for (auto& o : on.ciOff) {
                    if (o.size() < 10) continue;
                    int ev = atoi(o[4].c_str());
                    bool sel = on.ciSel == o[1];
                    ImGui::PushID(o[1].c_str());
                    if (ImGui::Selectable((o[1] + ": " + o[2] + (o[9] == "1" ? "  (OURS)" : "")).c_str(), sel)) on.ciSel = o[1];
                    uiRec("ci:" + o[1]);
                    ImVec2 p = ImGui::GetCursorScreenPos();
                    float w = ImGui::GetContentRegionAvail().x - 60 * S;
                    ImDrawList* wdl = ImGui::GetWindowDrawList();
                    wdl->AddRectFilled(p, p + ImVec2(w, 6 * S), rgb(C_RULE, 0.3f));
                    wdl->AddRectFilled(p, p + ImVec2(w * std::min(1.f, ev / 100.f), 6 * S), rgb(ev >= 100 ? 0xA8231B : ev >= 40 ? 0xC07A1E : 0x55504A));
                    wdl->AddText(F.uiSmall, F.uiSmall->FontSize, p + ImVec2(w + 6 * S, -5 * S), rgb(C_INK), fstr("%d/100", ev).c_str());
                    ImGui::Dummy(ImVec2(1, 12 * S));
                    ImGui::PopID();
                }
                if (on.ciOff.empty()) text("No officer of the other side is in the city yet.", rgb(C_INK_FADED));
                ImGui::Dummy(ImVec2(1, 8 * S));
                ImGui::PushFont(F.uiBold); text("YOUR TEAMS", rgb(C_INK)); ImGui::PopFont();
                for (auto& t : on.ciTeams) {
                    if (t.size() < 5) continue;
                    int day = atoi(t[2].c_str()), mask = atoi(t[4].c_str());
                    std::string what = day >= on.wd && !t[3].empty() ? "on " + t[3] + (day == on.wd ? " today" : " tomorrow") + " (" + (mask & 1 ? "M" : "") + (mask & 2 ? "A" : "") + (mask & 4 ? "E" : "") + ")" : "free";
                    text(fstr("Team %d: ", atoi(t[1].c_str()) + 1) + what, rgb(day >= on.wd && !t[3].empty() ? C_INK : C_INK_FADED));
                }
                ImGui::Dummy(ImVec2(1, 4 * S));
                for (int i = 0; i < 3; i++) { if (i) ImGui::SameLine(); ImGui::RadioButton(fstr("Team %d", i + 1).c_str(), &on.team, i); }
                bool m = on.teamMask & 1, f = on.teamMask & 2, e = on.teamMask & 4;
                ImGui::Checkbox("Morning", &m); ImGui::SameLine(); ImGui::Checkbox("Afternoon", &f); ImGui::SameLine(); ImGui::Checkbox("Evening", &e);
                on.teamMask = (m ? 1 : 0) | (f ? 2 : 0) | (e ? 4 : 0);
                ImGui::RadioButton("Today", &on.teamOff, 0); ImGui::SameLine(); ImGui::RadioButton("Tomorrow", &on.teamOff, 1);
                ImGui::BeginDisabled(on.ciSel.empty());
                if (uiBtn(("Put the team on " + (on.ciSel.empty() ? std::string("...") : on.ciSel)).c_str()))
                    onlineSend({"CI_ASSIGN", std::to_string(on.team), on.ciSel, std::to_string(on.teamMask), std::to_string(on.teamOff)}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; ciRefresh(); });
                ImGui::EndDisabled();
                text("A team sees what he does in those blocks, and whom he meets, if he does not lose it. A man under a team is careful; a man who thinks himself alone is not.", rgb(C_INK_FADED));
            }
            docEnd();
            ImGui::SameLine(0, 12 * S);
            // his file: what is known, and what can be done about it
            std::string hint2 = on.ciSel.empty() ? std::string("nobody selected") : on.ciSel;
            if (docPanel("ciFile", ImVec2(c2, avail.y), C_MANILA, 12, "His file", hint2.c_str())) {
                int ev = 0;
                bool ours = false;
                for (auto& o : on.ciOff) if (o.size() >= 10 && o[1] == on.ciSel) { ev = atoi(o[4].c_str()); ours = o[9] == "1"; text(o[1] + ", " + o[3] + ", " + o[2] + (o[5] == "1" ? ": about the city now" : ""), rgb(C_INK)); }
                text(fstr("Evidence: %d of the 100 the Foreign Office wants before it will expel a diplomat.", ev), rgb(ev >= 100 ? C_RED : C_INK));
                if (ours) text("HE IS OURS. What he knows reaches this desk; write to him on the private channel.", rgb(C_RED));
                ImGui::Dummy(ImVec2(1, 6 * S));
                ImGui::PushFont(F.uiBold); text("PLACES HE USES", rgb(C_INK)); ImGui::PopFont();
                int n = 0;
                for (auto& x : on.ciSites) if (x.size() >= 4 && x[1] == on.ciSel) {
                    n++;
                    ImGui::PushID(("s" + x[2]).c_str());
                    text(x[3], rgb(C_INK));
                    ImGui::SameLine();
                    if (uiBtn("Stake it out")) onlineSend({"CI_STAKE", on.ciSel, x[2]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; ciRefresh(); });
                    ImGui::PopID();
                }
                if (!n) text("None known yet. Put a team on him.", rgb(C_INK_FADED));
                ImGui::Dummy(ImVec2(1, 6 * S));
                ImGui::PushFont(F.uiBold); text("PEOPLE HE MEETS", rgb(C_INK)); ImGui::PopFont();
                n = 0;
                for (auto& x : on.ciPersons) if (x.size() >= 5 && x[1] == on.ciSel) {
                    n++;
                    ImGui::PushID(("p" + x[2]).c_str());
                    text(x[3], rgb(C_INK));
                    ImGui::SameLine();
                    ImGui::BeginDisabled(x[4] == "1");
                    if (uiBtn(x[4] == "1" ? "Under investigation" : "Investigate him")) onlineSend({"CI_INVESTIGATE", on.ciSel, x[2]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; ciRefresh(); });
                    ImGui::EndDisabled();
                    ImGui::PopID();
                }
                if (!n) text("Nobody identified yet.", rgb(C_INK_FADED));
                ImGui::Dummy(ImVec2(1, 10 * S));
                ImGui::BeginDisabled(on.ciSel.empty() || ours);
                if (uiBtn("Ask the Foreign Office to expel him")) onlineSend({"CI_EXPEL", on.ciSel}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : "Done. He has seven days."; ciRefresh(); });
                uiText("##pitch", on.pitchText, ImVec2(ImGui::GetContentRegionAvail().x, 0), false, "what you will say to him (or leave it to the desk)");
                if (uiBtn("Make him an approach")) onlineSend({"CI_PITCH", on.ciSel, on.pitchText}, [this](const std::vector<std::string>& r) { note = r.size() > 2 && r[0] == "ERR" ? r[2] : "The approach is made. He will answer in his own time."; ciRefresh(); });
                ImGui::EndDisabled();
                text("An approach needs 40 of evidence to talk about, and costs 20 of it. A man who says yes stays where he is, and works for you.", rgb(C_INK_FADED));
            }
            docEnd();
            ImGui::SameLine(0, 12 * S);
            // reports, and the men everybody is after
            ImGui::BeginGroup();
            float rw = ImGui::GetContentRegionAvail().x, gh = std::floor(avail.y * 0.36f);
            if (docPanel("ciTargets", ImVec2(rw, gh), C_CARD, 12, "Men everybody is after", "the world's targets")) {
                for (auto& t : on.ciTargets) {
                    if (t.size() < 6) continue;
                    ImGui::PushID(t[1].c_str());
                    text(t[2] + ", " + t[3] + ", " + t[4] + (t[5].empty() ? "" : ": recruited by somebody"), rgb(t[5].empty() ? C_INK : C_RED));
                    ImGui::SameLine();
                    if (uiBtn("Put a team on him")) onlineSend({"CI_WATCH", t[1]}, [this](const std::vector<std::string>& r) { if (r.size() > 2 && r[0] == "ERR") note = r[2]; ciRefresh(); });
                    ImGui::PopID();
                }
                if (on.ciTargets.empty()) text("None named yet.", rgb(C_INK_FADED));
            }
            docEnd();
            ImGui::Dummy(ImVec2(1, 8 * S));
            if (docPanel("ciReports", ImVec2(rw, avail.y - gh - 18 * S), C_TELETYPE, 12, "Reports", nullptr)) {
                ImGui::PushFont(F.small);
                for (auto& r : on.ciReports) {
                    if (r.size() < 3) continue;
                    time_t tt = (time_t)atoll(r[1].c_str());
                    char hm[16];
                    strftime(hm, sizeof hm, "%d %b %H:%M", localtime(&tt));
                    text(std::string(hm) + "  " + r[2], rgb(C_INK));
                }
                if (on.ciReports.empty()) text("Nothing yet. Put a team on somebody.", rgb(C_INK_FADED));
                ImGui::PopFont();
            }
            docEnd();
            ImGui::EndGroup();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Channels and officers")) { tabOnline(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();
}
