// sim_more.cpp - the last act and the long memory of a career:
//   August 1991 as a decision of your own; the traces a traitor at the station leaves, and what you do about them;
//   a stranger at the Embassy gate; trouble in an agent's family; the agents you left behind, who go on living;
//   the newspaper's special editions; the timeline of a career; and the crises that set Centre's first priority.
#include "sim.h"

static std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
static bool has(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }
static bool german(int theatre) { return theatre == TH_VIENNA || theatre == TH_BERLIN1 || theatre == TH_BONN || theatre == TH_BERLIN2; }

// ============================================================================ the timeline
void Sim::moment(int kind, const std::string& text) {
    if (training() || g.scenario) return;
    for (auto& m : g.moments) if (m.day == g.day && m.text == text) return;
    Moment m; m.day = g.day; m.kind = kind; m.text = text;
    g.moments.push_back(m);
}

/** Read yesterday's cables and reports for the things a career is remembered by. */
void Sim::momentsDawn() {
    if (g.momCable > (int)g.cables.size()) g.momCable = 0;
    for (size_t i = (size_t)g.momCable; i < g.cables.size(); i++) {
        const Cable& c = g.cables[i];
        if (c.subject == "Promotion") moment(MO_PROMOTION, "Promoted " + std::string(RANK[std::max(0, std::min(4, g.rank))]));
        else if (c.subject.rfind("Decoration: ", 0) == 0) moment(MO_DECORATION, "Decorated: " + c.subject.substr(12));
        else if (c.subject.rfind("Arrest of ", 0) == 0) moment(MO_ARREST, c.subject);
        else if (c.subject.rfind("Line N: the arrest", 0) == 0) moment(MO_ARREST, c.subject);
        else if (c.subject.rfind("Operation ", 0) == 0 && (c.subject.find("COMPLETED") != std::string::npos || c.subject.find("FAILED") != std::string::npos)) moment(MO_OTHER, c.subject);
        else if (c.subject.rfind("Centre's line: ", 0) == 0 || c.subject.rfind("Crisis: ", 0) == 0) moment(MO_HISTORY, c.subject);
    }
    g.momCable = (int)g.cables.size();
    auto it = g.reports.find(g.day - 1);
    if (it != g.reports.end())
        for (auto& l : it->second) {
            size_t k = l.find("has agreed to co-operate");
            if (k == std::string::npos) continue;
            for (auto& p : g.persons)
                if (p.stage == AGENT && l.find(p.name) != std::string::npos) { moment(MO_RECRUIT, "Recruited " + p.name + (p.codename.empty() ? "" : " (" + p.codename + ")") + ", " + p.job); break; }
        }
}

std::string Sim::careerTimeline() const {
    std::string sb = "THE CAREER OF " + upper(g.officer.empty() ? std::string("THE OFFICER") : std::string(RANK[std::max(0, std::min(4, g.rank))]) + " " + g.officer) + "\n\n";
    static const char* const MARK[] = {"POSTING", "DECORATED", "RECRUITED", "ARRESTED", "EXPELLED", "HISTORY", "PROMOTED", "EVENT"};
    int year = -1;
    for (auto& m : g.moments) {
        Date d = dateOf(m.day);
        if (d.y != year) { year = d.y; sb += fstr("\n%d\n", year); }
        sb += "  " + pad(fmtShort(m.day), 11) + pad(MARK[std::max(0, std::min(7, m.kind))], 11) + m.text + "\n";
    }
    if (!g.record.empty()) {
        sb += "\nTHE POSTINGS\n";
        for (auto& r : g.record)
            sb += "  " + std::string(THEATRES[r.theatre].city) + " " + fmtShort(r.startDay) + " to " + fmtShort(r.endDay) + ": " + r.verdict
                  + fstr(". Recruited %d, left %d agents, %d arrested.", r.recruited, r.agentsAtEnd, r.arrested) + (r.award.empty() ? "" : " " + r.award + ".") + "\n";
    }
    if (!g.awards.empty()) { sb += "\nDECORATIONS\n"; for (auto& a : g.awards) sb += "  " + a + "\n"; }
    if (!g.alumni.empty()) {
        sb += "\nAGENTS LEFT BEHIND\n";
        static const char* const FATE[] = {"in place", "arrested", "went over to the other side", "asked for you by name", "retired in peace"};
        for (auto& a : g.alumni)
            sb += "  " + (a.codename.empty() ? a.name : a.codename + " (" + a.name + ")") + ", " + a.job + ", " + a.city + ": " + FATE[std::max(0, std::min(4, a.fate))]
                  + (a.fateDay >= 0 ? " (" + fmtShort(a.fateDay) + ")" : "") + "\n";
    }
    if (g.phase == PH_OVER) sb += "\n" + g.overTitle + "\n";
    return sb;
}

// ============================================================================ special editions
void Sim::extra(const std::string& enHead, const std::string& enBody, const std::string& deHead, const std::string& deBody) {
    if (training() || g.scenario) return;
    bool de = german(g.theatre);
    g.extraDay = g.day;
    g.extraHead = de ? deHead : enHead;
    g.extraBody = de ? deBody : enBody;
}

