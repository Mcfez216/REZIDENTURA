// sim_station.cpp - the station's development, under the day-to-day work. On the first of each month Centre makes a
// development grant on top of the operational advance. It is split across five lines: technical projects, representation,
// counter-surveillance, training and the operational reserve. Money builds a line up and the line wears down again if it
// is starved, with diminishing returns, so a balanced station does better than one that pours everything into one line.
// Finished technical projects stay with the station for the rest of the posting. Your deputy can run all of it
// (the "station's budget" and "technical projects" switches in Station management); a player who wants to can run it by hand.
#include "sim.h"
#include <cmath>

namespace {
// The projects, in the order the years make them possible. Cost in the posting's money (P units).
const Sim::Project PROJECTS[] = {
    {"Photographic laboratory in the Embassy", 1955, 60, BN_LAB, 1, -1, 0,
     "A darkroom and a technician of your own: film is developed the night it comes in, not when the Embassy's lab has time."},
    {"Representation allowance made permanent", 1955, 100, BN_SPOT, 5, BN_COVER, 10,
     "A standing budget for entertaining, signed off once by Centre instead of claimed lunch by lunch."},
    {"Language and area course for the station", 1955, 60, BN_SPOT, 3, -1, 0,
     "Evening lessons and a native teacher. Officers who can talk easily meet more people worth meeting."},
    {"Concealment workshop", 1956, 70, BN_SHAKE, 6, -1, 0,
     "Hollow bolts, false-bottomed tins, batteries that hold film: a job in the street takes less time, and less time is less risk."},
    {"Radio monitoring post in the attic", 1958, 120, BN_SIGHT, 6, -1, 0,
     "A receiver tuned to the watchers' radio nets. When a team is out, the traffic says so, even when it is in a code."},
    {"Typing pool and dictaphones", 1960, 50, BN_PAPER, 25, -1, 0,
     "Reports dictated in the car on the way back and typed by morning."},
    {"Microdot equipment", 1962, 90, BN_VALUE, 6, -1, 0,
     "A whole document reduced to a full stop: more pages from every delivery, in less space."},
    {"New cipher machines", 1965, 80, BN_CIPHER, 30, -1, 0,
     "Faster machines for the cipher room: more groups a day before the queue is held over."},
    {"A trading company as cover", 1968, 150, BN_COVER, 30, BN_SPOT, 4,
     "A firm with an office, a telephone and real business: officers placed in it have a reason to be anywhere."},
    {"Second network of safe flats", 1970, 110, BN_SHAKE, 5, BN_SIGHT, 2,
     "Flats rented through cut-outs across the city, so that no one place is used too often."},
    {"Burst transmitters for agents", 1974, 140, BN_VALUE, 4, BN_SHAKE, 3,
     "An agent's message recorded and sent in a second and a half, too short to be found by direction-finding."},
    {"Intercept of the watchers' car radios", 1976, 160, BN_SIGHT, 8, -1, 0,
     "Their cars talk to each other. Now the station listens, and knows which streets they are working tonight."},
    {"Short-range agent communications", 1980, 180, BN_SHAKE, 8, -1, 0,
     "Agent and officer pass within a few hundred metres and the message goes between two briefcases. No meeting, no drop."},
    {"Link to Centre's computerised registry", 1984, 120, BN_PAPER, 20, BN_LAB, 1,
     "Traces and file checks by teleprinter in hours instead of by pouch in weeks; less copying by hand."}};
const int NPROJ = (int)(sizeof(PROJECTS) / sizeof(PROJECTS[0]));
// what a line buys at its fullest, and how much money (in P units) it takes to get most of the way there
const float LINE_SCALE = 45;
}  // namespace

int Sim::projectCount() { return NPROJ; }
const Sim::Project& Sim::project(int i) { return PROJECTS[std::max(0, std::min(NPROJ - 1, i))]; }
bool Sim::projectIsDone(int i) const { return std::find(g.projDone.begin(), g.projDone.end(), i) != g.projDone.end(); }
bool Sim::projectOpen(int i) const { return i >= 0 && i < NPROJ && !projectIsDone(i) && dateOf(g.day).y >= PROJECTS[i].year; }
bool Sim::stationLayer() const { return !training() && !g.illegal && g.phase == PH_PLAY; }

