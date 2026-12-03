// sim_ambition.cpp - three things that give a posting a shape of its own:
//   the day in numbers: a snapshot of your standing every morning, so the desk can show what has moved;
//   an ambition: one goal you set yourself for the posting, with a reward if you reach it;
//   your agents' requests: men with lives of their own, who come to you wanting something.
#include "sim.h"

// ============================================================================ THE DAY IN NUMBERS
static int ownAgents(const GameState& g) {
    int n = 0;
    for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0) n++;
    return n;
}

void Sim::statDawn() {
    if (g.phase != PH_PLAY) return;
    if (!g.stats.empty() && g.stats.back().day >= g.day) return;
    MorningFigures s;
    s.day = g.day;
    s.centre = (int16_t)std::lround(g.standCentre); s.rez = (int16_t)std::lround(g.standRez);
    s.cover = (int16_t)std::lround(g.cover); s.fatigue = (int16_t)std::lround(g.fatigue);
    s.kr = (int16_t)(g.krEst < 0 ? -1 : std::lround(g.krEst));
    s.agents = (int16_t)ownAgents(g);
    s.funds = g.funds; s.value = (int)std::lround(g.totValue);
    g.stats.push_back(s);
    if (g.stats.size() > 1500) g.stats.erase(g.stats.begin(), g.stats.begin() + (g.stats.size() - 1500));
}

const MorningFigures* Sim::statAgo(int days) const {
    if (g.stats.empty()) return nullptr;
    int want = g.stats.back().day - days;
    const MorningFigures* best = nullptr;
    for (auto it = g.stats.rbegin(); it != g.stats.rend(); ++it) {
        if (it->day < g.postStart) break;               // not across postings: a new city starts a new line
        best = &*it;
        if (it->day <= want) break;
    }
    return best == &g.stats.back() ? nullptr : best;
}

int Sim::trend(int what, int days) const {
    const MorningFigures* ap = statAgo(days);
    if (!ap) return 0;
    const MorningFigures& a = *ap;
    const MorningFigures& b = g.stats.back();
    switch (what) {
        case 0: return b.centre - a.centre;
        case 1: return b.rez - a.rez;
        case 2: return b.cover - a.cover;
        case 3: return b.fatigue - a.fatigue;
        case 4: return a.kr < 0 || b.kr < 0 ? 0 : b.kr - a.kr;
        case 5: return b.funds - a.funds;
        default: return b.agents - a.agents;
    }
}

std::string Sim::sinceYesterday() const {
    if (g.stats.size() < 2) return "";
    const MorningFigures& a = g.stats[g.stats.size() - 2];
    const MorningFigures& b = g.stats.back();
    if (a.day < g.postStart) return "";
    std::string out;
    auto add = [&](const char* name, int d, bool upGood) {
        if (d == 0) return;
        out += std::string(out.empty() ? "" : ";  ") + name + (d > 0 ? " up " : " down ") + std::to_string(std::abs(d)) + ((d > 0) == upGood ? "" : " (!)");
    };
    add("Centre", b.centre - a.centre, true);
    add(T().role == 3 ? "Department" : "Rezident", b.rez - a.rez, true);
    add("cover", b.cover - a.cover, true);
    if (b.agents != a.agents) add("agents", b.agents - a.agents, true);
    if (out.empty()) return "";
    return "SINCE YESTERDAY (opinion of you, out of 100):\n  " + out + "\n  The chart on the Career screen shows the whole posting.\n\n";
}

// ============================================================================ AMBITIONS
// what each one is, how it is measured, and what it needs
struct AmbDef { const char* name; const char* text; };
static const AmbDef AMB[] = {
    {"A network of your own", "Recruit two agents of your own during this posting."},
    {"Material that matters", "Send Centre material worth four fifths of what a whole good tour here is expected to produce."},
    {"Centre's requirements", "Fulfil four of Centre's requirements."},
    {"The operations officer", "Bring two of Centre's operations to a successful end."},
    {"A clean tour", "Finish the tour with no agent arrested, and without being expelled or recalled."},
    {"Eyes everywhere", "Spot twelve new contacts worth developing."},
};
static const int N_AMB = 6;

std::string Sim::ambitionName(int a) const { return a >= 0 && a < N_AMB ? AMB[a].name : ""; }
std::string Sim::ambitionText(int a) const { return a >= 0 && a < N_AMB ? AMB[a].text : ""; }

int Sim::ambitionNow(int a) const {
    switch (a) {
        case 0: return g.totRecruited;
        case 1: return (int)std::lround(g.totValue);
        case 2: return g.totReqDone;
        case 3: return g.opsWon;
        case 4: return g.totArrested;
        default: return g.totSpotted;
    }
}

int Sim::ambitionNeed(int a) const {
    switch (a) {
        case 0: return 2;
        case 1: return std::max(10, (int)std::lround(T().valuePar * 0.8f));
        case 2: return 4;
        case 3: return 2;
        case 4: return 0;
        default: return 12;
    }
}

