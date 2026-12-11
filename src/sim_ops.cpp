// sim_ops.cpp - operations. Most of the work never ends: a contact is developed, an agent is run, a site wears out.
// An operation is the opposite: a name, a goal, a deadline, stages anybody can see, and a reckoning on the day.
// Centre (or the Rezident) offers one every couple of months, built from the station as it is:
//   OP_RECRUIT  a man with real access, who is leaving: recruit him before he goes
//   OP_LEAK     the adversary knows too much: find the traitor in the station - or say there is none
//   OP_RESCUE   one of your agents is close to arrest: get him out first
//   OP_FLASH    Moscow needs one thing, quickly, from your line
// Nothing hidden is shown: the stages are judged from what your own files say.
#include "sim.h"

static bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
static uint32_t hsh32(uint32_t a, uint32_t b) { uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u); h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return h; }
static std::string upperStr(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
static const char* const OPNAME[] = {"VYUGA", "ZARYA", "METEL", "GROM", "IRTYSH", "ALMAZ", "TUMAN", "PURGA", "KOSTYOR", "SAPSAN", "BEREG", "ORION", "VOLNA", "KREMEN", "SHTORM", "YANTAR"};

Operation* Sim::activeOp() { for (auto& o : g.ops) if (o.state == OPS_ACTIVE && o.kind != OP_CRASH) return &o; return nullptr; }

static int controlOps(const GameState& g) {
    int n = 0;
    for (auto& o : g.officers) for (auto& f : o.file) if (has(f, "ontrol operation at") || has(f, "CONTROL OPERATION at")) n++;
    return n;
}
static bool inDanger(const Sim& s, const Person& p) {
    if (p.stage != AGENT || p.handler != 0) return false;
    int n = (int)p.file.size();
    for (int i = std::max(0, n - 6); i < n; i++)
        if (has(p.file[i], "searched") || has(p.file[i], "telephone clicks") || has(p.file[i], "followed from") || has(p.file[i], "further conversation")
            || has(p.file[i], "SURVEILLANCE OBSERVED ON THE AGENT")) return true;
    (void)s;
    return false;
}

std::vector<std::pair<std::string, bool>> Sim::opStages(const Operation& o) {
    std::vector<std::pair<std::string, bool>> v;
    Person* p = person(o.ref);
    Requirement* q = req(o.ref);
    switch (o.kind) {
        case OP_RECRUIT:
            v.push_back({"Relations at least friendly", p && (p->rapport >= 40 || p->stage == AGENT)});
            v.push_back({"A clean trace, and Centre's sanction", p && (p->sanction == 2 || p->stage == AGENT)});
            v.push_back({"Recruited", p && p->stage == AGENT});
            break;
        case OP_LEAK:
            v.push_back({"Run a marked-card control operation", controlOps(g) > o.ref2});
            v.push_back({"Name the traitor, or nobody (Planner: 'Name the traitor')", o.stage >= 9});
            break;
        case OP_RESCUE:
            v.push_back({"Ask Centre for his travel documents (Contacts: More actions)", p && (p->exfil >= 1 || p->stage == EXFILTRATED)});
            v.push_back({"The documents arrive", p && (p->exfil >= 2 || p->stage == EXFILTRATED)});
            v.push_back({"Hand them over at a meeting: he leaves that night", p && p->stage == EXFILTRATED});
            break;
        case OP_FLASH: {
            bool tasked = false;
            for (auto& a : g.persons) if (a.stage == AGENT && a.reqId == o.ref) tasked = true;
            v.push_back({"Task an agent of the line against it", tasked || (q && q->progress > 0)});
            v.push_back({"Material on it graded by Centre", q && q->progress > 0});
            v.push_back({"The requirement satisfied", q && q->closed && !q->failed});
            break;
        }
        case OP_DOUBLE: {
            bool asked = false;
            for (auto& x : g.persons) if (x.handler == 0 && (x.stage == AGENT || x.stage == TERMINATED) && x.verify > 0) asked = true;
            v.push_back({"Control questions put to your agents (Contacts, More actions: 'Ask Centre to verify him')", asked});
            v.push_back({"The controlled agent identified and cut off (More actions: 'Terminate contact')", p && p->stage == TERMINATED});
            break;
        }
        default: break;
    }
    return v;
}

static int terminatedOwn(const GameState& g, int except) {
    int n = 0;
    for (auto& x : g.persons) if (x.handler == 0 && x.stage == TERMINATED && x.id != except) n++;
    return n;
}

void Sim::opOffer(int kind) {
    Operation o;
    o.id = g.nextId++;
    o.kind = kind; o.start = g.day; o.state = OPS_OFFERED;
    o.name = OPNAME[(g.ops.size() + g.seed + g.theatre * 5) % (sizeof OPNAME / sizeof OPNAME[0])];
    std::string from = T().role == 3 ? "Centre" : "the Rezident";
    switch (kind) {
        case OP_RECRUIT: {
            Person* best = nullptr;
            for (auto& p : g.persons)
                if (p.live() && p.handler == 0 && p.stage != AGENT && p.estV[A_ACCESS] >= 55 && !p.traceBad && (!best || p.estV[A_ACCESS] > best->estV[A_ACCESS])) best = &p;
            if (!best) {                          // Centre points one out
                int sec = r().n(N_SECTOR);
                Person np = makePerson(sec, T().dangle * hard());
                np.tru[A_ACCESS] = np.app[A_ACCESS] = clampf(rnd(70, 90), 0, 97);
                np.estV[A_ACCESS] = 70; np.estC[A_ACCESS] = 30;
                g.persons.push_back(np);
                best = &g.persons.back();
                file(*best, "Pointed out by Centre as a target of the first importance. You are to arrange to meet him.");
            }
            o.ref = best->id;
            o.due = g.day + 135 + r().n(40);       // a recruitment takes months: time to develop him, trace him and get the sanction
            o.title = "Recruit " + best->name;
            o.brief = gx(best, best->name + ", " + best->job + ", " + best->employer + ", is to be posted out of " + T().city + " on " + fmtDay(o.due)
                      + ". What he sees now, nobody we have sees. Centre wants him recruited before he goes.");
            o.stakes = "HOW: develop him (relations at least friendly), get a clean trace and Centre's sanction, then pitch him (Contacts, More actions).\n"
                       "IF YOU SUCCEED: a bonus to operational funds; Centre's and your chief's opinion of you rise sharply.\n"
                       "IF YOU FAIL: both fall, and the failure is counted against your tour. A pitch he refuses and reports also raises the watchers' interest in you.";
            break;
        }
        case OP_LEAK: {
            o.ref = -1;
            for (auto& x : g.officers) if (!x.gone && x.mole && x.moleDay <= g.day) o.ref = x.id;
            o.ref2 = controlOps(g);
            o.due = g.day + 75;
            o.title = "Find the leak";
            o.brief = "The adversary has known too much of late: sites burned that should have been clean, and a man of ours taken who should not have been. Directorate K's analysts think the leak may be in this station, or want to be sure it is not. "
                      "You are to find out, and name the man to " + from + " by " + fmtDay(o.due) + ".";
            o.stakes = "HOW: test officers with control operations (a site only one officer knows about, if it burns, he is the leak) and study the Case board. Then name him (Planner: 'Name the traitor').\n"
                       "IF YOU NAME THE RIGHT MAN (or rightly say there is none): Centre's opinion of you rises sharply.\n"
                       "IF YOU ACCUSE AN INNOCENT OFFICER: the station turns against you. IF YOU MISS A REAL TRAITOR: the leak continues and your sites and agents keep being lost.";
            break;
        }
        case OP_RESCUE: {
            Person* a = nullptr;
            for (auto& p : g.persons) if (inDanger(*this, p) && p.exfil == 0 && p.escape == 0) { a = &p; break; }
            if (!a) return;
            o.ref = a->id;
            o.due = g.day + 50;
            o.title = "Bring " + a->codename + " out";
            o.brief = gx(a, a->codename + "'s recent reports suggest his office is under investigation and he is probably being watched. If he is arrested he will be interrogated, and everything he knows about you and the station is at risk. Get him out of " + std::string(T().country) + " by " + fmtDay(o.due) + ".");
            o.stakes = gx(a, "HOW: Contacts, More actions, 'Request exfiltration'. The documents take one to two weeks; hand them over at a meeting (tick 'travel documents'). A call-out signal brings him to a meeting sooner.\n"
                       "IF YOU SUCCEED: a bonus; Centre's and your chief's opinion of you rise sharply.\n"
                       "IF HE IS ARRESTED: you lose the agent, both opinions fall, and the arrest is counted against your tour.");
            break;
        }
        case OP_FLASH: {
            Person* a = nullptr;
            for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0 && p.camera) { a = &p; break; }
            if (!a) return;
            static const char* const WHAT[N_SECTOR] = {"the Cabinet's real position at next month's NATO ministerial meeting", "the deployment schedule of the new submarine squadron",
                                                       "the test results of the new airborne radar", "the names of the officers on the Soviet desk of the security service"};
            Requirement q;
            q.id = g.nextReqNo++; q.kind = RK_COLLECT; q.sector = a->sector; q.issued = g.day; q.due = g.day + 75; q.priority = 1; q.need = 28;
            q.title = std::string("FLASH: ") + WHAT[a->sector];
            q.text = "Required at short notice for a meeting of the leadership. Documents, not opinions.";
            g.reqs.push_back(q);
            o.ref = q.id;
            o.due = q.due;
            o.title = std::string("Flash: ") + WHAT[a->sector];
            o.brief = std::string("Moscow wants ") + WHAT[a->sector] + ", by " + fmtDay(o.due) + ". It is wanted for a meeting of the leadership. Your line is the one that can get it.";
            o.stakes = "HOW: meet the agent, collect his film and send it in the Thursday pouch. Grading takes a week or more, so plan backwards from the deadline.\n"
                       "IF YOU SUCCEED: a bonus; Centre's and your chief's opinion of you rise sharply.\n"
                       "IF YOU FAIL: the requirement lapses and both opinions fall.";
            break;
        }
        case OP_DOUBLE: {
            std::vector<Person*> own;
            Person* bad = nullptr;
            for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0) { own.push_back(&p); if (controlled(p)) bad = &p; }
            if (own.size() < 2) return;
            if (!bad && g.record.empty() && !g.illegal) return;    // on a first posting this operation comes only when one of them really is theirs
            if (!bad) {                               // one of them has been caught and turned; you are not told which
                bad = own[r().n((int)own.size())];
                bad->doubled = true; bad->suspicion = 0; bad->stress = 15;
            }
            o.ref = bad->id;
            o.ref2 = terminatedOwn(g, bad->id);
            o.due = g.day + 45;
            bad->trapDay = std::max(bad->trapDay, o.due + 5 + r().n(15));    // if he is still running then, they spring the trap
            o.title = "Unmask the double agent";
            o.brief = "Directorate K has compared the material from your network with what the adversary is known to want us to believe. It concludes that one of your own agents has been caught and turned, "
                      "and now meets you on the adversary's instructions. You are to find him and cut him off by " + fmtDay(o.due) + ".";
            o.stakes = "HOW: ask Centre to verify your agents (Contacts, More actions) (a controlled agent gives false answers to the control questions). Watch also for an agent who has become calmer, more regular or more productive than before. "
                       "Then terminate contact with the one controlled (Contacts, More actions, 'Terminate contact').\n"
                       "IF YOU CUT OFF THE RIGHT MAN: Centre's and your chief's opinion of you rise sharply.\n"
                       "IF YOU CUT OFF A GENUINE AGENT: you lose a good source and the operation fails.\n"
                       "IF THE DEADLINE PASSES: the operation fails, and the controlled agent will soon lead the watchers to you at a meeting, which means arrest and expulsion.";
            break;
        }
        default: return;
    }
    g.ops.push_back(o);
    g.lastOpDay = g.day;
    addDecision(DK_OP_OFFER, o.id, "Operation " + o.name + ": " + o.title, o.brief + "\n\n" + o.stakes + "\n\nDeadline: " + fmtDay(o.due) + ".",
                {"Take it on", kind == OP_LEAK ? "Decline. Let Directorate K do its own work" : "Decline. The station has enough on its hands"});
}

