// rezserver - the Rezidentura world server. One program, Windows or Linux, no dependencies.
//
//   rezserver [--port 7468] [--data ./data] [--city london] [--name "My world"] [--tick 300]
//
// What it does:
//   * accounts (names and salted SHA-256 passwords) in factions, with posts appointed by the head of each faction
//   * each player's career is kept here; while he is connected his game is the authority, and it uploads as it goes;
//     while he is away the server plays his career on the real clock (one real day is one game week), as the game
//     itself would when reopened: his deputy keeps the routine, and decisions are taken as his standing orders say
//   * one calendar for the city: everybody who joins arrives in the same week
//   * where everybody is on the city grid, for the players who should see them
//   * channels: the world, a faction, a corporation, and private cables between players
//   * corporations: player organisations with an owner, members and invitations
// Everything is kept in plain files under the data folder, written as it changes; stopping the server loses nothing.
//
// The protocol is in net.h: one line per message, tab-separated, request and answer in order.
#include "../net.h"
#include "../sim.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#endif

namespace fs = std::filesystem;
static const char* PROTO = "1";
enum { F_KGB, F_GRU, F_SEC, F_FRIENDS, N_FACTION };
static const char* FACTION[N_FACTION] = {"KGB rezidentura", "GRU (the neighbours)", "Security service", "The friends"};
static const bool FACTION_OPEN[N_FACTION] = {true, true, false, false};   // the other two are played from phase 3

struct Account {
    std::string name, title, corp, salt, hash;
    int faction = 0, saveVer = 0;
    int64_t created = 0, lastSeen = 0, leaseUntil = 0, lastAdvance = 0;
    // presence, as last reported
    int theatre = -1, day = 0, x = -1, y = -1, district = -1;
    std::string rank, officer;
    int conn = -1;                           // the connection logged in as him, if any
};
struct Corp { std::string name, owner, desc; int64_t created = 0; std::set<std::string> members, invites; };
struct Msg { int64_t id = 0, time = 0; std::string from, channel, text; };
struct Client { int id = 0; net::Conn c; std::string peer, user; int64_t opened = 0, lastIn = 0; };

static std::string dataDir = "data", worldName = "Rezidentura", city = "london", motd = "";
static int port = 7468, tickSecs = 300, theatre = TH_LONDON, leaseSecs = 60;
static int64_t worldStart = 0, nextMsgId = 1;
static std::map<std::string, Account> accounts;          // by lower-case name
static std::map<std::string, Corp> corps;                // by lower-case name
static std::deque<Msg> msgs;
static bool dirtyAcc = false, dirtyCorp = false;
static volatile bool running = true;

