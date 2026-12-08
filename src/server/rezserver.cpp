// rezserver - the Rezidentura world server. One program, Windows or Linux, no dependencies.
//
//   rezserver [--port 7468] [--data ./data] [--tick 300] [--bots 2]
//   rezserver --export-mailing FILE        (moves the mailing list off the server: appended to FILE, emptied here)
//
// What it does:
//   * accounts (names and salted SHA-256 passwords) in factions, with posts appointed by the head of each faction
//   * each player's career is kept here; while he is connected his game is the authority, and it uploads as it goes;
//     while he is away the server plays his career on the real clock (one real day is one game week), as the game
//     itself would when reopened: his deputy keeps the routine, and decisions are taken as his standing orders say
//   * one world: every city at once, on one calendar that opens in January 1955 and runs to December 1991; then the
//     result goes into the hall of fame and the world begins again in 1955
//   * passwords are made by the server (players cannot reuse one from elsewhere) and stored as iterated salted
//     hashes; e-mail addresses go only to the mailing list, which is kept apart from the accounts
//   * officers played by the server itself (--bots), so that a small world is never an empty one
//   * where everybody is on the city grid, for the players who should see them
//   * channels: the world, a faction, a corporation, and private cables between players
//   * corporations: player organisations with an owner, members and invitations
// Everything is kept in plain files under the data folder, written as it changes; stopping the server loses nothing.
//
// The protocol is in net.h: one line per message, tab-separated, request and answer in order.
#include "../net.h"
#include "../sim.h"
#include "../world_config.h"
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
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;
static const char* PROTO = "2";
enum { F_KGB, F_GRU, F_SEC, F_FRIENDS, N_FACTION };
static const char* FACTION[N_FACTION] = {"KGB rezidentura", "GRU (the neighbours)", "Security service", "The friends (Stasi HVA)"};
static const bool FACTION_OPEN[N_FACTION] = {true, true, true, true};

struct Account {
    std::string name, title, corp, salt, hash;
    int faction = 0, saveVer = 0;
    int64_t created = 0, lastSeen = 0, leaseUntil = 0, lastAdvance = 0;
    // presence, as last reported
    int theatre = -1, day = 0, x = -1, y = -1, district = -1;
    std::string rank, officer;
    int conn = -1;                           // the connection logged in as him, if any
    // phase 3: the shared world
    std::string doubledBy;                   // the counter-intelligence officer he secretly works for
    std::set<std::string> sentTargets;       // world targets already put in his career
    int harvestSeq = 0, answersSeen = 0, lastPayDay = -1;
    int64_t appliedSeq = 0;                  // the last event his career has applied
    bool recalled = false;
    // the social side
    bool helpOn = true;                      // covers colleagues who ask, even while he is away
    int lastRec = 0, lastRank = -1, lastOps = 0, lastTheatre = -1, lastPhase = -1, helpDay = -1;
    float lastValue = 0, monthValue = 0, careerValue = 0;
    std::set<int> arrestedSeen;
    // the open world
    std::string mailHash;                    // a fingerprint of his e-mail address (not the address): to send him a new password if he asks
    bool ai = false;                         // an officer played by the server
    // moderation (the admin pages)
    bool banned = false;
    std::string banReason, lastIp;
    int64_t muteUntil = 0;                   // he may not speak on the channels until then
    int home = TH_LONDON;                    // the city he chose: a new career's first posting, a security officer's desk
    int64_t aiNextSay = 0;
    int prioSent = -1, aiNextJoint = 0;
    bool lastSecure = false;                 // (not kept) his connection was encrypted to Cloudflare      // (not kept: the priority last passed to his career; when a server officer next asks for help)
};
struct Gaz { int64_t time = 0; int faction = -1; std::string text; };     // faction -1: in the newspapers
struct Legacy { int faction = 0, theatre = 0; std::string from, data; };
struct Plan { int month = -1; float target = 0, progress = 0; };
struct Event { int64_t seq = 0; std::string to; std::vector<std::string> f; };
struct Target { std::string key, name, job, employer, takenBy; int sector = 0, access = 50, takenPerson = -1, theatre = TH_LONDON; int64_t created = 0; };
struct Pitch { int id = 0; std::string ci, target, text; bool open = true; };
/** A counter-intelligence officer's desk: his teams, his evidence, what he knows of whom, and his results. */
struct CiDesk {
    struct Team { int day = -1, mask = 0; std::string target; };
    Team teams[3];
    std::map<std::string, int> evidence;
    std::map<std::string, std::map<int, std::string>> sites, persons;     // target -> id -> description
    std::set<std::string> investigated;                                   // "target:personId"
    std::deque<std::pair<int64_t, std::string>> reports;
    int expelled = 0, arrested = 0, turned = 0;
};
struct Corp { std::string name, owner, desc; int64_t created = 0; std::set<std::string> members, invites; double funds = 0; };     // funds: the treasury, in roubles
struct Msg { int64_t id = 0, time = 0; std::string from, channel, text; };
struct Client { int id = 0; net::Conn c; std::string peer, user; int64_t opened = 0, lastIn = 0;
                std::string ip() const { return c.realIp.empty() ? peer : c.realIp; } };     // through Cloudflare, the address Cloudflare saw

static std::string dataDir = "data", worldName = WORLD_NAME, motd = "";
static int port = 7468, tickSecs = 300, leaseSecs = 60, era = 1, botsPerSide = 2;
static int64_t worldStart = 0, nextMsgId = 1, testEraSecs = 0;
static float eraScore[4] = {0, 0, 0, 0};
static std::map<std::string, std::string> bannedIps;    // address -> reason
static std::set<int64_t> deletedMsgs;                   // channel messages taken down by an administrator
static std::deque<std::string> logRing;                 // the last lines of the log, for the admin pages
static bool adminRemote = false;
struct Note { int id = 0, faction = 0, theatre = 0; int64_t time = 0; std::string by, text; };
static std::vector<Note> notes;                         // the station noticeboard: kept from one war to the next
static int nextNote = 1;
struct Joint { int id = 0, personId = -1, state = 0; int64_t created = 0; std::string a, b, personName; int base = 0; };   // personId DF_JOINT: a defector received by b   // state: 0 offered, 1 running, 2 won, 3 lost, 4 declined
static std::vector<Joint> joints;
static const int DF_JOINT = -100;                      // a joint whose "person" is the Western defector a is bringing out, received by b in another city
static int nextJoint = 1;
struct Priority { int sector = -1, until = -1; std::string by; };
static Priority prio[4];                                // each side's priority line for the month, set by its head
struct Report { int id = 0; int64_t time = 0, msgId = 0; std::string by, from, channel, text, reason; bool done = false; };
static std::vector<Report> reports;                     // messages players have reported to the administrator
static int nextReport = 1;
struct DayStat { std::string date; std::set<std::string> seen; int joined = 0, said = 0, peak = 0; };
static std::map<std::string, DayStat> stats;            // by real date: who signed in, who joined, lines said, the most on at once
static int64_t lastBackup = 0;
static std::string today() { time_t t = (time_t)net::unixNow(); char b[16]; strftime(b, sizeof b, "%Y-%m-%d", localtime(&t)); return b; }                        // --admin-remote: the admin pages answer through the tunnel too                 // each side's account of the whole war: material, and the security service's catches
static std::vector<std::vector<std::string>> hall;
static std::map<long long, std::map<std::string, int>> chal;   // the daily challenge: day -> officer -> best score
       // the hall of fame: one line for every war fought in this world
static const int CITIES[] = {TH_LONDON, TH_VIENNA, TH_HELSINKI, TH_ROME, TH_DELHI, TH_WASHINGTON, TH_PARIS, TH_BERLIN1, TH_BONN};
static int cityKey(int th) { return th == TH_BERLIN2 ? TH_BERLIN1 : th; }    // Karlshorst is one city, whichever decade
static bool sameCity(int a, int b) { return a >= 0 && b >= 0 && cityKey(a) == cityKey(b); }
static int worldFromDay() { return dayOf(WORLD_FROM_Y, WORLD_FROM_M, WORLD_FROM_D); }
static int worldToDay() { return dayOf(WORLD_TO_Y, WORLD_TO_M, WORLD_TO_D); }
static std::map<std::string, Account> accounts;          // by lower-case name
static std::map<std::string, Corp> corps;                // by lower-case name
static std::deque<Msg> msgs;
static bool dirtyAcc = false, dirtyCorp = false, dirtyEv = false, dirtyTg = false;
static std::vector<Event> events;
static int64_t nextEventSeq = 1;
static std::vector<Target> targets;
static std::map<int, Pitch> pitches;
static int nextPitch = 1;
static std::map<std::string, CiDesk> desks;                    // by lower-case name
static std::set<std::string> dirtyDesks;
static std::deque<Gaz> gazette;
static std::vector<Legacy> safe;
static Plan plans[N_FACTION];
static bool dirtySoc = false;
static volatile bool running = true;

