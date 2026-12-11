// sim_family.cpp - the officer's family, the illegal's life, and the friends' service.
//
// FAMILY. An officer abroad has a wife with him and, usually, children: schools to choose (the Embassy's, or a
// boarding school at home - which Centre likes, because a family at home is a guarantee), illnesses, a teenager who
// discovers Western records, a wife who wants work or makes a friend, parents ageing in Moscow. Each is a decision; each
// moves the home, the standing, the purse, and now and then the security of the station.
//
// ILLEGALS. An officer under a false identity, with no Embassy, no colleagues and no diplomatic passport: he lives by his
// legend (a business, a past, papers) and talks to Centre only by radio and dead drops. The other side has no reason to
// watch him, until it does; and when it catches him he is not declared persona non grata but arrested - prison, and
// perhaps, years later, an exchange on a bridge.
//
// THE FRIENDS. An officer of the GDR's foreign intelligence (the HVA of the Ministry for State Security): the same trade,
// his own service's words for it, a native's German, and a head start in the two Germanies.
#include "sim.h"

static const char* const BOY[] = {"Sasha", "Misha", "Kolya", "Dima", "Vanya", "Seryozha", "Andryusha", "Petya"};
static const char* const GIRL[] = {"Masha", "Natasha", "Lena", "Olya", "Tanya", "Katya", "Ira", "Sveta"};
static const char* const BOY_DE[] = {"Thomas", "Jens", "Uwe", "Frank", "Ralf", "Stefan"};
static const char* const GIRL_DE[] = {"Anja", "Katrin", "Silke", "Petra", "Ines", "Kerstin"};

// ============================================================================ the friends' words for things
std::string Sim::agencyText(const std::string& s) const {
    if (g.agency != 2 || s.empty()) return s;
    static const std::pair<const char*, const char*> R[] = {
        {"First Chief Directorate", "Main Directorate A"}, {"the Committee", "the Ministry"}, {"KGB", "MfS"}, {"Yasenevo", "Normannenstrasse"},
        {"rezidentura", "Residentur"}, {"Rezidentura", "Residentur"}, {"REZIDENT", "RESIDENT"}, {"Rezident", "Resident"}, {"Lefortovo", "Hohenschoenhausen"},
        {"recalled to Moscow", "recalled to Berlin"}, {"home to Moscow", "home to Berlin"}, {"Directorate K", "Department IX"}, {"Line KR", "the security section"},
        {"CENTRE", "ZENTRALE"}, {"Centre", "the Zentrale"}, {"comrade", "Genosse"}, {"roubles", "marks"}};
    std::string o = s;
    for (auto& r : R) {
        size_t p = 0, n = strlen(r.first);
        while ((p = o.find(r.first, p)) != std::string::npos) { o.replace(p, n, r.second); p += strlen(r.second); }
    }
    // "the the Zentrale" where the English already had an article
    for (const char* dup : {"the the Zentrale", "The the Zentrale"}) { size_t p; while ((p = o.find(dup)) != std::string::npos) o.replace(p, strlen(dup), dup[0] == 'T' ? "The Zentrale" : "the Zentrale"); }
    return o;
}

// ============================================================================ the family
void Sim::familySetup(int kids) {
    g.kids.clear();
    int n = kids >= 0 ? std::min(kids, 3) : (int)(g.seed % 3);      // none, one or two (or as chosen)
    bool de = g.agency == 2;
    for (int i = 0; i < n; i++) {
        Kid k;
        k.girl = r().n(2) == 0;
        k.name = k.girl ? (de ? GIRL_DE[r().n(6)] : GIRL[r().n(8)]) : (de ? BOY_DE[r().n(6)] : BOY[r().n(8)]);
        k.born = g.day - 365 * (2 + r().n(9)) - r().n(300);
        k.school = 0;
        g.kids.push_back(k);
    }
    g.parentsHealth = 70 + r().n(25);
    g.familyNext = g.day + 60 + r().n(60);
}

int Sim::kidAge(const Kid& k) const { return (g.day - k.born) / 365; }