static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static void logf(const std::string& s) {
    time_t t = (time_t)net::unixNow();
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", localtime(&t));
    printf("%s  %s\n", b, s.c_str());
    fflush(stdout);
}
static std::string clean(std::string s, size_t maxLen) {
    for (auto& c : s) if (c == '\x1f' || c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (s.size() > maxLen) s.resize(maxLen);
    return s;
}

// ============================================================================ files
static std::vector<std::vector<std::string>> readTsv(const fs::path& p) {
    std::vector<std::vector<std::string>> v;
    std::ifstream f(p);
    std::string l;
    while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty() && l[0] != '#') v.push_back(net::split(l)); }
    return v;
}
static void writeAtomic(const fs::path& p, const std::string& text) {
    fs::path t = p; t += ".tmp";
    { std::ofstream f(t, std::ios::binary); f << text; }
    std::error_code ec;
    fs::rename(t, p, ec);
    if (ec) { fs::remove(p, ec); fs::rename(t, p, ec); }
}
static void saveAccounts() {
    std::string s = "# name faction title corp salt hash created lastSeen saveVer theatre day x y district rank officer\n";
    for (auto& kv : accounts) {
        const Account& a = kv.second;
        s += net::join({a.name, std::to_string(a.faction), a.title, a.corp, a.salt, a.hash, std::to_string(a.created), std::to_string(a.lastSeen), std::to_string(a.saveVer),
                        std::to_string(a.theatre), std::to_string(a.day), std::to_string(a.x), std::to_string(a.y), std::to_string(a.district), a.rank, a.officer}) + "\n";
    }
    writeAtomic(fs::path(dataDir) / "accounts.tsv", s);
    dirtyAcc = false;
}
static void saveCorps() {
    std::string s = "# name owner desc created members invites\n";
    for (auto& kv : corps) {
        const Corp& c = kv.second;
        s += net::join({c.name, c.owner, c.desc, std::to_string(c.created), net::joinSub(std::vector<std::string>(c.members.begin(), c.members.end()), ','),
                        net::joinSub(std::vector<std::string>(c.invites.begin(), c.invites.end()), ',')}) + "\n";
    }
    writeAtomic(fs::path(dataDir) / "corps.tsv", s);
    dirtyCorp = false;
}
static void appendMsg(const Msg& m) {
    std::ofstream f(fs::path(dataDir) / "messages.tsv", std::ios::app);
    f << net::join({std::to_string(m.id), std::to_string(m.time), m.from, m.channel, m.text}) << "\n";
}
static fs::path savePath(const std::string& name) { return fs::path(dataDir) / "saves" / (lower(name) + ".rez"); }
static bool readSave(const std::string& name, std::vector<uint8_t>& out) {
    std::ifstream f(savePath(name), std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}
static void writeSave(const std::string& name, const std::vector<uint8_t>& d) {
    fs::path p = savePath(name), t = p;
    t += ".tmp";
    { std::ofstream f(t, std::ios::binary); f.write((const char*)d.data(), (std::streamsize)d.size()); }
    std::error_code ec;
    if (fs::exists(p)) { fs::path bak = p; bak += ".bak"; fs::copy_file(p, bak, fs::copy_options::overwrite_existing, ec); }
    fs::rename(t, p, ec);
    if (ec) { fs::remove(p, ec); fs::rename(t, p, ec); }
}

static void loadAll() {
    fs::create_directories(fs::path(dataDir) / "saves");
    for (auto& r : readTsv(fs::path(dataDir) / "accounts.tsv")) {
        if (r.size() < 16) continue;
        Account a;
        a.name = r[0]; a.faction = atoi(r[1].c_str()); a.title = r[2]; a.corp = r[3]; a.salt = r[4]; a.hash = r[5];
        a.created = atoll(r[6].c_str()); a.lastSeen = atoll(r[7].c_str()); a.saveVer = atoi(r[8].c_str());
        a.theatre = atoi(r[9].c_str()); a.day = atoi(r[10].c_str()); a.x = atoi(r[11].c_str()); a.y = atoi(r[12].c_str()); a.district = atoi(r[13].c_str());
        a.rank = r[14]; a.officer = r[15];
        accounts[lower(a.name)] = a;
    }
    for (auto& r : readTsv(fs::path(dataDir) / "corps.tsv")) {
        if (r.size() < 6) continue;
        Corp c;
        c.name = r[0]; c.owner = r[1]; c.desc = r[2]; c.created = atoll(r[3].c_str());
        for (auto& m : net::splitSub(r[4], ',')) c.members.insert(m);
        for (auto& m : net::splitSub(r[5], ',')) c.invites.insert(m);
        corps[lower(c.name)] = c;
    }
    for (auto& r : readTsv(fs::path(dataDir) / "messages.tsv")) {
        if (r.size() < 5) continue;
        Msg m; m.id = atoll(r[0].c_str()); m.time = atoll(r[1].c_str()); m.from = r[2]; m.channel = r[3]; m.text = r[4];
        msgs.push_back(m);
        nextMsgId = std::max(nextMsgId, m.id + 1);
        if (msgs.size() > 5000) msgs.pop_front();
    }
    auto w = readTsv(fs::path(dataDir) / "world.tsv");
    if (!w.empty() && !w[0].empty()) worldStart = atoll(w[0][0].c_str());
    if (worldStart <= 0) {
        worldStart = net::unixNow();
        writeAtomic(fs::path(dataDir) / "world.tsv", "# the real moment this world's calendar began\n" + std::to_string(worldStart) + "\n");
    }
}

// ============================================================================ the world
static Account* acc(const std::string& name) { auto it = accounts.find(lower(name)); return it == accounts.end() ? nullptr : &it->second; }
static int factionHeadCount(int f) { int n = 0; for (auto& kv : accounts) if (kv.second.faction == f && kv.second.title == "Head") n++; return n; }

static void post(const std::string& from, const std::string& channel, const std::string& text) {
    Msg m;
    m.id = nextMsgId++; m.time = net::unixNow(); m.from = from; m.channel = channel; m.text = clean(text, 600);
    msgs.push_back(m);
    if (msgs.size() > 5000) msgs.pop_front();
    appendMsg(m);
}
static bool canSee(const Account& a, const Msg& m) {
    if (m.channel == "world") return true;
    if (m.channel.rfind("faction:", 0) == 0) return atoi(m.channel.c_str() + 8) == a.faction;
    if (m.channel.rfind("corp:", 0) == 0) return !a.corp.empty() && lower(m.channel.substr(5)) == lower(a.corp);
    if (m.channel.rfind("to:", 0) == 0) return lower(m.channel.substr(3)) == lower(a.name) || lower(m.from) == lower(a.name);
    return false;
}

/** While a player is away, the server plays his career on the clock - as his game would when he came back. */
static void advanceOffline(bool force) {
    int64_t now = net::unixNow();
    for (auto& kv : accounts) {
        Account& a = kv.second;
        if (a.conn >= 0 || now < a.leaseUntil || a.saveVer == 0) continue;
        if (!force && now - a.lastAdvance < tickSecs) continue;
        a.lastAdvance = now;
        std::vector<uint8_t> d;
        if (!readSave(a.name, d)) continue;
        Sim s;
        if (!s.load(d) || !s.g.realtime || s.g.phase != PH_PLAY) continue;
        int autos = 0;
        int n = s.catchUp(now, false, false, false, autos);
        if (n <= 0) continue;
        writeSave(a.name, s.save());
        a.saveVer++;
        a.day = s.g.day; a.theatre = s.g.theatre;
        dirtyAcc = true;
        logf(a.name + ": " + std::to_string(n) + " day(s) played while away" + (autos ? " (" + std::to_string(autos) + " decision(s) taken)" : ""));
    }
}

// ============================================================================ requests
static std::map<int, Client> clients;

static void handle(Client& cl, const std::vector<std::string>& f) {
    const std::string& cmd = f[0];
    auto arg = [&](size_t i) { return i < f.size() ? f[i] : std::string(); };
    auto ok = [&](std::vector<std::string> v) { v.insert(v.begin(), {"OK", cmd}); cl.c.send(v); };
    auto err = [&](const std::string& why) { cl.c.send({"ERR", cmd, why}); };
    Account* me = cl.user.empty() ? nullptr : acc(cl.user);
    int64_t now = net::unixNow();

    if (cmd == "HELLO") { ok({worldName, city, std::to_string(theatre), std::to_string(worldStart), motd, PROTO, std::to_string(Sim::RT_SPEED)}); return; }
    if (cmd == "PING") { ok({std::to_string(now)}); return; }
    if (cmd == "REGISTER" || cmd == "LOGIN") {
        std::string name = arg(1), pass = arg(2);
        if (!net::validName(name)) { err("A name is 3 to 16 letters, digits, - or _."); return; }
        if (pass.size() < 4) { err("The password must be at least 4 characters."); return; }
        Account* a = acc(name);
        if (cmd == "REGISTER") {
            if (a) { err("That name is taken."); return; }
            int fac = atoi(arg(3).c_str());
            if (fac < 0 || fac >= N_FACTION || !FACTION_OPEN[fac]) { err("That faction is not open yet."); return; }
            Account n;
            n.name = name; n.faction = fac; n.salt = net::randomHex(16); n.hash = net::sha256hex(n.salt + pass); n.created = now;
            n.title = factionHeadCount(fac) == 0 ? "Head" : "Officer";
            accounts[lower(name)] = n;
            a = acc(name);
            dirtyAcc = true;
            logf("new account " + name + " (" + FACTION[fac] + ")");
            post("server", "world", name + " has arrived in the city.");
        } else if (!a || net::sha256hex(a->salt + pass) != a->hash) { err("Wrong name or password."); return; }
        // one session per account: a new login takes over
        if (a->conn >= 0 && a->conn != cl.id) { auto it = clients.find(a->conn); if (it != clients.end()) { it->second.c.send({"BYE", "Logged in from somewhere else."}); it->second.user.clear(); } }
        a->conn = cl.id; a->lastSeen = now;
        cl.user = a->name;
        ok({a->name, std::to_string(a->faction), a->title, a->corp, std::to_string(a->saveVer)});
        return;
    }
    if (!me) { err("Log in first."); return; }
    me->lastSeen = now;

    if (cmd == "GETSAVE") {
        std::vector<uint8_t> d;
        if (me->saveVer > 0 && readSave(me->name, d)) ok({std::to_string(me->saveVer), net::base64(d)});
        else ok({"0", ""});
    } else if (cmd == "PUTSAVE") {
        int base = atoi(arg(1).c_str());
        std::vector<uint8_t> d = net::unbase64(arg(2));
        if (base != me->saveVer) { cl.c.send({"ERR", cmd, "stale", std::to_string(me->saveVer)}); return; }
        Sim t;
        if (d.size() < 8 || d.size() > (32u << 20) || !t.load(d)) { err("That is not a saved game this server can read."); return; }
        writeSave(me->name, d);
        me->saveVer++;
        me->theatre = t.g.theatre; me->day = t.g.day; me->rank = RANK[std::max(0, std::min(4, t.g.rank))]; me->officer = t.g.officer;
        dirtyAcc = true;
        ok({std::to_string(me->saveVer)});
    } else if (cmd == "PRESENCE") {
        me->theatre = atoi(arg(1).c_str()); me->day = atoi(arg(2).c_str()); me->x = atoi(arg(3).c_str()); me->y = atoi(arg(4).c_str());
        me->district = atoi(arg(5).c_str()); me->rank = clean(arg(6), 24); me->officer = clean(arg(7), 32);
        dirtyAcc = true;
        ok({});
    } else if (cmd == "WHO") {
        std::vector<std::string> v;
        for (auto& kv : accounts) {
            const Account& a = kv.second;
            bool online = a.conn >= 0;
            // where a man is on the grid is known to his own faction; to anybody else only when they are in the same city
            // (and the game shows him only when close by)
            bool sameCity = a.theatre == me->theatre;
            v.push_back(net::joinSub({a.name, std::to_string(a.faction), a.title, a.corp, online ? "1" : "0", std::to_string(a.theatre), std::to_string(a.day),
                                      sameCity ? std::to_string(a.x) : "-1", sameCity ? std::to_string(a.y) : "-1", std::to_string(a.district), a.rank, a.officer,
                                      std::to_string(now - a.lastSeen)}));
        }
        ok(v);
    } else if (cmd == "SAY") {
        std::string ch = arg(1), text = arg(2);
        if (text.empty()) { err("Nothing to say."); return; }
        if (ch == "faction") ch = "faction:" + std::to_string(me->faction);
        else if (ch == "corp") { if (me->corp.empty()) { err("You belong to no corporation."); return; } ch = "corp:" + me->corp; }
        else if (ch.rfind("to:", 0) == 0) { Account* t = acc(ch.substr(3)); if (!t) { err("Nobody of that name."); return; } ch = "to:" + t->name; }
        else if (ch != "world") { err("Unknown channel."); return; }
        post(me->name, ch, text);
        ok({std::to_string(nextMsgId - 1)});
    } else if (cmd == "MSGS") {
        int64_t since = atoll(arg(1).c_str());
        std::vector<std::string> v = {std::to_string(nextMsgId - 1)};
        int n = 0;
        for (auto it = msgs.rbegin(); it != msgs.rend() && n < 300; ++it) {
            if (it->id <= since) break;
            if (!canSee(*me, *it)) continue;
            v.push_back(net::joinSub({std::to_string(it->id), std::to_string(it->time), it->from, it->channel, clean(it->text, 600)}));
            n++;
        }
        std::reverse(v.begin() + 1, v.end());
        ok(v);
    } else if (cmd == "APPOINT") {
        Account* t = acc(arg(1));
        std::string title = clean(arg(2), 32);
        if (me->title != "Head") { err("Only the head of your faction gives posts."); return; }
        if (!t || t->faction != me->faction) { err("He is not of your faction."); return; }
        if (title.empty()) { err("Name the post."); return; }
        if (title == "Head") { me->title = "Officer"; }
        t->title = title;
        dirtyAcc = true;
        post("server", "faction:" + std::to_string(me->faction), t->name + " is appointed " + title + " by " + me->name + ".");
        ok({});
    } else if (cmd == "CORPS") {
        std::vector<std::string> v;
        for (auto& kv : corps) {
            const Corp& c = kv.second;
            v.push_back(net::joinSub({c.name, c.owner, c.desc, net::joinSub(std::vector<std::string>(c.members.begin(), c.members.end()), ','), c.invites.count(me->name) ? "1" : "0"}));
        }
        ok(v);
    } else if (cmd == "CORP") {
        std::string sub = arg(1);
        if (sub == "CREATE") {
            std::string name = clean(arg(2), 32);
            if (name.size() < 3) { err("A corporation needs a name of three letters or more."); return; }
            if (!me->corp.empty()) { err("Leave your corporation first."); return; }
            if (corps.count(lower(name))) { err("That name is taken."); return; }
            Corp c; c.name = name; c.owner = me->name; c.desc = clean(arg(3), 200); c.created = now; c.members.insert(me->name);
            corps[lower(name)] = c;
            me->corp = name;
            dirtyAcc = dirtyCorp = true;
            post("server", "world", me->name + " has founded " + name + ".");
            ok({name});
        } else if (sub == "INVITE") {
            auto it = corps.find(lower(me->corp));
            Account* t = acc(arg(2));
            if (it == corps.end() || it->second.owner != me->name) { err("Only the owner of a corporation invites."); return; }
            if (!t) { err("Nobody of that name."); return; }
            it->second.invites.insert(t->name);
            dirtyCorp = true;
            post("server", "to:" + t->name, me->name + " invites you to join " + it->second.name + ".");
            ok({});
        } else if (sub == "JOIN") {
            auto it = corps.find(lower(arg(2)));
            if (it == corps.end()) { err("No such corporation."); return; }
            if (!me->corp.empty()) { err("Leave your corporation first."); return; }
            if (!it->second.invites.count(me->name)) { err("You have not been invited."); return; }
            it->second.invites.erase(me->name);
            it->second.members.insert(me->name);
            me->corp = it->second.name;
            dirtyAcc = dirtyCorp = true;
            post("server", "corp:" + it->second.name, me->name + " has joined.");
            ok({});
        } else if (sub == "LEAVE" || sub == "KICK") {
            auto it = corps.find(lower(me->corp));
            if (it == corps.end()) { err("You belong to no corporation."); return; }
            Corp& c = it->second;
            Account* t = sub == "LEAVE" ? me : acc(arg(2));
            if (sub == "KICK" && c.owner != me->name) { err("Only the owner can put a member out."); return; }
            if (!t || !c.members.count(t->name)) { err("He is not a member."); return; }
            c.members.erase(t->name);
            t->corp.clear();
            post("server", "corp:" + c.name, t->name + (sub == "LEAVE" ? " has left." : " has been put out."));
            if (c.owner == t->name) { if (c.members.empty()) corps.erase(it); else c.owner = *c.members.begin(); }
            dirtyAcc = dirtyCorp = true;
            ok({});
        } else err("CREATE, INVITE, JOIN, LEAVE or KICK.");
    } else err("Unknown command.");
}

static void onSignal(int) { running = false; }
#ifdef _WIN32
static BOOL WINAPI onConsole(DWORD) { running = false; return TRUE; }
#endif

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i], v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--port") { port = atoi(v.c_str()); i++; }
        else if (a == "--data") { dataDir = v; i++; }
        else if (a == "--city") { city = lower(v); i++; }
        else if (a == "--name") { worldName = v; i++; }
        else if (a == "--motd") { motd = v; i++; }
        else if (a == "--tick") { tickSecs = std::max(1, atoi(v.c_str())); i++; }
        else if (a == "--lease") { leaseSecs = std::max(0, atoi(v.c_str())); i++; }
        else if (a == "--help" || a == "-h") {
            printf("rezserver - the Rezidentura world server\n\n  --port N      TCP port (default 7468)\n  --data DIR    where the world is kept (default ./data)\n"
                   "  --city NAME   the city new officers are posted to: london vienna delhi washington berlin bonn (default london)\n"
                   "  --name TEXT   the world's name, shown to players\n  --motd TEXT   a line of news shown at login\n  --tick SECS   how often careers of absent players are brought up to time (default 300)\n  --lease SECS  how long after a player disconnects before the server plays on for him (default 60)\n");
            return 0;
        }
    }
    static const std::pair<const char*, int> CITIES[] = {{"london", TH_LONDON}, {"vienna", TH_VIENNA}, {"delhi", TH_DELHI}, {"washington", TH_WASHINGTON}, {"berlin", TH_BERLIN1}, {"bonn", TH_BONN}};
    bool found = false;
    for (auto& c : CITIES) if (city == c.first) { theatre = c.second; found = true; }
    if (!found) { fprintf(stderr, "Unknown city '%s'.\n", city.c_str()); return 1; }
