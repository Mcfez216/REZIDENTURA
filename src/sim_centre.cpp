// sim_centre.cpp - the summons to Moscow, the week's newspaper, and how documents are photographed.
//
// THE CENTRE VISIT. Every eighteen months or so of a tour, an officer is called home for consultations: a week at
// Yasenevo, a debrief before the department, a dinner, and a conversation with Directorate K about the station.
// How you present the station's work, whether you cultivate the men who will decide your next posting, and what you
// say about your colleagues all go on file. A rosy account is remembered when the tour is graded; a doubt about a
// colleague who really is working for the other side ends his career.
//
// THE NEWSPAPER. Each Sunday the city's paper: the week's history at its head (the theatre's own and the world's), and
// what the adversary has let the newspapers print about your own business - an arrest, an expulsion.
#include "sim.h"
static std::string upperS(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

static const char* const PAPER[] = {"Pravda (airmail edition)", "The London Evening Post", "Wiener Tagesblatt", "The Delhi Herald", "The Washington Courier", "Berliner Abendblatt", "Bonner Rundschau", "Berliner Abendblatt", "The Helsinki Evening Courier", "Il Corriere della Capitale", "Le Courrier de Paris"};
static std::string paperPrice(int th, int y) {
    switch (th) {
        case TH_LONDON: return y < 1971 ? "Price fourpence" : "Price 3p";
        case TH_VIENNA: return "Preis S 4,-";
        case TH_DELHI: return "Price 25 Paise";
        case TH_WASHINGTON: return "Price 25 cents";
        case TH_BERLIN1: case TH_BERLIN2: return "Preis 50 Pf";
        case TH_BONN: return "Preis 1,20 DM";
        case TH_HELSINKI: return "Hinta 60 p";
        case TH_ROME: return y < 1976 ? "Lire 150" : "Lire 250";
        case TH_PARIS: return "Prix 3,50 F";
        default: return "Цена 3 коп.";
    }
}

void Sim::centreDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY) return;
    if (g.lastCentreVisit < 0) { g.lastCentreVisit = g.postStart; return; }
    if (g.day - g.lastCentreVisit < 520 || g.postEnd - g.day < 60 || !pct(3)) return;
    for (auto& d : g.decisions) if (d.kind == DK_CENTRE) return;
    g.lastCentreVisit = g.day;
    addDecision(DK_CENTRE, 0, "Summoned to Moscow for consultations",
        "A cable from the department: you are to come home for a week of consultations. Yasenevo, the debrief before the department, the dinners, and an hour with Directorate K, who ask every officer the same questions about his station.\n\n"
        "The department will hear your account of the station's work. How do you give it?",
        {"Frankly: what went well, and what did not",
         "In the best light: the successes, and the failures as somebody else's",
         "Briefly, and spend the week cultivating the men who decide postings (dinners, a gift from abroad)",
         "Frankly, and tell Directorate K of the doubts you have about a colleague"});
}

