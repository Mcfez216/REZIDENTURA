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
        addDecision(DK_PLAYER_PITCH, id, "An approach - " + fld(ev, 2),
                    "A man you have seen before - at receptions, at the edge of things - took you aside today. He is of the " + std::string(T().adversary) + ".\n\n\"" + fld(ev, 3) + "\"\n\n"
                    "If you say yes, nothing changes on the surface: you go on as before, and they are told what you know. If you say no, you report it, and they will watch you all the harder.",
                    {"Say yes. Quietly.", "Refuse, and report the approach to Line KR"});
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
        cable("Centre", "A target of the first importance", q.name + ", " + q.job + ", " + q.employer + ".\n\nHe is known to the neighbours and, very probably, to the other side. Whoever recruits him first will have him. Make his acquaintance.\n\nCENTRE");
        return "";
    }
    if (k == "TAKEN") {
        for (auto& p : g.persons)
            if (p.worldKey == fld(ev, 1) && p.live() && p.stage != AGENT) {
                p.stage = BROKEN;
                file(p, "Told you, embarrassed, that he is already 'helping some other people'. Somebody got there first.");
                cable("Centre", "Target lost: " + p.name, p.name + " has been recruited by another service. Contact is to be dropped.\n\nCENTRE");
            }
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
    return "";
}