float Sim::lineEffect(int line) const {
    if (line < 0 || line >= AL_N) return 0;
    return 1 - std::exp(-g.stock[(size_t)line] / (float)P((int)LINE_SCALE));
}

float Sim::bonus(int k) const {
    float b = perkBonus(k);                 // what you have learned yourself, with or without a station to run
    if (!stationLayer()) return b;
    for (int i : g.projDone) {
        const Project& p = PROJECTS[std::max(0, std::min(NPROJ - 1, i))];
        if (p.b1 == k) b += p.a1;
        if (p.b2 == k) b += p.a2;
    }
    float rep = lineEffect(AL_REP), cs = lineEffect(AL_CS);
    if (k == BN_SPOT) b += 10 * rep;
    if (k == BN_COVER) b += 25 * rep;
    if (k == BN_SIGHT) b += 8 * cs;
    if (k == BN_SHAKE) b += 10 * cs;
    return b;
}

int Sim::devGrantNext() const {
    float stand = 0.6f + clampf(g.standCentre, 0, 100) / 100.f;          // Centre gives more to a station it trusts
    return (int)std::lround(P(25) * (1 + 0.5f * T().role) * stand * g.sbBudget / 100.f);
}

std::array<int, AL_N> Sim::autoAlloc() const {
    std::array<int, AL_N> a{{30, 20, 20, 10, 20}};
    bool anyProject = g.projNow >= 0 || !g.projQueue.empty();
    for (int i = 0; i < NPROJ && !anyProject; i++) if (projectOpen(i)) anyProject = true;
    if (!anyProject) { a[AL_REP] += 15; a[AL_TRAIN] += 15; a[AL_TECH] = 0; }
    if (g.you.heat > 45) { a[AL_CS] += 15; a[AL_REP] -= 10; a[AL_TRAIN] -= 5; }
    if (g.funds < P(50)) { a[AL_RESERVE] += 15; a[anyProject ? AL_TECH : AL_REP] -= 15; }
    if (g.cover < 45) { a[AL_REP] += 10; a[AL_TRAIN] -= 10; }
    int sum = 0;
    for (auto& x : a) { x = std::max(0, x); sum += x; }
    if (sum <= 0) return std::array<int, AL_N>{{20, 20, 20, 20, 20}};
    int left = 100;
    for (int i = 0; i < AL_N; i++) { a[(size_t)i] = i == AL_N - 1 ? left : a[(size_t)i] * 100 / sum; left -= a[(size_t)i]; }
    if (a[AL_N - 1] < 0) { a[AL_RESERVE] = 0; }
    return a;
}

int Sim::autoProject() const {
    // the cheapest open project weighs least on the budget; among the cheap ones, sight and shaking a team come first
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < NPROJ; i++) {
        if (!projectOpen(i)) continue;
        if (std::find(g.projQueue.begin(), g.projQueue.end(), i) != g.projQueue.end() || g.projNow == i) continue;
        const Project& p = PROJECTS[i];
        float score = (float)p.cost;
        if (p.b1 == BN_SIGHT || p.b1 == BN_SHAKE) score *= 0.75f;
        if (p.b1 == BN_COVER && g.cover < 50) score *= 0.7f;
        if (p.b1 == BN_PAPER && g.paperwork > 6) score *= 0.7f;
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best;
}

std::string Sim::setAlloc(std::array<int, AL_N> a) {
    int sum = 0;
    for (auto& x : a) { x = std::max(0, std::min(100, x)); sum += x; }
    if (sum != 100) return fstr("The lines must add up to 100%% (they come to %d%%).", sum);
    g.alloc = a;
    return "";
}

std::string Sim::startProject(int i) {
    if (!stationLayer()) return "There is no station to develop here.";
    if (i < 0 || i >= NPROJ) return "No such project.";
    if (projectIsDone(i)) return std::string(PROJECTS[i].name) + " is already finished.";
    if (!projectOpen(i)) return fstr("Not before %d: the equipment does not exist yet.", PROJECTS[i].year);
    if (g.projNow == i) return std::string(PROJECTS[i].name) + " is already in hand.";
    if (std::find(g.projQueue.begin(), g.projQueue.end(), i) != g.projQueue.end()) {
        g.projQueue.erase(std::find(g.projQueue.begin(), g.projQueue.end(), i));
        return std::string(PROJECTS[i].name) + " taken off the list.";
    }
    if (g.projNow < 0) { g.projNow = i; return std::string(PROJECTS[i].name) + ": in hand. The technical line's money goes to it each month."; }
    g.projQueue.push_back(i);
    return std::string(PROJECTS[i].name) + fstr(": on the list, number %d after the one in hand.", (int)g.projQueue.size());
}

