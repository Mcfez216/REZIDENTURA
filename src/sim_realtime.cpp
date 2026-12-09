// sim_realtime.cpp - the world in real time, and the city as a grid you move about in.
//
// In a real-time career one real day is one game week: the game clock runs seven times faster than the
// clock on the wall, and it runs whether the program is open or not. A game day ends at midnight game time
// (about every three and a half real hours) and is then resolved exactly as End Day always resolved it; the
// screens catch up on the days that passed while you were away. Nothing here reads the wall clock: the
// caller passes the time in, so a server can drive the same code later.
//
// The city is a grid laid over the plan. You stand on one square; you click another and go there, on foot, by
// the Embassy car or by taxi, and the journey takes game time - real minutes. Where you stand you can look
// about you, search the neighbourhood for a new site, case a site of yours that is there, or sit in a cafe.
#include "sim.h"

const int Sim::RT_SPEED;
const int Sim::GRID_W;
const int Sim::GRID_H;

static uint32_t mix(uint32_t a, uint32_t b) { uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2)); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return h; }
static float frac01(uint32_t h) { return (h & 0xFFFFFF) / 16777216.f; }
static std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

// ============================================================================ the clock
int64_t Sim::gameMinuteAt(int64_t unixNow) const {
    if (!g.realtime) return (int64_t)g.day * 1440 + 8 * 60;
    return g.rtMin0 + (unixNow - g.rtStart) * rtSpeed() / 60;
}
int Sim::blockAt(int64_t gameMin) { int m = (int)(((gameMin % 1440) + 1440) % 1440); return m < 12 * 60 ? 0 : m < 18 * 60 ? 1 : 2; }

void Sim::startRealtime(int64_t unixNow) {
    g.realtime = true;
    g.rtStart = unixNow;
    g.rtMin0 = (int64_t)g.day * 1440 + 8 * 60;      // you arrive at eight in the morning
    embassyCell(g.posX, g.posY);
    g.goX = g.goY = -1; g.busyUntilMin = 0; g.busyWhat.clear();
}

