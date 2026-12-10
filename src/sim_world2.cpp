// sim_world2.cpp - a career inside a shared world. Other players act on it through the server, as events:
//   COVER day mask quality owner     a counter-intelligence player's team is on you in those blocks of that day
//   STAKE siteId owner               they are waiting at one of your sites
//   INVESTIGATE personId points who  an investigation is opened into somebody you meet
//   EXPEL owner                      you are declared persona non grata
//   PITCH id owner text              somebody of the other side asks you to work for them (a decision)
//   TARGET key name job employer sector access      a man every officer in the city has been told of
//   TAKEN key                        somebody else has recruited him
//   MONEY amount text                money from your other employers
//   RECALL text                      your own side has found you out
//   STANDING delta text              your chief's opinion of you, changed by something another player did
//   CABLE from subject text          a cable
// And in the other direction: what a team saw of you is written to g.ciSeen, your answers to g.extAnswers, and
// the server reads both when it next holds your career.
#include "sim.h"

std::vector<std::string> net_split_bar(const std::string& s);
static std::vector<uint8_t> unbase64str(const std::string& s) {
    static const char* B = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int T[256];
    for (int& x : T) x = -1;
    for (int i = 0; i < 64; i++) T[(unsigned char)B[i]] = i;
    std::vector<uint8_t> o;
    uint32_t v = 0; int bits = 0;
    for (unsigned char c : s) { if (T[c] < 0) continue; v = (v << 6) | (uint32_t)T[c]; bits += 6; if (bits >= 8) { bits -= 8; o.push_back((uint8_t)((v >> bits) & 0xFF)); } }
    return o;
}
static std::string fld(const std::vector<std::string>& v, size_t i) { return i < v.size() ? v[i] : std::string(); }

bool Sim::extCovered(int b, int* quality, std::string* owner) const {
    auto it = g.extCover.find(g.day);
    if (it == g.extCover.end()) return false;
    auto f = net_split_bar(it->second);
    int mask = f.size() > 0 ? atoi(f[0].c_str()) : 0;
    if (!(mask & (1 << b))) return false;
    if (quality) *quality = f.size() > 1 ? atoi(f[1].c_str()) : 60;
    if (owner) *owner = f.size() > 2 ? f[2] : std::string();
    return true;
}

std::vector<std::string> net_split_bar(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) { size_t b = s.find('|', a); v.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
    return v;
}

/** What a team watching you saw: kept for the server, which passes it to the player who owns the team. */
void Sim::ciObserve(int b, int district, int act, const Site* s, const Person* p, bool spotted, bool identified) {
    std::string owner;
    if (!extCovered(b, nullptr, &owner)) return;
    g.ciSeq++;
    std::string who = !p ? std::string("") : identified ? p->name + ", " + p->job + ", " + p->employer : std::string("an unidentified ") + (p->female ? "woman" : "man");
    std::vector<std::string> f = {std::to_string(g.ciSeq), std::to_string(g.day), std::to_string(b), std::to_string(district), std::to_string(act),
                                  s ? std::to_string(s->id) : "-1", s ? s->name : "", p && identified ? std::to_string(p->id) : "-1", who, spotted ? "1" : "0", owner};
    std::string rec;
    for (size_t i = 0; i < f.size(); i++) { if (i) rec += '\x1f'; std::string x = f[i]; for (auto& c : x) if (c == '\x1f' || c == '\n' || c == '\t') c = ' '; rec += x; }
    g.ciSeen.push_back(rec);
    if (g.ciSeen.size() > 300) g.ciSeen.erase(g.ciSeen.begin(), g.ciSeen.begin() + (g.ciSeen.size() - 300));
}

