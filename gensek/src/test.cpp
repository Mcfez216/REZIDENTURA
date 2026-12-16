// test.cpp - plays many whole games without a screen: random choices, a simple policy, every event checked.
// Prints how the Union fares decade by decade, how games end, and stops on anything impossible.
#include "game.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

using namespace gs;

static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) { fails++; if (fails < 20) printf("FAIL t=%s: %s\n", dateStr().c_str(), what); } }

static void play(int style) {
    // style 0: does nothing but answer events; 1: plays actively (laws, projects, diplomacy, spies)
    if (style == 1 && chance(0.5)) {
        for (auto& p : PROJECTS) if (projAvail(p).empty() && chance(0.3)) startProject(p.id);
        if (chance(0.3)) { auto& L = pick(LAWS); auto& o = pick(L.o); enactLaw(L.id, o.id); }
        if (chance(0.3)) { auto cs = list([](const Country& c) { return c.b != "ussr"; }); if (!cs.empty()) { auto c = pick(cs); auto acts = countryActions(c->id); if (!acts.empty()) { auto a = pick(acts); if (a.id != "invade" || chance(0.1)) doCountry(a.id, c->id); } } }
        if (chance(0.3)) { auto cs = list([](const Country& c) { return c.b != "ussr" && c.b != "sat"; }); if (!cs.empty()) spyOp(pick(SPY).id, pick(cs)->id); }
        if (chance(0.2)) stateAct(pick(STATE_ACTS).id);
        if (chance(0.2)) { std::vector<Str> fs = {"hard","reform","mil","sec"}; factionAct(pick(POLIT).id, pick(fs)); }
        if (chance(0.2)) doImport(pick(IMPORTS).id);
        if (chance(0.1)) setBudget(pick(BUDGET).id, (int)rr(3, 35));
        if (!G.wars.empty() && chance(0.2)) G.mob = 3;
        if (chance(0.15)) startCampaign(pick(CAMPAIGNS).id);
    }
    if (style == 1 && G.riv.on && G.riv.stand > 50 && chance(0.2)) { auto ra = rivalActions(); if (!ra.empty()) rivalAct(pick(ra).id); }
    if (style == 1 && chance(0.35)) {
        // look after the most restless republic: meet its worst need, or now and then crack down
        Country* worst = nullptr; for (auto c : ssrs()) if (!c->core && c->hasNat && (!worst || c->nat > worst->nat)) worst = c;
        if (worst && worst->nat > 40) { Str w = chance(0.15) ? Str("crack") : worstNeed(*worst); doCountry(w, worst->id); }
    }
    if (style == 1 && planAvail().empty()) {
        // like a player: pick a priority, then move ten points of the budget towards it
        auto& pp = pick(PLAN_PRIOS); adoptPlan(pp.id, (int)rr(0, 2.99));
        static const std::map<Str,Str> SECT = {{"heavy","ind"},{"farm","agr"},{"people","con"},{"defence","mil"},{"science","sci"}};
        Str k = SECT.at(pp.id); setBudget(k, (int)std::min(60.0, G.budget[k] + 10));
    }
}

