// sim_internal.cpp - the internal career: an officer of the Second Chief Directorate in Moscow, hunting the agents the
// Western services have recruited among Soviet citizens.
//
// The foreigners (diplomats at the American, British and West German embassies) are watched by your teams and by the
// informers placed in their households; some of them are intelligence officers. Their agents, the traitors, are HIDDEN:
// a traitor services a dead drop or meets his handler every few weeks, and each time he does, something may be seen:
// by a team on the handler, in the post, on the radio, in a source's report from the West. Every lead becomes a clue in
// a case; the clues narrow the list of people who could be the man; checks on the people in the list build a case
// file; and an arrest ends it, right or wrong. Around the hunt: the leadership's sanctions, the Fifth Directorate's
// claims on your teams for its dissidents, the letters of denunciation that every department receives, and the year's
// attestation.
#include "sim.h"
#include <algorithm>
#include <cmath>

namespace {
const char* const POST_US[] = {"Second Secretary, political section", "First Secretary, economic section", "Attaché, science and technology",
                               "Third Secretary, consular section", "Assistant agricultural attaché", "Counsellor, press and culture",
                               "Second Secretary, administrative section", "Regional security officer", "Attaché, commercial section"};
const char* const POST_UK[] = {"First Secretary, Chancery", "Second Secretary, commercial", "Assistant military attaché", "Third Secretary, visa section", "Information officer"};
const char* const POST_DE[] = {"Legationsrat, political department", "Attaché, economic department", "Second Secretary, culture", "Consul"};
const char* const NATION[] = {"American", "British", "West German"};
const char* const EMBASSY[] = {"the American Embassy", "the British Embassy", "the West German Embassy"};
const char* const SERVICE[] = {"the CIA", "the SIS", "the BND"};
const char* const JOBS[5][5] = {
    {"design engineer at an aviation research institute", "chief engineer at a radar factory", "senior researcher at a missile design bureau",
     "planner at the Ministry of the Defence Industry", "laboratory head at an electronics institute"},
    {"counsellor at the Foreign Ministry", "translator in the Foreign Ministry's treaty department", "desk officer for the United States",
     "archivist at the Foreign Ministry", "official of the protocol department"},
    {"colonel on the General Staff", "lieutenant-colonel of military intelligence (the GRU)", "officer of the Strategic Rocket Forces",
     "major in the Ministry of Defence's communications directorate", "lecturer at the Military Diplomatic Academy"},
    {"physicist at an institute of the Academy of Sciences", "economist at the Institute of the USA and Canada", "mathematician at a computing centre",
     "chemist at a closed institute", "secretary of an academic council"},
    {"officer of the First Chief Directorate", "cipher clerk of the Committee", "officer of the Committee's operational-technical directorate",
     "archivist of the Committee", "officer of the Committee's personnel department"}};

const char* const PICK1[] = {"Letters from his mother in Tambov, and a bill.", "Nothing but family letters and a journal subscription.", "A letter to a cousin in Haifa about an exit visa. Not your business."};
const char* const PICK2[] = {"A long walk with three changes of direction and no errand at the end of it.", "Doubled back through a courtyard on the Arbat. No purchase, no call.", "Drove to the Lenin Hills, stopped, drove back. Twenty minutes."};
const char* const PICK3[] = {"Met a Soviet woman at a café and left separately.", "Bought icons from a man in a doorway.", "Lost the team in a crowd at GUM. Possibly by chance."};
const char* const PICK4[] = {"he goes out alone in the evening and comes back late, wet through.", "he burns paper in the kitchen sink.", "there is a second car key he keeps on his own ring.", "he asked her twice which evenings she works."};
std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
int nationOf(int i) { return i < 7 ? 0 : i < 10 ? 1 : 2; }
}

// ============================================================================ lookups
IForeigner* Sim::iFx(int id) { for (auto& f : g.in.fx) if (f.id == id) return &f; return nullptr; }
ISuspect* Sim::iSus(int id) { for (auto& s : g.in.sus) if (s.id == id) return &s; return nullptr; }
ICase* Sim::iCase(int id) { for (auto& c : g.in.cases) if (c.id == id) return &c; return nullptr; }
ITraitor* Sim::iTr(int id) { for (auto& t : g.in.tr) if (t.id == id) return &t; return nullptr; }
IInformer* Sim::iInf(int id) { for (auto& x : g.in.inf) if (x.id == id) return &x; return nullptr; }
int Sim::iInformerPay(int fid, int k) { return 20 + (fid * 7 + k * 3) % 25; }
int Sim::iTeams() const { return std::min(6, 2 + g.rank); }
int Sim::iStaff() const { return std::min(7, 2 + g.rank); }
int Sim::iStaffBusy() const {
    int n = 0;
    for (auto& s : g.in.sus) if (s.busy >= 0 && s.busy != QK_WATCH) n++;
    return n;
}
std::string Sim::iPost() const {
    static const char* const P[] = {"operational officer", "senior operational officer", "deputy head of section", "head of section", "head of department"};
    return std::string(P[std::max(0, std::min(4, g.rank))]) + ", First Department (the American department)";
}
int Sim::iNextOut(const IForeigner& f) const {
    if (f.pattern <= 0 || f.lastOut < 0) return -1;
    int d = f.lastOut + f.pattern;
    while (d < g.day) d += f.pattern;
    return d;
}

std::string Sim::iName(int nation) {
    const Theatre& t = THEATRES[nation == 0 ? TH_WASHINGTON : nation == 1 ? TH_LONDON : TH_BONN];
    return std::string(t.male[(size_t)r().n((int)t.male.size())]) + " " + t.last[(size_t)r().n((int)t.last.size())];
}
std::string Sim::iRuName() { return std::string(RU_FIRST[(size_t)r().n((int)RU_FIRST.size())]) + " " + RU_LAST[(size_t)r().n((int)RU_LAST.size())]; }

IForeigner& Sim::iNewForeigner(int nation, bool spy, int arriveDay) {
    IForeigner f;
    f.id = g.in.nextId++;
    f.nation = nation;
    f.name = iName(nation);
    if (nation == 0) f.post = POST_US[r().n(9)]; else if (nation == 1) f.post = POST_UK[r().n(5)]; else f.post = POST_DE[r().n(4)];
    f.service = spy ? 1 : 0;
    f.skill = spy ? rnd(40, 85) : rnd(10, 60);
    f.susp = rnd(4, 14);
    f.arrived = arriveDay;
    f.leaves = arriveDay + 700 + r().n(600);
    if (spy && pct(30)) { f.susp = rnd(40, 55); f.log.push_back(pad(fmtShort(g.day), 11) + "The First Chief Directorate's files name him as an officer of " + SERVICE[nation] + " (a source abroad)."); }
    else if (!spy && pct(6)) { f.susp = rnd(35, 50); f.log.push_back(pad(fmtShort(g.day), 11) + "The First Chief Directorate's files suggest he may be an intelligence officer. The source is not the best."); }
    g.in.fx.push_back(f);
    return g.in.fx.back();
}

void Sim::iNewTraitor(int sinceDay) {
    std::vector<int> spies;
    for (auto& f : g.in.fx) if (!f.gone && f.service) spies.push_back(f.id);
    if (spies.empty()) return;
    ITraitor t;
    t.id = g.in.nextId++;
    t.name = iRuName();
    t.attr[QA_SECTOR] = r().n(100) < 30 ? 0 : r().n(100) < 45 ? 2 : r().n(5);
    t.attr[QA_AGE] = r().n(4);
    t.attr[QA_DISTRICT] = r().n(8);
    t.attr[QA_CAR] = pct(55) ? 1 : 0;
    t.attr[QA_ABROAD] = pct(60) ? 1 : 0;
    t.job = JOBS[t.attr[QA_SECTOR]][r().n(5)];
    t.method = r().n(QM_N);
    // the Americans run most of them; the handler is one of the intelligence officers in Moscow now
    int h = spies[(size_t)r().n((int)spies.size())];
    for (int k = 0; k < 3; k++) { IForeigner* f = iFx(h); if (f && f->nation == 0) break; h = spies[(size_t)r().n((int)spies.size())]; }
    t.handler = h;
    t.every = 18 + r().n(30);
    t.next = std::max(g.day + 1, sinceDay + r().n(t.every));
    t.since = sinceDay;
    t.care = rnd(30, 85);
    t.drop = r().n(8);
    g.in.tr.push_back(t);
}