#ifdef _WIN32
    SetConsoleCtrlHandler(onConsole, TRUE);
#else
    signal(SIGINT, onSignal); signal(SIGTERM, onSignal);
#endif
    (void)onSignal;
    net::startup();
    loadAll();
    std::string e;
    net::Sock ls = net::listenOn(port, e);
    if (ls == net::BAD) { fprintf(stderr, "rezserver: %s\n", e.c_str()); return 1; }
    logf("Rezidentura world '" + worldName + "' - " + std::string(THEATRES[theatre].city) + " - listening on port " + std::to_string(port) + ", data in " + fs::absolute(dataDir).string());
    logf(std::to_string(accounts.size()) + " account(s), " + std::to_string(corps.size()) + " corporation(s)");
    int nextId = 1;
    int64_t lastFlush = 0;
    while (running) {
        std::vector<net::Sock> rs = {ls}, ws;
        for (auto& kv : clients) { rs.push_back(kv.second.c.s); if (!kv.second.c.out.empty()) ws.push_back(kv.second.c.s); }
        std::vector<net::Sock> writable;
        std::vector<net::Sock> ready = net::wait(rs, ws, 500, &writable);
        int64_t now = net::unixNow();
        for (net::Sock s : ready) {
            if (s != ls) continue;
            std::string peer;
            for (int k = 0; k < 16; k++) {
                net::Sock c = net::acceptFrom(ls, peer);
                if (c == net::BAD) break;
                Client cl; cl.id = nextId++; cl.c.s = c; cl.peer = peer; cl.opened = cl.lastIn = now;
                clients[cl.id] = cl;
            }
        }
        std::vector<int> gone;
        for (auto& kv : clients) {
            Client& cl = kv.second;
            if (!cl.c.pump()) { gone.push_back(cl.id); continue; }
            std::string l;
            int n = 0;
            while (n++ < 200 && cl.c.line(l)) {
                cl.lastIn = now;
                auto f = net::split(l);
                if (f.empty() || f[0].empty()) continue;
                handle(cl, f);
            }
            cl.c.pump();
            if (now - cl.lastIn > 180) gone.push_back(cl.id);        // a client that has said nothing for three minutes is gone
        }
        for (int id : gone) {
            auto it = clients.find(id);
            if (it == clients.end()) continue;
            if (!it->second.user.empty()) if (Account* a = acc(it->second.user)) if (a->conn == id) { a->conn = -1; a->leaseUntil = now + leaseSecs; a->lastAdvance = now - tickSecs; dirtyAcc = true; }
            net::closeSock(it->second.c.s);
            clients.erase(it);
        }
        advanceOffline(false);
        if ((dirtyAcc || dirtyCorp) && now - lastFlush >= 1) { if (dirtyAcc) saveAccounts(); if (dirtyCorp) saveCorps(); lastFlush = now; }
    }
    if (dirtyAcc) saveAccounts();
    if (dirtyCorp) saveCorps();
    logf("stopped.");
    return 0;
}