// ============================================================================ crises that set the priority
namespace {
struct ShockT { int y, m, d, sector, days; const char* title; const char* text; };
const ShockT SHOCKS[] = {
    {1968, 9, 2, POLITICAL, 120, "Crisis: after Prague",
     "Since the entry of the allied forces into Czechoslovakia, the Western parties of the left are in disarray and some of our oldest friends have broken with us in public. "
     "Centre requires, first of all, to know who on the left stands where, and which of them can still be talked to. Political reporting counts for more until the New Year.\n\nCENTRE"},
    {1979, 12, 28, MILITARY, 150, "Crisis: Afghanistan",
     "The adversary's response to the events in Afghanistan will be military as well as political. Centre requires everything on American and NATO deployments, alerts and plans in the region. "
     "Military material counts for more until the summer. Expect the police to be less patient with us than they were.\n\nCENTRE"},
    {1980, 9, 1, POLITICAL, 180, "Crisis: Poland",
     "The agreement at Gdansk has created an organisation outside the Party's control in a fraternal country. Centre requires to know what the adversary's governments, unions and churches are doing for it, "
     "and with what money. Political reporting counts for more until the spring.\n\nCENTRE"},
    {1983, 9, 2, MILITARY, 90, "Crisis: the Korean airliner",
     "The adversary will use the loss of the Korean airliner to harden opinion against us and to hurry the deployment of the new missiles. "
     "Centre requires anything on military preparations at once. The police and the press will be hostile for some weeks: reduce acts that can wait.\n\nCENTRE"},
    {1983, 11, 8, MILITARY, 60, "Crisis: the NATO exercise",
     "NATO's command-post exercise rehearses the release of nuclear weapons. Centre cannot exclude that it is cover for the real thing. "
     "Every indicator counts: lights burning late in ministries, blood donations, leave cancelled. Military material comes first until the New Year.\n\nCENTRE"},
    {1986, 4, 29, SCITECH, 120, "Crisis: Chernobyl",
     "The accident at the power station is being used against us everywhere. Centre requires what the adversary's scientists actually know and measure, which is not what the newspapers print, "
     "and anything on reactor safety technology that can be had. Scientific and technical material counts for more until the autumn.\n\nCENTRE"},
    {1989, 11, 10, POLITICAL, 150, "Crisis: the frontier is open",
     "The crossing points in Berlin are open. Centre requires, above everything, to know what the adversary's governments intend for Germany and for the alliance, and how fast. "
     "Political reporting counts for more until the spring. Nobody here knows what the police will do next; neither, perhaps, do they.\n\nCENTRE"},
};
const int N_SHOCK = (int)(sizeof(SHOCKS) / sizeof(SHOCKS[0]));
}

void Sim::shockDawn() {
    if (training() || g.scenario || g.illegal) return;
    for (int i = 0; i < N_SHOCK; i++) {
        if (g.shocksDone & (1 << i)) continue;
        int d = dayOf(SHOCKS[i].y, SHOCKS[i].m, SHOCKS[i].d);
        if (g.day < d || g.day > d + 20 || g.day < g.postStart) continue;
        g.shocksDone |= 1 << i;
        g.shockSector = SHOCKS[i].sector;
        g.shockUntil = g.day + SHOCKS[i].days;
        g.you.heat = clampf(g.you.heat + 2, 0, 100);
        cable("Centre", SHOCKS[i].title, SHOCKS[i].text);
    }
}

// ============================================================================ August 1991
bool Sim::coupStart(const std::string& eval, const std::string& fate, int how) {
    (void)fate;
    if (training() || g.scenario || g.coupChoice >= 0 || g.agency == 2) return false;
    if (g.world && dateOf(g.worldEnd).y < 1991) return false;
    g.coupText = std::string(how == END_TOUR ? "1" : "0") + eval;
    g.decisions.clear();
    addDecision(DK_COUP, 0, "Monday, 19 August 1991",
        std::string(how == END_TOUR ? "You came home in July, and are between postings." : "You have been home for some time, at a desk.")
        + " At six in the morning the radio plays Swan Lake. At seven it reads a statement: the President is ill, and a State Committee for the State of Emergency has taken power. "
        "The Chairman of your own Committee is one of its members. There are tanks on the Garden Ring.\n\n"
        "By noon the President of Russia is on a tank outside the White House calling it a coup, and crowds are building barricades round him. "
        "At Yasenevo the First Chief Directorate has had no orders. Your telephone rings: a colonel from the Chairman's secretariat wants reliable officers to put their names to a list.\n\n"
        "This is the last decision of your career.",
        {"Sit it out at Yasenevo, as the Directorate does", "Put your name on the Committee's list", "Go to the White House and stand with the crowd", "Burn your agents' files, and wait"});
    return true;
}

