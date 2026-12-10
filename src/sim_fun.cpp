// sim_fun.cpp - moments you play rather than read about:
//   the day on the map (what you did, and who was really behind you), the brush pass played by hand, the second
//   exchange of a recruitment approach, chance encounters in the street, tradecraft learned from results, and the
//   daily challenge (the same short case for everybody on a calendar day).
// The moments that stop the day work exactly like a decision in the street: the day is put back as it was in the
// morning and played again with your answer in it (see endDay).
#include "sim.h"

// ============================================================================ the day on the map
std::string Sim::trailCaption(const Trail& t) const {
    std::string s = std::string(BLOCK_LABEL[std::max(0, std::min(2, t.block))]) + ": " + t.act + (t.where.empty() ? "" : ", " + t.where) + ". ";
    s[0] = (char)toupper((unsigned char)s[0]);
    if (t.home) return s + "Our side of the frontier: nobody follows you there.";
    if (t.cov) {
        s += fstr("A team of %d was behind you", t.team) + (t.q >= 60 ? ", a good one." : ".");
        s += t.signs == 2 ? " You saw them." : t.signs == 1 ? " You half saw them." : " You never saw them.";
        s += t.abort ? " You broke off in time." : " They saw what you did.";
    } else {
        s += "Nobody was following you.";
        if (t.signs > 0) s += t.abort ? " You thought otherwise, and broke off: an evening lost to nerves." : " You thought you saw someone; it was nothing.";
    }
    return s;
}

// ============================================================================ chance encounters
// Once in a while, on the way somewhere, something happens that is not in anybody's plan. One choice, and it can
// come back later. Which encounter it is comes from the day's own random numbers, so the replayed day meets the same one.
namespace {
struct Enc { const char* title; const char* text; std::vector<const char*> opts, whys; };
const Enc ENCS[] = {
    {"A JOURNALIST WHO TALKS TOO MUCH",
     "In the bar of a hotel on your way, a Western journalist you half know waves you over. He is on his third whisky, and full of what an official at his ministry told him over lunch.",
     {"Sit down and let him talk", "Buy him another and steer him towards his sources", "Make an excuse and go on"},
     {"An hour lost, and perhaps a line for a cable. He will remember you were kind.", "He may become a contact worth having. He may also remember tomorrow who asked the questions.", "Nothing gained, nothing risked. Your errand stays on time."}},
    {"DOCUMENTS, PLEASE",
     "Two policemen at a street corner are checking papers. One of them steps in front of you and holds out his hand.",
     {"Show your diplomatic card, politely", "Protest: you have immunity and they know it", "Turn back the way you came before he reaches you"},
     {"Costs ten minutes. Your name goes in a notebook, as it does every week.", "You will be let through, with a complaint to your Embassy, and a policeman who remembers your face.", "It looks exactly like what it is. Whoever is watching will wonder what you were carrying."}},
    {"A STRANGER WHO KNOWS YOUR NAME",
     "A man in a good coat falls into step beside you. 'Mr {SURNAME}, isn't it? We met at the reception. I've been hoping to have a word, privately.' You have never seen him before.",
     {"Hear him out, briefly", "Say he is mistaken and walk on", "Take his card and report the approach tonight"},
     {"He may be a walk-in, or a provocation. Ten minutes in the street, in full view.", "Safe. If he was genuine, he will not try again.", "Line KR will be pleased with you. If he was genuine, the chance is gone."}},
    {"A COMPATRIOT IN TROUBLE",
     "A Soviet tourist from a group, lost and frightened, recognises the Embassy pin on your coat and begs you to help him find his hotel before his group leader notices.",
     {"Walk him back to his hotel", "Give him directions and a few coins", "Pretend not to understand him"},
     {"Half an hour lost; a decent thing done. Somebody in the group will mention it.", "Quick and kind enough.", "Your errand stays on time. If the group leader hears of it, so will the Embassy."}},
    {"THE SAME FACE TWICE",
     "At a newspaper kiosk you notice a woman you are sure you saw this morning near the Embassy. She is not looking at you, very carefully.",
     {"Change your plans: a shop, a coffee, home", "Go on, but take a longer way round", "Walk straight up and ask her the time"},
     {"Costs you the errand today, and tells them nothing.", "Tires you, and if she is one of theirs, she will have a colleague ahead of you.", "If she is theirs, she is burned and replaced, and they know you saw her. If she is not, you have made a stranger nervous."}},
};
const int N_ENC = (int)(sizeof ENCS / sizeof ENCS[0]);
}