void Sim::familyDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY) return;
    if (g.illegal) {        // the legend wears under their attention, and holds while the business is kept up
        g.legend = clampf(g.legend - std::max(0.f, g.you.heat - 25) * 0.03f + (g.cover - 55) * 0.006f, 0, 100);
        if (g.legend < 40 && !(g.famFlags & 8)) { g.famFlags |= 8; cable("Centre", "Your legend", "The radio traffic you send suggests the other side's interest in you is growing. Your legend will not stand much more attention. Keep the business going, keep your head down, and think about how you would get out."); }
    }
    if (g.familyNext < 0) { g.familyNext = g.day + 60 + r().n(60); if (g.kids.empty() && g.parentsHealth == 0) familySetup(); return; }
    if (g.day < g.familyNext) return;
    for (auto& d : g.decisions) if (d.kind == DK_FAMILY) return;
    g.familyNext = g.day + 70 + r().n(80);
    g.parentsHealth = std::max(0, g.parentsHealth - 3 - r().n(4));
    // what comes up: the first that applies, from a shuffled list
    std::vector<int> ev = {0, 1, 2, 3, 4, 5, 6};
    for (int i = 6; i > 0; i--) std::swap(ev[i], ev[r().n(i + 1)]);
    for (int e : ev) {
        Kid* k = nullptr;
        if (e == 0) { for (auto& x : g.kids) if (x.school == 0 && (kidAge(x) == 7 || kidAge(x) == 14) && !(g.famFlags & (1 << (kidAge(x) == 7 ? 0 : 1)))) k = &x;
            if (!k || !g.wifeHere) continue;
            g.famFlags |= 1 << (kidAge(*k) == 7 ? 0 : 1);
            addDecision(DK_FAMILY, 0, k->name + "'s schooling",
                k->name + fstr(" is %d. ", kidAge(*k)) + "The Embassy school takes children to the eighth class; after that, and for many before, there is a boarding school at home, with your parents to visit at weekends.\n\n"
                "Your wife wants " + (k->girl ? "her" : "him") + " here. The department likes officers whose children are at home: it is regarded as a guarantee of their return.",
                {"Keep " + k->name + " here, at the Embassy school (home life better)", "Send " + std::string(k->girl ? "her" : "him") + " home to school (home life much worse; Centre approves)"});
            g.famKid = (int)(k - &g.kids[0]);
            return;
        }
        if (e == 1) { for (auto& x : g.kids) if (x.school == 0) k = &x;
            if (!k || !g.wifeHere) continue;
            g.famKid = (int)(k - &g.kids[0]);
            addDecision(DK_FAMILY, 1, k->name + " is ill",
                k->name + " has had a fever for four days and the Embassy doctor wants a specialist. There is a good hospital here, with local doctors and local questions; or your wife can fly home with " + (k->girl ? "her" : "him") + " for three weeks.",
                {fstr("The hospital here (about %d %s; local questions)", P(40), T().currency), "Your wife flies home with " + std::string(k->girl ? "her" : "him") + " (three weeks alone)"});
            return;
        }
        if (e == 2) { for (auto& x : g.kids) if (x.school == 0 && kidAge(x) >= 13) k = &x;
            if (!k) continue;
            g.famKid = (int)(k - &g.kids[0]);
            addDecision(DK_FAMILY, 2, "A word about " + k->name,
                std::string(g.illegal ? "A neighbour" : "The security officer") + " mentions, as if in passing, that " + k->name + " has been seen with " + (k->girl ? "a local boy" : "local boys") + " at a record shop, and has a radio tuned to the Western stations. "
                "Nothing has happened. Things like this go in files.",
                {"Send " + std::string(k->girl ? "her" : "him") + " home to school at once (home life much worse; your chief approves)", "Talk to " + std::string(k->girl ? "her" : "him") + ", and let it go (your chief frowns)", fstr("Smooth it over: a word, and a bottle, in the right place (about %d %s)", P(15), T().currency)});
            return;
        }
        if (e == 3) { if (!g.wifeHere || g.wifeWorks || g.illegal) continue;
            addDecision(DK_FAMILY, 3, "Your wife and the Embassy",
                "Your wife is tired of the flat and the other wives' gossip. There is a post in the Embassy's typing pool (small pay, the building, people to talk to) and she would like it.",
                {"Of course (home life much better)", "Better not: the building is the building (home life worse)"});
            return;
        }
        if (e == 4) { if (!g.wifeHere) continue;
            addDecision(DK_FAMILY, 4, "Your wife's new friend",
                "Your wife has met a local woman at the market: charming, curious, interested in everything about the Soviet Union and generous with invitations. Her husband works at a ministry.",
                {"Encourage it: the husband may be worth knowing", "Tell your wife to drop her", std::string(g.illegal ? "Ask the Zentrale's advice by radio" : "Report it to the security officer")});
            return;
        }
        if (e == 5) { if (g.parentsHealth > 45 || (g.famFlags & 4)) continue;
            g.famFlags |= 4;
            addDecision(DK_FAMILY, 5, "Your mother",
                "A telegram from your sister: your mother has had a stroke and is in hospital. The doctors are hopeful, and also say that it is good to have the family near. Compassionate leave would take you out of the station for two weeks.",
                {"Ask for compassionate leave (two weeks away from the station)", fstr("Stay: send money, and write (about %d %s; home life worse)", P(20), T().currency)});
            return;
        }
        if (e == 6) { if (!g.wifeHere || g.home > 55) continue;
            addDecision(DK_FAMILY, 6, "At home, again",
                "It is the anniversary of your wedding, and you had forgotten until this morning. The evenings you have been out have been noticed, and counted.",
                {"Take the evening off: dinner, flowers, the whole thing (home life much better)", "A present, and the evening at work as planned (a little better)"});
            return;
        }
    }
}

