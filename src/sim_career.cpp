// sim_career.cpp - generators (people, sites, officers, requirements), the start and end of a
// posting, the years at Centre between postings, decisions, saving and loading.
#include "sim.h"

static std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

// ============================================================================ saving and loading
static const char MAGIC[4] = {'R', 'E', 'Z', '8'};

std::vector<uint8_t> Sim::save() {
    Ar a;
    a.writing = true;
    a.raw((void*)MAGIC, 4);
    a & g;
    return a.buf;
}

bool Sim::load(const std::vector<uint8_t>& data) {
    if (data.size() < 8 || std::memcmp(data.data(), MAGIC, 4) != 0) return false;
    Ar a;
    a.writing = false; a.buf = data; a.pos = 4;
    GameState t;
    a & t;
    if (!a.ok || a.ver < 22 || a.ver > 39 || t.theatre < 0 || t.theatre >= (int)THEATRES.size()) return false;
    g = t;
    if (g.patronName.empty()) g.patronName = RU_LAST[(size_t)(g.seed % RU_LAST.size())];     // a save from before version 1.2
    if (a.ver < 9) g.planYear = dateOf(g.day).y;                                             // no plan until next January
    rep = nullptr; subj = nullptr; attention = false;
    actAs(nullptr);
    attempted.clear(); gradeLines.clear(); closeCalls.clear(); careerGen++;
    rescaleOldMoney();
    return true;
}

/** Before version 1.7's money in real currencies, Vienna kept its accounts in dollars and Helsinki, Rome and Paris in
 *  small token sums. A game saved during such a posting is put into the real currency once, on loading: the balance
 *  taken over from the predecessor (always P(120) times known factors) shows which scale the posting began in. */
void Sim::rescaleOldMoney() {
    static const struct { int th; float oldPrice; } OLD[] = {{TH_VIENNA, 2}, {TH_HELSINKI, 1.8f}, {TH_ROME, 1.6f}, {TH_PARIS, 2.6f}};
    float oldPrice = 0;
    for (auto& o : OLD) if (o.th == g.theatre) oldPrice = o.oldPrice;
    if (oldPrice <= 0) return;
    const Theatre& t = T();
    int start = -1;
    for (auto& l : g.ledger) if (l.day >= g.postStart && l.what == "Balance taken over from your predecessor") start = l.amt;
    float ratio;
    if (start > 0) ratio = start / (120.f * (1 + 0.5f * t.subs) * (g.nature == 4 ? 1.5f : 1.f) * t.price);
    else {                                                     // no opening entry kept: the monthly advance, or failing that the agents' pay
        int adv = -1;
        for (auto& l : g.ledger) if (l.day >= g.postStart && l.what == "Monthly operational advance") adv = l.amt;
        if (adv > 0) ratio = adv / (60.f * t.price);
        else {
            int sal = 0;
            for (auto& p : g.persons) if (p.stage == AGENT && p.salary > 0) sal = std::max(sal, p.salary);
            if (sal <= 0) return;
            ratio = sal / (40.f * t.price);
        }
    }
    if (ratio > 0.2f) return;                                  // already in the real currency
    float f = t.price / oldPrice;
    auto sc = [f](int& v) { v = (int)std::lround(v * (double)f); };
    sc(g.funds);
    for (auto& p : g.persons) { sc(p.salary); sc(p.owed); sc(p.paidTotal); sc(p.paid90); }
    for (auto& s2 : g.sites) sc(s2.cash);
    for (auto& d : g.plan) for (auto& o : d.second) sc(o.pay);
    for (auto& x : g.pending) if (x.kind == P_FUNDS) sc(x.amt);
    for (auto& l : g.ledger) { sc(l.amt); sc(l.bal); }
    for (auto& m : g.stats) sc(m.funds);
    sc(g.devGrant);
    g.projBank *= f;
}

// ============================================================================ generators
std::string Sim::personName(bool maleOnly, bool& female) {
    const Theatre& t = T();
    for (int i = 0; i < 200; i++) {
        female = !maleOnly && r().n((int)(t.male.size() + t.female.size())) >= (int)t.male.size();
        const auto& first = female ? t.female : t.male;
        std::string n = std::string(first[r().n((int)first.size())]) + " " + t.last[r().n((int)t.last.size())];
        if (std::find(g.usedNames.begin(), g.usedNames.end(), n) == g.usedNames.end()) { g.usedNames.push_back(n); return n; }
    }
    return fstr("A. N. Other %d", g.nextId);
}

/** Create a new contact. dangleChance is the probability the adversary has put this person in your path. */
Person Sim::makePerson(int sector, float dangleChance) {
    const Theatre& t = T();
    Person p;
    p.id = g.nextId++;
    p.age = 24 + r().n(32);
    p.sector = sector;
    p.district = r().n(8);
    const JobT& j = t.jobs[sector][r().n((int)t.jobs[sector].size())];
    p.job = j.job; p.employer = j.employer;
    p.name = personName(j.maleOnly, p.female);
    p.empSec = clampf(j.sec + rnd(-8, 8), 2, 95);
    p.tru[A_ACCESS] = rnd((float)j.lo, (float)j.hi);
    p.tru[A_MONEY] = rnd(10, 92);
    p.tru[A_IDEO] = std::pow(r().f(), 1.6f) * 80 + 4;      // sympathy is scarce, and scarcer every year
    p.tru[A_EGO] = rnd(10, 92);
    p.tru[A_VULN] = std::pow(r().f(), 1.4f) * 75 + 4;
    p.tru[A_NERVE] = rnd(20, 92);
    p.tru[A_DISC] = rnd(22, 95);
    p.tru[A_HONEST] = rnd(30, 96);
    p.tru[A_INFL] = clampf(j.infl + rnd(-12, 12), 0, 97);
    p.diligence = rnd(45, 98);
    p.craft = rnd(5, 25);
    p.firstDay = g.day;
    for (int i = 0; i < N_ATTR; i++) p.app[i] = p.tru[i];
    if (p.tru[A_HONEST] < 50 && p.tru[A_MONEY] > 55 && pct(50)) {
        p.fabricator = true;
        p.app[A_ACCESS] = clampf(p.tru[A_ACCESS] + rnd(12, 28), 0, 97);
    }
    if (r().f() < dangleChance) makeDangle(p);
    for (int i = 0; i < N_ATTR; i++) { p.estV[i] = 50; p.estC[i] = 0; }
    p.estV[A_ACCESS] = (j.lo + j.hi) / 2.f; p.estC[A_ACCESS] = 20;
    p.estV[A_INFL] = (float)j.infl; p.estC[A_INFL] = 25;
    initSkills(p, false);
    return p;
}

/** The adversary builds a dangle to look like exactly what a case officer hopes to find. */
void Sim::makeDangle(Person& p) {
    p.dangle = true;
    p.fabricator = false;
    p.app[A_ACCESS] = clampf(p.tru[A_ACCESS] + rnd(8, 20), 0, 96);
    if (r().coin()) { p.app[A_MONEY] = rnd(68, 90); p.app[A_IDEO] = rnd(10, 35); }
    else { p.app[A_IDEO] = rnd(62, 85); p.app[A_MONEY] = rnd(30, 55); }
    p.app[A_EGO] = rnd(55, 85);
    p.app[A_NERVE] = rnd(62, 85);
    p.app[A_DISC] = rnd(70, 92);
    p.app[A_HONEST] = rnd(72, 92);
    p.diligence = rnd(85, 99);
}

static std::string subst(std::string s, const std::string& key, const std::string& val) {
    size_t i = s.find(key);
    if (i != std::string::npos) s.replace(i, key.size(), val);
    return s;
}