void Sim::coupDecide(const Decision& d, int option) {
    (void)d;
    if (g.coupText.empty()) return;
    g.coupChoice = option;
    bool home = g.coupText[0] == '1';
    std::string eval = g.coupText.substr(1);
    float avg = 0;
    for (auto& x : g.record) avg += x.score;
    if (!g.record.empty()) avg /= g.record.size();
    std::string head = eval + "\n------------------------------------------------------------\nMOSCOW, AUGUST 1991\n\n";
    if (option == 0) {
        std::string fate = g.rank >= 4 ? "You kept your general's stars through the reorganisation. When the First Chief Directorate became a service of its own in December, you were given a department of it. The files you spent twenty years filling moved with you, three floors up."
            : (g.rank == 3 && avg >= 45) ? "You were kept on. In the new service the colonels who had run agents were worth more than the generals who had run meetings."
            : "In the reductions of 1992 you were retired with the pension of your rank and a certificate. A bank in the Arbat took you on to look after what it called its security. The work was familiar.";
        moment(MO_HISTORY, "August 1991: sat out the three days at Yasenevo");
        finishCareer("MOSCOW, AUGUST 1991", head + std::string(home ? "You came home in July." : "You had been home for some time, at a desk.") +
            " You went to Yasenevo, sat at your desk, and waited with everyone else. Nobody gave an order and nobody asked for one. "
            "By the 22nd the Chairman was under arrest, and a crane was lifting the statue from its plinth in the square under the windows where you had reported for duty as a lieutenant.\n\n"
            "In October the First Chief Directorate was detached from the Committee. In December the state you had served ceased to exist; "
            "your agents, those who were left, went on servicing their dead drops for a country that was no longer there.\n\n" + fate);
    } else if (option == 1) {
        moment(MO_HISTORY, "August 1991: signed the State Committee's list");
        finishCareer("THE STATE COMMITTEE", head +
            "You put your name on the list. For two days you sat in an office at the Lubyanka with a telephone that did not ring, waiting for orders to do something nobody would say aloud. "
            "On the third day the tanks went back to their barracks and the Committee's members to their dachas, and from there to Matrosskaya Tishina.\n\n"
            "The list was found in the first week of September. "
            + std::string(g.rank >= 4 ? "A general's name on it was a matter for the procurator. You were dismissed, questioned for a winter, and amnestied with the others in 1994. "
                                      : "You were dismissed from the service \"in connection with the events of August\", without the pension of your rank. ")
            + "You wrote a book about the West's war on the Soviet Union. A small publisher printed two thousand copies, and some of them were sold.");
    } else if (option == 2) {
        moment(MO_HISTORY, "August 1991: stood at the White House");
        finishCareer("THE WHITE HOUSE", head +
            "You took off your tie, left your service card in the desk, and walked to the White House. You spent two nights there among students, veterans and pensioners, "
            "carrying iron bars to the barricade and listening to rumours on a transistor radio. Somebody recognised you, or thought he did, and said nothing.\n\n"
            "In September the new men needed officers whose names were not on the Committee's list. "
            + std::string(g.rank >= 3 ? "You were given a commission to go through the files of the First Chief Directorate and decide who would stay. "
                                      : "You were promoted, the only promotion in your department that autumn. ")
            + "Some of the men you had served with never spoke to you again. Some of the agents you had run were looked after better than they would otherwise have been, because you were there to ask.");
    } else {
        int saved = 0;
        for (auto& a : g.alumni) if (a.fate == 0) { a.fate = 4; a.fateDay = g.day; saved++; }
        moment(MO_HISTORY, "August 1991: burned the files of your agents");
        finishCareer("THE FILES BURNED", head +
            fstr("You went to the registry on the evening of the 19th, signed out the working files of the agents you had run, and burned them in the stove of the boiler room with a duty sergeant who asked no questions. ")
            + (saved ? fstr("There were %d names. ", saved) : std::string())
            + "Whatever happened next, nobody was going to sell them.\n\n"
            "When the new men came for the archives in September they found the registers and the ash. There was an inquiry, which concluded that the files had been destroyed \"in accordance with standing orders on the protection of sources in an emergency\". "
            "You were retired at the end of the year, quietly, with the pension of your rank.\n\n"
            "In the nineties other officers' agents were named in books, in courts and in the Western press. None of yours ever was.");
    }
}

