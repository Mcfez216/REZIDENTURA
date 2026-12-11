// sim_day.cpp - the day planner, staff actions, and everything that happens in the street.
#include "sim.h"
#include <cstdarg>
#include <cstring>

// ============================================================================ small helpers
const char* W_RAPPORT[5] = {"cold", "polite", "friendly", "warm", "close"};
const char* W_COMMIT[5] = {"none", "slight", "has done favours", "compromised", "fully committed"};
const char* W_LEVEL[5] = {"very low", "low", "moderate", "high", "very high"};
const char* W_STAND[5] = {"very poor", "poor", "fair", "good", "excellent"};

std::string word(float v, const char* const* w, int n) { return w[(int)(clampf(v, 0, 99.9f) / 100.f * n)]; }

std::string ruCurrency(const char* en) {
    static const char* const C[][2] = {{"pounds", "фунтов"}, {"dollars", "долларов"}, {"francs", "франков"}, {"lire", "лир"}, {"marks", "марок"},
                                      {"markkaa", "марок"}, {"rupees", "рупий"}, {"roubles", "рублей"}, {"schillings", "шиллингов"}};
    for (auto& c : C) if (!strcmp(c[0], en)) return c[1];
    return en;
}
std::string ruYears(int n) {
    int a = n % 100, b = n % 10;
    return std::to_string(n) + (a >= 11 && a <= 14 ? " лет" : b == 1 ? " год" : b >= 2 && b <= 4 ? " года" : " лет");
}