Site Sim::makeSite(int type, int district) {
    const Theatre& t = T();
    Site s;
    s.id = g.nextId++;
    s.type = type; s.district = district;
    std::string name;
    for (int tries = 0; tries < 40; tries++) {
        if (type == ST_ROUTE) {
            int n = 0;
            for (auto& o : g.sites) if (o.type == ST_ROUTE) n++;
            name = fstr("Route %c: ", 'A' + (n % 26)) + t.street[district][r().n(3)] + ", then " + t.park[district] + ", then " + t.station[r().n(8)];
        } else {
            const auto& tp = type == ST_MEET ? t.meetT : (type == ST_DROP ? t.dropT : t.signalT);
            name = tp[r().n((int)tp.size())];
            name = subst(name, "%P", t.venue[r().n((int)t.venue.size())]);
            name = subst(name, "%S", t.street[district][r().n(3)]);
            name = subst(name, "%K", t.park[district]);
            name = subst(name, "%T", t.station[district]);
        }
        if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = (char)toupper(name[0]);
        name += std::string(" [") + t.district[district] + "]";
        bool clash = false;
        for (auto& o : g.sites) if (o.name == name) clash = true;
        if (!clash) break;
        name += fstr(" (%d)", s.id);
    }
    s.name = name;
    s.cover = clampf(rnd(25, 85) + t.dist[district] * 3, 5, 95);
    s.sight = rnd(20, 90);
    return s;
}

Site& Sim::inherit(int type, int district) {
    Site s = makeSite(type, district);
    s.casing = 2;
    s.exposure = rnd(15, 45);
    s.uses = 3 + r().n(9);
    casingEstimate(s);
    g.sites.push_back(s);
    return g.sites.back();
}

/** Issue the next requirement whose start month has arrived, or null if none is available. */
Requirement* Sim::nextRequirement() {
    const Theatre& t = T();
    int month = (g.day - g.postStart) / 30;
    int best = -1;
    for (int i = 0; i < (int)t.reqs.size(); i++) {
        if (std::find(g.usedReqTemplates.begin(), g.usedReqTemplates.end(), i) != g.usedReqTemplates.end()) continue;
        if (t.reqs[i].month > month) continue;
        if (best < 0 || r().f() < 0.35f) best = i;
    }
    if (best < 0) return nullptr;
    const ReqT& rt = t.reqs[best];
    g.usedReqTemplates.push_back(best);
    Requirement q;
    q.id = g.nextReqNo++;
    q.sector = rt.sector; q.title = rt.title; q.text = rt.text; q.kind = rt.kind;
    q.need = rt.kind == RK_COLLECT ? (float)std::lround(rt.need * 0.65f * (1 + 0.3f * t.role)) : (float)rt.need;
    q.issued = g.day;
    q.due = rt.span > 0 ? g.day + rt.span : -1;
    q.priority = rt.span > 0 ? 1 : 2;
    g.reqs.push_back(q);
    return &g.reqs.back();
}

std::string Sim::officerName() {
    for (int i = 0; i < 200; i++) {
        std::string n = std::string(RU_FIRST[r().n((int)RU_FIRST.size())]) + " " + RU_LAST[r().n((int)RU_LAST.size())];
        if (std::find(g.usedNames.begin(), g.usedNames.end(), n) == g.usedNames.end() && n.find(g.officer) == std::string::npos) { g.usedNames.push_back(n); return n; }
    }
    return "N. N.";
}

// ============================================================================ a new career, a new posting
void Sim::newCareer(uint64_t seed, const std::string& officerName_, int difficulty, bool withTraining) {
    CareerOpts o;
    o.start = withTraining ? TH_MOSCOW : TH_LONDON;
    o.difficulty = difficulty;
    newCareer(seed, officerName_, o);
}
int Sim::startRank(int theatre) { return std::max(0, std::min(3, THEATRES[theatre].slot)); }
const Officer* Sim::rezident() const {
    for (auto& o : g.officers) if (o.role == ROLE_REZIDENT && !o.gone) return &o;
    return nullptr;
}
void Sim::newCareer(uint64_t seed, const std::string& officerName_, const CareerOpts& opt) {
    int difficulty = opt.difficulty;
    g = GameState();
    closeCalls.clear(); careerGen++;             // (what happened to the last career's officer in the street is not this one's)
    g.seed = seed;
    g.difficulty = std::max(0, std::min(2, difficulty));
    g.delegate = opt.delegate & DL_ALL;
    g.deputy = (g.delegate & (DL_ROUTINE | DL_STORES | DL_AGENDA | DL_ROUTES | DL_SITES)) != 0;   // the routine is his; the decisions are yours
    g.sbWatch = std::max(25, std::min(200, opt.sbWatch));
    g.sbBudget = std::max(25, std::min(300, opt.sbBudget));
    g.sbEvents = std::max(0, std::min(300, opt.sbEvents));
    g.rng.s = seed * 0x9E3779B97F4A7C15ull + 12345;
    std::string n = officerName_;
    while (!n.empty() && n.back() == ' ') n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(n.begin());
    if (!n.empty()) g.officer = n;
    rep = nullptr; subj = nullptr;
    actAs(nullptr);
    g.patronName = RU_LAST[r().n((int)RU_LAST.size())];
    int start = std::max(0, std::min((int)N_THEATRE - 1, opt.start));
    int scen = std::max(0, std::min(N_SCENARIO - 1, opt.scenario));
    if (opt.challenge > 0) { scen = challengeScenario(opt.challenge); g.challenge = opt.challenge; }       // the daily challenge: the same case for everybody today
    int caseTh = -1, caseOp = 0;
    if (opt.week > 0) { int ci; uint32_t sd; weekCase(opt.week, caseTh, ci, sd); caseOp = caseOpKind(ci); g.week = opt.week; }   // this week's challenge
    else if (opt.caseTheatre > 0 && opt.caseTheatre < N_THEATRE && opt.caseOp > 0) { caseTh = opt.caseTheatre; caseOp = opt.caseOp; }   // a case of your own making
    if (caseTh > 0) { scen = 1; g.scenTheatre = caseTh; g.scenOp = caseOp; }
    if (scen) start = caseTh > 0 ? caseTh : SCENARIOS[scen].theatre;
    g.background = std::max(0, std::min(3, opt.background));
    g.ironman = opt.ironman;
    g.startTheatre = start;
    if (opt.worldDay > 0) {                      // a career in a server's shared world: no course, no scenario, the world's date
        g.world = true;
        g.worldStartDay = opt.worldDay;
        g.worldEnd = opt.worldEnd > opt.worldDay ? opt.worldEnd : dayOf(1991, 12, 25);
        if (opt.agency == 2) g.worldEnd = std::min(g.worldEnd, dayOf(1990, 10, 3));      // the friends' state ends first
        if (start == TH_MOSCOW) start = TH_LONDON;
        start = worldCity(start, opt.worldDay);
        g.startTheatre = start;
    }
    switch (g.background) {
        case 1: g.you.tradecraft += 14; g.assessment -= 6; g.langs[0] -= 12; break;           // counter-intelligence
        case 2: g.langs[0] = 82; g.langs[1] = 55; g.assessment += 6; g.you.tradecraft -= 8; break;   // the Institute of Languages
        case 3: g.patron = 75; g.you.tradecraft -= 8; g.assessment -= 4; break;              // well connected
        default: break;
    }
    // begun later, the officer has the years behind him that a full career would have given him
    int slot = THEATRES[start].slot;
    if (slot >= 1) {
        g.rank = startRank(start);
        g.you.tradecraft += 7.f * slot; g.assessment += 7.f * slot;
        int l = THEATRES[start].lang;
        g.langs[l] = std::max(g.langs[l], 55.f + 6 * slot);
    }
    if (opt.internal > 0 && !scen && opt.worldDay <= 0) {      // the Second Chief Directorate: Moscow, not a station abroad
        g.nature = std::max(0, std::min(4, opt.nature));
        internalStart(opt.internal);
        g.startTheatre = TH_MOSCOW;
        if (g.background == 3) g.standCentre = clampf(g.standCentre + 8, 0, 100);
        return;
    }
    g.illegal = opt.illegal && !scen;
    g.nature = std::max(0, std::min(4, opt.nature));
    g.agency = opt.agency == 2 ? 2 : 0;
    if (g.agency == 2) { g.langs[1] = std::max(g.langs[1], 92.f); }      // a German among Germans
    startPosting(start, true);
    afterPosting();
    familySetup(opt.kids);
    if (g.background == 3) g.standCentre = clampf(g.standCentre + 8, 0, 100);
    switch (g.nature) {                          // what stays with him (the posting-by-posting part is in startPosting)
        case 1: g.you.tradecraft += 8; g.standRez = clampf(g.standRez - 5, 0, 100); break;
        case 2: g.assessment += 8; g.cover = clampf(g.cover + 10, 0, 100); g.you.tradecraft -= 5; break;
        case 3: g.standCentre = clampf(g.standCentre + 6, 0, 100); g.fatigue = 25; break;
        case 4: for (auto& p : g.persons) if (p.stage == AGENT) p.rapport = clampf(p.rapport - 4, 0, 100); break;
        default: break;
    }
    if (scen) scenarioSetup(scen);
}