// ============================================================================ the traitor's traces
void Sim::moleDawn() {
    if (training() || g.scenario || g.illegal || g.phase != PH_PLAY) return;
    // a test set for a suspect: did the watchers come to the drop that only he knew about?
    if (g.moleTipDay >= 0 && g.day >= g.moleTipDay) {
        g.moleTipDay = -1;
        Officer* o = officer(g.moleSuspect);
        Site* s = site(g.moleTipSite);
        std::string where = s ? s->name : std::string("the drop");
        if (o && !o->gone && o->mole && o->moleDay <= g.day) {
            o->gone = true;
            o->file.push_back(pad(fmtShort(g.day), 11) + "RECALLED AND ARRESTED. A drop known to him alone was watched within the week.");
            for (auto& p : g.persons) if (p.live() && p.handler == o->id) { p.handler = 0; p.pitchAuth = false; if (p.stage == AGENT) schedule(p); }
            if (s) s->burned = true;
            g.you.heat = std::max(8.f, g.you.heat - 8);
            g.standCentre = clampf(g.standCentre + 5, 0, 100);
            g.awards.push_back(fstr("%d  Commended by the Chairman for the exposure of a traitor (", dateOf(g.day).y) + T().city + ")");
            moment(MO_OTHER, "Exposed a traitor at the station: " + o->title());
            cable("Directorate K", "The test", "Countersurveillance watched " + where + ", which you had mentioned to " + o->title() + " and to nobody else. "
                  "On the sixth day a car of the local service parked across the road from it for the whole afternoon, and a man walked past it four times.\n\n"
                  + o->title() + " was recalled on a pretext and arrested at the airport in Moscow. He has begun to talk. The cases he knew of are marked on the Contacts screen.\n\nDIRECTORATE K");
        } else {
            g.paperwork += 1;
            cable("Directorate K", "The test", "Countersurveillance watched " + where + " for two weeks. Nobody came near it but a dog and a postman. "
                  + std::string(o ? o->title() : std::string("Your colleague")) + " did not pass it on, or was too careful to.\n\nDIRECTORATE K");
        }
        g.moleSuspect = -1; g.moleTipSite = -1;
    }
    if (g.moleNext < 0) { g.moleNext = g.day + 60 + r().n(90); return; }
    if (g.day < g.moleNext) return;
    g.moleNext = g.day + 90 + r().n(120);
    for (auto& d : g.decisions) if (d.kind == DK_MOLE) return;
    if (g.moleTipDay >= 0) return;
    Officer* mole = nullptr;
    for (auto& o : g.officers) if (!o.gone && o.mole && o.moleDay <= g.day && o.role != ROLE_REZIDENT) mole = &o;
    if (!mole && !pct(25)) return;                          // now and then the signs mean nothing
    // the trace: an agent or a site that went wrong, which several officers knew of
    std::string sign;
    std::vector<int> who;
    for (auto& p : g.persons) {
        if (p.stage != AGENT && p.stage != ARRESTED) continue;
        if (p.stage == AGENT && p.suspicion < 45) continue;
        if (mole && !has(p.witting, mole->id) && p.handler != mole->id) continue;
        sign = p.stage == ARRESTED ? p.label() + " was arrested within weeks of his case being discussed at the station." :
               p.label() + " says his security officer has started asking about his lunches, a week after you briefed the station on him.";
        who = p.witting;
        if (p.handler > 0) who.push_back(p.handler);
        break;
    }
    if (sign.empty())
        for (auto& s : g.sites) {
            if (!s.burned || s.retired) continue;
            if (mole && !has(s.witting, mole->id)) continue;
            sign = "the dead drop at " + s.name + " was watched the first time it was used after you told the station about it.";
            sign[0] = (char)toupper((unsigned char)sign[0]);
            who = s.witting;
            break;
        }
    if (sign.empty()) return;
    std::vector<Officer*> cand;
    for (int id : who) if (Officer* o = officer(id)) if (!o->gone && o->role != ROLE_REZIDENT && std::find(cand.begin(), cand.end(), o) == cand.end()) cand.push_back(o);
    if (mole && std::find(cand.begin(), cand.end(), mole) == cand.end()) cand.push_back(mole);
    if (cand.empty()) for (auto& o : g.officers) if (!o.gone && o.role != ROLE_REZIDENT) cand.push_back(&o);
    if (cand.empty()) return;
    Officer* sus = (mole && pct(60)) ? mole : cand[(size_t)r().n((int)cand.size())];
    g.moleSuspect = sus->id;
    addDecision(DK_MOLE, sus->id, "Something wrong at the station",
        sign + "\n\nIt could be bad luck, the adversary's patience, or a careless agent. It could be somebody at the station. Going through who knew what, "
        "one name keeps coming back: " + sus->title() + ".\n\n"
        "Report it, and Directorate K will turn his life inside out, and yours if you are wrong. Test him, and you will know in two weeks, if he takes the bait. Or say nothing, and keep your cases away from him.",
        {"Report your suspicion of " + sus->title() + " to Directorate K", "Test him: mention a drop to him alone, and have it watched", "Say nothing, and keep him away from your cases"});
}