void Sim::stationMonth() {
    if (!stationLayer()) return;
    int grant = devGrantNext();
    if (g.delegate & DL_BUDGET) g.alloc = autoAlloc();
    g.devGrant = grant;
    g.devDay = g.day;
    auto cur = [this](int v) { return fstr("%d %s", v, T().currency); };
    std::string log = "Development grant for the month: " + cur(grant) + ".\n";
    // each line: what it had lately wears down by a quarter, and this month's share is added
    for (int i = 0; i < AL_N; i++) {
        int share = grant * g.alloc[(size_t)i] / 100;
        g.stock[(size_t)i] = g.stock[(size_t)i] * 0.75f + (float)share;
        if (i == AL_RESERVE && share > 0) money(share, "Development grant: operational reserve");
        if (i == AL_TECH) g.projBank += (float)share;
        log += fstr("  %-22s %3d%%  ", ALLOC_LABEL[i], g.alloc[(size_t)i]) + cur(share) + "\n";
    }
    // training: a little better every month
    float tr = lineEffect(AL_TRAIN);
    if (tr > 0.05f) {
        g.you.tradecraft = std::min(90.f, g.you.tradecraft + 1.2f * tr);
        for (auto& o : g.officers) if (!o.gone && o.role == ROLE_SUB) o.a.tradecraft = std::min(85.f, o.a.tradecraft + 1.5f * tr);
    }
    // the technical line: the project in hand, and the next one
    if (g.projNow < 0 && !g.projQueue.empty()) { g.projNow = g.projQueue.front(); g.projQueue.erase(g.projQueue.begin()); }
    if (g.projNow < 0 && (g.delegate & DL_PROJECTS)) g.projNow = autoProject();
    for (int guard = 0; guard < 4 && g.projNow >= 0; guard++) {
        const Project& p = PROJECTS[g.projNow];
        int cost = P(p.cost);
        if (g.projBank < (float)cost) {
            log += fstr("\nIn hand: %s, %d%% paid for.\n", p.name, (int)std::min(99.f, g.projBank * 100 / std::max(1, cost)));
            break;
        }
        g.projBank -= (float)cost;
        g.projDone.push_back(g.projNow);
        std::string fx = fstr("+%g%s %s", p.a1, BONUS_UNIT[p.b1], BONUS_LABEL[p.b1]);
        if (p.b2 >= 0) fx += fstr(", +%g%s %s", p.a2, BONUS_UNIT[p.b2], BONUS_LABEL[p.b2]);
        log += std::string("\nFINISHED: ") + p.name + " (" + fx + ").\n";
        cable("Centre", std::string("Technical project finished: ") + p.name, std::string(p.text) + "\n\nFrom now on: " + fx + ".");
        g.projNow = -1;
        if (!g.projQueue.empty()) { g.projNow = g.projQueue.front(); g.projQueue.erase(g.projQueue.begin()); }
        else if (g.delegate & DL_PROJECTS) g.projNow = autoProject();
    }
    if (g.projNow < 0 && g.projBank > 0) log += "\nNo project in hand: " + cur((int)g.projBank) + " waits in the technical line.\n";
    g.devLog = log;
}

/** Detection routes the watchers know too well, or have burned, are taken out of use; the best one is always kept. */
void Sim::retireWornRoutes(std::vector<std::string>& did) {
    int usable = 0;
    for (auto& s : g.sites) if (s.type == ST_ROUTE && !s.retired) usable++;
    for (auto& s : g.sites) {
        if (usable <= 1) break;
        if (s.type != ST_ROUTE || s.retired || !(s.burned || s.exposure >= 60)) continue;
        bool booked = false;
        for (auto& kv : g.plan) if (kv.first >= g.day) for (auto& o : kv.second) if (o.set && o.type == O_SDR && o.route == s.id) booked = true;
        if (booked) continue;
        s.retired = true;
        usable--;
        did.push_back(std::string("route ") + s.name + (s.burned ? " retired (burned)" : " retired (they know it)"));
    }
}