// ============================================================================ the start
void Sim::internalStart(int year) {
    IState& s = g.in;
    s = IState();
    g.internal = true;
    g.theatre = TH_MOSCOW;
    year = std::max(1968, std::min(1984, year));
    g.day = dayOf(year, 9, 2);
    g.phase = PH_PLAY;
    g.rank = year >= 1980 ? 2 : year >= 1975 ? 1 : 0;
    s.rankSince = g.day;
    g.funds = 180 + 60 * g.rank;
    g.standCentre = 50;
    g.fatigue = 10;
    g.wifeHere = true;
    for (int i = 0; i < 12; i++) {
        int n = nationOf(i);
        bool spy = i == 0 || i == 1 || i == 2 || i == 7 || i == 10;
        IForeigner& f = iNewForeigner(n, spy, g.day - r().n(600));
        f.leaves = g.day + 120 + r().n(800);
    }
    s.teams.assign((size_t)iTeams(), ITeam());
    iNewTraitor(g.day - 500);
    s.nextTraitor = g.day + 150 + r().n(200);
    s.nextLead = g.day + 200 + r().n(120);
    s.nextOffer = g.day + 8;
    s.nextDirective = g.day + 60 + r().n(60);
    s.nextLetter = g.day + 20 + r().n(30);
    // a case to begin with: the source abroad has heard something about the traitor already at work
    if (!s.tr.empty()) iClue(s.tr[0], QA_SECTOR, 0, "A source of the First Chief Directorate in Washington");
    g.cables.clear();
    cable("Head of the Second Chief Directorate", "Your appointment",
          "You are appointed " + iPost() + ", from " + fmtDay(g.day) + ".\n\n"
          "The First Department works against the main adversary in Moscow: the American Embassy on Tchaikovsky Street and the people who serve in it, "
          "and, with the Second, against the British and the West Germans. Some of the diplomats are intelligence officers. Some Soviet citizens work for them. "
          "Your task is to find those citizens before they do more harm, and, where it can be done, to take the foreigner who runs them in the act.\n\n"
          "You have " + std::to_string(iTeams()) + " surveillance teams of the Seventh Directorate at your disposal, " + std::to_string(iStaff()) +
          " officers for inquiries, and a small budget for informers. Case " + (s.cases.empty() ? std::string("files") : s.cases[0].code) +
          " is open already: a source abroad says the Americans have somebody in " + (s.cases.empty() || s.cases[0].clues.empty() ? std::string("Moscow") : std::string(QA_VALUE[QA_SECTOR][s.cases[0].clues[0].val])) + ". "
          "Put your teams on the diplomats most likely to be his handler, and wait for more leads before you draw up a list of names.\n\n"
          "HEAD OF THE SECOND CHIEF DIRECTORATE");
    iBrief();
}

// ============================================================================ leads and cases
ICase& Sim::iCaseFor(ITraitor* t) {
    if (t && t->caseId >= 0) { ICase* c = iCase(t->caseId); if (c) return *c; }
    ICase c;
    c.id = g.in.nextId++;
    c.traitor = t ? t->id : -1;
    c.code = std::string("Case ") + CODENAMES[(size_t)((g.in.codeN++ * 7 + 3) % (int)CODENAMES.size())];
    c.opened = g.day;
    g.in.cases.push_back(c);
    if (t) t->caseId = c.id;
    attention = true;
    return g.in.cases.back();
}

void Sim::iClue(ITraitor& t, int attr, int grade, const std::string& source) {
    ICase& c = iCaseFor(&t);
    IClue k;
    k.attr = attr; k.grade = grade; k.day = g.day; k.source = source;
    float wrong = grade == 0 ? 3 : grade == 1 ? 12 : 30;
    k.val = t.attr[(size_t)attr];
    if (pct(wrong)) { k.wrong = true; k.val = (k.val + 1 + r().n(QA_COUNT[attr] - 1)) % QA_COUNT[attr]; }
    for (auto& o : c.clues) if (o.attr == k.attr && o.val == k.val && o.grade <= k.grade) return;      // nothing new
    c.clues.push_back(k);
    c.fits = -1;
    if (rep) say(c.code + ": a new lead. " + iClueText(k) + " (" + source + ")");
}

std::string Sim::iClueText(const IClue& k) const {
    static const char* const G[] = {"reliable", "probably right", "doubtful"};
    std::string v = QA_VALUE[k.attr][k.val];
    std::string t = k.attr == QA_AGE ? "The man is " + v
                  : k.attr == QA_SECTOR ? "He works in " + v
                  : k.attr == QA_DISTRICT ? "He lives in or near " + v
                  : k.attr == QA_CAR ? (k.val ? std::string("He drives his own car") : std::string("He has no car"))
                  : (k.val ? std::string("He has travelled abroad") : std::string("He has never been abroad"));
    return t + " [" + G[std::max(0, std::min(2, k.grade))] + "]";
}

bool Sim::iFits(const ICase& c, const std::array<int, QA_N>& a) const {
    for (int q = 0; q < QA_N; q++) {
        bool any = false, ok = false;
        for (auto& k : c.clues) if (!k.ignored && k.attr == q) { any = true; if (k.val == a[(size_t)q]) ok = true; }
        if (any && !ok) return false;
    }
    return true;
}
int Sim::iFitCount(const ICase& c) const {
    float n = 450;
    for (int q = 0; q < QA_N; q++) {
        bool seen[8] = {};
        int k = 0;
        for (auto& cl : c.clues) if (!cl.ignored && cl.attr == q && !seen[cl.val]) { seen[cl.val] = true; k++; }
        if (k) n *= (float)k / QA_COUNT[q];
    }
    return std::max(1, (int)std::lround(n));
}

std::string Sim::iDrawList(int caseId) {
    ICase* c = iCase(caseId);
    if (!c || c->state != 0) return "That case is closed.";
    int fits = iFitCount(*c);
    c->fits = fits;
    if (fits > 12) return fstr("The records department finds about %d people who fit what you know. Too many to work on: you need more leads.", fits);
    int cleared = 0;
    for (auto& s : g.in.sus) if (s.caseId == c->id && s.state == 0 && !iFits(*c, s.attr) && s.busy < 0) {
        s.state = 1; cleared++;
        s.file.push_back(pad(fmtShort(g.day), 11) + "No longer fits what the case knows. Set aside.");
    }
    int open = 0;
    bool hasT = false;
    for (auto& s : g.in.sus) if (s.caseId == c->id && s.state == 0) { open++; if (s.traitor >= 0) hasT = true; }
    int want = std::min(8, std::max(2, fits));
    int added = 0;
    ITraitor* t = c->traitor >= 0 ? iTr(c->traitor) : nullptr;
    if (t && !hasT && (t->state == 0 || t->state == 1) && iFits(*c, t->attr)) {
        bool listed = false;
        for (auto& s : g.in.sus) if (s.traitor == t->id) listed = true;
        if (!listed) {
            ISuspect s;
            s.id = g.in.nextId++; s.caseId = c->id; s.traitor = t->id; s.name = t->name; s.job = t->job; s.attr = t->attr;
            g.in.sus.push_back(s); open++; added++;
        }
    }
    for (int guard = 0; open < want && guard < 200; guard++) {
        ISuspect s;
        s.id = g.in.nextId++; s.caseId = c->id; s.name = iRuName();
        for (int q = 0; q < QA_N; q++) {
            std::vector<int> ok;
            for (auto& k : c->clues) if (!k.ignored && k.attr == q) ok.push_back(k.val);
            s.attr[(size_t)q] = ok.empty() ? r().n(QA_COUNT[q]) : ok[(size_t)r().n((int)ok.size())];
        }
        s.job = JOBS[s.attr[QA_SECTOR]][r().n(5)];
        // the list is put in a different order each time, so that the traitor is not always first
        size_t at = (size_t)r().n((int)g.in.sus.size() + 1);
        g.in.sus.insert(g.in.sus.begin() + (long)at, s);
        open++; added++;
    }
    c->notes.push_back(pad(fmtShort(g.day), 11) + fstr("The records department drew up a list: %d people fit.%s", fits, cleared ? fstr(" %d set aside who no longer fit.", cleared).c_str() : ""));
    return fstr("%d people fit what %s knows. %d new names on the list%s.", fits, c->code.c_str(), added, cleared ? fstr(", %d set aside", cleared).c_str() : "");
}

std::string Sim::iIgnoreClue(int caseId, int clue, bool ignore) {
    ICase* c = iCase(caseId);
    if (!c || clue < 0 || clue >= (int)c->clues.size()) return "";
    c->clues[(size_t)clue].ignored = ignore;
    c->fits = -1;
    return ignore ? "You will draw up the next list without that lead." : "That lead counts again.";
}