void Sim::moleDecide(const Decision& d, int option) {
    Officer* o = officer(d.ref);
    if (!o || o->gone) return;
    if (option == 0) {
        if (o->mole && o->moleDay <= g.day) {
            o->gone = true;
            o->file.push_back(pad(fmtShort(g.day), 11) + "RECALLED AND ARRESTED on your report. Directorate K confirms he worked for the adversary.");
            for (auto& p : g.persons) if (p.live() && p.handler == o->id) { p.handler = 0; p.pitchAuth = false; if (p.stage == AGENT) schedule(p); }
            g.standCentre = clampf(g.standCentre + 4, 0, 100);
            g.you.heat = std::max(8.f, g.you.heat - 6);
            moment(MO_OTHER, "Reported a traitor at the station: " + o->title());
            cable("Directorate K", "Your report", o->title() + " was recalled for consultations and did not come back. He confessed on the second day. Directorate K thanks you for your vigilance.\n\nDIRECTORATE K");
        } else {
            o->diligence = std::max(20.f, o->diligence - 15);
            o->friendship = std::max(0.f, o->friendship - 40);
            o->file.push_back(pad(fmtShort(g.day), 11) + "Reported by you as a possible traitor. Cleared by Directorate K. He knows who reported him.");
            g.standRez = clampf(g.standRez - 6, 0, 100);
            g.standCentre = clampf(g.standCentre - 2, 0, 100);
            cable("Directorate K", "Your report", "Directorate K has looked at " + o->title() + " for six weeks, and found nothing. The inquiry is closed. He has been told it was routine. He does not believe it.\n\nDIRECTORATE K");
        }
        g.moleSuspect = -1;
    } else if (option == 1) {
        Site* drop = nullptr;
        for (auto& s : g.sites) if (s.type == ST_DROP && !s.burned && !s.retired && s.witting.empty()) { drop = &s; break; }
        if (!drop) for (auto& s : g.sites) if (s.type == ST_DROP && !s.burned && !s.retired) { drop = &s; break; }
        g.moleTipSite = drop ? drop->id : -1;
        g.moleTipDay = g.day + 14;
        g.paperwork += 2;
        say("  THE TEST. Over coffee you mentioned to " + o->title() + " that a package would go into " + (drop ? drop->name : std::string("a drop in the old town")) + " next week. Countersurveillance is watching it.");
    } else {
        for (auto& p : g.persons) {
            if (p.handler == o->id && p.live()) { p.handler = 0; if (p.stage == AGENT) schedule(p); }
        }
        if (o->mole) o->cautious = true;
        o->friendship = std::max(0.f, o->friendship - 10);
        g.standRez = clampf(g.standRez - 1, 0, 100);
        g.moleSuspect = -1;
        say("  You took your cases back from " + o->title() + " one by one, with a reason each time. He noticed.");
    }
}

// ============================================================================ the stranger at the gate
void Sim::gateDawn() {
    if (training() || g.scenario || g.illegal || g.phase != PH_PLAY) return;
    if (g.gateNext < 0) { g.gateNext = g.day + 90 + r().n(200); return; }
    if (g.day < g.gateNext) return;
    g.gateNext = g.day + 200 + r().n(250);
    for (auto& d : g.decisions) if (d.kind == DK_GATE) return;
    int kind = pct(40) ? 0 : pct(58) ? 1 : 2;                 // genuine, a provocation, a crank
    bool clear = pct(65);                                     // whether what he shows you tells the truth about him
    int look = clear ? kind : (kind + 1 + r().n(2)) % 3;
    static const char* const LOOK[3] = {
        "He is sweating in spite of the cold, keeps his back to the street, and has brought a briefcase of papers with routing stamps and initials in the margins: internal papers, not copies. "
        "He says he works in a ministry and will not give his name to the guard.",
        "He is calm, polite, and talks about money in the first minute. His papers are clean photocopies with the classification marks very clear. "
        "He says he has more, much more, and that he must have an answer today.",
        "He has a typed plan, forty pages with diagrams in green ink, to end the arms race by a method only he understands. He says he has worked at a defence factory, and has a pass to prove it, out of date."};
    std::string guard = T().friends ? "the guard at the Representation" : "the militiaman at the Embassy gate";
    addDecision(DK_GATE, kind, "A man at the gate",
        "A man has walked past the local police post and asked " + guard + " to see \"somebody responsible\". The duty officer has put him in the waiting room by the consular entrance and sent for you.\n\n"
        + std::string(LOOK[look]) + "\n\nThe police across the road will have photographed him going in. Whatever you do, you must do it in the next few minutes.",
        {"Take him in and question him", "Give him a time and a place outside, and send him away", "Turn him away: the police are watching the gate"});
}

void Sim::gateDecide(const Decision& d, int option) {
    if (option == 0) { vetStart(d.ref); return; }          // taken in: questioned first (sim_fun2.cpp), then decided
    gateOutcome(d.ref, option, false);
}