/** Called each morning. Judges the operation that is running, and now and then offers a new one. */
void Sim::opsDawn() {
    if (training() || g.phase != PH_PLAY) return;
    if (g.scenario) {                         // a scenario ends when its operation is decided, or its time runs out
        if (Operation* o = activeOp()) (void)o;
        bool decided = false;
        for (auto& o : g.ops) if (o.state == OPS_WON || o.state == OPS_LOST) decided = true;
        if (decided || g.day > g.scenarioEnd) { scenarioFinish(false, ""); return; }
    }
    if (Operation* o = activeOp()) {
        Person* p = person(o->ref);
        Requirement* q = req(o->ref);
        auto st = opStages(*o);
        int done = 0;
        for (auto& s : st) if (s.second) done++; else break;
        o->stage = std::max(o->stage, done);
        switch (o->kind) {
            case OP_RECRUIT:
                if (p && p->stage == AGENT) opEnd(*o, true, gx(p, p->name + " is recruited, as " + p->codename + "."));
                else if (!p || !p->live()) opEnd(*o, false, gx(p, (p ? p->name : std::string("The target")) + " is lost to us."));
                else if (g.day > o->due) opEnd(*o, false, gx(p, p->name + " has left " + T().city + ", unrecruited."));
                break;
            case OP_RESCUE:
                if (p && p->stage == EXFILTRATED) opEnd(*o, true, gx(p, p->codename + " is safe in the Soviet Union."));
                else if (!p || p->stage == ARRESTED) opEnd(*o, false, gx(p, (p ? p->codename : std::string("The agent")) + " was arrested before he could be brought out."));
                else if (!p->live() || g.day > o->due) opEnd(*o, false, gx(p, p->codename + " was not brought out in time."));
                break;
            case OP_FLASH:
                if (q && q->closed && !q->failed) opEnd(*o, true, "The material was read at the meeting it was wanted for.");
                else if (!q || q->failed || g.day > o->due + 1) opEnd(*o, false, "The material did not arrive in time.");
                break;
            case OP_LEAK:
                if (g.day > o->due && o->stage < 9) opEnd(*o, false, "The day came, and you named nobody.");
                break;
            case OP_DOUBLE:
                if (p && p->stage == TERMINATED) opEnd(*o, true, gx(p, p->codename + " was the controlled agent. Directorate K confirms it from the adversary's side. He has been cut off before he could do more harm."));
                else if (terminatedOwn(g, o->ref) > o->ref2) opEnd(*o, false, "You cut off a genuine agent. The controlled one is still meeting you.");
                else if (!p || !p->live()) opEnd(*o, false, "The controlled agent is out of reach; the question can no longer be answered.");
                else if (g.day > o->due) opEnd(*o, false, "The deadline has passed and the controlled agent is still in your network. Expect the adversary to use him.");
                break;
            default: break;
        }
        return;
    }
    // a man of yours in danger does not wait for the calendar
    bool offered = g.scenario != 0;           // in a scenario there is one operation, and it is already running
    for (auto& o : g.ops) if (o.state == OPS_OFFERED) offered = true;
    if (offered || !g.decisions.empty() || g.day - g.postStart < 14) return;
    for (auto& p : g.persons)
        if (inDanger(*this, p) && p.exfil == 0 && p.escape == 0) {
            bool before = false;
            for (auto& o : g.ops) if (o.kind == OP_RESCUE && o.ref == p.id) before = true;
            if (!before) { opOffer(OP_RESCUE); return; }
        }
    bool first = true;
    for (auto& o : g.ops) if (o.kind != OP_CRASH) first = false;
    if (!first && g.day - g.lastOpDay < 40 + (int)(hsh32((uint32_t)g.seed, (uint32_t)g.lastOpDay) % 30)) return;
    bool leakDone = false, mole = false, agent = false;
    for (auto& o : g.ops) if (o.kind == OP_LEAK) leakDone = true;
    for (auto& x : g.officers) if (!x.gone && x.mole && x.moleDay <= g.day) mole = true;
    for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0 && p.camera) agent = true;
    int roll = r().n(100);
    if (!leakDone && ((mole && roll < 45) || roll < 8)) opOffer(OP_LEAK);
    else if (agent && roll < 55) opOffer(OP_FLASH);
    else if (roll < 75 && [&] { int n = 0; for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0) n++; for (auto& o : g.ops) if (o.kind == OP_DOUBLE) return false; return n >= 2; }()) opOffer(OP_DOUBLE);
    else opOffer(OP_RECRUIT);
}