std::string Sim::applyExternal(int64_t seq, const std::vector<std::string>& ev) {
    if (seq <= g.extSeq || ev.empty()) return "";
    g.extSeq = seq;
    if (g.phase != PH_PLAY) return "";
    const std::string& k = ev[0];
    actAs(nullptr);
    subj = nullptr;
    if (k == "COVER") {
        int day = atoi(fld(ev, 1).c_str()), mask = atoi(fld(ev, 2).c_str());
        auto it = g.extCover.find(day);
        if (it != g.extCover.end()) mask |= atoi(net_split_bar(it->second)[0].c_str());
        g.extCover[day] = std::to_string(mask) + "|" + fld(ev, 3) + "|" + fld(ev, 4);
        while (!g.extCover.empty() && g.extCover.begin()->first < g.day - 30) g.extCover.erase(g.extCover.begin());
        return "";
    }
    if (k == "STAKE") {
        if (Site* s = site(atoi(fld(ev, 1).c_str()))) { s->staked = true; s->burned = true; s->stakedDay = g.day; }
        return "";
    }
    if (k == "INVESTIGATE") {
        Person* p = person(atoi(fld(ev, 1).c_str()));
        if (!p || !p->live()) return "";
        float pts = (float)atoi(fld(ev, 2).c_str());
        if (p->stage == AGENT && !controlled(*p)) p->suspicion = std::max(p->suspicion, 30.f) + pts;
        else if (p->stage != AGENT && pct(40)) { p->stage = BROKEN; file(*p, "Warned off by the security service. Contact broken."); }
        p->knownAdv = true;
        return "";
    }
    if (k == "EXPEL") {
        pngCause = 3;
        endPosting(END_PNG, "PERSONA NON GRATA", "The host government has declared you persona non grata, on the evidence of its security service (" + fld(ev, 1) + "). You have seven days to leave " + T().country + ".");
        return "You have been declared persona non grata.";
    }
    if (k == "PITCH") {
        int id = atoi(fld(ev, 1).c_str());
        addDecision(DK_PLAYER_PITCH, id, "An approach: " + fld(ev, 2),
                    "A man you have seen before (at receptions, at the edge of things) took you aside today. He is of the " + std::string(T().adversary) + ".\n\n\"" + fld(ev, 3) + "\"\n\n"
                    "If you say yes, nothing changes on the surface: you go on as before, and they are told what you know. If you say no, you report it, and they will watch you all the harder.",
                    {"Accept the approach", "Refuse, and report the approach to Line KR"});
        return "";
    }
    if (k == "TARGET") {
        for (auto& p : g.persons) if (p.worldKey == fld(ev, 1)) return "";
        int sec = std::max(0, std::min(N_SECTOR - 1, atoi(fld(ev, 5).c_str())));
        Person p = makePerson(sec, 0);
        p.worldKey = fld(ev, 1);
        p.name = fld(ev, 2); p.job = fld(ev, 3); p.employer = fld(ev, 4);
        p.tru[A_ACCESS] = p.app[A_ACCESS] = clampf((float)atoi(fld(ev, 6).c_str()), 5, 97);
        p.estV[A_ACCESS] = p.tru[A_ACCESS]; p.estC[A_ACCESS] = 35;
        p.dangle = false; p.fabricator = false;
        g.persons.push_back(p);
        Person& q = g.persons.back();
        file(q, "Named by Centre as a target of the first importance. Officers of other services in the city have been told of him too: whoever gets to him first has him.");
        cable("Centre", "A target of the first importance", q.name + ", " + q.job + ", " + q.employer + ".\n\nHe is known to the GRU and, very probably, to the other side. Whoever recruits him first will have him. Make his acquaintance.\n\nCENTRE");
        return "";
    }
    if (k == "TAKEN") {
        for (auto& p : g.persons)
            if (p.worldKey == fld(ev, 1) && p.live() && p.stage != AGENT) {
                p.stage = BROKEN;
                std::string who = fld(ev, 2);
                file(p, "Told you, embarrassed, that he is already 'helping some other people'. " + (who.empty() ? std::string("Somebody") : who.substr(0, 1) == "t" ? "T" + who.substr(1) : who) + " got there first.");
                cable("Centre", "Target lost: " + p.name, p.name + " has been recruited by " + (who.empty() ? std::string("another service") : who) + ". Contact is to be dropped.\n\nCENTRE");
            }
        return "";
    }
    if (k == "NEWS") {                            // an arrest in another capital, as the wire services carry it
        g.wire.push_back(fld(ev, 1) + "\n" + fld(ev, 2));
        g.wireDay.push_back(g.day);
        while (g.wire.size() > 12) { g.wire.erase(g.wire.begin()); g.wireDay.erase(g.wireDay.begin()); }
        return "";
    }
    if (k == "MONEY") {
        int amt = std::max(0, atoi(fld(ev, 1).c_str()));
        money(amt, "Unaccounted receipts");
        cable("Your other employers", "Payment", fstr("%d %s, in an envelope in your coat pocket at a reception. ", amt, T().currency) + fld(ev, 2));
        return "";
    }
    if (k == "RECALL") {
        finishCareer("LEFORTOVO", "You were recalled to Moscow 'for consultations'. At Sheremetyevo two men from Directorate K met you at the foot of the aircraft steps.\n\n" + fld(ev, 1)
                                      + "\n\nThe investigation took eleven months. The court took a morning.");
        return "You have been recalled to Moscow.";
    }
    if (k == "STANDING") {
        float d = (float)atoi(fld(ev, 1).c_str());
        g.standRez = clampf(g.standRez + d, 0, 100);
        cable(T().role == 3 ? "Centre" : "Rezident", "A matter of the collective", fld(ev, 2));
        return "";
    }
    if (k == "CABLE") { cable(fld(ev, 1), fld(ev, 2), fld(ev, 3)); return ""; }
    if (k == "HELP") {                            // a colleague will cover your back in those blocks of that day
        int day = atoi(fld(ev, 1).c_str()), mask = atoi(fld(ev, 2).c_str());
        auto it = g.extHelp.find(day);
        if (it != g.extHelp.end()) mask |= atoi(net_split_bar(it->second)[0].c_str());
        g.extHelp[day] = std::to_string(mask) + "|" + fld(ev, 3);
        while (!g.extHelp.empty() && g.extHelp.begin()->first < g.day - 30) g.extHelp.erase(g.extHelp.begin());
        static const char* const BL[] = {"morning", "afternoon", "evening"};
        std::string bl;
        for (int b = 0; b < 3; b++) if (mask & (1 << b)) bl += (bl.empty() ? "" : ", ") + std::string(BL[b]);
        cable(fld(ev, 3), "Cover", "I will be behind you on " + fmtDay(day) + " (" + bl + "). Tick nothing: I will be there. If I see a team, you will know it in time.");
        return "";
    }
    if (k == "JOINT") {                           // a joint operation against one of your contacts: your colleague is in it with you
        int jid = atoi(fld(ev, 1).c_str()), pid = atoi(fld(ev, 2).c_str());
        Person* p = person(pid);
        if (!p || !p->live()) return "";
        p->jointWith = fld(ev, 3); p->jointId = jid;
        file(*p, "JOINT OPERATION with " + p->jointWith + ": he watches your back at every meeting with this man, and his view of him goes into the approach.");
        cable("Rezident", "A joint operation", fld(ev, 3) + " is working " + p->full() + " with you. Every meeting you hold with him has your colleague behind you, and when the time comes to make the approach, you make it with two men's knowledge of him. If he is recruited, the credit is shared.");
        return "";
    }
    if (k == "JOINTB") {                          // you are the second man in a colleague's joint operation
        cable("Rezident", "A joint operation", "You are working " + fld(ev, 3) + " with " + fld(ev, 2) + ". He holds the meetings; you are behind him at each of them, and your view of the man goes into the approach. If he is recruited, the credit is shared.");
        g.fatigue = clampf(g.fatigue + 3, 0, 100);
        return "";
    }
    if (k == "DFHELP") {                          // a colleague in another city will receive the defector you are getting out
        if (g.dfStage != 2 && g.dfStage != 3) return "";
        g.dfHelper = fld(ev, 2);
        cable("Centre", "The reception of " + g.dfName, g.dfHelper + " in " + fld(ev, 3) + " has the other end of the route ready: a car at the frontier, a flat, a doctor, and an aircraft that does not ask questions. "
              "Whichever way you send " + g.dfName + ", he is expected. If he arrives, the credit is shared.\n\nCENTRE");
        return "";
    }
    if (k == "DFHELPB") {                         // you are the other end of a colleague's route
        cable("Centre", "A reception", "You are to receive a man " + fld(ev, 2) + " is bringing out of " + fld(ev, 3) + ": a Western officer who has asked to come over. A car, a flat, a doctor, and a seat on the next aircraft. "
              "Say nothing about him to anybody at your station.\n\nCENTRE");
        g.fatigue = clampf(g.fatigue + 4, 0, 100); g.paperwork += 1;
        return "";
    }
    if (k == "JOINTEND") {                        // it is over, one way or the other
        int jid = atoi(fld(ev, 1).c_str());
        for (auto& p : g.persons) if (p.jointId == jid) { p.jointWith.clear(); p.jointId = 0; }
        cable("Rezident", "The joint operation", fld(ev, 2));
        return "";
    }
    if (k == "PRIORITY") {                        // the head of your side has set the month's priority line
        int sec = atoi(fld(ev, 1).c_str());
        if (sec < 0 || sec >= N_SECTOR) return "";
        g.extPriority = sec; g.extPriorityUntil = atoi(fld(ev, 2).c_str());
        cable(fld(ev, 3).empty() ? std::string("Head of the side") : fld(ev, 3), "This month's priority",
              std::string("Until ") + fmtDay(g.extPriorityUntil) + ", material in the line '" + SECTOR_SHORT[sec] + "' counts for a fifth more. Every officer of the side is asked to bend his work to it.");
        return "";
    }
    if (k == "HELPED") {                          // you covered a colleague: a little of your own cover spent
        g.you.heat = clampf(g.you.heat + 1.5f, 0, 100);
        g.fatigue = clampf(g.fatigue + 6, 0, 100);
        cable("Rezidentura duty officer", "Cover for a colleague", "You spent part of " + fmtDay(atoi(fld(ev, 2).c_str())) + " behind " + fld(ev, 1) + ", watching his back. Every officer who does it shows himself a little.");
        return "";
    }
    if (k == "GIFT" || k == "LEGACY") {
        std::string b = fld(ev, 1);
        std::vector<uint8_t> bytes = unbase64str(b);
        if (importPerson(bytes, fld(ev, 2), k == "LEGACY")) return k == "GIFT" ? fld(ev, 2) + " has handed you a file." : "";
        return "";
    }
    return "";
}

