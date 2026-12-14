// sim_fun2.cpp - more moments played rather than read about:
//   a reception worked by hand (a room of guests, two hours, and one of them is theirs), a dead drop serviced by hand,
//   the man at the gate questioned before you decide, agents' letters in their own words (with the tells that give a
//   false one away), and cases of your own making: a short code for a city, an operation and a seed, and the weekly
//   challenge built the same way.
// The moments that stop the day work exactly like a decision in the street: the day is put back as it was in the
// morning and played again with your answer in it (see endDay).
#include "sim.h"

// ============================================================================ a reception, worked by hand
// Five guests, two hours. Each conversation takes half an hour, or three quarters with a talker. What you can see of
// them is what anybody at a reception can see: how they talk about their work, and what they complain of. One of them
// is the other side's man, put there to meet you.
bool Sim::receptionScene(const Order& o, int b) {
    if (!me() || !askScenes || !rep || training() || freeAct || g.realtime) return false;
    // the guests (drawn from the random numbers: the day played again draws the same ones)
    std::vector<Person> guests;
    int theirs = r().n(5);
    for (int i = 0; i < 5; i++) {
        int sector = i == 4 && pct(50) ? r().n(N_SECTOR) : o.sector;
        Person p = makePerson(sector, 0);
        if (i == theirs) { p.dangle = true; p.tru[A_ACCESS] = clampf(p.tru[A_ACCESS] + 15, 0, 95); }
        guests.push_back(p);
    }
    auto hint = [&](const Person& p, int i) {
        std::string h;
        float acc = p.tru[A_ACCESS] + r().gauss() * 12;
        if (p.dangle && pct(65)) h = "Seeks you out, and is very interested in what you do.";
        else h = acc > 60 ? "Talks about his ministry as if he ran it." : acc > 38 ? "Mentions his work, then changes the subject." : "Talks about his garden and his children.";
        if (p.tru[A_MONEY] > 62) h += " Complains about the cost of living.";
        else if (p.tru[A_EGO] > 62) h += " Says nobody at work listens to him.";
        else if (p.tru[A_IDEO] > 62) h += " Has opinions about the arms race.";
        int mins = (p.dangle || (i % 3 == 1)) ? 45 : 30;
        return gx(&p, p.name + "\t" + p.job + ", " + p.employer + "\t" + h + "\t" + std::to_string(mins));
    };
    std::vector<std::string> lines;
    for (int i = 0; i < 5; i++) lines.push_back(hint(guests[(size_t)i], i));
    int f = g.recForce[b];
    if (f < 0) {
        StreetHalt h;
        h.block = b; h.kind = DK_RECEPTION;
        h.title = std::string("A reception: ") + SECTOR_SHORT[o.sector] + " circle";
        h.text = "Two hours, a glass in your hand, and five people worth a conversation. Choose whom you talk to, and for how long. "
                 "Anybody here can be what they seem, or not.";
        h.opts = lines;
        h.whys = {};
        throw h;
    }
    int mask = f >= 100 ? f - 100 : (f == 0 ? 3 : f == 1 ? 1 : 0);
    int talked = 0, met = 0;
    for (int i = 0; i < 5; i++) {
        if (!(mask & (1 << i))) continue;
        talked++;
        Person& p = guests[(size_t)i];
        if (p.dangle) {
            heat(2);
            if (pct(60)) {
                p.stage = SPOTTED; p.firstDay = g.day;
                file(p, "Met at a reception. He sought the conversation out.");
                g.mSpotted++; g.totSpotted++;
                say(gx(&p, "    " + p.name + " pressed his card on you and suggested lunch. He is in the card index."));
                encNew.push_back(p);
                met++;
            } else say(gx(&p, "    " + p.name + " asked a great many questions about you, and answered none about himself."));
            continue;
        }
        float chance = 35 + lang() * 0.25f + (me() ? bonus(BN_SPOT) : 0) + (p.tru[A_ACCESS] > 50 ? 10 : 0);
        if (pct(chance)) {
            p.stage = SPOTTED; p.firstDay = g.day;
            file(p, "Met at a reception: a long conversation.");
            p.rapport = clampf(p.rapport + 6, 0, 100);
            g.mSpotted++; g.totSpotted++;
            alert(gx(&p, "New contact at the reception: " + p.name + fstr(", %d, ", p.age) + p.job + ", " + p.employer + "."));
            encNew.push_back(p);
            met++;
        } else say(gx(&p, "    " + p.name + " was pleasant company, and nothing more."));
    }
    if (talked == 0) say("  You stood by the wall with a glass of wine and spoke to nobody. Useful for your cover, nothing more.");
    else if (met == 0) say("  A long evening, and no card worth keeping.");
    if (talked >= 3) g.cover = std::min(100.f, g.cover + 0.6f);
    return true;
}