/** A decision nobody answered in time: what a sensible officer - or your deputy - would have done. */
int Sim::defaultOption(const Decision& d) const {
    int n = (int)d.opts.size();
    if (d.kind == DK_STREET) {
        Order o = order(g.day, std::max(0, std::min(2, d.ref)));
        bool confirmed = d.title.rfind("SURVEILLANCE", 0) == 0;
        if (o.policy == 0 || (o.policy == 1 && confirmed)) return 0;
        return std::min(n, o.type == O_MEET_CLAN ? 3 : 2) - 1;      // (the moves in the street come after the answers)
    }
    if (d.kind == DK_FIRSTCASE) return d.ref == 3 ? 1 : 0;   // go and see him; walk the long way home; pay him and keep developing
    if (d.kind == DK_TAIL) return 0;
    if (d.kind == DK_RECEPTION) return 103;                    // the first two guests, half an hour each
    if (d.kind == DK_DROP) return 1;                           // done cleanly
    if (d.kind == DK_WALK) return 8;                           // left to chance
    if (d.kind == DK_VET) return 6;                            // shown out
    if (d.kind == DK_BRUSH) return 1;                          // a trained man makes the pass cleanly
    if (d.kind == DK_ENCOUNTER) return n - 1 >= 2 ? (d.title.find("STRANGER") != std::string::npos ? 2 : 1) : 0;
    if (d.kind == DK_SCENE2) return 1;                         // leave it as an idea
    if (d.kind == DK_OPPO) return d.ref % 100 == 4 ? 2 : 0;    // the quiet answer; in the last round, leave him be
    if (d.kind == DK_ARC) return 1;                            // the cautious middle course
    if (d.kind == DK_SCENE && n == 3) return d.text.find("does not fit") != std::string::npos ? 1 : 2;   // check quietly; ask why; change places
    if (d.kind == DK_SCENE) return n == 5 ? std::max(0, std::min(4, order(g.day, std::max(0, std::min(2, d.ref))).pitch < 0 ? 4 : order(g.day, d.ref).pitch)) : 0;
    if (d.kind == DK_OP_OFFER) return 1;              // nobody took it on
    if (d.kind == DK_PLAYER_PITCH) return 1;          // nobody was there to say yes
    if (d.kind == DK_WEST) return d.ref == 2 ? 2 : d.ref == 3 ? 3 : d.ref == 4 ? 1 : 0;   // keep lunching; refuse an offer; pass nothing; sit on it
    if (d.kind == DK_ESCAPE) return 0;
    if (d.kind == DK_CONFRONT) return 1;
    if (d.kind == DK_CENTRE) return 0;                // frankly
    if (d.kind == DK_OP_NAME) return n - 1;
    if (d.kind == DK_RIVAL) return n - 1;
    if (d.kind == DK_AMBITION) return n - 1;         // nobody filled in the form
    if (d.kind == DK_BETRAYED) return 0;              // the deputy freezes the network: the safe course
    if (d.kind == DK_LINEN) return 1;                 // a colleague goes; a danger signal is answered "sit tight"
    if (d.kind == DK_INTERRO) return 0;
    if (d.kind == DK_COUP) return 0;                   // the officer who is not there sits it out
    if (d.kind == DK_MOLE || d.kind == DK_GATE || d.kind == DK_AGFAM) return 2;   // the careful course
    if (d.kind == DK_LOSS) return 0;                 // Centre is asked to look after the family
    if (d.kind == DK_HONEY) return 0;                 // keep away, end it, report it
    if (d.kind == DK_HEALTH) return 1;
    if (d.kind == DK_WIFEFRIEND) return d.ref == 1 ? 1 : d.ref == 3 ? 0 : 1;   // report it; keep the week thin
    if (d.kind == DK_DEFECT) return d.ref == 1 ? 0 : d.ref == 2 ? 1 : 2;
    if (d.kind == DK_ALUMNUS) return 0;               // nobody there to choose: the man says the obvious thing
    if (d.kind == DK_AGENTASK) return 1;             // the deputy's middle course            // nobody there to answer him
    return 0;
}

// ============================================================================ the grid
Pt Sim::sitePt(const Site& s) const {
    const Theatre& t = T();
    uint32_t h = mix(977u + (uint32_t)g.theatre * 1013u + 31, (uint32_t)s.id);
    float ang = frac01(h) * 6.2831853f, rr = 0.025f + frac01(h >> 5) * 0.055f;
    return {clampf(t.at[s.district].x + std::cos(ang) * rr, 0.01f, 0.99f), clampf(t.at[s.district].y + std::sin(ang) * rr * 1.1f, 0.01f, 0.99f)};
}
void Sim::cellOf(Pt p, int& x, int& y) const {
    x = std::max(0, std::min(GRID_W - 1, (int)(p.x * GRID_W)));
    y = std::max(0, std::min(GRID_H - 1, (int)(p.y * GRID_H)));
}
void Sim::embassyCell(int& x, int& y) const {
    const Theatre& t = T();
    int home = 0;
    for (int i = 0; i < 8; i++) if (t.dist[i] == 0) { home = i; break; }
    cellOf({t.at[home].x, t.at[home].y + 0.01f}, x, y);
}
int Sim::cellDistrict(int x, int y) const {
    const Theatre& t = T();
    float u = (x + 0.5f) / GRID_W, v = (y + 0.5f) / GRID_H, best = 1e9f;
    int k = 0;
    for (int i = 0; i < 8; i++) { float d = (t.at[i].x - u) * (t.at[i].x - u) + (t.at[i].y - v) * (t.at[i].y - v); if (d < best) { best = d; k = i; } }
    return k;
}
/** Minutes of game time from one square to another: on foot, by the Embassy car, by taxi. */
int Sim::travelMinutes(int fx, int fy, int tx, int ty, int mode) const {
    int dx = std::abs(tx - fx), dy = std::abs(ty - fy);
    float cells = (float)std::max(dx, dy) + 0.4f * std::min(dx, dy);
    float per = mode == 1 ? 1.6f : mode == 2 ? 2.0f : 6.0f;
    return (int)std::lround(cells * per) + (mode == 0 ? 0 : 6);      // a car has to be found, and parked
}