std::string fstr(const char* fmt, ...) {
    char b[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    return b;
}
int ulen(const std::string& s) { int n = 0; for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++; return n; }
std::string pad(const std::string& s, int n) { std::string r = s; for (int i = ulen(s); i < n; i++) r += ' '; return r; }
std::string clip(const std::string& s, int n) {
    if (ulen(s) <= n) return s;
    size_t i = 0; int c = 0;
    while (i < s.size() && c < n - 1) { i++; while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++; c++; }
    return s.substr(0, i) + ".";
}

/**
 * All the game's text is written in the masculine ("he", "his", "him"). When the person it is about
 * is a woman it is converted here, so that nobody has to write every sentence twice.
 */
std::string gx(const Person* p, const std::string& s) {
    if (!p || !p->female) return s;
    static const char* M[][2] = {{"himself", "herself"}, {"he", "she"}, {"He", "She"}, {"HE", "SHE"}, {"his", "her"}, {"His", "Her"}, {"him", "her"}};
    auto letter = [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; };
    std::string out;
    size_t i = 0, n = s.size();
    while (i < n) {
        if (letter((unsigned char)s[i])) {
            size_t j = i;
            while (j < n && letter((unsigned char)s[j])) j++;
            std::string w = s.substr(i, j - i);
            for (auto& m : M) if (w == m[0]) { w = m[1]; break; }
            out += w; i = j;
        } else out += s[i++];
    }
    return out;
}

Person* Sim::person(int id) { for (auto& p : g.persons) if (p.id == id) return &p; return nullptr; }
Site* Sim::site(int id) { for (auto& s : g.sites) if (s.id == id) return &s; return nullptr; }
Roll* Sim::roll(int id) { for (auto& x : g.rolls) if (x.id == id) return &x; return nullptr; }
Requirement* Sim::req(int id) { for (auto& q : g.reqs) if (q.id == id) return &q; return nullptr; }
Officer* Sim::officer(int id) { for (auto& o : g.officers) if (o.id == id) return &o; return nullptr; }

std::string Sim::handlerName(const Person& p) {
    if (p.handler == 0) return "you";
    Officer* o = officer(p.handler);
    return o ? o->title() : "?";
}

void Sim::say(const std::string& s) { if (rep) rep->push_back(agencyText(gx(subj, s))); }
void Sim::alert(const std::string& s) { if (rep) rep->push_back("  *** " + agencyText(gx(subj, s))); attention = true; }
void Sim::file(Person& p, const std::string& s) { p.file.push_back(pad(fmtShort(g.day), 11) + agencyText(gx(&p, s))); }
void Sim::cable(const std::string& from, const std::string& subject, const std::string& body) {
    Cable c;
    c.day = g.day; c.from = agencyText(from); c.subject = agencyText(subject); c.body = agencyText(gx(subj, body));
    c.read = c.routine();
    g.cables.push_back(c);
    attention = true;
}
/** Every movement of operational funds goes through here so that it lands in the accounts. */
void Sim::money(int delta, const std::string& what) {
    std::string w = what;
    if (delta < 0 && g.funds + delta < 0) {        // the safe never goes below nothing: Centre pays the rest, and remembers
        delta = -std::max(0, g.funds);
        g.standCentre = clampf(g.standCentre - 1, 0, 100);
        w += " (part paid by Centre)";
    }
    if (delta == 0) return;
    g.funds += delta;
    Ledger l;
    l.day = g.day; l.amt = delta; l.bal = g.funds; l.what = w;
    g.ledger.push_back(l);
}
void Sim::queue(int kind, int ref, int groups, const std::string& subject, int p1, int p2, int p3) {
    OutCable c;
    c.kind = kind; c.ref = ref; c.groups = groups; c.subject = subject; c.queued = g.day; c.p1 = p1; c.p2 = p2; c.p3 = p3;
    g.outQ.push_back(c);
}
void Sim::pend(int day, int kind, int ref, int amt, int p2, int p3) {
    Pending x;
    x.day = day; x.kind = kind; x.ref = ref; x.amt = amt; x.p2 = p2; x.p3 = p3;
    g.pending.push_back(x);
}
void Sim::witness(std::vector<int>& list, int officerId) {
    if (officerId <= 0) return;
    if (std::find(list.begin(), list.end(), officerId) == list.end()) list.push_back(officerId);
}
/** The adversary's interest in whoever is acting just now. */
void Sim::heat(float d) {
    if (d > 0) d *= hard();
    A->heat = clampf(A->heat + d, 0, 100);
    if (A->heat > A->peakHeat) A->peakHeat = A->heat;
}

Site* Sim::agreedSite(const Person& p) {
    if (p.meetSites.empty()) return nullptr;
    return site(p.meetSites[(size_t)std::abs(p.meetIdx) % p.meetSites.size()]);
}

std::string Sim::shortSite(const Site* s) {
    if (!s) return "?";
    std::string n = s->name;
    size_t i = n.find(" [");
    std::string d = i != std::string::npos ? n.substr(i) : "";
    std::string base = i != std::string::npos ? n.substr(0, i) : n;
    return clip(base, 26) + d;
}

// ============================================================================ the day planner
Order Sim::routine(int day, int b) const {
    Order o;
    o.type = (dayOff(day) || b == 2) ? O_REST : O_COVER;
    Date d = dateOf(day);
    if (b == 2 && d.m == 11 && d.d == 7 && !training()) { o.type = O_FUNCTION; o.sector = POLITICAL; }   // the Embassy's own reception
    return o;
}
bool Sim::isSet(int day, int b) const { auto it = g.plan.find(day); return it != g.plan.end() && it->second[b].set; }
Order Sim::order(int day, int b) const { auto it = g.plan.find(day); return it != g.plan.end() && it->second[b].set ? it->second[b] : routine(day, b); }
void Sim::setOrder(int day, int b, Order o) { o.set = true; g.plan[day][b] = o; }
void Sim::clearOrder(int day, int b) { auto it = g.plan.find(day); if (it != g.plan.end()) it->second[b] = Order(); }

std::string Sim::describe(const Order& o) {
    Person* p = person(o.person);
    Site* s = site(o.site);
    std::string pn = p ? p->label() : "?";
    std::string tr = isOp(o.type) && o.travel ? (o.travel == 1 ? "  (car)" : "  (taxi)") : "";
    std::string d = [&]() -> std::string {
    switch (o.type) {
        case O_COVER: return "Day job";
        case O_OFFICE: return "Paperwork";
        case O_REST: return "Rest";
        case O_FUNCTION: return std::string("Reception: ") + SECTOR_SHORT[o.sector];
        case O_CASE: return "Re-check: " + shortSite(s);
        case O_SCOUT: return std::string("Scout ") + T().district[o.district] + " (" + SITETYPE_LABEL[o.siteType] + ")";
        case O_SDR: return o.route >= 0 && site(o.route) ? "Tail check: " + shortSite(site(o.route)) : "Tail check (SDR)";
        case O_MEET_OVERT: return "Lunch: " + pn + (o.am >= 0 ? " [Service A]" : "");
        case O_MEET_CLAN: return std::string(o.appointment ? "MEET* " : "MEET ") + pn + (o.pitch >= 0 ? " [PITCH]" : "") + (o.brush ? " [BRUSH]" : "") + (o.exfil ? " [EXFIL]" : "") + " @ " + shortSite(s);
        case O_LOAD_DROP: return "Fill hiding place for " + pn + ": " + shortSite(s);
        case O_UNLOAD_DROP: return "Empty hiding place: " + shortSite(s);
        case O_READ_SIGNAL: return "Check chalk mark: " + shortSite(s);
        case O_PLACE_SIGNAL: return "Leave chalk mark for " + pn;
        case O_LINE_N: return "Line N hiding place: " + shortSite(s);
        case O_CONTROL: return "Control operation: " + shortSite(s);
        default: return "?";
    }
    }();
    return d + tr;
}

bool Sim::isOp(int t) {
    return t == O_CASE || t == O_SCOUT || t == O_MEET_CLAN || t == O_LOAD_DROP || t == O_UNLOAD_DROP || t == O_LINE_N || t == O_CONTROL;
}

/** Returns "" if the order is legal for that slot, otherwise the reason it is not. */
// ============================================================================ birthdays
int Sim::birthday(const Person& p, int year) const {
    uint32_t h = (uint32_t)(g.seed * 2654435761u) ^ ((uint32_t)p.id * 40503u + 0x9E37u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return dayOf(year, 1, 1) + (int)(h % 365);
}
int Sim::nearBirthday(const Person& p, int day) const {
    int y = dateOf(day).y;
    for (int yy = y - 1; yy <= y + 1; yy++) { int b = birthday(p, yy); if (std::abs(b - day) <= 10) return b; }
    return -99999;
}
bool Sim::presentDue(const Person& p, int day) const {
    int b = nearBirthday(p, day);
    return b > -99999 && p.giftYear != dateOf(b).y;
}

/** A present for his birthday - or, on a round one, the absence of one. */
void Sim::birthdayMeeting(const Order& o, Person& p) {
    int b = nearBirthday(p, g.day);
    if (b <= -99999 || p.giftYear == dateOf(b).y || !me()) return;
    int turns = dateOf(b).y - birthYear(p);
    bool round = turns % 10 == 0;
    if (o.present) {
        int cost = std::min(g.funds, P(round ? 12 : 5));
        money(-cost, "Birthday present for " + p.label());
        p.giftYear = dateOf(b).y;
        p.rapport = clampf(p.rapport + rnd(5, 9) * (round ? 1.6f : 1.f), 0, 100);
        p.commitment = clampf(p.commitment + (round ? 5 : 2), 0, 100);
        if (p.stage == AGENT) p.stress = clampf(p.stress - (round ? 10 : 5), 0, 100);
        static const char* const GIFT[] = {"a bottle of Armenian brandy", "a lacquered Palekh box", "a set of Melodiya records", "a tin of caviar and a card signed 'from friends'", "a Zenit camera of his own"};
        std::string what = round ? std::string(GIFT[(p.id + turns) % 5]) : std::string("a small present");
        say(fstr("    You gave him %s for his birthday%s. ", what.c_str(), round ? fstr(", his %dth", turns).c_str() : "") + std::string(round ? "He was moved, and did not try to hide it." : "He had not thought you would remember."));
        file(p, round ? fstr("Given a present on his %dth birthday.", turns) : std::string("Given a birthday present."));
    } else if (round && g.day > b) {
        p.giftYear = dateOf(b).y;
        p.rapport = clampf(p.rapport - 4, 0, 100);
        say(fstr("    He mentioned, a little pointedly, that he had turned %d on ", turns) + DOW[dateOf(b).dow] + ". Nobody had remembered.");
    }
}

std::string Sim::validate(const Order& o, int day, int b) {
    Person* p = person(o.person);
    Site* s = site(o.site);
    auto bad = [&](const std::string& m) { return gx(p, m); };
    bool usesPerson = o.type == O_MEET_OVERT || o.type == O_MEET_CLAN || o.type == O_LOAD_DROP || o.type == O_PLACE_SIGNAL;
    if (usesPerson && p && p->handler != 0 && !o.appointment)
        return bad(p->label() + " is run by " + handlerName(*p) + ". Take the case back yourself first (Contacts).");
    if (o.present && (!p || (o.type != O_MEET_OVERT && o.type != O_MEET_CLAN) || o.brush || !presentDue(*p, day)))
        return "A present is for a birthday within ten days of the meeting, and only once a year.";
    switch (o.type) {
        case O_FUNCTION:
            if (b == 0) return "Receptions, lectures and society meetings are afternoon or evening affairs.";
            break;
        case O_CASE:
            if (!s || s->retired) return "Choose a site or route.";
            break;
        case O_SDR:
            if (o.route >= 0) { Site* rt = site(o.route); if (!rt || rt->type != ST_ROUTE || rt->retired) return "Choose one of your prepared routes, or improvise."; }
            break;
        case O_MEET_OVERT:
            if (!p || !p->live()) return "Choose a contact.";
            if (p->stage == AGENT) return bad("Never meet a recruited agent openly. Use his communications plan.");
            break;
        case O_MEET_CLAN:
            if (!p || !p->live()) return "Choose a contact.";
            if (!s || s->type != ST_MEET || s->retired) return "Choose a meeting site.";
            if (p->stage == AGENT) {
                if (p->nextMeet != day || b != 2)
                    return bad(p->label() + " can only be met on the agreed date (" + (p->nextMeet < 0 ? "none agreed" : fmtDay(p->nextMeet) + ", evening")
                               + "). To see him sooner, place a call-out signal or send a radio instruction.");
                Site* ag = agreedSite(*p);
                if (ag && ag->id != s->id) return p->label() + " will go to the agreed site: " + ag->name + ".";
            }
            if (o.pitch >= 0 && p->stage == AGENT) return p->label() + " is already recruited.";
            if (o.brush && p->stage != AGENT) return "A brush pass is for a recruited agent who has been drilled in it.";
            if (o.exfil && (p->stage != AGENT || p->exfil != 2)) return bad("The travel documents for " + p->label() + " are not in your safe. Ask Centre first (Contacts, 'Request exfiltration').");
            if (o.exfil && o.brush) return bad("He must be told his route and made to repeat it. A brush pass will not do.");
            if (o.standing && (p->stage != AGENT || p->exfil != 2)) return bad("A standing escape plan needs the travel documents for " + p->label() + " in your safe. Ask Centre first (Contacts, 'Request exfiltration').");
            if (o.standing && (o.brush || !o.longMeet || o.exfil)) return "The escape plan is rehearsed at a long meeting, and he either goes tonight or stays with the plan standing, not both.";
            if (o.docs && (p->stage != AGENT || !s->flat)) return "Documents can be brought out and photographed only by an agent, at a safe flat.";
            if (o.docs && (o.brush || !o.longMeet)) return "Photographing his documents takes the whole evening: a long meeting.";
            break;
        case O_LOAD_DROP:
            if (!s || s->type != ST_DROP || s->retired) return "Choose a dead drop.";
            if (!p || p->stage != AGENT) return "Choose the agent the load is for.";
            if (p->dropSite != s->id) return bad(p->label() + " does not know this drop. It must be in his communications plan (brief him at a meeting).");
            break;
        case O_UNLOAD_DROP:
            if (!s || s->type != ST_DROP) return "Choose a dead drop.";
            break;
        case O_READ_SIGNAL:
            if (!s || s->type != ST_SIGNAL) return "Choose a signal site.";
            break;
        case O_PLACE_SIGNAL:
            if (!p || p->stage != AGENT) return "Choose an agent.";
            if (p->signalSite < 0) return bad(p->label() + " has no signal site in his communications plan.");
            if (p->meetSites.empty()) return bad(p->label() + " has no meeting site in his communications plan.");
            break;
        case O_LINE_N: {
            Requirement* q = req(o.lineN);
            if (!q || q->closed || q->kind != RK_LINEN) return "Choose an open Line N task.";
            if (g.lineNPkgs < 1) return "The package for the illegal has not yet arrived by pouch.";
            if (!s || s->type != ST_DROP || s->retired) return "Choose a dead drop.";
            if (s->district != q->district) return std::string("Centre has told the illegal to look in ") + T().district[q->district] + ". The drop must be there.";
            if (s->casing < 2) return "Line N will only accept a drop you have cased at least twice.";
            if (s->uses > 0) return "Line N will only accept a drop that has never been used.";
            for (auto& x : g.persons) if (x.stage == AGENT && x.dropSite == s->id) return "That drop belongs to an agent's communications plan.";
            break;
        }
        case O_CONTROL: {
            Officer* of = officer(o.officer);
            if (!of || of->gone) return "Choose the one officer who is to be told of the operation.";
            if (!s || s->type != ST_DROP || s->retired) return "Choose a dead drop for the marked card.";
            for (auto& x : g.persons) if (x.stage == AGENT && x.dropSite == s->id) return "Never use an agent's drop as a marked card.";
            break;
        }
        default: break;
    }
    if (o.am >= 0) {
        Requirement* q = req(o.am);
        if (!q || q->closed || q->kind != RK_ACTIVE) return "That active measure is no longer open.";
    }
    if (o.cs) { auto it = g.csDays.find(day); if (it == g.csDays.end() || it->second.state != 2) return "No countersurveillance team has been arranged for that day. Arrange one first (Planner)."; }
    return "";
}

// ============================================================================ staff actions
std::string Sim::requestTrace(Person& p) {
    if (p.traceState == 1) return "A trace on " + p.name + " is already outstanding.";
    p.traceState = 1;
    queue(C_TRACE, p.id, 60, "Trace request: " + p.name);
    g.paperwork += 0.5f;
    file(p, "Trace requested from Centre.");
    return "Trace request on " + p.name + " drafted (60 groups). It joins the cipher queue.";
}

std::string Sim::requestSanction(Person& p) {
    if (p.stage == AGENT) return p.label() + " is already recruited.";
    if (p.sanction == 1) return "A recruitment proposal for " + p.name + " is already with Centre.";
    p.sanction = 1;
    queue(C_SANCTION, p.id, 200, "Recruitment proposal: " + p.name);
    g.paperwork += 3;
    file(p, "Recruitment proposal submitted to Centre for sanction.");
    return "Recruitment proposal for " + p.name + " drafted (200 groups, 3 hours of paperwork). Centre will take one to two weeks.";
}

std::string Sim::requestFunds() {
    for (auto& c : g.outQ) if (c.kind == C_FUNDS) return "A funds request is already in the cipher queue.";
    for (auto& x : g.pending) if (x.kind == P_FUNDS) return "A funds request is already with Centre.";
    queue(C_FUNDS, 0, 80, "Request for supplementary operational funds");
    g.paperwork += 1;
    return fstr("Request for a supplementary advance of %d %s drafted (80 groups).", P(100), T().currency);
}

void Sim::orderResupply() {
    if (g.resupplyOrdered) return;
    g.resupplyOrdered = true;
    pend(g.day + 18 + r().n(8), P_RESUPPLY, 0, 0);
}

std::string Sim::requestFilm() {
    if (g.stationFilm < 5) { orderResupply(); return "The technical officer has no film to spare. Stock is on order from Centre by pouch."; }
    g.stationFilm -= 5;
    pend(g.day + 1 + r().n(3), P_FILM, 0, 5);
    if (g.stationFilm < 10) orderResupply();
    return "Five Minox cassettes requisitioned from station stores. Issue in one to three days.";
}

std::string Sim::requestCamera() {
    if (g.stationCameras < 1) { orderResupply(); return "No camera in station stores. One has been requested from Centre; allow three weeks."; }
    g.stationCameras--;
    pend(g.day + 2 + r().n(4), P_CAMERA, 0, 1);
    return "One Minox camera requisitioned. The technical officer will check and issue it in two to five days.";
}

std::string Sim::requestContainers() {
    pend(g.day + 1 + r().n(2), P_CONTAINER, 0, 3);
    return "Three concealment containers ordered from the technical officer. Ready in a day or two.";
}

std::string Sim::requestPads() {
    for (auto& x : g.pending) if (x.kind == P_PADS) return "One-time pads are already on order.";
    if (g.stationPads >= 4) {
        g.stationPads -= 4;
        pend(g.day + 1 + r().n(2), P_PADS, 0, 4);
        return "Four one-time pad sheets drawn from the cipher clerk's reserve. Issue in a day or two.";
    }
    pend(g.day + 16 + r().n(8), P_PADS, 0, 8);
    return "The reserve is exhausted. Eight pad sheets have been ordered from Centre by pouch; allow three weeks.";
}

/** Two officers to watch your back: your own people if you have them, otherwise whoever the Rezident can spare. */
std::vector<int> Sim::pickTeam() {
    std::vector<int> own, others;
    for (auto& o : g.officers) {
        if (o.gone) continue;
        if (o.role == ROLE_SUB && o.assign == AS_SUPPORT) own.push_back(o.id);
        else if (o.role == ROLE_COLLEAGUE) others.push_back(o.id);
    }
    std::vector<int> team;
    while (team.size() < 2 && !own.empty()) { int i = r().n((int)own.size()); team.push_back(own[i]); own.erase(own.begin() + i); }
    while (team.size() < 2 && !others.empty()) { int i = r().n((int)others.size()); team.push_back(others[i]); others.erase(others.begin() + i); }
    return team;
}

std::string Sim::requestCS(int day) {
    if (day <= g.day) return "The team must be arranged at least a day ahead.";
    if (g.csDays.count(day)) return "You have already asked for " + fmtDay(day) + ".";
    int week = day / 7, n = 0;
    for (auto& kv : g.csDays) if (kv.first / 7 == week && kv.second.state == 2) n++;
    int role = T().role, own = 0;
    for (auto& o : g.officers) if (!o.gone && o.role == ROLE_SUB && o.assign == AS_SUPPORT) own++;
    bool ok;
    std::string why;
    if (role >= 2) {                       // you detail your own officers
        ok = own >= 2 || (role == 3 && own >= 1);
        if (!ok) why = "You have fewer than two officers assigned to support. Change their assignments on the Station screen.";
        else if (n >= 4) { ok = false; why = "Your officers have covered four acts this week already and are showing themselves too often."; }
    } else {
        int limit = 2 + (own > 0 ? 1 : 0);
        ok = n < limit && pct(25 + g.standRez * 0.75f + (own > 0 ? 15 : 0));
        if (!ok) why = n >= limit ? "Refused: you have had your share of the team that week." : "Refused. The Rezident needs the officers elsewhere that day.";
    }
    CsDay c;
    c.state = ok ? 2 : 3;
    if (ok) {
        std::vector<int> team = pickTeam();
        if (team.size() < 2) { c.state = 3; g.csDays[day] = c; return "There are not two officers free to form a team that day."; }
        c.o1 = team[0]; c.o2 = team[1];
        g.csDays[day] = c;
        return "Arranged. " + officer(c.o1)->title() + " and " + officer(c.o2)->title() + " will cover your route on " + fmtDay(day)
               + ". Tick 'countersurveillance' on that day's operational order. They will see where you go and whom you meet.";
    }
    g.csDays[day] = c;
    return why;
}

std::string Sim::cableSummary(Roll& x) {
    if (x.state != R_READY) return "Only developed material awaiting the pouch can be summarised by cable.";
    if (x.cabled) return "Already in the cipher queue.";
    x.cabled = true;
    queue(C_SUMMARY, x.id, 150, fstr("Summary of material No. %d", x.id));
    g.paperwork += 1.5f;
    return "Summary drafted (150 groups, 1.5 hours). Faster, but Centre grades a summary lower than the documents.";
}

std::string Sim::terminate(Person& p) {
    if (!p.live()) return "Nothing to do.";
    clearAppointments(p);
    p.stage = p.stage == AGENT ? TERMINATED : BROKEN;
    p.nextMeet = -1; p.nextDrop = -1; p.tempo = 0;
    for (int id : p.held) if (Roll* x = roll(id)) x->state = R_LOST;
    p.held.clear();
    file(p, "Contact terminated on your decision.");
    if (controlled(p)) g.you.heat = clampf(g.you.heat + 4, 0, 100);
    return p.label() + ": contact terminated. File closed.";
}

std::string Sim::setHandler(Person& p, int officerId) {
    if (!p.live()) return "The file is closed.";
    if (p.handler == officerId) return "No change.";
    if (officerId != 0) {
        Officer* o = officer(officerId);
        if (!o || o->gone || o->role != ROLE_SUB) return "Only an officer under your own command can be given a case.";
        int n = 0;
        for (auto& x : g.persons) if (x.live() && x.handler == officerId) n++;
        if (n >= 5) return o->title() + " already has five cases. More and he will make mistakes on all of them.";
        witness(p.witting, officerId);
        for (int id : p.meetSites) if (Site* s = site(id)) witness(s->witting, officerId);
        if (Site* s = site(p.dropSite)) witness(s->witting, officerId);
        if (Site* s = site(p.signalSite)) witness(s->witting, officerId);
        if (o->assign != AS_HANDLE) o->assign = AS_HANDLE;
    }
    p.handler = officerId;
    p.pitchAuth = false;
    if (officerId != 0 && p.stage == AGENT && p.shortPaid > P(30) && !controlled(p) && pct(35))
        pend(g.day + 20 + r().n(40), P_SKIM, p.id, 1);       // sooner or later he tells his new case officer what he was really paid
    if (p.stage == AGENT) {
        p.rapport = clampf(p.rapport - 8, 0, 100); p.stress = clampf(p.stress + 6, 0, 100);
        // an agreed meeting moves from one diary to the other
        clearAppointments(p);
        if (officerId == 0) schedule(p);
    }
    file(p, officerId == 0 ? "Case taken back by you personally." : "Case handed to " + handlerName(p) + ".");
    return gx(&p, p.label() + (officerId == 0 ? " is now run by you personally." : " is now run by " + handlerName(p) + ". He meets him under the existing communications plan, pays him from line funds, and reports to you."));
}

std::string Sim::radioMsg(Person& p, int tempo, int reqId, bool callout) {
    if (p.stage != AGENT) return "Radio instructions are for recruited agents.";
    if (!p.radio) return gx(&p, p.label() + " has no receiving schedule. Issue him one, with pad sheets, at a meeting.");
    if (p.pads < 1) return gx(&p, p.label() + " has used all his pad sheets and cannot decipher a broadcast.");
    if (callout && p.meetSites.empty()) return gx(&p, p.label() + " has no meeting site in his plan.");
    queue(C_RADIO, p.id, 60, "Broadcast request: instruction to " + p.codename, tempo, reqId, callout ? 1 : 0);
    g.paperwork += 0.5f;
    return gx(&p, "Request drafted (60 groups). Centre will put the groups out on his schedule within a few days of receiving it. "
                  "You will not know whether he heard them until you see what he does.");
}

/** Tell the handling officer what the agent is to do. He passes it on at the next meeting. */
std::string Sim::instruct(Person& p, int tempo, int reqId) {
    if (p.stage != AGENT || p.handler == 0) return "Instructions through a handling officer are for agents run by one of your officers.";
    if (tempo >= 0) p.instrTempo = tempo;
    if (reqId > -2) p.instrReq = reqId;
    return gx(&p, handlerName(p) + " has your instruction and will give it to " + p.label() + " at the next meeting"
              + (p.nextMeet >= 0 ? " (" + fmtDay(p.nextMeet) + ")." : ". There is no meeting agreed: consider a broadcast or taking the case back."));
}

std::string Sim::denounce(Officer& o) {
    if (o.gone) return "He is no longer here.";
    if (o.role == ROLE_REZIDENT || o.role == ROLE_KR) return "You do not report the Rezident or the security officer to themselves. That is a matter for a different game.";
    if (g.krPending) return "Line KR already has one report from you under investigation.";
    g.krPending = true;
    queue(C_KR, o.id, 180, "Personal, for the head of Directorate K");
    g.paperwork += 2;
    o.file.push_back(pad(fmtShort(g.day), 11) + "You reported your suspicions of him to Directorate K.");
    return "Your report on " + o.title() + " is drafted in your own hand cipher (180 groups). Directorate K will take some weeks. "
           "If you are wrong you will have accused a comrade.";
}

// ============================================================================ appointments
void Sim::clearAppointments(const Person& p) {
    for (auto& kv : g.plan)
        for (auto& o : kv.second)
            if (o.set && o.appointment && o.person == p.id) o = Order();
}

/** Put the agent's next agreed meeting on your planner (or leave it to his handling officer). */
void Sim::schedule(Person& p) {
    clearAppointments(p);
    if (p.stage != AGENT || p.nextMeet < 0) return;
    // one officer cannot meet two agents on the same evening
    bool moved = true;
    while (moved) {
        moved = false;
        for (auto& q : g.persons)
            if (&q != &p && q.stage == AGENT && q.handler == p.handler && q.nextMeet == p.nextMeet) { p.nextMeet++; moved = true; }
    }
    Site* s = agreedSite(p);
    if (!s || p.handler != 0) return;
    Order o;
    o.type = O_MEET_CLAN; o.person = p.id; o.site = s->id; o.appointment = true;
    if (isSet(p.nextMeet, 2) && !order(p.nextMeet, 2).appointment)
        cable("Rezidentura duty officer", "Diary conflict",
              "Your planner already had an order for the evening of " + fmtDay(p.nextMeet) + ", when " + p.codename + " will be waiting at " + s->name
                  + ". The agreed meeting has replaced it.");
    setOrder(p.nextMeet, 2, o);
}

void Sim::fallback(Person& p) {
    p.callout = false;
    if (p.stage != AGENT) return;
    p.misses++;
    if (p.misses >= 3) {
        p.nextMeet = -1;
        clearAppointments(p);
        alert("Three consecutive meetings with " + p.label() + " have failed. Regular contact is lost; only a call-out signal, a broadcast or his dead drop remains.");
        file(p, "Regular contact lost after three failed meetings.");
        return;
    }
    p.meetIdx++;
    p.nextMeet = g.day + 7;
    schedule(p);
    Site* s = agreedSite(p);
    say("    Fall-back: same hour in seven days, " + (s ? s->name : std::string("?")) + " (" + fmtDay(p.nextMeet) + ").");
}

void Sim::nextAppointment(Person& p) {
    p.misses = 0; p.callout = false;
    if (p.meetEvery <= 0 && p.signalSite < 0 && !p.radio) {
        p.meetEvery = 60;
        say("    (Standing rules require a reserve meeting where there is neither signal site nor radio: set at 60 days.)");
    }
    if (p.meetEvery > 0 && !p.meetSites.empty()) {
        p.meetIdx++;
        p.nextMeet = g.day + p.meetEvery;
        schedule(p);
        Site* s = agreedSite(p);
        say("    Next meeting agreed: " + fmtDay(p.nextMeet) + ", evening, " + (s ? s->name : std::string("?")) + ".");
    } else {
        p.nextMeet = -1;
        clearAppointments(p);
        say("    No further personal meeting agreed. Contact by dead drop, signal and radio only.");
    }
}

// ============================================================================ assessment
void Sim::learn(Person& p, int i, float power) {
    float k = power * (0.5f + noseNow() / 100.f);
    p.estC[i] = std::min(95.f, p.estC[i] + k * (100 - p.estC[i]) / 100.f);
    float noise = r().gauss() * (100 - p.estC[i]) * 0.22f;
    p.estV[i] = clampf(p.app[i] + noise, 0, 100);
}
void Sim::learnSome(Person& p, int n, float power) { for (int k = 0; k < n; k++) learn(p, r().n(N_ATTR), power); }

static const char* const TELLS[] = {
    "Note: he steered the talk twice towards your own duties at the Embassy.",
    "Note: he agreed to everything without asking what the risks were.",
    "Note: he knew the way to the meeting place better than he should have.",
    "Note: his account of his office routine does not match what he said last time.",
    "Note: he was not curious about why a diplomat should want this. Most people are.",
    "Note: he was early, and had chosen the seat with the view of the door."};

void Sim::tells(Person& p) {
    float c = controlled(p) ? 4 + noseNow() * 0.08f : 1.2f;
    if (training()) c = controlled(p) ? 100.f : 0.f;      // on the course the provocation always leaves one mark, and only he does
    if (pct(c)) { std::string t = pick(TELLS); file(p, t); say("    " + t); }
}

static const char* const MOOD[] = {"calm and businesslike", "somewhat tense", "nervous: smoking continuously", "frightened"};
std::string Sim::mood(Person& p) {
    float s = controlled(p) ? rnd(8, 30) : p.stress + r().gauss() * 8;
    return word(s, MOOD, 4);
}

// ============================================================================ surveillance and the approach to an act
static const char* const WEAK[] = {
    "a grey saloon seen twice, possibly coincidence", "a man in a raincoat on two different platforms",
    "a woman with a shopping bag who changed buses when you did", "a taxi that idled too long at the kerb", "the same face in two shop windows"};
static const char* const STRONG[] = {
    "the same green van at three checkpoints", "a foot team of three leap-frogging through the side streets",
    "a man who ran for the train and then got off again at the next stop", "two cars taking turns behind the bus",
    "a watcher at the cinema corner muttering into a coat sleeve"};

bool Sim::csToday(const Order& o) const {
    if (!o.cs || !me()) return false;
    auto it = g.csDays.find(g.day);
    return it != g.csDays.end() && it->second.state == 2;
}

/** The officers who covered the act have seen the man and the place. */
void Sim::csWitness(Person* p, Site* s) {
    auto it = g.csDays.find(g.day);
    if (it == g.csDays.end()) return;
    for (int id : {it->second.o1, it->second.o2}) {
        if (p) witness(p->witting, id);
        if (s) witness(s->witting, id);
    }
}

/**
 * Everything that happens between leaving the Embassy and reaching the place.
 * A full route in the block before gives a much better chance of seeing watchers than the short check en route.
 */
Sim::Walk Sim::walkOf(int ref) {
    Walk w;
    w.block = ref & 3; w.watchers = (ref >> 2) & 3; w.skill = (ref >> 4) & 3;
    w.sdr = (ref >> 6) & 1; w.cs = (ref >> 7) & 1; w.meet = (ref >> 8) & 1; w.seed = (uint32_t)(ref >> 9) & 0xFFFFF;
    return w;
}

Sim::Ap Sim::approach(const Order& o, int b, int district, Site* st) {
    Ap a;
    if (me()) encounter(b, district);                // something not in anybody's plan; may stop the day to ask
    bool cov = A->covered[b];
    int q = A->teamQ[b];
    if (!cov && g.hot[district] && pct(25)) { cov = true; q = 55; }
    int eq = 0;
    bool ciTeam = me() && extCovered(b, &eq);       // a player's team is on you
    if (ciTeam) { cov = true; q = std::max(q, eq); }
    bool home = eastSide(district);
    if (home) cov = false;
    if (cov && me() && pct(bonus(BN_SHAKE))) cov = false;        // the station's own counter-surveillance broke the team's contact before it began
    bool longSdr = me() ? (b > 0 && sdrDone[b - 1]) : (O->a.tradecraft > 30);
    Site* route = me() && longSdr ? site(sdrRoute[b - 1]) : nullptr;
    std::string helper;
    bool cs = csToday(o) || (me() && extHelped(b, &helper));     // a team of the station's, or a colleague (another player) covering you
    if (!cs && me() && o.person >= 0) if (Person* jp = person(o.person)) if (!jp->jointWith.empty()) { cs = true; helper = jp->jointWith; }   // the joint operation's partner is behind you
    float fat = fatigueNow();
    float fatPen = fat > 70 ? 15 : (fat > 50 ? 6 : 0);
    if (me() && hasPerk(7)) fatPen *= 0.5f;      // tradecraft: an iron constitution
    if (me()) fatPen += fieldPenalty();          // drink and illness slow the eyes
    float det = (longSdr ? 66 : 36) + (A->tradecraft - 50) * 0.5f + A->street * 0.25f - q * 0.3f - fatPen
                + (cs ? 25 : 0) + (g.secBonusUntil >= g.day ? 10 : 0) + (st ? (st->sight - 50) * 0.15f : 0) + (me() ? bonus(BN_SIGHT) : 0);
    if (longSdr && me()) {
        if (route) {
            det += (route->sight - 50) * 0.3f + route->casing * 2;
            if (route->exposure > 45) det -= (route->exposure - 45) * 0.5f;     // they know where you will turn
            if (route->burned) det -= 15;
        } else det -= 5;                                                        // made up as you went along
    }
    // how you get there
    int tr = me() ? o.travel : 0;
    float dist = (float)T().dist[district];
    if (tr == 1) {                    // the Embassy car: a short journey, but a car is followed by several in relays, and its plates are known
        g.fatigue -= dist * 2 + 1;
        det -= 8;
    } else if (tr == 2) {             // a taxi: changing vehicles breaks a team's contact, but it costs money, and some drivers talk
        int fare = P(2) + P(1) * (int)dist;
        money(-std::min(g.funds, fare), "Taxi fares");
        g.fatigue -= dist * 1.5f;
        det += 4;
        bool talk = g.theatre == TH_DELHI || g.theatre == TH_VIENNA || g.theatre == TH_MOSCOW;
        if (!home && pct(talk ? 8 : 3)) { heat(1.5f); if (st && pct(30)) st->burned = true; }
    }
    if (me() && cov) det += recognise(b);       // a car you know by its plate is a team you see at once
    if (tr == 1 && me()) g.lastCarDay = g.day;
    // the weather and the light: what hides them from you also hides you from them
    std::string wx, wxRu;                            // (the Russian for the walk's opening line)
    bool dark = b == 2 && g.sunset < 19 * 60 + 15;
    if (dark) { det -= 4; wx = ", after dark"; if (cov && pct(15)) cov = false; }
    switch (g.wx) {
        case WX_RAIN: det -= 3; wx += ", in the rain"; wxRu += ", под дождём"; if (cov && pct(8)) cov = false; break;
        case WX_FOG: det -= 8; wx += ", in fog"; wxRu += ", в тумане"; if (cov && pct(25)) cov = false; break;
        case WX_SNOW: det -= 2; wx += ", in snow"; wxRu += ", в снег"; if (cov && pct(6)) cov = false; tire(2); break;
        default: break;
    }
    if (g.temp >= 31 || g.temp <= -12) { tire(2); wx += g.temp > 0 ? fstr(", %d C in the shade", g.temp) : fstr(", %d C", g.temp); wxRu += g.temp > 0 ? fstr(", %d° в тени", g.temp) : fstr(", %d°", g.temp); }
    if (tr == 0 && strikeToday(g) && !home) { tire(5); wx += ", on foot through the strike"; wxRu += ", пешком через забастовку"; }
    if (home) cov = false;
    bool tailOn = tailOnTeam(cov, home, det);       // the watcher you know by sight, who knows your tricks as well
    det = clampf(det, 4, 95);
    // the walk to your own act, played by hand: you look for them yourself, and you decide
    int walkRes = -1;
    bool hotWalk = o.type == O_MEET_CLAN || o.type == O_LOAD_DROP || o.type == O_UNLOAD_DROP || o.type == O_LINE_N || (o.type == O_CASE && walkCourse());
    bool course = walkCourse();
    if (me() && hotWalk && askWalk && (!training() || course) && rep && !freeAct && !g.realtime && (!home || course)) {
        int f = g.walkForce[b];
        if (f < 0) {
            StreetHalt h;
            h.kind = DK_WALK;
            int n = !cov ? 0 : q < 45 ? 1 : q < 70 ? 2 : 3;
            int sk = std::max(0, std::min(3, q / 25));
            bool meet = o.type == O_MEET_CLAN && !course;      // (on the course the instructor waits as long as it takes)
            if (course) { n = cov ? std::min(n, 2) : 0; sk = 0; }
            uint32_t seed = (uint32_t)(g.day * 131 + b * 17 + district * 7 + o.site * 3) & 0xFFFFF;
            h.block = b | (n << 2) | (sk << 4) | ((longSdr ? 1 : 0) << 6) | ((cs ? 1 : 0) << 7) | ((meet ? 1 : 0) << 8) | ((int)seed << 9);
            Person* p = person(o.person);
            std::string where = st ? st->name : std::string(T().district[district]);
            h.title = "THE WALK: " + std::string(meet ? "TO MEET " + (p ? p->codename : std::string("YOUR AGENT")) : std::string(OTYPE_LABEL[o.type])) ;
            for (auto& ch : h.title) ch = (char)toupper((unsigned char)ch);
            h.text = fstr("%s, %s%s. From the Embassy to %s, on foot.", DOW[dateOf(g.day).dow], BLOCK_LABEL[b], wx.c_str(), where.c_str());
            std::string stake = streetStakes(o, st);
            if (!stake.empty()) h.text += "\n\nAT STAKE: " + stake;
            {   // and in Russian
                static const char* const DOW_RU[7] = {"Понедельник", "Вторник", "Среда", "Четверг", "Пятница", "Суббота", "Воскресенье"};
                static const char* const BLOCK_RU[3] = {"утро", "день", "вечер"};
                const char* act = o.type == O_LOAD_DROP ? "ЗАЛОЖИТЬ ТАЙНИК" : o.type == O_UNLOAD_DROP ? "ИЗЪЯТЬ ИЗ ТАЙНИКА" : o.type == O_LINE_N ? "ТАЙНИК ДЛЯ НЕЛЕГАЛА"
                                : o.type == O_CASE ? "ПРОВЕРКА МЕСТА" : "ВСТРЕЧА";
                std::string tRu = "ПЕШКОМ: " + (meet ? "НА ВСТРЕЧУ С " + (p ? p->codename : std::string("АГЕНТОМ")) : std::string(act));
                std::string xRu = std::string(DOW_RU[dateOf(g.day).dow % 7]) + ", " + BLOCK_RU[std::max(0, std::min(2, b))] + wxRu + ". От посольства до места (" + where + "), пешком.";
                std::string sRu = streetStakesRu(o);
                if (!sRu.empty()) xRu += "\n\nНА КОНУ: " + sRu;
                h.title = bil(h.title, tRu);
                h.text = bil(h.text, xRu);
            }
            h.opts = {"Turn back", "Go through with it", "Go through with it, still followed", "Too late", "", "", "", "", "Let it play out (no walk)"};
            throw h;
        }
        if (f != 8) walkRes = f;
    }
    int signs = 0;
    if (cov) {
        float x = r().f() * 100;
        if (x < det) signs = 2; else if (x < det + (100 - det) * 0.35f) signs = 1;
        // what the team saw goes into the adversary's file on your habits; a team that knows it was blown is replaced by a better one
        if (me() && !home) {
            g.habit[dateOf(g.day).dow][b] += 1;
            g.habitD[district] += 1;
            if (signs == 2) g.advAlert = std::min(6.f, g.advAlert + 1);
        }
        if (!me() && signs == 2) O->waryUntil = std::max(O->waryUntil, g.day + 12 + r().n(8));   // an officer who has seen them lies low for a while
        if (A->heat < 60) heat(longSdr ? 1.2f : 0.4f);   // a diplomat seen dry-cleaning himself is noted as an intelligence officer
    } else {
        float fa = clampf((cs ? 3 : 13) - A->tradecraft * 0.08f + fat * 0.05f, 1, 25);
        if (!home && pct(fa)) signs = 1;
    }
    std::string how = std::string(home ? "own territory; " : "") + std::string(longSdr ? (route ? "prepared route" : "improvised route") : "short check en route") + (cs ? ", countersurveillance team out" : "")
                      + (tr == 1 ? ", by car" : tr == 2 ? ", by taxi" : "") + wx;
    if (signs == 0) a.txt = "On the way (" + how + "): no surveillance detected.";
    else if (signs == 1) a.txt = "On the way (" + how + "): POSSIBLE surveillance, " + pick(WEAK) + ".";
    else a.txt = "On the way (" + how + "): SURVEILLANCE CONFIRMED, " + pick(STRONG) + ".";
    tailSighting(signs, cov, home, tailOn, a.txt);
    a.abort = (signs == 2 && o.policy != 2) || (signs == 1 && o.policy == 0);
    if (walkRes >= 0) {                              // what you saw and did yourself replaces the dice
        int code = walkRes & 3;
        bool real = cov;
        if (code == 1) cov = false;                 // nobody behind you at the end: there was none, or you lost them
        a.abort = code == 0 || code == 3;
        signs = code == 0 && real ? 2 : 0;
        a.txt = "On the way (on foot" + wx + "): " + std::string(code == 0 ? (real ? "you saw them, turned back and made it an innocent errand." : "you turned back. Nobody was there, as it happens.")
                : code == 1 ? (real ? "you shook them off, and went on alone." : "nobody behind you, and you went on.")
                : code == 2 ? "you went on, and they were still behind you." : "you arrived too late.");
        if (walkRes & 4) { heat(1.0f); a.txt += " Diving into the metro with a team on you is the kind of trick they write down."; }
        if (code == 0 && real) A->tradecraft = std::min(92.f, A->tradecraft + 0.4f);
    }
    // your own meeting or drop, with something seen: the decision is yours, on the spot
    bool hotAct = o.type == O_MEET_CLAN || o.type == O_LOAD_DROP || o.type == O_UNLOAD_DROP || o.type == O_LINE_N;
    if (me() && signs > 0 && hotAct && askInStreet && !training() && rep && !freeAct && walkRes < 0) {
        std::string walk = streetWalk(b, cov, signs, q, tailOn);        // what you did in the street before deciding
        int f = g.streetForce[b];
        if (signs == 0) f = 3;
        else if (f < 0) {
            StreetHalt h;
            h.block = b;
            h.real = cov ? 1 : 0;
            Person* p = person(o.person);
            std::string where = st ? st->name : std::string(T().district[district]);
            std::string up = where;
            for (auto& ch : up) ch = (char)toupper((unsigned char)ch);
            h.title = signs == 2 ? "SURVEILLANCE: " + up : "SOMETHING NOT RIGHT: " + up;
            std::string seen = a.txt.substr(a.txt.find(": ") + 2);
            h.text = fstr("%s, %s. ", DOW[dateOf(g.day).dow], BLOCK_LABEL[b]) + "On your way to " + (o.type == O_MEET_CLAN ? "meet " + (p ? p->label() : std::string("your man")) : std::string(OTYPE_LABEL[o.type])) + " at " + where + ".\n\n"
                     + "You saw: " + seen + "\n\n" + streetStakes(o, st)
                     + "\n\nYour standing order for this act: " + POLICY[std::max(0, std::min(2, o.policy))] + ".";
            if (!walk.empty()) h.text += "\n\nSince then:" + walk;
            if (o.type == O_MEET_CLAN) {
                h.opts = {"Walk on. Make it an innocent errand and go home", "Go to the meeting, but let nothing change hands", "Go through with all of it"};
                h.whys = {"Costs you the evening and nothing more. If they are there, they learn nothing: the agent stays unknown and the site stays clean.",
                          "He keeps his faith in you and nothing incriminating is seen. But a watched meeting still shows them his face.",
                          "Material and money change hands tonight. If the team is real, they may photograph it, and the agent is lost."};
            } else {
                h.opts = {"Walk on. Make it an innocent errand and go home", "Go through with it"};
                h.whys = {"The act waits a day. Nobody learns where the site is.", "Done tonight. If they are really there, they see the site, and it is burned."};
            }
            if (streetMoveCount(g.streetMoves[b]) < 2) {        // or find out more first
                h.opts.push_back("First turn into a side street and see who follows");
                h.opts.push_back("First stop at a shop window and watch the glass");
                h.opts.push_back("First jump on a bus at the last moment");
                h.whys.push_back("A follower must show himself or lose you. The surest test, but a team that sees you do it knows you are trained.");
                h.whys.push_back("Quiet: you watch the street in the glass without turning round. Tells you less, and tells them nothing.");
                h.whys.push_back("Can shake a team off altogether. A good team with a car will simply follow the bus. Costs a fare.");
            }
            throw h;
        }
        a.abort = f == 0;
        a.txt += walk;
        static const char* const WHAT[] = {" You walked on.", " You went to the meeting, and nothing changed hands.", " You went through with it.", " You were clean, and went on."};
        a.txt += WHAT[std::max(0, std::min(3, f))];
    }
    if (a.abort) {
        a.txt += " Act aborted; the route was completed as an innocent errand.";
        if (me()) { g.mAborts++; g.totAborts++; }
        if (signs == 2) A->tradecraft = std::min(92.f, A->tradecraft + 0.25f);
    } else if (signs > 0) a.txt += me() ? " You pressed on." : " He pressed on.";
    a.observed = cov && !a.abort;
    a.signs = signs;
    if (me() && cov && signs == 2 && hotAct && !home && !training() && !freeAct) {     // a close call: you saw them, so you may be told the whole of it
        static const int T0[3] = {9 * 60 + 40, 14 * 60 + 25, 18 * 60 + 50};
        int t = T0[std::max(0, std::min(2, b))] + r().n(20);
        auto hm = [](int m) { return fstr("%02d:%02d", (m / 60) % 24, m % 60); };
        Person* p = person(o.person);
        std::string where = st ? st->name : std::string(T().district[district]);
        int team = 3 + q / 20;
        std::string cc = "CLOSE CALL: " + std::string(DOW[dateOf(g.day).dow]) + ", " + BLOCK_LABEL[b] + "\n\n";
        cc += hm(t) + "  You leave the " + (training() ? "School" : "Embassy") + (o.travel == 1 ? " in the Embassy car." : o.travel == 2 ? " and take a taxi." : " on foot.") + "\n";
        cc += hm(t + 6) + "  " + (longSdr ? "You begin your detection route" + (route ? " (" + route->name + ")." : std::string(".")) : std::string("No route planned: only a short check on the way.")) + "\n";
        cc += hm(t + 19) + fstr("  A team of %d", team) + " picks you up" + (q >= 60 ? ", a good team, working close." : ".") + "\n";
        std::string seen = "the same faces twice";
        size_t k = a.txt.find("CONFIRMED: ");
        if (k != std::string::npos) { k += 12; size_t e = a.txt.find(". ", k); seen = a.txt.substr(k, e == std::string::npos ? std::string::npos : e - k); if (!seen.empty() && seen.back() == '.') seen.pop_back(); }
        cc += hm(t + 31) + "  You see them: " + seen + ".\n";
        cc += hm(t + 33) + "  " + (a.abort ? "You break off. A newspaper, a coffee, and home by the long way." : "You go on regardless.") + "\n";
        cc += hm(t + 45) + "  " + (o.type == O_MEET_CLAN && p ? p->codename + " is waiting at " + where + "." : "The site: " + where + ".") + "\n\n";
        if (a.abort) cc += "WHAT YOU AVOIDED: had you gone on, the team would have " + std::string(o.type == O_MEET_CLAN ? "photographed you with " + (p ? p->codename : std::string("your agent")) + ", and he would now be known to them." : "seen the site, and it would now be burned.") + "\nThe act is lost for today. The agent and the site are not.";
        else cc += "WHAT IT MAY COST: the team was behind you all the way. " + std::string(o.type == O_MEET_CLAN ? "If they saw the meeting, " + (p ? p->codename : std::string("your agent")) + " is now known to them." : "The site may now be known to them.") + "\nYou will not be told whether they saw it.";
        closeCalls.push_back(cc);
        if (rep) say("    CLOSE CALL: surveillance confirmed on the way" + std::string(a.abort ? "; you broke off in time." : "; you went on regardless."));
    }
    if (ciTeam && !home) {                          // what the other player's team saw, and whom
        Person* tp = person(o.person);
        bool ident = tp && !a.abort && (o.type == O_MEET_CLAN ? pct(45) : pct(20));
        ciObserve(b, district, a.abort ? -o.type - 1 : o.type, a.abort ? nullptr : st, a.abort ? nullptr : tp, signs > 0, ident);
    }
    if (me() && !home) a.txt += noteVehicle(b, district, signs, cov);
    if (tr == 1 && a.observed && st) {        // the car with diplomatic plates was seen parked by the place
        st->exposure += 6;
        if (pct(20)) st->burned = true;
    }
    if (me() && !home && rep) {             // what made your check good or poor today: what you can learn from, never whether they were there
        std::vector<std::string> up, dn;
        if (longSdr && route && route->exposure <= 45) up.push_back("a prepared route");
        else if (longSdr && route) dn.push_back("a worn route");
        else if (longSdr) up.push_back("an improvised route");
        else dn.push_back("having no route before it");
        if (cs) up.push_back("the team covering you");
        if (fatPen > 0) dn.push_back("fatigue");
        if (tr == 1) dn.push_back("the Embassy car");
        if (tr == 2) up.push_back("the taxi");
        if (g.wx == WX_FOG) dn.push_back("fog");
        if (dark) dn.push_back("the dark");
        if (st && st->casing >= 2) up.push_back("a place you know");
        auto join = [](const std::vector<std::string>& v) { std::string s; for (size_t i = 0; i < v.size(); i++) s += (i ? ", " : "") + v[i]; return s; };
        a.txt += " Your check was " + std::string(up.empty() ? "" : "helped by " + join(up)) + (up.empty() || dn.empty() ? "" : ", and ") + (dn.empty() ? "" : "hindered by " + join(dn)) + ".";
    }
    if (me()) {                                  // for the day on the map
        Trail t;
        t.block = b; t.district = district; t.site = st ? st->id : -1; t.route = route ? route->id : -1; t.travel = tr;
        t.cov = cov; t.q = q; t.team = 3 + q / 20; t.signs = signs; t.abort = a.abort; t.home = home;
        t.act = OTYPE_LABEL[o.type]; t.where = st ? st->name : std::string(T().district[district]);
        if (trailDay != g.day) { trail.clear(); trailDay = g.day; }
        trail.push_back(t);
    }
    if (me()) {
        SdrLog l;
        l.day = g.day; l.block = b; l.district = district; l.signs = signs; l.abort = a.abort;
        l.act = OTYPE_LABEL[o.type]; l.route = how + (route ? ": " + shortSite(route) : "");
        g.sdrLog.push_back(l);
    }
    A->tradecraft = std::min(92.f, A->tradecraft + 0.06f);
    A->street = std::min(95.f, A->street + 0.12f + T().dist[district] * 0.04f);
    return a;
}

/** The adversary has seen one of us with this person. */
void Sim::advNotices(Person& p) {
    if (!p.knownAdv) { if (pct(60)) p.knownAdv = true; return; }
    p.overtObserved++;
    if (p.stage == AGENT || controlled(p)) return;
    float x = r().f() * 100;
    if (p.service != SVC_NONE) {              // a professional seen with one of us is asked about it by his own service
        if (x < 35) {
            p.stage = BROKEN;
            file(p, "No longer answers. An officer of a service who is seen with one of us either explains it or is finished.");
            alert(p.name + " has broken off contact (see his file).");
        } else if (x < 60) makeDangle(p);      // he explained it, and was told to go on
        return;
    }
    if (p.empSec > 45 && x < 30) {
        p.stage = BROKEN;
        file(p, "Telephoned to cancel future engagements: his department has 'reminded staff to report contacts with Soviet-bloc officials'. Contact broken.");
        alert(p.name + " has broken off contact (see his file).");
    } else if (x < 38) {
        makeDangle(p);          // interviewed, and agreed to play along. You are told nothing.
    }
}

void Sim::stake(Site& s) { s.staked = true; s.burned = true; s.stakedDay = g.day; }

/** Caught with the material on the table. */
void Sim::flagrante(Person* p, Site* s) {
    std::string truth = p && p->dangle ? "Centre's post-mortem concludes that " + p->label() + " was under the control of the adversary from the first contact."
                        : p && p->doubled ? "Centre's post-mortem concludes that " + p->label() + " had been detected and turned some time before the arrest."
                        : "Centre's post-mortem concludes that the agent or the site had been under observation for some time.";
    pngCause = p && p->dangle ? 1 : (p && p->doubled ? 2 : (s && s->staked ? 4 : 3));
    if (me()) {
        say("    As the material changed hands men closed in from three sides. You were held for two hours until the Consul arrived, and photographed with the evidence on the table.");
        endPosting(END_PNG, "PERSONA NON GRATA",
                   "You were detained in the act of receiving secret material" + (p ? " from " + p->full() : std::string("")) + (s ? " at " + s->name : std::string(""))
                       + ".\n\nThe host government has declared you persona non grata. You have seven days to leave " + T().country + ". The newspapers have your photograph.\n\n" + truth);
        return;
    }
    // one of your officers
    Officer* o = O;
    o->gone = true;
    alert(o->title() + " WAS DETAINED IN THE ACT" + (p ? " with " + p->label() : std::string("")) + (s ? " at " + s->name : std::string("")) + ". He has been declared persona non grata.");
    g.standRez = clampf(g.standRez - 10 / (1 + 0.5f * T().role), 0, 100); g.standCentre = clampf(g.standCentre - 8 / (1 + 0.5f * T().role), 0, 100);
    g.you.heat = clampf(g.you.heat + 6, 0, 100);
    if (p && p->live()) {
        clearAppointments(*p);
        p->stage = controlled(*p) ? TERMINATED : ARRESTED;
        p->nextMeet = -1; p->nextDrop = -1;
        if (!controlled(*p)) g.totArrested++;
        file(*p, controlled(*p) ? "Exposed as an instrument of the adversary at the arrest of his case officer." : "ARRESTED together with his case officer.");
    }
    std::string took;
    for (auto& x : g.persons) if (x.live() && x.handler == o->id) { x.handler = 0; x.pitchAuth = false; if (x.stage == AGENT) schedule(x); took += (took.empty() ? "" : ", ") + x.label(); }
    Person* keep = subj; subj = nullptr;
    cable(T().role == 3 ? "Centre" : "Rezident", "Expulsion of " + o->title(),
          o->title() + " was detained by " + T().adversary + " in the act of an operational meeting and has been expelled.\n\n" + truth
              + (took.empty() ? "" : "\n\nHis cases revert to you personally: " + took + ". Assume everything he knew about them is known.")
              + "\n\nAn officer's failure is his chief's failure.");
    subj = keep;
}

// ============================================================================ resolving the day's orders
void Sim::spot(int sector, const std::string& how, int handler) {
    float dangle = T().dangle * hard() + (g.you.heat > 45 ? 0.08f : 0);
    bool spy = sector == SECURITY && !training() && !T().spies.empty() && pct(22);
    Person p = spy ? makeSpy(0.28f + dangle) : makePerson(sector, dangle);
    p.handler = handler;
    if (handler) witness(p.witting, handler);
    g.persons.push_back(p);
    Person& q = g.persons.back();
    g.mSpotted++; g.totSpotted++;
    file(q, "Met " + how + ". " + q.job + ", " + q.employer + ".");
    if (spy) file(q, "Line KR confirms: an officer of " + q.employer + ". He will have reported meeting one of us, or he has not, and that is interesting.");
    alert("New contact " + how + ": " + q.name + fstr(", %d, ", q.age) + q.job + ", " + q.employer + "." + (spy ? " LINE KR: HE IS AN OFFICER OF THAT SERVICE." : ""));
}

void Sim::casingEstimate(Site& s) {
    float n = ((3 - s.casing) * 11 + 3.f) * (hasPerk(6) ? 0.6f : 1.f);     // tradecraft: a careful caser
    s.estCover = clampf(s.cover + r().gauss() * n, 0, 100);
    s.estSight = clampf(s.sight + r().gauss() * n, 0, 100);
}

void Sim::resolve(const Order& o, int b) {
    actAs(nullptr);
    subj = (o.type == O_MEET_OVERT || o.type == O_MEET_CLAN || o.type == O_LOAD_DROP || o.type == O_PLACE_SIGNAL) ? person(o.person) : nullptr;
    switch (o.type) {
        case O_COVER:
            g.cover = std::min(100.f, g.cover + 1.6f); g.fatigue += 3;
            if (A->covered[b]) heat(-0.3f);
            if (pct(2.5f)) spot(pct(60) ? POLITICAL : r().n(4), "through your cover work", 0);
            break;
        case O_OFFICE: {
            float done = std::min(g.paperwork, 4.5f * (1 + bonus(BN_PAPER) / 100.f));
            g.paperwork -= done; g.fatigue += 2; g.cover = std::min(100.f, g.cover + 0.5f);
            say(fstr("  %.1f hours of reports written up. Outstanding: %.1f h.", done, g.paperwork));
            break;
        }
        case O_REST:
            g.fatigue = std::max(0.f, g.fatigue - 22);
            break;
        case O_FUNCTION: {
            g.fatigue += 6; g.cover = std::min(100.f, g.cover + 0.8f); g.paperwork += 0.5f;
            drinkUp(2.5f);
            talkTooMuch();
            money(-std::min(g.funds, P(3)), std::string("Function: fares, drinks (") + SECTOR_SHORT[o.sector] + " circle)");
            if (A->covered[b]) heat(-0.2f);
            if (receptionScene(o, b)) { /* worked by hand: the guests you chose */ }
            else if (pct(20 + lang() * 0.2f + (me() ? bonus(BN_SPOT) : 0))) {
                spot(o.sector, "at a function", 0);
                if (pct(10)) spot(o.sector, "at the same function", 0);
            } else {
                static const char* const DULL[] = {"A dull evening. Nobody of operational interest.", "Useful for your cover, nothing more.",
                                                   "You collected visiting cards from people with no access to anything."};
                say(std::string("  ") + pick(DULL));
            }
            if (me()) nemesisAtFunction();
            lang() = std::min(95.f, lang() + 0.08f);
            break;
        }
        case O_CASE: caseSite(o, b); break;
        case O_SCOUT: scout(o, b); break;
        case O_SDR: {
            sdrDone[b] = true; sdrRoute[b] = o.route; g.fatigue += 9;
            Site* rt = site(o.route);
            if (rt) {
                say("  Two hours on " + rt->name + ", watching your own back.");
                rt->uses++; rt->lastUsed = g.day; rt->exposure += 14;
                if (A->covered[b] && pct(50)) rt->burned = true;
                if (rt->exposure > 45) say("    You have walked this route too often. A team that knows it need not follow you round it.");
            } else say("  Two hours of buses, shops and back streets, watching your own back.");
            if (me()) {
                Trail t;
                t.block = b; t.route = rt ? rt->id : -1; t.district = rt ? rt->district : 0; t.cov = A->covered[b]; t.q = A->teamQ[b]; t.team = 3 + t.q / 20;
                t.act = OTYPE_LABEL[o.type]; t.where = rt ? rt->name : std::string("");
                if (trailDay != g.day) { trail.clear(); trailDay = g.day; }
                trail.push_back(t);
            }
            if (b == 2 || !isOp(order(g.day, b + 1).type)) say("  (No operational act followed the route.)");
            break;
        }
        case O_MEET_OVERT: meetOvert(o, b); break;
        case O_MEET_CLAN: {
            if (g.streetForce[b] == 1) {             // decided in the street: a meeting at which nothing changes hands
                Order t = o;
                t.collect = false; t.longMeet = false; t.docs = false; t.exfil = false; t.pitch = -1; t.bug = false;
                t.film = 0; t.camera = false; t.pads = 0; t.pay = 0;
                meetClan(t, b);
            } else meetClan(o, b);
            break;
        }
        case O_LOAD_DROP: loadDrop(o, b); break;
        case O_UNLOAD_DROP: unloadDrop(o, b); break;
        case O_READ_SIGNAL: readSignal(o, b); break;
        case O_PLACE_SIGNAL: placeSignal(o, b); break;
        case O_LINE_N: lineN(o, b); break;
        case O_CONTROL: controlOp(o, b); break;
        default: break;
    }
    subj = nullptr;
    g.fatigue = clampf(g.fatigue, 0, 100);
    heat(0);
}

void Sim::caseSite(const Order& o, int b) {
    Site* s = site(o.site);
    if (!s) { say("  Order void."); return; }
    bool route = s->type == ST_ROUTE;
    say(std::string(route ? "  Walking " : "  Casing ") + s->name + ".");
    tire(7 + T().dist[s->district] * 2);
    Ap a = approach(o, b, s->district, route ? nullptr : s);
    say("    " + a.txt);
    if (a.abort) return;
    // a pass to look at the place is the cheapest way to find men waiting at it
    if (s->staked && pct(35 + A->tradecraft / 3.f + s->sight / 4.f + s->casing * 8)) {
        std::string up = s->name;
        for (auto& ch : up) ch = (char)toupper((unsigned char)ch);
        alert("SOMETHING WRONG AT " + up + ": the same two men on the bench as you passed in each direction. You walked on. Treat the site as compromised.");
        paper(0.5f);
        return;
    }
    if (a.observed && pct(60)) s->burned = true;
    if (s->casing < 3) s->casing++;
    casingEstimate(*s);
    paper(0.5f);
    if (route) say(fstr("    Route known %d/3. Quality (cover for stops, chances to look back): %s.", s->casing, word(s->estSight, W_LEVEL, 5).c_str()));
    else say(fstr("    Casing level now %d/3. Natural cover %s, view of approaches %s.", s->casing, word(s->estCover, W_LEVEL, 5).c_str(), word(s->estSight, W_LEVEL, 5).c_str()));
    if (s->exposure > 55) say("    The place has been used too often: a regular would notice a stranger's habits here.");
}

void Sim::scout(const Order& o, int b) {
    bool route = o.siteType == ST_ROUTE;
    say(std::string("  Looking for a ") + (route ? "route through " : std::string(SITETYPE_LABEL[o.siteType]) + " in ") + T().district[o.district] + ".");
    tire(9 + T().dist[o.district] * 2);
    Ap a = approach(o, b, o.district, nullptr);
    say("    " + a.txt);
    if (a.abort) return;
    if (!training() && !pct(65 + A->street * 0.3f)) { say("    Nothing suitable found."); return; }
    Site s = makeSite(o.siteType, o.district);
    if (A->street > 35 || pct(A->tradecraft)) {      // an experienced eye picks the better of two candidates
        Site t = makeSite(o.siteType, o.district);
        if (t.cover + t.sight > s.cover + s.sight) s = t;
    }
    s.casing = 1;
    if (a.observed && pct(50)) s.burned = true;
    casingEstimate(s);
    g.sites.push_back(s);
    paper(0.5f);
    if (route) say("    Worked out: " + s.name + ". First impression of its quality: " + word(s.estSight, W_LEVEL, 5) + ".");
    else say("    Found: " + s.name + ". First impression: cover " + word(s.estCover, W_LEVEL, 5) + ", view of approaches " + word(s.estSight, W_LEVEL, 5) + ".");
}

void Sim::meetOvert(const Order& o, int b) {
    Person* pp = person(o.person);
    if (!pp || !pp->live() || pp->stage == AGENT) { say("  Order void: contact not available."); return; }
    Person& p = *pp;
    const char* what = b == 0 ? "Coffee" : (b == 1 ? "Lunch" : "Dinner");
    int cost = P(b == 0 ? 1 : (b == 1 ? 4 : 9));
    tire(5);
    if (!pct(55 + p.rapport * 0.45f) && !controlled(p) && !training()) {
        say(std::string("  ") + what + " with " + p.name + ": he telephoned his apologies. Another time.");
        return;
    }
    cost = std::min(cost, g.funds);
    money(-cost, std::string(what) + " with " + p.name);
    say(std::string("  ") + what + " with " + p.name + fstr(" (%d %s).", cost, T().currency));
    socialGain(p, 1.0f);
    if (me()) ciObserve(b, p.district, O_MEET_OVERT, nullptr, &p, false, true);     // a lunch in the open: a watching team sees whom
    birthdayMeeting(o, p);
    confidTalk(p);
    if (b == 2 && me() && p.kompState == 2) { stageCompromise(p); if (!p.live() || g.phase != PH_PLAY) return; }
    if (o.favour) favour(p);
    if (p.live() && o.pay > 0) gift(p, o.pay);
    if (p.live() && o.am >= 0) placeAM(o, p);
    if (o.pitch >= 0) say("    You do not make a recruitment approach across a restaurant table. (Use a clandestine meeting.)");
    learnSome(p, 2, 18);
    tells(p);
    if (A->covered[b]) {
        heat(-0.2f);
        advNotices(p);
        // nobody runs a detection route to a lunch; but an officer with his eyes open sometimes notices the next table
        if (pct(12 + A->tradecraft * 0.35f)) {
            say("    You had company: a couple at the next table who ordered nothing and left when you did.");
            file(p, "A meeting with him was observed by the adversary.");
        }
    }
    p.lastContact = g.day; p.meetings++; g.mMeetings++; paper(1);
    if (me()) { g.assessment = std::min(92.f, g.assessment + 0.1f); lang() = std::min(95.f, lang() + 0.05f); }
    else O->nose = std::min(88.f, O->nose + 0.05f);
}

void Sim::socialGain(Person& p, float mult) {
    float lg = me() ? lang() : 60.f;
    float chem = 0.6f + lg / 200.f + (p.app[A_EGO] > 60 ? 0.15f : 0);
    float gain = rnd(4, 9) * chem * mult * (p.rapport > 60 ? 0.5f : 1);
    p.rapport = clampf(p.rapport + gain, 0, 100);
    if (p.stage == SPOTTED && p.rapport >= 25) {
        p.stage = DEVELOPING;
        file(p, "Relationship established. Moved to active development.");
    }
    say(std::string("    Relations: ") + word(p.rapport, W_RAPPORT, 5) + ".");
}

void Sim::favour(Person& p) {
    float best = std::max(p.app[A_MONEY], std::max(p.app[A_IDEO], p.app[A_EGO]));
    float chance = 0.5f * p.rapport + 0.3f * best + 8;
    if (controlled(p)) chance = 90;
    if (pct(chance)) {
        p.commitment = clampf(p.commitment + rnd(8, 18), 0, 100);
        learn(p, A_ACCESS, 22);
        static const char* const FAV[] = {"an internal telephone directory", "a trade journal not on public sale", "his written opinion on a matter in the newspapers",
                                          "an unclassified staff circular", "an introduction to a colleague"};
        std::string t = std::string("Agreed to a small favour (") + pick(FAV) + ").";
        file(p, t);
        say("    " + t + " Commitment: " + word(p.commitment, W_COMMIT, 5) + ".");
        if (pct(30)) credit(p.sector, rnd(2, 6), -1);
    } else {
        p.rapport = clampf(p.rapport - 4, 0, 100);
        say("    He turned the request aside. Too early, or the wrong request.");
        if (p.rapport < 18) {
            p.stage = BROKEN;
            file(p, "Took offence at a request and has ended the acquaintance.");
            alert(p.name + " has ended the acquaintance.");
        }
    }
}

void Sim::gift(Person& p, int amount) {
    int amt = std::min(amount, g.funds);
    if (amt <= 0) return;
    if (p.app[A_MONEY] < 30) {
        p.rapport = clampf(p.rapport - 3, 0, 100);
        learn(p, A_MONEY, 30);
        say("    He would not take the envelope and was embarrassed by it.");
        return;
    }
    money(-amt, "Gift to " + p.name + " (receipt held)");
    p.paidTotal += amt; p.paid90 += amt;
    p.commitment = clampf(p.commitment + std::min(16.f, amt / T().price * p.app[A_MONEY] / 100.f * 0.6f), 0, 100);
    p.app[A_VULN] = clampf(p.app[A_VULN] + 6, 0, 100);
    p.tru[A_VULN] = clampf(p.tru[A_VULN] + 6, 0, 100);
    learn(p, A_MONEY, 30);
    file(p, fstr("Accepted %d %s 'for his trouble' and signed for it.", amt, T().currency));
    say(fstr("    He accepted %d %s 'for his trouble' and signed a receipt. Commitment: %s.", amt, T().currency, word(p.commitment, W_COMMIT, 5).c_str()));
}

/** Service A: getting a prepared text into print through somebody with a name or a column. */
void Sim::placeAM(const Order& o, Person& p) {
    Requirement* q = req(o.am);
    if (!q || q->closed || q->kind != RK_ACTIVE) return;
    if (g.day - p.lastAmDay < 30) { say("    He has handled material for you too recently; a second piece so soon would mark him."); return; }
    paper(1);
    bool ctl = controlled(p);
    float chance = ctl ? 92 : clampf(p.app[A_INFL] * 0.5f + p.commitment * 0.4f + p.rapport * 0.15f - 14, 3, 92);
    if (!pct(chance)) {
        p.rapport = clampf(p.rapport - 5, 0, 100);
        learn(p, A_INFL, 20);
        say("    You showed him the Service A material. He would not touch it: 'I cannot put my name to that.'");
        return;
    }
    p.lastAmDay = g.day;
    if (ctl || !pct(p.tru[A_INFL] * 0.85f + 10)) {
        learn(p, A_INFL, 25);
        file(p, "Took Service A material (" + q->title + "). Nothing has appeared.");
        say("    He took the Service A material and promised to see what could be done. (Nothing came of it.)");
    } else {
        q->progress += 1;
        learn(p, A_INFL, 30);
        g.standCentre = clampf(g.standCentre + 1.5f, 0, 100);
        file(p, "PLACED Service A material (" + q->title + ").");
        say(fstr("    He took the Service A material. It has appeared, in his own words, where it will be read. Placements: %d of %d.", (int)q->progress, (int)q->need));
        if (q->progress >= q->need) {
            q->closed = true; g.totReqDone++;
            g.standCentre = clampf(g.standCentre + 6, 0, 100); g.standRez = clampf(g.standRez + 3, 0, 100);
            Person* keep = subj; subj = nullptr;
            cable("Centre", fstr("Requirement No. %d carried out", q->id), "Service A reports that the material on '" + q->title + "' has been taken up and repeated by third parties who do not know its origin. The measure is considered accomplished.\n\nCENTRE");
            subj = keep;
        }
    }
    if (pct(ctl ? 35 : 3 + (100 - p.tru[A_DISC]) * 0.06f)) {
        heat(6); g.standCentre = clampf(g.standCentre - 3, 0, 100);
        p.knownAdv = true;
        if (p.stage == AGENT && !ctl) p.suspicion += 12;
        alert("The piece handled by " + p.label() + " has been denounced in print as a Soviet fabrication, and questions are being asked about where it came from.");
    }
}

// ---------------------------------------------------------------------------- clandestine meeting
void Sim::meetClan(const Order& o, int b) {
    Person* pp = person(o.person);
    Site* sp = site(o.site);
    if (!pp || !sp || !pp->live()) { say("  Order void: contact not available."); return; }
    Person& p = *pp; Site& s = *sp;
    bool agent = p.stage == AGENT;
    bool brush = agent && o.brush;
    bool home = eastSide(s.district);          // our side of the frontier: the adversary cannot watch here
    attempted.insert(p.id);
    say(std::string(brush ? "  Brush pass with " : "  Meeting with ") + p.label() + " at " + s.name + ".");
    tire(9 + T().dist[s.district] * 3);
    Ap a = approach(o, b, s.district, &s);
    say("    " + a.txt);
    if (a.abort) {
        if (agent) { p.stress += 5; fallback(p); }
        return;
    }
    float show = agent ? 95 - p.stress / 5.f : 45 + p.rapport * 0.4f + p.commitment * 0.3f - (p.commitment < 15 ? 20 : 0);
    if (!agent && home) show -= 15;            // a man who is not yet ours thinks twice about crossing to us
    if (agent && p.callout) show = show * p.diligence / 100.f;
    if (controlled(p)) show = 98;
    if (training()) show = 100;                // on the course the instructor playing the agent always comes: a miss there taught nothing
    // an agent already under investigation who tries to cross a frontier is stopped at it
    if (home && agent && !controlled(p) && p.suspicion >= 75 && pct(40)) {
        say("    " + p.label() + " did not appear.");
        p.suspicion = 100;
        arrest(p, "ARRESTED at the crossing point on his way to a meeting in the East.");
        return;
    }
    if (!pct(show)) {
        say("    " + p.label() + " did not appear. After fifteen minutes the place was left.");
        s.exposure += 4;
        if (agent) fallback(p);
        else p.rapport = clampf(p.rapport - 2, 0, 100);
        paper(0.5f);
        return;
    }
    bool cs = csToday(o);
    bool observed = a.observed;
    if (!home && agent && !controlled(p) && p.suspicion >= 50 && pct((p.suspicion - 35) * 1.5f)) {
        float seen = 18 + A->tradecraft / 4.f + p.craft / 3.f + (s.sight - 50) * 0.2f + (cs ? 20 : 0);
        if (pct(seen)) {
            alert(p.label() + " ARRIVED WITH COMPANY: two men off the same bus, one took the table by the door. No contact was made.");
            file(p, "SURVEILLANCE OBSERVED ON THE AGENT at a meeting. He must be assumed to be under investigation.");
            s.burned = true;
            fallback(p);
            paper(2);
            return;
        }
        observed = true;
    }
    if (!home && s.burned && pct(50)) observed = true;
    if (brush && observed && !pct(35)) observed = false;            // twelve seconds on a staircase: most teams miss it
    if (controlled(p) && !home && !training()) { s.burned = true; if (A->heat < 38) A->heat = 38; }   // whoever meets their man is carded as a case officer
    if (cs) csWitness(&p, &s);
    if (!me()) { witness(p.witting, O->id); witness(s.witting, O->id); }

    // Caught in the act. (Nothing can be "caught" at a meeting where no material changes hands, nor on our own ground.)
    bool handover = o.collect && !p.held.empty();
    if (!home && !training() && agent && handover) {
        if (controlled(p) && p.trapDay >= 0 && g.day >= p.trapDay && pct(60 * hard())) { flagrante(&p, &s); return; }
        if (observed && p.suspicion >= 75 && pct(35 * hard())) { flagrante(&p, &s); return; }
    }

    if (brush) {
        bool skip = false;
        brushScene(o, p, b, observed, skip);       // played by hand; may stop the day to ask
        if (skip) return;
        if (g.brushForce[b] < 0 || !askScenes) say("    The pass was made: twelve seconds, no words.");
        brushAgenda(o, p);
    }
    else {
        say(std::string("    Meeting held (") + (o.longMeet ? "about two hours" : "ten minutes") + ").");
        Order oo = o;
        meetPause = 0;
        if (me() && askScenes && rep && !training() && o.longMeet) scene(oo, p, b);     // you play it yourself; this may stop the day to ask
        if (!p.live()) return;                       // you let him go at the table
        if (agent) agentAgenda(oo, p, s); else contactAgenda(oo, p, s);
    }
    if (g.phase != PH_PLAY) return;

    s.uses++; s.lastUsed = g.day; s.exposure += brush ? 2 : (o.longMeet ? 12 : 6);
    if (s.flat && !home) flatMeeting(s, p, observed, o.longMeet && !brush);
    if (!home && s.exposure > 60 && pct(s.exposure - 60)) s.burned = true;
    if (home && !controlled(p) && p.stage == AGENT) {
        p.suspicion += 5 * p.empSec / 100.f;
        say("    (He crossed to our side to meet you. On the other side of the frontier, somebody writes such crossings down.)");
    }
    if (observed) {
        heat(5);
        if (agent) p.suspicion += 18;
        advNotices(p);
    }
    p.lastContact = g.day; p.meetings++; g.mMeetings++; paper(brush ? 1 : 2);
    if (me()) g.assessment = std::min(92.f, g.assessment + 0.12f);
    if (p.stage == AGENT) nextAppointment(p);
    if (meetPause > 0 && p.stage == AGENT && p.nextMeet >= 0 && p.nextMeet < g.day + meetPause) {
        p.nextMeet = g.day + meetPause; schedule(p);
        say("    (No contact for a month, as agreed at the table. Next meeting " + fmtDay(p.nextMeet) + ".)");
    }
    meetPause = 0;
}

/** A brush pass: packages change hands in a crowd and nothing is said. */
void Sim::brushAgenda(const Order& o, Person& p) {
    if (o.collect && !p.held.empty()) {
        int n = 0;
        agentLetter(p);                              // a few lines of his own with the film
        for (int id : p.held) if (Roll* x = roll(id)) { x->state = R_YOU; x->stateDay = g.day; n++; }
        p.held.clear();
        say(fstr("    Received %d exposed cassette%s.", n, n == 1 ? "" : "s"));
    } else if (o.collect) say("    He had nothing for you.");
    int amt = std::min(o.pay, g.funds);
    if (amt > 0) {
        money(-amt, "Remuneration, agent " + p.codename + " (by brush pass; no receipt)");
        p.owed -= amt; p.paidTotal += amt; p.paid90 += amt;
        payAgent(p, amt);
        say(fstr("    Passed him %d %s.", amt, T().currency));
    }
    int nf = std::min(o.film, g.film);
    if (nf > 0) { g.film -= nf; p.film += nf; say(fstr("    Passed him %d fresh cassette%s.", nf, nf == 1 ? "" : "s")); }
    int np = std::min(o.pads, g.pads);
    if (np > 0 && p.radio) { g.pads -= np; p.pads += np; say(fstr("    Passed him %d pad sheet%s.", np, np == 1 ? "" : "s")); }
    p.stress = clampf(p.stress + 2, 0, 100);       // he has seen you, and been told nothing
    if (!p.warn.empty()) say("    (Whatever he had to tell you, he could not tell you there.)");
}

Roll& Sim::newRoll(Person& p) {
    Roll x;
    x.id = g.nextId++;
    x.agentId = p.id; x.sector = p.sector; x.reqId = p.reqId; x.shotDay = g.day; x.stateDay = g.day;
    x.genuine = !controlled(p);
    g.rolls.push_back(x);
    return g.rolls.back();
}

void Sim::agentAgenda(const Order& o, Person& p, Site& s) {
    for (auto& w : p.warn) alert(p.label() + " " + w);
    for (auto& w : p.warn) file(p, "Agent " + w);
    p.warn.clear();
    postingDecision(p);
    say("    Agent's manner: " + mood(p) + ".");
    if (!o.brush) birthdayMeeting(o, p);
    // material
    if (o.collect && !p.held.empty()) {
        int n = 0;
        for (int id : p.held) if (Roll* x = roll(id)) { x->state = R_YOU; x->stateDay = g.day; n++; }
        p.held.clear();
        say(fstr("    Received %d exposed cassette%s.", n, n == 1 ? "" : "s"));
    } else if (o.collect) say("    He brought no film.");
    else if (!p.held.empty()) say("    On your instruction no material changed hands. He is still holding exposed film.");
    if (o.longMeet) {
        Roll& x = newRoll(p);
        x.oral = true; x.frames = 0;
        x.value = x.genuine ? clampf(p.tru[A_ACCESS] * rnd(0.15f, 0.4f) * (0.8f + p.skElicit / 70.f), 1, 100) : rnd(10, 30);
        x.state = R_YOU;
        paper(1.5f);
        if (!controlled(p) && p.skElicit > 30 && p.tempo > 0) p.suspicion += (p.skElicit - 30) / 60.f * (1 - p.craft / 120.f);   // a man who asks questions is remembered
        say(fstr("    Oral debriefing taken; the written report will go forward as item No. %d.", x.id));
    }
    // money
    int amt = std::min(o.pay, g.funds);
    if (amt > 0) {
        money(-amt, "Remuneration, agent " + p.codename + " (receipt held)");
        p.owed -= amt; p.paidTotal += amt; p.paid90 += amt;
        int got = payAgent(p, amt);
        if (p.tru[A_MONEY] > 40) p.rapport = clampf(p.rapport + std::min(6.f, got * 3.f / (p.salary + P(10))), 0, 100);
        say(fstr("    Paid %d %s against receipt.", amt, T().currency) + (p.owed > 0 ? fstr(" Still owed: %d.", p.owed) : std::string("")));
    } else if (p.owed > 0) say(fstr("    He was not paid. Owed: %d %s.", p.owed, T().currency));
    // supplies
    int nf = std::min(o.film, g.film);
    if (nf > 0) { g.film -= nf; p.film += nf; say(fstr("    Issued %d fresh cassette%s. He now holds %d.", nf, nf == 1 ? "" : "s", p.film)); }
    if (o.camera && !p.camera) {
        if (g.cameras > 0) { g.cameras--; p.camera = true; say("    Issued a Minox camera and showed him how to load it."); file(p, "Issued Minox camera."); }
        else say("    There was no camera to give him.");
    }
    int np = std::min(o.pads, g.pads);
    if (np > 0) {
        g.pads -= np; p.pads += np;
        if (!p.radio) { p.radio = true; file(p, "Issued a one-way radio schedule and one-time pads. He owns a short-wave receiver."); }
        say(fstr("    Issued %d one-time pad sheet%s and rehearsed the broadcast schedule. He now holds %d.", np, np == 1 ? "" : "s", p.pads));
    } else if (o.pads > 0) say("    You had no pad sheets to give him.");
    // instruction
    if (o.train && o.longMeet) trainAgent(p, o.trainWhat, s.flat);
    if (o.docs && o.longMeet && s.flat) docSession(o, p, s);
    if (o.longMeet) referral(p);
    if (o.tempo >= 0 && o.tempo != p.tempo) {
        p.tempo = o.tempo;
        say(std::string("    Tempo of collection set to: ") + TEMPO[p.tempo] + ".");
        file(p, std::string("Tempo set to ") + TEMPO[p.tempo] + ".");
    }
    if (o.reqId > -2 && o.reqId != p.reqId) {
        p.reqId = o.reqId;
        Requirement* q = req(p.reqId);
        say("    Tasked against: " + (q ? q->title : std::string("general collection")) + ".");
    }
    if (o.am >= 0) placeAM(o, p);
    if (o.bug && o.longMeet && p.bug == 0) {
        if (g.bugs > 0) {
            g.bugs--; p.bug = 1; p.bugDay = g.day + 2 + r().n(6); p.stress += 6;
            say("    Gave him the listening device and went through the placing of it twice. He will put it in when he can.");
            file(p, "Issued a listening device for his office.");
        } else say("    You had no device to give him.");
    }
    if (o.longMeet) ciReport(p);
    commsPlan(o, p);
    float relief = (o.longMeet ? rnd(8, 16) : rnd(2, 5)) * (0.5f + p.rapport / 100.f);
    p.stress = clampf(p.stress - relief, 0, 100);
    p.rapport = clampf(p.rapport + (o.longMeet ? rnd(1, 4) : 0.5f), 0, 100);
    if (o.longMeet) learnSome(p, 2, 20);
    tells(p);
    if (o.exfil) exfiltrate(p);
    else if (o.standing && o.longMeet) rehearseEscape(p);
    if (p.stage == AGENT && p.play == 2) playbackMeet(p, s);
}

void Sim::commsPlan(const Order& o, Person& p) {
    bool ch = false;
    if (o.meetEvery >= 0 && o.meetEvery != p.meetEvery) { p.meetEvery = o.meetEvery; ch = true; }
    if (o.setMeetSites && !o.meetSites.empty()) {
        std::vector<int> ok;
        for (int id : o.meetSites) { Site* t = site(id); if (t && t->type == ST_MEET && !t->retired) ok.push_back(id); }
        if (!ok.empty() && ok != p.meetSites) { p.meetSites = ok; p.meetIdx = -1; ch = true; }
    }
    if (o.dropEvery >= 0 && o.dropEvery != p.dropEvery) { p.dropEvery = o.dropEvery; ch = true; }
    if (o.dropSite > -2 && o.dropSite != p.dropSite) { p.dropSite = o.dropSite; ch = true; }
    if (o.signalSite > -2 && o.signalSite != p.signalSite) { p.signalSite = o.signalSite; ch = true; }
    if (ch) {
        p.nextDrop = (p.dropEvery > 0 && p.dropSite >= 0) ? g.day + p.dropEvery : -1;
        say("    New communications plan briefed and repeated back: " + commsText(p) + ".");
        file(p, "Communications plan changed: " + commsText(p) + ".");
    }
}

void Sim::contactAgenda(const Order& o, Person& p, Site& s) {
    socialGain(p, o.longMeet ? 1.1f : 0.4f);
    birthdayMeeting(o, p);
    if (o.favour) favour(p);
    if (!p.live()) return;
    if (o.pay > 0 && o.pitch < 0) gift(p, o.pay);
    if (o.am >= 0 && o.pitch < 0) placeAM(o, p);
    learnSome(p, o.longMeet ? 3 : 1, 20);
    tells(p);
    if (o.pitch >= 0) pitch(o, p, s);
}

void Sim::pitch(const Order& o, Person& p, Site& s) {
    paper(3);
    p.lastPitchDay = g.day;
    say(std::string("    RECRUITMENT APPROACH (") + PITCH[o.pitch] + ").");
    if (p.sanction != 2) {
        g.standRez -= 12; g.standCentre -= 5;
        alert("The approach was made WITHOUT Centre's sanction. There will be something said about it.");
    }
    static const int attr[] = {A_MONEY, A_IDEO, A_EGO, A_VULN};
    float motive = p.tru[attr[o.pitch]];
    float score = 0.40f * motive + 0.25f * p.rapport + 0.35f * p.commitment - 40;
    if (o.pitch == 3) score = 0.75f * motive + 0.15f * p.commitment - 30 - p.tru[A_NERVE] * 0.15f + (p.kompState == 3 ? p.komp * 0.5f : 0);
    if (o.pitch == 3 && p.kompState == 3) say("    You put the material on the table between you, and let him look at it for as long as he liked.");
    if (p.service != SVC_NONE) score -= 8;               // he knows exactly what is being asked of him, and what it costs
    if (!p.jointWith.empty()) score += 5;      // a colleague worked on him too, and has his own view of the man
    if (g.agency == 2 && (g.theatre == TH_BONN || g.theatre == TH_BERLIN1 || g.theatre == TH_BERLIN2)) score += 6;     // the friends' officer speaks as a German to a German
    float chance = clampf(score / 50.f * 100.f + pitchMod + (me() && hasPerk(9) ? 8 : 0), 2, 92);
    pitchMod = 0;
    bool yes = controlled(p) ? pct(92) : pct(chance);
    if (yes) {
        p.stage = AGENT;
        int n = (int)CODENAMES.size();
        p.codename = std::string(CODENAMES[g.codenameIdx % n]) + (g.codenameIdx >= n ? "-2" : "");
        g.codenameIdx++;
        p.commitment = std::max(p.commitment, 70.f);
        p.salary = P(o.pitch == 0 ? 20 + (int)std::lround(p.tru[A_MONEY] * 0.7f / 5) * 5 : (int)std::lround(p.tru[A_MONEY] * 0.3f / 5) * 5);
        if (p.service != SVC_NONE) p.salary = (int)std::lround(p.salary * 1.5f / 5) * 5 + P(20);
        p.owed = 0;
        p.tempo = o.tempo >= 0 ? o.tempo : 1;
        if (o.pitch == 3) { p.stress += 30; p.tru[A_HONEST] = clampf(p.tru[A_HONEST] - 25, 0, 100); p.rapport = clampf(p.rapport - 25, 0, 100); }
        for (auto& q : g.reqs) if (!q.closed && q.kind == RK_COLLECT && q.sector == p.sector) { p.reqId = q.id; break; }
        if (o.reqId > -2) p.reqId = o.reqId;
        if (controlled(p)) p.trapDay = g.day + 120 + r().n(280);
        if (p.meetSites.empty()) p.meetSites.push_back(s.id);
        if (p.meetEvery <= 0) p.meetEvery = 21;
        commsPlan(o, p);
        int amt = std::min(o.pay, g.funds);
        if (amt > 0) { money(-amt, "First payment, agent " + p.codename + " (receipt held)"); p.paidTotal += amt; p.paid90 += amt; payAgent(p, amt); say(fstr("    First payment: %d %s against a signed receipt.", amt, T().currency)); }
        int nf = std::min(o.film, g.film);
        if (nf > 0) { g.film -= nf; p.film += nf; }
        if (o.camera && g.cameras > 0) { g.cameras--; p.camera = true; }
        int np = std::min(o.pads, g.pads);
        if (np > 0) { g.pads -= np; p.pads += np; p.radio = true; }
        g.totRecruited++; g.standRez = clampf(g.standRez + 8, 0, 100); g.standCentre = clampf(g.standCentre + 4, 0, 100);
        if (me()) earnPerk(1, "a recruitment");
        std::string lower = PITCH[o.pitch];
        for (auto& ch : lower) ch = (char)tolower((unsigned char)ch);
        file(p, "RECRUITED" + (me() ? std::string("") : " by " + O->title()) + " on the basis of " + lower + ". Codename " + p.codename
                    + fstr(". Agreed remuneration %d %s a month.", p.salary, T().currency));
        alert(p.name + " has agreed to co-operate. Codename " + p.codename + fstr(". He asks %d %s a month.", p.salary, T().currency)
              + (p.camera ? "" : " He has no camera: until he is issued one he can only report orally."));
        return;
    }
    // refusal
    float report = (100 - p.tru[A_DISC]) * 0.5f + p.empSec * 0.2f + (o.pitch == 3 ? 20 : 0);
    if (p.service != SVC_NONE) report = std::max(report, 75.f);
    if (pct(report)) {
        heat(p.service != SVC_NONE ? 15.f : 10.f); g.standRez -= (g.record.empty() && !g.illegal ? 4 : 8) / (1 + 0.5f * T().role);   // a first posting is allowed to learn
        p.knownAdv = true;
        if (pct(30)) {     // the adversary sends him back
            makeDangle(p);
            p.commitment = 30;
            pend(g.day + 9 + r().n(14), P_RETURN, p.id, 0);
            file(p, "Refused the approach and left abruptly.");
            alert(p.name + " refused and left abruptly.");
        } else {
            p.stage = BROKEN;
            file(p, "Refused the approach. It is believed he reported it to his security officer.");
            alert(p.name + " refused. The Embassy has since received an oral protest about 'activities incompatible with diplomatic status'.");
        }
    } else if (pct(55)) {
        p.commitment = clampf(p.commitment - 15, 0, 100); p.rapport = clampf(p.rapport - 10, 0, 100);
        file(p, "Declined the approach but did not break contact. Asked for time.");
        alert(p.name + " declined ('not now') but will go on meeting.");
    } else {
        p.stage = BROKEN;
        file(p, "Refused the approach and ended the relationship. No sign that he reported it.");
        alert(p.name + " refused and does not wish to meet again.");
    }
}

// ---------------------------------------------------------------------------- dead drops and signals
void Sim::loadDrop(const Order& o, int b) {
    Site* sp = site(o.site);
    Person* pp = person(o.person);
    if (!sp || !pp) { say("  Order void."); return; }
    Site& s = *sp; Person& p = *pp;
    say("  Loading " + s.name + " for " + p.label() + ".");
    tire(8 + T().dist[s.district] * 3);
    Ap a = approach(o, b, s.district, &s);
    say("    " + a.txt);
    if (a.abort) return;
    if (s.staked && stakeoutSeen(o, s)) return;
    { bool skip = false; dropScene(s, b, true, a.observed, skip); if (skip) return; }      // played by hand; may stop the day to ask
    int cash = std::min(o.pay, g.funds), nf = std::min(o.film, g.film);
    bool cam = o.camera && g.cameras > 0;
    if (cash == 0 && nf == 0 && !cam && o.tempo < 0 && o.reqId == -2) { say("    Nothing to load."); return; }
    money(-cash, "Cash loaded in dead drop for " + p.codename);
    g.film -= nf; if (cam) g.cameras--;
    s.cash += cash; s.film += nf; s.camera = s.camera || cam;
    if (o.tempo >= 0) s.tempoNote = o.tempo;
    if (o.reqId > -2) s.reqNote = o.reqId;
    if (o.container && g.containers > 0) { g.containers--; s.container = true; }
    s.forAgent = p.id; s.loadedDay = g.day; s.uses++; s.lastUsed = g.day; s.exposure += 5;
    if (g.wx == WX_SNOW) { s.exposure += 6; say("    Fresh snow: your footprints lead to the place and away again."); }
    paper(1);
    if (csToday(o)) csWitness(&p, &s);
    say(std::string("    Loaded: ") + (cash > 0 ? fstr("%d %s, ", cash, T().currency) : std::string("")) + (nf > 0 ? fstr("%d cassettes, ", nf) : std::string(""))
        + (cam ? "Minox camera, " : "") + (o.tempo >= 0 || o.reqId > -2 ? "written instructions, " : "") + (s.container ? "in a concealment container." : "wrapped in oilcloth."));
    if (a.observed || s.staked) { stake(s); heat(8); }
}

/** True if the stake-out was noticed in time and the officer walked on. */
bool Sim::stakeoutSeen(const Order& o, Site& s) {
    float det = 25 + A->tradecraft / 3.f + s.sight / 4.f + s.casing * 8 + (csToday(o) ? 20 : 0);
    if (pct(det)) {
        std::string up = s.name;
        for (auto& ch : up) ch = (char)toupper((unsigned char)ch);
        alert("SOMETHING WRONG AT " + up + ": a van with misted windows, a courting couple who do not talk. No approach was made. Treat the site as compromised.");
        paper(1);
        return true;
    }
    return false;
}

void Sim::unloadDrop(const Order& o, int b) {
    Site* sp = site(o.site);
    if (!sp) { say("  Order void."); return; }
    Site& s = *sp;
    say("  Unloading " + s.name + ".");
    tire(8 + T().dist[s.district] * 3);
    Ap a = approach(o, b, s.district, &s);
    say("    " + a.txt);
    if (a.abort) return;
    bool has = !s.rolls.empty() || s.cash > 0 || s.film > 0 || s.camera;
    if (csToday(o)) csWitness(nullptr, &s);
    if (!me()) witness(s.witting, O->id);
    if (s.staked) {
        if (stakeoutSeen(o, s)) return;
        if (has && pct(50 * hard())) {     // as often as not they let it run, to see who else comes
            Person* owner = s.rolls.empty() ? person(s.forAgent) : (roll(s.rolls[0]) ? person(roll(s.rolls[0])->agentId) : nullptr);
            flagrante(owner, &s);
            return;
        }
        heat(20);
    }
    { bool skip = false; dropScene(s, b, false, a.observed, skip); if (skip) return; }     // played by hand; may stop the day to ask
    s.uses++; s.lastUsed = g.day; s.exposure += 5; paper(1);
    if (g.wx == WX_SNOW) { s.exposure += 6; say("    Fresh snow: your footprints lead to the place and away again."); }
    if (!has) { say("    The drop was empty."); if (a.observed) { s.burned = true; heat(6); } return; }
    int n = 0;
    for (int id : s.rolls) if (Roll* x = roll(id)) { x->state = R_YOU; x->stateDay = g.day; n++; if (n == 1) if (Person* ow = person(x->agentId)) agentLetter(*ow); }
    s.rolls.clear();
    if (n > 0) say(fstr("    Recovered %d exposed cassette%s.", n, n == 1 ? "" : "s"));
    if (s.cash > 0 || s.film > 0 || s.camera) {
        money(s.cash, "Uncollected dead-drop load recovered");
        g.film += s.film; if (s.camera) g.cameras++;
        say("    Your own earlier load had not been collected; it was taken back.");
        s.cash = 0; s.film = 0; s.camera = false; s.forAgent = -1; s.tempoNote = -1; s.reqNote = -2;
    }
    s.container = false;
    for (auto& p : g.persons) if (p.dropSite == s.id && p.signalSite >= 0) { Site* sg = site(p.signalSite); if (sg && sg->mark == 1) sg->mark = 0; }
    if (a.observed) {
        stake(s); heat(8);
        for (auto& p : g.persons) if (p.stage == AGENT && p.dropSite == s.id && !controlled(p)) p.suspicion += 10;
    }
}

void Sim::readSignal(const Order& o, int b) {
    Site* sp = site(o.site);
    if (!sp) { say("  Order void."); return; }
    Site& s = *sp;
    tire(3 + T().dist[s.district]);
    g.cover = std::min(100.f, g.cover + 0.6f);
    s.markSeen = s.mark; s.markSeenDay = g.day;
    if (A->covered[b] && pct(10)) s.burned = true;
    std::string t = s.mark == 0 ? "no mark." : (s.mark == 1 ? "the 'drop loaded' mark is up." : (s.mark == 2 ? "THE DANGER SIGNAL IS UP." : s.mark == 4 ? "a man is standing there with a carrier bag." : "your own call-out mark is still there."));
    if (s.mark == 2) alert("Signal site " + s.name + ": " + t); else say("  You walked past " + s.name + ": " + t);
    if (s.mark == 4) { say("    You walked past him eating a bar of chocolate, and did not look at him."); escapeSeen(s); }
}

void Sim::placeSignal(const Order& o, int b) {
    Person* pp = person(o.person);
    if (!pp || pp->signalSite < 0 || pp->stage != AGENT || !site(pp->signalSite)) { say("  Order void."); return; }
    Person& p = *pp;
    Site& s = *site(p.signalSite);
    tire(4 + T().dist[s.district]);
    s.mark = 3; s.uses++; s.lastUsed = g.day; s.exposure += 3;
    if (A->covered[b] && pct(40)) s.burned = true;
    p.misses = 0;
    p.nextMeet = g.day + 3; p.callout = true;
    schedule(p);
    Site* ag = agreedSite(p);
    say("  Call-out mark placed at " + s.name + ". If " + p.label() + " sees it he will come to " + (ag ? ag->name : std::string("?")) + " on the evening of " + fmtDay(p.nextMeet) + ".");
}

/** Line N: a package for an illegal you will never meet, in a drop that has never been used. */
void Sim::lineN(const Order& o, int b) {
    Site* sp = site(o.site);
    Requirement* q = req(o.lineN);
    if (!sp || !q || q->closed || g.lineNPkgs < 1) { say("  Order void."); return; }
    Site& s = *sp;
    say("  Line N task: loading " + s.name + ".");
    tire(8 + T().dist[s.district] * 3);
    Ap a = approach(o, b, s.district, &s);
    say("    " + a.txt);
    if (a.abort) return;
    if (s.staked && stakeoutSeen(o, s)) return;
    g.lineNPkgs--;
    paper(1);
    s.uses++; s.lastUsed = g.day;
    if (csToday(o)) csWitness(nullptr, &s);
    bool blown = a.observed || s.staked || s.burned;
    for (int id : s.witting) { Officer* of = officer(id); if (of && of->mole && of->moleDay <= g.day) blown = true; }
    q->closed = true;
    s.retired = true;                       // it belongs to Line N now
    say("    Package placed; safety signal set. The drop is struck off your list: it is Line N's from tonight.");
    // whether it went well you learn later, from Centre, and without explanation
    if (blown) { pend(g.day + 6 + r().n(20), P_SECRET, q->id, 2); heat(8); }
    else pend(g.day + 5 + r().n(10), P_SECRET, q->id, 1);
}

/**
 * The marked card. A drop is "loaded" with nothing, and exactly one colleague is told beforehand.
 * If men are waiting at the place, either the place was already known - or he told them.
 */
void Sim::controlOp(const Order& o, int b) {
    Site* sp = site(o.site);
    Officer* of = officer(o.officer);
    if (!sp || !of || of->gone) { say("  Order void."); return; }
    Site& s = *sp;
    say("  Control operation at " + s.name + ". Told beforehand: " + of->title() + " only.");
    witness(s.witting, of->id);
    if (of->mole && of->moleDay <= g.day && pct(of->cautious ? 35 : 75)) stake(s);
    tire(8 + T().dist[s.district] * 3);
    Ap a = approach(o, b, s.district, &s);
    say("    " + a.txt);
    if (a.abort) return;
    paper(1);
    s.uses++; s.lastUsed = g.day; s.exposure += 5;
    if (s.staked) {
        if (stakeoutSeen(o, s)) {
            of->file.push_back(pad(fmtShort(g.day), 11) + "CONTROL OPERATION at " + s.name + ": a stake-out was waiting. He alone had been told.");
            say("    Only " + of->title() + " had been told of this place and this hour. (Unless the place was known already.)");
            return;
        }
        heat(8);
    } else if (a.observed) { s.burned = true; heat(4); }
    of->file.push_back(pad(fmtShort(g.day), 11) + "Control operation at " + s.name + ": nothing seen at the site.");
    say("    Dummy package placed and recovered. Nothing seen at the site.");
}

/** What hangs on the next few minutes, as an officer in the street would put it to himself. */
/** What is at stake on the way to an act, in Russian (see streetStakes). */
std::string Sim::streetStakesRu(const Order& o) {
    Person* p = person(o.person);
    bool fm = p && p->female;
    std::string sb;
    if (o.type == O_MEET_CLAN && p) {
        bool agent = p->stage == AGENT;
        bool carry = !p->held.empty() && o.collect && agent;
        if (agent) sb += p->label() + " будет там" + (carry ? " с отснятой плёнкой при себе." : ".") + " Если вас возьмут вместе, вас вышлют, а " + (fm ? "её" : "его") + " посадят. ";
        else sb += p->name + " будет ждать" + (o.pitch >= 0 ? std::string(", и сегодня вы хотите ") + (fm ? "её" : "его") + " завербовать. " : std::string(". "));
        if (o.pay > 0 || o.film > 0) {
            sb += "При вас ";
            if (o.pay > 0) sb += std::to_string(o.pay) + " " + ruCurrency(T().currency);
            if (o.pay > 0 && o.film > 0) sb += " и ";
            if (o.film > 0) { int n = o.film % 100, d = n % 10; sb += std::to_string(o.film) + (n >= 11 && n <= 14 ? " кассет" : d == 1 ? " кассета" : d >= 2 && d <= 4 ? " кассеты" : " кассет"); }
            sb += ". ";
        }
        if (agent) sb += fm ? "Если вы пройдёте мимо, она подождёт пятнадцать минут и уйдёт домой; запасная встреча через неделю, и она будет гадать почему."
                            : "Если вы пройдёте мимо, он подождёт пятнадцать минут и уйдёт домой; запасная встреча через неделю, и он будет гадать почему.";
        else sb += fm ? "Если вы пройдёте мимо, она удивится, и это будет стоить вам части её расположения."
                      : "Если вы пройдёте мимо, он удивится, и это будет стоить вам части его расположения.";
    } else if (o.type == O_UNLOAD_DROP) {
        sb += "Если тайник заложен и за ним следят, вас возьмут с материалом в руках. Если вы пройдёте мимо, он пролежит там ещё день, а с ним и риск, что его найдёт кто-то другой.";
    } else if (o.type == O_LOAD_DROP) {
        sb += "Если они увидят, как вы закладываете тайник, у них будет и тайник, и тот, кто придёт его изъять. Если вы пройдёте мимо, " + (p ? p->label() : std::string("агент")) + " ничего не найдёт при следующей выемке.";
    } else if (o.type == O_LINE_N) {
        sb += "Если они увидят, как вы оставляете пакет, через неделю нелегал сам придёт к ним в руки, и годы чьей-то работы пропадут. Центр этого не забудет.";
    }
    return sb;
}

std::string Sim::streetStakes(const Order& o, Site* st) {
    Person* p = person(o.person);
    std::string sb;
    if (o.type == O_MEET_CLAN && p) {
        bool agent = p->stage == AGENT;
        bool carry = !p->held.empty() && o.collect && agent;
        if (agent) sb += gx(p, p->label() + " will be there" + std::string(carry ? " with exposed film on him." : ".") + " If you are caught together with it, you are expelled and he goes to prison. ");
        else sb += gx(p, p->name + " will be waiting" + std::string(o.pitch >= 0 ? ", and tonight you mean to recruit him. " : ". "));
        if (o.pay > 0 || o.film > 0) sb += "You are carrying " + (o.pay > 0 ? fstr("%d %s", o.pay, T().currency) : std::string("")) + (o.pay > 0 && o.film > 0 ? " and " : "") + (o.film > 0 ? fstr("%d cassette%s", o.film, o.film == 1 ? "" : "s") : std::string("")) + ". ";
        if (agent) sb += gx(p, "If you walk on, he waits fifteen minutes and goes home; the fall-back is in a week, and he will wonder why.");
        else sb += gx(p, "If you walk on, he will wonder why, and it will cost you some of his goodwill.");
    } else if (o.type == O_UNLOAD_DROP) {
        sb += "If the drop is loaded and they are watching it, you will be taken with the material in your hand. If you walk on, it lies there another day, and so does the risk that somebody else finds it.";
    } else if (o.type == O_LOAD_DROP) {
        sb += gx(p, "If they see you load it, they will have the drop, and whoever comes to empty it. If you walk on, " + std::string(p ? p->label() : "he") + " finds nothing at his next servicing.");
    } else if (o.type == O_LINE_N) {
        sb += "If they see the package placed, an illegal walks into their arms in a week, and years of somebody's work are lost. Centre will not forget it.";
    }
    (void)st;
    return sb;
}