std::string Sim::iShelve(int caseId) {
    ICase* c = iCase(caseId);
    if (!c || c->state != 0) return "";
    c->state = 2;
    for (auto& s : g.in.sus) if (s.caseId == c->id && s.state == 0) { s.state = 1; s.busy = -1; }
    for (auto& t : g.in.teams) if (t.kind == 3 && t.target == c->id) t = ITeam();
    c->notes.push_back(pad(fmtShort(g.day), 11) + "Shelved.");
    return c->code + " is shelved. If there is a man behind it, he is still at work.";
}

// ============================================================================ your orders
std::string Sim::iAssign(int team, int kind, int target, bool close) {
    if (team < 0 || team >= (int)g.in.teams.size()) return "";
    ITeam& t = g.in.teams[(size_t)team];
    if (t.kind == 4) return "That team is lent out until " + fmtShort(t.until) + ".";
    if (t.kind == 2) return "That team is on a suspect until " + fmtShort(t.until) + ".";
    if (kind == 1) {
        IForeigner* f = iFx(target);
        if (!f || f->gone) return "";
        t.kind = 1; t.target = target; t.close = close;
        return "Team " + std::to_string(team + 1) + " is on " + f->name + (close ? ", close" : ", at a distance") + ".";
    }
    if (kind == 3) {
        ICase* c = iCase(target);
        if (!c || c->drop < 0) return "There is no drop site known in that case.";
        t.kind = 3; t.target = target; t.close = false;
        return "Team " + std::to_string(team + 1) + " lies up on the drop in " + QA_VALUE[QA_DISTRICT][c->drop] + ", day and night.";
    }
    t = ITeam();
    return "Team " + std::to_string(team + 1) + " stands by.";
}

bool Sim::iSanction(const ISuspect& s, int check) const {
    if (check == QK_PHONE) return g.standCentre >= 35 || s.evid >= 15;
    if (check == QK_SEARCH) return g.standCentre >= 45 || s.evid >= 30;
    return true;
}

std::string Sim::iCheck(int suspectId, int check) {
    ISuspect* s = iSus(suspectId);
    if (!s || s->state != 0 || check < 0 || check >= QK_N) return "";
    if (s->busy >= 0) return "Something is already in hand on him.";
    if (s->checks & (1 << check)) return "That has been done.";
    if (check != QK_WATCH && iStaffBusy() >= iStaff()) return "Every officer of your section is busy. Wait for an inquiry to finish.";
    if (!iSanction(*s, check)) return check == QK_PHONE ? "The leadership will not sanction a telephone tap on what the file holds now. More evidence, or more standing with them." : "The leadership will not sanction a search of his flat on what the file holds now.";
    if (check == QK_WORK) { if (g.funds < 30) return "The department's funds will not run to it."; money(-30, "an informer in the office of " + s->name); }
    if (check == QK_WATCH) {
        int free = -1;
        for (int i = 0; i < (int)g.in.teams.size(); i++) if (g.in.teams[(size_t)i].kind == 0) { free = i; break; }
        if (free < 0) for (int i = 0; i < (int)g.in.teams.size(); i++) if (g.in.teams[(size_t)i].kind == 1) { free = i; break; }
        if (free < 0) return "Every team is committed. Take one off a foreigner first.";
        ITeam& t = g.in.teams[(size_t)free];
        t.kind = 2; t.target = s->id; t.until = g.day + QK_DAYS[check]; t.close = false;
    }
    s->busy = check;
    s->busyUntil = g.day + QK_DAYS[check];
    s->file.push_back(pad(fmtShort(g.day), 11) + QK_LABEL[check] + ": begun.");
    return std::string(QK_LABEL[check]) + ": in hand until " + fmtShort(s->busyUntil) + ".";
}

void Sim::iCheckDone(ISuspect& s) {
    int k = s.busy;
    s.busy = -1;
    s.checks |= 1 << k;
    ITraitor* t = s.traitor >= 0 ? iTr(s.traitor) : nullptr;
    bool guilty = t && (t->state == 0 || t->state == 1);
    std::string what;
    float add = 0;
    switch (k) {
        case QK_MAIL:
            if (guilty && t->method == QM_POST) { add = 45; what = "Between the lines of a letter to an address in Hamburg, under heat: secret writing. A list of names and a date."; }
            else if (guilty && pct(12)) { add = 10; what = "A letter to a cousin abroad, too carefully ordinary."; }
            else if (!guilty && pct(8)) { add = 15; what = "Two letters to an address in Munich that the post department cannot account for. Probably a relative. Probably."; }
            else what = pick(PICK1);
            break;
        case QK_PHONE:
            if (guilty && pct(55)) { add = 15; what = "He says almost nothing on the telephone at home, and twice went out to use a public box when the home line was free."; }
            else if (!guilty && pct(18)) { add = 8; what = "Long calls to a woman who is not his wife, and talk of foreign jeans. It sounds worse than it is."; }
            else what = "Nothing of interest: work, his wife, football.";
            break;
        case QK_WATCH:
            what = guilty ? "Two weeks of following him. He went to work, he went home, he walked a long way round once, for no reason the team could see." : "Two weeks of following him. Work, home, the shops, his dacha. Nothing out of the ordinary.";
            if (guilty) add = 5;
            else if (pct(10)) { add = 20; what = "He met a foreigner in a café on the Arbat and something changed hands. Jeans, the team thinks. They are not sure."; }
            break;
        case QK_SEARCH:
            if (guilty && pct(70)) {
                add = 50;
                what = std::string("In a hollow in the bathroom panel: ") + (t->method == QM_RADIO ? "a short-range transmitter, one-time pads and a schedule." : t->method == QM_POST ? "carbon for secret writing, an accommodation address in the West and a one-time pad." : "a miniature camera, two cassettes and a signal plan with the sites marked.");
            } else if (!guilty && pct(10)) { add = 20; what = "Dollars in a biscuit tin, and a shelf of books published in Paris. Not a spy's kit, but not nothing."; }
            else what = "Nothing. A tidy flat, a lot of books.";
            if (guilty && pct(t->care / 5)) iAlarm(*t, "He noticed something in his flat had been moved.");
            else if (!guilty && pct(6)) { g.standCentre = clampf(g.standCentre - 3, 0, 100); what += " A neighbour saw your men and wrote to the district Party committee. The leadership is not pleased."; }
            break;
        case QK_WORK:
            if (guilty && pct(50)) { add = 15; what = "His colleague says he asks about matters outside his own work, and copies more than he needs."; }
            else if (!guilty && pct(20)) { add = 6; what = "His colleague dislikes him and says so at length: he is arrogant, he listens to the BBC, he has a new coat."; }
            else what = "His colleague has nothing to say against him.";
            break;
    }
    s.evid = clampf(s.evid + add, 0, 100);
    s.file.push_back(pad(fmtShort(g.day), 11) + QK_LABEL[k] + ": " + what + (add > 0 ? fstr(" (+%d)", (int)add) : ""));
    say(s.name + ", " + QK_LABEL[k] + ": " + what);
    if (add >= 40) attention = true;
}

void Sim::iAlarm(ITraitor& t, const std::string& why) {
    if (t.alarmed) return;
    t.alarmed = 1;
    t.quietUntil = g.day + 60 + r().n(90);
    for (auto& s : g.in.sus) if (s.traitor == t.id) s.file.push_back(pad(fmtShort(g.day), 11) + "He seems uneasy.");
    (void)why;
    if (t.attr[QA_ABROAD] && pct(30)) {
        t.state = 3;
        g.in.fled++;
        g.standCentre = clampf(g.standCentre - 8, 0, 100);
        cable("Head of the Second Chief Directorate", "A man has gone",
              t.name + ", " + t.job + ", did not return from an official delegation abroad. He asked for asylum within the hour. " +
              (t.caseId >= 0 ? std::string("He was in the list for ") + (iCase(t.caseId) ? iCase(t.caseId)->code : std::string("one of your cases")) + ". " : std::string()) +
              "Something warned him. The leadership will want to know what.\n\nHEAD OF THE SECOND CHIEF DIRECTORATE");
        for (auto& s : g.in.sus) if (s.traitor == t.id && s.state == 0) { s.state = 1; s.busy = -1; s.file.push_back(pad(fmtShort(g.day), 11) + "Fled to the West."); }
    }
}