/** What came of the man at the gate. option: 0 taken on, 1 a meeting outside, 2 sent away. */
void Sim::gateOutcome(int kind, int option, bool questioned) {
    (void)questioned;
    std::string res;
    auto takeOn = [&](bool genuine) {
        Person np = makeSpy(genuine ? 0.f : 1.f);
        np.walkIn = true;
        np.rapport = 30; np.commitment = genuine ? 60.f : 55.f; np.stage = DEVELOPING; np.meetings = 1;
        file(np, "WALK-IN AT THE GATE. " + np.job + ", " + np.employer + ".");
        int id = np.id;
        std::string who = np.name + ", " + np.job + ", " + np.employer;
        g.totSpotted++; g.mSpotted++;
        g.persons.push_back(np);
        if (Person* p = person(id)) {
            Roll& x = newRoll(*p);
            x.frames = FRAMES; x.genuine = true;
            x.value = genuine ? rnd(65, 90) : rnd(45, 62);
            x.state = R_YOU;
        }
        return who;
    };
    if (option == 0) {
        g.fatigue = clampf(g.fatigue + 5, 0, 100);
        if (kind == 0) {
            std::string who = takeOn(true);
            g.standCentre = clampf(g.standCentre + 2, 0, 100);
            res = "You heard him out for forty minutes. He is " + who + ", and what he left with you is in the safe. He went out by the garage in the boot of a car. He is in the card index; Centre will want him traced.";
            moment(MO_OTHER, "A walk-in at the gate: " + who);
        } else if (kind == 1) {
            heat(10);
            g.standRez = clampf(g.standRez - 4, 0, 100);
            takeOn(false);
            res = "He talked, you listened, and you took his papers. As he left, a photographer was waiting on the pavement. The papers, Line KR thinks, were written for you to take.";
            extra("EMBASSY SPY TRAP?", "A man seen leaving the Soviet Embassy yesterday afternoon told reporters he had been \"offered money for secrets\" by an official there. The Foreign Office said it was looking into the matter.",
                  "SPIONAGE IN DER BOTSCHAFT?", "Ein Mann, der gestern Nachmittag die sowjetische Botschaft verließ, erklärte Reportern, man habe ihm dort Geld für Geheimnisse angeboten. Das Außenministerium prüft den Vorgang.");
        } else res = "You heard him out for an hour, which was fifty minutes too long, and showed him out by the front door with his plan. The duty officer has written it up for the file of eccentrics.";
    } else if (option == 1) {
        if (kind == 0) {
            if (pct(70)) { std::string who = takeOn(true); res = "He came to the meeting, on time, alone, and clean. He is " + who + ". He is in the card index."; moment(MO_OTHER, "A walk-in at the gate: " + who); }
            else res = "He did not come to the meeting, or to the second one. A man who has decided to do it once may not decide twice.";
        } else if (kind == 1) { heat(6); res = "He came to the meeting, and so did a car of the local service, which parked across the road and stayed. You walked on past him."; }
        else res = "He came to the meeting with a second copy of his plan, for Comrade Brezhnev personally. You promised to send it.";
    } else {
        if (kind == 0) { res = "He went away. You will not know what he had to offer, unless the other side finds out first."; if (pct(40)) pend(g.day + 90 + r().n(200), P_LOSTOFFER, 0, 0); }
        else if (kind == 1) { g.standRez = clampf(g.standRez + 2, 0, 100); res = "He went away. The next morning a newspaper reported that a man had been \"turned away by the Russians\" and seemed disappointed about it. The Rezident says you did right."; }
        else res = "He went away, with his plan.";
    }
    say("  THE MAN AT THE GATE. " + res);
}

// ============================================================================ an agent's family
void Sim::agFamDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY) return;
    if (g.famNext < 0) { g.famNext = g.day + 60 + r().n(120); return; }
    if (g.day < g.famNext) return;
    g.famNext = g.day + 100 + r().n(140);
    for (auto& d : g.decisions) if (d.kind == DK_AGFAM) return;
    std::vector<Person*> v;
    for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0 && p.age >= 26) v.push_back(&p);
    if (v.empty()) return;
    Person& p = *v[(size_t)r().n((int)v.size())];
    int k = r().n(3);
    Person* keep = subj; subj = &p;
    std::string spouse = p.female ? "husband" : "wife";
    if (k == 0)
        addDecision(DK_AGFAM, p.id * 4 + 0, "Trouble at home: " + p.label(),
            gx(&p, p.label() + "'s " + spouse + " has found what he keeps in the lining of the suitcase: the camera, and money he cannot explain. "
            "There was a scene. He says she has promised to say nothing, for now, and that he does not know what \"for now\" means.\n\n"
            "A spouse who knows can be the best protection an agent has, or the end of him."),
            {"Meet the " + spouse + " with him, and bring her into the secret", "Tell him to deny it, and move everything elsewhere", "Pay for a holiday for the two of them, and give it time"});
    else if (k == 1)
        addDecision(DK_AGFAM, p.id * 4 + 1, "Trouble at home: " + p.label(),
            gx(&p, p.label() + "'s son has been arrested in a fight outside a bar, with something in his pocket he should not have had. "
            "The police have been to the house once. They may come again with a warrant, and a search for one thing finds others.\n\n"
            "He is frightened, for the boy and for himself."),
            {"Pay for a good lawyer, through a friend of a friend", "Have him clear the house of everything tonight", "Suspend the meetings until it is over"});
    else
        addDecision(DK_AGFAM, p.id * 4 + 2, "Trouble at home: " + p.label(),
            gx(&p, p.label() + "'s " + spouse + " has left him and wants a divorce, and half of everything. Her lawyer has asked, in writing, where the money in the second bank account came from.\n\n"
            "The court will want an answer, and so, if it is the wrong one, will his security officer."),
            {"Give him a story for the money, and the papers to back it", "Pay her off quickly, before it reaches court", "Stop paying him until it is settled"});
    subj = keep;
}

