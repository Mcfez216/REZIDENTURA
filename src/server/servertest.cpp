// servertest - starts rezserver on a spare port with an empty data folder, connects two players to it over TCP,
// and checks accounts, saves, the calendar, presence, channels, corporations, factions and offline play.
//   servertest <path to rezserver>
#include "../net.h"
#include "../sim.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

static int fails = 0;
static void check(bool ok, const std::string& what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (!ok) fails++; }

struct Cli {
    net::Conn c;
    bool open(int port) {
        std::string e;
        for (int k = 0; k < 50; k++) {
            c = net::Conn();
            c.s = net::connectTo("127.0.0.1", port, e);
            std::vector<net::Sock> w;
            net::wait({}, {c.s}, 200, &w);
            if (!w.empty() && call({"PING"}).size() > 1) return true;
            net::closeSock(c.s);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return false;
    }
    std::vector<std::string> call(const std::vector<std::string>& req) {
        c.send(req);
        std::string l;
        for (int k = 0; k < 400; k++) {
            if (!c.pump()) return {};
            if (c.line(l)) return net::split(l);
            net::wait({c.s}, {}, 25);
        }
        return {};
    }
    void close() { net::closeSock(c.s); c = net::Conn(); }
};

int main(int argc, char** argv) {
    std::string server = argc > 1 ? argv[1] : "build/rezserver";
    namespace fs = std::filesystem;
    fs::path data = fs::temp_directory_path() / ("rezserver-test-" + net::randomHex(4));
    int port = 17000 + (int)(net::unixNow() % 2000);
    std::string cmd = server + " --port " + std::to_string(port) + " --data " + data.string() + " --tick 1 --lease 1 --name Testworld > " + (data.string() + ".log") + " 2>&1 &";
    fs::create_directories(data);
    if (system(cmd.c_str()) != 0) { printf("FAIL  could not start %s\n", server.c_str()); return 1; }
    net::startup();
    Cli a, b;
    check(a.open(port), "the server answers on its port");
    auto h = a.call({"HELLO", "test"});
    check(h.size() >= 9 && h[0] == "OK" && h[2] == "Testworld" && atoll(h[5].c_str()) > 0, "HELLO: the world, its city and the start of its calendar");
    int64_t worldStart = h.size() > 5 ? atoll(h[5].c_str()) : 0;
    check(a.call({"REGISTER", "Sokolov", "secret1", "0"})[0] == "OK", "a KGB officer registers");
    check(a.call({"REGISTER", "Sokolov", "other", "0"})[0] == "ERR", "a name can be registered only once");
    check(b.open(port), "a second player connects");
    check(b.call({"REGISTER", "Volkov", "secret2", "1"})[0] == "OK", "a GRU officer registers");
    Cli c;
    check(c.open(port) && c.call({"REGISTER", "Sharp", "secret3", "2"})[0] == "OK", "a security service officer registers");
    check(c.call({"REGISTER", "Fischer", "secret4", "3"})[0] == "ERR", "the friends are not open yet");
    // a career, on the world's calendar, kept on the server
    Sim s;
    Sim::CareerOpts o; o.start = TH_LONDON;
    s.newCareer(7, "Sokolov", o);
    s.g.wantRealtime = true;
    s.startRealtime(net::unixNow());
    s.g.rtStart = worldStart; s.g.rtMin0 = (int64_t)s.g.day * 1440 + 8 * 60;      // the world's calendar
    auto g0 = a.call({"GETSAVE"});
    check(g0.size() >= 3 && g0[2] == "0", "a new player has no career on the server yet");
    auto p1 = a.call({"PUTSAVE", "0", net::base64(s.save())});
    check(p1.size() >= 3 && p1[0] == "OK" && p1[2] == "1", "the career is uploaded (version 1)");
    check(a.call({"PUTSAVE", "0", net::base64(s.save())})[2] == "stale", "an upload from an old version is refused");
    // presence, channels
    check(a.call({"PRESENCE", "1", std::to_string(s.g.day), "10", "8", "3", "Captain", "Sokolov"})[0] == "OK", "presence is reported");
    b.call({"PRESENCE", "1", std::to_string(s.g.day), "4", "4", "1", "Major", "Volkov"});      // he is in London too
    auto who = b.call({"WHO"});
    bool seen = false;
    for (size_t i = 2; i < who.size(); i++) { auto r = net::splitSub(who[i]); if (r.size() > 8 && r[0] == "Sokolov" && r[7] == "10" && r[4] == "1") seen = true; }
    check(seen, "the other player sees him on line, and where he is");
    a.call({"PRESENCE", "2", std::to_string(s.g.day), "10", "8", "3", "Captain", "Sokolov"});     // and now in Vienna
    who = b.call({"WHO"});
    bool hidden = true;
    for (size_t i = 2; i < who.size(); i++) { auto r = net::splitSub(who[i]); if (r.size() > 8 && r[0] == "Sokolov" && r[7] != "-1") hidden = false; }
    check(hidden, "a man in another city is not shown on your grid");
    a.call({"PRESENCE", "1", std::to_string(s.g.day), "10", "8", "3", "Captain", "Sokolov"});
    a.call({"SAY", "world", "Good evening, London."});
    a.call({"SAY", "faction", "For the rezidentura only."});
    a.call({"SAY", "to:Volkov", "A word in private, neighbour."});
    auto mb = b.call({"MSGS", "0"});
    std::string all;
    for (size_t i = 3; i < mb.size(); i++) all += mb[i] + "\n";
    check(all.find("Good evening") != std::string::npos, "the world channel reaches everybody");
    check(all.find("rezidentura only") == std::string::npos, "a faction channel does not reach the other faction");
    check(all.find("A word in private") != std::string::npos, "a private cable reaches its man");
    // factions and corporations
    auto la = a.call({"LOGIN", "Sokolov", "secret1"});
    check(la.size() > 4 && la[4] == "Head", "the first officer of a faction is its head");
    check(a.call({"APPOINT", "Volkov", "Rezident"})[0] == "ERR", "the head of one faction cannot give posts in another");
    check(b.call({"CORP", "CREATE", "Baltic Timber Ltd", "Imports, exports, and no questions"})[0] == "OK", "a corporation is founded");
    check(b.call({"CORP", "INVITE", "Sokolov"})[0] == "OK", "its owner invites a member");
    check(a.call({"CORP", "JOIN", "Baltic Timber Ltd"})[0] == "OK", "the invitation is accepted");
    auto cs = a.call({"CORPS"});
    check(cs.size() > 2 && cs[2].find("Sokolov") != std::string::npos, "the corporation lists its members");
    check(a.call({"LOGIN", "Sokolov", "wrong"})[0] == "ERR", "a wrong password is refused");
    // the server plays on for a player who is away: put his calendar three real days back, and leave
    s.g.rtStart = net::unixNow() - 3 * 86400;
    auto p2 = a.call({"PUTSAVE", "1", net::base64(s.save())});
    check(p2.size() > 2 && p2[2] == "2", "a second upload (version 2)");
    int day0 = s.g.day;
    a.close();
    int ver = 2;
    for (int k = 0; k < 60 && ver == 2; k++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        auto w = b.call({"WHO"});
        (void)w;
        Cli c;
        if (k % 8 == 7 && c.open(port)) { c.call({"LOGIN", "Sokolov", "secret1"}); auto gg = c.call({"GETSAVE"}); if (gg.size() > 3) ver = atoi(gg[2].c_str()); if (ver > 2) { Sim t; t.load(net::unbase64(gg[3])); check(t.g.day >= day0 + 20, "while he was away the server played his career on (" + std::to_string(t.g.day - day0) + " days)"); } c.close(); }
    }
    check(ver > 2, "the server's version of the career moved on");
    // ---- phase 3: the security service, double agents, contested targets
    // Sokolov is back, playing his career in his game; a colleague of his joins the rezidentura
    Cli a2;
    check(a2.open(port) && a2.call({"LOGIN", "Sokolov", "secret1"})[0] == "OK", "Sokolov signs in again");
    auto gg = a2.call({"GETSAVE"});
    Sim me;
    check(gg.size() > 3 && me.load(net::unbase64(gg[3])), "and takes up the server's copy of his career");
    int ver2 = atoi(gg[2].c_str());
    {   // (the test sent his calendar ahead to make the server play on for him; a fresh career puts him back on the world's)
        Sim fresh;
        Sim::CareerOpts fo; fo.start = TH_LONDON;
        fresh.newCareer(8, "Sokolov", fo);
        fresh.g.wantRealtime = true;
        fresh.startRealtime(net::unixNow());
        fresh.g.rtStart = worldStart; fresh.g.rtMin0 = (int64_t)fresh.g.postStart * 1440 + 8 * 60;
        int au = 0;
        fresh.catchUp(net::unixNow(), true, false, false, au);
        fresh.g.extSeq = me.g.extSeq;
        me = fresh;
    }
    int64_t seenSeq = me.g.extSeq;
    auto applyEvents = [&](Cli& cl, Sim& sm) {
        auto ev = cl.call({"EVENTS", std::to_string(sm.g.extSeq)});
        int n = 0;
        for (size_t i = 2; i < ev.size(); i++) {
            auto f = net::splitSub(ev[i]);
            if (f.empty()) continue;
            int64_t seq = atoll(f[0].c_str());
            sm.applyExternal(seq, std::vector<std::string>(f.begin() + 1, f.end()));
            n++;
        }
        return n;
    };
    auto upload = [&](Cli& cl, Sim& sm, int& v) { auto r = cl.call({"PUTSAVE", std::to_string(v), net::base64(sm.save())}); if (r.size() > 2 && r[0] == "OK") v = atoi(r[2].c_str()); return r.size() > 2 && r[0] == "OK"; };
    check(upload(a2, me, ver2), "his career goes up again");
    // the world's targets reach him
    for (int k = 0; k < 40; k++) { std::this_thread::sleep_for(std::chrono::milliseconds(300)); if (applyEvents(a2, me) > 0) break; }
    int targetsIn = 0;
    for (auto& p : me.g.persons) if (!p.worldKey.empty()) targetsIn++;
    check(targetsIn >= 1, fstr("the world's targets are in his contacts (%d)", targetsIn));
    (void)seenSeq;
    // the security service puts a team on him for today, all day
    auto st = c.call({"CI_STATE"});
    check(st.size() > 5 && st[0] == "OK", "the security service's desk answers");
    int wd = st.size() > 2 ? atoi(st[2].c_str()) : 0;
    check(wd == me.g.day, fstr("the desk and the officer are on the same day of the world's calendar (%d / %d)", wd, me.g.day));
    check(c.call({"CI_ASSIGN", "0", "Sokolov", "7", "0"})[0] == "OK", "a team is put on Sokolov for the whole day");
    check(a2.call({"CI_ASSIGN", "0", "Volkov", "7", "0"})[0] == "ERR", "an officer of the KGB has no teams");
    applyEvents(a2, me);
    check(me.extCovered(0) && me.extCovered(2), "his career knows a team is on him today");
    // he goes to case one of his sites, and to a lunch: the team sees both
    Site* s0 = nullptr;
    for (auto& x : me.g.sites) if (!x.retired && x.type == ST_DROP) { s0 = &x; break; }
    Person* lunch = nullptr;
    for (auto& p : me.g.persons) if (p.live() && p.stage != AGENT) { lunch = &p; break; }
    if (s0) { Order o; o.type = O_CASE; o.site = s0->id; o.policy = 2; me.setOrder(me.g.day, 0, o); }
    if (lunch) { Order o; o.type = O_MEET_OVERT; o.person = lunch->id; me.setOrder(me.g.day, 1, o); }
    me.g.realtime = false;                        // play the day out here, at once
    me.endDay();
    me.g.realtime = true;
    check(!me.g.ciSeen.empty(), fstr("the team's observations are kept in his career (%d)", (int)me.g.ciSeen.size()));
    check(upload(a2, me, ver2), "his career goes up with them");
    st = c.call({"CI_STATE"});
    std::string sts;
    for (auto& x : st) sts += x + "\n";
    check(sts.find("Sokolov walked slowly past") != std::string::npos || sts.find("Sokolov lunched in the open") != std::string::npos, "the security officer reads what his team saw");
    int ev = 0;
    for (size_t i = 6; i < st.size(); i++) { auto f = net::splitSub(st[i]); if (f.size() > 4 && f[0] == "O" && f[1] == "Sokolov") ev = atoi(f[4].c_str()); }
    check(ev > 0, fstr("and the evidence against Sokolov grows (%d)", ev));
    bool siteKnown = false;
    int siteId = -1;
    for (size_t i = 6; i < st.size(); i++) { auto f = net::splitSub(st[i]); if (f.size() > 3 && f[0] == "S" && f[1] == "Sokolov") { siteKnown = true; siteId = atoi(f[2].c_str()); } }
    check(siteKnown, "one of his sites is now known to the security service");
    if (siteId >= 0) {
        check(c.call({"CI_STAKE", "Sokolov", std::to_string(siteId)})[0] == "OK", "the site is staked out");
        applyEvents(a2, me);
        Site* ss = me.site(siteId);
        check(ss && ss->staked, "and in his career the site is watched");
    }
    check(c.call({"CI_EXPEL", "Sokolov"})[0] == "ERR", "too little evidence to expel him yet");
    check(c.call({"CI_PITCH", "Sokolov", "We know about the park bench."})[0] == (ev >= 40 ? "OK" : "ERR"), "an approach needs evidence to talk about");
    if (ev < 40) {                                // give the desk more to go on: more watched days, casing his other sites
        c.call({"CI_ASSIGN", "1", "Sokolov", "7", "0"});
        for (int k = 0; k < 8; k++) {
            applyEvents(a2, me);
            Site* sx = nullptr;
            for (auto& x : me.g.sites) if (!x.retired && !x.staked) { sx = &x; break; }
            if (sx) { Order o; o.type = O_CASE; o.site = sx->id; o.policy = 2; me.setOrder(me.g.day, 0, o); me.setOrder(me.g.day, 1, o); }
            me.g.extCover[me.g.day] = "7|60|Sharp";
            me.g.realtime = false; me.endDay(); me.g.realtime = true;
            upload(a2, me, ver2);
            auto s2 = c.call({"CI_STATE"});
            int e2 = 0;
            for (size_t i = 6; i < s2.size(); i++) { auto f = net::splitSub(s2[i]); if (f.size() > 4 && f[0] == "O" && f[1] == "Sokolov") e2 = atoi(f[4].c_str()); }
            if (e2 >= 40) break;
        }
        check(c.call({"CI_PITCH", "Sokolov", "We know about the park bench."})[0] == "OK", "with more evidence, the approach is made");
    }
    applyEvents(a2, me);
    bool asked = false;
    for (auto& d : me.g.decisions) if (d.kind == DK_PLAYER_PITCH) { asked = true; me.decide(d.id, 0); break; }
    check(asked && me.g.turned, "the approach reaches him as a decision, and he says yes");
    check(upload(a2, me, ver2), "his answer goes up");
    st = c.call({"CI_STATE"});
    bool ours = false;
    for (size_t i = 6; i < st.size(); i++) { auto f = net::splitSub(st[i]); if (f.size() > 9 && f[0] == "O" && f[1] == "Sokolov" && f[9] == "1") ours = true; }
    check(ours, "Sokolov is now the security service's man");
    int known = 0;
    for (size_t i = 6; i < st.size(); i++) { auto f = net::splitSub(st[i]); if (f.size() > 3 && f[0] == "P" && f[1] == "Sokolov" && f[3].find(':') != std::string::npos) known++; }
    check(known >= 1, fstr("and his agents are passed on to his handler (%d)", known));
    // his own side finds him out
    Cli k;
    check(k.open(port) && k.call({"REGISTER", "Gromov", "secret5", "0"})[0] == "OK", "a colleague joins the rezidentura");
    check(k.call({"DENOUNCE", "Sokolov"})[0] == "OK", "and reports him to Directorate K");
    applyEvents(a2, me);
    check(me.g.phase == PH_OVER && me.g.overTitle == "LEFORTOVO", "Directorate K acts: Sokolov's career ends in Lefortovo");
    auto ke = k.call({"EVENTS", "0"});
    bool commended = false;
    for (size_t i = 2; i < ke.size(); i++) if (ke[i].find("STANDING") != std::string::npos && ke[i].find("confirms") != std::string::npos) commended = true;
    check(commended, "and his colleague is commended");
    // the world's targets: Volkov recruits one first, and the others lose him
    auto tg = b.call({"TARGETS"});
    check(tg.size() > 2, "the world's targets are listed");
    // ---- the social side: cover between colleagues, a file handed over, the station safe, the gazette, the plan
    auto freshCareer = [&](const std::string& name, uint64_t seed) {
        Sim f; Sim::CareerOpts fo; fo.start = TH_LONDON;
        f.newCareer(seed, name, fo);
        f.g.wantRealtime = true;
        f.startRealtime(net::unixNow());
        f.g.rtStart = worldStart; f.g.rtMin0 = (int64_t)f.g.postStart * 1440 + 8 * 60;
        int au = 0; f.catchUp(net::unixNow(), true, false, false, au);
        return f;
    };
    Cli iv, pe;
    check(iv.open(port) && iv.call({"REGISTER", "Ivanov", "secret6", "0"})[0] == "OK" && pe.open(port) && pe.call({"REGISTER", "Petrov", "secret7", "0"})[0] == "OK", "two more officers of the rezidentura");
    Sim ivs = freshCareer("Ivanov", 31), pes = freshCareer("Petrov", 32);
    int ivv = 0, pev = 0;
    check(upload(iv, ivs, ivv) && upload(pe, pes, pev), "both careers are on the server");
    iv.call({"PRESENCE", std::to_string(ivs.g.theatre), std::to_string(ivs.g.day), "5", "5", "1", "Captain", "Ivanov"});
    pe.call({"PRESENCE", std::to_string(pes.g.theatre), std::to_string(pes.g.day), "6", "6", "1", "Captain", "Petrov"});
    auto fv = iv.call({"FAVOUR_CS", "Petrov", std::to_string(ivs.g.day + 1), "4"});
    check(fv.size() > 2 && fv[0] == "OK", "Ivanov asks Petrov to cover him tomorrow evening, and Petrov's standing order says yes");
    applyEvents(iv, ivs); applyEvents(pe, pes);
    bool helped = ivs.g.extHelp.count(ivs.g.day + 1) > 0;
    check(helped, "Ivanov's career knows Petrov will be behind him");
    check(pe.call({"SETHELP", "0"})[0] == "OK" && iv.call({"FAVOUR_CS", "Petrov", std::to_string(ivs.g.day + 2), "4"})[0] == "ERR", "an officer who does not cover colleagues says no");
    Person* gift = nullptr;
    for (auto& p : ivs.g.persons) if (p.live() && p.stage != AGENT) { gift = &p; break; }
    std::string giftName = gift ? gift->name : "";
    if (gift) {
        auto bytes = ivs.exportPerson(gift->id, "Petrov");
        check(!bytes.empty() && iv.call({"GIVE", "Petrov", net::base64(bytes)})[0] == "OK", "Ivanov hands a contact to Petrov");
        applyEvents(pe, pes);
        bool has = false;
        for (auto& p : pes.g.persons) if (p.name == giftName && p.live()) has = true;
        check(has, "and Petrov has him, file and all");
    }
    // Ivanov's tour ends: his agents go into the safe, and the next officer of his side here takes them over
    int agentsLeft = 0;
    for (auto& p : ivs.g.persons) if (p.stage == AGENT) agentsLeft++;
    ivs.g.phase = PH_INTERLUDE;
    check(upload(iv, ivs, ivv), "Ivanov's tour is over");
    int got = 0;
    for (int k = 0; k < 40 && got == 0; k++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        applyEvents(pe, pes);
        for (auto& p : pes.g.persons) for (auto& f : p.file) if (f.find("station safe") != std::string::npos) got++;
    }
    check(agentsLeft == 0 || got > 0, fstr("Petrov takes over what Ivanov left in the station safe (%d of %d)", got, agentsLeft));
    auto gz = pe.call({"GAZETTE"});
    std::string gzs;
    for (auto& x : gz) gzs += x + "\n";
    check(gzs.find("Ivanov's tour in London is over") != std::string::npos, "the faction's bulletin says so");
    auto bd = pe.call({"BOARD"});
    check(bd.size() > 3 && bd[2].rfind("PLAN", 0) == 0, "the honour board and the month's plan are kept");
    iv.close(); pe.close();
    a2.close(); c.close(); k.close();
    b.close();
    std::string kill = "pkill -f 'rezserver --port " + std::to_string(port) + "'";
    if (system(kill.c_str()) != 0) {}
    std::error_code ec;
    fs::remove_all(data, ec);
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