void Sim::encounter(int b, int district) {
    if (!encPlanned || encUsed || !me() || !rep || training() || freeAct || eastSide(district)) return;
    encUsed = true;
    int k = r().n(N_ENC);
    int f = g.encForce[b];
    if (f < 0) {
        StreetHalt h;
        h.block = b; h.kind = DK_ENCOUNTER;
        const Enc& e = ENCS[k];
        std::string sur = g.officer;
        size_t sp = sur.rfind(' ');
        if (sp != std::string::npos) sur = sur.substr(sp + 1);
        std::string text = e.text;
        size_t at = text.find("{SURNAME}");
        if (at != std::string::npos) text.replace(at, 9, sur);
        h.title = e.title;
        h.text = fstr("%s, %s, %s.\n\n", DOW[dateOf(g.day).dow], BLOCK_LABEL[b], T().district[district]) + text;
        for (auto* o : e.opts) h.opts.push_back(o);
        for (auto* w : e.whys) h.whys.push_back(w);
        throw h;
    }
    encounterDecide(k * 10 + b, f);
}

/** What came of your answer. (ref: the encounter * 10 + the block) */
void Sim::encounterDecide(int ref, int option) {
    int k = ref / 10;
    auto spawn = [&](const char* job, const char* employer, int sector) {
        Person np = makePerson(sector, 0);
        np.job = job; np.employer = employer;
        np.stage = SPOTTED; np.firstDay = g.day;
        encNew.push_back(np);
        Person& q = encNew.back();
        file(q, "Met by chance in the street.");
        return &q;
    };
    switch (k) {
        case 0:                                     // the journalist
            if (option == 0) { tire(4); g.standCentre = clampf(g.standCentre + 0.5f, 0, 100); say("    You let him talk for an hour. One line of it went into a cable that evening."); }
            else if (option == 1) {
                Person* p = spawn("journalist", "a Western newspaper", r().n(N_SECTOR));
                tire(4);
                if (pct(25)) heat(1.5f);
                say("    You steered him, gently, towards who tells him what. He gave you two names and asked for your card. " + p->name + " is now on your Contacts screen.");
            } else say("    You made an excuse about an appointment and went on.");
            break;
        case 1:                                     // the police check
            if (option == 0) say("    You showed your card. The policeman copied your name into his notebook and let you go.");
            else if (option == 1) { heat(1); g.standRez = clampf(g.standRez - 1, 0, 100); say("    You protested. They let you through. The Embassy received a complaint about your manner the next morning."); }
            else { heat(3); say("    You turned back before he reached you. Behind you, one of them said something into a radio."); }
            break;
        case 2:                                     // the stranger
            if (option == 0) {
                tire(2);
                if (pct(40)) { Person* p = spawn("ministry official", "a government ministry", r().n(N_SECTOR)); p->rapport = 35; say("    He talked fast and quietly: he works in a ministry, he is unhappy, and he wants to meet again. " + p->name + " is now on your Contacts screen. Whether he is what he says, you will have to find out."); if (pct(45)) makeDangle(*p); }
                else { heat(2); say("    He talked about nothing in particular for ten minutes, and left. You are fairly sure a camera was somewhere across the street."); }
            } else if (option == 1) say("    You told him he was mistaken, and walked on. He did not follow.");
            else { g.standRez = clampf(g.standRez + 2, 0, 100); paper(1); say("    You took his card and reported the approach that night. Line KR noted it, and you, with approval."); }
            break;
        case 3:                                     // the lost compatriot
            if (option == 0) { tire(3); g.standRez = clampf(g.standRez + 1, 0, 100); say("    You walked him back to his hotel. His group leader thanked you, and wrote your name down too."); }
            else if (option == 1) say("    You gave him directions and a few coins. He hurried off.");
            else { if (pct(30)) g.standRez = clampf(g.standRez - 2, 0, 100); say("    You pretended not to understand him, and walked on. He stared after you."); }
            break;
        default:                                    // the same face twice
            if (option == 0) { g.secBonusUntil = std::max(g.secBonusUntil, g.day); say("    You changed your plans: a shop, a coffee, and home. If she was theirs, she has a dull report to write."); }
            else if (option == 1) { tire(5); say("    You took the long way round. You did not see her again, which proves nothing."); }
            else { heat(1.5f); if (pct(50)) g.advAlert = std::min(6.f, g.advAlert + 1); say("    You asked her the time. She told you, without looking at her watch, and was gone at the next corner."); }
            break;
    }
}