/**
 * Where Centre sends you next. The career has four slots; the city that fills the next one depends on
 * how the last tour went, and on whether the Western services now know your face.
 */
int Sim::pickNext(float score, std::string& why) {
    int slot = T().slot;
    bool known = g.blown > 0;
    if (slot <= 0) {
        if (score >= 45 && g.recalls == 0 && pct(30)) {
            why = "Centre was satisfied with London. The Fifth Department asks for you in Rome: the largest Communist party in the West, the Vatican, and NATO's southern command, all in one city.";
            return TH_ROME;
        }
        if (score >= 45 && g.recalls == 0 && pct(40)) {
            why = "Centre was satisfied with London. The Third Department keeps you in the North: Helsinki, the biggest station in Scandinavia, where the European security conference will bring every Western foreign ministry to one city.";
            return TH_HELSINKI;
        }
        if (score >= 45 && g.recalls == 0) {
            why = "Centre was satisfied with London. The Third Department asks for you in Vienna, where the force-reduction talks will bring every NATO capital's clerks to one city.";
            return TH_VIENNA;
        }
        why = "Centre was not satisfied with London. Your file goes to the Seventeenth Department, which needs officers in New Delhi: lightly watched, full of volunteers, and a long way from anywhere that matters to Yasenevo.";
        return TH_DELHI;
    }
    if (slot == 1) {
        if (known) {
            why = "The Americans do not grant visas to officers whose photographs are in their files. Washington is closed to you. The Fourth Department takes you for Berlin, where nobody needs a visa to work against the West.";
            return TH_BERLIN1;
        }
        if (score >= 50 && pct(35)) {
            why = "Your tour has been noticed. The Fifth Department wants a head of the scientific and technical line in Paris, where the French will sell almost anything the Americans have not forbidden.";
            return TH_PARIS;
        }
        if (score >= 50) {
            why = "Your tour has been noticed in the First Department. The main adversary's capital is the post every officer of your generation wants.";
            return TH_WASHINGTON;
        }
        why = "The First Department has stronger candidates for Washington. The Fourth Department (the two Germanies) takes you for the Representation in Berlin-Karlshorst.";
        return TH_BERLIN1;
    }
    if (known) {
        why = "The Federal Republic will not accredit an officer whose face is in the Western files. You return to Berlin-Karlshorst, as head of a line.";
        return TH_BERLIN2;
    }
    if (score >= 55 && g.rank >= 3) {
        why = "The Fourth Department proposes you as Rezident in Bonn. The Chairman has signed the order.";
        return TH_BONN;
    }
    why = "The post of Rezident in Bonn has gone to another colonel. You are posted to the Representation in Berlin-Karlshorst, as head of a line.";
    return TH_BERLIN2;
}

int Sim::worldCity(int theatre, int day) {
    if (theatre == TH_BERLIN1 || theatre == TH_BERLIN2) return day >= dayOf(1985, 1, 1) ? TH_BERLIN2 : TH_BERLIN1;
    return std::max((int)TH_LONDON, std::min((int)N_THEATRE - 1, theatre));
}

/** In the shared world any city can come next: a good tour moves you up, a known face keeps you out of some. */
int Sim::pickNextWorld(float score, std::string& why) {
    static const int CITY[] = {TH_LONDON, TH_VIENNA, TH_HELSINKI, TH_ROME, TH_DELHI, TH_WASHINGTON, TH_PARIS, TH_BERLIN1, TH_BONN};
    int slot = T().slot, best = -1, bestV = -999;
    bool known = g.blown > 0;
    for (int c : CITY) {
        int th = worldCity(c, g.day + 1);
        if (th == g.theatre || (THEATRES[g.theatre].slot == THEATRES[th].slot && THEATRES[g.theatre].city == THEATRES[th].city)) continue;
        int sl = THEATRES[th].slot;
        int v = (score >= 50 ? sl * 10 : -std::abs(sl - slot) * 10) + r().n(12);
        if (known && (th == TH_WASHINGTON || th == TH_BONN || th == TH_LONDON || th == TH_PARIS)) v -= 40;
        if (sl > slot + 1) v -= 25;
        if (v > bestV) { bestV = v; best = th; }
    }
    if (best < 0) best = TH_DELHI;
    const Theatre& nx = THEATRES[best];
    why = std::string(score >= 50 ? "Your tour has been noticed. " : score >= 30 ? "Your tour is judged adequate. " : "Centre is not pleased with your tour. ")
        + (known && best != TH_WASHINGTON && best != TH_BONN ? "Your face is in the Western files, and some capitals will not accredit you. " : "")
        + "The personnel directorate posts you to " + nx.city + ".";
    return best;
}