bool Sim::ambitionProgress(int& have, int& need) const {
    if (g.ambition < 0) return false;
    have = ambitionNow(g.ambition) - g.ambBase;
    need = ambitionNeed(g.ambition);
    return true;
}

void Sim::ambitionDawn() {
    if (training() || g.phase != PH_PLAY || g.scenario || g.illegal) return;
    if (g.ambition < 0 && g.ambDay < 0) {
        if (g.day - g.postStart < 4 || g.postEnd - g.day < 120) return;
        for (auto& d : g.decisions) if (d.kind == DK_AMBITION) return;
        int pick[3], n = 0;
        while (n < 3) {
            int a = r().n(N_AMB);
            if (a == 3 && T().role == 3) continue;           // a Rezident gives operations; he does not run them
            bool dup = false;
            for (int i = 0; i < n; i++) dup |= pick[i] == a;
            if (!dup) pick[n++] = a;
        }
        std::string text = "The personnel directorate asks every officer, at the start of a posting, what he means to achieve in it. What you write goes on your file, and you will be held to it.\n\n";
        for (int i = 0; i < 3; i++) text += std::string(AMB[pick[i]].name) + ": " + AMB[pick[i]].text + "\n";
        text += "\nIF YOU ACHIEVE IT: Centre's opinion of you rises by 6 and your chief's by 3, and it counts in your favour when the tour is evaluated.\n"
                "IF YOU DO NOT: a small mark against you at the end of the tour (Centre's opinion falls by 3).\n"
                "Progress is shown on the Checklist under AT STAKE.";
        addDecision(DK_AMBITION, pick[0] | (pick[1] << 4) | (pick[2] << 8), "Your aim for this posting", text,
                    {AMB[pick[0]].name, AMB[pick[1]].name, AMB[pick[2]].name, "Write nothing (no ambition this posting)"});
        return;
    }
    if (g.ambition < 0 || g.ambState != 0) return;
    int have = 0, need = 0;
    ambitionProgress(have, need);
    if (g.ambition == 4) {
        if (have > 0) {
            g.ambState = 2;
            cable("Personnel directorate", "Ambition: not achieved", "One of your agents has been arrested. The clean tour you set yourself is no longer possible. The note stays on your file.\n\nPERSONNEL DIRECTORATE");
        }
        return;
    }
    if (have >= need) {
        g.ambState = 1;
        g.standCentre = clampf(g.standCentre + 6, 0, 100); g.standRez = clampf(g.standRez + 3, 0, 100);
        cable("Personnel directorate", "Ambition achieved", std::string("You set yourself \"") + AMB[g.ambition].name + "\" at the start of the posting, and you have done it. "
              "It has been noted on your file and will count in your favour when the tour is evaluated.\n\nResult: Centre's opinion of you has risen by 6, your chief's by 3.\n\nPERSONNEL DIRECTORATE");
        attention = true;
    }
}

void Sim::ambitionDecide(const Decision& d, int option) {
    g.ambDay = g.day;
    if (option < 0 || option > 2) { g.ambition = -1; say("AMBITION: you wrote nothing on the form."); return; }
    g.ambition = (d.ref >> (4 * option)) & 15;
    g.ambState = 0;
    g.ambBase = ambitionNow(g.ambition);
    say(std::string("AMBITION: \"") + AMB[g.ambition].name + "\": " + AMB[g.ambition].text);
}

/** At the end of a posting: returns a line for the evaluation and adjusts the score. */
std::string Sim::ambitionEnd(int how, float& score) {
    if (g.ambition < 0) return "";
    std::string name = AMB[g.ambition].name, out;
    if (g.ambState == 0 && g.ambition == 4 && how == END_TOUR) g.ambState = 1;
    if (g.ambState == 1) { score += 4; out = "Ambition for the posting (" + name + "): achieved.\n"; }
    else { g.standCentre = clampf(g.standCentre - 3, 0, 100); score -= 1; out = "Ambition for the posting (" + name + "): not achieved.\n"; }
    g.ambition = -1; g.ambState = 0; g.ambDay = -1; g.ambBase = 0;
    return out;
}