void Sim::familyDecide(int ref, int option) {
    Kid* k = g.famKid >= 0 && g.famKid < (int)g.kids.size() ? &g.kids[(size_t)g.famKid] : nullptr;
    std::string t;
    switch (ref) {
        case 0:
            if (option == 0) { g.home = clampf(g.home + 8, 0, 100); t = "The Embassy school it is. Your wife is happy; the department is told, and says nothing."; }
            else { if (k) k->school = 1; g.home = clampf(g.home - 14, 0, 100); g.standCentre = clampf(g.standCentre + 2, 0, 100); t = "The flat is quieter. Your wife does not talk about it. The department notes, approvingly, that the family's ties to home are strong."; }
            break;
        case 1:
            if (option == 0) {
                int cost = std::min(g.funds, (int)std::lround(P(40)));
                if (cost > 0) money(-cost, "Hospital fees (family)");
                g.home = clampf(g.home + 4, 0, 100);
                heat(1);
                t = fstr("A week in hospital, a specialist, and good care. Local doctors asked the usual questions, and somebody will have read the answers. (%d %s)", cost, T().currency);
            } else { g.wifeHere = false; g.wifeBack = g.day + 21; g.home = clampf(g.home - 6, 0, 100); t = "Your wife flew home with the child. For three weeks the flat is empty in the evenings, and you sleep badly."; }
            break;
        case 2:
            if (option == 0) { if (k) k->school = 1; g.home = clampf(g.home - 12, 0, 100); g.standRez = clampf(g.standRez + 2, 0, 100); t = "Sent home on the next flight. Your wife cried at the airport. The station approves."; }
            else if (option == 1) { g.home = clampf(g.home + 3, 0, 100); g.standRez = clampf(g.standRez - 3, 0, 100); heat(1); t = "A long talk, and the radio stays. The security officer has written something in his file, and you are in it."; }
            else { int cost = std::min(g.funds, (int)std::lround(P(15))); if (cost > 0) money(-cost, "Hospitality"); g.standRez = clampf(g.standRez - 1, 0, 100); t = "A word, a bottle of the good cognac, and the matter is forgotten: for now."; }
            break;
        case 3:
            if (option == 0) { g.wifeWorks = true; g.home = clampf(g.home + 12, 0, 100); t = "Your wife starts in the typing pool on Monday. She is happier than she has been for a year."; }
            else { g.home = clampf(g.home - 7, 0, 100); t = "She took it well, she said."; }
            break;
        case 4:
            if (option == 0) {
                Person c = makePerson(POLITICAL, 0.35f);       // a friendship that may not have begun by chance
                c.stage = SPOTTED; c.firstDay = g.day; c.lastContact = g.day; c.meetings = 1;
                g.persons.push_back(c);
                Person& p = g.persons.back();
                file(p, "Met through your wife's friendship with his wife. A dinner, then another.");
                g.home = clampf(g.home + 3, 0, 100);
                t = "Two dinners later, you know the husband: " + p.name + ", " + p.job + ", " + p.employer + ". He is in your contacts. Whether the friendship began by chance is a question you will have to answer.";
            } else if (option == 1) { g.home = clampf(g.home - 6, 0, 100); t = "Your wife dropped her, and has not forgiven you."; }
            else { g.standRez = clampf(g.standRez + 2, 0, 100); g.home = clampf(g.home - 3, 0, 100); t = g.illegal ? "The answer came back in the next broadcast: break it off, politely." : "The security officer thanked you, took the name, and told your wife's friend's name to Centre. Your wife has found out, and is cool."; }
            break;
        case 5:
            if (option == 0) { g.leaveFrom = g.day + 1; g.leaveTo = g.day + 14; g.home = clampf(g.home + 10, 0, 100); g.parentsHealth = 60; t = "Two weeks at home, by your mother's bed. She knew you. The station manages without you, and makes sure you know it."; }
            else { g.home = clampf(g.home - 10, 0, 100); g.parentsHealth = 40; int c = std::min(g.funds, (int)std::lround(P(20))); if (c > 0) money(-c, "Sent home"); t = "You stayed. Your sister writes that mother asks for you."; }
            break;
        case 6:
            if (option == 0) { g.home = clampf(g.home + 15, 0, 100); g.fatigue = clampf(g.fatigue - 10, 0, 100); t = "Dinner at the place by the river, flowers, and no talk of work. Your wife laughed for the first time in weeks."; }
            else { g.home = clampf(g.home + 4, 0, 100); t = "The present was well chosen. The evening was not."; }
            break;
    }
    cable("Home", "Family", t);
}