void Sim::startPosting(int theatre, bool first) {
    g.theatre = theatre;
    const Theatre& t = T();
    g.postStart = dayOf(t.sy, t.sm, t.sd);
    g.postEnd = dayOf(t.ey, t.em, t.ed);
    if (g.world) {                               // the shared world: the tour begins today, wherever today is
        g.postStart = first ? g.worldStartDay : g.day + 1;
        g.postEnd = std::min(g.postStart + WORLD_TOUR, g.worldEnd);
        g.worldTours++;
    }
    g.day = g.postStart;
    g.phase = PH_PLAY;
    rep = nullptr; subj = nullptr;
    actAs(nullptr);
    // --- a clean desk
    g.persons.clear(); g.sites.clear(); g.rolls.clear(); g.reqs.clear(); g.cables.clear(); g.outQ.clear(); g.pending.clear();
    g.officers.clear(); g.decisions.clear(); g.plan.clear(); g.reports.clear(); g.csDays.clear(); g.ledger.clear(); g.sdrLog.clear();
    // a new city, a new adversary: nobody here has learned your habits yet
    for (auto& row : g.habit) for (float& x : row) x = 0;
    for (float& x : g.habitD) x = 0;
    g.advAlert = 0;
    g.ops.clear(); g.lastOpDay = g.day; g.opsWon = g.opsLost = 0;
    g.rivalId = -1; g.rivalNext = -1; g.rivalPull = 0; g.rivalWins = 0; g.inspectNext = g.day + 70 + r().n(50); g.inspectDay = -1;
    g.ambition = -1; g.ambState = 0; g.ambDay = -1; g.ambBase = 0; g.askNext = -1;
    lineNStart();
    if (!training()) moment(MO_POSTING, std::string("Arrived in ") + T().city + (g.illegal ? " as an illegal" : std::string(" as ") + T().cover));
    life2Posting();
    life3Posting();
    g.momCable = 0; g.moleNext = -1; g.moleSuspect = -1; g.moleTipDay = -1; g.moleTipSite = -1; g.gateNext = -1; g.famNext = -1; g.extraDay = -1;
    g.zenit.clear(); g.krLog.clear(); g.usedReqTemplates.clear(); g.histDone.clear(); g.usedNames.clear();
    g.mSpotted = g.mMeetings = g.mAborts = g.mRolls = 0; g.mValue = 0;
    engagePosting();
    makePool(); g.krEst = -1;
    weather(true);
    g.busyUntil = -1; g.standDownUntil = -1; g.busyWhy.clear(); g.evLast.clear(); g.lastCarDay = -99;
    for (float& m : g.distMod) m = 1;
    g.planLevel = -1; g.planYear = 0; g.leaveFrom = g.leaveTo = -1; g.leaveYear = 0;
    g.wifeHere = true; g.wifeSignal = -1; g.home = clampf(g.home + 10, 45, 80);
    g.skimmed = 0; g.patronSaved = false; g.gru = 50; g.dirt *= 0.4f;
    g.lastHomeGift = g.lastChiefGift = -9999;
    if (g.game == 1 || g.game == 2) g.gameLog += fmtShort(g.day) + "  The game ended with your posting.\n";
    g.game = 0;
    g.totSpotted = g.totRecruited = g.totRolls = g.totReqDone = g.totArrested = g.totAborts = g.totExfil = 0; g.totValue = 0;
    g.you.street = 8;
    g.you.heat = g.you.peakHeat = clampf(t.heat0 + g.blown * t.blownHeat + (g.nature == 1 ? -4.f : g.nature == 3 ? 5.f : 0.f), 0, 80);
    g.fatigue = 10; g.cover = 70; g.standRez = 50; g.paperwork = 2; g.overdueDays = 0;
    if (first) g.standCentre = 45;
    g.funds = 0;
    money((int)std::lround(P(120) * (1 + 0.5f * t.subs) * (g.nature == 4 ? 1.5f : 1.f)), "Balance taken over from your predecessor");
    g.film = 6 + 2 * t.role; g.cameras = t.role > 0 ? 1 : 0; g.containers = 3; g.pads = t.role > 0 ? 2 : 0; g.lineNPkgs = 0;
    g.stationFilm = 40; g.stationCameras = 2 + t.role; g.stationPads = 6; g.resupplyOrdered = false;
    g.secBonusUntil = -1; g.ryanPolicy = -1; g.krPending = false; g.warnedLow = false;
    g.a4Base = t.a4Base; g.a4 = t.a4Base;
    g.lastReqIssue = g.day; g.lastFundsReq = -9999; g.lastLineN = g.day - 60; g.lastApproach = g.day;
    if (t.training) { g.ledger.clear(); tutorialSetup(); return; }

    // --- the station
    auto addOfficer = [&](int role, int rank) -> Officer& {
        Officer o;
        o.id = g.nextId++; o.role = role; o.rank = rank; o.name = officerName();
        o.a.tradecraft = rnd(30, 62); o.a.street = rnd(25, 60); o.a.heat = o.a.peakHeat = clampf(t.heat0 + rnd(-6, 12), 4, 60);
        o.nose = rnd(30, 62); o.diligence = rnd(55, 95);
        g.officers.push_back(o);
        return g.officers.back();
    };
    if (t.role < 3) {
        // his temperament follows from the world and the city, not from the dice, so the same world number gives the same man
        Officer& rz = addOfficer(ROLE_REZIDENT, 3);
        uint64_t h = (g.seed + 1) * 0x9E3779B97F4A7C15ull ^ (uint64_t)(theatre + 7) * 0xC2B2AE3D27D4EB4Full;
        h ^= h >> 29; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 32;
        rz.temper = (int)(h % 5);
    }
    addOfficer(ROLE_KR, 2);
    addOfficer(ROLE_TECH, 1);
    for (int i = 0; i < t.colleagues; i++) addOfficer(ROLE_COLLEAGUE, r().n(3));
    for (int i = 0; i < t.subs; i++) {
        Officer& o = addOfficer(ROLE_SUB, std::max(0, std::min(g.rank - 1, r().n(3))));
        o.assign = i == 0 ? AS_SUPPORT : (i % 2 ? AS_SPOT : AS_HANDLE);
        if (t.subs == 1) o.assign = AS_SPOT;
        o.sector = i % N_SECTOR;
        if (t.role == 1) { o.a.tradecraft = rnd(24, 40); o.nose = rnd(25, 45); }      // a first-tour officer
    }
    // --- treachery. Most stations are clean. You do not know whether this one is.
    static const float MOLE[] = {22, 30, 40, 35};
    if (pct(MOLE[std::max(0, t.slot) % 4])) {
        std::vector<int> cand;
        for (size_t i = 0; i < g.officers.size(); i++) if (g.officers[i].role == ROLE_COLLEAGUE || g.officers[i].role == ROLE_SUB) cand.push_back((int)i);
        if (!cand.empty()) {
            Officer& o = g.officers[cand[r().n((int)cand.size())]];
            o.mole = true;
            o.moleDay = g.postStart + r().n(std::max(1, (g.postEnd - g.postStart) * 6 / 10));
        }
    }
    std::vector<int> subs;
    for (auto& o : g.officers) if (o.role == ROLE_SUB) subs.push_back(o.id);

    // --- inherited sites
    Site& m1 = inherit(ST_MEET, 4); int m1id = m1.id;
    int m2id = inherit(ST_MEET, 5).id;
    int d1id = inherit(ST_DROP, 7).id;
    int sgid = inherit(ST_SIGNAL, 0).id;
    if (pct(15)) site(d1id)->burned = true;
    if (t.role >= 1) inherit(ST_ROUTE, 3);
    int m3id = -1, d2id = -1, sg2id = -1;
    if (t.role >= 2) { m3id = inherit(ST_MEET, 6).id; d2id = inherit(ST_DROP, 6).id; sg2id = inherit(ST_SIGNAL, 1).id; inherit(ST_MEET, 7); }
    for (int i = 0; i < 4 + t.role; i++) nextRequirement();

    // --- the agents your predecessor hands over
    auto handOver = [&](int sector, int handler, int meetA, int meetB, int drop, int signal, int firstMeet) -> int {
        Person a = makePerson(sector, 0);
        a.fabricator = false;
        for (int i = 0; i < N_ATTR; i++) a.app[i] = a.tru[i];
        a.tru[A_ACCESS] = a.app[A_ACCESS] = clampf(a.tru[A_ACCESS], 50, 78);
        a.stage = AGENT;
        a.codename = CODENAMES[g.codenameIdx++ % CODENAMES.size()];
        a.rapport = rnd(30, 42); a.commitment = 80; a.stress = rnd(20, 40);
        a.suspicion = pct(12) ? rnd(28, 38) : rnd(0, 12);
        a.camera = true; a.film = 2; a.tempo = 2; a.craft = rnd(25, 40);
        a.salary = P(30 + r().n(5) * 5); a.owed = a.salary;
        a.meetEvery = 28; a.meetSites = {meetA, meetB};
        a.dropEvery = 14; a.dropSite = drop; a.signalSite = signal;
        a.nextMeet = g.day + firstMeet; a.nextDrop = g.day + firstMeet + 4;
        a.sanction = 2; a.traceState = 2; a.firstDay = g.day - 400; a.meetings = 14; a.lastContact = g.day - 23;
        a.handler = handler;
        if (handler) a.witting.push_back(handler);
        for (auto& q : g.reqs) if (q.kind == RK_COLLECT && q.sector == sector) a.reqId = q.id;
        for (int i = 0; i < N_ATTR; i++) { a.estC[i] = 45; a.estV[i] = clampf(a.app[i] + r().gauss() * 10, 0, 100); }
        a.file.push_back(gx(&a, pad(fstr("%d", dateOf(g.day).y - 1), 11) + "Recruited by your predecessor's line on a material basis. Photographs documents at his place of work with a Minox."));
        a.file.push_back(pad(fmtShort(g.day), 11) + (handler ? "Taken over by " + officer(handler)->title() + " under the existing communications plan." : std::string("Handed over to you by the departing officer.")));
        // the predecessor's friends at the station know of him
        for (auto& o : g.officers) if (o.role == ROLE_COLLEAGUE && pct(18)) a.witting.push_back(o.id);
        g.persons.push_back(a);
        schedule(g.persons.back());
        return a.id;
    };
    int mine = handOver(r().coin() ? MILITARY : SCITECH, 0, m1id, m2id, d1id, sgid, 5);
    std::string others;
    if (t.role >= 2) {
        int id2 = handOver(POLITICAL, subs.size() > 1 ? subs[1] : 0, m3id, m2id, d2id, sg2id, 9);
        others += person(id2)->codename + " (" + handlerName(*person(id2)) + ")";
        if (t.role >= 3) {
            int id3 = handOver(SECURITY, subs.size() > 2 ? subs[2] : 0, m2id, m3id, -1, -1, 12);
            person(id3)->dropEvery = 0;
            others += ", " + person(id3)->codename + " (" + handlerName(*person(id3)) + ")";
        }
    }
    // --- a developmental contact he also leaves you
    {
        Person c = makePerson(POLITICAL, 0.15f);
        c.stage = DEVELOPING; c.rapport = rnd(26, 36); c.commitment = rnd(8, 18);
        c.firstDay = g.day - 90; c.meetings = 4; c.lastContact = g.day - 20;
        for (int i = 0; i < N_ATTR; i++) { c.estC[i] = 25; c.estV[i] = clampf(c.app[i] + r().gauss() * 17, 0, 100); }
        c.file.push_back(pad(fmtShort(g.day - 80), 11) + "Met by your predecessor at a reception. Four lunches since. Assessment incomplete.");
        g.persons.push_back(c);
    }
    Person& a = *person(mine);
    Person& c = g.persons.back();
    std::string names;
    for (int id : subs) names += (names.empty() ? "" : ", ") + officer(id)->title();
    std::string rolePara =
        t.role == 0 ? "I expect: contact reports written up without delay, new contacts every month, and no heroics."
        : t.role == 1 ? "You are a senior officer now, and I attach " + names + " to you. He is in his first tour. Give him work (Station screen), watch what he does with it, and remember that his mistakes are entered against your name as well as his."
        : t.role == 2 ? "You head the line. Under you: " + names + ". You decide who spots, who handles which case, and who watches whose back (Station screen; Contacts for the cases). You will run fewer agents yourself than you would like. That is what the post means."
        : "You are appointed Rezident. Your operational officers: " + names + ". You answer to this department for everything they do and everything they fail to do. Nobody will approve your operations for you, and nobody will share the blame.";
    subj = &a;
    cable(t.role == 3 ? "Centre" : "Rezident", "Arrival: your duties",
          "Comrade " + g.officer + ",\n\nYou are posted to the " + t.city + " rezidentura under cover of " + t.cover + ", " + t.embassy + ". "
              "Your cover duties are real work and the Ambassador expects to see you doing them.\n\n" + rolePara + "\n\n"
              "You take over personally agent " + a.codename + " (" + a.job + ", " + a.employer + ") and one developmental contact, " + c.name + ". "
              + (others.empty() ? "" : "Also inherited by your officers: " + others + ". ")
              + "The files and the inherited operational sites are in your safe. Treat every inherited site as known through your predecessor's habits: re-case them and find your own.\n\n"
              "First meeting with " + a.codename + ": " + fmtDay(a.nextMeet) + ", evening, " + site(m1id)->name + ". He is owed last month's money.\n\n"
              + t.local + "\n\n" + (t.role == 3 ? "HEAD OF THE FOURTH DEPARTMENT" : "REZIDENT"));
    subj = nullptr;
    cable("Centre", "Requirements",
          "The current information requirements for your line are attached (see the Centre screen). Material is graded on receipt by pouch. "
          "Use the cipher channel only where the delay of the pouch would reduce the value of the information.\n\nCENTRE");
    attention = false;
    dawn();
}