bool Sim::extHelped(int b, std::string* helper) const {
    auto it = g.extHelp.find(g.day);
    if (it == g.extHelp.end()) return false;
    auto f = net_split_bar(it->second);
    if (!(atoi(f[0].c_str()) & (1 << b))) return false;
    if (helper && f.size() > 1) *helper = f[1];
    return true;
}

std::vector<uint8_t> Sim::personBytes(const Person& p) const {
    Ar a;
    a.writing = true;
    a.ver = (int)g.version;
    uint8_t v = (uint8_t)g.version;
    a.raw(&v, 1);
    Person q = p;
    a & q;
    return a.buf;
}

/** Hands a contact or an agent to a colleague: the file goes with him, and so does whatever he really is. */
std::vector<uint8_t> Sim::exportPerson(int id, const std::string& to) {
    Person* p = person(id);
    if (!p || !p->live() || p->handler != 0) return {};
    std::vector<uint8_t> out = personBytes(*p);
    clearAppointments(*p);
    for (int rid : p->held) if (Roll* x = roll(rid)) x->state = R_LOST;
    p->held.clear();
    p->stage = p->stage == AGENT ? TERMINATED : BROKEN;
    p->nextMeet = -1; p->nextDrop = -1;
    file(*p, "Handed over to " + to + ", with his file.");
    return out;
}