// ============================================================================ an arrest
std::string Sim::iArrest(int suspectId) {
    ISuspect* s = iSus(suspectId);
    if (!s || s->state != 0) return "";
    ITraitor* t = s->traitor >= 0 ? iTr(s->traitor) : nullptr;
    ICase* c = iCase(s->caseId);
    bool guilty = t && (t->state == 0 || t->state == 1);
    if (!guilty) {
        s->state = 3; s->busy = -1;
        g.in.innocents++; g.in.yearInnocents++;
        g.standCentre = clampf(g.standCentre - (s->evid >= 60 ? 10 : 16), 0, 100);
        s->file.push_back(pad(fmtShort(g.day), 11) + "Arrested. Released after three weeks in Lefortovo: there was nothing.");
        cable("The Procurator's office", "Release of " + s->name,
              s->name + ", " + s->job + ", arrested on your case, has been released. Three weeks of questioning produced nothing, and nothing was found. "
              "He has been told it was a misunderstanding. His institute has been told less, and will draw its own conclusions.\n\n"
              "The leadership notes that the man you were looking for, if there is one, is still at work.\n\nPROCURATOR'S OFFICE");
        return s->name + " was not the man. He has been released.";
    }
    IForeigner* h = iFx(t->handler);
    bool canPlay = h && !h->gone && t->state == 0 && s->evid >= 60;
    if (canPlay) {
        addDecision(DK_INTERNAL, 400000 + s->id, "The arrest of " + s->name,
                    s->name + " has confessed in the first night, as most of them do. His handler is " + h->name + ", " + h->post + " at " + EMBASSY[h->nation] +
                    ", and the next drop is due in a few weeks.\n\nYou can close the case now. Or you can keep his arrest secret, have him carry on as if nothing had happened, "
                    "and wait for his handler at the next drop: an intelligence officer taken in the act, with the world's press watching. "
                    "If he finds a way to warn them, there will be nobody at the drop.",
                    {"Close the case: he goes to trial", "Play him back, and wait for his handler at the next drop"});
        s->state = 2; s->busy = -1;
        t->state = 2;
        return s->name + " is under arrest.";
    }
    iCaught(*t, s->evid < 40 && pct(30) ? 1 : 0, false);
    (void)c;
    return s->name + " is under arrest.";
}

/** A traitor taken. how: 0 confessed, 1 denied it all (but the evidence holds), 2 taken at the drop. */
void Sim::iCaught(ITraitor& t, int how, bool handlerTaken) {
    t.state = 2;
    g.in.caught++; g.in.yearCaught++;
    g.standCentre = clampf(g.standCentre + (handlerTaken ? 14 : 10), 0, 100);
    ICase* c = t.caseId >= 0 ? iCase(t.caseId) : nullptr;
    if (c) { c->state = 1; c->notes.push_back(pad(fmtShort(g.day), 11) + "Solved: " + t.name + " arrested."); }
    for (auto& s : g.in.sus) if (s.traitor == t.id) { s.state = 2; s.busy = -1; s.evid = std::max(s.evid, 60.f); }
    for (auto& s : g.in.sus) if (c && s.caseId == c->id && s.traitor != t.id && s.state == 0) { s.state = 1; s.busy = -1; }
    for (auto& tm : g.in.teams) if ((tm.kind == 3 && c && tm.target == c->id) || (tm.kind == 2 && iSus(tm.target) && iSus(tm.target)->state != 0)) tm = ITeam();
    IForeigner* h = iFx(t.handler);
    int years = std::max(1, (g.day - t.since) / 365);
    std::string dmg = t.damage < 20 ? "The damage is limited: he had not been at it long, or had little to give."
                    : t.damage < 60 ? "The damage is serious: the assessment will take months."
                    : "The damage is very great. Designs, names, plans: the assessment runs to three volumes.";
    std::string head = how == 2 ? "Taken in the act" : "Arrest";
    cable("Head of the Second Chief Directorate", head + ": " + t.name,
          t.name + ", " + t.job + ", has been arrested" + (how == 2 ? " at the drop, with the material in his hands" : "") + ". " +
          (how == 1 ? "He denies everything; the evidence will carry the court without him. " : "He has confessed. ") +
          "He had worked for " + SERVICE[h ? h->nation : 0] + " for " + (years == 1 ? std::string("about a year") : std::to_string(years) + " years") +
          ", by " + QM_LABEL[t.method] + ". " + dmg + "\n\n" +
          (handlerTaken && h ? h->name + ", " + h->post + ", was detained with him and has been declared persona non grata. The Embassy has been given forty-eight hours.\n\n" : std::string()) +
          "The leadership thanks you and your section.\n\nHEAD OF THE SECOND CHIEF DIRECTORATE");
    moment(MO_ARREST, t.name + " arrested" + (handlerTaken ? ", his handler taken in the act" : ""));
    if (handlerTaken && h) iExpel(*h, true);
    else if (h && !h->gone && pct(40)) iExpel(*h, false);
    attention = true;
}

void Sim::iExpel(IForeigner& f, bool redHanded) {
    if (f.gone) return;
    f.gone = 2;
    g.in.expelled++;
    if (redHanded) { g.in.handlers++; g.in.yearHandlers++; }
    f.log.push_back(pad(fmtShort(g.day), 11) + (redHanded ? "Taken in the act. Declared persona non grata." : "Declared persona non grata."));
    for (auto& t : g.in.tr) if (t.handler == f.id && t.state == 0) { t.state = 1; t.handler = -1; }
    for (auto& x : g.in.inf) if (x.target == f.id && !x.gone) x.gone = 1;
    for (auto& tm : g.in.teams) if (tm.kind == 1 && tm.target == f.id) tm = ITeam();
    // the service replaces him, in time
    if (f.service) {
        int n = f.nation;
        IForeigner& nf = iNewForeigner(n, true, g.day + 90 + r().n(90));
        nf.leaves = nf.arrived + 900 + r().n(400);
    }
}