void Sim::agFamDecide(const Decision& d, int option) {
    Person* pp = person(d.ref / 4);
    if (!pp || pp->stage != AGENT) return;
    Person& p = *pp;
    int k = d.ref % 4;
    int cost = std::max(80, p.salary * 2);
    std::string res;
    bool ctl = controlled(p);
    if (k == 0) {
        if (option == 0) {
            if (pct(70) || ctl) { p.commitment = clampf(p.commitment + 10, 0, 100); p.stress = clampf(p.stress - 15, 0, 100); res = "You met her in a park, with him. She listened, asked one question (whether he would be looked after if anything happened) and you said yes. She is in it now, with him."; file(p, "His spouse is witting, and supports him."); }
            else { p.stress = clampf(p.stress + 25, 0, 100); p.rapport = clampf(p.rapport - 15, 0, 100); res = "She came, looked at you, and walked out of the park. He telephoned the next day to say he needs time. He sounded as though he meant a long time."; }
        } else if (option == 1) {
            if (pct(15) && !ctl) { p.suspicion = clampf(p.suspicion + 35, 0, 100); res = "He denied it. She did not believe him, and in the end she talked to somebody: a friend, who talked to somebody else. His security people have started asking questions."; }
            else { p.stress = clampf(p.stress + 12, 0, 100); res = "He denied it, and moved the camera to his office. She has stopped asking. She has not stopped watching."; }
        } else {
            money(-cost, "a holiday for " + p.label() + " and his family");
            p.stress = clampf(p.stress - 10, 0, 100); p.rapport = clampf(p.rapport + 5, 0, 100);
            res = "Two weeks by the sea. He came back brown, rested, and with his marriage, for the moment, in one piece.";
        }
    } else if (k == 1) {
        if (option == 0) {
            money(-cost, "a lawyer for " + p.label() + "'s son");
            p.commitment = clampf(p.commitment + 8, 0, 100); p.stress = clampf(p.stress - 10, 0, 100);
            if (pct(15) && !ctl) p.suspicion = clampf(p.suspicion + 12, 0, 100);
            res = "The lawyer was good. The boy was let off with a fine, and the police lost interest in the house. " + gx(&p, p.label() + " will not forget who paid for him.");
        } else if (option == 1) {
            p.film = 0; p.camera = false;
            p.stress = clampf(p.stress + 8, 0, 100);
            res = "He cleared the house that night, and the camera and the film went into the river. The police came back with a warrant and found nothing. He will need new equipment.";
        } else {
            p.nextMeet = std::max(p.nextMeet, g.day + 45);
            p.rapport = clampf(p.rapport - 6, 0, 100);
            res = "You told him to stop everything until his son's case is over. He was relieved, and hurt.";
        }
    } else {
        if (option == 0) {
            money(-cost / 2, "papers for " + p.label() + "'s story");
            if (pct(25) && !ctl) { p.suspicion = clampf(p.suspicion + 30, 0, 100); res = "The story (an aunt's legacy, paid in instalments) did not survive her lawyer's first letter. The court has asked for bank records, and somebody at his office has heard about it."; }
            else res = "The story (an aunt's legacy, paid in instalments) held, with the papers to prove it. Her lawyer dropped the question.";
        } else if (option == 1) {
            money(-cost * 2, "the settlement of " + p.label() + "'s divorce");
            p.commitment = clampf(p.commitment + 6, 0, 100); p.stress = clampf(p.stress - 12, 0, 100);
            res = "She took the money and signed. It was expensive, and it was quiet.";
        } else {
            p.rapport = clampf(p.rapport - 15, 0, 100); p.commitment = clampf(p.commitment - 10, 0, 100);
            res = "You stopped his money until the divorce is settled. Nobody can ask where money comes from that does not come. He understands why. He does not like it.";
        }
    }
    Person* keep = subj; subj = &p;
    say("  " + upper(p.label()) + "'S FAMILY. " + gx(&p, res));
    file(p, "Family trouble: " + gx(&p, res));
    subj = keep;
}

// ============================================================================ the agents you left behind
void Sim::alumniLeave() {
    if (training() || g.scenario) return;
    for (auto& p : g.persons) {
        if (p.stage != AGENT) continue;
        Alumnus a;
        a.name = p.name; a.codename = p.codename; a.job = p.job; a.city = T().city;
        a.theatre = g.theatre; a.left = g.day; a.plant = controlled(p); a.female = p.female;
        g.alumni.push_back(a);
    }
}

