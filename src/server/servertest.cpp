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
    check(b.call({"REGISTER", "Sharp", "secret3", "2"})[0] == "ERR", "the security service is not open yet");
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
    b.close();
    std::string kill = "pkill -f 'rezserver --port " + std::to_string(port) + "'";
    if (system(kill.c_str()) != 0) {}
    std::error_code ec;
    fs::remove_all(data, ec);
    printf("%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