// ============================================================================ the day
void Sim::internalDay() {
    IState& s = g.in;
    rep = &g.reports[g.day];
    rep->clear();
    attempted.clear();
    say("DAY REPORT: " + upper(fmtDay(g.day)) + ", SECOND CHIEF DIRECTORATE");
    say("");
    if ((int)s.teams.size() < iTeams()) s.teams.resize((size_t)iTeams());
    for (auto& t : s.teams) if ((t.kind == 4 || t.kind == 2) && g.day >= t.until) { if (t.kind == 4) say("A team came back from the Fifth Directorate."); t = ITeam(); }
    iDeputy();
    // ---- who is out today: the traitors' acts, and what is seen of them
    std::vector<int> actsBy;                 // foreigners out on an act today
    for (auto& t : s.tr) {
        if (t.state != 0 && t.state != 5) continue;
        IForeigner* h = iFx(t.handler);
        if (!h || h->gone || h->arrived > g.day) { if (t.state == 0) { t.state = 1; t.handler = -1; } else if (t.state == 5) t.state = 2; continue; }
        if (t.next > g.day) continue;
        if (g.day < t.quietUntil || g.day < h->quietUntil) { t.next = std::max(t.quietUntil, h->quietUntil) + r().n(t.every); continue; }
        t.next = g.day + t.every - t.every / 5 + r().n(std::max(1, t.every * 2 / 5));
        h->lastOut = g.day;
        actsBy.push_back(h->id);
        if (t.state == 5) { iPlaybackDay(t, *h); continue; }
        t.damage += 1.f + (t.attr[QA_SECTOR] == 0 || t.attr[QA_SECTOR] == 4 ? 1.f : 0.5f);
        // the post and the radio
        if (t.method == QM_POST && pct(28)) iClue(t, QA_DISTRICT, 1, "Department PK, the post: secret writing in a letter to the West, by its postmark");
        if (t.method == QM_RADIO && pct(20)) iClue(t, QA_DISTRICT, 2, "Radio counter-intelligence: direction-finding on a short transmission");
        bool seen = false;
        // a team on the handler
        for (auto& tm : s.teams) if (tm.kind == 1 && tm.target == h->id) {
            float keep = (tm.close ? 0.85f : 0.55f) - h->skill / 250.f;
            if (pct(keep * 100)) { iWitness(t, *h, tm.close); seen = true; }
            else { h->susp = clampf(h->susp + 10, 0, 100); h->log.push_back(pad(fmtShort(g.day), 11) + "Took an hour and a half over a walk of twenty minutes, then lost the team in the metro at Kievskaya."); say(h->name + " lost the team for two hours in the evening."); }
            break;
        }
        // a team on the traitor himself
        for (auto& tm : s.teams) if (tm.kind == 2) {
            ISuspect* su = iSus(tm.target);
            if (!su || su->traitor != t.id) continue;
            if (pct(70 - t.care / 3)) {
                su->evid = clampf(su->evid + 45, 0, 100);
                su->file.push_back(pad(fmtShort(g.day), 11) + std::string("The team saw him ") + (t.method == QM_BRUSH ? "pass something to a foreigner in a crowd at the metro." : "take something from behind a loose brick in a wall and walk on.") + " (+45)");
                ICase* c = iCase(su->caseId);
                if (c) { c->drop = t.drop; if (t.method == QM_BRUSH) c->handler = h->id; }
                say(su->name + " was seen at a drop. " + (c ? c->code : std::string()) + " now knows where.");
                attention = true; seen = true;
            }
            if (pct(t.care / 12)) iAlarm(t, "He saw the team.");
            break;
        }
        // a team lying up on the drop site
        if (!seen && t.state == 0) for (auto& tm : s.teams) if (tm.kind == 3) {
            ICase* c = iCase(tm.target);
            if (!c || c->traitor != t.id || c->drop != t.drop) continue;
            if (pct(62 - t.care / 5)) {
                bool both = t.method == QM_BRUSH || pct(45);
                say("At the drop in " + std::string(QA_VALUE[QA_DISTRICT][t.drop]) + ": " + t.name + " was taken with the material in his hands" + (both ? ", and " + h->name + " with him." : "."));
                for (auto& su : s.sus) if (su.traitor == t.id) su.evid = 100;
                iCaught(t, 2, both);
            } else if (pct(20)) iAlarm(t, "He saw something at the drop and walked past it.");
            else say("At the drop in " + std::string(QA_VALUE[QA_DISTRICT][t.drop]) + ": nobody came today, or nobody your team could be sure of.");
            break;
        }
    }
    // ---- the teams on foreigners, on the days nothing happens
    for (auto& tm : s.teams) {
        if (tm.kind != 1) continue;
        IForeigner* f = iFx(tm.target);
        if (!f || f->gone) { tm = ITeam(); continue; }
        if (f->arrived > g.day) continue;
        bool out = std::find(actsBy.begin(), actsBy.end(), f->id) != actsBy.end();
        float notice = f->skill / 100.f * (tm.close ? 6.f : 1.5f) * (out ? 2.f : 1.f) * (f->service ? 1.f : 0.6f);
        if (pct(notice)) {
            f->wary = clampf(f->wary + 20, 0, 100);
            f->log.push_back(pad(fmtShort(g.day), 11) + "Looked back twice in Gorky Street and took the first taxi. He may have seen the team.");
            if (f->service) {
                f->quietUntil = g.day + 30 + r().n(70);
                f->susp = clampf(f->susp + 3, 0, 100);
            } else if (pct(35)) {
                g.standCentre = clampf(g.standCentre - 2, 0, 100);
                cable("Foreign Ministry, USA department", "A protest", std::string(EMBASSY[f->nation]) + " has protested that " + f->name + " is followed \"in a provocative manner\". The Ministry would be grateful for a little more discretion.\n\nFOREIGN MINISTRY");
            }
        } else if (!out && f->service && g.day >= f->quietUntil && pct(4)) {
            f->susp = clampf(f->susp + 5, 0, 100);
            f->log.push_back(pad(fmtShort(g.day), 11) + pick(PICK2));
        } else if (!out && !f->service && pct(1.5f)) {
            f->susp = clampf(f->susp + 4, 0, 100);
            f->log.push_back(pad(fmtShort(g.day), 11) + pick(PICK3));
        }
    }
    // ---- the inquiries
    for (auto& su : s.sus) if (su.state == 0 && su.busy >= 0 && g.day >= su.busyUntil) iCheckDone(su);
    // ---- the informers, once a week
    for (auto& x : s.inf) {
        if (x.gone || g.day < x.next) continue;
        x.next = g.day + 7;
        IForeigner* f = iFx(x.target);
        if (!f || f->gone) { x.gone = 1; continue; }
        if (f->service && pct(30 * x.rel / 50)) {
            f->susp = clampf(f->susp + 7, 0, 100);
            f->log.push_back(pad(fmtShort(g.day), 11) + x.cover + ": " + pick(PICK4));
            ITraitor* t = nullptr;
            for (auto& tt : s.tr) if (tt.handler == f->id && tt.state == 0) t = &tt;
            if (t && pct(30 * x.rel / 50) && f->pattern == 0) {
                f->pattern = t->every;
                f->lastOut = std::max(f->lastOut, t->next - t->every);
                f->log.push_back(pad(fmtShort(g.day), 11) + x.cover + fstr(": his evenings out come about every %d days.", t->every));
                say(x.name + " has noticed the rhythm of " + f->name + "'s evenings out.");
            }
            if (f->wary > 40 && pct(4)) { x.gone = 1; f->log.push_back(pad(fmtShort(g.day), 11) + x.cover + " was dismissed by the Embassy."); say(x.name + " has been dismissed by the Embassy. Somebody there suspected."); }
        } else if (!f->service && x.rel < 40 && pct(25)) {
            f->susp = clampf(f->susp + 6, 0, 100);
            f->log.push_back(pad(fmtShort(g.day), 11) + x.cover + ": he receives visitors late, and talks about the Soviet Union in a way she does not like.");
        }
    }
    iWorldDay();
    // ---- your own day
    int busy = iStaffBusy();
    Date dt = dateOf(g.day);
    g.fatigue = clampf(g.fatigue + 0.5f + 0.45f * busy + (dt.dow >= 5 ? -7.f : 0.f), 0, 100);
    if (g.fatigue >= 92) {
        alert("You are ill with exhaustion. The doctor has sent you home for three days, and the section has been told to manage without you.");
        g.fatigue -= 35;
        for (auto& su : s.sus) if (su.busy >= 0) su.busyUntil += 2;
    }
    g.plan.erase(g.day);
    g.day++;
    Date d = dateOf(g.day);
    if (d.d == 1) iMonth();
    if (d.m == 12 && d.d == 28) iAttestation();
    if (g.phase == PH_PLAY && g.day >= dayOf(1991, 8, 22)) iEnd();
    while (!g.reports.empty() && g.reports.begin()->first < g.day - 500) g.reports.erase(g.reports.begin());
    if (g.phase == PH_PLAY) iBrief();
    rep = nullptr;
    subj = nullptr;
}

void Sim::iWitness(ITraitor& t, IForeigner& h, bool close) {
    ICase& c = iCaseFor(&t);
    h.susp = clampf(h.susp + 30, 0, 100);
    c.handler = h.id;
    bool drop = t.method != QM_BRUSH;
    if (drop) {
        c.drop = t.drop;
        h.log.push_back(pad(fmtShort(g.day), 11) + "Stopped by a wall in " + QA_VALUE[QA_DISTRICT][t.drop] + " and bent to tie a shoelace that was tied. A drop.");
        say(h.name + " was seen servicing a drop in " + QA_VALUE[QA_DISTRICT][t.drop] + ". " + c.code + " knows the place now.");
        if (pct(close ? 40 : 20)) iClue(t, QA_AGE, 1, "The watch team, at the drop an hour later");
    } else {
        h.log.push_back(pad(fmtShort(g.day), 11) + "A brush contact in the crowd at the Kurskaya metro: a Soviet citizen, who went off alone.");
        say(h.name + " was seen passing something to a Soviet citizen in the metro.");
        iClue(t, QA_AGE, 0, "The watch team on " + h.name);
        if (close) iClue(t, QA_CAR, 1, "The watch team: how he left");
        if (close && pct(40)) iClue(t, QA_DISTRICT, 2, "The watch team: where they lost him");
    }
    attention = true;
}

void Sim::iPlaybackDay(ITraitor& t, IForeigner& h) {
    // the drop under your control: the handler comes, or he has been warned
    bool warned = pct(25 + t.care / 4);
    if (!warned) {
        say("The played-back drop in " + std::string(QA_VALUE[QA_DISTRICT][t.drop]) + ": " + h.name + " came to it, and was taken with his hand in the wall.");
        g.in.played++;
        iExpel(h, true);
        g.standCentre = clampf(g.standCentre + 6, 0, 100);
        cable("Head of the Second Chief Directorate", "Taken in the act: " + h.name,
              h.name + ", " + h.post + " at " + EMBASSY[h.nation] + ", was detained at the drop " + t.name + " has been servicing under our control. "
              "He had the material in his hand and a camera in his pocket. He has been declared persona non grata; the photographs are with the press department.\n\n"
              "The leadership regards this as the department's best work this year.\n\nHEAD OF THE SECOND CHIEF DIRECTORATE");
        moment(MO_EXPULSION, h.name + " taken in the act at a drop in " + QA_VALUE[QA_DISTRICT][t.drop]);
    } else {
        say("The played-back drop: nobody came. " + t.name + " must have found a way to warn them.");
        g.standCentre = clampf(g.standCentre - 2, 0, 100);
        cable("Head of the Second Chief Directorate", "The drop stayed empty",
              "Nobody came to the drop. " + t.name + " has admitted, when pressed, that he used a danger signal agreed long ago that he had not told us of. "
              "He goes to trial. The handler goes home at the end of his tour, unhurt.\n\nHEAD OF THE SECOND CHIEF DIRECTORATE");
    }
    t.state = 2;
}