void Sim::opEnd(Operation& o, bool won, const std::string& why) {
    o.state = won ? OPS_WON : OPS_LOST;
    o.ended = g.day;
    std::string from = T().role == 3 ? "Centre" : (o.kind == OP_RESCUE ? "Rezident" : "Centre");
    Person* keep = subj; subj = nullptr;
    if (won) {
        g.opsWon++;
        if (!g.scenario) { g.perkPts += 2; g.perkEarned += 2; }
        g.standCentre = clampf(g.standCentre + (o.kind == OP_LEAK ? 12 : 8), 0, 100);
        g.standRez = clampf(g.standRez + 5, 0, 100);
        if (o.kind != OP_LEAK) money(P(50), "Bonus from Centre: operation " + o.name);
        cable(from, "Operation " + o.name + ": COMPLETED", why + "\n\nOperation " + o.name + " (" + o.title + ") is closed as a success. "
              + (o.kind != OP_LEAK ? fstr("A bonus of %d %s is credited to operational funds. ", P(50), T().currency) : std::string(""))
              + "It has been entered on your file.\n\n" + upperStr(from));
    } else {
        g.opsLost++;
        bool hardTask = o.kind == OP_RECRUIT || o.kind == OP_FLASH;    // Centre knows these were long shots
        g.standCentre = clampf(g.standCentre - (hardTask ? 5 : 8), 0, 100);
        g.standRez = clampf(g.standRez - (hardTask ? 4 : 6), 0, 100);
        cable(from, "Operation " + o.name + ": FAILED", why + "\n\nOperation " + o.name + " (" + o.title + ") is closed as a failure. It is entered on your file, and the opinion of Centre and of your chief has fallen.\n\n" + upperStr(from));
    }
    subj = keep;
    attention = true;
}