// ============================================================================ a dead drop, serviced by hand
// Ten seconds at a wall or a bench. The street is never empty; the moment is when nobody in it is looking.
void Sim::dropScene(const Site& s, int b, bool load, bool& observed, bool& skip) {
    skip = false;
    if (!me() || !askScenes || !rep || training() || freeAct || g.realtime) return;
    int f = g.dropForce[b];
    if (f < 0) {
        StreetHalt h;
        h.block = b; h.kind = DK_DROP;
        h.title = std::string(load ? "LOADING THE DROP: " : "EMPTYING THE DROP: ") + s.name;
        h.text = std::string("You are at the place. Ten seconds with your back to the street: ") + (load ? "the package into the hiding place, and walk on." : "your hand into the hiding place, the package into your coat, and walk on.")
                 + "\n\nWatch the street. Do it when nobody is looking your way; walk on if somebody is.";
        h.opts = {"Walk on: not today", "Done cleanly", "Done in a hurry"};
        h.whys = {"The errand is lost, and nothing is seen.", "", ""};
        throw h;
    }
    if (f == 0) { say("    You walked on past the place without stopping. Another day."); skip = true; return; }
    if (f == 1) {
        say("    Done in ten seconds, with nobody in the street looking your way.");
        if (observed && pct(60 + (hasPerk(8) ? 15 : 0))) observed = false;
    } else {
        say("    You did it with somebody's eyes on your back, and you knew it.");
        if (pct(hasPerk(8) ? 25 : 40)) observed = true;
    }
}

// ============================================================================ the man at the gate, questioned
// ref: kind (0 genuine, 1 provocation, 2 crank) | the questions asked (bits 2..5) | what each answer looked like (2 bits each, from bit 6)
namespace {
const char* const VET_Q[4] = {"Ask about his office: who sits next to him, what the registry is called",
                              "Ask why he has come, and why now",
                              "Ask to see his pass",
                              "Ask what he wants in return"};
const char* const VET_A[4][3] = {
    {"He answers in a rush, gets a room number wrong and corrects himself. The names he gives match the ministry list in our files.",
     "He answers fluently and in order, as if from a card. One name he gives left that department two years ago, by our files.",
     "He talks for ten minutes about the canteen and the conspiracy against him in it."},
    {"Debts, a son at a university he cannot pay for, and a director who passed him over. He is ashamed of all of it.",
     "Money, he says at once, and he needs an answer today. Why today, he cannot quite say.",
     "Peace. He has worked it out, he says, and only the Soviet Union is ready to listen."},
    {"A ministry pass, worn at the corners, the photograph some years old. The format matches the ones in our files.",
     "A ministry pass, crisp and new: issued five weeks ago, for a post he says he has held for years.",
     "A factory pass, three years out of date, carefully kept in a plastic sleeve."},
    {"He does not want money at first; he wants his family looked after if it goes wrong. Money comes up later, awkwardly.",
     "A sum, named at once, and a second meeting this week to collect it.",
     "A meeting with the General Secretary. Failing that, with the Ambassador."}};
}

std::string Sim::vetText(int ref) const {
    int asked = (ref >> 2) & 15;
    std::string t = "In the waiting room by the consular entrance. He is sitting on the edge of the chair with his coat on. You have a few minutes before the police across the road start to wonder.\n\n";
    if (!asked) t += "Ask him what you need to know, and compare what he says with what our files show. Then decide.";
    else {
        t += "What he has said so far:\n";
        for (int q = 0; q < 4; q++) if (asked & (1 << q)) {
            int look = (ref >> (6 + 2 * q)) & 3;
            t += std::string("  - ") + VET_A[q][std::min(2, look)] + "\n";
        }
    }
    return t;
}

void Sim::vetStart(int kind) {
    g.fatigue = clampf(g.fatigue + 3, 0, 100);
    int ref = kind;
    std::vector<std::string> opts;
    for (int q = 0; q < 4; q++) opts.push_back(VET_Q[q]);
    opts.push_back("Take him on");
    opts.push_back("Give him a time and a place outside, and send him away");
    opts.push_back("Show him out");
    addDecision(DK_VET, ref, "The man at the gate: questions", vetText(ref), opts);
}