static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static void logf(const std::string& s) {
    time_t t = (time_t)net::unixNow();
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", localtime(&t));
    printf("%s  %s\n", b, s.c_str());
    fflush(stdout);
    logRing.push_back(std::string(b) + "  " + s);
    while (logRing.size() > 400) logRing.pop_front();
}
static std::string clean(std::string s, size_t maxLen) {
    for (auto& c : s) if (c == '\x1f' || c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (s.size() > maxLen) s.resize(maxLen);
    return s;
}

// ============================================================================ passwords and the mailing list
/** An iterated salted hash: a stolen accounts file costs an attacker a great deal of work per guess. */
static std::string passHash(const std::string& salt, const std::string& pass) {
    std::string h = net::sha256hex(salt + "|" + pass);
    for (int i = 0; i < 20000; i++) h = net::sha256hex(h + salt);
    return "i2$" + h;
}
static bool passOk(const std::string& salt, const std::string& hash, const std::string& pass) {
    if (hash.rfind("i2$", 0) == 0) return passHash(salt, pass) == hash;
    return net::sha256hex(salt + pass) == hash;            // accounts made before passwords were generated
}
/** A password made by the server: 15 letters and digits in three groups, easy to read and to type, used nowhere else. */
static std::string makePassword() {
    static const char* A = "abcdefghjkmnpqrstuvwxyz23456789";
    std::string hex = net::randomHex(15), out;
    for (int i = 0; i < 15; i++) {
        if (i && i % 5 == 0) out += '-';
        out += A[strtol(hex.substr(i * 2, 2).c_str(), nullptr, 16) % 31];
    }
    return out;
}
static bool validEmail(const std::string& e) {
    size_t at = e.find('@');
    if (e.size() < 5 || e.size() > 120 || at == std::string::npos || at == 0 || e.find('.', at) == std::string::npos || e.back() == '.') return false;
    for (char c : e) if ((unsigned char)c <= ' ' || c == ',' || c == ';' || c == '"' || c == '<' || c == '>') return false;
    return true;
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
                        std::to_string(a.theatre), std::to_string(a.day), std::to_string(a.x), std::to_string(a.y), std::to_string(a.district), a.rank, a.officer,
                        a.doubledBy, net::joinSub(std::vector<std::string>(a.sentTargets.begin(), a.sentTargets.end()), ','), std::to_string(a.harvestSeq),
                        std::to_string(a.answersSeen), std::to_string(a.lastPayDay), std::to_string(a.appliedSeq), a.recalled ? "1" : "0",
                        a.helpOn ? "1" : "0", std::to_string(a.lastRec), std::to_string(a.lastRank), std::to_string(a.lastOps), std::to_string(a.lastTheatre), std::to_string(a.lastPhase),
                        fstr("%.1f", a.lastValue), fstr("%.1f", a.monthValue), fstr("%.1f", a.careerValue), std::to_string(a.helpDay),
                        [&] { std::string x; for (int id : a.arrestedSeen) x += (x.empty() ? "" : ",") + std::to_string(id); return x; }(),
                        a.ai ? "1" : "0", std::to_string(a.home), a.banned ? "1" : "0", a.banReason, std::to_string(a.muteUntil), a.lastIp, a.mailHash}) + "\n";
    }
    writeAtomic(fs::path(dataDir) / "accounts.tsv", s);
    dirtyAcc = false;
}
static void saveCorps() {
    std::string s = "# name owner desc created members invites\n";
    for (auto& kv : corps) {
        const Corp& c = kv.second;
        s += net::join({c.name, c.owner, c.desc, std::to_string(c.created), net::joinSub(std::vector<std::string>(c.members.begin(), c.members.end()), ','),
                        net::joinSub(std::vector<std::string>(c.invites.begin(), c.invites.end()), ','), fstr("%.2f", c.funds)}) + "\n";
    }
    writeAtomic(fs::path(dataDir) / "corps.tsv", s);
    dirtyCorp = false;
}
static void appendMsg(const Msg& m) {
    std::ofstream f(fs::path(dataDir) / "messages.tsv", std::ios::app);
    f << net::join({std::to_string(m.id), std::to_string(m.time), m.from, m.channel, m.text}) << "\n";
}
static void saveNotesJoints() {
    std::string s = "# notes: id time faction theatre by text\n";
    for (auto& n : notes) s += net::join({"N", std::to_string(n.id), std::to_string(n.time), std::to_string(n.faction), std::to_string(n.theatre), n.by, n.text}) + "\n";
    writeAtomic(fs::path(dataDir) / "notes.tsv", s);
    std::string j = "# joint operations: id state created a b personId personName; priorities: faction sector until by\n";
    for (auto& x : joints) j += net::join({"J", std::to_string(x.id), std::to_string(x.state), std::to_string(x.created), x.a, x.b, std::to_string(x.personId), x.personName, std::to_string(x.base)}) + "\n";
    for (int f = 0; f < 4; f++) j += net::join({"P", std::to_string(f), std::to_string(prio[f].sector), std::to_string(prio[f].until), prio[f].by}) + "\n";
    writeAtomic(fs::path(dataDir) / "joints.tsv", j);
}
static void loadNotesJoints() {
    for (auto& r : readTsv(fs::path(dataDir) / "notes.tsv")) if (r.size() >= 7 && r[0] == "N") {
        Note n; n.id = atoi(r[1].c_str()); n.time = atoll(r[2].c_str()); n.faction = atoi(r[3].c_str()); n.theatre = atoi(r[4].c_str()); n.by = r[5]; n.text = r[6];
        notes.push_back(n); nextNote = std::max(nextNote, n.id + 1);
    }
    for (auto& r : readTsv(fs::path(dataDir) / "joints.tsv")) {
        if (r.size() >= 8 && r[0] == "J") { Joint x; x.id = atoi(r[1].c_str()); x.state = atoi(r[2].c_str()); x.created = atoll(r[3].c_str()); x.a = r[4]; x.b = r[5]; x.personId = atoi(r[6].c_str()); x.personName = r[7]; if (r.size() >= 9) x.base = atoi(r[8].c_str()); joints.push_back(x); nextJoint = std::max(nextJoint, x.id + 1); }
        else if (r.size() >= 5 && r[0] == "P") { int f = atoi(r[1].c_str()) & 3; prio[f].sector = atoi(r[2].c_str()); prio[f].until = atoi(r[3].c_str()); prio[f].by = r[4]; }
    }
}
static void saveReports() {
    std::string s = "# id time msgId by from channel text reason done\n";
    for (auto& r : reports) s += net::join({std::to_string(r.id), std::to_string(r.time), std::to_string(r.msgId), r.by, r.from, r.channel, r.text, r.reason, r.done ? "1" : "0"}) + "\n";
    writeAtomic(fs::path(dataDir) / "reports.tsv", s);
}
static void saveStats() {
    std::string s = "# date seen(names) joined said peak\n";
    for (auto& kv : stats) { std::string names; for (auto& n : kv.second.seen) names += (names.empty() ? "" : ",") + n; s += net::join({kv.first, names, std::to_string(kv.second.joined), std::to_string(kv.second.said), std::to_string(kv.second.peak)}) + "\n"; }
    writeAtomic(fs::path(dataDir) / "stats.tsv", s);
}
static void loadReportsStats() {
    for (auto& r : readTsv(fs::path(dataDir) / "reports.tsv")) {
        if (r.size() < 9) continue;
        Report x; x.id = atoi(r[0].c_str()); x.time = atoll(r[1].c_str()); x.msgId = atoll(r[2].c_str()); x.by = r[3]; x.from = r[4]; x.channel = r[5]; x.text = r[6]; x.reason = r[7]; x.done = r[8] == "1";
        reports.push_back(x); nextReport = std::max(nextReport, x.id + 1);
    }
    for (auto& r : readTsv(fs::path(dataDir) / "stats.tsv")) {
        if (r.size() < 5) continue;
        DayStat d; d.date = r[0];
        for (auto& n : net::splitSub(r[1], ',')) if (!n.empty()) d.seen.insert(n);
        d.joined = atoi(r[2].c_str()); d.said = atoi(r[3].c_str()); d.peak = atoi(r[4].c_str());
        stats[d.date] = d;
    }
    auto b = readTsv(fs::path(dataDir) / "backups" / "last.tsv");
    if (!b.empty() && !b[0].empty()) lastBackup = atoll(b[0][0].c_str());
}
/** A copy of the whole data folder (but its backups) in data/backups/<date time>; the newest 14 are kept. */
static std::string backupNow() {
    fs::path root = fs::path(dataDir) / "backups";
    std::error_code ec;
    fs::create_directories(root, ec);
    time_t t = (time_t)net::unixNow(); char b[32]; strftime(b, sizeof b, "%Y-%m-%d_%H%M", localtime(&t));
    fs::path to = root / b;
    fs::create_directories(to, ec);
    for (auto& e : fs::directory_iterator(dataDir, ec)) {
        if (e.path().filename() == "backups") continue;
        fs::copy(e.path(), to / e.path().filename(), fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    }
    std::vector<fs::path> all;
    for (auto& e : fs::directory_iterator(root, ec)) if (e.is_directory()) all.push_back(e.path());
    std::sort(all.begin(), all.end());
    while (all.size() > 14) { fs::remove_all(all.front(), ec); all.erase(all.begin()); }
    lastBackup = net::unixNow();
    writeAtomic(root / "last.tsv", std::to_string(lastBackup) + "\n");
    logf(std::string("backup made: backups/") + b);
    return b;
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


// ---- phase 3 files: the events waiting for careers, the world's targets, the pitches, the counter-intelligence desks
static void saveEvents() {
    std::string s = "# seq to fields...\n";
    for (auto& e : events) { std::vector<std::string> v = {std::to_string(e.seq), e.to}; v.insert(v.end(), e.f.begin(), e.f.end()); s += net::join(v) + "\n"; }
    writeAtomic(fs::path(dataDir) / "events.tsv", s);
    dirtyEv = false;
}
static void saveTargets() {
    std::string s = "# key name job employer sector access takenBy takenPerson created theatre\n";
    for (auto& t : targets) s += net::join({t.key, t.name, t.job, t.employer, std::to_string(t.sector), std::to_string(t.access), t.takenBy, std::to_string(t.takenPerson), std::to_string(t.created), std::to_string(t.theatre)}) + "\n";
    for (auto& kv : pitches) s += net::join({"#P", std::to_string(kv.second.id), kv.second.ci, kv.second.target, kv.second.text, kv.second.open ? "1" : "0"}) + "\n";
    writeAtomic(fs::path(dataDir) / "targets.tsv", s);
    dirtyTg = false;
}
static void saveDesk(const std::string& lname) {
    auto it = desks.find(lname);
    if (it == desks.end()) return;
    const CiDesk& d = it->second;
    std::string s;
    for (int i = 0; i < 3; i++) s += net::join({"T", std::to_string(i), std::to_string(d.teams[i].day), d.teams[i].target, std::to_string(d.teams[i].mask)}) + "\n";
    for (auto& kv : d.evidence) s += net::join({"E", kv.first, std::to_string(kv.second)}) + "\n";
    for (auto& kv : d.sites) for (auto& x : kv.second) s += net::join({"S", kv.first, std::to_string(x.first), x.second}) + "\n";
    for (auto& kv : d.persons) for (auto& x : kv.second) s += net::join({"P", kv.first, std::to_string(x.first), x.second}) + "\n";
    for (auto& x : d.investigated) s += net::join({"I", x}) + "\n";
    for (auto& r : d.reports) s += net::join({"R", std::to_string(r.first), r.second}) + "\n";
    s += net::join({"X", std::to_string(d.expelled), std::to_string(d.arrested), std::to_string(d.turned)}) + "\n";
    fs::create_directories(fs::path(dataDir) / "ci");
    writeAtomic(fs::path(dataDir) / "ci" / (lname + ".tsv"), s);
}
static void saveSocial() {
    std::string s = "# gazette, the station safe and the factions' plans\n";
    for (auto& g : gazette) s += net::join({"G", std::to_string(g.time), std::to_string(g.faction), g.text}) + "\n";
    for (auto& l : safe) s += net::join({"L", std::to_string(l.faction), std::to_string(l.theatre), l.from, l.data}) + "\n";
    for (int f = 0; f < N_FACTION; f++) s += net::join({"P", std::to_string(f), std::to_string(plans[f].month), fstr("%.1f", plans[f].target), fstr("%.1f", plans[f].progress)}) + "\n";
    s += net::join({"E", fstr("%.1f", eraScore[0]), fstr("%.1f", eraScore[1]), fstr("%.1f", eraScore[2]), fstr("%.1f", eraScore[3])}) + "\n";
    writeAtomic(fs::path(dataDir) / "social.tsv", s);
    dirtySoc = false;
}
static void loadSocial() {
    for (auto& r : readTsv(fs::path(dataDir) / "social.tsv")) {
        if (r[0] == "G" && r.size() >= 4) gazette.push_back({atoll(r[1].c_str()), atoi(r[2].c_str()), r[3]});
        else if (r[0] == "L" && r.size() >= 5) safe.push_back({atoi(r[1].c_str()), atoi(r[2].c_str()), r[3], r[4]});
        else if (r[0] == "E" && r.size() >= 5) for (int f = 0; f < 4; f++) eraScore[f] = (float)atof(r[1 + f].c_str());
        else if (r[0] == "P" && r.size() >= 5) { int f = atoi(r[1].c_str()); if (f >= 0 && f < N_FACTION) { plans[f].month = atoi(r[2].c_str()); plans[f].target = (float)atof(r[3].c_str()); plans[f].progress = (float)atof(r[4].c_str()); } }
    }
}
static void gaz(int faction, const std::string& text) {
    gazette.push_back({net::unixNow(), faction, clean(text, 400)});
    while (gazette.size() > 400) gazette.pop_front();
    dirtySoc = true;
}
static void loadPhase3() {
    for (auto& r : readTsv(fs::path(dataDir) / "events.tsv")) {
        if (r.size() < 3) continue;
        Event e; e.seq = atoll(r[0].c_str()); e.to = r[1]; e.f.assign(r.begin() + 2, r.end());
        events.push_back(e);
        nextEventSeq = std::max(nextEventSeq, e.seq + 1);
    }
    std::ifstream f(fs::path(dataDir) / "targets.tsv");
    std::string l;
    while (std::getline(f, l)) {
        if (l.empty() || (l[0] == '#' && l.rfind("#P", 0) != 0)) continue;
        auto r = net::split(l);
        if (r[0] == "#P" && r.size() >= 6) { Pitch p; p.id = atoi(r[1].c_str()); p.ci = r[2]; p.target = r[3]; p.text = r[4]; p.open = r[5] == "1"; pitches[p.id] = p; nextPitch = std::max(nextPitch, p.id + 1); continue; }
        if (r.size() < 9) continue;
        Target t; t.key = r[0]; t.name = r[1]; t.job = r[2]; t.employer = r[3]; t.sector = atoi(r[4].c_str()); t.access = atoi(r[5].c_str());
        t.takenBy = r[6]; t.takenPerson = atoi(r[7].c_str()); t.created = atoll(r[8].c_str());
        if (r.size() >= 10) t.theatre = atoi(r[9].c_str());
        targets.push_back(t);
    }
    std::error_code ec;
    for (auto& e : fs::directory_iterator(fs::path(dataDir) / "ci", ec)) {
        if (e.path().extension() != ".tsv") continue;
        std::string lname = e.path().stem().string();
        CiDesk& d = desks[lname];
        for (auto& r : readTsv(e.path())) {
            if (r.empty()) continue;
            if (r[0] == "T" && r.size() >= 5) { int i = atoi(r[1].c_str()); if (i >= 0 && i < 3) { d.teams[i].day = atoi(r[2].c_str()); d.teams[i].target = r[3]; d.teams[i].mask = atoi(r[4].c_str()); } }
            else if (r[0] == "E" && r.size() >= 3) d.evidence[r[1]] = atoi(r[2].c_str());
            else if (r[0] == "S" && r.size() >= 4) d.sites[r[1]][atoi(r[2].c_str())] = r[3];
            else if (r[0] == "P" && r.size() >= 4) d.persons[r[1]][atoi(r[2].c_str())] = r[3];
            else if (r[0] == "I" && r.size() >= 2) d.investigated.insert(r[1]);
            else if (r[0] == "R" && r.size() >= 3) d.reports.push_back({atoll(r[1].c_str()), r[2]});
            else if (r[0] == "X" && r.size() >= 4) { d.expelled = atoi(r[1].c_str()); d.arrested = atoi(r[2].c_str()); d.turned = atoi(r[3].c_str()); }
        }
    }
}

static void loadAdminFiles();
static void loadMail();
static void loadAll() {
    fs::create_directories(fs::path(dataDir) / "saves");
    for (auto& r : readTsv(fs::path(dataDir) / "accounts.tsv")) {
        if (r.size() < 16) continue;
        Account a;
        a.name = r[0]; a.faction = atoi(r[1].c_str()); a.title = r[2]; a.corp = r[3]; a.salt = r[4]; a.hash = r[5];
        a.created = atoll(r[6].c_str()); a.lastSeen = atoll(r[7].c_str()); a.saveVer = atoi(r[8].c_str());
        a.theatre = atoi(r[9].c_str()); a.day = atoi(r[10].c_str()); a.x = atoi(r[11].c_str()); a.y = atoi(r[12].c_str()); a.district = atoi(r[13].c_str());
        a.rank = r[14]; a.officer = r[15];
        if (r.size() >= 23) {
            a.doubledBy = r[16];
            for (auto& k : net::splitSub(r[17], ',')) a.sentTargets.insert(k);
            a.harvestSeq = atoi(r[18].c_str()); a.answersSeen = atoi(r[19].c_str()); a.lastPayDay = atoi(r[20].c_str());
            a.appliedSeq = atoll(r[21].c_str()); a.recalled = r[22] == "1";
        }
        if (r.size() >= 33) {
            a.helpOn = r[23] == "1"; a.lastRec = atoi(r[24].c_str()); a.lastRank = atoi(r[25].c_str()); a.lastOps = atoi(r[26].c_str());
            a.lastTheatre = atoi(r[27].c_str()); a.lastPhase = atoi(r[28].c_str()); a.lastValue = (float)atof(r[29].c_str()); a.monthValue = (float)atof(r[30].c_str());
            a.careerValue = (float)atof(r[31].c_str()); a.helpDay = atoi(r[32].c_str());
        }
        if (r.size() >= 34) for (auto& x : net::splitSub(r[33], ',')) a.arrestedSeen.insert(atoi(x.c_str()));
        if (r.size() >= 36) { a.ai = r[34] == "1"; a.home = atoi(r[35].c_str()); }
        if (r.size() >= 40) { a.banned = r[36] == "1"; a.banReason = r[37]; a.muteUntil = atoll(r[38].c_str()); a.lastIp = r[39]; }
        if (r.size() >= 41) a.mailHash = r[40];
        accounts[lower(a.name)] = a;
    }
    for (auto& r : readTsv(fs::path(dataDir) / "corps.tsv")) {
        if (r.size() < 6) continue;
        Corp c;
        c.name = r[0]; c.owner = r[1]; c.desc = r[2]; c.created = atoll(r[3].c_str());
        for (auto& m : net::splitSub(r[4], ',')) c.members.insert(m);
        for (auto& m : net::splitSub(r[5], ',')) c.invites.insert(m);
        if (r.size() >= 7) c.funds = atof(r[6].c_str());
        corps[lower(c.name)] = c;
    }
    for (auto& r : readTsv(fs::path(dataDir) / "messages.tsv")) {
        if (r.size() < 5) continue;
        Msg m; m.id = atoll(r[0].c_str()); m.time = atoll(r[1].c_str()); m.from = r[2]; m.channel = r[3]; m.text = r[4];
        msgs.push_back(m);
        nextMsgId = std::max(nextMsgId, m.id + 1);
        if (msgs.size() > 5000) msgs.pop_front();
    }
    loadPhase3();
    loadSocial();
    auto w = readTsv(fs::path(dataDir) / "world.tsv");
    // a world.tsv of one field is from the servers of one city: their careers cannot be read now, and the world begins anew
    if (!w.empty() && w[0].size() >= 3 && w[0][2] == "1955") { worldStart = atoll(w[0][0].c_str()); era = std::max(1, atoi(w[0][1].c_str())); }
    if (worldStart <= 0) {
        worldStart = net::unixNow();
        writeAtomic(fs::path(dataDir) / "world.tsv", "# the real moment the war began, which war this is, and the year it began in\n" + net::join({std::to_string(worldStart), std::to_string(era), "1955"}) + "\n");
    }
    hall = readTsv(fs::path(dataDir) / "halloffame.tsv");
    for (auto& r : readTsv(fs::path(dataDir) / "challenges.tsv")) if (r.size() >= 3) chal[atoll(r[0].c_str())][r[1]] = atoi(r[2].c_str());
    loadAdminFiles();
    loadReportsStats();
    loadNotesJoints();
    loadMail();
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

// ============================================================================ phase 3: players acting on each other
static int worldDay() {
    int64_t mins = 8 * 60 + (net::unixNow() - worldStart) * Sim::RT_SPEED / 60;
    return worldFromDay() + (int)(mins / 1440);
}
static void pushEvent(const std::string& to, const std::vector<std::string>& f) {
    Event e; e.seq = nextEventSeq++; e.to = lower(to); e.f = f;
    events.push_back(e);
    dirtyEv = true;
}
static CiDesk& desk(const std::string& name) { dirtyDesks.insert(lower(name)); return desks[lower(name)]; }
static void report(const std::string& ci, const std::string& text) {
    CiDesk& d = desk(ci);
    d.reports.push_back({net::unixNow(), clean(text, 500)});
    while (d.reports.size() > 300) d.reports.pop_front();
}
static bool isOfficer(const Account& a) { return a.faction == F_KGB || a.faction == F_GRU || a.faction == F_FRIENDS; }
static std::string dayName(int day) { return fmtDay(day); }

/** Events waiting for a career the server is holding: applied before it is played on. */
static int applyPending(Account& a, Sim& s) {
    int n = 0;
    for (auto& e : events) if (e.to == lower(a.name) && e.seq > s.g.extSeq) { s.applyExternal(e.seq, e.f); n++; }
    return n;
}

/** What a career shows that other players are entitled to know: read whenever the server sees a fresh copy of it. */
static void harvest(Account& a, Sim& s) {
    a.appliedSeq = std::max(a.appliedSeq, s.g.extSeq);
    static const char* const BLOCK[] = {"morning", "afternoon", "evening"};
    // what the teams saw
    for (auto& rec : s.g.ciSeen) {
        auto f = net::splitSub(rec);
        if (f.size() < 11) continue;
        int seq = atoi(f[0].c_str());
        if (seq <= a.harvestSeq) continue;
        a.harvestSeq = seq;
        const std::string& ci = f[10];
        if (ci.empty() || !acc(ci)) continue;
        int day = atoi(f[1].c_str()), b = std::max(0, std::min(2, atoi(f[2].c_str()))), dist = atoi(f[3].c_str()), act = atoi(f[4].c_str());
        bool aborted = act < 0;
        if (aborted) act = -act - 1;
        int siteId = atoi(f[5].c_str()), pid = atoi(f[7].c_str());
        bool spotted = f[9] == "1";
        std::string where = dist >= 0 && dist < 8 ? THEATRES[s.g.theatre].district[dist] : "the city";
        std::string what = act == O_MEET_CLAN ? "met " + (f[8].empty() ? std::string("somebody") : f[8]) + (f[6].empty() ? "" : " at " + f[6])
                         : act == O_MEET_OVERT ? "lunched in the open with " + f[8]
                         : act == O_LOAD_DROP || act == O_UNLOAD_DROP || act == O_LINE_N ? "stopped at " + (f[6].empty() ? std::string("a place") : f[6]) + " for a minute, and bent down"
                         : act == O_CASE ? "walked slowly past " + (f[6].empty() ? std::string("a place") : f[6]) + ", twice"
                         : act == O_SCOUT ? "wandered about the side streets, looking at places"
                         : act == O_CONTROL ? "went to " + (f[6].empty() ? std::string("a place") : f[6]) + " and came away again"
                         : std::string("went about the city");
        if (aborted) what = "set out on some errand, and turned back halfway";
        int pts = aborted ? 3 : act == O_MEET_CLAN ? 20 : act == O_LOAD_DROP || act == O_UNLOAD_DROP || act == O_LINE_N ? 25 : act == O_MEET_OVERT ? 4 : 8;
        CiDesk& d = desk(ci);
        d.evidence[a.name] = std::min(150, d.evidence[a.name] + pts);
        if (siteId >= 0 && !f[6].empty()) d.sites[a.name][siteId] = f[6] + " [" + where + "]";
        if (pid >= 0) d.persons[a.name][pid] = f[8];
        report(ci, dayName(day) + ", " + BLOCK[b] + ": " + a.name + " " + what + " (" + where + ")." + (spotted ? " The team thinks he saw them." : "") + fstr(" Evidence %d/100.", d.evidence[a.name]));
    }
    // answers to pitches
    for (size_t i = (size_t)a.answersSeen; i < s.g.extAnswers.size(); i++) {
        auto f = net::splitSub(s.g.extAnswers[i]);
        a.answersSeen = (int)i + 1;
        if (f.size() < 2) continue;
        auto it = pitches.find(atoi(f[0].c_str()));
        if (it == pitches.end() || !it->second.open) continue;
        it->second.open = false;
        dirtyTg = true;
        if (f[1] == "1") {
            a.doubledBy = it->second.ci;
            desk(it->second.ci).turned++;
            eraScore[F_SEC] += 30; dirtySoc = true;
            report(it->second.ci, a.name + " has accepted. He is ours. What he knows will reach you; write to him on the private channel.");
        } else report(it->second.ci, a.name + " refused, and has very likely reported the approach.");
    }
    // the world's targets: whoever recruits one first has him
    for (auto& p : s.g.persons) {
        if (p.worldKey.empty() || p.stage != AGENT) continue;
        for (auto& t : targets) {
            if (t.key != p.worldKey || !t.takenBy.empty()) continue;
            t.takenBy = a.name; t.takenPerson = p.id;
            dirtyTg = true;
            static const char* const SIDE[] = {"the KGB", "the GRU", "the security service", "the friends (the HVA)"};
            std::string side = SIDE[std::max(0, std::min(3, a.faction))];
            std::set<int> rivals;
            for (auto& kv : accounts)
                if (kv.second.name != a.name && kv.second.sentTargets.count(t.key)) {
                    pushEvent(kv.second.name, {"TAKEN", t.key, side});
                    if (kv.second.faction != a.faction) rivals.insert(kv.second.faction);
                }
            for (int f : rivals) gaz(f, std::string(SIDE[std::max(0, std::min(3, a.faction))]) + " got to " + t.name + " in " + THEATRES[t.theatre].city + " before any of ours did.");
            post("server", "faction:" + std::to_string(a.faction), a.name + " has recruited " + t.name + ".");
        }
    }
    // a turned officer: what he knows goes to his handler, and the money comes to him
    if (!a.doubledBy.empty() && acc(a.doubledBy)) {
        CiDesk& d = desk(a.doubledBy);
        int news = 0;
        for (auto& st : s.g.sites) if (!st.retired && !d.sites[a.name].count(st.id)) { d.sites[a.name][st.id] = st.name; news++; }
        for (auto& p : s.g.persons) if (p.stage == AGENT && !d.persons[a.name].count(p.id)) { d.persons[a.name][p.id] = p.codename + ": " + p.name + ", " + p.job + ", " + p.employer; news++; }
        if (news) report(a.doubledBy, a.name + " has passed on " + std::to_string(news) + " item(s): his sites and his agents (see his file).");
        if (s.g.day - a.lastPayDay >= 7) {
            a.lastPayDay = s.g.day;
            pushEvent(a.name, {"MONEY", std::to_string((int)std::lround(40 * THEATRES[s.g.theatre].price)), "For your trouble."});
        }
    }
    // an agent his side lost to an investigation we opened
    for (auto& p : s.g.persons) {
        if (p.stage != ARRESTED) continue;
        for (auto& kv : desks) {
            std::string key = a.name + ":" + std::to_string(p.id);
            if (!kv.second.investigated.count(key)) continue;
            kv.second.investigated.erase(key);
            kv.second.arrested++;
            eraScore[F_SEC] += 10; dirtySoc = true;
            dirtyDesks.insert(kv.first);
            Account* ci = acc(kv.first);
            if (ci) report(ci->name, p.name + " (" + p.job + ") has been arrested and charged. He was " + a.name + "'s agent.");
        }
    }
    // ---- joint operations he leads: won when the man is recruited, lost if he is lost
    for (auto& j : joints) {                        // a defector brought out with a colleague at the other end
        if (j.state != 1 || j.personId != DF_JOINT || lower(j.a) != lower(a.name)) continue;
        if ((s.g.dfStage == 2 || s.g.dfStage == 3) && !s.g.dfHelper.empty()) continue;      // still on his way
        if ((s.g.dfStage == 2 || s.g.dfStage == 3) && net::unixNow() - j.created < 3600) continue;      // the reception is not yet in his save
        bool won = s.g.dfDone > j.base;
        j.state = won ? 2 : 3;
        std::string txt = won ? j.personName + " is in Moscow. The route ran from " + j.a + "'s city to " + j.b + "'s, and the credit is shared."
                              : "The attempt to bring out " + j.personName + " is over, and he did not arrive.";
        pushEvent(j.a, {"JOINTEND", std::to_string(j.id), txt});
        pushEvent(j.b, {"JOINTEND", std::to_string(j.id), txt});
        if (won) {
            pushEvent(j.a, {"STANDING", "5", "Centre notes the reception arranged with " + j.b + "."});
            pushEvent(j.b, {"STANDING", "6", "Centre notes your part in receiving " + j.personName + "."});
            if (Account* b = acc(j.b)) { b->monthValue += 20; b->careerValue += 20; plans[b->faction].progress += 20; eraScore[b->faction] += 20; dirtySoc = true; }
            gaz(a.faction, "An officer of the West has come over, by a route that ran through two of our stations.");
        }
        saveNotesJoints();
    }
    for (auto& j : joints) {
        if (j.state != 1 || j.personId == DF_JOINT || lower(j.a) != lower(a.name)) continue;
        const Person* jp = nullptr;
        for (auto& p : s.g.persons) if (p.id == j.personId && p.jointId == j.id) jp = &p;
        bool won = jp && jp->stage == AGENT, lost = !jp || !jp->live();
        if (!won && !lost) continue;
        j.state = won ? 2 : 3;
        std::string txt = won ? j.personName + " has been recruited. The joint operation is a success; the credit is shared between " + j.a + " and " + j.b + "."
                              : "The joint operation against " + j.personName + " is over: he is lost to us.";
        pushEvent(j.a, {"JOINTEND", std::to_string(j.id), txt});
        pushEvent(j.b, {"JOINTEND", std::to_string(j.id), txt});
        if (won) {
            pushEvent(j.a, {"STANDING", "5", "Centre notes the joint recruitment of " + j.personName + "."});
            pushEvent(j.b, {"STANDING", "5", "Centre notes your part in the joint recruitment of " + j.personName + "."});
            if (Account* b = acc(j.b)) { b->monthValue += 15; b->careerValue += 15; plans[b->faction].progress += 15; eraScore[b->faction] += 15; dirtySoc = true; }
            gaz(a.faction, j.a + " and " + j.b + " have recruited a man together.");
        }
        saveNotesJoints();
    }
    // the side's priority, for a career that has not had it
    if (isOfficer(a) && prio[a.faction].sector >= 0 && prio[a.faction].until >= worldDay() && a.prioSent != prio[a.faction].until
        && (s.g.extPriority != prio[a.faction].sector || s.g.extPriorityUntil != prio[a.faction].until)) {
        pushEvent(a.name, {"PRIORITY", std::to_string(prio[a.faction].sector), std::to_string(prio[a.faction].until), prio[a.faction].by});
        a.prioSent = prio[a.faction].until;
    }
    // ---- the social side: what his faction's bulletin and the newspapers say, the plan, and the station safe
    if (isOfficer(a)) {
        if (a.lastTheatre != s.g.theatre && s.g.phase == PH_PLAY) a.recalled = false;     // a new posting: whatever happened in the last city stays there
        if (a.lastTheatre != s.g.theatre) { a.lastTheatre = s.g.theatre; a.lastValue = s.g.totValue; a.lastRec = s.g.totRecruited; a.lastOps = s.g.opsWon; }
        float dv = s.g.totValue - a.lastValue;
        if (dv > 0) { a.monthValue += dv; a.careerValue += dv; plans[a.faction].progress += dv; eraScore[a.faction] += dv; dirtySoc = true; }
        a.lastValue = s.g.totValue;
        if (s.g.totRecruited > a.lastRec) gaz(a.faction, a.name + " has a new agent on the books.");
        a.lastRec = std::max(a.lastRec, s.g.totRecruited);
        if (a.lastRank >= 0 && s.g.rank > a.lastRank) gaz(a.faction, a.name + " is promoted to " + std::string(RANK[std::max(0, std::min(4, s.g.rank))]) + ".");
        a.lastRank = s.g.rank;
        if (s.g.opsWon > a.lastOps) gaz(a.faction, a.name + " has brought an operation to a successful end.");
        a.lastOps = std::max(a.lastOps, s.g.opsWon);
        for (auto& p : s.g.persons)
            if (p.stage == ARRESTED && !a.arrestedSeen.count(p.id)) {
                a.arrestedSeen.insert(p.id);
                gaz(-1, "NEWSPAPERS: " + p.name + fstr(", %d, ", p.age) + p.job + ", " + p.employer + ", has been charged under the Official Secrets Act.");
                // the wire services carry it to every other capital's papers
                std::string story = p.name + fstr(", %d, ", p.age) + p.job + " at " + p.employer + ", has been arrested and charged with passing secrets to the Soviet Union.";
                for (auto& kv : accounts)
                    if (kv.second.name != a.name && isOfficer(kv.second) && kv.second.saveVer > 0)
                        pushEvent(kv.second.name, {"NEWS", THEATRES[s.g.theatre].city, story});
            }
        // his tour is over: what he leaves in the safe goes to the next officer of his side posted here
        if (a.lastPhase == PH_PLAY && s.g.phase != PH_PLAY) {
            int n = 0;
            for (auto& p : s.g.persons) {
                if (p.stage != AGENT || n >= 3) continue;
                safe.push_back({a.faction, s.g.theatre, a.name, net::base64(s.personBytes(p))});
                n++;
            }
            gaz(a.faction, a.name + "'s tour in " + std::string(THEATRES[s.g.theatre].city) + " is over" + (n ? fstr(". He leaves %d agent%s in the station safe for whoever comes next.", n, n == 1 ? "" : "s") : "."));
            dirtySoc = true;
        }
        a.lastPhase = s.g.phase;
    }
    dirtyAcc = true;
}

/** An officer of the right side in the right city takes over what a predecessor left in the safe. */
static void deliverLegacy(Account& a) {
    if (!isOfficer(a) || a.saveVer == 0 || a.recalled || a.lastPhase != PH_PLAY) return;
    for (size_t i = 0; i < safe.size();) {
        if (safe[i].faction == a.faction && sameCity(safe[i].theatre, a.theatre) && lower(safe[i].from) != lower(a.name)) {
            pushEvent(a.name, {"LEGACY", safe[i].data, safe[i].from});
            gaz(a.faction, a.name + " has taken over an agent left in the station safe by " + safe[i].from + ".");
            safe.erase(safe.begin() + (long)i);
            dirtySoc = true;
        } else i++;
    }
}

/** Each faction's monthly plan: a target that grows with the number of its officers, and a verdict at the month's end. */
static void tendPlans() {
    int month = worldDay() / 30;
    for (int f = 0; f < N_FACTION; f++) {
        if (f == F_SEC) continue;
        Plan& p = plans[f];
        if (p.month == month) continue;
        int members = 0;
        for (auto& kv : accounts) if (kv.second.faction == f && isOfficer(kv.second) && !kv.second.recalled && kv.second.saveVer > 0) members++;
        if (p.month >= 0 && members > 0 && p.target > 0) {
            bool met = p.progress >= p.target;
            for (auto& kv : accounts) {
                Account& a = kv.second;
                if (a.faction != f || !isOfficer(a) || a.recalled || a.saveVer == 0) continue;
                pushEvent(a.name, {"STANDING", met ? "5" : "-2", met ? "The month's plan for the station is fulfilled. The collective is thanked." : "The month's plan for the station is not fulfilled. Every officer will look to his own work."});
                a.monthValue = 0;
            }
            gaz(f, fstr("The month's plan: %d of %d. ", (int)p.progress, (int)p.target) + (met ? "FULFILLED." : "Not fulfilled."));
        }
        p.month = month;
        p.target = 30.f * std::max(1, members);
        p.progress = 0;
        dirtySoc = true;
    }
}

/** The world's targets: in every city a few at the start, one more every three real days or so, none twice. */
static void tendTargets() {
    int64_t now = net::unixNow();
    static uint64_t rs = 0;
    if (!rs) rs = (uint64_t)now * 2654435761ull;
    auto rnd = [&](int n) { rs = rs * 6364136223846793005ull + 1442695040888963407ull; return n <= 0 ? 0 : (int)((rs >> 33) % (uint64_t)n); };
    for (int c : CITIES) {
        int open = 0, all = 0;
        int64_t newest = 0;
        for (auto& x : targets) if (sameCity(x.theatre, c)) { all++; if (x.takenBy.empty()) open++; newest = std::max(newest, x.created); }
        if (!(all < 2 || (open < 3 && now - newest > 3 * 86400))) continue;
        const Theatre& t = THEATRES[Sim::worldCity(c, worldDay())];
        Target x;
        x.theatre = c;
        x.sector = rnd(4);
        const auto& jobs = t.jobs[x.sector];
        if (jobs.empty()) continue;
        const JobT* j = &jobs[(size_t)rnd((int)jobs.size())];
        for (int k = 0; k < 10; k++) { const JobT* q = &jobs[(size_t)rnd((int)jobs.size())]; if (q->hi > j->hi) j = q; }
        bool woman = !j->maleOnly && rnd(4) == 0;
        const auto& first = woman ? t.female : t.male;
        x.name = std::string(first[(size_t)rnd((int)first.size())]) + " " + t.last[(size_t)rnd((int)t.last.size())];
        x.job = j->job; x.employer = j->employer;
        x.access = std::max(j->lo, 60) + rnd(std::max(1, j->hi - std::max(j->lo, 60) + 1));
        x.key = "W" + std::to_string(era) + "-" + std::to_string(targets.size() + 1);
        x.created = now;
        targets.push_back(x);
        dirtyTg = true;
        post("server", "world", "Word goes round the embassies in " + std::string(t.city) + ": " + x.name + ", " + x.job + ", is worth knowing.");
    }
}
static void deliverTargets(Account& a) {
    if (!isOfficer(a) || a.saveVer == 0 || a.recalled) return;
    for (auto& t : targets) {
        if (a.sentTargets.count(t.key) || !t.takenBy.empty() || !sameCity(t.theatre, a.theatre)) continue;
        a.sentTargets.insert(t.key);
        pushEvent(a.name, {"TARGET", t.key, t.name, t.job, t.employer, std::to_string(t.sector), std::to_string(t.access)});
        dirtyAcc = true;
    }
}

/** While a player is away, the server plays his career on the clock - as his game would when he came back. */
static void advanceOffline(bool force) {
    int64_t now = net::unixNow();
    for (auto& kv : accounts) {
        Account& a = kv.second;
        if (a.conn >= 0 || now < a.leaseUntil || a.saveVer == 0 || a.banned) continue;
        if (!force && now - a.lastAdvance < tickSecs) continue;
        a.lastAdvance = now;
        std::vector<uint8_t> d;
        if (!readSave(a.name, d)) continue;
        Sim s;
        if (!s.load(d) || !s.g.realtime || !s.g.world || s.g.rtStart != worldStart) continue;
        int autos = 0;
        if (s.g.phase == PH_INTERLUDE) { s.chooseInterlude((int)(s.g.seed % 3)); autos++; }     // the personnel directorate does not wait
        if (s.g.phase != PH_PLAY) continue;
        int ev = applyPending(a, s);                  // what other players did to him while he was away
        int n = s.catchUp(now, false, false, false, autos);
        if (n <= 0 && ev == 0) continue;
        harvest(a, s);
        writeSave(a.name, s.save());
        a.saveVer++;
        a.day = s.g.day; a.theatre = s.g.theatre;
        dirtyAcc = true;
        if (n > 0 && !a.ai) logf(a.name + ": " + std::to_string(n) + " day(s) played while away" + (autos ? " (" + std::to_string(autos) + " decision(s) taken)" : ""));
    }
}

#include "mail.inc"

// ============================================================================ requests
static std::map<int, Client> clients;

static void handle(Client& cl, const std::vector<std::string>& f) {
    const std::string& cmd = f[0];
    auto arg = [&](size_t i) { return i < f.size() ? f[i] : std::string(); };
    auto ok = [&](std::vector<std::string> v) { v.insert(v.begin(), {"OK", cmd}); cl.c.send(v); };
    auto err = [&](const std::string& why) { cl.c.send({"ERR", cmd, why}); };
    Account* me = cl.user.empty() ? nullptr : acc(cl.user);
    int64_t now = net::unixNow();

    if (cmd == "HELLO") {
        ok({worldName, std::to_string(era), std::to_string(worldStart), motd, PROTO, std::to_string(Sim::RT_SPEED), std::to_string(worldFromDay()), std::to_string(worldToDay()), std::to_string(worldDay())});
        return;
    }
    if (cmd == "PING") { ok({std::to_string(now)}); return; }
    if (cmd == "RESETPW") {
        // a forgotten password: if the address he gives is the one he joined with, a new password goes to it
        Account* a = acc(arg(1));
        std::string email = clean(arg(2), 120);
        static std::map<std::string, std::vector<int64_t>> asked;
        auto& v = asked[lower(arg(1)) + "|" + cl.ip()];
        v.erase(std::remove_if(v.begin(), v.end(), [&](int64_t t) { return now - t > 3600; }), v.end());
        if (v.size() >= 3) { err("Too many requests. Try again in an hour."); return; }
        v.push_back(now);
        if (!mailReady()) { err("This world cannot send e-mail. Ask the administrator for a new password."); return; }
        if (a && !a->ai && !a->banned && !a->mailHash.empty() && a->mailHash == net::sha256hex("mail|" + a->salt + "|" + lower(email))) {
            std::string p = makePassword();
            std::string oldSalt = a->salt;
            a->salt = net::randomHex(16); a->hash = passHash(a->salt, p);
            a->mailHash = net::sha256hex("mail|" + a->salt + "|" + lower(email));
            dirtyAcc = true;
            sendMail({email}, worldName + ": your new password", "The password for " + a->name + " in " + worldName + " is now:\n\n    " + p + "\n\nThe old one no longer works. If you did not ask for this, your officer is safe: only this address received the new password.\n", false);
            logf("new password sent for " + a->name);
        }
        ok({"If that is the address the officer joined with, a new password is on its way to it."});      // the same answer either way
        return;
    }
    if (cmd == "CHALTOP") {
        // CHALTOP day -> the ten best scores of that day's challenge (1000000 + week: that week's): name, score
        auto it = chal.find(atoll(arg(1).c_str()));
        std::vector<std::pair<int, std::string>> r;
        if (it != chal.end()) for (auto& kv : it->second) r.push_back({-kv.second, kv.first});
        std::sort(r.begin(), r.end());
        std::vector<std::string> v;
        for (size_t i = 0; i < r.size() && i < 10; i++) v.push_back(net::joinSub({r[i].second, std::to_string(-r[i].first)}));
        ok(v);
        return;
    }
    if (cmd == "HALL") { std::vector<std::string> v; for (auto& h : hall) v.push_back(net::joinSub(h)); ok(v); return; }
    if (cmd == "REGISTER" || cmd == "LOGIN") {
        // REGISTER name email mailing faction city -> the server makes the password and says it once
        // LOGIN name password
        std::string name = arg(1), pass;
        if (bannedIps.count(cl.ip())) { err("This connection is barred from the world."); return; }
        if (!net::validName(name)) { err("A name is 3 to 16 letters, digits, - or _."); return; }
        Account* a = acc(name);
        if (cmd == "REGISTER") {
            std::string email = clean(arg(2), 120);
            bool mailing = arg(3) == "1";
            int fac = atoi(arg(4).c_str()), city = atoi(arg(5).c_str());
            if (a) { err("That name is taken."); return; }
            if (!validEmail(email)) { err("That does not look like an e-mail address."); return; }
            if (fac < 0 || fac >= N_FACTION || !FACTION_OPEN[fac]) { err("That faction is not open yet."); return; }
            bool okc = false;
            for (int c : CITIES) if (c == city) okc = true;
            if (!okc) city = TH_LONDON;
            pass = makePassword();
            Account n;
            n.name = name; n.faction = fac; n.salt = net::randomHex(16); n.hash = passHash(n.salt, pass); n.created = now; n.home = city;
            n.mailHash = net::sha256hex("mail|" + n.salt + "|" + lower(email));      // enough to recognise his address if he gives it again; not the address
            if (fac == F_SEC) n.theatre = city;
            n.title = factionHeadCount(fac) == 0 ? "Head" : "Officer";
            accounts[lower(name)] = n;
            a = acc(name);
            dirtyAcc = true;
            // the address goes on the mailing list and nowhere else: not with the account, not with the name
            if (mailing) { std::ofstream f(fs::path(dataDir) / "mailing.tsv", std::ios::app); f << net::join({std::to_string(now), lower(email)}) << "\n"; }
            logf("new account " + name + " (" + FACTION[fac] + ", " + THEATRES[city].city + ")");
            post("server", "world", name + " has arrived in " + std::string(THEATRES[city].city) + ".");
        } else {
            pass = arg(2);
            if (!a || !passOk(a->salt, a->hash, pass)) { err("Wrong name or password."); return; }
            if (a->ai) { err("That officer is played by the server."); return; }
        }
        if (a->banned) { err("This officer is banned from the world" + (a->banReason.empty() ? std::string(".") : ": " + a->banReason)); return; }
        a->lastIp = cl.ip(); a->lastSecure = cl.c.secure; dirtyAcc = true;
        stats[today()].date = today(); stats[today()].seen.insert(lower(a->name));
        if (cmd == "REGISTER") stats[today()].joined++;
        // one session per account: a new login takes over
        if (a->conn >= 0 && a->conn != cl.id) { auto it = clients.find(a->conn); if (it != clients.end()) { it->second.c.send({"BYE", "Logged in from somewhere else."}); it->second.user.clear(); } }
        a->conn = cl.id; a->lastSeen = now;
        cl.user = a->name;
        std::vector<std::string> v = {a->name, std::to_string(a->faction), a->title, a->corp, std::to_string(a->saveVer), std::to_string(a->home)};
        if (cmd == "REGISTER") v.push_back(pass);
        ok(v);
        return;
    }
    if (!me) { err("Log in first."); return; }
    me->lastSeen = now;

    if (cmd == "CHAL") {
        // CHAL day score: the officer's result in that day's challenge; the best one is kept
        long long day = atoll(arg(1).c_str()), today0 = now / 86400;
        int score = atoi(arg(2).c_str());
        // a weekly challenge comes as 1000000 + the week (weeks since 1970, from Monday): this week's, or the one just gone
        long long week0 = (today0 + 3) / 7;
        bool weekly = day >= 1000000;
        if (score < 0 || score > 100 || (weekly ? (day - 1000000 < week0 - 1 || day - 1000000 > week0 + 1) : (day < today0 - 1 || day > today0 + 1))) {
            err(weekly ? "That is not this week's challenge." : "That is not today's challenge."); return;
        }
        int& b = chal[day][me->name];
        if (score > b) {
            b = score;
            for (auto it = chal.begin(); it != chal.end();) { bool old = it->first >= 1000000 ? it->first - 1000000 < week0 - 8 : it->first < today0 - 30; if (old) it = chal.erase(it); else ++it; }
            std::string out = "# the daily challenge: day, officer, best score\n";
            for (auto& d : chal) for (auto& kv : d.second) out += net::join({std::to_string(d.first), kv.first, std::to_string(kv.second)}) + "\n";
            writeAtomic(fs::path(dataDir) / "challenges.tsv", out);
        }
        ok({std::to_string(b)});
        return;
    }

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
        if (!t.g.world || t.g.rtStart != worldStart) { cl.c.send({"ERR", cmd, "oldworld", "That career belongs to another war. Begin a new one."}); return; }
        writeSave(me->name, d);
        me->saveVer++;
        me->theatre = t.g.theatre; me->day = t.g.day; me->rank = RANK[std::max(0, std::min(4, t.g.rank))]; me->officer = t.g.officer;
        harvest(*me, t);
        deliverTargets(*me);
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
            bool online = a.conn >= 0 || a.ai;
            // where a man is on the grid is known to his own faction; to anybody else only when they are in the same city
            // (and the game shows him only when close by)
            bool sameCity = a.theatre == me->theatre;
            v.push_back(net::joinSub({a.name, std::to_string(a.faction), a.title, a.corp, online ? "1" : "0", std::to_string(a.theatre), std::to_string(a.day),
                                      sameCity ? std::to_string(a.x) : "-1", sameCity ? std::to_string(a.y) : "-1", std::to_string(a.district), a.rank, a.officer,
                                      std::to_string(now - a.lastSeen), a.ai ? "1" : "0"}));
        }
        ok(v);
    } else if (cmd == "SAY") {
        std::string ch = arg(1), text = arg(2);
        if (text.empty()) { err("Nothing to say."); return; }
        if (me->muteUntil > now) { err(me->muteUntil > now + 10LL * 365 * 86400 ? std::string("You are muted.") : "You are muted until " + [&] { time_t t = (time_t)me->muteUntil; char b[40]; strftime(b, sizeof b, "%d %b %H:%M", localtime(&t)); return std::string(b); }() + "."); return; }
        if (ch == "faction") ch = "faction:" + std::to_string(me->faction);
        else if (ch == "corp") { if (me->corp.empty()) { err("You belong to no corporation."); return; } ch = "corp:" + me->corp; }
        else if (ch.rfind("to:", 0) == 0) { Account* t = acc(ch.substr(3)); if (!t) { err("Nobody of that name."); return; } ch = "to:" + t->name; }
        else if (ch != "world") { err("Unknown channel."); return; }
        post(me->name, ch, text);
        stats[today()].date = today(); stats[today()].said++;
        ok({std::to_string(nextMsgId - 1)});
    } else if (cmd == "NOTES") {
        // the station noticeboard of his side in his city: what officers before him left for whoever came next
        std::vector<std::string> v;
        int n = 0;
        for (auto it = notes.rbegin(); it != notes.rend() && n < 60; ++it)
            if (it->faction == me->faction && sameCity(it->theatre, me->theatre)) { v.push_back(net::joinSub({std::to_string(it->id), std::to_string(it->time), it->by, it->text})); n++; }
        ok(v);
    } else if (cmd == "NOTE") {
        std::string t = clean(arg(1), 500);
        if (t.size() < 3) { err("Write something."); return; }
        if (me->theatre < 0) { err("You are not posted anywhere yet."); return; }
        if (me->muteUntil > now) { err("You are muted."); return; }
        int recent = 0;
        for (auto& x : notes) if (lower(x.by) == lower(me->name) && now - x.time < 3600) recent++;
        if (recent >= 3) { err("Three notes an hour is enough."); return; }
        Note x; x.id = nextNote++; x.time = now; x.faction = me->faction; x.theatre = cityKey(me->theatre); x.by = me->name; x.text = t;
        notes.push_back(x);
        while (notes.size() > 3000) notes.erase(notes.begin());
        saveNotesJoints();
        ok({std::to_string(x.id)});
    } else if (cmd == "NOTE_DEL") {
        int id = atoi(arg(1).c_str());
        for (size_t i = 0; i < notes.size(); i++) if (notes[i].id == id) {
            if (lower(notes[i].by) != lower(me->name) && !(me->title == "Head" && notes[i].faction == me->faction)) { err("Only its writer, or the head of the side, takes a note down."); return; }
            notes.erase(notes.begin() + (long)i); saveNotesJoints(); ok({}); return;
        }
        err("No such note.");
    } else if (cmd == "PRIORITY") {
        // the head of a side sets the month's priority line: material in it counts for a fifth more, for everybody on the side
        int sec = atoi(arg(1).c_str());
        if (me->title != "Head" || !isOfficer(*me)) { err("Only the head of your side sets its priority."); return; }
        if (sec < 0 || sec > 3) { err("Choose a line."); return; }
        Priority& p = prio[me->faction];
        p.sector = sec; p.until = worldDay() + 30; p.by = me->name;
        for (auto& kv : accounts) if (kv.second.faction == me->faction && isOfficer(kv.second) && kv.second.saveVer > 0)
            pushEvent(kv.second.name, {"PRIORITY", std::to_string(sec), std::to_string(p.until), me->name});
        static const char* const LINE[] = {"political", "military", "scientific and technical", "security"};
        post("server", "faction:" + std::to_string(me->faction), me->name + " makes the " + LINE[sec] + " line the side's priority until " + fmtDay(p.until) + ".");
        saveNotesJoints();
        ok({});
    } else if (cmd == "JOINT_OFFER") {
        // a joint operation against one of his contacts, offered to a colleague of his side in his city
        Account* t = acc(arg(1));
        int pid = atoi(arg(2).c_str());
        std::string pname = clean(arg(3), 80);
        if (!isOfficer(*me) || !t || t == me || t->faction != me->faction || !isOfficer(*t) || t->saveVer == 0) { err("Only a colleague of your own side, with a career, can join you."); return; }
        if (!sameCity(t->theatre, me->theatre)) { err("He is not in your city."); return; }
        for (auto& j : joints) if ((j.state == 0 || j.state == 1) && lower(j.a) == lower(me->name) && j.personId == pid) { err("There is already a joint operation against him."); return; }
        Joint j; j.id = nextJoint++; j.a = me->name; j.b = t->name; j.personId = pid; j.personName = pname; j.created = now;
        joints.push_back(j);
        saveNotesJoints();
        post("server", "to:" + t->name, me->name + " asks you to work " + pname + " with him, as a joint operation. Accept or decline on the Online screen (Joint operations).");
        ok({std::to_string(j.id)});
    } else if (cmd == "DEFECTOR_ASK") {
        // the defector you are bringing out: a colleague of your side in ANOTHER city receives him at the other end
        Account* t = acc(arg(1));
        if (!isOfficer(*me) || !t || t == me || t->faction != me->faction || !isOfficer(*t) || t->saveVer == 0) { err("Only a colleague of your own side, with a career, can receive him."); return; }
        if (sameCity(t->theatre, me->theatre)) { err("The other end of the route must be in another city."); return; }
        Sim ms;
        std::vector<uint8_t> md;
        if (!readSave(me->name, md) || !ms.load(md) || (ms.g.dfStage != 2 && ms.g.dfStage != 3)) { err("You have no defector on his way out (your last saved game)."); return; }
        for (auto& j : joints) if ((j.state == 0 || j.state == 1) && j.personId == DF_JOINT && lower(j.a) == lower(me->name)) { err("You have already asked a colleague."); return; }
        Joint j; j.id = nextJoint++; j.a = me->name; j.b = t->name; j.personId = DF_JOINT; j.personName = ms.g.dfName; j.created = now; j.base = ms.g.dfDone;
        joints.push_back(j);
        saveNotesJoints();
        post("server", "to:" + t->name, me->name + " is bringing out a Western officer who has asked to come over, and asks you to receive him at your end. Accept or decline on the Online screen (Joint operations).");
        ok({std::to_string(j.id)});
    } else if (cmd == "JOINTS") {
        std::vector<std::string> v;
        for (auto& j : joints) if (lower(j.a) == lower(me->name) || lower(j.b) == lower(me->name))
            v.push_back(net::joinSub({std::to_string(j.id), j.a, j.b, j.personName, std::to_string(j.state), std::to_string(j.created)}));
        ok(v);
    } else if (cmd == "JOINT_ACCEPT" || cmd == "JOINT_DECLINE") {
        int id = atoi(arg(1).c_str());
        for (auto& j : joints) if (j.id == id && lower(j.b) == lower(me->name) && j.state == 0) {
            if (cmd == "JOINT_DECLINE") { j.state = 4; post("server", "to:" + j.a, me->name + " declines the joint operation against " + j.personName + "."); }
            else if (j.personId == DF_JOINT) {
                j.state = 1;
                Account* aa = acc(j.a);
                pushEvent(j.a, {"DFHELP", std::to_string(j.id), j.b, THEATRES[std::max(0, std::min((int)THEATRES.size() - 1, me->theatre))].city});
                pushEvent(j.b, {"DFHELPB", std::to_string(j.id), j.a, aa ? THEATRES[std::max(0, std::min((int)THEATRES.size() - 1, aa->theatre))].city : "his city"});
                gaz(me->faction, j.b + " is preparing a reception for somebody.");
            } else {
                j.state = 1;
                pushEvent(j.a, {"JOINT", std::to_string(j.id), std::to_string(j.personId), j.b});
                pushEvent(j.b, {"JOINTB", std::to_string(j.id), j.a, j.personName});
                gaz(me->faction, j.a + " and " + j.b + " are working a man together.");
            }
            saveNotesJoints();
            ok({});
            return;
        }
        err("No such offer.");
    } else if (cmd == "REPORT") {
        // a player reports a message to the administrator: it goes on the admin pages' Reports list
        int64_t id = atoll(arg(1).c_str());
        const Msg* m = nullptr;
        for (auto& x : msgs) if (x.id == id) m = &x;
        if (!m || !canSee(*me, *m)) { err("No such message."); return; }
        for (auto& r : reports) if (r.msgId == id && lower(r.by) == lower(me->name)) { err("You have reported it already."); return; }
        Report r; r.id = nextReport++; r.time = now; r.msgId = id; r.by = me->name; r.from = m->from; r.channel = m->channel; r.text = m->text; r.reason = clean(arg(2), 200);
        reports.push_back(r);
        saveReports();
        logf("report: " + me->name + " reports a message by " + m->from + " (" + r.reason + ")");
        ok({});
    } else if (cmd == "MSGS") {
        int64_t since = atoll(arg(1).c_str());
        std::vector<std::string> v = {std::to_string(nextMsgId - 1)};
        int n = 0;
        for (auto it = msgs.rbegin(); it != msgs.rend() && n < 300; ++it) {
            if (it->id <= since) break;
            if (!canSee(*me, *it) || deletedMsgs.count(it->id)) continue;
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
            v.push_back(net::joinSub({c.name, c.owner, c.desc, net::joinSub(std::vector<std::string>(c.members.begin(), c.members.end()), ','), c.invites.count(me->name) ? "1" : "0", c.members.count(me->name) ? fstr("%.0f", c.funds) : std::string()}));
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
        } else if (sub == "DEPOSIT") {
            // money from his safe into the corporation's treasury (his game has already taken it out), in roubles
            auto it = corps.find(lower(me->corp));
            int amount = atoi(arg(2).c_str());
            if (it == corps.end()) { err("You belong to no corporation."); return; }
            if (amount <= 0 || amount > 100000) { err("How much?"); return; }
            int th = me->theatre >= 0 && me->theatre < N_THEATRE ? me->theatre : TH_LONDON;
            double rub = amount / std::max(0.01f, THEATRES[th].price);
            it->second.funds += rub;
            dirtyCorp = true;
            post("server", "corp:" + it->second.name, me->name + fstr(" puts %.0f roubles into the treasury (it holds %.0f).", rub, it->second.funds));
            ok({fstr("%.0f", it->second.funds)});
        } else if (sub == "PAY") {
            // the owner pays a member out of the treasury: it arrives in his safe in the local currency
            auto it = corps.find(lower(me->corp));
            Account* t = acc(arg(2));
            double rub = atof(arg(3).c_str());
            if (it == corps.end() || it->second.owner != me->name) { err("Only the owner pays out of the treasury."); return; }
            if (!t || !it->second.members.count(t->name)) { err("He is not a member."); return; }
            if (rub <= 0 || rub > it->second.funds) { err("The treasury does not hold that much."); return; }
            if (t->saveVer == 0 || !isOfficer(*t)) { err("He has no career to pay into."); return; }
            int th = t->theatre >= 0 && t->theatre < N_THEATRE ? t->theatre : TH_LONDON;
            it->second.funds -= rub;
            dirtyCorp = true;
            pushEvent(t->name, {"MONEY", std::to_string((int)std::lround(rub * THEATRES[th].price)), "From the treasury of " + it->second.name + "."});
            post("server", "corp:" + it->second.name, me->name + fstr(" pays %.0f roubles to ", rub) + t->name + fstr(" (the treasury holds %.0f).", it->second.funds));
            ok({fstr("%.0f", it->second.funds)});
        } else err("CREATE, INVITE, JOIN, LEAVE, KICK, DEPOSIT or PAY.");
    } else if (cmd == "EVENTS") {
        // what other players have done to this career, for the game to apply
        int64_t since = atoll(arg(1).c_str());
        if (since > me->appliedSeq) { me->appliedSeq = since; dirtyAcc = true; }
        std::vector<std::string> v;
        for (auto& e : events) if (e.to == lower(me->name) && e.seq > since) {
            std::vector<std::string> x = {std::to_string(e.seq)};
            x.insert(x.end(), e.f.begin(), e.f.end());
            for (auto& y : x) y = clean(y, 2000);
            v.push_back(net::joinSub(x));
        }
        ok(v);
    } else if (cmd == "TARGETS") {
        std::vector<std::string> v;
        for (auto& t : targets) if (sameCity(t.theatre, me->theatre)) v.push_back(net::joinSub({t.key, t.name, t.job, t.employer, t.takenBy.empty() ? "" : (me->faction == F_SEC ? t.takenBy : "taken")}));
        ok(v);
    } else if (cmd == "SETHELP") {
        me->helpOn = arg(1) == "1";
        dirtyAcc = true;
        ok({});
    } else if (cmd == "FAVOUR_CS") {
        // ask a colleague to cover your back; his standing setting answers, whether he is here or not
        Account* t = acc(arg(1));
        int day = atoi(arg(2).c_str()), mask = atoi(arg(3).c_str()) & 7;
        if (!isOfficer(*me) || !t || t == me || t->faction != me->faction || !isOfficer(*t) || t->recalled) { err("Only a colleague of your own side can cover you."); return; }
        if (!sameCity(t->theatre, me->theatre)) { err("He is not in your city."); return; }
        if (!mask || day < worldDay() || day > worldDay() + 7) { err("Ask for blocks of a day in the coming week."); return; }
        if (!t->helpOn) { err(t->name + " does not cover colleagues at present."); return; }
        if (t->helpDay == day) { err(t->name + " is already covering somebody that day."); return; }
        t->helpDay = day;
        pushEvent(me->name, {"HELP", std::to_string(day), std::to_string(mask), t->name});
        pushEvent(t->name, {"HELPED", me->name, std::to_string(day)});
        post("server", "to:" + t->name, me->name + " asked you to cover him on " + fmtDay(day) + ". Your standing order says yes; you will be there.");
        dirtyAcc = true;
        ok({t->name});
    } else if (cmd == "GIVE") {
        // a contact or an agent handed to a colleague, file and all
        Account* t = acc(arg(1));
        if (!isOfficer(*me) || !t || t == me || t->faction != me->faction || t->recalled || t->saveVer == 0) { err("Only a colleague of your own side with a career can take a file."); return; }
        if (arg(2).size() < 8) { err("No file."); return; }
        pushEvent(t->name, {"GIFT", arg(2), me->name});
        post("server", "to:" + t->name, me->name + " has handed you a file.");
        ok({});
    } else if (cmd == "GAZETTE") {
        std::vector<std::string> v;
        int n = 0;
        for (auto it = gazette.rbegin(); it != gazette.rend() && n < 80; ++it) {
            if (it->faction >= 0 && it->faction != me->faction) continue;
            v.push_back(net::joinSub({std::to_string(it->time), std::to_string(it->faction), it->text}));
            n++;
        }
        ok(v);
    } else if (cmd == "BOARD") {
        // the honour board of his own side, and the plan; for everybody, each side's total for the month
        std::vector<std::string> v;
        int f = me->faction;
        v.push_back(net::joinSub({"PLAN", fstr("%.0f", plans[f].progress), fstr("%.0f", plans[f].target), std::to_string((plans[f].month + 1) * 30)}));
        if (prio[f].sector >= 0 && prio[f].until >= worldDay()) v.push_back(net::joinSub({"PRIO", std::to_string(prio[f].sector), std::to_string(prio[f].until), prio[f].by}));
        for (int k = 0; k < N_FACTION; k++) v.push_back(net::joinSub({"SIDE", FACTION[k], fstr("%.0f", plans[k].progress), fstr("%.0f", eraScore[k])}));
        std::vector<const Account*> mine;
        for (auto& kv : accounts) if (kv.second.faction == f && isOfficer(kv.second)) mine.push_back(&kv.second);
        std::sort(mine.begin(), mine.end(), [](const Account* x, const Account* y) { return x->monthValue > y->monthValue; });
        for (auto* a : mine) v.push_back(net::joinSub({"OFF", a->name, a->rank, fstr("%.0f", a->monthValue), fstr("%.0f", a->careerValue), a->recalled ? "1" : "0"}));
        ok(v);
    } else if (cmd == "DENOUNCE") {
        // an officer reports a colleague of his own side to Directorate K
        Account* t = acc(arg(1));
        if (!isOfficer(*me)) { err("Only officers of the KGB or the GRU report their colleagues."); return; }
        if (!t || t->faction != me->faction || t == me) { err("He is not a colleague of yours."); return; }
        if (!t->doubledBy.empty()) {
            pushEvent(t->name, {"RECALL", "Directorate K acted on a report by a colleague, " + me->name + "."});
            pushEvent(me->name, {"STANDING", "15", "Directorate K confirms your report on " + t->name + ". The Chairman has been told of your part."});
            report(t->doubledBy, t->name + " has been taken by his own side, on the word of " + me->name + ". You will hear nothing more from him.");
            desk(t->doubledBy).turned = std::max(0, desk(t->doubledBy).turned);
            t->doubledBy.clear(); t->recalled = true;
            post("server", "faction:" + std::to_string(me->faction), t->name + " has been recalled to Moscow. " + me->name + " is commended.");
        } else {
            pushEvent(me->name, {"STANDING", "-12", "Directorate K finds no grounds whatever for your report on " + t->name + ". You are reminded that unfounded suspicion damages a collective."});
            pushEvent(t->name, {"CABLE", "Directorate K", "An inquiry", "You were the subject of an inquiry, on the report of a colleague. It found nothing. You may draw your own conclusions about the colleague."});
            post("server", "faction:" + std::to_string(me->faction), me->name + " reported " + t->name + " to Directorate K. Nothing was found.");
        }
        dirtyAcc = true;
        ok({});
    } else if (cmd.rfind("CI_", 0) == 0) {
        // the counter-intelligence desk: only for officers of the security service
        if (me->faction != F_SEC) { err("That is the security service's business."); return; }
        CiDesk& d = desk(me->name);
        int wd = worldDay();
        auto target = [&](const std::string& n) -> Account* { Account* t = acc(n); return t && isOfficer(*t) && sameCity(t->theatre, me->theatre) && !t->recalled ? t : nullptr; };
        if (cmd == "CI_STATE") {
            std::vector<std::string> v = {std::to_string(wd), std::to_string(d.expelled), std::to_string(d.arrested), std::to_string(d.turned)};
            for (auto& kv : accounts) {
                const Account& a = kv.second;
                if (!isOfficer(a) || !sameCity(a.theatre, me->theatre) || a.recalled) continue;
                int ev = d.evidence.count(a.name) ? d.evidence.at(a.name) : 0;
                v.push_back(net::joinSub({"O", a.name, FACTION[a.faction], a.rank, std::to_string(ev), a.conn >= 0 ? "1" : "0", std::to_string(a.x), std::to_string(a.y), std::to_string(a.district), a.doubledBy == me->name ? "1" : "0"}));
            }
            for (int i = 0; i < 3; i++) v.push_back(net::joinSub({"T", std::to_string(i), std::to_string(d.teams[i].day), d.teams[i].target, std::to_string(d.teams[i].mask)}));
            for (auto& kv : d.sites) for (auto& x : kv.second) v.push_back(net::joinSub({"S", kv.first, std::to_string(x.first), clean(x.second, 200)}));
            for (auto& kv : d.persons) for (auto& x : kv.second) v.push_back(net::joinSub({"P", kv.first, std::to_string(x.first), clean(x.second, 200), d.investigated.count(kv.first + ":" + std::to_string(x.first)) ? "1" : "0"}));
            for (auto& t : targets) if (sameCity(t.theatre, me->theatre)) v.push_back(net::joinSub({"G", t.key, t.name, t.job, t.employer, t.takenBy}));
            int n = 0;
            for (auto it = d.reports.rbegin(); it != d.reports.rend() && n < 120; ++it, ++n) v.push_back(net::joinSub({"R", std::to_string(it->first), clean(it->second, 500)}));
            ok(v);
        } else if (cmd == "CI_ASSIGN") {
            int team = atoi(arg(1).c_str()), mask = atoi(arg(3).c_str()) & 7, off = std::max(0, std::min(1, atoi(arg(4).c_str())));
            Account* t = target(arg(2));
            if (team < 0 || team > 2) { err("You have three teams."); return; }
            if (!t) { err("He is not an officer in this city."); return; }
            if (!mask) { err("Choose the blocks of the day."); return; }
            int day = wd + off;
            d.teams[team].day = day; d.teams[team].target = t->name; d.teams[team].mask = mask;
            int quality = 55 + 4 * std::min(6, d.expelled + d.arrested + d.turned);
            pushEvent(t->name, {"COVER", std::to_string(day), std::to_string(mask), std::to_string(quality), me->name});
            std::string blocks = std::string(mask & 1 ? "morning " : "") + (mask & 2 ? "afternoon " : "") + (mask & 4 ? "evening" : "");
            report(me->name, fstr("Team %d is on ", team + 1) + t->name + " on " + fmtDay(day) + " (" + blocks + ").");
            ok({});
        } else if (cmd == "CI_STAKE") {
            Account* t = target(arg(1));
            int sid = atoi(arg(2).c_str());
            if (!t || !d.sites[t->name].count(sid)) { err("You know of no such place of his."); return; }
            pushEvent(t->name, {"STAKE", std::to_string(sid), me->name});
            d.evidence[t->name] = std::max(0, d.evidence[t->name] - 5);
            report(me->name, "Observation post set up at " + d.sites[t->name][sid] + ". If he comes back to it, we will have him.");
            ok({});
        } else if (cmd == "CI_INVESTIGATE") {
            Account* t = target(arg(1));
            int pid = atoi(arg(2).c_str());
            if (!t || !d.persons[t->name].count(pid)) { err("You know of no such man of his."); return; }
            std::string key = t->name + ":" + std::to_string(pid);
            if (d.investigated.count(key)) { err("He is already under investigation."); return; }
            d.investigated.insert(key);
            pushEvent(t->name, {"INVESTIGATE", std::to_string(pid), "30", me->name});
            report(me->name, "Investigation opened into " + d.persons[t->name][pid] + ": his office, his telephone, his bank.");
            ok({});
        } else if (cmd == "CI_EXPEL") {
            Account* t = target(arg(1));
            if (!t) { err("He is not an officer in this city."); return; }
            int ev = d.evidence[t->name];
            if (ev < 100) { err(fstr("The Foreign Office will not act on what you have (%d/100). More evidence.", ev)); return; }
            pushEvent(t->name, {"EXPEL", me->name});
            d.evidence[t->name] = 0;
            d.expelled++;
            eraScore[F_SEC] += 25; dirtySoc = true;
            t->recalled = true;
            post("server", "world", "The Foreign Office has declared " + t->name + " persona non grata for 'activities incompatible with his diplomatic status'.");
            report(me->name, t->name + " is declared persona non grata.");
            dirtyAcc = true;
            ok({});
        } else if (cmd == "CI_PITCH") {
            Account* t = target(arg(1));
            if (!t) { err("He is not an officer in this city."); return; }
            if (!t->doubledBy.empty()) { err(t->doubledBy == me->name ? "He is already yours." : "Somebody else got to him."); return; }
            if (d.evidence[t->name] < 40) { err("You need something to talk to him about: evidence of 40 at least."); return; }
            for (auto& kv : pitches) if (kv.second.open && kv.second.target == t->name) { err("He has an approach to answer already."); return; }
            Pitch p; p.id = nextPitch++; p.ci = me->name; p.target = t->name; p.text = clean(arg(2), 300);
            if (p.text.empty()) p.text = "We know what you do, and so far nobody else does. It could stay that way. And there would be money.";
            pitches[p.id] = p;
            dirtyTg = true;
            pushEvent(t->name, {"PITCH", std::to_string(p.id), me->name, p.text});
            d.evidence[t->name] -= 20;
            report(me->name, "The approach has been made to " + t->name + ". He will answer in his own time.");
            ok({});
        } else if (cmd == "CI_CITY") {
            // the service moves an officer's desk to another city: his teams start again from nothing there
            int c = atoi(arg(1).c_str());
            bool okc = false;
            for (int x : CITIES) if (x == c) okc = true;
            if (!okc) { err("No such city."); return; }
            me->home = me->theatre = c;
            for (auto& t : d.teams) t = CiDesk::Team();
            dirtyAcc = true;
            report(me->name, "Your desk is now in " + std::string(THEATRES[c].city) + ".");
            ok({});
        } else if (cmd == "CI_WATCH") {
            // a team on one of the world's targets: if somebody runs him, it leads back to him
            std::string key = arg(1);
            Target* tg = nullptr;
            for (auto& t : targets) if (t.key == key) tg = &t;
            if (!tg) { err("No such man."); return; }
            if (tg->takenBy.empty() || tg->takenPerson < 0) { report(me->name, "Your team on " + tg->name + " found nothing: home, office, home. He leads a blameless life, for now."); ok({}); return; }
            Account* owner = acc(tg->takenBy);
            if (!owner) { ok({}); return; }
            std::string k2 = owner->name + ":" + std::to_string(tg->takenPerson);
            if (!d.investigated.count(k2)) {
                d.investigated.insert(k2);
                d.persons[owner->name][tg->takenPerson] = tg->name + ", " + tg->job;
                d.evidence[owner->name] = std::min(150, d.evidence[owner->name] + 25);
                pushEvent(owner->name, {"INVESTIGATE", std::to_string(tg->takenPerson), "35", me->name});
            }
            report(me->name, "Your team on " + tg->name + ": he took a long way home, and on the way met " + owner->name + " (" + FACTION[owner->faction] + "). He is somebody's agent, and now we know whose.");
            ok({});
        } else err("Unknown desk command.");
    } else err("Unknown command.");
}

// ============================================================================ officers played by the server
// A world of three players is a quiet one. The server keeps --bots officers of each side in every city (and a
// security officer's desk in each): their careers are real careers, played on the clock by their deputies exactly as an
// absent player's is; they walk about the grid by day, compete for the world's targets, cover colleagues who ask, put
// teams on officers, expel the careless, make the odd approach, and talk on the channels. WHO marks them.
static uint64_t botRs = 0;
static int brnd(int n) { if (!botRs) botRs = (uint64_t)net::unixNow() * 0x9E3779B97F4A7C15ull | 1; botRs ^= botRs << 13; botRs ^= botRs >> 7; botRs ^= botRs << 17; return n <= 0 ? 0 : (int)(botRs % (uint64_t)n); }

/** A new career in the world: today's date, the city chosen, on the world's clock. */
static std::vector<uint8_t> worldCareer(const std::string& name, int city, uint64_t seed, int agency = 0) {
    Sim s;
    Sim::CareerOpts o;
    o.start = city; o.worldDay = worldDay(); o.worldEnd = worldToDay(); o.agency = agency;
    s.newCareer(seed, name, o);
    s.g.wantRealtime = true;
    s.startRealtime(net::unixNow());
    s.g.rtStart = worldStart;
    s.g.rtMin0 = (int64_t)worldFromDay() * 1440 + 8 * 60;
    return s.save();
}
static std::string botName(int faction, int city) {
    const Theatre& t = THEATRES[Sim::worldCity(city, worldDay())];
    for (int k = 0; k < 200; k++) {
        std::string n = faction == F_SEC ? std::string(t.last[(size_t)brnd((int)t.last.size())]) : std::string(RU_LAST[(size_t)brnd((int)RU_LAST.size())]);
        if (k > 40) n += std::to_string(2 + brnd(8));
        if (net::validName(n) && !acc(n)) return n;
    }
    return "Officer" + std::to_string(brnd(100000));
}
static const char* const SAY_OFFICER[] = {
    "Fog on the river again this morning. Good weather for some kinds of work.",
    "The watchers have had a car outside the Embassy all week. Same two men. They must be bored stiff.",
    "Has anyone found a barber in %s who does not talk?",
    "The ambassador's reception on Thursday: who is going? I need someone to talk to the attache's wife.",
    "Centre wants another assessment by Friday. Of course it does.",
    "Quiet week. Too quiet. I do not like it.",
    "If anyone has a spare roll of film, I will owe you a bottle.",
    "Somebody in the trade mission talks too much on the telephone. You know who you are.",
    "The new requirements came in. Half of them are last year's with the dates changed.",
    "Walked past the old flat in %s today. They have painted the door.",
    "Three hours in a cinema for a man who never came. The film was terrible as well.",
    "Word is the other side has new people in %s. Watch your routes.",
};
static const char* const SAY_SEC[] = {
    "Another slow week in %s. Somebody on the other side is being careful.",
    "The car pool has given us the green Austin again. Every Soviet in the city knows it by now.",
    "Reminder: logs to the desk by Friday, legible this time.",
    "One of theirs took a very long way home last night. We will see.",
};
static const char* const REPLY[] = {
    "Not on an open line.", "Later. Not here.", "I will see you at the usual place.", "Understood.", "Ask me again on Thursday.", "Who is asking?",
};

static void tendBots() {
    if (botsPerSide <= 0) return;
    int64_t now = net::unixNow();
    int wd = worldDay();
    // enough of them, in every city
    for (int c : CITIES)
        for (int f : {F_KGB, F_GRU, F_SEC, F_FRIENDS}) {
            bool german = c == TH_BERLIN1 || c == TH_BONN || c == TH_VIENNA;
            if (f == F_FRIENDS && (!german || wd >= dayOf(1990, 10, 3))) continue;      // the friends work the Germanies and Vienna, while their state lasts
            int want = f == F_SEC ? 1 : f == F_FRIENDS ? 1 : botsPerSide, have = 0;
            for (auto& kv : accounts) if (kv.second.ai && kv.second.faction == f && sameCity(kv.second.home, c)) have++;
            for (; have < want; have++) {
                Account a;
                a.name = botName(f, c); a.faction = f; a.ai = true; a.home = c; a.theatre = c; a.created = now; a.lastSeen = now;
                a.salt = net::randomHex(16); a.hash = passHash(a.salt, net::randomHex(16));
                a.title = "Officer";
                a.aiNextSay = now + 600 + brnd(6 * 3600);
                accounts[lower(a.name)] = a;
                dirtyAcc = true;
                logf("server officer " + a.name + " (" + FACTION[f] + ", " + THEATRES[c].city + ")");
            }
        }
    static int64_t lastWalk = 0, lastCi = 0;
    static int64_t replied = -1;
    if (replied < 0) replied = nextMsgId - 1;          // what was said before the server started is not answered
    for (auto& kv : accounts) {
        Account& a = kv.second;
        if (!a.ai) continue;
        // a career, if he has none or his last is over
        if (isOfficer(a)) {
            bool need = a.saveVer == 0;
            if (!need && a.lastPhase == PH_OVER) need = true;
            if (need) {
                if (a.faction == F_FRIENDS && wd >= dayOf(1990, 10, 3)) continue;
                writeSave(a.name, worldCareer(a.name, a.home, (uint64_t)now * 31 + (uint64_t)brnd(1 << 20), a.faction == F_FRIENDS ? 2 : 0));
                a.saveVer++; a.theatre = Sim::worldCity(a.home, wd); a.day = wd; a.lastPhase = PH_PLAY; a.rank = RANK[0];
                a.lastAdvance = 0;
                dirtyAcc = true;
            }
        }
        // presence: about the city by day, at the Embassy by night
        if (now - lastWalk >= 60) {
            int64_t mins = 8 * 60 + (now - worldStart) * Sim::RT_SPEED / 60;
            int hour = (int)((mins % 1440) / 60);
            Sim t; t.g.theatre = Sim::worldCity(a.theatre >= 0 ? a.theatre : a.home, wd);
            if (hour < 8 || hour >= 21) t.embassyCell(a.x, a.y);
            else if (a.x < 0 || brnd(3) == 0) { a.x = brnd(Sim::GRID_W); a.y = brnd(Sim::GRID_H); }
            else { a.x = std::max(0, std::min(Sim::GRID_W - 1, a.x + brnd(5) - 2)); a.y = std::max(0, std::min(Sim::GRID_H - 1, a.y + brnd(5) - 2)); }
            a.district = t.cellDistrict(a.x, a.y);
            a.day = wd;
            if (a.faction == F_SEC) a.theatre = a.home;
        }
        // talk on the channels now and then
        if (now >= a.aiNextSay) {
            a.aiNextSay = now + 3 * 3600 + brnd(9 * 3600);
            const char* line = a.faction == F_SEC ? SAY_SEC[brnd(4)] : SAY_OFFICER[brnd(12)];
            std::string dist = THEATRES[Sim::worldCity(a.home, wd)].district[brnd(8)];
            post(a.name, brnd(4) == 0 ? "world" : "faction:" + std::to_string(a.faction), fstr(line, dist.c_str()));
        }
    }
    if (now - lastWalk >= 60) lastWalk = now;
    // joint operations: a server officer takes up a colleague's offer at once; and now and then asks a colleague to join him
    for (auto& j : joints) if (j.state == 0) if (Account* b = acc(j.b)) if (b->ai && now - j.created > 20) {
        j.state = 1;
        pushEvent(j.a, {"JOINT", std::to_string(j.id), std::to_string(j.personId), j.b});
        post(b->name, "to:" + j.a, "Agreed. I will be behind you at every meeting with him.");
        gaz(b->faction, j.a + " and " + j.b + " are working a man together.");
        saveNotesJoints();
    }
    for (auto& kv : accounts) {
        Account& a = kv.second;
        if (!a.ai || !isOfficer(a) || a.saveVer == 0 || now < a.aiNextJoint) continue;
        a.aiNextJoint = now + 8 * 3600 + brnd(16 * 3600);
        if (a.aiNextJoint - now > 0 && brnd(3)) continue;          // not every time
        Account* partner = nullptr;
        for (auto& kx : accounts) {
            Account& h = kx.second;
            if (h.ai || h.faction != a.faction || !isOfficer(h) || h.saveVer == 0 || h.banned || !sameCity(h.theatre, a.theatre) || now - h.lastSeen > 7 * 86400) continue;
            bool busy = false;
            for (auto& j : joints) if ((j.state == 0 || j.state == 1) && (lower(j.b) == lower(h.name) || lower(j.a) == lower(h.name))) busy = true;
            if (!busy) { partner = &h; break; }
        }
        if (!partner) continue;
        std::vector<uint8_t> d;
        Sim s;
        if (!readSave(a.name, d) || !s.load(d)) continue;
        const Person* cand = nullptr;
        for (auto& p : s.g.persons) if (p.live() && p.stage != AGENT && p.jointWith.empty() && p.meetings >= 1) { cand = &p; break; }
        if (!cand) continue;
        Joint j; j.id = nextJoint++; j.a = a.name; j.b = partner->name; j.personId = cand->id; j.personName = cand->name + ", " + cand->job; j.created = now;
        joints.push_back(j);
        saveNotesJoints();
        post(a.name, "to:" + partner->name, "I have a man I am working on: " + j.personName + ". I could use another pair of eyes on him. Will you come in with me? (Joint operations, on the Online screen.)");
    }
    // a cable to one of them gets an answer of sorts
    std::vector<std::pair<std::string, std::string>> answers;
    for (auto& m : msgs) {
        if (m.id <= replied) continue;
        replied = m.id;
        if (m.channel.rfind("to:", 0) != 0) continue;
        Account* to = acc(m.channel.substr(3));
        Account* from = acc(m.from);
        if (to && to->ai && from && !from->ai) answers.push_back({to->name, from->name});
    }
    for (auto& x : answers) post(x.first, "to:" + x.second, REPLY[brnd(6)]);
    // the security officers' desks, once a game day or so (every three and a half real hours)
    if (now - lastCi < 3 * 3600 + 1800 && lastCi) return;
    lastCi = now;
    for (auto& kv : accounts) {
        Account& ci = kv.second;
        if (!ci.ai || ci.faction != F_SEC) continue;
        CiDesk& d = desk(ci.name);
        std::vector<Account*> mark;
        for (auto& kx : accounts) { Account& t = kx.second; if (isOfficer(t) && !t.recalled && t.saveVer > 0 && sameCity(t.theatre, ci.home)) mark.push_back(&t); }
        if (mark.empty()) continue;
        // teams on the most promising, with a little chance in it; new arrivals are left a week to settle in
        std::map<Account*, int> w;
        for (Account* t : mark) w[t] = d.evidence[t->name] + brnd(30);
        std::sort(mark.begin(), mark.end(), [&](Account* x, Account* y) { return w[x] > w[y]; });
        int teams = 0;
        for (Account* t : mark) {
            if (teams >= 2) break;
            if (now - t->created < 2 * 86400 && !t->ai) continue;
            int mask = 1 << brnd(3);
            if (brnd(3) == 0) mask |= 1 << brnd(3);
            d.teams[teams].day = wd + 1; d.teams[teams].target = t->name; d.teams[teams].mask = mask;
            pushEvent(t->name, {"COVER", std::to_string(wd + 1), std::to_string(mask), std::to_string(45 + 3 * std::min(6, d.expelled + d.arrested + d.turned)), ci.name});
            teams++;
        }
        for (Account* t : mark) {
            int ev = d.evidence[t->name];
            if (ev >= 100) {                                  // enough for the Foreign Office
                pushEvent(t->name, {"EXPEL", ci.name});
                d.evidence[t->name] = 0; d.expelled++; t->recalled = true;
                eraScore[F_SEC] += 25; dirtySoc = dirtyAcc = true;
                post("server", "world", "The Foreign Office has declared " + t->name + " persona non grata for 'activities incompatible with his diplomatic status'.");
                gaz(-1, "NEWSPAPERS: " + t->name + " of the Soviet mission in " + std::string(THEATRES[Sim::worldCity(ci.home, wd)].city) + " is expelled.");
                break;
            }
            if (!d.sites[t->name].empty() && ev >= 50 && brnd(3) == 0) {
                auto it = d.sites[t->name].begin(); std::advance(it, brnd((int)d.sites[t->name].size()));
                pushEvent(t->name, {"STAKE", std::to_string(it->first), ci.name});
                d.evidence[t->name] = std::max(0, ev - 5);
            }
            for (auto& px : d.persons[t->name]) {
                std::string key = t->name + ":" + std::to_string(px.first);
                if (d.investigated.count(key) || brnd(4)) continue;
                d.investigated.insert(key);
                pushEvent(t->name, {"INVESTIGATE", std::to_string(px.first), "30", ci.name});
                break;
            }
            bool pending = false;
            for (auto& pk : pitches) if (pk.second.open && pk.second.target == t->name) pending = true;
            if (!pending && t->doubledBy.empty() && ev >= 45 && ev < 90 && brnd(8) == 0) {
                Pitch pk; pk.id = nextPitch++; pk.ci = ci.name; pk.target = t->name;
                pk.text = "We know what you do, and so far nobody else does. It could stay that way. And there would be money.";
                pitches[pk.id] = pk; dirtyTg = true;
                pushEvent(t->name, {"PITCH", std::to_string(pk.id), ci.name, pk.text});
                d.evidence[t->name] -= 20;
            }
        }
    }
}

// ============================================================================ the end of the war, and the next one
/** December 1991: the result goes into the hall of fame, this war's files into data/eras, and the world begins again in 1955. */
static void endEra() {
    int64_t now = net::unixNow();
    static const char* SHORT[] = {"KGB", "GRU", "Security service", "Stasi"};
    int win = 0;
    for (int f = 1; f < 4; f++) if (eraScore[f] > eraScore[win]) win = f;
    std::vector<const Account*> best;
    for (auto& kv : accounts) if (isOfficer(kv.second) && kv.second.careerValue > 0) best.push_back(&kv.second);
    std::sort(best.begin(), best.end(), [](const Account* x, const Account* y) { return x->careerValue > y->careerValue; });
    std::string top;
    for (size_t i = 0; i < best.size() && i < 3; i++) top += (i ? ", " : "") + best[i]->name + fstr(" (%s, %.0f)", SHORT[best[i]->faction], best[i]->careerValue);
    std::string ciBest;
    int ciPts = 0;
    for (auto& kv : desks) { int pts = kv.second.expelled * 25 + kv.second.arrested * 10 + kv.second.turned * 30; Account* a = acc(kv.first); if (a && pts > ciPts) { ciPts = pts; ciBest = a->name; } }
    std::vector<std::string> line = {std::to_string(era), std::to_string(worldStart), std::to_string(now), SHORT[win],
                                     fstr("KGB %.0f, GRU %.0f, Security service %.0f, Stasi %.0f", eraScore[0], eraScore[1], eraScore[2], eraScore[3]), top, ciBest};
    hall.push_back(line);
    { std::ofstream f(fs::path(dataDir) / "halloffame.tsv", std::ios::app); f << net::join(line) << "\n"; }
    post("server", "world", "25 December 1991. The red flag over the Kremlin has been lowered, and the Cold War is over. The war in this world was won by the " + std::string(SHORT[win])
         + fstr(" (KGB %.0f, GRU %.0f, Security service %.0f, Stasi %.0f).", eraScore[0], eraScore[1], eraScore[2], eraScore[3]) + (top.empty() ? "" : " Remembered: " + top + ".")
         + " It is January 1955 again; every officer begins a new career.");
    logf(fstr("the war of era %d is over: %s won", era, SHORT[win]));
    // this war's files go to the archive
    fs::path arch = fs::path(dataDir) / "eras" / ("era-" + std::to_string(era));
    std::error_code ec;
    fs::create_directories(arch, ec);
    joints.clear();
    for (auto& p : prio) p = Priority();
    saveNotesJoints();                                   // (the noticeboard stays: notes outlive wars)
    for (const char* n : {"saves", "ci", "events.tsv", "targets.tsv", "social.tsv"}) { fs::path from = fs::path(dataDir) / n; if (fs::exists(from, ec)) fs::rename(from, arch / n, ec); }
    fs::create_directories(fs::path(dataDir) / "saves", ec);
    events.clear(); targets.clear(); pitches.clear(); desks.clear(); dirtyDesks.clear(); gazette.clear(); safe.clear();
    for (auto& p : plans) p = Plan();
    for (float& x : eraScore) x = 0;
    for (auto& kv : accounts) {
        Account& a = kv.second;
        Account fresh;
        fresh.name = a.name; fresh.title = a.title; fresh.corp = a.corp; fresh.salt = a.salt; fresh.hash = a.hash; fresh.faction = a.faction;
        fresh.created = a.created; fresh.lastSeen = a.lastSeen; fresh.ai = a.ai; fresh.home = a.home; fresh.helpOn = a.helpOn; fresh.conn = a.conn;
        if (a.faction == F_SEC) fresh.theatre = a.home;
        a = fresh;
    }
    era++;
    worldStart = now;
    writeAtomic(fs::path(dataDir) / "world.tsv", "# the real moment the war began, which war this is, and the year it began in\n" + net::join({std::to_string(worldStart), std::to_string(era), "1955"}) + "\n");
    gaz(-1, "JANUARY 1955. A new war begins.");
    for (auto& kv : clients) if (!kv.second.user.empty()) { kv.second.c.send({"BYE", "The Cold War is over. A new world begins in January 1955: sign in again to begin your new career."}); kv.second.user.clear(); }
    for (auto& kv : accounts) kv.second.conn = -1;
    dirtyAcc = dirtyEv = dirtyTg = dirtySoc = true;
}

#include "admin.inc"

static void onSignal(int) { running = false; }
#ifdef _WIN32
static BOOL WINAPI onConsole(DWORD) { running = false; return TRUE; }
#endif

int main(int argc, char** argv) {
    bool setAdminPw = false;
    std::string adminPwArg;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i], v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--port") { port = atoi(v.c_str()); i++; }
        else if (a == "--data") { dataDir = v; i++; }
        else if (a == "--city") { i++; }                                 // (servers of one city: every city is open now)
        else if (a == "--name") { worldName = v; i++; }
        else if (a == "--bots") { botsPerSide = std::max(0, std::min(6, atoi(v.c_str()))); i++; }
        else if (a == "--admin-remote") adminRemote = true;
        else if (a == "--set-admin-password") { setAdminPw = true; if (!v.empty() && v.rfind("--", 0) != 0) { adminPwArg = v; i++; } }
        else if (a == "--test-era-secs") { testEraSecs = atoll(v.c_str()); i++; }     // for tests: the war ends this many seconds after it began
        else if (a == "--export-mailing") {
            // the mailing list leaves the server: appended to the file named, and emptied here
            std::string out = v, dd = dataDir;
            for (int k = i + 2; k + 1 < argc; k++) if (std::string(argv[k]) == "--data") dd = argv[k + 1];
            auto rows = readTsv(fs::path(dd) / "mailing.tsv");
            std::set<std::string> seen;
            std::ofstream f(out, std::ios::app);
            if (!f) { fprintf(stderr, "Cannot write %s\n", out.c_str()); return 1; }
            int n = 0;
            for (auto& r : rows) if (r.size() >= 2 && seen.insert(r[1]).second) { f << r[1] << "\n"; n++; }
            f.close();
            { std::ofstream z(fs::path(dd) / "mailing.tsv", std::ios::trunc); }     // emptied in place: the file keeps its owner
            printf("%d address(es) appended to %s; the server's copy is now empty.\n", n, out.c_str());
            return 0;
        }
        else if (a == "--motd") { motd = v; i++; }
        else if (a == "--tick") { tickSecs = std::max(1, atoi(v.c_str())); i++; }
        else if (a == "--lease") { leaseSecs = std::max(0, atoi(v.c_str())); i++; }
        else if (a == "--help" || a == "-h") {
            printf("rezserver - the Rezidentura world server\n\n  --port N      TCP port (default 7468)\n  --data DIR    where the world is kept (default ./data)\n"
                   "  --bots N      officers the server plays itself, per side and city (default 2, 0 for none)\n"
                   "  --export-mailing FILE   append the mailing list to FILE and empty the server's copy, then stop\n"
                   "  --set-admin-password [PW]  set the password of the admin pages (http://<address>:7468/admin); made and printed if not given\n"
                   "  --admin-remote  let the admin pages answer through the Cloudflare Tunnel as well (off: only on your own network)\n"
                   "  --name TEXT   the world's name, if not the one built in (world_config.h)\n  --motd TEXT   a line of news shown at login\n  --tick SECS   how often careers of absent players are brought up to time (default 300)\n  --lease SECS  how long after a player disconnects before the server plays on for him (default 60)\n");
            return 0;
        }
    }
    if (setAdminPw) {
        // the password for the admin pages: given, or made here and printed once
        std::string pw = adminPwArg.empty() ? makePassword() : adminPwArg;
        if (pw.size() < 8) { fprintf(stderr, "The admin password must be at least 8 characters.\n"); return 1; }
        fs::create_directories(dataDir);
        std::string salt = net::randomHex(16);
        writeAtomic(fs::path(dataDir) / "admin.tsv", "# the admin pages' password: salt and iterated hash\n" + net::join({salt, passHash(salt, pw)}) + "\n");
        printf("The admin password is now:  %s\n\nOpen http://<this machine's address on your network>:%d/admin in a browser on your own network.\n", pw.c_str(), port);
        return 0;
    }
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
    logf("Rezidentura world '" + worldName + "' - war " + std::to_string(era) + ", now " + fmtDay(worldDay()) + " - listening on port " + std::to_string(port) + ", data in " + fs::absolute(dataDir).string());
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
                Client cl; cl.id = nextId++; cl.c.s = c; cl.c.sniff(); cl.peer = peer; cl.opened = cl.lastIn = now;     // plain TCP, or WebSocket through a web proxy
                clients[cl.id] = cl;
            }
        }
        std::vector<int> gone;
        for (auto& kv : clients) {
            Client& cl = kv.second;
            if (!cl.c.pump()) { gone.push_back(cl.id); continue; }
            if (cl.c.mode == 8) { handleHttp(cl); cl.c.pump(); continue; }      // a web page: the admin pages, or the line that says what this is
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
        static int64_t lastWorld = 0;
        if (now - lastWorld >= 10) {                      // the world's targets, and putting them in careers
            lastWorld = now;
            if (worldDay() > worldToDay() || (testEraSecs > 0 && now - worldStart >= testEraSecs)) endEra();
            if (now - lastBackup >= 86400) backupNow();                     // the data folder, copied once a day
            if (mailCfg.weekly && mailReady() && now - lastDigest >= 7 * 86400) sendDigest();     // the week in the world, to the mailing list
            {   // the day's figures: the most signed in at once
                int on = 0;
                for (auto& kv : accounts) if (kv.second.conn >= 0) on++;
                DayStat& d = stats[today()];
                d.date = today();
                if (on > d.peak) d.peak = on;
                static int64_t lastStatSave = 0;
                if (now - lastStatSave > 300) { saveStats(); lastStatSave = now; }
                while (stats.size() > 400) stats.erase(stats.begin());
            }
            tendBots();
            tendTargets();
            for (auto& kv : accounts) { deliverTargets(kv.second); deliverLegacy(kv.second); }
            tendPlans();
        }
        if (now - lastFlush >= 1) {
            if (dirtyEv) {                                // forget what every career has already taken in
                events.erase(std::remove_if(events.begin(), events.end(), [](const Event& e) { auto it = accounts.find(e.to); return it == accounts.end() || e.seq <= it->second.appliedSeq; }), events.end());
                saveEvents();
            }
            if (dirtyTg) saveTargets();
            if (dirtySoc) saveSocial();
            for (auto& n : dirtyDesks) saveDesk(n);
            dirtyDesks.clear();
            if (dirtyAcc) saveAccounts();
            if (dirtyCorp) saveCorps();
            lastFlush = now;
        }
    }
    if (dirtyAcc) saveAccounts();
    if (dirtyCorp) saveCorps();
    logf("stopped.");
    return 0;
}