std::string Sim::nameTraitor() {
    Operation* o = activeOp();
    if (!o || o->kind != OP_LEAK) return "There is no leak hunt under way.";
    for (auto& d : g.decisions) if (d.kind == DK_OP_NAME) return "";
    std::vector<std::string> opts;
    for (auto& x : g.officers) if (!x.gone && (x.role == ROLE_COLLEAGUE || x.role == ROLE_SUB || x.role == ROLE_TECH)) opts.push_back(x.title());
    opts.push_back("Nobody at this station. The leak is elsewhere");
    addDecision(DK_OP_NAME, o->id, "Operation " + o->name + ": the name",
                "You are to give " + std::string(T().role == 3 ? "Centre" : "the Rezident") + " one name, or none. Directorate K will act on it.\n\n"
                "Think of who knew of the sites that burned, who knew of the man who was taken, and what your marked cards showed. The Case board has the strings.",
                opts);
    return "";
}

void Sim::opDecide(const Decision& d, int option) {
    Operation* o = nullptr;
    for (auto& x : g.ops) if (x.id == d.ref) o = &x;
    if (!o) return;
    if (d.kind == DK_OP_OFFER) {
        if (option == 0) { o->state = OPS_ACTIVE; o->start = g.day; }
        else {
            o->state = OPS_DECLINED; o->ended = g.day;
            g.standCentre = clampf(g.standCentre - (o->kind == OP_LEAK ? 3 : 1), 0, 100);
            if (o->kind == OP_FLASH) if (Requirement* q = req(o->ref)) { q->closed = true; q->failed = true; }
        }
        return;
    }
    // DK_OP_NAME: the same list, in the same order, as when the question was put
    std::vector<Officer*> cand;
    for (auto& x : g.officers) if (!x.gone && (x.role == ROLE_COLLEAGUE || x.role == ROLE_SUB || x.role == ROLE_TECH)) cand.push_back(&x);
    o->stage = 9;
    Officer* mole = nullptr;
    for (auto& x : g.officers) if (!x.gone && x.mole && x.moleDay <= g.day) mole = &x;
    if (option >= (int)cand.size()) {
        if (!mole) opEnd(*o, true, "Directorate K's inquiry has found the leak in a ministry in Moscow, not in your station. Your judgement is noted.");
        else opEnd(*o, false, "You named nobody. The leak has not stopped.");
        return;
    }
    Officer* x = cand[(size_t)option];
    if (x == mole) {
        x->gone = true;
        x->file.push_back(pad(fmtShort(g.day), 11) + "RECALLED AND ARRESTED. Directorate K confirms he worked for the adversary.");
        for (auto& q : g.persons) {
            if (std::find(q.witting.begin(), q.witting.end(), x->id) != q.witting.end())
                q.file.push_back(pad(fmtShort(g.day), 11) + "KNOWN TO THE ADVERSARY through the traitor " + x->name + ". Everything since he learned of this case is suspect.");
            if (q.live() && q.handler == x->id) { q.handler = 0; q.pitchAuth = false; if (q.stage == AGENT) schedule(q); }
        }
        g.you.heat = std::max(8.f, g.you.heat - 8);
        g.awards.push_back(fstr("%d  Commended by the Chairman for the exposure of a traitor (", dateOf(g.day).y) + T().city + ")");
        opEnd(*o, true, x->title() + " was recalled on a pretext and has confessed. The files he betrayed are marked on the Contacts screen.");
    } else {
        x->diligence = std::max(20.f, x->diligence - 15);
        x->file.push_back(pad(fmtShort(g.day), 11) + "Named by you as the source of a leak. Cleared by Directorate K. He knows who named him.");
        g.standRez = clampf(g.standRez - 6, 0, 100);
        opEnd(*o, false, x->title() + " has been cleared by Directorate K. " + (mole ? "The leak goes on." : "The leak was never in the station.") + " He knows it was you.");
    }
}