void Sim::alumniDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY || g.alumni.empty()) return;
    if (g.alNext < 0) { g.alNext = g.day + 120 + r().n(200); return; }
    if (g.day < g.alNext) return;
    g.alNext = g.day + 180 + r().n(260);
    for (auto& d : g.decisions) if (d.kind == DK_ALUMNUS) return;
    std::vector<int> v;
    for (size_t i = 0; i < g.alumni.size(); i++) if (g.alumni[i].fate == 0 && g.day - g.alumni[i].left > 300) v.push_back((int)i);
    if (v.empty()) return;
    int i = v[(size_t)r().n((int)v.size())];
    Alumnus& a = g.alumni[(size_t)i];
    std::string nm = a.codename.empty() ? a.name : a.codename;
    int roll = r().n(100);
    if (a.plant && roll < 45) {
        a.fate = 2; a.fateDay = g.day;
        g.standCentre = clampf(g.standCentre - 2, 0, 100);
        moment(MO_OTHER, nm + " (" + a.city + ") turned out to have been the adversary's all along");
        cable("Centre", "Your former agent " + nm, nm + ", whom you ran in " + a.city + ", has given an interview to a Western newspaper. He says he reported every meeting with you to his own security service from the first day.\n\n"
              "Centre is reviewing everything that came from him, and the conclusions drawn from it. You will be asked for your comments.\n\nCENTRE");
    } else if (roll < 30) {
        a.fate = 1; a.fateDay = g.day;
        moment(MO_ARREST, "Former agent " + nm + " arrested in " + a.city);
        cable("Centre", "Your former agent " + nm, "The newspapers in " + a.city + " report the arrest of " + a.name + ", " + a.job + ", on charges of espionage. You recruited him; your successor was running him.\n\n"
              "Centre does not hold you responsible. Centre asks whether there is anything you knew of him then that should have been passed on.\n\nCENTRE");
        g.paperwork += 2;
    } else if (roll < 42) {
        a.fate = 2; a.fateDay = g.day;
        g.you.heat = clampf(g.you.heat + 5, 0, 100);
        moment(MO_OTHER, "Former agent " + nm + " (" + a.city + ") went over to the other side");
        cable("Centre", "Your former agent " + nm, nm + " has gone to his own security service and told them everything, ten years of it, in exchange for not being prosecuted. "
              "He knew your face, your working name and your habits. Assume they are now in every allied service's files.\n\nCENTRE");
    } else if (roll < 75) {
        a.fate = 3; a.fateDay = g.day;
        addDecision(DK_ALUMNUS, i, "An old agent asks for you",
            gx(nullptr, nm + ", whom you recruited in " + a.city + ", has stopped working. He will not meet his new case officer, will not fill his drops, and has sent a message through the last dead drop: "
            "he will talk to nobody but you, by your own working name.\n\nCentre's department is inclined to let him go. It asks what you think."),
            {"Ask Centre to let you write to him, through the pouch", "Let him go: he belongs to your successor", "Meet him on your leave, in a third country"});
    } else {
        a.fate = 4; a.fateDay = g.day;
        cable("Centre", "Your former agent " + nm, nm + ", whom you ran in " + a.city + ", has been stood down at his own request and given his last payment. He asked Centre to pass on his regards to you, \"if that is allowed\". It is.\n\nCENTRE");
    }
}

void Sim::alumniDecide(const Decision& d, int option) {
    if (d.ref < 0 || d.ref >= (int)g.alumni.size()) return;
    Alumnus& a = g.alumni[(size_t)d.ref];
    std::string nm = a.codename.empty() ? a.name : a.codename;
    std::string res;
    if (option == 0) {
        g.paperwork += 2;
        if (a.plant) { res = "You wrote. He answered, warmly, at length, and with nothing in his answer that could be checked. Centre has filed both letters."; }
        else { g.standCentre = clampf(g.standCentre + 2, 0, 100); a.fate = 0; res = "You wrote to him, two pages, by hand. A month later he was back at work with his new case officer. Centre has noted it."; }
    } else if (option == 1) {
        a.fate = 4;
        res = "He was stood down with a last payment. He did not answer the letter that went with it.";
    } else {
        if (a.plant || pct(15)) { heat(10); g.standCentre = clampf(g.standCentre - 3, 0, 100); res = "You met him in a café in Helsinki. Two men at the next table took a great interest in their newspapers. He was very glad to see you, and you will be in a file in his country for the rest of your life."; }
        else { g.standCentre = clampf(g.standCentre + 3, 0, 100); g.fatigue = clampf(g.fatigue + 8, 0, 100); a.fate = 0; res = "You met him in a café in Helsinki and talked for four hours, about everything but the work. He went home and back to it. Your wife has asked what kind of leave that was."; }
    }
    say("  " + upper(nm) + ". " + res);
}

// ============================================================================ each morning
void Sim::moreDawn() {
    momentsDawn();
    shockDawn();
    moleDawn();
    gateDawn();
    agFamDawn();
    alumniDawn();
    life2Dawn();
    life3Dawn();
    engageDawn();
}
