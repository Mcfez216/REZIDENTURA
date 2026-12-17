// politics.cpp - the politics of the Kremlin over the years: Party Congresses where you make promises and are judged on
// them, the rival in the Politburo who wants your chair, and the agenda: what most needs the General Secretary now.
#include "game.h"
#include <algorithm>
#include <cmath>

namespace gs {

// ---------------------------------------------------------------------------- Party Congresses
// The real ones from the Fourteenth (1925) to the Twenty-eighth (1990); then one every five years, as the rules said.
static const int CONGRESS_Q[] = {Q(1925,4), Q(1927,4), Q(1930,3), Q(1934,1), Q(1939,1), Q(1952,4), Q(1956,1), Q(1959,1), Q(1961,4),
                                 Q(1966,2), Q(1971,2), Q(1976,1), Q(1981,1), Q(1986,1), Q(1990,3)};
int nextCongress(int after, int* num) {
    int n = 14;
    for (int q : CONGRESS_Q) { if (q > after) { if (num) *num = n; return q; } n++; }
    int q = Q(1995, 1); while (q <= after) { q += 20; n++; }
    if (num) *num = n;
    return q;
}
Str roman(int n) {
    static const std::pair<int, const char*> R[] = {{40,"XL"},{10,"X"},{9,"IX"},{5,"V"},{4,"IV"},{1,"I"}};
    Str o; for (auto& r : R) while (n >= r.first) { o += r.second; n -= r.first; }
    return o;
}
Str congressName(int num) { return roman(num) + " Party Congress"; }

static double maxUnrest() { int m = 0; for (auto c : ssrs()) if (!c->core && c->hasNat) m = std::max(m, c->unrest); return m; }
static double friends() { return (double)(sats().size() + allies().size()); }
double promiseNow(const Promise& p) {
    if (p.id == "loyal") return maxUnrest();
    if (p.id == "union") return (double)ssrs().size();
    if (p.id == "bloc") return friends();
    if (p.id == "peace") return (double)G.wars.size();
    return G.st[p.id];
}
bool promiseKept(const Promise& p) {
    double v = promiseNow(p);
    if (p.id == "loyal" || p.id == "peace" || p.id == "tension" || p.id == "corrupt") return v <= p.target;
    return v >= p.target;
}
Str promiseText(const Promise& p) {
    if (p.id == "loyal") return "No republic beyond protests";
    if (p.id == "union") return fmt("Keep all %.0f republics", p.target);
    if (p.id == "bloc") return fmt("%.0f satellites and allies", p.target);
    if (p.id == "peace") return "At peace";
    if (p.id == "tension") return fmt("World tension down to %.0f", p.target);
    if (p.id == "corrupt") return fmt("Corruption down to %.0f", p.target);
    return statName(p.id) + fmt(" up to %.0f", p.target);
}
Str promiseWhere(const Promise& p) {
    if (p.id == "loyal" || p.id == "union") return "Republics";
    if (p.id == "bloc") return "World";
    if (p.id == "peace") return "War";
    if (p.id == "army" || p.id == "industry" || p.id == "agri" || p.id == "food" || p.id == "consumer" || p.id == "tech" || p.id == "welfare") return "Economy";
    return "Policy";
}
struct Programme { Str id, n, d, fac; std::vector<std::pair<Str,double>> goals; };
static std::vector<Programme> programmes() {
    return {
        {"steel", "Steel and tanks", "More steel, more tanks, more science for the defence of the motherland.", "hard", {{"industry",6},{"army",5},{"tech",3}}},
        {"bread", "Bread and flats", "A better life now: food on the table, goods in the shops, a flat for every family.", "reform", {{"food",5},{"consumer",6},{"morale",4}}},
        {"order", "The unbreakable Union", "Order at home: the republics quiet, the Union whole, the thieves in prison.", "sec", {{"loyal",2},{"union",0},{"corrupt",-3}}},
        {"world", "Our place in the world", "The Soviet Union respected abroad: new friends, a strong army, the world's admiration.", "mil", {{"bloc",1},{"army",4},{"prestige",5}}},
    };
}
static Promise makePromise(const Str& id, double d) {
    Promise p; p.id = id;
    if (id == "loyal") p.target = 2;
    else if (id == "union") p.target = (double)ssrs().size();
    else if (id == "bloc") p.target = friends() + d;
    else if (id == "peace") p.target = 0;
    else if (id == "corrupt" || id == "tension") p.target = std::max(5.0, G.st[id] + d);
    else p.target = std::min(95.0, G.st[id] + d);
    p.base = promiseNow(p);
    return p;
}
Str congressText() {
    Congress& K = G.cong;
    Str t = "Five thousand delegates fill the Kremlin's hall. The " + congressName(K.held) + " opens with your report: the delegates will "
            "vote for whatever you say, but the Central Committee will remember what you promised.";
    if (!K.lastResult.empty()) t += "\n\n" + K.lastResult;
    t += "\n\nWhat will you promise them for the years until the next Congress?";
    return t;
}
std::vector<Choice> congressChoices() {
    std::vector<Choice> out;
    for (auto& pg : programmes()) {
        Choice c; c.t = pg.n + ": " + pg.d;
        c.fx = {{"fac." + pg.fac, 6}};
        Str tipT = "You promise:";
        for (auto& g : pg.goals) tipT += "\n  " + promiseText(makePromise(g.first, g.second));
        tipT += "\n\nEach promise kept: political capital, prestige and the Party's goodwill. Each broken: the " + FACTIONS[pg.fac].first + " will not forgive it.";
        c.tip = tipT;
        Str pid = pg.id;
        c.run = [pid](const Str&) {
            for (auto& pg : programmes()) if (pg.id == pid) {
                G.cong.prog = pg.id; G.cong.fac = pg.fac; G.cong.pr.clear();
                for (auto& g : pg.goals) G.cong.pr.push_back(makePromise(g.first, g.second));
                log("The " + congressName(G.cong.held) + " adopts the programme: " + pg.n + ".", "big");
            }
        };
        out.push_back(c);
    }
    Choice none; none.t = "Speeches, applause, no figures: promise nothing"; none.fx = {{"fac.hard", -2}, {"fac.reform", -2}};
    none.tip = "Safe, and dull. Nothing to be judged on; nothing to be praised for.";
    none.run = [](const Str&) { G.cong.prog.clear(); G.cong.pr.clear(); log("The " + congressName(G.cong.held) + " closes without new targets."); };
    out.push_back(none);
    return out;
}
static void judgeCongress() {
    Congress& K = G.cong;
    if (K.pr.empty()) { K.lastResult = ""; return; }
    int kept = 0; Str list;
    for (auto& p : K.pr) { bool ok = promiseKept(p); kept += ok; list += Str(ok ? "  Kept: " : "  Broken: ") + promiseText(p) + "\n"; }
    int broken = (int)K.pr.size() - kept;
    G.pc = std::min(15.0, G.pc + kept * 1.5);
    G.st["prestige"] = clamp(G.st["prestige"] + kept - broken);
    for (auto& f : G.fac) f.second.mem += kept * 1.5 - broken * 0.5;
    if (!K.fac.empty()) G.fac[K.fac].mem += kept * 2.5 - broken * 6;
    if (broken == 0) { for (auto& f : G.fac) f.second.mem += 3; G.riv.stand = std::max(0.0, G.riv.stand - 10); }
    if (broken == (int)K.pr.size()) G.riv.stand = clamp(G.riv.stand + 12);
    Str verdict = broken == 0 ? "Every promise of the last Congress was kept. The ovation lasts eleven minutes."
                : kept == 0 ? "Not one promise of the last Congress was kept. The applause is thin, and your rivals take notes."
                : fmt("Of the last Congress's promises, %d %s kept and %d broken.", kept, kept == 1 ? "was" : "were", broken);
    K.lastResult = verdict + "\n" + list;
    log(verdict, broken == 0 ? "good" : kept == 0 ? "bad" : "");
}
static void stepCongress() {
    Congress& K = G.cong;
    if (K.next == 0) K.next = nextCongress(G.t - 1, &K.num);
    if (G.t < K.next) return;
    judgeCongress();
    K.held = K.num; K.at = G.t;
    queueEvent("congress");
    K.next = nextCongress(G.t, &K.num);
}

// ---------------------------------------------------------------------------- the rival
void newRival() {
    Rival& R = G.riv; R = Rival{};
    Str best; double bp = -1;
    for (auto& f : G.fac) if (f.first != G.L.bg && f.second.pow > bp) { bp = f.second.pow; best = f.first; }
    R.on = 1; R.fac = best.empty() ? "hard" : best; R.fem = chance(year() > 1960 ? 0.12 : 0.04);
    R.name = randomName(R.fem); R.born = year() - (int)rr(44, 62); R.seed = (uint32_t)(rnd() * 4e9);
    R.stand = rr(20, 35); R.amb = rr(45, 95); R.since = G.t;
}
static void stepRival() {
    Rival& R = G.riv;
    if (!R.on) { if (G.t >= R.since) newRival(); return; }
    double a = authority();
    R.stand = clamp(R.stand + (50 - a) * 0.03 + (G.fac[R.fac].pow - 25) * 0.02 + R.amb * 0.004 - 0.2
                    + (G.L.health < 40 ? 0.4 : 0) + (G.fac[R.fac].sup < 40 ? 0.25 : 0) - (R.deputy ? 0.15 : 0));
    if (year() - R.born > 80 && chance(0.04)) { log(R.name + ", your rival in the Politburo, dies.", ""); R.on = 0; R.since = G.t + 6; return; }
    bool queued = false; for (auto& q : G.queue) if (q.id == "plot" || q.id == "rivalSpeech") queued = true;
    if (queued) return;
    if (R.stand >= 75 && a < 50 && chance(0.12)) queueEvent("plot", R.fac);
    else if (R.stand >= 55 && chance(0.05)) queueEvent("rivalSpeech");
}
static bool rivalWaiting(const Str& aid, int q) { auto i = G.acted.find("riv_" + aid); return i != G.acted.end() && G.t - i->second < q; }
std::vector<Act> rivalActions() {
    std::vector<Act> out; Rival& R = G.riv; if (!R.on) return out;
    auto A = [&](const Str& id, const Str& n, double pc, const Str& d, Str why) {
        if (why.empty() && !canPay(pc)) why = "Not enough political capital";
        Act a; a.id = id; a.n = n; a.pc = pc; a.d = d; a.why = why; out.push_back(a);
    };
    Str he = R.fem ? "her" : "him";
    A("deputy", R.deputy ? "Keep " + he + " close" : "Make " + he + " your deputy", 2,
      R.deputy ? "Flattery and favours for your deputy. Ambition -10." : "The second chair in the Secretariat. " + FACTIONS[R.fac].first + " support +8 and ambition -15 for now, but standing +12: the Party will see your heir.",
      rivalWaiting("deputy", 4) ? "Not again so soon" : "");
    A("dossier", R.dossier ? "The dossier is ready" : "Gather a dossier", 1, "The Organs look into old letters, a brother abroad, a dacha too large. Standing -8, and the means to expose.",
      R.dossier ? "Already gathered" : G.fac["sec"].sup < 40 ? "The Organs will not do it for you (their support under 40)" : "");
    A("exile", "Send " + he + " as ambassador to Mongolia", 3, "An honourable exile, as Molotov was sent in 1957. The " + FACTIONS[R.fac].first + " lose a champion and resent it.",
      R.stand >= 70 ? "Too strong to be sent away" : "");
    A("expose", "Expose " + he + " at a plenum", 2, "Read the dossier to the Central Committee. Expelled from the Party; the " + FACTIONS[R.fac].first + " lose power.",
      !R.dossier ? "Needs a dossier" : "");
    A("arrest", "Have " + he + " arrested", 4, "An enemy of the people. It ends the rivalry, and frightens everyone else.",
      G.st["fear"] < 45 && G.laws["sec"] != "terror" ? "Needs fear of 45 or the terror" : "");
    return out;
}
bool rivalAct(const Str& aid) {
    Act a; bool found = false; for (auto& x : rivalActions()) if (x.id == aid) { a = x; found = true; }
    if (!found || !a.why.empty()) return false;
    Rival& R = G.riv; pay(a.pc); G.acted["riv_" + aid] = G.t;
    Fac& F_ = G.fac[R.fac];
    if (aid == "deputy") {
        if (R.deputy) R.amb = std::max(0.0, R.amb - 10);
        else { R.deputy = 1; F_.mem += 8; F_.sup = clamp(F_.sup + 5); R.amb = std::max(0.0, R.amb - 15); R.stand = clamp(R.stand + 12); log(R.name + " becomes your deputy."); }
    } else if (aid == "dossier") { R.dossier = 1; R.stand = clamp(R.stand - 8); log("The Organs open a file on " + R.name + "."); }
    else if (aid == "exile") { F_.mem -= 6; log(R.name + " is sent as ambassador to Ulan Bator.", "big"); R.on = 0; R.since = G.t + 8; }
    else if (aid == "expose") { shiftPow(R.fac, -5); F_.mem -= 4; G.st["fear"] = clamp(G.st["fear"] + 2); log(R.name + " is expelled from the Party after a long night at the plenum.", "big"); R.on = 0; R.since = G.t + 8; }
    else if (aid == "arrest") {
        shiftPow(R.fac, -6); F_.mem -= 10; G.fac["sec"].mem += 5; G.fac["reform"].mem -= 5; G.st["fear"] = clamp(G.st["fear"] + 6); G.purges++;
        log(R.name + " is arrested at home, before dawn.", "big"); R.on = 0; R.since = G.t + 10;
    }
    return true;
}

void stepPolitics() { stepCongress(); stepRival(); }

// ---------------------------------------------------------------------------- what now
std::vector<AgendaItem> agenda() {
    std::vector<AgendaItem> v; auto& st = G.st;
    auto add = [&](int lv, const Str& t, const Str& go, const Str& why = "") { v.push_back({t, go, why, lv}); };
    if (st["food"] < 22) add(2, "Famine: people are dying", "tab:Economy", "Buy grain abroad, stop grain exports, or move the budget to agriculture.");
    else if (st["food"] < 35) add(1, "Food shortages", "tab:Economy", "Queues for bread. Morale falls; in the republics, the need for bread goes unmet.");
    if (stability() < 25) add(2, "The state is close to breaking", "tab:State", "Strikes and riots. Raise morale or fear before the crisis brings the Union down.");
    if (authority() < 30) add(2, "Your authority is weak", "tab:Politburo", "The Politburo may move against you. Court the factions, or purge one.");
    for (auto& w : G.wars) add(2, "War with " + tname(w.foe) + fmt(": the front at %.0f", w.front), "tab:War", "Above 50 we are winning. Mobilise, send help, or seek peace.");
    if (G.riv.on && G.riv.stand >= 70) add(2, G.riv.name + " is ready to move against you", "tab:Politburo", "Your rival's standing is " + fmt("%.0f", G.riv.stand) + ". Deal with them before they deal with you.");
    for (auto c : ssrs()) if (c->hasNat && !c->core && c->unrest >= 4) add(2, c->n + " has declared sovereignty", "rep:" + c->id, "Independence is next. Meet its needs, crack down, or let it go.");
    for (auto c : sats()) if (c->unrest >= 4 || c->stab < 22) add(2, c->n + " is in revolt", "rep:" + c->id, "Loosen the reins, meet its needs, or send the tanks.");
    if (G.rub < 0) add(2, "The treasury is in debt", "tab:Economy", "Prices rise and morale falls. Raise the reserve share or stop projects.");
    if (planEconomy() && !G.plan.on) add(1, "Gosplan awaits the next Five-Year Plan", "tab:Economy", "Choose its priority and its ambition.");
    if (G.cong.next && !G.cong.pr.empty() && G.cong.next - G.t <= 6)
        for (auto& p : G.cong.pr) if (!promiseKept(p)) add(1, "Promise at risk: " + promiseText(p), "tab:" + promiseWhere(p), fmt("The %s is in %d quarters.", congressName(G.cong.num).c_str(), G.cong.next - G.t));
    for (auto c : ssrs()) if (c->hasNat && !c->core && c->unrest == 3) add(1, c->n + ": " + frontName(c->id) + " rules the streets", "rep:" + c->id, "Meet what it lacks most before it declares sovereignty.");
    if (st["morale"] < 15) add(1, "The people are in despair", "tab:Economy", "Consumer goods, food and welfare raise morale.");
    if (G.L.health < 35) add(1, "Your health is failing", "tab:State", "A holiday at the dacha helps. Think of who comes after you.");
    if (st["corrupt"] > 60) add(1, "Corruption is rotting the state", "tab:Policy", "Laws and fear cut it; native republic leaders and padded plans feed it.");
    if (st["tension"] > 85) add(1, "World tension near breaking point", "tab:World", "One mistake and the missiles fly.");
    // opportunities
    if (G.pc >= 14.5) add(0, "Political capital is full", "tab:Policy", "It can grow no more: spend it on a law, a campaign or the Politburo.");
    for (auto& L : LAWS) for (auto& o : L.o) if (o.y && (o.y == year() || o.y == year() - 1) && G.laws[L.id] != o.id && lawAvail(L.id, o.id).empty()) {
        add(0, "New policy possible: " + o.n, "tab:Policy", L.n + ". Point at it for its history and effects."); goto lawsDone; }
    lawsDone:
    for (auto& c : CAMPAIGNS) if (campaignAvail(c).empty() && year() <= c.y + 1 && year() >= c.y) { add(0, "A campaign can begin: " + c.n, "tab:Policy", c.d); break; }
    if (G.inf >= 30) add(0, "Influence to spend abroad", "tab:World", "Overtures, trade agreements, treaties and aid for friends.");
    std::stable_sort(v.begin(), v.end(), [](const AgendaItem& a, const AgendaItem& b) { return a.level > b.level; });
    if (v.size() > 8) v.resize(8);
    return v;
}

}  // namespace gs