// ============================================================================ scenarios
const ScenarioDef SCENARIOS[] = {
    {"A full career", "", TH_MOSCOW, 0},
    {"The man from the Admiralty: London, 1968",
     "Your first posting. Centre has its eye on a man with access to secrets nobody of ours has seen, and he is leaving the city in a few months. Recruit him before he goes: without being thrown out of the country first.",
     TH_LONDON, OP_RECRUIT},
    {"Somebody in the station: Vienna, 1973",
     "Sources are being lost and sites are burning. Centre believes one of your colleagues is working for the other side. You have a few weeks, the marked card and the Case board. Name him, and be right.",
     TH_VIENNA, OP_LEAK},
    {"Get him out: Washington, 1979",
     "The best agent you have inherited has seen men outside his house. The FBI is closing in. Get the travel documents, get him to a meeting, and get him out of America before they take him.",
     TH_WASHINGTON, OP_RESCUE},
    {"Flash: Berlin, 1979",
     "Moscow wants one thing, quickly, for a meeting at the very top. Your line can get it, if you can task the right man and get his film into the pouch in time.",
     TH_BERLIN1, OP_FLASH},
};
const int N_SCENARIO = (int)(sizeof SCENARIOS / sizeof SCENARIOS[0]);

void Sim::scenarioSetup(int k) {
    const ScenarioDef& sc = SCENARIOS[k];
    const int opKind = g.scenOp > 0 ? g.scenOp : sc.opKind;      // a case of your own: its own operation
    g.scenario = k;
    g.lastOpDay = g.day;
    if (opKind == OP_LEAK) {               // in this story there is a traitor, and he is already at work
        bool any = false;
        for (auto& o : g.officers) if (o.mole && !o.gone) { any = true; o.moleDay = std::min(o.moleDay, g.day); }
        if (!any) {
            std::vector<Officer*> c;
            for (auto& o : g.officers) if (!o.gone && (o.role == ROLE_COLLEAGUE || o.role == ROLE_SUB)) c.push_back(&o);
            if (!c.empty()) { Officer* m = c[r().n((int)c.size())]; m->mole = true; m->moleDay = g.day; }
        }
    }
    if (opKind == OP_RESCUE) {             // and here an agent of yours is already being looked at
        for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0) {
            p.suspicion = std::max(p.suspicion, 50.f);
            p.warn.push_back("is certain he is followed from his office every evening. He asks what will happen to his family.");
            file(p, "Agent is certain he is followed from his office every evening. (Reported by the departing officer.)");
            if (p.signalSite < 0) for (auto& s : g.sites) if (s.type == ST_SIGNAL && !s.retired) { p.signalSite = s.id; break; }
            break;
        }
    }
    opOffer(opKind);
    for (auto& d : g.decisions) if (d.kind == DK_OP_OFFER) { g.decisions.erase(std::find_if(g.decisions.begin(), g.decisions.end(), [&](const Decision& x) { return x.id == d.id; })); break; }
    Operation* op = nullptr;
    for (auto& o : g.ops) if (o.state == OPS_OFFERED) { o.state = OPS_ACTIVE; op = &o; }
    if (!op && opKind != OP_RECRUIT) {                   // nothing in this city for that story: a recruitment instead
        g.scenOp = OP_RECRUIT;
        opOffer(OP_RECRUIT);
        for (auto& d : g.decisions) if (d.kind == DK_OP_OFFER) { g.decisions.erase(std::find_if(g.decisions.begin(), g.decisions.end(), [&](const Decision& x) { return x.id == d.id; })); break; }
        for (auto& o : g.ops) if (o.state == OPS_OFFERED) { o.state = OPS_ACTIVE; op = &o; }
    }
    g.scenarioEnd = op ? op->due + 1 : g.day + 120;
    Person* keep = subj; subj = nullptr;
    cable("Centre", std::string("SCENARIO: ") + sc.name, std::string(sc.blurb) + "\n\n" + (op ? "Operation " + op->name + ": " + op->title + ".\n\n" + op->brief + "\n\n" + op->stakes : std::string(""))
          + "\n\nThe scenario ends on " + fmtDay(g.scenarioEnd) + ", or as soon as the operation is decided. Its stages are pinned above the morning brief on the Planner. Your deputy runs the routine.\n\nCENTRE");
    subj = keep;
}