// ============================================================================ the world around the department
void Sim::iWorldDay() {
    IState& s = g.in;
    // tours end; the services keep their stations full
    for (size_t i = 0; i < s.fx.size(); i++) {
        IForeigner& f = s.fx[i];
        if (f.gone || g.day < f.leaves) continue;
        f.gone = 1;
        f.log.push_back(pad(fmtShort(g.day), 11) + "His tour ended. Left for home.");
        int n = f.nation; bool spy = f.service;
        for (auto& t : s.tr) if (t.handler == f.id && t.state == 0) { t.state = 1; t.handler = -1; }
        for (auto& x : s.inf) if (x.target == f.id) x.gone = 1;
        for (auto& tm : s.teams) if (tm.kind == 1 && tm.target == f.id) tm = ITeam();
        say(f.name + " (" + NATION[n] + ") has left Moscow at the end of his tour.");
        iNewForeigner(n, spy, g.day + 20 + r().n(40));
    }
    // a traitor without a handler is taken over by another officer of the same service, in time
    for (auto& t : s.tr) if (t.state == 1 && pct(2)) {
        std::vector<int> c;
        for (auto& f : s.fx) if (!f.gone && f.service && f.arrived <= g.day) c.push_back(f.id);
        if (!c.empty()) { t.handler = c[(size_t)r().n((int)c.size())]; t.state = 0; t.next = g.day + 10 + r().n(20); }
    }
    // new traitors
    int working = 0;
    for (auto& t : s.tr) if (t.state == 0 || t.state == 1) working++;
    if (g.day >= s.nextTraitor) {
        int y = dateOf(g.day).y;
        if (working < 4) iNewTraitor(g.day);
        s.nextTraitor = g.day + (y >= 1975 && y <= 1985 ? 260 : 380) + r().n(240);
    }
    // a false lead: a case with nothing behind it
    if (g.day >= s.nextLead) {
        s.nextLead = g.day + 220 + r().n(200);
        ICase& c = iCaseFor(nullptr);
        IClue k; k.attr = QA_SECTOR; k.val = r().n(5); k.grade = pct(50) ? 1 : 2; k.day = g.day; k.wrong = true;
        static const char* const SRC[] = {"A walk-in at the Embassy in Vienna, who wanted money", "An intercepted letter, anonymous", "A source of the First Chief Directorate in Bonn"};
        k.source = SRC[r().n(3)];
        c.clues.push_back(k);
        if (pct(50)) { IClue k2 = k; k2.attr = QA_AGE; k2.val = r().n(4); c.clues.push_back(k2); }
        say(c.code + ": a new case opened on a report from abroad. " + iClueText(k));
    }
    iEvents();
    iHistory();
}

void Sim::iMonth() {
    IState& s = g.in;
    int grant = (int)std::lround((90 + 40 * g.rank) * g.sbBudget / 100.f);
    money(grant, "the department's monthly allowance for informers");
    for (auto& x : s.inf) {
        if (x.gone) continue;
        if (g.funds < x.pay) { x.gone = 1; say(x.name + " was not paid this month, and has stopped reporting."); continue; }
        money(-x.pay, "informer " + x.name);
    }
    // the sources abroad: what the other side knows, and from whom
    for (auto& t : s.tr) {
        if (t.state != 0) continue;
        if (pct(3 + std::min(9.f, t.damage / 8))) {
            s.yearLeaks++;
            g.standCentre = clampf(g.standCentre - 1, 0, 100);
            iClue(t, pct(60) ? QA_SECTOR : QA_AGE, 1, "A source of the First Chief Directorate abroad, on what the Americans know");
        }
    }
    if (g.standCentre < 15) s.lowMonths++; else s.lowMonths = 0;
    if (g.phase == PH_PLAY && (s.lowMonths >= 6 || s.innocents >= 4)) {
        finishCareer("A DESK IN THE ARCHIVES",
                     std::string(s.innocents >= 4 ? "Four innocent men arrested on your cases. " : "Six months in which the leadership has had no use for you. ") +
                     "You are relieved of the section and given a desk in the Directorate's archives, where the files of other men's cases go when they are finished. You read a great many of them.");
    }
}

void Sim::iAttestation() {
    IState& s = g.in;
    int y = dateOf(g.day).y;
    s.yearScore = 30.f * s.yearCaught + 20.f * s.yearHandlers - 25.f * s.yearInnocents - 6.f * s.yearLeaks + (g.standCentre - 50) / 2;
    std::string verdict = s.yearScore >= 40 ? "excellent" : s.yearScore >= 15 ? "good" : s.yearScore >= -5 ? "satisfactory" : "unsatisfactory";
    std::string line = fstr("%d: %s. Arrests %d, handlers taken %d, innocent men arrested %d, leaks reported from abroad %d.", y, verdict.c_str(), s.yearCaught, s.yearHandlers, s.yearInnocents, s.yearLeaks);
    s.years.push_back(line);
    bool promo = s.yearScore >= 35 && g.rank < 4 && g.day - s.rankSince >= 600;
    if (promo) {
        g.rank++;
        s.rankSince = g.day;
        s.teams.resize((size_t)iTeams());
        moment(MO_PROMOTION, std::string("Promoted ") + RANK[g.rank]);
    }
    cable("Personnel department", fstr("Attestation for %d", y),
          "ATTESTATION\n\n" + line + "\n\n" +
          (promo ? std::string("You are promoted to ") + RANK[g.rank] + " and appointed " + iPost() + fstr(". You now have %d teams and %d officers.", iTeams(), iStaff())
                 : std::string("Your rank and post are unchanged.")) +
          "\n\nPERSONNEL DEPARTMENT");
    s.yearCaught = s.yearHandlers = s.yearInnocents = s.yearLeaks = 0;
}

void Sim::iEnd() {
    IState& s = g.in;
    std::string fate = g.rank >= 4 ? "When the Committee was broken up, the counter-intelligence directorates became a ministry of their own, then a service. You kept your department through three changes of name, and the files with it."
                     : g.rank >= 2 ? "You were kept on in the new service, which needed men who knew where the Americans went in the evenings: they went to the same places, with new friends."
                                   : "In the reductions of 1992 you were retired with the pension of your rank. A bank took you on to look after its security, and the work was familiar.";
    std::string pol = s.political == 0 ? "You never lent a team to the Fifth Directorate, and it was remembered against you, and then, after August, for you."
                    : s.political <= 2 ? "Once or twice your teams watched people whose only crime was a book or a letter. You told yourself it was not your department."
                                       : fstr("%d times your teams watched writers, refuseniks and students for the Fifth Directorate. In 1992 some of those files were read by the people in them.", s.political);
    finishCareer("THE LUBYANKA, AUGUST 1991",
                 "MOSCOW, AUGUST 1991\n\nOn the morning of the 19th the Chairman of the Committee was a member of the State Committee for the State of Emergency, and there were tanks on the Garden Ring. "
                 "Your department was told to stand by, and stood by. By the 22nd the Chairman was under arrest, and on the evening of that day a crane lifted the statue of Dzerzhinsky "
                 "from its plinth under your windows while a crowd cheered and your colleagues watched from behind the curtains.\n\n" + fate + "\n\n" + pol);
}