void Sim::vetDecide(const Decision& d, int option) {
    int kind = d.ref & 3, asked = (d.ref >> 2) & 15;
    if (option >= 0 && option < 4) {
        int ref = d.ref;
        if (!(asked & (1 << option))) {
            int look = pct(75) ? kind : (kind + 1 + r().n(2)) % 3;       // most answers tell the truth about him; not all
            ref |= (1 << (2 + option)) | (look << (6 + 2 * option));
            g.fatigue = clampf(g.fatigue + 1, 0, 100);
            int n = 0; for (int q = 0; q < 4; q++) if (ref & (1 << (2 + q))) n++;
            if (n >= 3) heat(kind == 1 ? 2.f : 0.5f);                     // a long visit is a visit the police note
        }
        int nowAsked = (ref >> 2) & 15;
        std::vector<std::string> opts;
        for (int q = 0; q < 4; q++) opts.push_back(nowAsked & (1 << q) ? std::string("(asked) ") + VET_Q[q] : std::string(VET_Q[q]));
        opts.push_back("Take him on");
        opts.push_back("Give him a time and a place outside, and send him away");
        opts.push_back("Show him out");
        addDecision(DK_VET, ref, "The man at the gate: questions", vetText(ref), opts);
        return;
    }
    gateOutcome(kind, std::max(0, std::min(2, option - 4)), asked != 0);
}

// ============================================================================ agents' letters
namespace {
const char* const L_OPEN_MONEY[] = {"The money last time was welcome. The car needed new tyres, and my wife asked no questions.", "Thank you for the envelope. It went on the rent, as you guessed it would."};
const char* const L_OPEN_IDEO[] = {"I read what you gave me. More of us here should, and some day they will.", "Another speech in the House this week about defence. Every word of it a lie, as you know."};
const char* const L_OPEN_EGO[] = {"My director presented my paper to the committee as his own again. They will learn what it was worth.", "They have promoted a younger man over me. I am told it is not personal."};
const char* const L_OPEN_VULN[] = {"I have not slept well. You know why.", "I am doing what you asked. Please remember that I am doing it."};
const char* const L_OPEN_PLAIN[] = {"Greetings, as before.", "As agreed, a few lines with the film."};
const char* const L_WORK[] = {"There is a new committee on the subject you asked about, and my name is on the list for its papers.",
                              "The papers on the list came through my office this month. The ones that matter are on the second cassette.",
                              "Little has crossed my desk this month. I took what there was.",
                              "My section is moving to the new building in the spring. Access will be easier there, or harder; nobody knows yet."};
const char* const L_TELL[5][3] = {
    {"", "", ""},
    {"I have brought everything you asked for, and the next file too, before you could ask for it.",
     "My office is very quiet. Nobody watches anything there; you need not worry about me at all.",
     "I could meet more often, if you like. Any day, at any place you name."},
    {"I could not copy it, but a colleague told me the gist, and I have written it down from memory.",
     "I heard it from someone in the minister's private office, who should know.",
     "There was no time to photograph the paper, so I give you the figures as I remember them."},
    {"There was a car outside the house again on Tuesday. The same one, I think.",
     "Somebody has been in my desk. The drawer was not as I left it.",
     "The security officer asked me how my holiday was. He has never asked me anything before."},
    {"Forgive the handwriting. I wrote this on the tram.",
     "I remembered one more figure afterwards; it is on the back.",
     "My daughter has a cold, so I may be late to the next meeting."}};
}

void Sim::agentLetter(Person& p) {
    if (!me() || training() || p.stage != AGENT || p.handler != 0) return;
    if (!p.letters.empty() && g.day - p.letters.back().day < 10) return;
    bool falseOne = controlled(p) || p.fabricator;
    int tell = 0;
    if (falseOne) { if (pct(65)) tell = controlled(p) ? 1 : 2; }
    else if (p.suspicion > 40 || p.stress > 60) { if (pct(55)) tell = 3; }
    else if (pct(15)) tell = 4;
    auto pk = [&](const char* const* v, int n) { return std::string(v[r().n(n)]); };
    std::string open;
    float m = p.tru[A_MONEY], i = p.tru[A_IDEO], e = p.tru[A_EGO], v = p.tru[A_VULN];
    float top = std::max(std::max(m, i), std::max(e, v));
    if (top < 45) open = pk(L_OPEN_PLAIN, 2);
    else if (top == m) open = pk(L_OPEN_MONEY, 2);
    else if (top == i) open = pk(L_OPEN_IDEO, 2);
    else if (top == e) open = pk(L_OPEN_EGO, 2);
    else open = pk(L_OPEN_VULN, 2);
    std::string body = L_WORK[std::min(3, p.tru[A_ACCESS] > 60 ? r().n(2) : 2 + r().n(2))];
    std::string t = open + " " + body;
    if (tell) t += " " + std::string(L_TELL[tell][r().n(3)]);
    t += "\n    " + p.codename;
    Letter l;
    l.day = g.day; l.tell = tell; l.text = gx(&p, t);
    p.letters.push_back(l);
    while (p.letters.size() > 12) p.letters.erase(p.letters.begin());
}