/** The end of a scenario: the operation decided, the time run out, or the posting cut short. */
void Sim::scenarioFinish(bool forced, const std::string& why) {
    Operation* op = nullptr;
    for (auto& o : g.ops) if (o.state != OPS_DECLINED) op = &o;
    bool won = op && op->state == OPS_WON && !forced;
    int agents = 0;
    for (auto& p : g.persons) if (p.stage == AGENT) agents++;
    float score = (won ? 60.f : 0.f) + std::min(20.f, g.totValue / 40.f) + std::min(15, agents * 5) + std::min(10, g.totRecruited * 5) - g.totArrested * 10 - (forced ? 30 : 0);
    score = clampf(score, 0, 100);
    std::string grade = score >= 85 ? "Order of the Red Banner" : score >= 65 ? "Order of the Red Star" : score >= 45 ? "A commendation from the Chairman" : score >= 25 ? "A note on your file" : "A reprimand";
    std::string sb = scenarioName() + "\n\n";
    if (g.week > 0) { Date cd = dateOf(g.week * 7 - 3 + dayOf(1970, 1, 1)); sb = fstr("WEEKLY CHALLENGE, the week of %d %s %d\n", cd.d, MONTH[cd.m], cd.y) + sb; }
    if (g.challenge > 0) { Date cd = dateOf(g.challenge + dayOf(1970, 1, 1)); sb = fstr("DAILY CHALLENGE, %d %s %d\n", cd.d, MONTH[cd.m], cd.y) + sb; }
    sb += forced ? why + "\n\n" : (op ? std::string(won ? "The operation succeeded. " : "The operation failed. ") : std::string("")) + "\n";
    sb += fstr("Days: %d.   Material graded: %d (worth %d).   Recruited: %d.   Agents active at the end: %d.   Agents lost to arrest: %d.\n\n", g.day - g.postStart, g.totRolls, (int)std::lround(g.totValue), g.totRecruited, agents, g.totArrested);
    sb += fstr("SCORE: %d / 100, ", (int)std::lround(score)) + grade + ".\n\n";
    sb += "The files have been opened. The actual status of your agents:\n";
    for (auto& p : g.persons) {
        if (p.codename.empty()) continue;
        std::string truth = p.dangle ? "A PROVOCATION: the adversary's man from the start" : p.doubled ? "caught and TURNED by the adversary" : p.fabricator ? "genuine, but invented part of his material" : "genuine";
        sb += "  " + pad(p.codename, 10) + pad(clip(p.name + ", " + p.job, 46), 48) + pad(STAGE_LABEL[p.stage], 14) + truth + "\n";
    }
    for (auto& o : g.officers) if (o.mole) sb += "  (" + o.title() + " of the rezidentura worked for the adversary" + (o.gone ? "; he was taken.)\n" : "; he was never caught.)\n");
    g.phase = PH_OVER;
    g.overTitle = std::string(won ? "SCENARIO WON" : "SCENARIO LOST") + fstr(": %d / 100", (int)std::lround(score));
    g.overText = sb;
    g.archived = true;                        // a scenario is not a career: it does not go into the service records
    attention = true;
}