void Sim::updatePosition(int64_t nowMin) {
    if (g.goX < 0 || nowMin < g.goEnd) return;
    int dx = std::abs(g.goX - g.posX), dy = std::abs(g.goY - g.posY), cells = std::max(dx, dy);
    if (g.goMode == 0) g.fatigue = std::min(100.f, g.fatigue + cells * 0.25f);
    g.posX = g.goX; g.posY = g.goY; g.goX = g.goY = -1;
}

std::string Sim::moveTo(int x, int y, int mode, int64_t nowMin) {
    if (!g.realtime) return "Moving about the city is part of a real-time career.";
    updatePosition(nowMin);
    if (g.goX >= 0) return "You are already on your way somewhere.";
    if (nowMin < g.busyUntilMin) return "You are busy: " + g.busyWhat + ".";
    if (x == g.posX && y == g.posY) return "";
    x = std::max(0, std::min(GRID_W - 1, x)); y = std::max(0, std::min(GRID_H - 1, y));
    int m = travelMinutes(g.posX, g.posY, x, y, mode);
    if (mode == 2) money(-std::min(g.funds, P(1) + P(1) * m / 12), "Taxi fares");
    g.goX = x; g.goY = y; g.goMode = mode; g.goStart = nowMin; g.goEnd = nowMin + m;
    return "";
}

/** Where you are, in game minutes: interpolated along the journey. */
Pt Sim::positionAt(int64_t nowMin) const {
    float px = g.posX + 0.5f, py = g.posY + 0.5f;
    if (g.goX >= 0 && g.goEnd > g.goStart) {
        float k = clampf((float)(nowMin - g.goStart) / (float)(g.goEnd - g.goStart), 0, 1);
        px += (g.goX - g.posX) * k; py += (g.goY - g.posY) * k;
    }
    return {px / GRID_W, py / GRID_H};
}