void Sim::centreDecide(int option) {
    std::string t;
    switch (option) {
        case 0:
            g.standCentre = clampf(g.standCentre + (g.mValue > 0 || g.totValue > 100 ? 3.f : -2.f), 0, 100);
            g.gloss = std::max(0, g.gloss - 1);
            t = "You gave the department the station as it is. The head of department said little, and wrote a good deal. Frankness is not always rewarded at once; it is remembered when it matters.";
            break;
        case 1:
            g.standCentre = clampf(g.standCentre + 5, 0, 100);
            g.gloss++;
            t = "The department liked what it heard. It will remember it, too, and if the tour's record does not bear it out, it will remember that you said otherwise.";
            break;
        case 2: {
            int cost = std::min(g.funds, (int)std::lround(P(60)));
            if (cost > 0) money(-cost, "Gifts and hospitality, Moscow");
            g.patron = clampf(g.patron + 9, 0, 100);
            g.standCentre = clampf(g.standCentre - 1, 0, 100);
            t = fstr("A short account of the station, and a long week of dinners. Your patron's circle knows your name better now. (%d %s in gifts and hospitality.)", cost, T().currency);
            break;
        }
        default: {
            g.standCentre = clampf(g.standCentre + 1, 0, 100);
            Officer* mole = nullptr;
            for (auto& o : g.officers) if (o.mole && !o.gone) mole = &o;
            if (mole && pct(55)) {
                mole->gone = true;
                g.standCentre = clampf(g.standCentre + 8, 0, 100);
                t = "Directorate K listened, and asked you to say it again, slowly. A week after your return " + mole->title() + " was recalled to Moscow 'for family reasons'. He did not come back. The station has been given no explanation.";
            } else if (mole) {
                t = "Directorate K listened politely and wrote nothing down that you could see. Nothing has happened since. Perhaps nothing will.";
            } else {
                g.standRez = clampf(g.standRez - 6, 0, 100);
                for (auto& o : g.officers) if (!o.gone && o.role != ROLE_REZIDENT) o.friendship = clampf(o.friendship - 8, 0, 100);
                t = "Directorate K took note. Back at the station, the officers are a little cooler with you than before: word of the accusation has spread, and the officer you named was innocent.";
            }
        }
    }
    g.fatigue = clampf(g.fatigue - 25, 0, 100);       // a week at home rests a man, whatever else it does
    cable("Department", "The consultations", t);
}

/** The week's newspaper: the masthead, the headline, and the stories. */
std::vector<std::string> Sim::newspaper() const {
    std::vector<std::string> v;
    Date d = dateOf(g.day);
    v.push_back(PAPER[std::max(0, std::min(N_THEATRE - 1, g.theatre))]);
    std::string head, body;
    // the week's history, the city's own first
    const Theatre& t = T();
    for (int back = 0; back < 10 && head.empty(); back++) {
        Date x = dateOf(g.day - back);
        for (auto& h : t.hist) if (h.y == x.y && h.m == x.m && h.d == x.d && h.title && *h.title) { head = h.title; body = h.text; }
        if (head.empty() && g.world) for (auto& h : WORLD_HIST) if (h.y == x.y && h.m == x.m && h.d == x.d) { head = h.title; body = h.text; }
    }
    // what the adversary has let the papers print of your own business
    std::vector<std::string> stories;
    for (auto& p : g.persons)
        if (p.stage == ARRESTED && p.lastContact >= g.day - 21)
            stories.push_back(std::string("CLERK CHARGED\n") + p.name + fstr(", %d, ", p.age) + p.job + ", " + p.employer + ", appeared in court this week charged under the secrets laws. The prosecution said he had passed documents to the representative of a foreign power. He was remanded in custody.");
    for (auto& o : g.officers)
        if (o.gone && o.lastAct >= g.day - 21 && o.role != ROLE_REZIDENT)
            stories.push_back("DIPLOMAT LEAVES\nA member of the Soviet mission, " + o.name + ", has left the country at short notice. The ministry declined to comment on reports that his departure was requested.");
    for (size_t i = 0; i < g.echoes.size() && i < g.echoDays.size(); i++)           // what your own material did, as the papers saw it
        if (g.echoDays[i] <= g.day && g.echoDays[i] > g.day - 14) stories.insert(stories.begin(), g.echoes[i]);
    bool special = g.extraDay >= 0 && g.day - g.extraDay < 7 && !g.extraHead.empty();
    if (special) { if (!head.empty()) stories.insert(stories.begin(), upperS(head) + "\n" + body); head = "\x01" + g.extraHead; body = g.extraBody; }
    if (head.empty() && !stories.empty()) { head = stories[0].substr(0, stories[0].find('\n')); body = stories[0].substr(stories[0].find('\n') + 1); stories.erase(stories.begin()); }
    if (head.empty()) {
        static const char* const QUIET[][2] = {
            {"A QUIET WEEK IN THE CAPITAL", "Parliament sat, the weather held, and the city's newspapers found little to say. Readers' letters complained of the buses."},
            {"PRICES RISE AGAIN", "Shopkeepers report that the cost of bread, coffee and coal has gone up for the third month running. The government blames the world markets."},
            {"STRIKE THREAT AT THE DOCKS", "Union leaders say their members will walk out at the end of the month unless the employers improve their offer. Talks continue."},
            {"NEW EMBASSY RECEPTION SEASON", "The diplomatic corps opened its autumn round of receptions with an evening at the Swedish residence. Your correspondent counted three ministers and no news."}};
        int k = (int)((uint32_t)(g.day / 7 * 2654435761u) % 4);
        head = QUIET[k][0]; body = QUIET[k][1];
    }
    v.push_back((special ? fmtDay(g.extraDay) : fmtDay(g.day - (d.dow + 1) % 7)) + "   -   " + paperPrice(g.theatre, d.y));          // the Sunday edition, or the special one
    v.push_back(head);
    v.push_back(body);
    for (size_t i = 0; i < g.wire.size(); i++)
        if (g.wireDay[i] >= g.day - 14) {
            size_t nl = g.wire[i].find('\n');
            std::string city = g.wire[i].substr(0, nl), story = nl == std::string::npos ? std::string() : g.wire[i].substr(nl + 1);
            if (city != T().city) stories.push_back("SPY CHARGED IN " + upperS(city) + "\n" + story + " (From our correspondent.)");
        }
    if (stories.size() > 3) stories.resize(3);
    for (auto& s : stories) v.push_back(s);
    auto ads = adsInPaper();
    if (!ads.empty()) {
        std::string col = "PERSONAL";
        for (auto& a : ads) col += "\n" + a;
        v.push_back(col);
    }
    v.push_back(std::string("WEATHER\n") + (g.forecast.empty() ? std::string("Changeable.") : g.forecast));
    return v;
}