int main(int argc, char** argv) {
    int games = argc > 1 ? atoi(argv[1]) : 40;
    initData(); initEvents();
    std::map<Str,int> ends; std::map<int, std::vector<double>> rev, mor, pop, stab, ind, tech, army, food, auth, corr, sat, nat, cons, nssr, unr; int leadersTot = 0; std::map<Str,int> evCount, plans; double years = 0;
    for (int g = 0; g < games; g++) {
        NewLeader nl; nl.name = "Test"; nl.born = 1878 + g % 15; nl.traits = {}; G.seed = 1000 + g; nl.traits = randomTraits();
        check(traitsValid(nl.traits), "random traits invalid");
        newGame(nl, 1000 + g * 77);
        int style = g % 2;
        for (int guard = 0; guard < 2000; guard++) {
            while (!G.queue.empty() && !G.over.on) {
                auto q = G.queue.front(); const Event* e = event(q.id); check(e, "unknown event");
                evCount[q.id]++; if (q.id == "secession") evCount["sec:" + q.ctx + (style ? "+" : "-") + std::to_string(year() / 10 * 10)]++;
                auto chs = e->ch(q.ctx); std::vector<int> ok;
                Str tx = e->text(q.ctx); check(!tx.empty(), "empty text");
                for (int i = 0; i < (int)chs.size(); i++) if (choiceOK(chs[i], q.ctx)) ok.push_back(i);
                if (ok.empty()) { printf("event %s has no possible choice\n", q.id.c_str()); fails++; G.queue.erase(G.queue.begin()); continue; }
                choose(style == 1 ? pick(ok) : ok[0]);
            }
            if (G.over.on) {
                if (G.over.kind == "end") { ends[G.over.fate]++; break; }
                leadersTot++; ends["leader:" + G.over.fate]++;
                auto c = candidates(); for (auto& x : c) check(traitsValid(x.traits), "candidate traits");
                takeOver(pick(c)); continue;
            }
            play(style);
            int sum = 0; for (auto& b : G.budget) { sum += (int)b.second; check(b.second >= 0, "negative budget"); }
            check(sum == 100, "budget not 100");
            for (auto& s : G.st) check(std::isfinite(s.second), "stat not finite");
            for (auto& f : G.fac) check(std::isfinite(f.second.sup) && f.second.pow >= 4.9, "faction");
            check(std::isfinite(G.rub) && std::isfinite(G.hard), "money");
            if (G.t % 40 == 0) { int d = year() / 10 * 10; rev[d].push_back(revenue()); mor[d].push_back(G.st["morale"]); pop[d].push_back(ussrPop()); stab[d].push_back(stability()); ind[d].push_back(G.st["industry"]);
                tech[d].push_back(G.st["tech"]); army[d].push_back(G.st["army"]); food[d].push_back(G.st["food"]); auth[d].push_back(authority()); corr[d].push_back(G.st["corrupt"]);
                sat[d].push_back((double)sats().size()); cons[d].push_back(G.st["consumer"]); nssr[d].push_back((double)ssrs().size()); { double u = 0, m = 0; for (auto c : ssrs()) if (!c->core && c->hasNat) { u += c->unrest; m++; } unr[d].push_back(m ? u / m : 0); } double n = 0, k = 0; for (auto c : ssrs()) if (c->hasNat) { n += c->nat; k++; } nat[d].push_back(k ? n / k : 0); }
            int planOn = G.plan.on; Str before = G.plan.lastResult; Str congBefore = G.cong.lastResult;
            endQuarter();
            if (G.cong.lastResult != congBefore && !G.cong.lastResult.empty()) { Str r = G.cong.lastResult; plans[r.find("Every promise") == 0 ? "congress:all kept" : r.find("Not one") == 0 ? "congress:none kept" : "congress:mixed"]++; }
            if (planOn && !G.plan.on && G.plan.lastResult != before) {
                Str r = G.plan.lastResult; plans[r.find("failed") != Str::npos ? "failed" : r.find("partly") != Str::npos ? "partly" : "fulfilled"]++;
            }
        }
        years += (G.t - Q(1922,2)) / 4.0;
        Str s = saveText(); State keep = G; check(loadText(s), "load"); check(saveText() == s, "save round trip");
        G = keep;
    }
    auto avg = [](std::vector<double>& v) { double a = 0; for (double x : v) a += x; return v.empty() ? 0 : a / v.size(); };
    printf("decade   n    rev   ind  tech  army  food  cons  mor  stab   pop  auth  corr  sats  nat  ssrs  unrest\n");
    for (auto& r : rev) { int d = r.first; printf("%d  %3zu  %5.1f %5.1f %5.1f %5.1f %5.1f %5.1f %5.1f %5.1f %5.0f %5.1f %5.1f %5.1f %5.1f %5.1f %5.2f\n", d, r.second.size(), avg(r.second), avg(ind[d]), avg(tech[d]), avg(army[d]), avg(food[d]), avg(cons[d]), avg(mor[d]), avg(stab[d]), avg(pop[d]), avg(auth[d]), avg(corr[d]), avg(sat[d]), avg(nat[d]), avg(nssr[d]), avg(unr[d])); }
    printf("\nendings:\n"); for (auto& e : ends) printf("  %-22s %d\n", e.first.c_str(), e.second);
    printf("five-year plans:"); for (auto& p : plans) printf("  %s %d", p.first.c_str(), p.second); printf("\n");
    printf("average years played %.1f, successions %d\n", years / games, leadersTot);
    for (const char* id : {"secession", "demand", "congress", "plot", "rivalSpeech", "satRevolt"}) printf("  %s: %d\n", id, evCount.count(id) ? evCount[id] : 0);
    int never = 0; for (auto& e : EV) if (!evCount.count(e.id)) { never++; printf("  never fired: %s\n", e.id.c_str()); }
    printf("%s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails ? 1 : 0;
}