// ============================================================================ the brush pass, played by hand
// Twelve seconds on a staircase or in a crowd. You choose the moment; the screen shows the crowd and the man.
// Walking past costs the evening; a clean pass is seen by almost nobody; a fumbled one drops the package in plain sight.
void Sim::brushScene(const Order& o, Person& p, int b, bool& observed, bool& skip) {
    skip = false;
    if (!me() || !askScenes || !rep || training() || freeAct) return;
    int f = g.brushForce[b];
    Site* st = site(o.site);
    if (f < 0) {
        StreetHalt h;
        h.block = b; h.kind = DK_BRUSH;
        h.title = "THE PASS: " + (st ? st->name : std::string("the agreed place"));
        h.text = gx(&p, p.codename + " is coming towards you through the crowd, the package in his left hand, as rehearsed. Twelve seconds.\n\n"
                        "Watch the crowd. Make the pass when nobody is looking your way; walk past him if somebody is.");
        h.opts = {"Walk past him: no pass tonight", "The pass: clean", "The pass: fumbled"};
        h.whys = {"The evening is lost, and nothing is seen.", "", ""};
        throw h;
    }
    if (f == 0) {
        say(gx(&p, "    You walked past him without a sign. He went on, as he has been taught. The pass will be made another day."));
        p.stress = clampf(p.stress + 3, 0, 100);
        fallback(p);
        skip = true;
        return;
    }
    if (f == 1) {
        say("    A clean pass: nobody in the crowd so much as turned a head.");
        if (observed && pct(70 + (hasPerk(8) ? 15 : 0))) observed = false;
        p.commitment = clampf(p.commitment + 1, 0, 100);
    } else {
        say(gx(&p, "    The package slipped between your hands and hit the ground. He picked it up, and you were both walking again in a second, but it was a long second."));
        if (pct(hasPerk(8) ? 25 : 45)) observed = true;
        p.stress = clampf(p.stress + 8, 0, 100);
    }
}

// ============================================================================ the second exchange of an approach
std::string Sim::pitchTell(const Person& p, int angle) const {
    static const int attr[] = {A_MONEY, A_IDEO, A_EGO, A_VULN};
    float m = p.tru[attr[std::max(0, std::min(3, angle))]];
    if (controlled(p)) return "He hears you out with no surprise at all, and nods, as if he had been waiting for it.";
    static const char* const HOT[] = {"He goes quiet, then asks, very carefully, what sort of sum you have in mind.",
                                       "His face changes. He starts to argue, and you can see he is arguing with himself.",
                                       "He colours, and for the first time this evening looks you straight in the eye.",
                                       "He goes white, and his hand on the glass is not steady."};
    static const char* const WARM[] = {"He laughs, but he does not change the subject.", "He shrugs, and says these are complicated questions.",
                                        "He smiles thinly. 'You flatter me.' But he is listening.", "He looks at the door, and then back at you."};
    static const char* const COLD[] = {"He looks puzzled, then faintly offended. Money is not, it seems, what he lacks.",
                                        "He looks at you as if you had said something in poor taste.", "He waves it away. He is perfectly content where he is, he says.",
                                        "He looks at you coldly. 'I think you had better explain yourself.'"};
    int a = std::max(0, std::min(3, angle));
    return m >= 62 ? HOT[a] : m >= 42 ? WARM[a] : COLD[a];
}