// ============================================================================ the leadership, the Fifth Directorate, the letters
void Sim::iEvents() {
    IState& s = g.in;
    if (!g.decisions.empty()) return;
    int y = dateOf(g.day).y;
    if (g.day >= s.nextDirective && g.sbEvents > 0) {
        s.nextDirective = g.day + ((y >= 1980 ? 140 : 190) + r().n(90)) * 100 / std::max(25, g.sbEvents);
        static const char* const WHO[] = {"a writer whose novel has been published in Paris", "a family of refuseniks who meet American correspondents",
                                          "a samizdat circle at the Institute of Physics", "a priest whose sermons draw students", "the Helsinki group that writes to Western embassies",
                                          "a mathematician who signed an open letter"};
        int teams = std::min(2, iTeams() - 1);
        addDecision(DK_INTERNAL, 100000 + r().n(6), "The Fifth Directorate asks for your teams",
                    std::string("The Fifth Directorate, which watches the citizens the Party fears, is short of teams. It asks for ") + fstr("%d", teams) +
                    " of yours for three weeks, on " + WHO[r().n(6)] + ".\n\n"
                    "Nobody in your department will pretend this is counter-intelligence. Everybody in your department knows how the leadership regards an officer who is not helpful.",
                    {fstr("Lend %d teams for three weeks", teams), "Lend one team, and make it known you need it back", "Refuse: your teams are for the Americans"});
        return;
    }
    if (g.day >= s.nextLetter && g.sbEvents > 0) {
        s.nextLetter = g.day + (100 + r().n(90)) * 100 / std::max(25, g.sbEvents);
        int dist = r().n(8);
        static const char* const ABOUT[] = {"her neighbour, an engineer, listens to the Voice of America every night with the window open and \"must be a spy\"",
                                            "a man in his block has a foreign tape recorder and too much money for a lecturer",
                                            "a colleague of her husband's has been abroad twice and \"speaks well of it\"",
                                            "the family on the fourth floor have American visitors and receive parcels"};
        addDecision(DK_INTERNAL, 200000 + dist, "A letter of denunciation",
                    std::string("A citizen of ") + QA_VALUE[QA_DISTRICT][dist] + " writes, at length and without signing, that " + ABOUT[r().n(4)] + ".\n\n"
                    "The department receives letters like this every week. Most are written by neighbours who want a room.",
                    {"Open an inquiry on the man", "Pass it to the district department", "File it"});
        return;
    }
    if (g.day >= s.nextOffer) {
        s.nextOffer = g.day + 30 + r().n(30);
        std::vector<int> c;
        for (auto& f : s.fx) {
            if (f.gone || f.arrived > g.day) continue;
            bool has = false;
            for (auto& x : s.inf) if (!x.gone && x.target == f.id) has = true;
            if (!has) c.push_back(f.id);
        }
        if (c.empty()) return;
        IForeigner* f = iFx(c[(size_t)r().n((int)c.size())]);
        if (!f) return;
        if (dateOf(g.day).y >= 1987 && f->nation == 0) return;          // after October 1986 the Americans employ no Soviet staff
        static const char* const COVER[] = {"his driver", "the cook", "the maid", "his translator", "the children's nanny"};
        int k = r().n(5), pay = iInformerPay(f->id, k);
        addDecision(DK_INTERNAL, 300000 + f->id * 10 + k, "An informer in a household",
                    std::string("The Service Bureau for the Diplomatic Corps, which supplies every foreign household in Moscow with its Soviet staff, can give you ") + COVER[k] +
                    " of " + f->name + ", " + f->post + ". " + fstr("%d roubles a month.", pay) + "\n\nWhat a household's staff see is never the whole truth, and some of them tell you what they think you want to hear.",
                    {fstr("Take it on (%d roubles a month)", pay), "Not now"});
    }
}

void Sim::iHistory() {
    struct H { int y, m, d; const char* head; const char* text; int code; };
    static const H HIST[] = {
        {1968, 8, 21, "Prague", "Our troops entered Czechoslovakia last night. The Western embassies are busy. The leadership expects to know which Soviet citizens they talk to this week.", 0},
        {1971, 9, 25, "The British expel 105", "The British have expelled one hundred and five of ours from London in a single day. The Chairman wants the British Embassy watched as it has never been watched.", 1},
        {1972, 5, 22, "Nixon in Moscow", "The American President is in Moscow for a week. Every team of the Seventh Directorate is on the visit; yours with them.", 2},
        {1975, 8, 1, "Helsinki", "The Final Act is signed in Helsinki. More foreigners, more visitors, more contacts with Soviet citizens: the Americans will find more people to talk to.", 3},
        {1977, 7, 15, "The bridge", "Another section took an American intelligence officer last night at a drop in the Krasnoluzhsky bridge, in the act. The Chairman has asked every head of section in the Directorate why it was not his.", 4},
        {1980, 7, 19, "The Olympic Games", "The Games open today. For three weeks every team in Moscow is on the foreign visitors; yours too.", 5},
        {1982, 11, 12, "Andropov", "The Chairman of the Committee for fifteen years is General Secretary. The Fifth Directorate will want more of everybody's teams.", 6},
        {1985, 6, 20, "A list from Washington", "Through the First Chief Directorate, a list has come from Washington: what the Americans' best sources in Moscow are, if not yet who. It is not complete, and its source is not to be asked about.", 7},
        {1985, 7, 22, "The Englishman", "An officer of the First Chief Directorate under suspicion, under surveillance in Moscow, went for his evening run on Friday and did not come back. He is in London. Nobody in the Directorate will say how.", 8},
        {1986, 10, 22, "The Embassy staff withdrawn", "The Foreign Ministry has withdrawn every Soviet employee from the American Embassy: drivers, cooks, translators, two hundred and sixty of them. The Americans must now drive themselves. So must your informers.", 9},
        {1987, 5, 28, "Red Square", "A young German has landed a light aircraft on Red Square, past every air defence in the country. The Minister of Defence has gone. The Committee is keeping its head down.", 10},
        {1990, 2, 7, "The Party's monopoly", "The Central Committee has given up the Party's leading role. Nobody in the department knows what the Fifth Directorate is for any more.", 11},
    };
    IState& s = g.in;
    for (auto& h : HIST) {
        if (std::find(s.histDone.begin(), s.histDone.end(), h.code) != s.histDone.end()) continue;
        int day = dayOf(h.y, h.m, h.d);
        if (g.day < day) continue;
        s.histDone.push_back(h.code);
        if (g.day > day + 20) continue;           // a career begun later does not hear of what came before
        cable("Head of the Second Chief Directorate", h.head, std::string(h.text) + "\n\nHEAD OF THE SECOND CHIEF DIRECTORATE");
        moment(MO_HISTORY, h.head);
        switch (h.code) {
            case 1: for (auto& f : s.fx) if (!f.gone && f.nation == 1 && f.service) f.susp = clampf(f.susp + 15, 0, 100); break;
            case 2: case 5: {
                int n = 0, len = h.code == 2 ? 7 : 21;
                for (auto& t : s.teams) if (t.kind != 2 && n < (int)s.teams.size() - 1) { t = ITeam(); t.kind = 4; t.until = g.day + len; n++; }
                break;
            }
            case 4: if (s.handlers == 0) g.standCentre = clampf(g.standCentre - 2, 0, 100); break;
            case 7: for (auto& t : s.tr) if (t.state == 0 || t.state == 1) { iClue(t, QA_SECTOR, 0, "The list from Washington"); iClue(t, QA_AGE, 0, "The list from Washington"); if (pct(50)) iClue(t, QA_DISTRICT, 1, "The list from Washington"); } break;
            case 8: g.standCentre = clampf(g.standCentre - 2, 0, 100); break;
            case 9: for (auto& x : s.inf) { IForeigner* f = iFx(x.target); if (!x.gone && f && f->nation == 0) x.gone = 1; } break;
            default: break;
        }
    }
}