/** Every Monday: a short account of the week just gone, so that nothing slips past unnoticed. */
void Sim::weekReview() {
    if (training() || g.scenario || g.phase != PH_PLAY || g.day - g.postStart < 7) return;
    int from = g.day - 7;
    int met = 0, newPeople = 0, graded = 0, spent = 0, watched = 0;
    for (auto& p : g.persons) { if (p.lastContact >= from && p.lastContact < g.day) met++; if (p.firstDay >= from && p.firstDay < g.day) newPeople++; }
    for (auto& r : g.rolls) if (r.state == R_GRADED && r.stateDay >= from) graded++;
    for (auto& l : g.ledger) if (l.day >= from && l.amt < 0) spent -= l.amt;
    for (auto it = g.reports.lower_bound(from); it != g.reports.end() && it->first < g.day; ++it)
        for (auto& l : it->second) if (l.find("SURVEILLANCE") != std::string::npos || l.find("POSSIBLE surveillance") != std::string::npos) { watched++; break; }
    int due = 0;
    for (auto& p : g.persons) if (p.stage == AGENT && p.nextMeet >= g.day && p.nextMeet < g.day + 7 && p.handler == 0) due++;
    std::string s = fstr("Contacts and agents met: %d.   New names: %d.   Items of material graded: %d.\n", met, newPeople, graded)
                  + fstr("Spent from the safe: %d %s (%d left).\n", spent, T().currency, g.funds)
                  + (watched ? fstr("Surveillance was seen on %d day(s).\n", watched) : std::string("No surveillance was seen.\n"))
                  + fstr("Reports outstanding: %.0f hours.   Fatigue: %d.\n", std::ceil(g.paperwork), (int)std::lround(g.fatigue))
                  + (due ? fstr("\nThis week: %d agreed meeting(s) of your own. They are in the Planner, in red.", due) : std::string("\nThis week: no agreed meetings of your own."));
    Cable c;
    c.day = g.day; c.from = "Your notebook"; c.subject = "The week in review"; c.body = s; c.read = false;
    g.cables.push_back(c);
}