// ============================================================================ EMERGENCY MEETINGS
// Now and then an agent puts up his emergency mark: he must see you tomorrow evening. Why, you learn at the meeting.
//   ref2 0  he has something urgent and valuable, which loses its worth if it waits
//   ref2 1  he believes he is being watched, and needs to be told what to do
//   ref2 2  a crisis at home or with money: he wants out unless he is helped now
void Sim::crashDawn() {
    if (training() || g.phase != PH_PLAY || g.scenario) return;
    for (auto& o : g.ops) {
        if (o.kind != OP_CRASH || o.state != OPS_ACTIVE) continue;
        Person* p = person(o.ref);
        if (!p || p->stage != AGENT) { o.state = OPS_LOST; o.ended = g.day; continue; }
        bool met = p->lastContact > o.start;
        if (!met && g.day <= o.due) continue;
        o.ended = g.day;
        Person* keep = subj; subj = nullptr;
        if (met) {
            o.state = OPS_WON;
            g.standRez = clampf(g.standRez + 3, 0, 100);
            g.standCentre = clampf(g.standCentre + (o.ref2 == 0 ? 6 : 3), 0, 100);
            p->commitment = clampf(p->commitment + 10, 0, 100);
            std::string why = o.ref2 == 0 ? "He brought documents he had copied at short notice. Centre has been told to expect them in the next pouch."
                            : o.ref2 == 1 ? "He believed he was being followed. You told him to stop all work and lie low for a month; his next meeting is moved accordingly."
                                          : "His family had found out about the money, and he was ready to give it all up. You calmed him down and he will carry on.";
            if (o.ref2 == 1) { p->nextMeet = g.day + 30; schedule(*p); file(*p, "EMERGENCY MEETING: told to suspend work and lie low for a month."); }
            else file(*p, "EMERGENCY MEETING held." + std::string(o.ref2 == 0 ? " Brought urgent material." : " Personal crisis resolved."));
            cable("Rezidentura duty officer", "Emergency meeting with " + p->codename + ": held", gx(p, why) + "\n\nResult: your chief's and Centre's opinion of you have risen.");
        } else {
            o.state = OPS_LOST;
            g.standRez = clampf(g.standRez - 4, 0, 100);
            g.standCentre = clampf(g.standCentre - 4, 0, 100);
            p->commitment = clampf(p->commitment - 20, 0, 100);
            p->rapport = clampf(p->rapport - 12, 0, 100);
            std::string what;
            if (o.ref2 == 0) {
                for (int id : p->held) if (Roll* x = roll(id)) x->value *= 0.35f;
                what = "The documents he wanted to give you are now out of date and of little value. He feels let down.";
            } else if (o.ref2 == 1) {
                if (pct(40)) { what = "Nobody told him what to do. He carried on as normal, and he was arrested."; arrest(*p, "after an emergency signal went unanswered"); }
                else what = "Nobody told him what to do. He has stopped work on his own and is badly shaken.";
            } else {
                if (pct(50)) { p->stage = BROKEN; p->nextMeet = -1; clearAppointments(*p); what = "He waited, and nobody came. He has written to say he wants nothing more to do with you. Contact is broken."; }
                else what = "He waited, and nobody came. He is still with you, but his commitment has fallen sharply.";
            }
            file(*p, "EMERGENCY MEETING MISSED. " + what);
            alert("*** EMERGENCY MEETING MISSED: " + p->codename + ": " + what);
            cable("Rezidentura duty officer", "Emergency meeting with " + p->codename + ": missed", gx(p, what) + "\n\nResult: your chief's and Centre's opinion of you have fallen.");
        }
        subj = keep;
        attention = true;
    }
    // a new one?
    for (auto& o : g.ops) if (o.kind == OP_CRASH && (o.state == OPS_ACTIVE || g.day - o.start < 28)) return;
    if (g.day - g.postStart < 12 || !pct(4)) return;
    std::vector<Person*> cand;
    for (auto& p : g.persons)
        if (p.stage == AGENT && p.handler == 0 && agreedSite(p) && (p.nextMeet < 0 || p.nextMeet > g.day + 2)) cand.push_back(&p);
    if (cand.empty()) return;
    Person& p = *cand[r().n((int)cand.size())];
    Operation o;
    o.id = g.nextId++; o.kind = OP_CRASH; o.ref = p.id; o.ref2 = r().n(3); o.state = OPS_ACTIVE; o.start = g.day; o.due = g.day + 1;
    o.name = "EMERGENCY"; o.title = "Emergency meeting with " + p.codename;
    p.nextMeet = g.day + 1;
    schedule(p);
    Site* s = agreedSite(p);
    o.brief = p.codename + " has put up his emergency signal. He will be waiting at " + (s ? s->name : std::string("his meeting site")) + " TOMORROW EVENING (" + fmtShort(g.day + 1) + ").";
    o.stakes = "The meeting is already in your Planner (marked MEET*). Put a Surveillance detection route in the afternoon before it.\n"
               "IF YOU GO: your chief's and Centre's opinion of you rise, and whatever is wrong is dealt with.\n"
               "IF YOU MISS IT: both opinions fall, and he may be lost (arrested, or gone for good).";
    if (o.ref2 == 0) {
        Roll& x = newRoll(p);
        x.frames = FRAMES; x.value = clampf(p.tru[A_ACCESS] * 0.9f + 25, 30, 100); x.state = R_AGENT;
        p.held.push_back(x.id);
    }
    g.ops.push_back(o);
    alert("*** EMERGENCY SIGNAL from " + p.codename + ": he must meet you TOMORROW EVENING. It is in your Planner.");
    cable("Rezidentura duty officer", "EMERGENCY SIGNAL: " + p.codename, gx(&p, o.brief + "\n\nWhy he needs the meeting you will learn only when you see him.\n\n" + o.stakes));
    attention = true;
}