bool Sim::importPerson(const std::vector<uint8_t>& data, const std::string& from, bool legacy) {
    if (data.size() < 8 || g.phase != PH_PLAY) return false;
    Ar a;
    a.writing = false; a.buf = data; a.pos = 1; a.ver = data[0];
    Person p;
    a & p;
    if (!a.ok || p.name.empty()) return false;
    for (auto& q : g.persons) if (q.name == p.name && q.live()) return false;      // he is here already
    p.id = g.nextId++;
    p.handler = 0; p.pitchAuth = false; p.witting.clear();
    p.held.clear(); p.warn.clear();
    p.worldKey.clear();
    p.meetSites.clear(); p.meetIdx = 0; p.dropSite = -1; p.signalSite = -1; p.dropEvery = 0; p.nextDrop = -1; p.fetchDay = -1; p.misses = 0; p.callout = false;
    p.lastContact = g.day;
    if (p.stage == AGENT) {
        for (auto& q : g.persons) if (q.codename == p.codename) { p.codename += "-2"; break; }
        Site* ms = nullptr;
        for (auto& s : g.sites) if (s.type == ST_MEET && !s.retired && !s.flat && (!ms || s.exposure < ms->exposure)) ms = &s;
        if (!ms) ms = &inherit(ST_MEET, 4);
        p.meetSites = {ms->id};
        if (p.meetEvery <= 0) p.meetEvery = 28;
        p.nextMeet = g.day + 7 + r().n(5);
        p.rapport = clampf(p.rapport - 10, 0, 100);
        p.stress = clampf(p.stress + 8, 0, 100);
    }
    p.file.push_back(pad(fmtShort(g.day), 11) + (legacy ? "Left in the station safe by " + from + ", whose tour here ended. Taken over by you." : "Handed over to you by " + from + ", with his file."));
    g.persons.push_back(p);
    Person& q = g.persons.back();
    if (q.stage == AGENT) schedule(q);
    Person* keep = subj; subj = &q;
    cable(legacy ? std::string(T().role == 3 ? "Centre" : "Rezident") : from, legacy ? "From the station safe" : "A file handed over",
          (legacy ? "Your predecessor in this line, " + from + ", left " + q.full() + " in the station safe when his tour ended. He is yours now." : from + " has handed you " + q.full() + ".")
              + (q.stage == AGENT ? " First meeting under your own plan: " + fmtDay(q.nextMeet) + ", evening, at " + (site(q.meetSites[0]) ? site(q.meetSites[0])->name : std::string("?")) + "." : std::string(" Make his acquaintance again.")));
    subj = keep;
    return true;
}
