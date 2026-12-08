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
#include <map>
#include <set>
#include <fstream>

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
    bool openWs(int port) {                                   // as the game does through a Cloudflare Tunnel
        std::string e;
        c = net::Conn();
        c.s = net::connectTo("127.0.0.1", port, e);
        std::vector<net::Sock> w;
        net::wait({}, {c.s}, 2000, &w);
        if (w.empty()) return false;
        c.startWs("play.example.org", "/");
        return call({"PING"}).size() > 1 && c.isWs();
    }
    void close() { net::closeSock(c.s); c = net::Conn(); }
};

int main(int argc, char** argv) {
    std::string server = argc > 1 ? argv[1] : "build/rezserver";
    namespace fs = std::filesystem;
    fs::path data = fs::temp_directory_path() / ("rezserver-test-" + net::randomHex(4));
    int port = 17000 + (int)(net::unixNow() % 2000);
    std::string cmd = server + " --port " + std::to_string(port) + " --data " + data.string() + " --tick 1 --lease 1 --bots 0 --name Testworld > " + (data.string() + ".log") + " 2>&1 &";
    fs::create_directories(data);
    if (system(cmd.c_str()) != 0) { printf("FAIL  could not start %s\n", server.c_str()); return 1; }
    net::startup();
    Cli a, b;
    check(a.open(port), "the server answers on its port");
    auto h = a.call({"HELLO", "test"});
    check(h.size() >= 11 && h[0] == "OK" && h[2] == "Testworld" && atoll(h[4].c_str()) > 0, "HELLO: the world, which war, and the start of its calendar");
    int64_t worldStart = h.size() > 4 ? atoll(h[4].c_str()) : 0;
    int fromDay = h.size() > 8 ? atoi(h[8].c_str()) : 0, wday = h.size() > 10 ? atoi(h[10].c_str()) : 0;
    check(dateOf(fromDay).y == 1955 && dateOf(wday).y == 1955, "the world's calendar begins in January 1955 (" + fmtDay(wday) + ")");
    std::map<std::string, std::string> pw;
    auto reg = [&](Cli& cl, const std::string& name, int fac, int city = TH_LONDON, const std::string& email = "") {
        auto r = cl.call({"REGISTER", name, email.empty() ? name + "@example.org" : email, "1", std::to_string(fac), std::to_string(city)});
        if (r.size() > 8 && r[0] == "OK") { pw[name] = r[8]; return true; }
        return false;
    };
    check(reg(a, "Sokolov", 0), "a KGB officer registers");
    check(pw["Sokolov"].size() >= 15, "the server makes his password (" + pw["Sokolov"] + ")");
    check(!reg(a, "Sokolov", 0), "a name can be registered only once");
    check(!reg(a, "Nomail", 0, TH_LONDON, "not-an-address"), "an e-mail address is needed");
    check(b.open(port), "a second player connects");
    check(reg(b, "Volkov", 1), "a GRU officer registers");
    Cli c;
    check(c.open(port) && reg(c, "Sharp", 2), "a security service officer registers, with a desk in London");
    {   // the friends (the Stasi's HVA) are open
        Cli fr;
        check(fr.open(port) && reg(fr, "Fischer", 3, TH_BONN), "an officer of the friends (Stasi) joins, in Bonn");
        fr.close();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));     // (the server writes its files once a second)
    {
        std::ifstream mf(data / "mailing.tsv");
        std::string ml((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
        std::ifstream af(data / "accounts.tsv");
        std::string al((std::istreambuf_iterator<char>(af)), std::istreambuf_iterator<char>());
        check(ml.find("sokolov@example.org") != std::string::npos && ml.find("Sokolov\t") == std::string::npos, "the address goes on the mailing list, without his name");
        check(al.find("example.org") == std::string::npos && al.find(pw["Sokolov"]) == std::string::npos && al.find("i2$") != std::string::npos, "the accounts file holds neither addresses nor passwords, only iterated hashes");
    }
    // a career, on the world's calendar, kept on the server - begun 25 days back, so that the server has days to play
    auto worldSim = [&](const std::string& name, uint64_t seed, int back) {
        Sim f; Sim::CareerOpts fo; fo.start = TH_LONDON; fo.worldDay = wday - back; fo.worldEnd = dayOf(1991, 12, 25);
        f.newCareer(seed, name, fo);
        f.g.wantRealtime = true;
        f.startRealtime(net::unixNow());
        f.g.rtStart = worldStart; f.g.rtMin0 = (int64_t)fromDay * 1440 + 8 * 60;
        return f;
    };
    Sim s = worldSim("Sokolov", 7, 0);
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
    auto la = a.call({"LOGIN", "Sokolov", pw["Sokolov"]});
    check(la.size() > 4 && la[4] == "Head", "the first officer of a faction is its head, and signs in with the password he was given");
    check(a.call({"APPOINT", "Volkov", "Rezident"})[0] == "ERR", "the head of one faction cannot give posts in another");
    check(b.call({"CORP", "CREATE", "Baltic Timber Ltd", "Imports, exports, and no questions"})[0] == "OK", "a corporation is founded");
    check(b.call({"CORP", "INVITE", "Sokolov"})[0] == "OK", "its owner invites a member");
    check(a.call({"CORP", "JOIN", "Baltic Timber Ltd"})[0] == "OK", "the invitation is accepted");
    auto cs = a.call({"CORPS"});
    check(cs.size() > 2 && cs[2].find("Sokolov") != std::string::npos, "the corporation lists its members");
    check(a.call({"LOGIN", "Sokolov", "wrong"})[0] == "ERR", "a wrong password is refused");
    {
        // the daily challenge: the best score of each officer is kept and the board ranks them
        std::string dd = std::to_string(net::unixNow() / 86400);
        check(a.call({"CHAL", dd, "61"})[0] == "OK" && a.call({"CHAL", dd, "40"})[2] == "61", "a challenge score is kept, and a worse one does not replace it");
        check(b.call({"CHAL", dd, "77"})[0] == "OK", "a second officer plays the same challenge");
        check(a.call({"CHAL", "1000", "50"})[0] == "ERR", "an old day's challenge is refused");
        auto ct = a.call({"CHALTOP", dd});
        check(ct.size() == 4 && ct[2].rfind("Volkov", 0) == 0 && ct[3].rfind("Sokolov", 0) == 0, "the board ranks the day's officers, best first");
        std::string wk = std::to_string(1000000 + (net::unixNow() / 86400 + 3) / 7);
        check(a.call({"CHAL", wk, "55"})[0] == "OK" && b.call({"CHAL", wk, "35"})[0] == "OK", "the weekly challenge keeps its own scores");
        check(a.call({"CHAL", std::to_string(1000000 + 10), "50"})[0] == "ERR", "an old week's challenge is refused");
        auto wt = a.call({"CHALTOP", wk});
        check(wt.size() == 4 && wt[2].rfind("Sokolov", 0) == 0, "the weekly board is its own, best first");
    }
    Sim old = s;
    old.g.rtStart = worldStart - 3600;
    auto po = a.call({"PUTSAVE", "1", net::base64(old.save())});
    check(po.size() > 2 && po[2] == "oldworld", "a career from another war is refused");
    // the server plays on for a player who is away: a career begun 25 days back, and he leaves
    s = worldSim("Sokolov", 7, 25);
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
        if (k % 8 == 7 && c.open(port)) { c.call({"LOGIN", "Sokolov", pw["Sokolov"]}); auto gg = c.call({"GETSAVE"}); if (gg.size() > 3) ver = atoi(gg[2].c_str()); if (ver > 2) { Sim t; t.load(net::unbase64(gg[3])); check(t.g.day >= day0 + 20, "while he was away the server played his career on (" + std::to_string(t.g.day - day0) + " days)"); } c.close(); }
    }
    check(ver > 2, "the server's version of the career moved on");
    // ---- through a web proxy: the same conversation inside WebSocket messages
    {
        Cli w;
        check(w.openWs(port), "a game connects as a WebSocket, as it does through a Cloudflare Tunnel");
        auto hw = w.call({"HELLO", "test"});
        check(hw.size() > 4 && hw[2] == "Testworld", "and the server answers inside WebSocket messages");
        check(reg(w, "Webber", 0), "an officer registers over the WebSocket");
        Sim ws = worldSim("Webber", 77, 0);
        ws.g.realtime = false;
        for (int k = 0; k < 400 && ws.g.phase == PH_PLAY; k++) { ws.g.decisions.clear(); ws.endDay(); }     // a fuller save: more than 64 KB once encoded
        ws.g.realtime = true;
        std::string enc = net::base64(ws.save());
        auto pw2 = w.call({"PUTSAVE", "0", enc});
        check(pw2.size() > 2 && pw2[0] == "OK", fstr("a career of %d KB goes up in one message", (int)(enc.size() / 1024)));
        auto gw = w.call({"GETSAVE"});
        check(gw.size() > 3 && gw[3] == enc, "and comes back down intact");
        w.close();
        // a browser that wanders to the address gets a page, not a hang
        std::string e;
        net::Conn h; h.s = net::connectTo("127.0.0.1", port, e);
        std::vector<net::Sock> hw2; net::wait({}, {h.s}, 2000, &hw2);
        h.out = "GET / HTTP/1.1\r\nHost: play.example.org\r\n\r\n";
        std::string got;
        for (int k = 0; k < 80 && got.find("Rezidentura") == std::string::npos; k++) { h.pump(); got += h.in; h.in.clear(); net::wait({h.s}, {}, 25); }
        check(got.find("200 OK") != std::string::npos && got.find("Rezidentura world server") != std::string::npos, "a plain web request gets a page saying what this is");
        net::closeSock(h.s);
    }
    // ---- encrypted, as through Cloudflare on port 443: a TLS proxy of our own in front of the server (needs python3 and openssl)
    if (system("which openssl > /dev/null 2>&1 && which python3 > /dev/null 2>&1") == 0) {
        fs::path td = data / "tls";
        fs::create_directories(td);
        std::string q = "cd '" + td.string() + "' && openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 2 -subj /CN=TestCA > /dev/null 2>&1"
                        " && openssl req -newkey rsa:2048 -nodes -keyout srv.key -out srv.csr -subj /CN=localhost > /dev/null 2>&1"
                        " && printf 'subjectAltName=DNS:localhost' > ext.txt"
                        " && openssl x509 -req -in srv.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out srv.pem -days 2 -extfile ext.txt > /dev/null 2>&1";
        bool certs = system(q.c_str()) == 0;
        int tp = port + 3;
        std::string py = "import socket,ssl,threading\nctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain('" + (td / "srv.pem").string() + "','" + (td / "srv.key").string() + "')\n"
            "s=socket.socket();s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('127.0.0.1'," + std::to_string(tp) + "));s.listen(8)\n"
            "def pipe(a,b):\n try:\n  while True:\n   d=a.recv(65536)\n   if not d: break\n   b.sendall(d)\n except Exception: pass\n try: b.close()\n except Exception: pass\n"
            "while True:\n c,_=s.accept()\n try: t=ctx.wrap_socket(c,server_side=True)\n except Exception: c.close(); continue\n u=socket.create_connection(('127.0.0.1'," + std::to_string(port) + "))\n"
            " threading.Thread(target=pipe,args=(t,u),daemon=True).start();threading.Thread(target=pipe,args=(u,t),daemon=True).start()\n";
        { std::ofstream pf(td / "tlsproxy.py"); pf << py; }
        if (certs && system(("python3 '" + (td / "tlsproxy.py").string() + "' > /dev/null 2>&1 &").c_str()) == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            setenv("REZ_TLS_CA", (td / "ca.pem").string().c_str(), 1);
            auto openTls = [&](Cli& cl, const std::string& name) {
                std::string e;
                cl.c = net::Conn();
                cl.c.s = net::connectTo("127.0.0.1", tp, e);
                std::vector<net::Sock> w; net::wait({}, {cl.c.s}, 2000, &w);
                if (w.empty() || !cl.c.startTls(name)) return false;
                cl.c.startWs(name, "/");
                return true;
            };
            Cli t1;
            bool up = openTls(t1, "localhost");
            auto th = up ? t1.call({"HELLO", "test"}) : std::vector<std::string>{};
            check(th.size() > 4 && th[2] == "Testworld" && t1.c.isWs() && t1.c.tls && t1.c.tls->ready(), "the game reaches the world encrypted (wss://), its certificate checked");
            check(reg(t1, "Cipher", 0), "and signs up through it");
            t1.close();
            Cli t2;
            bool up2 = openTls(t2, "not-the-right-name.org");
            auto bad = up2 ? t2.call({"PING"}) : std::vector<std::string>{};
            check(bad.empty() && t2.c.why.find("certificate") != std::string::npos, "a certificate for another name is refused (" + t2.c.why + ")");
            t2.close();
            if (system("pkill -f tlsproxy.py") != 0) {}
        } else check(false, "the test's TLS proxy started");
    }
    // ---- phase 3: the security service, double agents, contested targets
    // Sokolov is back, playing his career in his game; a colleague of his joins the rezidentura
    Cli a2;
    check(a2.open(port) && a2.call({"LOGIN", "Sokolov", pw["Sokolov"]})[0] == "OK", "Sokolov signs in again");
    auto gg = a2.call({"GETSAVE"});
    Sim me;
    check(gg.size() > 3 && me.load(net::unbase64(gg[3])), "and takes up the server's copy of his career");
    int ver2 = atoi(gg[2].c_str());
    {   // (a fresh career puts him on today's date)
        Sim fresh = worldSim("Sokolov", 8, 0);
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
            while (!me.g.decisions.empty()) me.decide(me.g.decisions[0].id, me.defaultOption(me.g.decisions[0]));   // (his first case, a watcher: answered as his standing orders say)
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
    check(k.open(port) && reg(k, "Gromov", 0), "a colleague joins the rezidentura");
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
    auto freshCareer = [&](const std::string& name, uint64_t seed) { Sim f = worldSim(name, seed, 0); int au = 0; f.catchUp(net::unixNow(), true, false, false, au); return f; };
    Cli iv, pe;
    check(iv.open(port) && reg(iv, "Ivanov", 0) && pe.open(port) && reg(pe, "Petrov", 0), "two more officers of the rezidentura");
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
    // ---- the noticeboard, the side's priority, a corporation's treasury, a joint operation
    {
        check(iv.call({"NOTE", "The bench in Holland Park is burned. Use the church."})[0] == "OK", "a note is pinned up on the station noticeboard");
        auto nb = pe.call({"NOTES"});
        check(nb.size() > 2 && nb[2].find("Holland Park") != std::string::npos, "and a colleague of the side in the city reads it");
        check(b.call({"NOTES"}).size() == 2, "the other side does not");
        check(iv.call({"PRIORITY", "1"})[0] == "ERR", "only the head of a side sets its priority");
        Cli hd;
        check(hd.open(port) && hd.call({"LOGIN", "Sokolov", pw["Sokolov"]})[0] == "OK" && hd.call({"PRIORITY", "1"})[0] == "OK", "the head of the side makes the military line the month's priority");
        applyEvents(pe, pes);
        check(pes.g.extPriority == 1 && pes.g.extPriorityUntil > pes.g.day, "and every career of the side has it");
        hd.close();
        // a corporation's treasury
        Sim jvs = freshCareer("Ivanov", 41);
        int jv = ivv;
        check(upload(iv, jvs, jv), "Ivanov begins a new tour");
        ivv = jv;
        check(iv.call({"CORP", "CREATE", "Thursday Club", "Bridge and whist"})[0] == "OK" && iv.call({"CORP", "INVITE", "Petrov"})[0] == "OK" && pe.call({"CORP", "JOIN", "Thursday Club"})[0] == "OK", "a corporation of two");
        int f0 = jvs.g.funds;
        check(jvs.spendOwnFunds(100, "To the treasury") && jvs.g.funds == f0 - 100, "money comes out of a safe");
        auto dp = iv.call({"CORP", "DEPOSIT", "100"});
        check(dp.size() > 2 && dp[0] == "OK" && atof(dp[2].c_str()) > 50, "and goes into the treasury (" + (dp.size() > 2 ? dp[2] : std::string("?")) + " roubles)");
        check(pe.call({"CORP", "PAY", "Ivanov", "10"})[0] == "ERR", "only the owner pays out");
        auto pay = iv.call({"CORP", "PAY", "Petrov", "40"});
        check(pay.size() > 2 && pay[0] == "OK", "the owner pays a member");
        int pf0 = pes.g.funds;
        applyEvents(pe, pes);
        check(pes.g.funds > pf0, fstr("and it arrives in his safe (%d)", pes.g.funds - pf0));
        // a joint operation
        Person* tgt = nullptr;
        for (auto& p : jvs.g.persons) if (p.live() && p.stage != AGENT) { tgt = &p; break; }
        if (tgt) {
            int pid = tgt->id;
            auto jo = iv.call({"JOINT_OFFER", "Petrov", std::to_string(pid), tgt->name});
            check(jo.size() > 2 && jo[0] == "OK", "Ivanov asks Petrov to work " + tgt->name + " with him");
            auto js = pe.call({"JOINTS"});
            check(js.size() > 2 && js[2].find(tgt->name) != std::string::npos, "Petrov sees the offer");
            check(pe.call({"JOINT_ACCEPT", jo[2]})[0] == "OK", "and comes in");
            applyEvents(iv, jvs);
            Person* jp = jvs.person(pid);
            check(jp && jp->jointWith == "Petrov", "Ivanov's career knows Petrov is in it with him");
            jp->stage = AGENT; jp->codename = "TEST";
            upload(iv, jvs, jv);
            bool ended = false, stood = false;
            for (int k = 0; k < 20 && !(ended && stood); k++) {
                auto ev = pe.call({"EVENTS", "0"});
                for (size_t i = 2; i < ev.size(); i++) { if (ev[i].find("JOINTEND") != std::string::npos && ev[i].find("success") != std::string::npos) ended = true; if (ev[i].find("joint recruitment") != std::string::npos) stood = true; }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            check(ended && stood, "he is recruited: the operation is won, and both are credited");
        }
        // a Western defector brought out with a colleague at the far end of the route, in another city
        {
            Cli ov;
            check(ov.open(port) && reg(ov, "Orlova", 0, TH_VIENNA), "an officer of the side in Vienna");
            Sim ovs = freshCareer("Orlova", 61);
            int ovv = 0;
            check(upload(ov, ovs, ovv), "with a career on the server");
            ov.call({"PRESENCE", std::to_string(TH_VIENNA), std::to_string(jvs.g.day), "5", "5", "1", "Captain", "Orlova"});
            check(iv.call({"DEFECTOR_ASK", "Orlova"})[0] == "ERR", "nobody can be asked to receive a defector who is not on his way");
            jvs.g.dfStage = 3; jvs.g.dfName = "Robert Hale"; jvs.g.dfGenuine = true; jvs.g.dfDone = 0; jvs.g.dfDay = jvs.g.day + 3; jvs.g.dfHelper.clear();
            upload(iv, jvs, jv);
            check(iv.call({"DEFECTOR_ASK", "Petrov"})[0] == "ERR", "the far end of the route must be in another city");
            auto da = iv.call({"DEFECTOR_ASK", "Orlova"});
            check(da.size() > 2 && da[0] == "OK", "Ivanov asks Orlova in Vienna to receive his defector");
            auto oj = ov.call({"JOINTS"});
            check(oj.size() > 2 && oj[2].find("Robert Hale") != std::string::npos, "she sees the request");
            check(ov.call({"JOINT_ACCEPT", da.size() > 2 ? da[2] : "0"})[0] == "OK", "and agrees");
            applyEvents(iv, jvs);
            check(jvs.g.dfHelper == "Orlova", "Ivanov's career knows the reception is ready");
            jvs.g.dfStage = 0; jvs.g.dfDone = 1; jvs.g.dfHelper.clear();          // he got out
            upload(iv, jvs, jv);
            bool ended = false, stood = false;
            for (int k = 0; k < 20 && !(ended && stood); k++) {
                auto ev = ov.call({"EVENTS", "0"});
                for (size_t i = 2; i < ev.size(); i++) { if (ev[i].find("JOINTEND") != std::string::npos && ev[i].find("is in Moscow") != std::string::npos) ended = true; if (ev[i].find("your part in receiving") != std::string::npos) stood = true; }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            check(ended && stood, "he arrives: both officers are credited");
            ov.close();
        }
    }
    iv.close(); pe.close();
    a2.close(); c.close(); k.close();
    b.close();
    std::string kill = "pkill -f 'rezserver --port " + std::to_string(port) + "'";
    if (system(kill.c_str()) != 0) {}
    std::error_code ec;
    fs::remove_all(data, ec);
    // ---- the admin pages: sign in, ban, mute, bar an address, the mailing list
    {
        fs::path d3 = fs::temp_directory_path() / ("rezserver-test-" + net::randomHex(4));
        fs::create_directories(d3);
        int p3 = port + 2;
        if (system((server + " --set-admin-password AdminPass99 --data " + d3.string() + " > /dev/null").c_str()) != 0) {}
        if (system((server + " --port " + std::to_string(p3) + " --data " + d3.string() + " --bots 0 > " + d3.string() + ".log 2>&1 &").c_str()) != 0) {}
        auto http = [&](const std::string& method, const std::string& path, const std::string& body, const std::string& cookie, const std::string& extra = "") {
            std::string e;
            net::Conn h; h.s = net::connectTo("127.0.0.1", p3, e);
            std::vector<net::Sock> w; net::wait({}, {h.s}, 2000, &w);
            h.out = method + " " + path + " HTTP/1.1\r\nHost: x\r\n" + (cookie.empty() ? "" : "Cookie: rezadmin=" + cookie + "\r\n") + extra
                    + (body.empty() ? "" : "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: " + std::to_string(body.size()) + "\r\n") + "\r\n" + body;
            std::string got;
            for (int k = 0; k < 200; k++) { if (!h.pump()) { got += h.in; break; } got += h.in; h.in.clear(); net::wait({h.s}, {}, 20); }
            net::closeSock(h.s);
            return got;
        };
        Cli pl;
        check(pl.open(p3), "a world with admin pages");
        std::map<std::string, std::string> keep = pw;
        check(reg(pl, "Rowdy", 0), "a player joins");
        std::string rowdyPw = pw["Rowdy"];
        pw = keep;
        std::string lg = http("POST", "/admin/login", "password=wrong", "");
        check(lg.find("Wrong password") != std::string::npos, "the admin pages refuse a wrong password");
        lg = http("POST", "/admin/login", "password=AdminPass99", "");
        size_t ck = lg.find("rezadmin=");
        std::string tok = ck == std::string::npos ? "" : lg.substr(ck + 9, 48);
        check(tok.size() == 48, "and sign the administrator in");
        std::string dash = http("GET", "/admin", "", tok);
        size_t cs = dash.find("name=csrf value='");
        std::string csrf = cs == std::string::npos ? "" : dash.substr(cs + 17, 24);
        check(dash.find("signed in now") != std::string::npos && csrf.size() == 24, "the dashboard");
        check(http("GET", "/admin/players", "", tok).find("Rowdy") != std::string::npos, "the players' list");
        check(http("GET", "/admin/mail", "", tok).find("rowdy@example.org") != std::string::npos, "the mailing list");
        check(http("GET", "/admin", "", tok, "Cf-Ray: 1\r\nCf-Connecting-Ip: 9.9.9.9\r\n").find("403") != std::string::npos, "nobody reaches them through Cloudflare");
        check(http("POST", "/admin/act", "csrf=forged&act=ban&name=Rowdy", tok).find("403") != std::string::npos, "a forged action is refused");
        // muted: he may not speak
        http("POST", "/admin/act", "csrf=" + csrf + "&act=mute&name=Rowdy&hours=24&back=%2Fadmin", tok);
        auto sy = pl.call({"SAY", "world", "Buy cheap gold!"});
        check(sy.size() > 2 && sy[0] == "ERR" && sy[2].find("muted") != std::string::npos, "a muted player cannot speak on the channels");
        http("POST", "/admin/act", "csrf=" + csrf + "&act=unmute&name=Rowdy&back=%2Fadmin", tok);
        auto said = pl.call({"SAY", "world", "Sorry."});
        check(said[0] == "OK", "and speaks again when unmuted");
        {   // another player reports the line; it is on the admin pages' list
            Cli pv;
            std::map<std::string, std::string> keep2 = pw;
            check(pv.open(p3) && reg(pv, "Victim", 1), "another player joins");
            pw = keep2;
            auto rp = pv.call({"REPORT", said.size() > 2 ? said[2] : "0", "Abuse or harassment"});
            check(rp.size() > 1 && rp[0] == "OK", "and reports the line to the administrator");
            check(pv.call({"REPORT", said.size() > 2 ? said[2] : "0", "Spam"})[0] == "ERR", "once");
            std::string rpg = http("GET", "/admin/reports", "", tok);
            check(rpg.find("Sorry.") != std::string::npos && rpg.find("Abuse or harassment") != std::string::npos, "the report is on the admin pages");
            pv.close();
        }
        check(http("GET", "/admin/stats", "", tok).find("Players") != std::string::npos, "the statistics page");
        {   // e-mail: a pretend mail server on this machine catches what the server sends
            int sp = p3 + 50;
            fs::path box = d3 / "caught.txt";
            std::string py = "import socket\ns=socket.socket();s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('127.0.0.1'," + std::to_string(sp) + "));s.listen(5)\n"
                "while True:\n c,_=s.accept();f=c.makefile('rwb');w=lambda x:(f.write(x.encode()+b'\\r\\n'),f.flush())\n w('220 hi')\n data=False\n"
                " while True:\n  l=f.readline()\n  if not l: break\n  if data:\n   open('" + box.string() + "','ab').write(l)\n   if l.strip()==b'.': data=False;w('250 ok')\n   continue\n"
                "  u=l.upper()\n  if u.startswith(b'DATA'): data=True;w('354 go')\n  elif u.startswith(b'QUIT'): w('221 bye');break\n  elif u.startswith(b'EHLO'): w('250 hi')\n  else: w('250 ok')\n c.close()\n";
            { std::ofstream pf(d3 / "fakesmtp.py"); pf << py; }
            if (system(("python3 " + (d3 / "fakesmtp.py").string() + " > /dev/null 2>&1 &").c_str()) != 0) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            http("POST", "/admin/act", "csrf=" + csrf + "&act=mailcfg&url=smtp%3A%2F%2F127.0.0.1%3A" + std::to_string(sp) + "&user=&password=&from=world%40example.org&fromName=Test&back=%2Fadmin%2Femail", tok);
            check(http("GET", "/admin/email", "", tok).find("127.0.0.1") != std::string::npos, "mail is set up on the admin pages");
            auto caught = [&](const std::string& what) {
                for (int k = 0; k < 60; k++) { std::ifstream bf(box); std::string all((std::istreambuf_iterator<char>(bf)), std::istreambuf_iterator<char>()); if (all.find(what) != std::string::npos) return all; std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
                return std::string();
            };
            Cli rq;
            auto bad = rq.open(p3) ? rq.call({"RESETPW", "Victim", "wrong@example.org"}) : std::vector<std::string>{};
            check(bad.size() > 2 && bad[0] == "OK", "a new password is asked for with the wrong address: the same polite answer");
            auto good = rq.call({"RESETPW", "Victim", "victim@example.org"});
            std::string mail = caught("is now:");
            check(good.size() > 2 && good[0] == "OK" && !mail.empty(), "with the right address, a new password goes to it by e-mail");
            check(mail.find("wrong@example.org") == std::string::npos, "and nothing went to the wrong one");
            size_t at = mail.find("is now:");
            std::string np;
            if (at != std::string::npos) { at = mail.find_first_not_of(" \r\n", at + 7); np = mail.substr(at, 17); }
            Cli lg2;
            check(lg2.open(p3) && lg2.call({"LOGIN", "Victim", np})[0] == "OK", "and he signs in with it (" + np + ")");
            lg2.close(); rq.close();
            http("POST", "/admin/act", "csrf=" + csrf + "&act=digest&back=%2Fadmin%2Femail", tok);
            std::string dg = caught("the week in the world");
            check(!dg.empty() && dg.find("/unsubscribe?e=") != std::string::npos, "the weekly digest goes out, with an unsubscribe link");
            size_t u = dg.find("/unsubscribe?e=victim@example.org");
            if (u != std::string::npos) {
                std::string link = dg.substr(u, dg.find_first_of("\r\n", u) - u);
                std::string page = http("GET", link, "", "", "Cf-Ray: 1\r\n");
                check(page.find("will not hear") != std::string::npos, "the link works, through the tunnel too");
                check(http("GET", "/admin/mail", "", tok).find("victim@example.org") == std::string::npos, "and the address is off the list");
            } else check(false, "the digest carries the victim's own link");
            if (system("pkill -f fakesmtp.py") != 0) {}
        }
        check(http("GET", "/admin/backups", "", tok).find("MB") != std::string::npos && fs::exists(d3 / "backups"), "a backup was made when the server started");
        // banned: he is put out, and cannot sign in
        http("POST", "/admin/act", "csrf=" + csrf + "&act=ban&name=Rowdy&reason=spam&back=%2Fadmin", tok);
        bool bye = false;
        for (int k = 0; k < 40 && !bye; k++) { pl.c.pump(); std::string l; while (pl.c.line(l)) if (l.rfind("BYE", 0) == 0 && l.find("spam") != std::string::npos) bye = true; net::wait({pl.c.s}, {}, 25); }
        check(bye, "a banned player is put out, and told why");
        Cli p2;
        auto lr = p2.open(p3) ? p2.call({"LOGIN", "Rowdy", rowdyPw}) : std::vector<std::string>{};
        check(lr.size() > 2 && lr[0] == "ERR" && lr[2].find("banned") != std::string::npos, "and cannot sign in again");
        // an address barred: nobody from it can join
        http("POST", "/admin/act", "csrf=" + csrf + "&act=ipban&ip=127.0.0.1&reason=test&back=%2Fadmin", tok);
        auto rr = p2.call({"REGISTER", "Newcomer", "n@example.org", "1", "0", "1"});
        check(rr.size() > 2 && rr[0] == "ERR" && rr[2].find("barred") != std::string::npos, "nobody can join from a barred address");
        http("POST", "/admin/act", "csrf=" + csrf + "&act=ipunban&ip=127.0.0.1&back=%2Fadmin", tok);
        check(http("GET", "/admin/mail.csv", "", tok).find("rowdy@example.org") != std::string::npos, "the mailing list downloads as CSV");
        pl.close(); p2.close();
        if (system(("pkill -f 'rezserver --port " + std::to_string(p3) + "'").c_str()) != 0) {}
        std::error_code e3;
        fs::remove_all(d3, e3);
    }
    // ---- a living world: officers played by the server in every city, and the end of the war
    {
        fs::path d2 = fs::temp_directory_path() / ("rezserver-test-" + net::randomHex(4));
        fs::create_directories(d2);
        int p2 = port + 1;
        std::string c2 = server + " --port " + std::to_string(p2) + " --data " + d2.string() + " --tick 1 --lease 1 --bots 1 --test-era-secs 30 > " + (d2.string() + ".log") + " 2>&1 &";
        if (system(c2.c_str()) != 0) {}
        Cli x;
        check(x.open(p2), "a second world, with officers played by the server");
        auto hx = x.call({"HELLO", "test"});
        check(hx.size() > 3 && hx[2] == "Rezidentura" && hx[3] == "1", "its name is the one built in, and this is its first war");
        std::map<std::string, std::string> pw2;
        auto rx = x.call({"REGISTER", "Kuznetsov", "k@example.org", "0", "0", std::to_string(TH_VIENNA)});
        check(rx.size() > 8 && rx[0] == "OK" && rx[7] == std::to_string(TH_VIENNA), "an officer chooses Vienna");
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        auto wx = x.call({"WHO"});
        int bots = 0, botCities = 0, botCareers = 0;
        std::set<int> cities;
        std::string botName;
        for (size_t i = 2; i < wx.size(); i++) { auto r = net::splitSub(wx[i]); if (r.size() > 13 && r[13] == "1") { bots++; cities.insert(atoi(r[5].c_str()) == TH_BERLIN2 ? TH_BERLIN1 : atoi(r[5].c_str())); if (r[1] == "0" && botName.empty()) botName = r[0]; } }
        botCities = (int)cities.size();
        check(bots == 30 && botCities == 9, fstr("server officers in every city, and the friends in Berlin, Bonn and Vienna (%d officers, %d cities)", bots, botCities));
        std::ifstream af(d2 / "accounts.tsv");
        std::string al((std::istreambuf_iterator<char>(af)), std::istreambuf_iterator<char>());
        for (auto& e : fs::directory_iterator(d2 / "saves")) if (e.path().extension() == ".rez") botCareers++;
        check(botCareers >= 12, fstr("each officer of the KGB and the GRU has a career (%d)", botCareers));
        if (!botName.empty()) {
            x.call({"SAY", "to:" + botName, "Comrade, a word?"});
            std::this_thread::sleep_for(std::chrono::milliseconds(11000));
            auto mx = x.call({"MSGS", "0"});
            bool answered = false;
            for (size_t i = 3; i < mx.size(); i++) { auto m = net::splitSub(mx[i]); if (m.size() > 4 && m[2] == botName && m[3] == "to:Kuznetsov") answered = true; }
            check(answered, "a cable to one of them gets an answer of sorts");
        }
        // the war ends (30 seconds in this test, five years in earnest): the hall of fame, and a new war
        bool bye = false;
        for (int k = 0; k < 120 && !bye; k++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            x.c.pump();
            std::string l;
            while (x.c.line(l)) if (l.rfind("BYE", 0) == 0) bye = true;
        }
        check(bye, "December 1991: everybody signed in is told the war is over");
        Cli y;
        check(y.open(p2), "and signs in again");
        auto hy = y.call({"HELLO", "test"});
        check(hy.size() > 10 && hy[3] == "2" && dateOf(atoi(hy[10].c_str())).y == 1955, "to the second war, in January 1955");
        auto hl = y.call({"HALL"});
        check(hl.size() > 2 && hl[2].rfind("1", 0) == 0, "the first war is in the hall of fame");
        check(fs::exists(d2 / "eras" / "era-1" / "saves"), "its files are archived");
        if (system(("pkill -f 'rezserver --port " + std::to_string(p2) + "'").c_str()) != 0) {}
        fs::remove_all(d2, ec);
    }
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