// ============================================================================ AT STAKE
std::vector<Sim::Stake> Sim::stakes() {
    std::vector<Stake> v;
    if (g.phase != PH_PLAY || training()) return v;
    auto days = [&](int due) { return std::max(0, due - g.day); };
    for (auto& o : g.ops) {
        if (o.state == OPS_ACTIVE && o.kind == OP_CRASH) {
            Person* p = person(o.ref);
            v.push_back({"Emergency meeting: " + (p ? p->codename : std::string("agent")), "Tomorrow evening, already in the Planner. Miss it and he may be lost.", days(o.due), 2, "Planner"});
        } else if (o.state == OPS_ACTIVE) {
            auto st = opStages(o);
            int done = 0;
            for (auto& s : st) if (s.second) done++;
            std::string next;
            for (auto& s : st) if (!s.second) { next = s.first; break; }
            v.push_back({"Operation " + o.name + ": " + o.title, fstr("Stage %d of %d.", done, (int)st.size()) + (next.empty() ? "" : " Next: " + next + ".") + " Success: bonus and a large rise in standing. Failure: a large fall.",
                         days(o.due), days(o.due) <= 7 ? 2 : 1, "Station"});
        } else if (o.state == OPS_OFFERED) {
            v.push_back({"Operation " + o.name + " offered: " + o.title, "Answer the decision on your desk: take it on or decline.", -1, 1, ""});
        }
    }
    for (auto& q : g.reqs) {
        if (q.closed || q.due < 0) continue;
        bool flash = q.title.rfind("FLASH", 0) == 0;
        if (flash) continue;                               // shown with its operation
        v.push_back({"Requirement No. " + std::to_string(q.id) + ": " + q.title, fstr("Progress %d of %d. Missed: Centre's opinion of you falls.", (int)q.progress, (int)q.need),
                     days(q.due), days(q.due) <= 5 ? 2 : days(q.due) <= 14 ? 1 : 0, "Centre"});
    }
    // the coming monthly review
    {
        float score = 0, par = 0;
        reviewScore(score, par);
        Date d = dateOf(g.day);
        int left = 0;
        for (int dd = g.day + 1; dateOf(dd).d != 1; dd++) left++;
        left++;
        float frac = clampf((30 - left) / 30.f, 0.15f, 1.f);   // judged against what is due by now, not by the 1st
        float delta = (score - par * frac) / 3.f;
        const char* verdict = delta >= 3 ? "good" : delta >= 0 ? "satisfactory" : delta > -3 ? "below what is expected" : "unsatisfactory";
        std::string how = score >= par ? "You have already done what the month requires." :
                          fstr("%d points so far; about %d more needed by the 1st. A new contact is worth 3, film sent to Centre 2, a meeting held 1.5.", (int)std::floor(std::max(0.f, score)), (int)std::ceil(par - score));
        if (g.overdueDays > 0) how += " Reports in arrears are costing you points: clear them.";
        if (g.cover < 40) how += " Neglected cover duties are costing you points.";
        (void)d;
        v.push_back({std::string("Monthly review by ") + (T().role == 3 ? "the Department" : "the Rezident") + ": heading for '" + verdict + "'", how, left, delta < -3 ? 2 : delta < 0 ? 1 : 0, "Checklist"});
    }
    if (!g.illegal) {
        if (g.standRez < 20) v.push_back({"Your chief is close to asking for your recall", "His opinion is at the bottom of the scale. One more bad month or failure and you are sent home.", -1, 2, "Station"});
        else if (g.standRez < 35) v.push_back({"Your chief's opinion of you is poor", "If it keeps falling you will be warned, then recalled. A good monthly review or a successful operation lifts it.", -1, 1, "Station"});
    }
    if (g.krEst >= 45)
        v.push_back({g.krEst >= 68 ? "You are under close surveillance" : "You are under regular surveillance",
                     "If you are caught in the act with an agent, you are expelled and the posting ends. Run a detection route before every act, or lie low (cover duties, no acts) for a week or two.", -1, g.krEst >= 68 ? 2 : 1, "Surveillance"});
    if (g.paperwork > 8) v.push_back({"Reports in arrears", fstr("%.0f hours owed. This counts against you at the monthly review. A block of paperwork clears about 4.5 hours.", std::ceil(g.paperwork)), -1, 1, "Planner"});
    if (g.cover < 40) v.push_back({"Your diplomatic cover is thin", "The Embassy complains and the watchers take more interest. Give a few blocks to Cover duties.", -1, 1, "Planner"});
    if (g.fatigue > 70) v.push_back({"You are exhausted", "Above 70 you miss most surveillance; at 92 you fall ill. Rest before your next act.", -1, 2, "Planner"});
    if (g.postEnd > 0 && g.postEnd - g.day <= 60 && g.postEnd > g.day)
        v.push_back({"Your tour ends soon", "The tour is graded on material, requirements, recruitments and losses. It decides promotion and your next posting.", days(g.postEnd), 0, "Results"});
    if (Officer* rv = rival())
        v.push_back({"Your rival: " + rv->title() + fstr(" (influence with the Rezident %d of 100)", (int)std::lround(g.rivalPull)),
                     fstr("At 100 he is put over you; at 0 he is sent home. You have turned %d of his moves against him (4 wins the rivalry).", g.rivalWins), -1,
                     g.rivalPull >= 70 ? 2 : 1, "Station"});
    {
        int have = 0, need = 0;
        if (g.ambState == 0 && ambitionProgress(have, need))
            v.push_back({"Your ambition: " + ambitionName(g.ambition),
                         g.ambition == 4 ? ambitionText(g.ambition) + " So far: " + (have == 0 ? "no agent lost." : "an agent lost.")
                                         : ambitionText(g.ambition) + fstr(" Progress: %d of %d.", std::max(0, have), need) + " Achieved: Centre +6, chief +3.",
                         g.postEnd > g.day ? days(g.postEnd) : -1, 0, "Results"});
    }
    if (g.inspectDay >= 0)
        v.push_back({"Inspection from Centre", "He checks: reports up to date, agents paid, cover, cables read, no over-used sites in use, accounts. Each fault costs standing; three is a reprimand.",
                     days(g.inspectDay), days(g.inspectDay) <= 2 ? 2 : 1, "Checklist"});
    std::stable_sort(v.begin(), v.end(), [](const Stake& a, const Stake& b) {
        if (a.level != b.level) return a.level > b.level;
        int da = a.days < 0 ? 9999 : a.days, db = b.days < 0 ? 9999 : b.days;
        return da < db;
    });
    return v;
}