std::string Sim::familyText() const {
    std::string s = "THE FAMILY\n";
    s += std::string("  Your wife: ") + (g.wifeHere ? "here with you" : "away") + (g.wifeWorks ? ", working in the Embassy's typing pool" : "") + ".\n";
    if (g.kids.empty()) s += "  No children.\n";
    for (auto& k : g.kids) s += "  " + k.name + fstr(", %d, ", kidAge(k)) + (k.school ? "at boarding school at home" : "here with you") + ".\n";
    s += std::string("  Your parents: ") + (g.parentsHealth > 70 ? "well" : g.parentsHealth > 45 ? "getting old" : "in poor health") + ".\n";
    return s;
}

// ============================================================================ the illegal
static const char* const LEGEND_JOB[] = {"a dealer in jukeboxes and slot machines", "a photographer with a small studio", "an importer of Swiss watches", "a teacher of languages",
                                         "a buyer for a firm of furniture makers", "a commercial artist", "a radio repairman with his own shop", "a travelling salesman in office machines"};
void Sim::afterPosting() {
    const Theatre& t = T();
    if (t.training) return;
    if (g.agency == 2 && (g.theatre == TH_BONN || g.theatre == TH_BERLIN1 || g.theatre == TH_BERLIN2))
        g.you.heat = g.you.peakHeat = clampf(g.you.heat * 0.8f, 0, 80);      // one German among sixty million: the BfV has no reason to look
    if (g.illegal) {
        bool f = false;
        g.legendName = personName(true, f);                     // a man's name, for a man's papers
        g.legendJob = LEGEND_JOB[r().n(8)];
        illegalSetup();
    }
}

void Sim::illegalSetup() {
    // no station: no Rezident, no security officer, no colleagues - Centre by radio and dead drop
    g.officers.clear();
    g.you.heat = g.you.peakHeat = clampf(g.you.heat * 0.25f, 0, 80);
    g.legend = 75; g.famFlags &= ~8;
    g.cover = 80;
    cable("Centre", "Your legend", "You are " + g.legendName + ", " + g.legendJob + ". The papers are good, the past will stand some checking, and the business must actually run: a man who sells nothing is noticed. "
          "You have no diplomatic passport. If they take you, they will not expel you: they will try you.\n\nNobody at the Embassy knows you exist. Do not go near it.\n\nCENTRE");
}
/** Caught: not an expulsion, an arrest. */
void Sim::illegalCaught(const std::string& text) {
    if (interroStart(1, "ARRESTED", text)) return;           // questioned first; the court comes after (sim_service.cpp)
    int years = 4 + r().n(7);
    bool swapped = pct(55);
    std::string end = "You were arrested. The legend held for a day; then they had your real name, from somewhere.\n\n" + text +
        fstr("\n\nThe court gave you %d years. ", years + 4) +
        (swapped ? fstr("After %d of them, on a cold morning, you were driven to a bridge, walked across it past a man walking the other way, and met on the far side by men you had never seen, who called you by your own name.", years)
                 : std::string("You served them. When you came home the country had changed, and the department that had sent you had other men's names on its doors."));
    finishCareer(swapped ? "EXCHANGED ON THE BRIDGE" : "PRISON", end);
}