// ============================================================================ the end of a posting
std::string Sim::summary() {
    int agents = 0;
    for (auto& p : g.persons) if (p.stage == AGENT) agents++;
    return std::string("POSTING RECORD: ") + RANK[g.rank] + " " + g.officer + ", " + T().city + ", " + fmtShort(g.postStart) + " to " + fmtShort(std::min(g.day, g.postEnd)) + "\n"
           + fstr("  Contacts spotted ............ %d\n  Recruitments ................ %d\n  Agents active at the end .... %d\n  Agents lost to arrest ....... %d\n"
                  "  Items of material graded .... %d\n  Total evaluated worth ....... %d\n  Requirements satisfied ...... %d\n  Operational acts aborted .... %d\n",
                  g.totSpotted, g.totRecruited, agents, g.totArrested, g.totRolls, (int)std::lround(g.totValue), g.totReqDone, g.totAborts)
           + (g.totExfil > 0 ? fstr("  Agents brought out .......... %d\n", g.totExfil) : std::string(""))
           + "  Standing with the " + T().chief + ": " + word(g.standRez, W_STAND, 5) + "\n  Standing with Centre: " + word(g.standCentre, W_STAND, 5) + "\n";
}

void Sim::endPosting(int how, const std::string& title, const std::string& text) {
    if (g.scenario) { scenarioFinish(false, title + "\n\n" + text); return; }
    if (g.irRound > 0 && !g.irDone) return;                  // the interrogation first; the posting ends when it is over
    if (how == END_RECALLED && !g.illegal && interroStart(2, title, text)) return;
    if (g.illegal && (how == END_PNG || how == END_EXPELLED)) {
        // an illegal is not expelled: if his legend still holds they let him go, and Centre brings him out that night; if not, he is arrested
        if (g.legend >= 50) {
            g.legend = 0;
            g.illegal = false;
            endPosting(END_EXPELLED, "BROUGHT OUT", "They held you for a night and let you go: your papers stood up, just. Centre did not wait to see whether they would stand up twice. "
                       "You were out of the country by the emergency route before morning, and your legend (the name, the business, the life) is dead.\n\n" + text);
            g.illegal = true;
            return;
        }
        illegalCaught(text);
        return;
    }
    const Theatre& t = T();
    if (!t.training && how == END_TOUR) attestation(true);
    g.planLevel = -1;
    PostRec rec;
    rec.theatre = g.theatre; rec.startDay = g.postStart; rec.endDay = std::min(g.day, g.postEnd); rec.how = how;
    rec.cause = how == END_PNG ? pngCause : 0;
    rec.spotted = g.totSpotted; rec.recruited = g.totRecruited; rec.arrested = g.totArrested; rec.rolls = g.totRolls;
    rec.reqDone = g.totReqDone; rec.aborts = g.totAborts; rec.value = g.totValue; rec.exfil = g.totExfil;
    for (auto& p : g.persons) {
        if (p.codename.empty()) continue;
        if (p.stage == AGENT) rec.agentsAtEnd++;
        std::string truth = p.dangle ? "A PROVOCATION: the adversary's man when recruited" : p.doubled ? "caught and TURNED by the adversary" : p.fabricator ? "genuine, but invented part of his material" : "genuine";
        rec.agents.push_back(pad(p.codename, 10) + pad(clip(p.name + ", " + p.job, 46), 48) + pad(STAGE_LABEL[p.stage], 16) + truth);
    }
    for (auto& o : g.officers) if (o.mole) rec.agents.push_back("  (" + o.title() + " of the rezidentura worked for the adversary from " + fmtShort(o.moleDay) + (o.gone ? "; he did not finish the tour.)" : "; he was never caught.)"));
    // what Centre weighs: product first, then requirements met, then the network you leave behind, less the people you lost
    float score = 30 * std::min(1.5f, g.totValue / t.valuePar) + g.totReqDone * 2 + std::min(g.totRecruited, 8) * 1.f + std::min(rec.agentsAtEnd, 6) * 2
                  - g.totArrested * 5 / (1 + 0.5f * t.role) + std::min(g.totExfil, 3) * 2.f + std::min(g.opsWon, 4) * 3.f - std::min(g.opsLost, 3) * 1.f + (g.standCentre - 50) * 0.25f;   // a man brought out is a man not lost
    if (!t.training) score += clampf((g.patron - 30) * 0.1f, -3, 6);          // somebody at Centre reads the file kindly, or does not
    if (how == END_PNG) score -= 20;
    bool glossed = g.gloss > 0 && score < 45;                 // a rosy account in Moscow, and a record that does not bear it out
    if (glossed) score -= 4.f * std::min(g.gloss, 3);
    g.gloss = 0; g.lastCentreVisit = -1;
    std::string ambNote = t.training ? std::string() : ambitionEnd(how, score);
    if (how == END_RECALLED) score -= 35;
    score += irScoreAdj;
    std::string lnNote = t.training ? std::string() : lineNEnd(score);
    alumniLeave();
    if (!t.training) moment(how == END_TOUR ? MO_POSTING : MO_EXPULSION, std::string("Left ") + t.city + ": " + title);
    if (g.ryanPolicy == 0) score += 4;
    score = clampf(score, 0, 100);
    rec.score = score;
    rec.verdict = score >= 72 ? "Outstanding" : score >= 50 ? "Good" : score >= 30 ? "Satisfactory" : "Unsatisfactory";
    std::string notes = ambNote + lnNote;
    if (glossed) notes += "The department compared your account of the station in Moscow with the record, and noted the difference.\n";
    int before = g.rank;
    if (score >= 50 && g.rank < (g.world ? 3 : std::min(3, t.slot + 1))) g.rank++;
    else if (score >= 30 && g.rank < (g.world ? 2 : t.slot)) g.rank++;
    if (t.slot == 3 && t.role == 3 && score >= 72 && g.rank == 3) g.rank = 4;
    if (g.rank > before) { notes += std::string("Promoted to ") + RANK[g.rank] + ". Two points of tradecraft to spend on the Career screen.\n"; g.perkPts += 2; g.perkEarned += 2; }
    if (score >= 72) rec.award = "Order of the Red Banner";
    else if (score >= 58) rec.award = "Order of the Red Star";
    if (!rec.award.empty()) { g.awards.push_back(fstr("%d  ", dateOf(g.day).y) + rec.award + " (" + t.city + ")"); notes += "Awarded the " + rec.award + ".\n"; }
    if (g.ryanPolicy == 0) notes += "A note on file records that your line's RYAN returns of 1981-84 were later judged the more accurate.\n";
    rec.rankAtEnd = g.rank;
    if (!t.training) g.patron = clampf(g.patron + (score >= 58 ? 8.f : score < 30 ? -10.f : 0.f), 0, 100);
    if (score < 25) g.poorPostings++; else g.poorPostings = 0;
    if (how == END_PNG) { g.png++; g.blown++; }
    if (how == END_EXPELLED) g.blown++;
    if (how == END_RECALLED) g.recalls++;
    std::string record = summary();
    g.record.push_back(rec);
    g.standCentre = clampf(40 + (score - 45) * 0.35f, 20, 75);
    g.decisions.clear();
    attention = true;

    std::string eval = text + "\n\n------------------------------------------------------------\nCENTRE'S EVALUATION OF YOUR TOUR IN " + upper(t.city) + "\n\n"
                       + record + "\n  Verdict: " + rec.verdict + ".\n" + (notes.empty() ? "" : "  " + subst(notes, "\n", "\n  ")) + "\n"
                       "The files have been opened. The actual status of each of your agents is shown on the Career screen.\n";
    bool last = g.world ? g.day >= g.worldEnd - 45 : t.slot >= 3;
    if (!last && g.png >= 3)
        finishCareer("TRANSFERRED TO THE RESERVE", eval + "\nThree governments have now expelled you by name. No country will accredit you and no cover will hold. You are transferred to the active reserve and given a post in a ministry's foreign-relations department, where you will read what other men bring home.");
    else if (!last && (g.recalls >= 2 || g.poorPostings >= 2))
        finishCareer("A DESK IN THE ARCHIVES", eval + "\nThe personnel directorate has concluded that you will not be sent abroad again. A desk in the archives awaits you, and the long afternoons that go with it.");
    else if (last) {
        float avg = 0;
        for (auto& x : g.record) avg += x.score;
        avg /= g.record.size();
        std::string fate = g.rank >= 4 ? "You kept your general's stars through the reorganisation. When the First Chief Directorate became a service of its own in December, you were given a department of it. The files you spent twenty years filling moved with you, three floors up."
            : (g.rank == 3 && avg >= 45) ? "You were kept on. In the new service the colonels who had run agents were worth more than the generals who had run meetings."
            : "In the reductions of 1992 you were retired with the pension of your rank and a certificate. A bank in the Arbat took you on to look after what it called its security. The work was familiar.";
        if (g.agency == 2) {                      // the friends' service did not see 1991: the GDR went first
            finishCareer("BERLIN, OCTOBER 1990",
                eval + "\n------------------------------------------------------------\nBERLIN, 1989-1990\n\n"
                "On the night of the 9th of November 1989 the crossing points opened and the city walked through them. In January the crowd came into the Normannenstrasse itself, and the shredders could not keep up. "
                "The Main Directorate was given the spring to wind itself up, and used it to destroy what it could of its own files; the card index of its agents in the West went east, and came back, years later, with an American label.\n\n"
                "On the 3rd of October 1990 the state you served joined the one you had worked against. Your rank, your pension and your past became questions for a West German court. "
                + std::string(g.rank >= 3 ? "Some of the men you had run went to prison, and the prosecutors asked you to help them. You did not." : "You found work with an insurance company, and learned not to say what you had done before."));
        } else if (coupStart(eval, fate, how)) {
            return;
        } else
        finishCareer("MOSCOW, AUGUST 1991",
            eval + "\n------------------------------------------------------------\nMOSCOW, AUGUST 1991\n\n"            + std::string(how == END_TOUR ? "You came home in July." : "You had been home for some time, at a desk.") + " On the morning of the 19th of August there were tanks on the Garden Ring, and the Chairman of the Committee was a member of the State Committee for the State of Emergency. "
            "By the 22nd he was under arrest, and a crane was lifting the statue from its plinth in the square under the windows where you had reported for duty as a lieutenant.\n\n"
            "The First Chief Directorate sat out those three days at Yasenevo and issued no orders. In October it was detached from the Committee. In December the state you had served ceased to exist; "
            "your agents, those who were left, went on servicing their dead drops for a country that was no longer there.\n\n" + fate);
    } else {
        std::string why;
        g.nextTheatre = g.world ? pickNextWorld(score, why) : pickNext(score, why);
        const Theatre& nx = THEATRES[g.nextTheatre];
        g.phase = PH_INTERLUDE;
        g.interludeTitle = title;
        g.interludeText = eval + "\n------------------------------------------------------------\n" + why + "\n\n" + (g.world ? std::string() : std::string(nx.tour) + "\n\n")
                          + "Next posting: " + nx.city + ", from " + fmtDay(g.world ? g.day + 1 : dayOf(nx.sy, nx.sm, nx.sd)) + ", as " + nx.cover + "."
                          + (g.blown > 0 && nx.blownHeat > 0 ? "\n\nYou are known to the Western services by name and photograph. Expect attention from your first day." : "")
                          + "\n\nBefore you leave, the personnel directorate allows you one course:";
        g.interludeOpts = {"Advanced operational course at the Red Banner Institute (tradecraft)",
                           "Faculty of agent psychology (assessment of people)",
                           std::string("Language immersion: ") + (nx.lang == 0 ? "English" : "German")};
        deskStart();
    }
}