// ============================================================================ tradecraft
const Sim::Perk Sim::PERKS[] = {
    {"Eyes in the back of your head", "You see surveillance a little more often, on every trip.", 1},
    {"Breaking contact", "Now and then a team loses you before it has properly begun.", 1},
    {"A memory for faces", "Receptions and functions turn up new contacts more often.", 1},
    {"Fast typist", "An afternoon of paperwork clears a third more of the backlog.", 1},
    {"A diplomat's diplomat", "Your cover job suffers less when you neglect it.", 1},
    {"What Centre wants to read", "Your material is graded a little higher.", 2},
    {"A careful caser", "Your estimates of a site are closer to the truth after each visit.", 1},
    {"Iron constitution", "Fatigue dulls your eyes in the street only half as much.", 1},
    {"Sleight of hand", "Brush passes are harder to see, and a fumble is less likely to be noticed.", 1},
    {"A silver tongue", "Recruitment approaches are a little more likely to succeed.", 2},
};
const int Sim::N_PERK = (int)(sizeof PERKS / sizeof PERKS[0]);

float Sim::perkBonus(int k) const {
    switch (k) {
        case BN_SIGHT: return hasPerk(0) ? 6.f : 0.f;
        case BN_SHAKE: return hasPerk(1) ? 8.f : 0.f;
        case BN_SPOT: return hasPerk(2) ? 8.f : 0.f;
        case BN_PAPER: return hasPerk(3) ? 33.f : 0.f;
        case BN_COVER: return hasPerk(4) ? 25.f : 0.f;
        case BN_VALUE: return hasPerk(5) ? 6.f : 0.f;
        default: return 0;
    }
}

std::string Sim::buyPerk(int k) {
    if (k < 0 || k >= N_PERK) return "No such thing.";
    if (hasPerk(k)) return "You have that already.";
    if (g.perkPts < PERKS[k].cost) return fstr("That takes %d point%s of tradecraft; you have %d.", PERKS[k].cost, PERKS[k].cost == 1 ? "" : "s", g.perkPts);
    g.perkPts -= PERKS[k].cost;
    g.perks |= 1 << k;
    return "";
}

void Sim::earnPerk(int n, const std::string& why) {
    if (training() || n <= 0) return;
    g.perkPts += n; g.perkEarned += n;
    if (rep) say(fstr("    TRADECRAFT: +%d point%s (", n, n == 1 ? "" : "s") + why + "). Spend them on the Career screen.");
}

// ============================================================================ the daily challenge
int Sim::challengeScenario(int day) { return 1 + (int)(((uint32_t)day * 2654435761u) >> 7) % std::max(1, N_SCENARIO - 1); }

float Sim::scenarioScore() const {
    const Operation* op = nullptr;
    for (auto& o : g.ops) if (o.state != OPS_DECLINED) op = &o;
    bool won = op && op->state == OPS_WON;
    int agents = 0;
    for (auto& p : g.persons) if (p.stage == AGENT) agents++;
    return clampf((won ? 60.f : 0.f) + std::min(20.f, g.totValue / 40.f) + std::min(15, agents * 5) + std::min(10, g.totRecruited * 5) - g.totArrested * 10, 0, 100);
}