// ============================================================================ what you can do where you stand
std::string Sim::actHere(int kind, int arg, int64_t nowMin) {
    if (!g.realtime || g.phase != PH_PLAY) return "";
    updatePosition(nowMin);
    if (g.goX >= 0) return "You are still on your way.";
    if (nowMin < g.busyUntilMin) return "You are busy: " + g.busyWhat + ".";
    if (nowMin / 1440 != g.day) return "The day is ending; wait for the report.";
    if (g.day <= g.busyUntil || onLeave(g.day)) return "You are taken up today.";
    int b = blockAt(nowMin), dist = cellDistrict(g.posX, g.posY);
    if (eastSide(dist) && kind != 0) return "On our own side of the line there is nothing to do in the street.";
    // what you do on the spot is written up in today's report, under IN THE CITY
    std::vector<std::string>& day = g.reports[g.day];
    size_t before = day.size();
    rep = &day; actAs(nullptr); subj = nullptr; freeAct = true;
    Date dt = dateOf(g.day);
    int mm = (int)(nowMin % 1440);
    say(fstr("  %02d:%02d, %s, ", mm / 60, mm % 60, T().district[dist]) + (kind == 0 ? "a look about you" : kind == 1 ? "searching the neighbourhood" : kind == 2 ? "casing" : "an hour in a cafe"));
    int minutes = 10;
    switch (kind) {
        case 0: {                                 // look about you: who is here, and are they here for you?
            bool cov = g.you.covered[b] || (g.hot[dist] && pct(30));
            float see = 18 + g.you.tradecraft * 0.5f + g.you.street * 0.2f - g.fatigue * 0.15f;
            if (cov && pct(see)) {
                static const char* const SEEN[] = {"a man at the bus stop who let two buses go by", "the same grey car parked at both ends of the street", "a woman window-shopping in front of an empty window",
                                                   "two men in a car with the engine running and nobody getting out"};
                alert(std::string("You are not alone here: ") + SEEN[r().n(4)] + ".");
                g.advAlert = std::min(6.f, g.advAlert + 0.3f);
            } else if (!cov && pct(8)) say("    A man looked at you twice. Probably nothing.");
            else say("    Nothing out of the ordinary.");
            int nx = 0;
            for (auto& s : g.sites) {
                if (s.retired) continue;
                int sx, sy; cellOf(sitePt(s), sx, sy);
                if (sx != g.posX || sy != g.posY) continue;
                nx++;
                if (s.staked && pct(25 + g.you.tradecraft / 3.f + s.casing * 6)) alert("SOMETHING WRONG AT " + upper(s.name) + ": the same two men as last time, doing nothing in particular. Treat the site as compromised.");
            }
            if (nx) say(fstr("    %d of your sites %s here.", nx, nx == 1 ? "is" : "are"));
            if (g.you.covered[b]) heat(0.2f);
            minutes = 10;
            break;
        }
        case 1: {                                 // search the neighbourhood for a site of the kind wanted
            Order o; o.type = O_SCOUT; o.district = dist; o.siteType = std::max(0, std::min(N_SITETYPE - 1, arg)); o.policy = 1;
            scout(o, b);
            minutes = 60;
            break;
        }
        case 2: {                                 // case one of your sites, if you are standing at it
            Site* s = site(arg);
            int sx = -1, sy = -1;
            if (s) cellOf(sitePt(*s), sx, sy);
            if (!s || sx != g.posX || sy != g.posY) { say("    That site is not here."); break; }
            Order o; o.type = O_CASE; o.site = s->id; o.policy = 1;
            caseSite(o, b);
            minutes = 40;
            break;
        }
        case 3: {                                 // an hour in a cafe, watching who comes and goes
            money(-std::min(g.funds, P(1)), "Cafe");
            tire(3);
            if (pct(7 + lang() * 0.06f)) spot(r().n(N_SECTOR), std::string("in a cafe in ") + T().district[dist], 0);
            else say("    Coffee, a newspaper, and nobody of interest.");
            if (g.you.covered[b]) heat(-0.1f);
            minutes = 60;
            break;
        }
        default: break;
    }
    freeAct = false;
    rep = nullptr;
    g.fatigue = clampf(g.fatigue, 0, 100);
    g.busyUntilMin = nowMin + minutes;
    g.busyWhat = kind == 0 ? "looking about you" : kind == 1 ? "searching the neighbourhood" : kind == 2 ? "casing a site" : "sitting in a cafe";
    (void)dt;
    std::string out;
    for (size_t i = before; i < day.size(); i++) out += (out.empty() ? "" : "\n") + day[i];
    return out;
}

int Sim::catchUp(int64_t unixNow, bool present, bool street, bool scenes, int& autos, int maxDays) {
    autos = 0;
    if (!g.realtime || g.phase != PH_PLAY || training()) return 0;
    int64_t nm = gameMinuteAt(unixNow);
    updatePosition(nm);
    int target = (int)(nm / 1440), day0 = g.day, guard = 0;
    while (g.phase == PH_PLAY && g.day < target && g.day - day0 < maxDays && guard++ < maxDays * 4) {
        bool away = !present || target > g.day + 1;       // more than a day behind: nobody was there
        if (!g.decisions.empty()) {
            if (!away) break;                              // you are here: it waits for you
            Decision d = g.decisions[0];
            decide(d.id, defaultOption(d));
            autos++;
            continue;
        }
        askInStreet = street && !away;
        askScenes = scenes && !away;
        attention = false;
        bool lend = away && g.rtPace == 1 && !g.deputy;      // "once a day": the deputy minds the routine while you are away
        if (lend) g.deputy = true;
        endDay();
        if (lend) g.deputy = false;
    }
    return g.day - day0;
}