void Sim::finishCareer(const std::string& title, const std::string& text) {
    g.phase = PH_OVER;
    g.overTitle = title;
    std::string own;
    if (title != "DEFECTOR" && title != "LEFORTOVO") {
        std::vector<std::string> v;
        if (g.assets & 1) v.push_back("a Zhiguli in a garage");
        if (g.assets & 2) v.push_back("three rooms in a cooperative block");
        if (g.assets & 4) v.push_back("a dacha with an apple tree");
        if (!v.empty()) {
            own = "\n\nWhat the years abroad left you: ";
            for (size_t i = 0; i < v.size(); i++) own += (i == 0 ? "" : i + 1 == v.size() ? " and " : ", ") + v[i];
            own += std::string(". ") + (g.wifeHere && g.home >= 40 ? "Your wife is content with it." : g.wifeHere ? "Your wife says it was not worth it." : "You live there alone.");
        } else own = std::string("\n\nYou came home with what you left with") + (g.wifeHere ? "." : ", and to an empty flat.");
    }
    if (g.internal) own.clear();
    g.overText = text + own + "\n\n" + (g.internal ? internalSummary() : careerText());
    attention = true;
}

void Sim::chooseInterlude(int option) {
    if (g.phase != PH_INTERLUDE) return;
    int next = g.nextTheatre >= 0 ? g.nextTheatre : TH_LONDON;
    const Theatre& nx = THEATRES[next];
    bool fromCourse = T().training;
    if (option == 0) g.you.tradecraft = std::min(92.f, g.you.tradecraft + 8);
    else if (option == 1) g.assessment = std::min(92.f, g.assessment + 8);
    else g.langs[nx.lang] = std::min(95.f, g.langs[nx.lang] + 18);
    if (g.langs[nx.lang] < 35) g.langs[nx.lang] = 35;      // nobody is posted without the working minimum
    g.nextTheatre = -1;
    std::string desk = deskFinish();
    startPosting(next, fromCourse);
    afterPosting();
    if (!desk.empty()) cable("Centre", "Your weeks at the desk", desk + "\n\nCENTRE");
}