void Sim::internalDecide(const Decision& d, int option) {
    IState& s = g.in;
    int kind = d.ref / 100000, arg = d.ref % 100000;
    std::string res;
    if (kind == 1) {                                      // the Fifth Directorate
        int want = option == 0 ? std::min(2, iTeams() - 1) : option == 1 ? 1 : 0;
        if (want > 0) {
            int n = 0;
            for (int i = (int)s.teams.size() - 1; i >= 0 && n < want; i--) { ITeam& t = s.teams[(size_t)i]; if (t.kind == 0 || t.kind == 1) { t = ITeam(); t.kind = 4; t.until = g.day + 21; n++; } }
            s.political++;
            g.standCentre = clampf(g.standCentre + (option == 0 ? 5 : 2), 0, 100);
            res = option == 0 ? "Your teams went to the Fifth Directorate for three weeks. Its head telephoned to thank you." : "One team went. The Fifth Directorate's head said he understood, in a voice that meant he would remember.";
        } else {
            s.refused++;
            int y = dateOf(g.day).y;
            g.standCentre = clampf(g.standCentre - (y >= 1982 && y < 1986 ? 8 : 5), 0, 100);
            res = "You refused. The head of the Fifth Directorate took it to the Deputy Chairman, who took it, in his own time, to you.";
        }
    } else if (kind == 2) {                               // a letter
        s.letters++;
        if (option == 0) {
            s.political++;
            g.fatigue = clampf(g.fatigue + 4, 0, 100);
            ITraitor* t = nullptr;
            for (auto& tt : s.tr) if ((tt.state == 0 || tt.state == 1) && tt.attr[QA_DISTRICT] == arg) t = &tt;
            if (t && pct(12)) { iClue(*t, QA_DISTRICT, 2, "A letter of denunciation, by chance"); res = "The man in the letter was nothing. But the inquiry turned up something else in that district, and it has gone into a case."; }
            else res = "Your officer spent four days on it. The man listens to the Voice of America, and so does half the block. The neighbour wants his room.";
        } else if (option == 1) res = "The district department will look into it, which means a lieutenant will call on the man and frighten him.";
        else res = "Filed, with the others.";
    } else if (kind == 3) {                               // an informer offered
        if (option == 0) {
            int fid = arg / 10, k = arg % 10;
            static const char* const COVER[] = {"His driver", "The cook", "The maid", "His translator", "The children's nanny"};
            IForeigner* f = iFx(fid);
            if (f && !f->gone) {
                IInformer x;
                x.id = s.nextId++; x.target = fid; x.name = iRuName(); x.cover = COVER[k];
                x.pay = iInformerPay(fid, k);
                x.rel = rnd(20, 90);
                x.next = g.day + 7;
                s.inf.push_back(x);
                res = x.name + " (" + x.cover + ") will report on " + f->name + " once a week.";
            }
        } else res = "Not now.";
    } else if (kind == 4) {                               // play him back?
        ISuspect* su = iSus(arg);
        ITraitor* t = su ? iTr(su->traitor) : nullptr;
        if (!t) return;
        if (option == 1) {
            t->state = 5;
            ICase* c = iCase(t->caseId);
            if (c) c->notes.push_back(pad(fmtShort(g.day), 11) + t->name + " arrested in secret, and played back. The next drop is under our control.");
            res = "He goes on as before, with your officers beside him. The next drop is under your control.";
            g.in.caught++; g.in.yearCaught++;
            g.standCentre = clampf(g.standCentre + 6, 0, 100);
            if (c) c->state = 1;
        } else {
            t->state = 0;
            iCaught(*t, 0, false);
            res = "He goes to trial.";
        }
    }
    if (!res.empty()) cable("Your section", d.title, res);
}

// ============================================================================ the deputy, and the morning
void Sim::iDeputy() {
    IState& s = g.in;
    if (g.delegate & DL_ROUTINE) {
        // the idle teams go on the foreigners who most deserve it; close on the evening an informer has dated
        std::vector<IForeigner*> c;
        for (auto& f : s.fx) if (!f.gone && f.arrived <= g.day) c.push_back(&f);
        std::sort(c.begin(), c.end(), [](IForeigner* a, IForeigner* b) { return a->susp > b->susp; });
        for (auto& tm : s.teams) {
            if (tm.kind != 0) continue;
            for (auto* f : c) {
                bool taken = false;
                for (auto& o : s.teams) if (o.kind == 1 && o.target == f->id) taken = true;
                if (taken) continue;
                tm.kind = 1; tm.target = f->id; tm.close = false;
                break;
            }
        }
        for (auto& tm : s.teams) if (tm.kind == 1) { IForeigner* f = iFx(tm.target); int nx = f ? iNextOut(*f) : -1; tm.close = nx >= 0 && std::abs(nx - g.day) <= 1; }
        // a drop that is known, and a team free to lie up on it
        for (auto& c2 : s.cases) {
            if (c2.state != 0 || c2.drop < 0) continue;
            bool on = false;
            for (auto& tm : s.teams) if (tm.kind == 3 && tm.target == c2.id) on = true;
            if (on) continue;
            for (auto& tm : s.teams) if (tm.kind == 1) { IForeigner* f = iFx(tm.target); if (f && f->susp < 60) { tm = ITeam(); tm.kind = 3; tm.target = c2.id; break; } }
        }
    }
    if (g.delegate & DL_ROUTES) for (auto& c2 : s.cases) if (c2.state == 0 && c2.fits < 0) { std::string r2 = iDrawList(c2.id); (void)r2; }
    if (g.delegate & DL_AGENDA) {
        static const int ORDER[] = {QK_MAIL, QK_WORK, QK_PHONE, QK_SEARCH};
        for (auto& su : s.sus) {
            if (su.state != 0 || su.busy >= 0 || iStaffBusy() >= iStaff()) continue;
            for (int k : ORDER) if (!(su.checks & (1 << k)) && iSanction(su, k) && (k != QK_WORK || g.funds >= 60)) { iCheck(su.id, k); break; }
        }
    }
}

void Sim::iBrief() {
    IState& s = g.in;
    std::string b = upper(fmtDay(g.day)) + "\n";
    int open = 0, free = 0, lent = 0;
    for (auto& c : s.cases) if (c.state == 0) open++;
    for (auto& t : s.teams) { if (t.kind == 0) free++; if (t.kind == 4) lent++; }
    b += fstr("Open cases: %d. Teams: %d of %d standing by%s. Officers busy: %d of %d.\n", open, free, (int)s.teams.size(), lent ? fstr(", %d lent out", lent).c_str() : "", iStaffBusy(), iStaff());
    for (auto& f : s.fx) {
        int nx = iNextOut(f);
        if (!f.gone && nx >= 0 && nx - g.day <= 2) b += "  " + f.name + " is due an evening out " + (nx == g.day ? std::string("today") : "on " + fmtShort(nx)) + ".\n";
    }
    for (auto& su : s.sus) if (su.state == 0 && su.evid >= 60) b += "  The file on " + su.name + " would carry an arrest.\n";
    if (free == (int)s.teams.size() && g.day - s.rankSince < 30) b += "\nYour teams are standing by. Put them on the diplomats in the Operations room (or tick the box to let your deputy do it); the Foreigners screen has each man's file, the Cases screen your leads.\n";
    g.brief = b;
}

std::vector<Sim::Todo> Sim::iTodo() {
    std::vector<Todo> v;
    IState& s = g.in;
    for (auto& t : s.teams) if (t.kind == 0) { v.push_back({1, TD_PLAN, "A watch team is standing by with nothing to do."}); break; }
    for (auto& c : s.cases) if (c.state == 0 && c.fits < 0) v.push_back({1, TD_PEOPLE, c.code + " has new leads: draw up the list again."});
    for (auto& c : s.cases) if (c.state == 0 && c.drop >= 0) {
        bool on = false;
        for (auto& t : s.teams) if (t.kind == 3 && t.target == c.id) on = true;
        if (!on) v.push_back({2, TD_PLAN, c.code + ": a drop site is known and nobody is lying up on it."});
    }
    for (auto& su : s.sus) if (su.state == 0 && su.evid >= 60) v.push_back({2, TD_PEOPLE, "The file on " + su.name + " would carry an arrest."});
    if (iStaffBusy() < iStaff()) {
        for (auto& su : s.sus) if (su.state == 0 && su.busy < 0) { v.push_back({0, TD_PEOPLE, fstr("%d of your officers are free for inquiries.", iStaff() - iStaffBusy())}); break; }
    }
    for (auto& f : s.fx) { int nx = iNextOut(f); if (!f.gone && nx >= 0 && nx - g.day <= 1) v.push_back({1, TD_PLAN, f.name + " is due an evening out " + (nx == g.day ? std::string("today") : std::string("tomorrow")) + ": a close team?"}); }
    return v;
}

std::string Sim::internalSummary() const {
    const IState& s = g.in;
    std::string t = "THE RECORD\n\n";
    t += fstr("Traitors arrested: %d (of them played back: %d)\nWestern intelligence officers taken in the act: %d\nForeigners expelled on your cases: %d\nInnocent men arrested: %d\nMen who got away to the West: %d\nTimes you lent teams to the Fifth Directorate or opened a denunciation: %d (refused: %d)\n\n",
              s.caught, s.played, s.handlers, s.expelled, s.innocents, s.fled, s.political, s.refused);
    for (auto& y : s.years) t += y + "\n";
    int still = 0;
    for (auto& tr : s.tr) if (tr.state == 0 || tr.state == 1) still++;
    if (still) t += fstr("\nThe files opened in 1992 showed %d %s still at work when you left, whom you never found.", still, still == 1 ? "man" : "men");
    return t;
}
