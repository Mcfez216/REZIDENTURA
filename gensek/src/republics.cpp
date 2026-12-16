// republics.cpp - the Soviet republics, one by one. Each has its own needs, its own memory of wrongs and its own road
// towards the door: restless, then protests, then a popular front, then sovereignty, then a demand to leave the Union.
#include "game.h"
#include <cmath>

namespace gs {

const std::vector<NeedDef> NEEDS = {
    {"bread", "Bread", "Enough to eat: the Union's food supply.", "Send grain", "Grain from the state reserve for the republic's shops."},
    {"goods", "Goods and housing", "Flats, shoes, refrigerators: the Union's consumer goods, and what has been built here.", "Build flats and shops", "A housing and shops programme for the republic."},
    {"work", "Work and investment", "Factories, roads and jobs in the republic. Investment wears off over the years.", "Invest in industry", "New factories, a power station, a road."},
    {"lang", "Language and culture", "Schools, papers and theatre in their own tongue. Korenizatsiya and native leaders help; russification hurts.", "Respect the language", "Native-language schools, a publishing house, the national theatre reopened."},
    {"faith", "Faith", "Churches and mosques left in peace. Militant atheism hurts; the Concordat helps.", "Leave the faithful in peace", "Reopen places of worship and leave the clergy alone."},
    {"land", "Land and water", "Their rivers, fields and air: hurt by the Aral Sea, the test site, the dust bowl and Chernobyl.", "Clean up the land", "Shelter belts, water treatment, a halt to the worst of the damage."},
    {"self", "Self-rule", "Their own people running their own republic: a native First Secretary, sovereignty laws and less fear.", "Grant more powers", "Let the republic's Council of Ministers decide more for itself."},
    {"safety", "Security", "Protection from old enemies across the border. A strong army, and calm in the world.", "Station more troops", "Reinforce the frontier garrisons."},
};
const NeedDef* needDef(const Str& id) { for (auto& n : NEEDS) if (n.id == id) return &n; return nullptr; }

std::vector<std::pair<Str,double>> needsOf(const Str& id) {
    static const std::map<Str, std::vector<std::pair<Str,double>>> P = {
        {"UKR", {{"bread",1.3},{"lang",1.1},{"goods",0.8}}},
        {"BLR", {{"goods",1.0},{"land",0.9},{"work",0.8}}},
        {"GEO", {{"lang",1.3},{"self",1.2},{"goods",0.7}}},
        {"ARM", {{"safety",1.3},{"lang",1.0},{"work",0.8}}},
        {"AZE", {{"faith",1.0},{"work",1.0},{"self",0.9}}},
        {"KAZ", {{"land",1.2},{"lang",1.0},{"work",0.9}}},
        {"UZB", {{"land",1.2},{"faith",1.0},{"work",1.0}}},
        {"TKM", {{"land",1.1},{"faith",1.0},{"bread",0.8}}},
        {"KGZ", {{"work",1.1},{"land",1.0},{"faith",0.8}}},
        {"TJK", {{"faith",1.2},{"work",1.1},{"bread",0.8}}},
        {"MDA", {{"lang",1.3},{"bread",0.9},{"goods",0.8}}},
        {"EST", {{"self",1.3},{"lang",1.2},{"goods",0.9}}},
        {"LAT", {{"lang",1.3},{"self",1.1},{"goods",0.9}}},
        {"LIT", {{"faith",1.2},{"self",1.2},{"lang",1.0}}},
        // the satellites
        {"POL", {{"faith",1.3},{"self",1.2},{"bread",0.9}}},
        {"HUN", {{"self",1.3},{"goods",1.0},{"faith",0.8}}},
        {"CZE", {{"self",1.3},{"goods",1.0},{"lang",0.8}}},
        {"GDR", {{"goods",1.3},{"self",1.0},{"safety",0.8}}},
        {"ROM", {{"bread",1.1},{"self",1.1},{"lang",0.9}}},
        {"BUL", {{"goods",1.0},{"work",1.0},{"faith",0.8}}},
        {"MNG", {{"land",1.0},{"work",1.0},{"faith",0.9}}},
        {"YUG", {{"self",1.4},{"goods",1.0},{"lang",0.9}}},
        {"ALB", {{"self",1.2},{"bread",1.0},{"safety",0.9}}},
        {"FIN", {{"self",1.4},{"lang",1.1},{"goods",0.9}}},
        {"AFG", {{"faith",1.4},{"safety",1.0},{"self",1.0}}},
    };
    auto i = P.find(id);
    if (i != P.end()) return i->second;
    return {{"self",1.1},{"lang",1.0},{"goods",0.9}};
}
Str adjOf(const Str& id) {
    static const std::map<Str,Str> A = {{"UKR","Ukrainian"},{"BLR","Byelorussian"},{"GEO","Georgian"},{"ARM","Armenian"},{"AZE","Azerbaijani"},
        {"KAZ","Kazakh"},{"UZB","Uzbek"},{"TKM","Turkmen"},{"KGZ","Kirghiz"},{"TJK","Tajik"},{"MDA","Moldavian"},{"EST","Estonian"},
        {"LAT","Latvian"},{"LIT","Lithuanian"},{"FIN","Finnish"},{"POL","Polish"},{"ROM","Romanian"},{"MNG","Mongolian"},{"TUR","Turkish"},
        {"IRN","Persian"},{"AFG","Afghan"},{"HUN","Hungarian"},{"CZE","Czech"},{"BUL","Bulgarian"},{"GDR","German"},{"YUG","Yugoslav"}};
    auto i = A.find(id); if (i != A.end()) return i->second;
    Country* c = C(id); return c ? c->n : id;
}
Str capitalOf(const Str& id) {
    static const std::map<Str,Str> K = {{"UKR","Kiev"},{"BLR","Minsk"},{"GEO","Tiflis"},{"ARM","Yerevan"},{"AZE","Baku"},{"KAZ","Alma-Ata"},
        {"UZB","Tashkent"},{"TKM","Ashkhabad"},{"KGZ","Frunze"},{"TJK","Stalinabad"},{"MDA","Kishinev"},{"EST","Tallinn"},{"LAT","Riga"},
        {"LIT","Vilnius"},{"FIN","Helsinki"},{"POL","Warsaw"},{"ROM","Bucharest"},{"MNG","Ulan Bator"}};
    auto i = K.find(id); Str k = i != K.end() ? i->second : (C(id) ? C(id)->n : id);
    if (k == "Stalinabad" && year() >= 1961) k = "Dushanbe";
    if (k == "Tiflis" && year() >= 1936) k = "Tbilisi";
    return k;
}
Str frontName(const Str& id) {
    static const std::map<Str,Str> SAT = {{"POL","Solidarity"},{"CZE","the Prague Spring"},{"HUN","the Petofi Circle"},{"GDR","New Forum"},
        {"ROM","the National Salvation Front"},{"BUL","Ecoglasnost"},{"MNG","the Mongolian Democratic Union"},{"YUG","the Croatian Spring"},{"AFG","the mujahideen"}};
    if (C(id) && C(id)->b == "sat") { auto i = SAT.find(id); return i != SAT.end() ? i->second : "a reform movement"; }
    static const std::map<Str,Str> N = {{"UKR","Rukh"},{"BLR","the Byelorussian Popular Front"},{"GEO","the Round Table"},{"ARM","the Karabakh Committee"},
        {"AZE","the Popular Front of Azerbaijan"},{"KAZ","the Nevada-Semipalatinsk movement"},{"UZB","Birlik"},{"TKM","Agzybirlik"},
        {"KGZ","the Democratic Movement of Kirghizia"},{"TJK","Rastokhez"},{"MDA","the Popular Front of Moldavia"},{"EST","the Popular Front of Estonia"},
        {"LAT","the Popular Front of Latvia"},{"LIT","Sajudis"}};
    auto i = N.find(id); return i != N.end() ? i->second : "a national front";
}
Str unrestName(int s) {
    static const char* N[] = {"Loyal", "Restless", "Protests", "Popular front", "Sovereignty"};
    return N[std::max(0, std::min(4, s))];
}
Str moodName(const Country& c) {
    if (c.b == "sat") { static const char* N[] = {"Loyal", "Restless", "Protests", "Reform movement", "Revolt"}; return N[std::max(0, std::min(4, c.unrest))]; }
    return unrestName(c.unrest);
}
Str unrestText(const Country& c) {
    if (c.b == "sat") switch (c.unrest) {
        case 0: return "Its government follows Moscow's line, and its people keep their heads down.";
        case 1: return "Jokes about the Russians, and long faces at the May Day parade.";
        case 2: return "Strikes in the shipyards and students in the streets of " + capitalOf(c.id) + ".";
        case 3: return frontName(c.id) + " speaks for the country now. Its own Party leaders are wavering.";
        default: return "The government is losing control. Without tanks or concessions, it will leave the bloc.";
    }
    switch (c.unrest) {
        case 0: return "The republic is quiet. Its leaders look to Moscow.";
        case 1: return "Grumbling in the queues and the kitchens. Nothing yet in the streets.";
        case 2: return "Crowds in the squares of " + capitalOf(c.id) + ". Some of its taxes go unpaid.";
        case 3: return frontName(c.id) + " leads the streets, and the local Party is listening to it. Much of its wealth stays at home.";
    }
    return "Its Supreme Soviet has declared sovereignty: its laws come before the Union's, and little of its wealth reaches Moscow. Independence is next.";
}
double unrestRevenue(const Country& c) { static const double R[] = {1, 1, 0.95, 0.85, 0.6}; return R[std::max(0, std::min(4, c.unrest))]; }

double needTarget(const Country& c, const Str& n) {
    auto& st = G.st; const Str& id = c.id; double t = 50;
    if (n == "bread") t = st["food"] * 1.15 - 5;
    else if (n == "goods") t = st["consumer"] * 1.05 + (c.dev - 45) * 0.3;
    else if (n == "work") t = c.dev;
    else if (n == "lang" && c.b == "sat") t = 62 + (G.laws["culture"] == "glasnost" ? 8 : 0) + (G.laws["nation"] == "russify" ? -12 : 0);
    else if (n == "lang") {
        Str l = G.laws["nation"], cu = G.laws["culture"];
        t = l == "koren" ? 72 : l == "russify" ? 28 : l == "sovereign" ? 88 : 50;
        if (cu == "glasnost") t += 8; if (cu == "zhdanov") t -= 8;
        t += c.cadre ? -15 : 8;
    } else if (n == "faith") {
        Str r = G.laws["religion"];
        t = r == "tolerate" ? 75 : r == "godless" ? 25 : r == "managed" ? 55 : 50;
        if (G.laws["culture"] == "glasnost") t += 8;
    } else if (n == "land") {
        t = 72;
        if (G.built.count("aral") && (id == "UZB" || id == "TKM" || id == "KAZ")) t -= 35;
        if (G.built.count("virgin") && id == "KAZ") t -= 10;
        if (id == "KAZ" && st["nuclear"] > 0) t -= 15;
        if (G.fired.count("chernobyl") && (id == "UKR" || id == "BLR")) t -= id == "BLR" ? 38 : 30;
        if (G.laws["agri"] == "agro") t -= 5;
    } else if (n == "self" && c.b == "sat") {
        Str f = G.laws["foreign"];
        t = 52 + (f == "doctrine" ? -15 : f == "newthink" ? 25 : f == "detente" || f == "coexist" ? 6 : 0) + (c.r - 50) * 0.2;
    } else if (n == "self") {
        t = 62 - st["fear"] * 0.35 + (c.cadre ? -22 : 10);
        Str l = G.laws["nation"]; if (l == "sovereign") t += 22; if (l == "russify") t -= 10;
    } else if (n == "safety") t = 35 + st["army"] * 0.45 - (st["tension"] - 50) * 0.2;
    auto i = c.lift.find(n); if (i != c.lift.end()) t += i->second;
    return clamp(t);
}
double contentment(const Country& c) {
    double s = 0, w = 0;
    for (auto& nw : needsOf(c.id)) { auto i = c.need.find(nw.first); s += (i == c.need.end() ? 50 : i->second) * nw.second; w += nw.second; }
    return clamp((w > 0 ? s / w : 50) - c.griev * 0.3);
}
Str worstNeed(const Country& c) {
    Str best; double lo = 1e9;
    for (auto& nw : needsOf(c.id)) { auto i = c.need.find(nw.first); double v = i == c.need.end() ? 50 : i->second; if (v < lo) { lo = v; best = nw.first; } }
    return best;
}
void initRepublic(Country& c) {
    c.need.clear();
    for (auto& nw : needsOf(c.id)) c.need[nw.first] = needTarget(c, nw.first);
    c.unrest = 0; c.sovQ = 0;
    static const double UP[] = {0, 45, 58, 70, 82};
    while (c.unrest < 4 && c.nat >= UP[c.unrest + 1]) c.unrest++;
}

void stepRepublic(Country& c) {
    if (c.core || !c.hasNat) return;
    if (c.need.empty()) initRepublic(c);
    auto& st = G.st;
    for (auto& nw : needsOf(c.id)) { double& v = c.need[nw.first]; v += (needTarget(c, nw.first) - v) * 0.15; }
    for (auto& l : c.lift) l.second *= 0.95;
    c.dev += ((25 + st["industry"] * 0.35) - c.dev) * 0.02;
    c.griev = std::max(0.0, c.griev - 0.2 + (c.cadre ? 0.12 : 0));
    if (!c.cadre) st["corrupt"] = clamp(st["corrupt"] + 0.006);     // local clans look after their own
    double ct = contentment(c);
    double nd = 0.05 + lawAdd("natD") + (c.ca ? bonus("natCA") : 0) - st["fear"] * 0.005 - (st["morale"] - 35) * 0.006
              - (ct - 50) * 0.012 + c.griev * 0.004 + (c.occ ? 0.5 : 0) - (c.cadre ? 0.06 : 0);
    c.nat = clamp(c.nat + nd);
    c.stab = clamp(c.stab + ((72 - c.nat * 0.35 + (ct - 50) * 0.3 + (st["morale"] - 40) * 0.2) - c.stab) * 0.1 + rr(-2, 2));

    // the road to the door, step by step, with a little give on the way back
    static const double UP[] = {0, 45, 58, 70, 82};
    int s = c.unrest;
    while (s < 4 && c.nat >= UP[s + 1]) s++;
    while (s > 0 && c.nat < UP[s] - 6) s--;
    if (s > c.unrest) {
        Str w = worstNeed(c); const NeedDef* nd_ = needDef(w);
        if (s == 1) log("Discontent in " + c.n + (nd_ ? ": " + Str(nd_->n) + " above all." : "."), "");
        else if (s == 2) log("Demonstrations in " + capitalOf(c.id) + ". " + adjOf(c.id) + " students and workers march.", "bad");
        else if (s == 3) log(frontName(c.id) + " is founded in " + c.n + ", and it is winning the streets.", "bad");
        else log("The Supreme Soviet of " + c.n + " declares sovereignty. Its laws now come before the Union's.", "big");
    } else if (s < c.unrest) log(c.n + " is calmer: " + unrestName(s) + ".", "good");
    c.unrest = s;
    if (c.unrest >= 4) st["morale"] = clamp(st["morale"] - 0.05);
    c.sovQ = c.unrest >= 4 ? c.sovQ + 1 : 0;

    Str key = "sec_" + c.id;
    if (c.unrest >= 4 && (c.sovQ >= 4 || c.nat >= 92) && !c.occ && (!G.cd.count(key) || G.cd[key] < G.t)) { G.cd[key] = G.t + 8; queueEvent("secession", c.id); }
    Str dk = "dem_" + c.id;
    if (c.unrest >= 1 && !c.occ && (!G.cd.count(dk) || G.cd[dk] < G.t) && chance(0.05)) {
        Str w = worstNeed(c);
        if (!w.empty() && c.need[w] < 45) { G.cd[dk] = G.t + 12; queueEvent("demand", c.id + ":" + w); }
    }
}

// a satellite: its own needs, and its own road out of the bloc (the rest of its life is in engine.cpp)
void stepSatellite(Country& c) {
    if (c.need.empty()) { c.dev = 40; for (auto& nw : needsOf(c.id)) c.need[nw.first] = needTarget(c, nw.first); }
    for (auto& nw : needsOf(c.id)) { double& v = c.need[nw.first]; v += (needTarget(c, nw.first) - v) * 0.15; }
    for (auto& l : c.lift) l.second *= 0.95;
    c.dev += ((20 + G.st["industry"] * 0.3) - c.dev) * 0.02;
    c.griev = std::max(0.0, c.griev - 0.2);
    c.nat = clamp(c.nat - (contentment(c) - 50) * 0.01 + c.griev * 0.003);
    static const double UP[] = {0, 45, 58, 70, 82};
    int s = c.unrest;
    while (s < 4 && c.nat >= UP[s + 1]) s++;
    while (s > 0 && c.nat < UP[s] - 6) s--;
    if (s > c.unrest && s >= 2) {
        if (s == 2) log("Strikes and demonstrations in " + c.n + ".", "bad");
        else if (s == 3) log(frontName(c.id) + " leads the people of " + c.n + ".", "bad");
        else log(c.n + " is in revolt against its government.", "big");
    } else if (s < c.unrest && s <= 1) log(c.n + " is calmer.", "good");
    c.unrest = s;
    Str dk = "dem_" + c.id;
    if (c.unrest >= 1 && (!G.cd.count(dk) || G.cd[dk] < G.t) && chance(0.03)) {
        Str w = worstNeed(c);
        if (!w.empty() && c.need[w] < 45) { G.cd[dk] = G.t + 14; queueEvent("demand", c.id + ":" + w); }
    }
}

// what Moscow can do for, or to, one republic
static double needCost(const Str& n, double* pc, double* rub, double* hard) {
    *pc = 0; *rub = 0; *hard = 0;
    if (n == "bread") *rub = 4; else if (n == "goods") *rub = 5; else if (n == "work") *rub = 6; else if (n == "land") *rub = 6;
    else if (n == "safety") *rub = 3; else if (n == "self") *pc = 2; else *pc = 1;
    return 0;
}
static bool waiting(const Country& c, const Str& aid, int q) { auto i = G.acted.find("r_" + c.id + "_" + aid); return i != G.acted.end() && G.t - i->second < q; }
std::vector<Act> needActions(const Country& c) {
    std::vector<Act> out; bool sat = c.b == "sat";
    for (auto& nw : needsOf(c.id)) {
        const NeedDef* nd = needDef(nw.first); if (!nd) continue;
        double pc, rub, hard; needCost(nw.first, &pc, &rub, &hard);
        Act a; a.id = nw.first; a.n = nd->act; a.rub = rub; a.hard = hard;
        if (sat) a.inf = pc > 0 ? pc + 1 : 0; else a.pc = pc;   // abroad, political capital becomes influence
        a.d = nd->actD + " " + nd->n + " +30 there, fading over the years.";
        if (c.occ) a.why = "Occupied by the enemy";
        else if (waiting(c, nw.first, 2)) a.why = "Not again so soon";
        else if (!canPay(a.pc, a.inf, a.rub, a.hard)) a.why = "Not enough resources";
        out.push_back(a);
    }
    return out;
}
bool doNeed(const Str& aid, Country& c) {
    const NeedDef* nd = needDef(aid); if (!nd) return false;
    Act a; bool found = false; for (auto& x : needActions(c)) if (x.id == aid) { a = x; found = true; }
    if (!found || !a.why.empty()) return false;
    pay(a.pc, a.inf, a.rub, a.hard);
    G.acted["r_" + c.id + "_" + aid] = G.t;
    if (aid == "work") c.dev = clamp(c.dev + 25); else c.lift[aid] = std::min(45.0, c.lift[aid] + 30);
    c.need[aid] = clamp(c.need[aid] + 10);
    c.stab = clamp(c.stab + 4);
    if (c.b == "ussr") {
        if (aid == "lang") G.fac["hard"].mem -= 1.5;
        if (aid == "self") { G.fac["hard"].mem -= 3; G.fac["reform"].mem += 1.5; }
        if (aid == "faith") G.fac["hard"].mem -= 1;
    } else c.r = clamp(c.r + 3, -100, 100);
    if (aid == "safety") G.st["tension"] = clamp(G.st["tension"] + 1);
    log(nd->act + " in " + c.n + ".");
    return true;
}
std::vector<Act> republicActions(const Country& c) {
    std::vector<Act> out;
    if (c.core) return out;
    auto A = [&](const Str& aid, const Str& n, double pc, double rub, double hard, const Str& d, Str why) {
        if (why.empty() && !canPay(pc, 0, rub, hard)) why = "Not enough resources";
        Act a; a.id = aid; a.n = n; a.d = d; a.pc = pc; a.rub = rub; a.hard = hard; a.why = why; out.push_back(a);
    };
    Str occ = c.occ ? "Occupied by the enemy" : "";
    for (auto& x : needActions(c)) {
        if (x.id == "lang") x.d += " Russian chauvinists in the Party grumble.";
        if (x.id == "self") x.d += " The Old Guard dislikes it.";
        out.push_back(x);
    }
    A("cadre", c.cadre ? "Appoint a native First Secretary" : "Send a man from Moscow", 1, 0, 0,
      c.cadre ? "A son of the republic to run it. Language and self-rule improve, nationalism eases; but local clans grow fat on it (corruption)."
              : "Replace the local First Secretary with a Russian from the centre. Moscow's grip tightens and nationalism is held down, but self-rule and language suffer and resentment builds."
                + Str(c.nat > 50 ? " With feelings this high, there may be riots, as in Alma-Ata in 1986." : ""),
      occ.empty() && waiting(c, "cadre", 8) ? "A new First Secretary needs time" : occ);
    A("crack", "Crack down", 1, 0, 0, "Arrest the nationalists, close their papers. Nationalism -15 now; grievance +12 for years.", occ);
    if (c.griev >= 8) A("rehab", "Rehabilitate the victims", 2, 0, 0, "Admit the crimes of the past: the famine, the deportations, the shootings. Grievance -25. The old guard hates it.",
                        year() < 1956 ? "From 1956" : waiting(c, "rehab", 12) ? "Not again so soon" : "");
    A("release", "Grant independence", 3, 0, 0, "Let it leave the Union in peace, as a friendly state.", occ);
    return out;
}
bool doRepublic(const Str& aid, Country& c) {
    if (needDef(aid)) return doNeed(aid, c);
    Act a; bool found = false; for (auto& x : republicActions(c)) if (x.id == aid) { a = x; found = true; }
    if (!found || !a.why.empty()) return false;
    pay(a.pc, 0, a.rub, a.hard);
    G.acted["r_" + c.id + "_" + aid] = G.t;
    auto& st = G.st;
    if (aid == "cadre") {
        if (c.cadre) { c.cadre = 0; c.nat = clamp(c.nat - 4); log("A native First Secretary for " + c.n + "."); }
        else {
            c.cadre = 1; c.griev += 4;
            if (c.nat > 50) { c.nat = clamp(c.nat + 6); c.stab = clamp(c.stab - 12); st["fear"] = clamp(st["fear"] + 1);
                log("A Russian First Secretary is sent to " + c.n + ". Students riot in " + capitalOf(c.id) + "; the troops clear the square.", "bad"); }
            else log("A man from Moscow is sent to run " + c.n + ".");
        }
    } else if (aid == "crack") {
        c.nat = clamp(c.nat - 15); c.stab = clamp(c.stab - 5); c.griev += 12;
        st["morale"] = clamp(st["morale"] - 1); st["fear"] = clamp(st["fear"] + 2);
        log("Crackdown in " + c.n + ".");
    } else if (aid == "rehab") {
        c.griev = std::max(0.0, c.griev - 25); c.nat = clamp(c.nat - 3); G.fac["hard"].mem -= 4; G.fac["reform"].mem += 3;
        log("The victims in " + c.n + " are rehabilitated. Names are read out in " + capitalOf(c.id) + ".");
    } else if (aid == "release") {
        setBloc(c.id, "ally"); c.r = 50; c.g = "communist"; c.red = std::max(c.red, 50.0);
        G.fac["hard"].mem -= 8; G.fac["reform"].mem += 3; st["prestige"] = clamp(st["prestige"] - 3);
        for (auto s : ssrs()) if (s->hasNat && s != &c) s->nat = clamp(s->nat + 4);
        log(c.n + " leaves the Union.", "big");
    }
    return true;
}

}  // namespace gs