// ============================================================================ decisions
void Sim::decide(int decisionId, int option) {
    Decision d;
    bool found = false;
    for (size_t i = 0; i < g.decisions.size(); i++) if (g.decisions[i].id == decisionId) { d = g.decisions[i]; g.decisions.erase(g.decisions.begin() + i); found = true; break; }
    if (!found) return;
    actAs(nullptr);
    subj = nullptr;
    // answered at the desk, between days: what came of it is shown at once, and kept in today's report
    std::vector<std::string> out;
    struct Guard {
        Sim* s; std::vector<std::string>* out; bool on;
        ~Guard() {
            if (!on) return;
            s->rep = nullptr;
            std::string t;
            for (auto& l : *out) {
                s->g.reports[s->g.day].push_back(l);
                std::string x = l;
                while (!x.empty() && (x[0] == ' ' || x[0] == '*')) x.erase(0, 1);
                if (!x.empty()) t += (t.empty() ? "" : "\n\n") + x;
            }
            s->decideText = t;
        }
    } guard{this, &out, rep == nullptr && d.kind != DK_STREET && d.kind != DK_SCENE};
    if (guard.on) rep = &out;
    switch (d.kind) {
        case DK_OP_OFFER:
        case DK_OP_NAME:
            opDecide(d, option);
            break;
        case DK_AMBITION: ambitionDecide(d, option); break;
        case DK_AGENTASK: agentAskDecide(d, option); break;
        case DK_BETRAYED: betrayedDecide(d, option); break;
        case DK_LINEN: lineNDecide(d, option); break;
        case DK_INTERRO: interroDecide(d, option); break;
        case DK_COUP: coupDecide(d, option); break;
        case DK_MOLE: moleDecide(d, option); break;
        case DK_GATE: gateDecide(d, option); break;
        case DK_AGFAM: agFamDecide(d, option); break;
        case DK_ALUMNUS: alumniDecide(d, option); break;
        case DK_HONEY: honeyDecide(d, option); break;
        case DK_HEALTH: healthDecide(option); break;
        case DK_DEFECT: defectorDecide(d, option); break;
        case DK_WIFEFRIEND: wifeFriendDecide(d, option); break;
        case DK_INTERNAL: internalDecide(d, option); break;
        case DK_FIRSTCASE: case DK_TAIL: case DK_OPPO: case DK_ARC: engageDecide(d, option); break;
        case DK_RIVAL:
            rivalDecide(d, option);
            break;
        case DK_PLAYER_PITCH: {
            // an officer of the other side asked you to work for them; the server is told your answer
            g.extAnswers.push_back(std::to_string(d.ref) + "\x1f" + (option == 0 ? "1" : "0"));
            if (option == 0) {
                g.turned = true;
                g.you.heat = std::max(4.f, g.you.heat - 15);          // they call their teams off a man of their own
                cable("Your other employers", "Arrangements", "You will be contacted on the private channel. Go on as before. Nothing you do must change.\n\nThere will be money.");
            } else {
                g.standRez = clampf(g.standRez + 2, 0, 100);
                cable("Line KR", "An approach reported", "Your report of the approach is noted. You were right to refuse. Expect them to take more interest in you, not less.\n\nLINE KR");
                g.you.heat = clampf(g.you.heat + 6, 0, 100);
            }
            break;
        }
        case DK_SCENE: {
            int b = std::max(0, std::min(2, d.ref));
            g.sceneForce[b] = option;
            endDay();                               // the evening is played again, from the morning, as you chose to play it
            return;
        }
        case DK_VET: vetDecide(d, option); break;
        case DK_LOSS: lossDecide(d, option); break;
        case DK_WALK: {
            g.walkForce[d.ref & 3] = option < 0 ? 0 : option;
            endDay();                               // the day is played again, from the morning, with the walk as you walked it
            return;
        }
        case DK_RECEPTION: case DK_DROP: {
            int b = std::max(0, std::min(2, d.ref));
            (d.kind == DK_RECEPTION ? g.recForce : g.dropForce)[b] = std::max(0, option);
            endDay();
            return;
        }
        case DK_BRUSH: case DK_ENCOUNTER: case DK_SCENE2: {
            int b = std::max(0, std::min(2, d.ref));
            (d.kind == DK_BRUSH ? g.brushForce : d.kind == DK_ENCOUNTER ? g.encForce : g.scene2Force)[b] = std::max(0, option);
            endDay();                               // played again from the morning, with your answer in it
            return;
        }
        case DK_STREET: {
            int b = std::max(0, std::min(2, d.ref));
            int t = order(g.day, b).type;
            int finals = t == O_MEET_CLAN ? 3 : 2;
            if (option >= finals) {                 // a move in the street first: a side street, a shop window, a bus; then the question again
                int n = streetMoveCount(g.streetMoves[b]);
                int m = 1;
                for (int i = 0; i < n; i++) m *= 4;
                g.streetMoves[b] += (std::min(2, option - finals) + 1) * m;
                endDay();
                return;
            }
            g.streetForce[b] = (t == O_MEET_CLAN) ? std::max(0, std::min(2, option)) : (option == 0 ? 0 : 2);
            endDay();                               // the day is played again, from the morning, with your decision in it
            return;
        }
        case DK_APPROACH:
            if (d.ref == 1) { dirtDecide(option); break; }
            if (option == 0) {
                g.standRez = clampf(g.standRez + 3, 0, 100); g.paperwork += 4;
                g.you.heat = std::max(8.f, g.you.heat - 2);
                cable("Line KR", "Your report of an approach", "Your report is noted. You acted correctly. You will avoid the person concerned, vary your movements, and expect that for some weeks your own movements will be of interest to this Line as well as to the adversary.\n\nLINE KR");
            } else if (option == 2) {
                g.standRez = clampf(g.standRez + 2, 0, 100); g.paperwork += 5;
                cable("Line KR", "Your report of an approach", "Your report is noted, and so is your proposal. It has gone to Centre with this Line's support. Until Centre answers you will not see him, "
                      "and you will not discuss it with anybody, including your wife.\n\nLINE KR");
                gameStart();
            } else if (option == 3) westStart();
            else if (pct(35)) pend(g.day + 30 + r().n(150), P_SECRET, 0, 3);
            break;
        case DK_WEST: westDecide(d, option); break;
        case DK_ESCAPE:
            if (d.ref == 2 && d.title == "Nobody came" && option == 1) { Decision e = d; e.ref = 4; escapeDecide(e, 0); }
            else escapeDecide(d, option);
            break;
        case DK_CONFRONT: confrontDecide(d, option); break;
        case DK_CENTRE: centreDecide(option); break;
        case DK_FAMILY: familyDecide(d.ref, option); break;
        case DK_WALKIN: walkInDecide(d.ref, option); break;
        case DK_SUMMONS: summonsDecide(option); break;
        case DK_PLAN: planDecide(option); break;
        case DK_LEAVE: leaveDecide(option); break;
        case DK_WIFE: wifeDecide(option); break;
        case DK_GAME:
        case DK_GAME_OFFER:
            gameDecide(d.kind, option);
            break;
        case DK_EVENT:
            eventDecide(d.ref, option);
            break;
        case DK_RYAN:
            g.ryanPolicy = option;
            break;
        case DK_POSTED: {
            Person* p = person(d.ref);
            if (!p || p->stage != AGENT || p->postDay < 0) break;
            if (option == 0) { p->postGo = 1; file(*p, "Told to accept the posting to " + p->postCity + "."); }
            else if (option == 1) {
                p->postGo = 1;
                if (p->camera) p->tempo = 3;
                p->stress = clampf(p->stress + 6, 0, 100);
                file(*p, "Told to accept the posting, and to photograph all he can before he goes (tempo High).");
            } else if (pct(25 + p->commitment * 0.55f)) {
                file(*p, "Turned down the posting to " + p->postCity + " at our request.");
                p->warn.push_back("turned the posting down, as you asked. His chief was surprised and asked him why.");
                p->postDay = -1; p->postCity.clear();
                p->suspicion += 6; p->rapport -= 2;
            } else {
                p->postGo = 1;
                file(*p, "Asked to refuse the posting; would not.");
                p->warn.push_back("says he cannot refuse: his wife wants it, and his career depends on it. He leaves on " + fmtDay(p->postDay) + ".");
                p->rapport -= 4;
            }
            break;
        }
        case DK_ORPHANS: {
            int n = option == 0 ? 3 : (option == 1 ? 1 : 0);
            static const int sec[] = {POLITICAL, MILITARY, SECURITY};
            Site* ms = nullptr;
            for (auto& s : g.sites) if (s.type == ST_MEET && !s.retired && (!ms || s.exposure < ms->exposure)) ms = &s;
            if (!ms && n > 0) ms = &inherit(ST_MEET, 4);
            int msId = ms ? ms->id : -1;
            std::string got;
            for (int i = 0; i < n; i++) {
                Person a = makePerson(sec[i], 0);
                a.fabricator = false;
                for (int k = 0; k < N_ATTR; k++) a.app[k] = a.tru[k];
                a.tru[A_ACCESS] = a.app[A_ACCESS] = rnd(i == 0 ? 78.f : 62.f, 92);
                a.stage = AGENT; a.orphan = true;
                a.codename = CODENAMES[g.codenameIdx++ % CODENAMES.size()];
                a.rapport = rnd(18, 30); a.commitment = 85; a.stress = rnd(45, 65); a.craft = rnd(50, 70);
                a.camera = true; a.film = 2; a.tempo = 1;
                a.salary = P(40); a.owed = 0;
                a.meetEvery = 28; a.meetSites = {msId}; a.nextMeet = g.day + 10 + i * 3;
                a.sanction = 2; a.traceState = 2; a.firstDay = g.day; a.lastContact = g.day;
                a.exposeDay = pct(60) ? g.day + 30 + r().n(330) : -1;
                for (auto& q : g.reqs) if (!q.closed && q.kind == RK_COLLECT && q.sector == a.sector) { a.reqId = q.id; break; }
                for (int k = 0; k < N_ATTR; k++) { a.estC[k] = 30; a.estV[k] = clampf(a.app[k] + r().gauss() * 15, 0, 100); }
                a.file.push_back(gx(&a, pad(fmtShort(g.day), 11) + "TAKEN OVER from the East German foreign service. Run by them for some years; never met by us before today. His name is in their records."));
                g.persons.push_back(a);
                schedule(g.persons.back());
                got += (got.empty() ? "" : ", ") + a.codename + " (" + a.job + ", " + a.employer + ")";
            }
            if (n > 0) cable("Centre", "Sources taken over from the East Germans", "Centre notes that you have taken over: " + got + ".\n\nThey are yours. So is the question of what the other side already knows about them.\n\nCENTRE");
            else g.standCentre = clampf(g.standCentre - 2, 0, 100);
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------------------- the career goal, as it stands today
float Sim::tourForecast() const {
    const Theatre& t = T();
    int agents = 0;
    for (auto& p : g.persons) if (!p.codename.empty() && p.stage == AGENT) agents++;
    float score = 30 * std::min(1.5f, g.totValue / t.valuePar) + g.totReqDone * 2 + std::min(g.totRecruited, 8) * 1.f + std::min(agents, 6) * 2
                  - g.totArrested * 5 / (1 + 0.5f * t.role) + std::min(g.totExfil, 3) * 2.f + std::min(g.opsWon, 4) * 3.f - std::min(g.opsLost, 3) * 1.f + (g.standCentre - 50) * 0.25f;
    if (!t.training) score += clampf((g.patron - 30) * 0.1f, -3, 6);
    if (g.ryanPolicy == 0) score += 4;
    return clampf(score, 0, 100);
}

int Sim::promotionNeed() const {
    const Theatre& t = T();
    if (t.training) return 0;
    if (g.rank < (g.world ? 2 : t.slot)) return 30;
    if (g.rank < (g.world ? 3 : std::min(3, t.slot + 1))) return 50;
    if (!g.world && t.slot == 3 && t.role == 3 && g.rank == 3) return 72;
    return 0;
}