// ============================================================================ YOUR AGENTS' REQUESTS
void Sim::agentAskDawn() {
    if (training() || g.phase != PH_PLAY || g.scenario) return;
    if (g.askNext < 0) { g.askNext = g.day + 25 + r().n(20); return; }
    if (g.day < g.askNext) return;
    for (auto& d : g.decisions) if (d.kind == DK_AGENTASK) return;
    std::vector<Person*> v;
    for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0 && p.meetings >= 2) v.push_back(&p);
    g.askNext = g.day + 30 + r().n(25);
    if (v.empty()) return;
    Person* p = v[r().n((int)v.size())];
    int kind = r().n(4);
    std::string n = p->codename, cur = T().currency;
    int ask = std::max(P(10), p->salary / 2);
    switch (kind) {
        case 0:
            addDecision(DK_AGENTASK, p->id * 8 + 0, n + " wants more money",
                        gx(p, n + " says that what he risks is worth more than he is paid, and asks for his monthly payment to be raised by " + fstr("%d %s", ask, cur.c_str()) + ".\n\n"
                              "Agreeing makes him more committed and costs the station every month. Half of it is a compromise. Refusing saves the money; a man who feels underpaid takes less care and may look for money elsewhere."),
                        {"Agree to the full rise", "Offer half", "Refuse"});
            break;
        case 1:
            addDecision(DK_AGENTASK, p->id * 8 + 1, n + " wants to stop for a while",
                        gx(p, n + " is frightened. He asks to stop work for two months: no meetings, no documents.\n\n"
                              "Agreeing calms him, and you lose two months of his material. Persuading him to go on works if he trusts you; if he does not, he goes on frightened, and frightened men make mistakes. Insisting keeps the material coming at a price."),
                        {"Agree: two months without meetings", "Persuade him to go on", "Insist that he goes on"});
            break;
        case 2:
            addDecision(DK_AGENTASK, p->id * 8 + 2, n + " asks for help at home",
                        gx(p, n + "'s child is ill, and the medicine the doctors want is hard to get. He asks whether you can help.\n\n"
                              "Centre can obtain it through its own channels (slow, and Centre will expect gratitude in his work). You can pay for it from station funds (" + fstr("%d %s", P(30), cur.c_str()) + "). Or you can tell him it is not your affair."),
                        {"Ask Centre to obtain it", fstr("Pay for it from station funds (%d %s)", P(30), cur.c_str()), "Tell him it is not your affair"});
            break;
        default:
            addDecision(DK_AGENTASK, p->id * 8 + 3, n + " asks for a promise",
                        gx(p, n + " wants your word that if it goes wrong he will be brought out, and his family with him.\n\n"
                              "A promise steadies him, and he will expect it kept: if he is ever arrested and was not brought out, Centre will hear about the promise. Asking Centre for a formal escape plan takes time and paperwork. Telling him the truth (that nobody can promise that) costs his confidence, but nothing later."),
                        {"Give him your word", "Ask Centre for a formal escape plan (2 hours of paperwork)", "Tell him nobody can promise that"});
            break;
    }
}

void Sim::agentAskDecide(const Decision& d, int option) {
    Person* p = person(d.ref / 8);
    if (!p || p->stage != AGENT) return;
    int kind = d.ref % 8;
    std::string n = p->codename, res;
    auto commit = [&](float x) { p->commitment = clampf(p->commitment + x, 0, 100); };
    auto rapp = [&](float x) { p->rapport = clampf(p->rapport + x, 0, 100); };
    auto stress = [&](float x) { p->stress = clampf(p->stress + x, 0, 100); };
    int ask = std::max(P(10), p->salary / 2);
    switch (kind) {
        case 0:
            if (option == 0) { p->salary += ask; commit(10); rapp(4); res = "His payment has been raised. He was grateful, and said so."; }
            else if (option == 1) { p->salary += ask / 2; commit(3); res = "He took the half, without much grace."; }
            else { commit(-10); rapp(-6); stress(6); res = "He accepted it, outwardly. He did not look at you for the rest of the meeting."; }
            break;
        case 1:
            if (option == 0) {
                stress(-25); rapp(5);
                if (p->nextMeet >= 0) p->nextMeet = std::max(p->nextMeet, g.day + 60);
                p->sickUntil = std::max(p->sickUntil, g.day + 60);
                res = "He is to lie low for two months. He was visibly relieved.";
            } else if (option == 1) {
                if (p->rapport >= 50) { stress(-10); rapp(2); res = "He trusts you, and listened. He will go on, more calmly."; }
                else { stress(10); res = "He agreed to go on, because you asked. He is not persuaded, and it shows."; }
            } else { stress(15); commit(-6); res = "He will go on. He is more frightened than before, and less willing."; }
            break;
        case 2:
            if (option == 0) {
                g.paperwork += 1; commit(8); rapp(6);
                p->warn.push_back("thanked you for the medicine Centre obtained");
                res = "Centre has agreed. The medicine will reach him through the next meeting. Centre will expect it to show in his work.";
            } else if (option == 1) {
                money(-P(30), "Medicine for " + n + "'s child");
                commit(6); rapp(10);
                res = "You paid. He will not forget it.";
            } else { rapp(-12); commit(-6); res = "He said he understood. He did not."; }
            break;
        default:
            if (option == 0) { commit(8); stress(-12); p->file.push_back(pad(fmtShort(g.day), 11) + "You gave him your word that he would be brought out if it went wrong."); res = "He has your word. Keep it."; }
            else if (option == 1) {
                g.paperwork += 2; stress(-8); commit(4);
                if (p->exfil == 0) p->exfil = 1;
                res = "Centre has been asked for his travel documents. He was told a plan is being made.";
            } else { rapp(-5); stress(4); res = "He thanked you for your honesty, and looked older for it."; }
            break;
    }
    file(*p, "REQUEST: " + d.title.substr(n.size() + 1) + ". " + res);
    say("REQUEST FROM " + n + ": " + res);
}