std::string Sim::flagLetter(int personId, int idx) {
    Person* pp = person(personId);
    if (!pp || idx < 0 || idx >= (int)pp->letters.size()) return "No such letter.";
    Person& p = *pp;
    Letter& l = p.letters[(size_t)idx];
    if (l.flagged) return "You have already marked that letter for Centre.";
    l.flagged = true;
    paper(0.5f);
    bool falseOne = controlled(p) || p.fabricator;
    if (falseOne) {
        g.standCentre = clampf(g.standCentre + 1, 0, 100);
        std::string r2 = (p.verify == 0 || p.verify == 3) ? requestVerify(p) : std::string();
        file(p, "A letter marked for Centre's analysts as suspect.");
        return "Centre's analysts read it with his file beside it, and agree that something in it is wrong. " + (r2.empty() ? std::string("His verification is already in hand.") : std::string("They are opening a verification of him.")) ;
    }
    g.standCentre = clampf(g.standCentre - 0.5f, 0, 100);
    std::string extra = l.tell == 3 ? " They do note that he is frightened, and that a frightened agent needs care, and perhaps a quieter month." : "";
    return "Centre's analysts read it twice and see nothing in it." + extra;
}

// ============================================================================ cases of your own making
namespace {
const char* const B32 = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";      // Crockford's alphabet: no I, L, O or U to misread
const int CASE_OPS[4] = {OP_RECRUIT, OP_LEAK, OP_RESCUE, OP_FLASH};
}
const char* const Sim::CASE_OP_NAME[4] = {"Recruit him", "Find the traitor", "Get him out", "Flash"};

std::string Sim::caseCode(int theatre, int opIdx, int difficulty, uint32_t seed) {
    uint64_t v = (uint64_t)(theatre & 15) | ((uint64_t)(opIdx & 3) << 4) | ((uint64_t)(difficulty & 3) << 6) | ((uint64_t)(seed & 0xFFFFF) << 8);
    uint32_t chk = (uint32_t)((v * 2654435761u) >> 7) & 31;
    v |= (uint64_t)chk << 28;
    std::string s;
    for (int i = 0; i < 7; i++) { s += B32[v & 31]; v >>= 5; }
    return s.substr(0, 4) + "-" + s.substr(4);
}

bool Sim::parseCaseCode(const std::string& code, int& theatre, int& opIdx, int& difficulty, uint32_t& seed) {
    std::string c;
    for (char ch : code) {
        char u = (char)toupper((unsigned char)ch);
        if (u == '-' || u == ' ') continue;
        if (u == 'O') u = '0';
        if (u == 'I' || u == 'L') u = '1';
        c += u;
    }
    if (c.size() != 7) return false;
    uint64_t v = 0;
    for (int i = 6; i >= 0; i--) {
        const char* p = strchr(B32, c[(size_t)i]);
        if (!p || !*p) return false;
        v = (v << 5) | (uint64_t)(p - B32);
    }
    uint64_t base = v & ((1ull << 28) - 1);
    if (((v >> 28) & 31) != (((base * 2654435761u) >> 7) & 31)) return false;
    theatre = (int)(base & 15); opIdx = (int)((base >> 4) & 3); difficulty = (int)((base >> 6) & 3); seed = (uint32_t)(base >> 8);
    if (theatre <= 0 || theatre >= N_THEATRE || THEATRES[theatre].training || difficulty > 2) return false;
    return true;
}

/** This week's challenge: a case of the editor's kind, the same for everybody from Monday to Sunday. */
void Sim::weekCase(int week, int& theatre, int& opIdx, uint32_t& seed) {
    uint32_t h = (uint32_t)week * 2246822519u + 374761393u;
    h ^= h >> 15; h *= 2654435761u; h ^= h >> 13;
    std::vector<int> cities;
    for (int t = 1; t < N_THEATRE; t++) if (!THEATRES[t].training) cities.push_back(t);
    theatre = cities[h % cities.size()];
    opIdx = (int)((h >> 8) % 4);
    seed = (h >> 12) & 0xFFFFF;
    if (seed == 0) seed = 1;
}

std::string Sim::scenarioName() const {
    if (g.scenTheatre > 0 && g.scenTheatre < N_THEATRE) {
        int k = 0;
        for (int i = 0; i < 4; i++) if (CASE_OPS[i] == g.scenOp) k = i;
        return fstr("%s: %s, %d", CASE_OP_NAME[k], THEATRES[g.scenTheatre].city, THEATRES[g.scenTheatre].sy);
    }
    return SCENARIOS[std::max(0, std::min(N_SCENARIO - 1, g.scenario))].name;
}

int Sim::caseOpKind(int opIdx) { return CASE_OPS[std::max(0, std::min(3, opIdx))]; }
