// engine.cpp - the quarter: budget, economy, food, people, factions, the world, wars, spies, the leader's health.
#include "game.h"
#include "mapdata.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace gs {

State G;

// ---------------------------------------------------------------------------- basics
double clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
double rnd() {   // mulberry32 on the saved seed, so a loaded game goes on the same way
    uint32_t t = (G.seed += 0x6D2B79F5u);
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return ((t ^ (t >> 14))) / 4294967296.0;
}
double rr(double a, double b) { return a + (b - a) * rnd(); }
bool chance(double p) { return rnd() < p; }
int year() { return G.t / 4; }
int qtr() { return G.t % 4 + 1; }
int age(const Leader& L) { return year() - L.born; }
int age() { return age(G.L); }
Str dateStr(int t) {
    if (t < 0) t = G.t;
    static const char* q[] = {"Winter", "Spring", "Summer", "Autumn"};
    return Str(q[t % 4]) + " " + std::to_string(t / 4);
}
Str fmt(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b;
}
void log(const Str& txt, const Str& k) {
    G.log.insert(G.log.begin(), LogE{G.t, txt, k});
    if (G.log.size() > 500) G.log.resize(500);
}
double& F(const Str& f) { return G.flags[f]; }
bool has(const Str& f) { auto i = G.flags.find(f); return i != G.flags.end() && i->second != 0; }

// ---------------------------------------------------------------------------- the world
Country* C(const Str& id) { for (auto& c : G.C) if (c.id == id) return &c; return nullptr; }
std::vector<Country*> list(const std::function<bool(const Country&)>& f) {
    std::vector<Country*> o; for (auto& c : G.C) if (!c.hidden && f(c)) o.push_back(&c); return o;
}
std::vector<Country*> ssrs() { return list([](const Country& c) { return c.b == "ussr"; }); }
std::vector<Country*> sats() { return list([](const Country& c) { return c.b == "sat"; }); }
std::vector<Country*> allies() { return list([](const Country& c) { return c.b == "ally"; }); }
double ussrPop() { double p = 0; for (auto c : ssrs()) p += c->pop; return p; }
std::vector<Str> splitWords(const Str& s) {
    std::vector<Str> o; Str w;
    for (char ch : s) { if (ch == ' ') { if (!w.empty()) o.push_back(w); w.clear(); } else w += ch; }
    if (!w.empty()) o.push_back(w);
    return o;
}
std::vector<Str> neighbours(const Str& id) {
    // pieces next to one another on the real map (land borders and a few narrow seas)
    static std::map<Str, std::vector<Str>> adj;
    if (adj.empty()) for (int i = 0; geo::ADJ[i]; i += 2) { adj[geo::ADJ[i]].push_back(geo::ADJ[i + 1]); adj[geo::ADJ[i + 1]].push_back(geo::ADJ[i]); }
    std::map<Str, Str> owner;
    for (auto& c : G.C) if (!c.hidden) for (auto& p : c.pieces) owner[p] = c.id;
    std::set<Str> out;
    Country* me = C(id); if (!me) return {};
    for (auto& p : me->pieces) {
        auto a = adj.find(p); if (a == adj.end()) continue;
        for (auto& q : a->second) { auto o = owner.find(q); if (o != owner.end() && o->second != id) out.insert(o->second); }
    }
    return std::vector<Str>(out.begin(), out.end());
}
bool bordersBloc(const Str& id) { for (auto& n : neighbours(id)) { auto b = C(n)->b; if (b == "ussr" || b == "sat") return true; } return false; }
bool bordersUnion(const Str& id) { for (auto& n : neighbours(id)) if (C(n)->b == "ussr") return true; return false; }
void setBloc(const Str& id, const Str& b) {
    Country* c = C(id); if (!c) return;
    Str was = c->b; c->b = b;
    if (b == "ussr") { if (!c->hasNat) { c->nat = 50; c->hasNat = true; } c->g = "communist"; if (was != "ussr") { c->cadre = 0; c->dev = 35; c->lift.clear(); c->griev = 15; initRepublic(*c); } }
    if (b == "sat" && !c->hasNat) { c->nat = 35; c->hasNat = true; }
    if (was == "sat" && b != "sat" && b != "ussr") { c->need.clear(); c->lift.clear(); c->unrest = 0; c->griev = 0; }
    if (was == "ussr" && b != "ussr") { c->occ = 0; c->need.clear(); c->lift.clear(); c->unrest = 0; c->sovQ = 0; c->griev = 0; c->cadre = 0; }
}
void transfer(const Str& from, const Str& pieces, const Str& to, double popShare) {
    Country* a = C(from); Country* b = C(to); if (!a || !b) return;
    for (auto& p : splitWords(pieces)) {
        a->pieces.erase(std::remove(a->pieces.begin(), a->pieces.end(), p), a->pieces.end());
        if (std::find(b->pieces.begin(), b->pieces.end(), p) == b->pieces.end()) b->pieces.push_back(p);
    }
    double moved = a->pop * popShare; a->pop -= moved; b->pop += moved;
    b->e += a->e * popShare * 0.8; a->e -= a->e * popShare * 0.8;
    b->hidden = 0;
    if (a->pieces.empty()) a->hidden = 1;
}
void partition(const Str& oldId, const Str& give, const Str& newId, double popShare, const Str& rename) {
    transfer(oldId, give, newId, popShare);
    Country* a = C(oldId);
    if (a && !rename.empty()) { a->n = rename; a->a = ""; }
}
void revolution(const Str& id, bool coup) {
    Country* c = C(id);
    c->g = "communist"; c->red = std::max(c->red, 70.0); c->stab = 35; c->r = std::max(c->r, 55.0);
    if (c->b != "ussr") setBloc(id, "ally");
    c->a = "";
    G.st["tension"] = clamp(G.st["tension"] + (coup ? 6 : 4)); G.st["prestige"] = clamp(G.st["prestige"] + 4);
    for (auto w : list([](const Country& x) { return x.b == "west"; })) w->r = clamp(w->r - 4, -100, 100);
}
Str tname(const Str& id) {
    if (id == "west") return "the West"; if (id == "ssr") return "the republics"; if (id == "sat") return "the satellites"; if (id == "bloc") return "the bloc";
    Country* c = C(id); return c ? c->n : id;
}

// ---------------------------------------------------------------------------- modifiers
const LawOpt* law(const Str& cat) { return lawOpt(cat, G.laws[cat]); }
double lawMul(const Str& k) { double m = 1; for (auto& L : LAWS) { auto o = law(L.id); if (o) { auto i = o->m.find(k); if (i != o->m.end()) m *= i->second; } } return m; }
double lawAdd(const Str& k) { double a = 0; for (auto& L : LAWS) { auto o = law(L.id); if (o) { auto i = o->m.find(k); if (i != o->m.end()) a += i->second; } } return a; }
double mod(const Str& k) { double a = 0; for (auto& id : G.L.traits) { auto t = trait(id); if (t) { auto i = t->m.find(k); if (i != t->m.end()) a += i->second; } } return a; }
double bonus(const Str& k) { auto i = G.bonus.find(k); return i == G.bonus.end() ? 0 : i->second; }

double revenue() {
    double core = 0; for (auto c : ssrs()) core += (c->occ ? c->e * 0.15 : c->e) * unrestRevenue(*c);
    auto& st = G.st;
    double base = (st["industry"] * 0.7 + st["agri"] * 0.45 + st["infra"] * 0.25 + st["tech"] * 0.12) * (core / 93.5);
    double satB = 0; for (auto c : sats()) satB += c->e * 0.22 * (c->stab / 60) * unrestRevenue(*c);
    double mult = lawMul("rev") * (1 + mod("rev")) * (1 - st["corrupt"] / 250) * (1 + bonus("rev"));
    return std::max(3.0, base * mult + satB);
}
double stability() { auto& st = G.st; return clamp(st["morale"] * 0.6 + st["fear"] * 0.3 + st["prestige"] * 0.15); }
double authority() { double a = 0, p = 0; for (auto& f : G.fac) { a += f.second.sup * f.second.pow; p += f.second.pow; } return p > 0 ? a / p : 50; }
double facTarget(const Str& k) {
    auto& b = G.budget; double t = 50 + G.fac[k].mem - std::min(15.0, (G.t - G.L.start) / 4.0 * 0.4);
    for (auto& L : LAWS) { auto o = law(L.id); if (o) { auto i = o->f.find(k); if (i != o->f.end()) t += i->second; } }
    if (k == "hard") t += (b["ind"] - 20) * 0.8 + (b["mil"] - 15) * 0.2 - (b["con"] - 15) * 0.3;
    if (k == "reform") t += (b["con"] - 12) * 0.6 + (b["sci"] - 10) * 0.6 + (b["soc"] - 10) * 0.3 - (b["sec"] - 10) * 0.4;
    if (k == "mil") { t += (b["mil"] - 20) * 1.0; for (auto& w : G.wars) t += (w.front - 50) * 0.15; }
    if (k == "sec") t += (b["sec"] - 8) * 1.5;
    return t;
}
double pcIncome() { return std::max(1.0, 2 + authority() / 30 + mod("pc")); }
double infIncome() {
    return std::max(0.0, 0.5 + G.st["prestige"] / 30 + sats().size() * 0.4 + allies().size() * 0.15 + lawAdd("inflD") + mod("inf") + G.st["culture"] / 100);
}
double warWeariness() { double w = 0; for (auto& x : G.wars) w += x.wear; return w; }
double foodNeed() { return ussrPop() / 140 * 40; }
double tradeMul() {
    int n = 0; for (auto c : list([](const Country& c) { return c.trade && c.b != "ussr"; })) { (void)c; n++; }
    return lawMul("trade") * (0.5 + std::min(1.5, n * 0.12));
}
bool embargo() { return G.st["tension"] > 75; }

// ---------------------------------------------------------------------------- effects
static const std::map<Str,Str> LABEL = {
    {"industry","Industry"},{"agri","Agriculture"},{"infra","Infrastructure"},{"tech","Technology"},{"consumer","Consumer goods"},
    {"army","Army"},{"welfare","Welfare"},{"culture","Culture"},{"morale","Morale"},{"fear","Fear"},{"prestige","Prestige"},
    {"intel","Intelligence"},{"counter","Counter-intelligence"},{"corrupt","Corruption"},{"food","Food"},{"tension","World tension"},
    {"rub","Treasury"},{"hard","Hard currency"},{"pc","Political capital"},{"inf","Influence"},{"health","Your health"},{"pop","Population"}};
Str statName(const Str& k) { auto i = LABEL.find(k); return i == LABEL.end() ? k : i->second; }

static void eachTarget(const Str& id, const std::function<void(Country&)>& fn) {
    if (id == "west") { for (auto c : list([](const Country& c) { return c.b == "west"; })) fn(*c); }
    else if (id == "ssr") { for (auto c : ssrs()) if (!c->core) fn(*c); }
    else if (id == "sat") { for (auto c : sats()) fn(*c); }
    else if (id == "bloc") { for (auto c : list([](const Country& c) { return c.b == "sat" || c.b == "ally"; })) fn(*c); }
    else if (Country* c = C(id)) fn(*c);
}
void shiftPow(const Str& f, double v) {
    double was = G.fac[f].pow, now = clamp(was + v, 5, 70), real = now - was;
    G.fac[f].pow = now;
    for (auto& o : G.fac) if (o.first != f) o.second.pow = std::max(5.0, o.second.pow - real / 3);
}
void killPop(double m, const Str& where) {
    if (m <= 0) return;
    std::vector<Country*> pool; if (!where.empty() && C(where)) pool.push_back(C(where)); else pool = ssrs();
    double tot = 0; for (auto c : pool) tot += c->pop;
    if (tot <= 0) return;
    for (auto c : pool) c->pop = std::max(0.1, c->pop - m * c->pop / tot);
    G.dead += m;
}
void applyFx(const Fx& fx, const Str& ctx) {
    for (auto& it : fx) {
        const Str& k = it.k; double v = it.v;
        size_t dot = k.find('.');
        Str head = dot == Str::npos ? k : k.substr(0, dot), sub = dot == Str::npos ? "" : k.substr(dot + 1);
        if (sub == "ctx") sub = ctx;
        if (head == "nuclear" || head == "space") G.st[head] += v;
        else if (G.st.count(head) && sub.empty()) G.st[head] = clamp(G.st[head] + v);
        else if (head == "rub") G.rub += v;
        else if (head == "hard") G.hard = std::max(0.0, G.hard + v);
        else if (head == "pc") G.pc = clamp(G.pc + v, 0, 15);
        else if (head == "inf") G.inf = std::max(0.0, G.inf + v);
        else if (head == "health") G.L.health = clamp(G.L.health + v);
        else if (head == "pop") killPop(-v, sub);
        else if (head == "fac") { G.fac[sub].mem += v; G.fac[sub].sup = clamp(G.fac[sub].sup + v * 0.6); }
        else if (head == "pow") shiftPow(sub, v);
        else if (head == "flag") F(sub) = v;
        else if (head == "rel" || head == "stab" || head == "red" || head == "nat" || head == "net" || head == "p" || head == "griev")
            eachTarget(sub, [&](Country& c) {
                if (head == "rel") c.r = clamp(c.r + v, -100, 100);
                else if (head == "stab") c.stab = clamp(c.stab + v);
                else if (head == "red") c.red = clamp(c.red + v);
                else if (head == "nat") { if (c.hasNat) c.nat = clamp(c.nat + v); }
                else if (head == "net") c.net = clamp(c.net + v);
                else if (head == "p") c.p = clamp(c.p + v);
                else if (head == "griev") { if (c.b == "ussr") c.griev = std::max(0.0, c.griev + v); }
            });
    }
}
std::vector<Chip> describe(const Fx& fx) {
    std::vector<Chip> out;
    auto num = [](double v) { char b[32]; double a = std::fabs(v); if (a > 0 && a < 0.1) snprintf(b, 32, "%.2f", a); else if (a < 10 && std::fabs(a - std::round(a)) > 0.05) snprintf(b, 32, "%.1f", a); else snprintf(b, 32, "%.0f", a); return Str(b); };
    for (auto& it : fx) {
        Str k = it.k; double v = it.v; size_t dot = k.find('.');
        Str head = dot == Str::npos ? k : k.substr(0, dot), sub = dot == Str::npos ? "" : k.substr(dot + 1);
        Str sign = v > 0 ? "+" : "-";
        if (head == "nuclear" || head == "space" || head == "flag" || head == "pow" || head == "net" || head == "p") continue;
        if (LABEL.count(head) && sub.empty()) {
            bool good = (head == "fear" || head == "corrupt" || head == "tension") ? v < 0 : v > 0;
            Str unit = head == "rub" ? " bn rub" : head == "hard" ? " bn $" : head == "pop" ? " million" : "";
            out.push_back({statName(head) + " " + sign + num(v) + unit, good});
        } else if (head == "fac") out.push_back({FACTIONS[sub].first + " " + sign + num(v), v > 0});
        else if (head == "rel") out.push_back({"Relations with " + tname(sub) + " " + sign + num(v), v > 0});
        else if (head == "stab") out.push_back({"Stability of " + tname(sub) + " " + sign + num(v), v > 0});
        else if (head == "nat") out.push_back({"Nationalism in " + tname(sub) + " " + sign + num(v), v < 0});
        else if (head == "griev") out.push_back({"Grievance in " + tname(sub) + " " + sign + num(v), v < 0});
        else if (head == "red") out.push_back({"Communists in " + tname(sub) + " " + sign + num(v), v > 0});
        else if (head == "pop") out.push_back({"Population " + sign + num(v) + " million", v > 0});
    }
    return out;
}

// ---------------------------------------------------------------------------- events
void schedule(const Str& id, int delay, const Str& ctx) { G.sched.push_back({id, G.t + delay, ctx}); }
void queueEvent(const Str& id, const Str& ctx) {
    if (!event(id)) return;
    for (auto& q : G.queue) if (q.id == id && q.ctx == ctx) return;
    G.queue.push_back({id, ctx});
}
void gatherEvents() {
    int t = G.t, rand = 0;
    for (size_t i = 0; i < G.sched.size();) {
        if (G.sched[i].at <= t) { auto s = G.sched[i]; G.sched.erase(G.sched.begin() + i); queueEvent(s.id, s.ctx); }
        else i++;
    }
    for (auto& e : EV) {
        if (e.manual) continue;
        if (G.fired.count(e.id) && !e.rep) continue;
        if (e.rep && G.cd.count(e.id) && G.cd[e.id] > t) continue;
        if (e.y) { if (t < Q(e.y, e.q)) continue; if (e.until && year() > e.until) continue; }
        if (e.cond && !e.cond()) continue;
        double p = e.pf ? e.pf() : e.p >= 0 ? e.p : (e.y ? 1.0 : 0.04);
        if (!e.y && rand >= 2) continue;
        if (chance(p)) {
            if (!e.y) rand++;
            queueEvent(e.id); G.fired.insert(e.id);
            if (e.rep) G.cd[e.id] = t + e.cdq;
        }
    }
}
bool choiceOK(const Choice& c, const Str& ctx) { return !c.req || c.req(ctx); }
static void checkLeaderEnd();
void choose(int i) {
    if (G.queue.empty()) return;
    QEv q = G.queue.front();
    const Event* e = event(q.id); if (!e) { G.queue.erase(G.queue.begin()); return; }
    auto chs = e->ch(q.ctx);
    if (i < 0 || i >= (int)chs.size() || !choiceOK(chs[i], q.ctx)) return;
    G.queue.erase(G.queue.begin());
    log(eventTitle(*e, q.ctx) + ": " + chs[i].t, e->big ? "big" : "");
    applyFx(chs[i].fx, q.ctx);
    if (chs[i].run) chs[i].run(q.ctx);
    checkLeaderEnd();
}

// ---------------------------------------------------------------------------- laws, budget, projects
bool canPay(double pc, double inf, double rub, double hard) { return G.pc >= pc - 1e-9 && G.inf >= inf - 1e-9 && G.rub >= rub - 1e-9 && G.hard >= hard - 1e-9; }
void pay(double pc, double inf, double rub, double hard) { G.pc -= pc; G.inf -= inf; G.rub -= rub; G.hard -= hard; }

int lawCost(const Str& cat, const Str& id) {
    auto o = lawOpt(cat, id);
    return std::max(1, (int)(3 + mod("lawCost") + (o && o->reform ? mod("reformCost") : 0)));
}
Str lawAvail(const Str& cat, const Str& id) {
    auto o = lawOpt(cat, id); if (!o) return "?";
    if (G.laws[cat] == id) return "In force";
    if (o->y && year() < o->y) return "From " + std::to_string(o->y);
    if (o->req && !o->req()) return "Needs " + o->rq;
    if (G.lawT.count(cat) && G.t - G.lawT[cat] < 4) return "Changed within the year";
    if (G.pc < lawCost(cat, id)) return "Needs " + std::to_string(lawCost(cat, id)) + " political capital";
    return "";
}
bool enactLaw(const Str& cat, const Str& id) {
    if (!lawAvail(cat, id).empty()) return false;
    auto old = law(cat); auto o = lawOpt(cat, id);
    pay(lawCost(cat, id));
    for (auto& f : G.fac) {
        double a = 0, b = 0;
        auto i = o->f.find(f.first); if (i != o->f.end()) a = i->second;
        if (old) { auto j = old->f.find(f.first); if (j != old->f.end()) b = j->second; }
        f.second.sup = clamp(f.second.sup + (a - b) * 0.5);
    }
    G.laws[cat] = id; G.lawT[cat] = G.t;
    if (id == "collect") F("collectivised") = 1;
    if (id == "terror") { F("terror") = 1; G.st["fear"] = clamp(G.st["fear"] + 15); }
    log("Decree: " + o->n + " replaces " + old->n + ".");
    return true;
}
void setBudget(const Str& k, int v) {
    v = (int)clamp(v, 0, 60);
    int diff = v - (int)G.budget[k];
    G.budget[k] = v;
    // take the difference from the others, one point at a time from the largest (or give to the smallest)
    for (int guard = 0; diff != 0 && guard < 400; guard++) {
        Str best; double bv = diff > 0 ? -1 : 1e9;
        for (auto& b : G.budget) {
            if (b.first == k) continue;
            if (diff > 0 && b.second > 0 && b.second > bv) { bv = b.second; best = b.first; }
            if (diff < 0 && b.second < 60 && b.second < bv) { bv = b.second; best = b.first; }
        }
        if (best.empty()) break;
        G.budget[best] += diff > 0 ? -1 : 1; diff += diff > 0 ? -1 : 1;
    }
}
double projCost(const Proj& p) { return p.c * (1 + mod("projCost")); }
Str projAvail(const Proj& p) {
    if (G.built.count(p.id)) return "Completed";
    if (G.proj.count(p.id)) return "Under way";
    if (year() < p.y) return "From " + std::to_string(p.y);
    if (p.req && !p.req()) return "Needs " + p.rq;
    if (G.proj.size() >= 4) return "Four projects already under way";
    if (G.pc < 1) return "Needs 1 political capital";
    return "";
}
bool startProject(const Str& id) {
    auto p = proj(id); if (!p || !projAvail(*p).empty()) return false;
    pay(1); G.proj[id] = 0; log("Work begins: " + p->n + "."); return true;
}
void cancelProject(const Str& id) { G.proj.erase(id); if (auto p = proj(id)) log(p->n + " is abandoned."); }

// ---------------------------------------------------------------------------- campaigns
const Campaign* campaign(const Str& id) { for (auto& c : CAMPAIGNS) if (c.id == id) return &c; return nullptr; }
Str campaignAvail(const Campaign& c) {
    if (G.camp.count(c.id)) return "Under way";
    if (G.built.count("camp_" + c.id)) return fmt("Carried out in %d", G.built["camp_" + c.id] / 4);
    if (year() < c.y) return "From " + std::to_string(c.y);
    if (year() > c.until) return "Its time has passed";
    if (c.req && !c.req()) return "Needs " + c.rq;
    if (G.camp.size() >= 2) return "Two campaigns are already under way";
    if (!canPay(c.pc, 0, c.rub)) return fmt("Needs %.0f political capital%s", c.pc, c.rub > 0 ? fmt(" and %.0f bn rubles", c.rub).c_str() : "");
    return "";
}
bool startCampaign(const Str& id) {
    auto c = campaign(id); if (!c || !campaignAvail(*c).empty()) return false;
    pay(c->pc, 0, c->rub);
    for (auto& f : c->f) { G.fac[f.first].sup = clamp(G.fac[f.first].sup + f.second * 0.6); G.fac[f.first].mem += f.second * 0.5; }
    G.camp[id] = 0;
    log("The campaign begins: " + c->n + ".");
    return true;
}
static void stepCampaigns() {
    std::vector<Str> ids; for (auto& x : G.camp) ids.push_back(x.first);
    for (auto& id : ids) {
        auto c = campaign(id); if (!c) { G.camp.erase(id); continue; }
        applyFx(c->per);
        if (++G.camp[id] >= c->t) {
            applyFx(c->done); G.camp.erase(id); G.built["camp_" + id] = G.t;
            log(c->n + ": the campaign is over.", "");
        }
    }
}

// ---------------------------------------------------------------------------- the Five-Year Plan
std::vector<PlanPrio> PLAN_PRIOS = {
    {"heavy", "Heavy industry", "Steel, coal, machine tools, power stations. Group A before group B.", {{"industry",10},{"infra",4}}, {{"ind",1.12},{"inf",1.1}}},
    {"farm", "Agriculture", "Tractors, fertiliser, irrigation, and bread for the towns.", {{"agri",9},{"consumer",3}}, {{"agr",1.18}}},
    {"people", "The people's welfare", "Flats, shops, clinics: the plan for group B, at last.", {{"consumer",10},{"welfare",4}}, {{"con",1.2},{"soc",1.12}}},
    {"defence", "Defence", "Tanks, aircraft and the factories to make them.", {{"army",9},{"industry",4}}, {{"mil",1.15},{"ind",1.05}}},
    {"science", "Science and technology", "Institutes, computers, the scientific and technical revolution.", {{"tech",9},{"industry",3}}, {{"sci",1.15},{"ind",1.04}}},
};
const char* PLAN_AMB[3] = {"Cautious", "Balanced", "The Plan in Four Years"};
bool planEconomy() { auto e = G.laws["econ"]; return e == "plan" || e == "sovnarkhoz" || e == "kosygin"; }
Str planAvail() {
    if (!planEconomy()) return "Needs a planned economy (Five-Year Plans, the Sovnarkhoz or the Kosygin reform)";
    if (G.plan.on) return "A plan is in force";
    return "";
}
static const PlanPrio* planPrio(const Str& id) { for (auto& p : PLAN_PRIOS) if (p.id == id) return &p; return nullptr; }
Str planName(int num) {
    static const char* ORD[] = {"First","Second","Third","Fourth","Fifth","Sixth","Seventh","Eighth","Ninth","Tenth","Eleventh","Twelfth",
                                "Thirteenth","Fourteenth","Fifteenth","Sixteenth","Seventeenth","Eighteenth","Nineteenth","Twentieth"};
    return Str(num >= 1 && num <= 20 ? ORD[num - 1] : "Next") + " Five-Year Plan";
}
void adoptPlan(const Str& prio, int amb) {
    auto pp = planPrio(prio); if (!pp || !planAvail().empty()) return;
    Plan& P = G.plan; int num = P.num + 1; P = Plan{}; P.on = 1; P.num = num; P.start = G.t; P.prio = prio; P.amb = std::max(0, std::min(2, amb));
    double k = P.amb == 0 ? 0.5 : P.amb == 1 ? 0.8 : 1.15;
    for (auto& g : pp->goals) { P.base[g.first] = G.st[g.first]; double room = std::max(0.3, std::min(1.0, (100 - G.st[g.first]) / 55)); P.goal[g.first] = std::min(98.0, G.st[g.first] + g.second * k * room); }   // nearer the ceiling, smaller targets
    log(fmt("The %s is adopted: %s%s.", planName(num).c_str(), pp->n.c_str(), P.amb == 2 ? ", to be fulfilled in four years" : ""), "big");
}
double planScore() {
    const Plan& P = G.plan; if (!P.on || P.goal.empty()) return 0;
    // the first target of the priority counts double
    auto pp = planPrio(P.prio); double s = 0, w = 0;
    for (auto& g : P.goal) {
        double b = P.base.at(g.first), d = std::max(0.5, g.second - b), k = pp && !pp->goals.empty() && pp->goals[0].first == g.first ? 2 : 1;
        s += k * clamp((G.st[g.first] - b) / d, -0.5, 1.2); w += k;
    }
    return w > 0 ? s / w : 0;
}
static double planMul(const Str& k) {
    const Plan& P = G.plan; if (!P.on || !planEconomy()) return 1;
    auto pp = planPrio(P.prio); if (!pp) return 1;
    auto i = pp->boost.find(k); if (i == pp->boost.end()) return 1;
    double extra = (i->second - 1) * (P.amb == 0 ? 0.7 : P.amb == 1 ? 1.0 : 1.5);
    return 1 + extra;
}
static void stepPlan() {
    Plan& P = G.plan;
    if (!P.on) return;
    if (!planEconomy()) { P.on = 0; log("The Five-Year Plan is abandoned with the planned economy.", "bad"); return; }
    auto& st = G.st;
    if (P.amb == 2) { st["morale"] = clamp(st["morale"] - 0.5); st["corrupt"] = clamp(st["corrupt"] + 0.12); }   // storming, and pripiski
    if (P.amb == 0) st["morale"] = clamp(st["morale"] + 0.15);
    int len = P.amb == 2 ? 16 : 20;
    if (G.t - P.start < len) return;
    double sc = planScore(); Str nm = planName(P.num);
    double big = P.amb == 2 ? 1.6 : P.amb == 1 ? 1.0 : 0.6;
    if (sc >= 0.9) {
        applyFx({{"prestige", 4 * big}, {"pc", 3}, {"morale", 2}, {"fac.hard", 6 * big}, {"fac.reform", 2}, {"fac.mil", 2}, {"fac.sec", 2}});
        P.lastResult = fmt("The %s was fulfilled (%.0f%%).", nm.c_str(), std::min(1.2, sc) * 100);
        log(nm + (P.amb == 2 ? " fulfilled in four years! Banners over every factory gate." : " is fulfilled. Banners over every factory gate."), "good");
    } else if (sc >= 0.6) {
        applyFx({{"fac.hard", -3}, {"prestige", 1}});
        P.lastResult = fmt("The %s was partly fulfilled (%.0f%%).", nm.c_str(), sc * 100);
        log(fmt("The %s is declared fulfilled; Gosplan knows it reached %.0f%%.", nm.c_str(), sc * 100), "");
    } else {
        applyFx({{"fac.hard", -8 * big}, {"fac.reform", -3}, {"prestige", -3 * big}, {"fear", P.amb == 2 ? 4.0 : 0.0}});
        P.lastResult = fmt("The %s failed (%.0f%%).", nm.c_str(), std::max(0.0, sc) * 100);
        log(fmt("The %s has failed, reaching only %.0f%% of its targets. The Politburo wants to know who is to blame.", nm.c_str(), std::max(0.0, sc) * 100), "bad");
    }
    P.on = 0;
}

// ---------------------------------------------------------------------------- where the budget leads
static double tgtF(double x, double scale) { return 100 * (1 - std::exp(-x / scale)); }
static double settleEq(double kk, double share, double m, double dep) { double A = kk * share / 100 * m; return clamp(A / (A / 100 + dep)); }
static double mulInd() { auto& st = G.st; return lawMul("ind") * planMul("ind") * (0.75 + st["infra"] / 200) * (0.8 + st["tech"] / 250) * (G.mob == 3 ? 0.8 : 1); }
static double mulAgr() { auto& st = G.st; return lawMul("agr") * planMul("agr") * (0.8 + st["tech"] / 300) * (0.85 + st["infra"] / 300); }
static double mulTech() { return lawMul("tech") * planMul("sci") * (0.8 + G.st["welfare"] / 250); }
static double armyTarget() { auto& b = G.budget; double mobMil = G.mob == 3 ? 1.6 : G.mob == 2 ? 1.2 : 1;
    return tgtF(b["mil"] * mobMil * planMul("mil") * (0.2 + G.st["industry"] / 80), 12) + bonus("army") * 100; }
static double conTarget() { auto& b = G.budget; double conHit = G.mob == 3 ? 20 : G.mob == 2 ? 6 : 0;
    return tgtF(b["con"] * lawMul("con") * planMul("con") * 0.6 + G.st["industry"] * 0.3 + G.st["infra"] * 0.1, 40) - conHit; }
static double welTarget() { return tgtF(G.budget["soc"] * planMul("soc") * (0.3 + G.st["industry"] / 150), 10); }
static double counterTarget() { return tgtF(G.budget["sec"] * (0.5 + G.st["tech"] / 200), 8) + lawAdd("counterT"); }
Str outlookStat(const Str& b) {
    static const std::map<Str,Str> M = {{"mil","army"},{"ind","industry"},{"agr","agri"},{"con","consumer"},{"inf","infra"},{"sci","tech"},{"sec","counter"},{"soc","welfare"}};
    auto i = M.find(b); return i == M.end() ? "" : i->second;
}
double outlook(const Str& b) {
    auto& bu = G.budget;
    if (b == "ind") return clamp(settleEq(5, bu["ind"], mulInd(), 0.012) - G.exp["timber"] * 2.5);
    if (b == "agr") return settleEq(5, bu["agr"], mulAgr(), 0.01);
    if (b == "inf") return settleEq(4.5, bu["inf"], planMul("inf"), 0.008);
    if (b == "sci") return settleEq(8, bu["sci"], mulTech(), 0.01);
    if (b == "mil") return clamp(armyTarget());
    if (b == "con") return clamp(conTarget());
    if (b == "soc") return clamp(welTarget());
    if (b == "sec") return clamp(counterTarget());
    return -1;
}

// ---------------------------------------------------------------------------- the Politburo
std::vector<Act> POLIT = {
    {"purge", "Purge", "Arrest its leaders. Its power falls, the survivors fall into line, everyone is afraid.", 3},
    {"favour", "Patronage", "Dachas, cars and ministries for its people. Support rises; so does corruption.", 2, 0, 4},
    {"promote", "Promote", "Raise its men to the Presidium. Its power grows.", 2},
};
std::vector<Act> STATE_ACTS = {
    {"propaganda", "Propaganda campaign", "Posters, newsreels, a new hero of labour.", 1, 0, 3, 0, "", {{"morale",4},{"prestige",2}}},
    {"cult", "Cult of personality", "Your portrait in every office and classroom.", 2, 0, 0, 0, "", {{"culture",-3},{"fac.hard",4},{"fac.mil",4},{"fac.sec",4},{"fac.reform",-2}}},
    {"anticorr", "Anti-corruption drive", "Audits, dismissals, a few trials.", 2, 0, 0, 0, "", {{"corrupt",-8},{"fac.hard",-3},{"fac.mil",-2},{"fac.sec",2}}},
    {"showtrial", "Show trial", "Confessions to sabotage and espionage, broadcast to the nation.", 2, 0, 0, 0, "", {{"fear",8},{"prestige",-3},{"fac.sec",4}}},
    {"amnesty", "Amnesty", "Release thousands of prisoners.", 2, 0, 0, 0, "", {{"fear",-8},{"morale",3},{"fac.sec",-5},{"fac.reform",3}}},
    {"dacha", "Rest at the Black Sea", "Three weeks at the dacha in Sochi.", 2, 0, 0, 0, "", {{"health",6}}},
};
int politCost(const Act& a) { return a.id == "purge" ? std::max(1, (int)(a.pc + mod("purgeCost"))) : (int)a.pc; }
Str factionAvail(const Str& aid, const Str& f) {
    for (auto& a : POLIT) if (a.id == aid) {
        if (G.acted.count(aid + f) && G.acted[aid + f] == G.t) return "Done this quarter";
        if (!canPay(politCost(a), 0, a.rub)) return "Not enough resources";
        return "";
    }
    return "?";
}
bool factionAct(const Str& aid, const Str& f) {
    if (!factionAvail(aid, f).empty()) return false;
    const Act* a = nullptr; for (auto& x : POLIT) if (x.id == aid) a = &x;
    pay(politCost(*a), 0, a->rub); G.acted[aid + f] = G.t;
    Fac& Fc = G.fac[f]; auto& st = G.st; Str name = FACTIONS[f].first;
    if (aid == "purge") {
        shiftPow(f, -10); if (f != "sec") shiftPow("sec", 3);
        Fc.mem += 12; Fc.sup = clamp(Fc.sup + 8);
        for (auto& o : G.fac) if (o.first != f) o.second.mem -= 3;
        st["fear"] = clamp(st["fear"] + 6); st["morale"] = clamp(st["morale"] - 2);
        if (f == "mil") { st["army"] = clamp(st["army"] - 7); F("purgedArmy") = G.t + 1; }
        if (f == "reform") st["tech"] = clamp(st["tech"] - 2);
        if (f == "hard") st["prestige"] = clamp(st["prestige"] - 2);
        if (f == "sec") { st["counter"] = clamp(st["counter"] - 8); st["intel"] = clamp(st["intel"] - 5); }
        G.purges++;
        log("Purge of the " + name + ". Arrests through the night.");
    } else if (aid == "favour") { Fc.mem += 10; Fc.sup = clamp(Fc.sup + 6); st["corrupt"] = clamp(st["corrupt"] + 2); log("Favours for the " + name + "."); }
    else if (aid == "promote") { shiftPow(f, 6); Fc.mem += 5; log(name + " men are promoted to the Presidium."); }
    return true;
}
static int actWait(const Str& id) { return id == "dacha" ? 4 : 2; }
Str stateAvail(const Str& id) {
    for (auto& a : STATE_ACTS) if (a.id == id) {
        if (G.acted.count(id) && G.t - G.acted[id] < actWait(id)) return id == "dacha" ? "Once a year" : "Not again so soon";
        if (!canPay(a.pc, 0, a.rub)) return "Not enough resources";
        return "";
    }
    return "?";
}
bool stateAct(const Str& id) {
    if (!stateAvail(id).empty()) return false;
    for (auto& a : STATE_ACTS) if (a.id == id) { pay(a.pc, 0, a.rub); G.acted[id] = G.t; applyFx(a.fx); log(a.n + "."); }
    return true;
}

// ---------------------------------------------------------------------------- diplomacy
std::vector<Act> countryActions(const Str& id) {
    Country* c = C(id); std::vector<Act> out; if (!c) return out;
    bool atWar = false; for (auto& w : G.wars) if (w.foe == id) atWar = true;
    auto A = [&](const Str& aid, const Str& n, double pc, double inf, double rub, double hard, const Str& d, Str why) {
        if (why.empty() && !canPay(pc, inf, rub, hard)) why = "Not enough resources";
        Act a; a.id = aid; a.n = n; a.d = d; a.pc = pc; a.inf = inf; a.rub = rub; a.hard = hard; a.why = why; out.push_back(a);
    };
    if (c->b == "ussr") return republicActions(*c);
    if (atWar || (c->b == "axis" && c->hasNat)) return out;
    A("overture", "Diplomatic overture", 0, 2, 0, 0, fmt("Visits, banquets, a friendship society. Relations +%.0f.", 10 * (1 + mod("relGain"))), "");
    if (c->b != "sat") {
        if (c->trade) A("untrade", "End trade agreement", 0, 0, 0, 0, "Cancel the agreement.", "");
        else A("trade", "Trade agreement", 0, 3, 0, 0, fmt("Earn about %.2f bn $ of hard currency a quarter.", c->e * 0.02 * lawMul("trade")),
               c->r < 15 ? "Relations must be 15 or more" : (c->b == "west" && embargo()) ? "The West has an embargo while tension is over 75" : "");
    }
    if (c->g != "communist") A("fund", "Fund the communists", 0, 2, 2, 0, "Money and advisers for the local party. Communists +8, relations -3.", "");
    if (c->b == "ally" || c->b == "sat" || c->g == "communist" || c->r >= 40) {
        A("ecoaid", "Economic aid", 0, 0, 6, 0, "Credits and machines. Relations +8, their stability +8.", "");
        A("milaid", "Military aid", 0, 0, 5, 0.2, "Tanks, aircraft, advisers. Their army +10, relations +6, world tension +1.", "");
    }
    if (c->b == "neutral" && c->r >= 55) A("alliance", "Treaty of friendship", 0, 5, 0, 0, "A formal alliance: they become our ally.", c->g == "fascist" ? "Not with fascists" : "");
    if (c->b == "ally") A("pact", "Bring into the bloc", 0, 6, 0, 0, "Our military alliance and economic council. They become a satellite.",
                          c->g != "communist" ? "Only a communist government will join" : c->r < 65 ? "Relations must be 65 or more" : "");
    if (c->b == "sat") for (auto& x : needActions(*c)) out.push_back(x);
    if (c->b == "sat") {
        A("crack", "Crush the opposition", 1, 0, 0, 0, "Tanks in the capital, arrests. Stability +20, relations -10, prestige -4, tension +3.", G.st["army"] < 30 ? "The army is too weak" : "");
        A("loosen", "Loosen the reins", 0, 2, 0, 0, "Let them choose their own road, within limits. Relations +10, stability +6, nationalism -8.", "");
        A("annex", "Join the Union", 3, 8, 0, 0, "Admit it as a Soviet republic: its people and wealth, but nationalism and world anger.",
          !bordersUnion(id) ? "Must border the Union" : c->stab < 55 ? "Its stability must be 55 or more" : "");
        A("release", "Let it go", 2, 0, 0, 0, "Withdraw the troops and let it leave the bloc.", "");
    }
    if (c->b != "sat" && c->b != "ally")
        A("invade", "Invade", 3, 0, 0, 0, Str("War. Victory makes it ours; defeat is a humiliation.") + (c->b == "west" ? " The West will defend it." : ""),
          !bordersBloc(id) ? "Must border the Union or a satellite" : G.st["army"] < 25 ? "The army is too weak" : "");
    return out;
}
bool doCountry(const Str& aid, const Str& id) {
    Country* c = C(id); if (!c) return false;
    Act a; bool found = false; for (auto& x : countryActions(id)) if (x.id == aid) { a = x; found = true; }
    if (c->b == "ussr") return doRepublic(aid, *c);
    if (c->b == "sat" && needDef(aid)) return doNeed(aid, *c);
    if (!found || !a.why.empty()) return false;
    pay(a.pc, a.inf, a.rub, a.hard);
    auto& st = G.st; bool west = c->b == "west";
    if (aid == "overture") { c->r = clamp(c->r + 10 * (1 + mod("relGain")), -100, 100); log("An overture to " + c->n + "."); }
    else if (aid == "trade") { c->trade = 1; log("Trade agreement signed with " + c->n + "."); }
    else if (aid == "untrade") { c->trade = 0; log("Trade agreement with " + c->n + " ended."); }
    else if (aid == "fund") { c->red = clamp(c->red + 8); c->r = clamp(c->r - 3, -100, 100); log("Money for the communists of " + c->n + "."); }
    else if (aid == "ecoaid") { c->r = clamp(c->r + 8, -100, 100); c->stab = clamp(c->stab + 8); log("Economic aid to " + c->n + "."); }
    else if (aid == "milaid") { c->p = clamp(c->p + 10); c->r = clamp(c->r + 6, -100, 100); st["tension"] = clamp(st["tension"] + 1); log("Arms for " + c->n + "."); }
    else if (aid == "alliance") { setBloc(id, "ally"); log("Treaty of friendship with " + c->n + ".", "big"); }
    else if (aid == "pact") { setBloc(id, "sat"); c->stab = std::max(c->stab, 50.0); log(c->n + " joins the socialist bloc.", "big"); }
    else if (aid == "crack") {
        if (c->b == "ussr") { c->nat = clamp(c->nat - 15); c->stab = clamp(c->stab - 5); st["morale"] = clamp(st["morale"] - 1); st["fear"] = clamp(st["fear"] + 2); }
        else { c->stab = clamp(c->stab + 20); c->r = clamp(c->r - 10, -100, 100); c->nat = clamp(c->nat - 10); c->griev += 10; st["prestige"] = clamp(st["prestige"] - 4); st["tension"] = clamp(st["tension"] + 3); }
        log("Crackdown in " + c->n + ".");
    }
    else if (aid == "loosen") { c->r = clamp(c->r + 10, -100, 100); c->stab = clamp(c->stab + 6); c->nat = clamp(c->nat - 8); c->lift["self"] = std::min(45.0, c->lift["self"] + 15); log("Moscow loosens its grip on " + c->n + "."); }
    else if (aid == "invest") { c->stab = clamp(c->stab + 12); c->nat = clamp(c->nat - 4); log("An investment programme for " + c->n + "."); }
    else if (aid == "annex") {
        setBloc(id, "ussr"); c->nat = clamp(c->nat + 25); c->stab = 50; st["tension"] = clamp(st["tension"] + 8);
        for (auto s : sats()) s->stab = clamp(s->stab - 5);
        log(c->n + " is admitted to the Union as a Soviet Socialist Republic.", "big");
    }
    else if (aid == "release") {
        if (c->b == "ussr") {
            setBloc(id, "ally"); c->r = 50; c->g = "communist"; c->red = std::max(c->red, 50.0);
            G.fac["hard"].mem -= 8; G.fac["reform"].mem += 3; st["prestige"] = clamp(st["prestige"] - 3);
            for (auto s : ssrs()) if (s->hasNat) s->nat = clamp(s->nat + 4);
            log(c->n + " leaves the Union.", "big");
        } else {
            setBloc(id, "neutral"); c->r = clamp(c->r - 10, -100, 100); st["prestige"] = clamp(st["prestige"] - 3);
            for (auto s : sats()) s->stab = clamp(s->stab - 4);
            log(c->n + " leaves the bloc.", "big");
        }
    }
    else if (aid == "invade") {
        startWarOn(id, "War with " + c->n);
        st["tension"] = clamp(st["tension"] + (west ? 25 : 8)); st["prestige"] = clamp(st["prestige"] - 2);
        c->r = -80; for (auto w : list([](const Country& x) { return x.b == "west"; })) w->r = clamp(w->r - 10, -100, 100);
    }
    return true;
}

// ---------------------------------------------------------------------------- intelligence
std::vector<Act> SPY = {
    {"net", "Build a network", "Recruit officials, journalists, cipher clerks.", 1, 0, 2},
    {"tech", "Steal technology", "Blueprints and samples from their laboratories. More from rich countries.", 1, 0, 1},
    {"disinfo", "Disinformation", "Forged documents, planted stories. Their stability -5, communists +6.", 1, 0, 1},
    {"subvert", "Arm the insurgents", "Guns and money for rebels. Their stability -12, communists +8, tension +2.", 2, 0, 4},
    {"coup", "Organise a coup", "Put the communists in power. Needs a strong party and a weak government.", 3, 0, 8},
};
static int spyMin(const Str& op) { return op == "tech" ? 25 : op == "disinfo" ? 15 : op == "subvert" ? 30 : op == "coup" ? 40 : 0; }
double spyExposure(const Country& c, const Str& op) {
    double base = op == "net" ? 0.07 : op == "tech" ? 0.16 : op == "disinfo" ? 0.1 : op == "subvert" ? 0.18 : 0.25;
    double their = c.b == "west" ? 0.1 : c.g == "fascist" ? 0.1 : 0.03;
    return clamp(base + their - G.st["intel"] / 600 - mod("spy") / 200 + (G.mole ? 0.12 : 0), 0.02, 0.8);
}
double coupChance(const Country& c) { return clamp((c.net * 0.5 + c.red * 0.6 - c.stab * 0.55 + mod("spy") + G.st["intel"] * 0.15 - 10) / 100, 0.03, 0.8); }
Str spyAvail(const Str& op, const Str& id) {
    Country* c = C(id); if (!c) return "?";
    const Act* o = nullptr; for (auto& a : SPY) if (a.id == op) o = &a;
    if (c->b == "ussr" || c->b == "sat") return "Ours already";
    if (c->net < spyMin(op)) return fmt("Network must be %d+", spyMin(op));
    if (op == "coup" && c->g == "communist") return "Already communist";
    if (op == "coup" && c->red < 35) return "Communists must be 35+";
    if (op == "tech" && c->e < 2) return "Nothing worth stealing";
    if (G.acted.count("spy" + id) && G.acted["spy" + id] == G.t) return "One operation a quarter here";
    if (!canPay(o->pc, 0, o->rub)) return "Not enough resources";
    return "";
}
Str spyOp(const Str& op, const Str& id) {
    if (!spyAvail(op, id).empty()) return "";
    Country* c = C(id); const Act* o = nullptr; for (auto& a : SPY) if (a.id == op) o = &a;
    pay(o->pc, 0, o->rub); G.acted["spy" + id] = G.t;
    auto& st = G.st; Str msg; bool ok = true;
    if (op == "net") { c->net = clamp(c->net + 8 + st["intel"] / 8 + mod("spy") / 3); msg = "The network in " + c->n + " grows."; }
    if (op == "tech") { double g = 0.8 + c->e / 12 + c->net / 40; st["tech"] = clamp(st["tech"] + g); msg = fmt("Stolen designs from %s: technology +%.1f.", c->n.c_str(), g); G.stolen++; }
    if (op == "disinfo") { c->stab = clamp(c->stab - 5); c->red = clamp(c->red + 6); msg = "Forgeries spread in " + c->n + "."; }
    if (op == "subvert") { c->stab = clamp(c->stab - 12); c->red = clamp(c->red + 8); st["tension"] = clamp(st["tension"] + 2); msg = "Rifles for the insurgents in " + c->n + "."; }
    if (op == "coup") {
        if (chance(coupChance(*c))) { revolution(id, true); msg = "Coup in " + c->n + "! The communists take power."; log(msg, "big"); return msg; }
        msg = "The coup in " + c->n + " fails. Our people are shot.";
        c->net = 0; c->red = clamp(c->red - 15); c->r = clamp(c->r - 30, -100, 100); st["tension"] = clamp(st["tension"] + 8); st["prestige"] = clamp(st["prestige"] - 5);
        log(msg, "bad"); return msg;
    }
    if (chance(spyExposure(*c, op))) {
        ok = false; msg += " But the ring is exposed: diplomats expelled, relations -15.";
        c->net = std::floor(c->net / 2); c->r = clamp(c->r - 15, -100, 100); if (c->b == "west") st["tension"] = clamp(st["tension"] + 3);
    }
    log(msg, ok ? "" : "bad");
    return msg;
}
Str moleHunt() {
    if (!canPay(2) || (G.acted.count("mole") && G.acted["mole"] == G.t)) return "";
    pay(2); G.acted["mole"] = G.t; auto& st = G.st;
    if (G.mole && chance((st["counter"] + 25) / 110)) {
        G.mole = 0; st["prestige"] = clamp(st["prestige"] + 2); G.fac["sec"].mem += 4;
        Str m = "The mole is caught: a colonel in the General Staff, paid by the Americans."; log(m, "big"); return m;
    }
    st["fear"] = clamp(st["fear"] + 4); st["morale"] = clamp(st["morale"] - 1); st["tech"] = clamp(st["tech"] - 0.5); G.fac["sec"].mem += 2;
    Str m = "The mole hunt finds only innocent men, who are arrested anyway."; log(m); return m;
}

// ---------------------------------------------------------------------------- trade
std::vector<Export> EXPORTS = {
    {"grain", "Grain", "Each level sends abroad food the people could have eaten.", 0.14, [] { return true; }, ""},
    {"timber", "Timber & furs", "Forests of the north. Each level slows industry a little.", 0.07, [] { return true; }, ""},
    {"gold", "Gold", "From Kolyma and the Urals. Each level costs the treasury 2 bn rubles a quarter.", 0.1, [] { return true; }, ""},
    {"arms", "Arms", "Rifles, tanks, jets for friendly regimes. Wears the army a little; earns influence.", 0.1, [] { return G.st["industry"] >= 30; }, "Industry 30"},
    {"oil", "Oil", "Siberian crude. The price moves with the world market.", 0.28, [] { return bonus("oil") > 0; }, "West Siberian Oil"},
    {"gas", "Natural gas", "Piped to Western Europe.", 0.24, [] { return bonus("gas") > 0; }, "Gas export pipeline"},
};
double exportEarn(const Export& e) {
    double p = (e.id == "oil" || e.id == "gas") ? G.oilPrice : 1;
    if (embargo() && e.id == "gas") return 0;
    return e.earn * tradeMul() * p * (embargo() ? 0.6 : 1);
}
std::vector<Import> IMPORTS = {
    {"machines", "Buy machinery", "Turbines, machine tools, whole factories. Industry +2.5.", 1.0, {{"industry",2.5}}, false},
    {"licence", "Buy technology licences", "Licensed Western designs: cars, chemistry, computers. Technology +2.5.", 1.2, {{"tech",2.5}}, true},
    {"grainbuy", "Buy grain", "Shiploads of wheat. Food up for two quarters.", 0.8, {}, false},
    {"goods", "Buy consumer goods", "Jeans, records, Finnish boots in the shops. Consumer goods +5, morale +2.", 0.8, {{"consumer",5},{"morale",2}}, false},
};
Str importAvail(const Import& i) {
    if (G.hard < i.hard) return fmt("Needs %.1f bn $", i.hard);
    if (i.west && embargo()) return "The West has an embargo";
    if (i.west && list([](const Country& c) { return c.trade && (c.b == "west" || c.e >= 8); }).empty()) return "Needs a trade agreement with an industrial country";
    if (G.acted.count("imp" + i.id) && G.acted["imp" + i.id] == G.t) return "Once a quarter";
    return "";
}
bool doImport(const Str& id) {
    for (auto& i : IMPORTS) if (i.id == id) {
        if (!importAvail(i).empty()) return false;
        G.hard -= i.hard; G.acted["imp" + id] = G.t; applyFx(i.fx);
        if (id == "grainbuy") { G.foodImp += 16; G.foodImp2 += 10; }
        log(i.n + "."); return true;
    }
    return false;
}

// ---------------------------------------------------------------------------- wars
War* war(const Str& id) { for (auto& w : G.wars) if (w.id == id) return &w; return nullptr; }
static void addWar(War w) {
    if (war(w.id)) return;
    G.wars.push_back(w);
    if (w.kind == "def" && G.mob < 2) G.mob = 2;
    log(w.n + " begins.", "big");
}
void startWar(const Str& kind) {
    War w; w.id = kind;
    if (kind == "gpw") { bool al = has("westAllies"); w.n = "Great Patriotic War"; w.foe = "GER"; w.kind = "def"; w.front = al ? 50 : 45;
        w.surprise = al ? 0 : has("pact") ? 3 : 2; w.cas = 1.5; w.pat = 1; w.big = 1; w.help = al ? 0.12 : 0; }
    else if (kind == "winter") { w.n = "Winter War"; w.foe = "FIN"; w.kind = "off"; w.front = 45; w.foeX = 2.2; w.cas = 0.05; }
    else if (kind == "manchuria") { w.n = "War with Japan"; w.foe = "JPN"; w.kind = "off"; w.front = 55; w.cas = 0.03; }
    else if (kind == "japanDef") { w.n = "War with Japan"; w.foe = "JPN"; w.kind = "def"; w.front = 50; w.cas = 0.15; w.pat = 1; }
    else if (kind == "afghan") { w.n = "Afghan War"; w.foe = "AFG"; w.kind = "guer"; w.front = 50; w.cap = 70; w.cas = 0.004; }
    else if (kind == "china") { w.n = "Sino-Soviet War"; w.foe = "CHN"; w.kind = "def"; w.front = 50; w.cas = 0.12; }
    else return;
    addWar(w);
}
void startWarOn(const Str& foe, const Str& name) {
    War w; w.id = "war_" + foe; w.n = name; w.foe = foe; w.kind = "off"; w.front = 50; w.cas = 0.05; addWar(w);
}
double ourStrength(const War* w) {
    double q = lawMul("army") * (1 + mod("army")) * (1 + bonus("armyQ")) * (0.6 + G.st["tech"] / 150);
    if (has("purgedArmy") && G.t - (F("purgedArmy") - 1) < 12) q *= 0.85;
    if (w && w->kind == "def") q *= 1 + bonus("defence");
    return G.st["army"] * q * (G.mob == 3 ? 1.15 : 1) * (1 + (w ? w->help : 0));
}
double foeStrength(const War& w) {
    Country* c = C(w.foe); double p = c ? c->p * w.foeX : 0;
    if (w.kind == "guer") p = 25 + w.t * 1.2 + (has("usAidsRebels") ? 20 : 0);
    if (w.surprise > 0) p *= 1.3;
    if (c && c->b == "west" && w.foe != "USA") p += C("USA")->p * 0.6;
    return p;
}
static void occupation(War& w) {
    static const std::pair<const char*, double> zones[] = {{"EST",38},{"LAT",38},{"LIT",38},{"BLR",36},{"UKR",28},{"GEO",8},{"ARM",8},{"AZE",8}};
    for (auto& z : zones) {
        Country* c = C(z.first); if (!c || c->b != "ussr") continue;
        if (!c->occ && w.front < z.second) { c->occ = 1; killPop(c->pop * 0.04, c->id); log(c->n + " is overrun by the enemy.", "bad"); }
        else if (c->occ && w.front > z.second + 15) { c->occ = 0; log(c->n + " is liberated.", "good"); }
    }
    if (w.front < 14 && !has("moscowDanger")) { F("moscowDanger") = 1; queueEvent("moscow"); }
}
static void stepWars() {
    std::vector<Str> ids; for (auto& w : G.wars) ids.push_back(w.id);
    for (auto& id : ids) {
        War* w = war(id); if (!w) continue;
        w->t++;
        if (w->kind == "proxy") continue;
        double ours = ourStrength(w), foe = foeStrength(*w);
        double d = clamp((ours - foe) / 5 + rr(-4, 4), -12, 12);
        w->front = clamp(w->front + d, 0, w->cap);
        if (w->surprise > 0) w->surprise--;
        double cas = w->cas * clamp(foe / (ours + 1), 0.3, 2);
        killPop(cas);
        G.st["army"] = clamp(G.st["army"] - (0.5 + foe * 0.035));
        if (Country* c = C(w->foe)) c->p = clamp(c->p - ours * 0.03 + (w->big ? 0.4 : 0.2));
        w->wear += (w->pat ? 0.25 : 1) * (1 + cas * 2) + (w->kind == "guer" ? 0.8 : 0);
        if (w->id == "gpw") occupation(*w);
        if (w->front >= 100 || (w->kind == "guer" && w->t >= 16 && w->front >= w->cap - 2 && chance(0.12))) endWar(id, "win");
        else if (w->front <= 0) endWar(id, "lose");
        if (G.over.on) return;
    }
}
void endWar(const Str& wid, const Str& how) {
    War* wp = war(wid); if (!wp) return;
    War w = *wp;
    G.wars.erase(G.wars.begin() + (wp - &G.wars[0]));
    if (w.id == "gpw") for (auto c : ssrs()) c->occ = 0;
    if (G.wars.empty() && G.mob > 1) G.mob = 1;
    Country* c = C(w.foe); auto& st = G.st;
    if (how == "win") {
        st["prestige"] = clamp(st["prestige"] + (w.big ? 25 : 8)); G.fac["mil"].mem += w.big ? 15 : 6;
        log(w.n + " ends in victory.", "big");
        if (w.id == "gpw") { F("gpwWon") = G.t; queueEvent("victory"); }
        else if (w.id == "winter") queueEvent("winterWin");
        else if (w.id == "afghan") { setBloc("AFG", "sat"); log("Afghanistan is pacified.", "good"); }
        else if (w.id == "japanDef" || w.id == "manchuria") queueEvent("japanWin");
        else if (w.id == "china") { if (c) c->r = -30; }
        else queueEvent("conquest", w.foe);
    } else if (how == "lose") {
        st["prestige"] = clamp(st["prestige"] - (w.big ? 40 : 15)); G.fac["mil"].mem -= 12; st["morale"] = clamp(st["morale"] - 8);
        log(w.n + " is lost.", "bad");
        if (w.id == "gpw") { gameOver("conquered"); return; }
        if (w.id == "afghan") { setBloc("AFG", "neutral"); C("AFG")->g = "military"; C("AFG")->r = -40; }
        if (w.id == "china") { Country* k = C("KAZ"); if (k && k->b == "ussr") { k->nat = clamp(k->nat + 15); } }
    } else if (how == "peace") log("Peace is signed: the " + w.n + " is over.");
    else if (how == "withdraw") {
        st["prestige"] = clamp(st["prestige"] - 10); G.fac["mil"].mem -= 8; log("Our troops come home from the " + w.n + ".");
        if (w.id == "afghan") { setBloc("AFG", "neutral"); C("AFG")->g = "military"; C("AFG")->r = -30; }
    }
}
std::vector<Act> warActions(const War& w) {
    std::vector<Act> a;
    if (w.id != "gpw") {
        Act p; p.id = "peace";
        if (w.kind == "guer") { p.n = "Withdraw our troops"; p.d = "Bring the boys home. Prestige -10."; }
        else if (w.front >= 50) { p.n = "Negotiate a peace"; p.d = "End the war where the lines stand. Prestige +2."; }
        else { p.n = "Sue for peace"; p.d = "End the war at a price. Prestige -10."; }
        a.push_back(p);
    }
    if (w.id == "gpw" && w.front < 30) { Act b; b.id = "brest"; b.n = "Separate peace"; b.d = "Give the occupied republics to Germany to save the rest. A national humiliation."; a.push_back(b); }
    Act o; o.id = "offensive"; o.n = "Launch an offensive"; o.pc = 2; o.d = "Throw in the reserves. Front +8, heavy losses.";
    o.why = G.pc < 2 ? "Needs 2 political capital" : (G.acted.count("off" + w.id) && G.acted["off" + w.id] == G.t) ? "Once a quarter" : "";
    a.push_back(o);
    return a;
}
void doWar(const Str& aid, const Str& wid) {
    War* w = war(wid); if (!w) return; auto& st = G.st;
    if (aid == "offensive") {
        if (G.pc < 2 || (G.acted.count("off" + wid) && G.acted["off" + wid] == G.t)) return;
        G.pc -= 2; G.acted["off" + wid] = G.t; w->front = clamp(w->front + 8, 0, w->cap); killPop(w->cas * 0.8); st["army"] = clamp(st["army"] - 4); w->wear += 1;
        log("An offensive on the " + w->n + " front.");
        if (w->front >= 100) endWar(wid, "win");
        return;
    }
    if (aid == "peace") {
        if (w->kind == "guer") { endWar(wid, "withdraw"); return; }
        if (w->front >= 50) st["prestige"] = clamp(st["prestige"] + 2); else { st["prestige"] = clamp(st["prestige"] - 10); G.fac["mil"].mem -= 6; }
        if (Country* c = C(w->foe)) c->r = clamp(c->r + 20, -100, 100);
        endWar(wid, "peace"); return;
    }
    if (aid == "brest") {
        for (const char* id : {"EST","LAT","LIT","BLR","UKR"}) { Country* c = C(id); if (c && c->b == "ussr" && c->occ) { c->b = "axis"; c->g = "fascist"; c->occ = 0; c->r = -60; } }
        st["prestige"] = clamp(st["prestige"] - 30); G.fac["hard"].mem -= 15; G.fac["mil"].mem -= 20; F("brest") = 1;
        endWar(wid, "peace"); log("A separate peace with Germany. The western republics are lost.", "bad");
    }
}

// ---------------------------------------------------------------------------- the quarter

static double powerTarget(const Country& c, int y) {
    const Str& id = c.id;
    if (id == "USA") return y < 1940 ? 30 : y < 1946 ? 90 : 100;
    if (id == "GER") { if (has("gerDefeated")) return 10; if (has("nazi")) return clamp(15 + (y - 1933) * 10, 15, 98); if (has("redGermany")) return 40; return 25; }
    if (id == "JPN") { if (has("japDefeated")) return y < 1960 ? 8 : 20; return y < 1937 ? 35 : 60; }
    if (id == "CHN") return c.g == "communist" ? clamp(30 + (y - 1950) * 1.2, 30, 85) : 15 + (y > 1937 ? 5 : 0);
    if (id == "UK") return y < 1946 ? 45 : 35;
    if (id == "FRA") return y < 1946 ? 45 : 30;
    if (id == "ITA") return has("fascistItaly") && y < 1944 ? 30 : 15;
    if (id == "POL") return y < 1945 ? 20 : 15;
    return clamp(c.e * 1.2 + 3 + (c.g == "communist" ? 5 : 0), 2, 40);
}
static void stepWorld() {
    auto& st = G.st; int y = year();
    for (auto& c : G.C) {
        if (c.hidden) continue;
        if (c.b == "ussr") {
            stepRepublic(c);
            continue;
        }
        if (c.b == "axis" && c.hasNat) continue;
        // the end of the empires: colonies go free about when they did, or rise under the red flag if their communists are strong
        static const std::map<Str, std::pair<int, const char*>> INDEP = {
            {"PHL",{1946,""}},{"PAL",{1948,"Israel"}},{"IDN",{1949,""}},{"LBY",{1951,""}},{"SDN",{1956,""}},{"MAR",{1956,""}},
            {"TUN",{1956,""}},{"MYS",{1957,"Malaysia"}},{"BWA",{1960,"Nigeria and Ghana"}},{"FWA",{1960,"West Africa"}},
            {"FEA",{1960,"Equatorial Africa"}},{"COD",{1960,""}},{"MDG",{1960,""}},{"ALG",{1962,""}},{"KEN",{1963,"East Africa"}},{"RHO",{1964,"Zambia and Rhodesia"}}};
        auto ind = INDEP.find(c.id);
        if (c.g == "colony" && ind != INDEP.end() && y >= ind->second.first && chance(0.35)) {
            c.a = ""; if (*ind->second.second) c.n = ind->second.second;
            c.b = "neutral"; c.stab = 40; c.r = clamp(c.r + 15, -100, 100);
            if (c.red >= 50) { revolution(c.id, false); log(c.n + " wins its freedom, and the communists take power.", "good"); }
            else { c.g = chance(0.5) ? "democracy" : "military"; log(c.n + " is independent.", ""); }
            continue;
        }
        bool atWar = false; for (auto& w : G.wars) if (w.foe == c.id && w.kind != "proxy") atWar = true;
        if (!atWar) c.p = clamp(c.p + (powerTarget(c, y) - c.p) * 0.08);
        double base = c.b == "west" ? 15 - st["tension"] * 0.7 : c.b == "sat" ? 55 : c.b == "ally" ? 45 : 0;
        if (c.g == "communist" && c.b != "sat" && c.b != "ally") base += 25;
        if (c.g == "fascist") base -= 20;
        if (c.trade) base += 8;
        c.r = clamp(c.r + (base - c.r) * 0.025, -100, 100);
        if (c.g != "communist") c.red = clamp(c.red + lawAdd("redD") * (c.stab < 45 ? 1.5 : 1) * (c.g == "colony" ? 1.3 : 1) + (c.stab < 35 ? 0.3 : 0) - 0.18);
        else c.red = clamp(c.red + (75 - c.red) * 0.05);
        double stT;
        if (c.b == "sat") {
            if (!c.hasNat) { c.nat = 30; c.hasNat = true; }
            double ss = lawAdd("satStab") + bonus("satStab");
            c.nat = clamp(c.nat + 0.18 - ss * 0.3 + (G.laws["culture"] == "glasnost" ? 0.3 : 0));
            stepSatellite(c);
            stT = 42 + st["morale"] * 0.15 + ss * 10 + (c.r - 50) * 0.25 - c.nat * 0.3 + st["prestige"] * 0.08;
        } else if (c.g == "communist") stT = 55 - (100 - c.r) * 0.05;
        else stT = 62 - c.red * 0.25;
        c.stab = clamp(c.stab + (stT - c.stab) * 0.1 + rr(-3, 3));
        Str rk = "rev_" + c.id;
        if (c.g != "communist" && ((c.red >= 62 && c.stab < 40 && c.b != "west" && chance(0.1)) || (c.red >= 75 && c.stab < 30 && chance(0.12)))) {
            revolution(c.id, false); queueEvent("revolution", c.id);
        } else if (c.b == "sat" && (c.stab < 18 || c.unrest >= 4) && (!G.cd.count(rk) || G.cd[rk] < G.t)) {
            G.cd[rk] = G.t + 8; queueEvent("satRevolt", c.id);
        } else if (c.b == "ally" && c.g == "communist" && c.stab < 20 && chance(0.12)) {
            c.g = "military"; setBloc(c.id, "neutral"); c.r = -20; c.red = clamp(c.red - 30);
            log("Coup in " + c.n + ": the army overthrows our friends.", "bad"); st["prestige"] = clamp(st["prestige"] - 4);
        } else if (c.b == "ally" && c.r < 15) { setBloc(c.id, "neutral"); log(c.n + " drifts away from us.", "bad"); }
    }
}
static void stepSpies() {
    auto& st = G.st;
    if (!G.mole && chance(clamp((55 - st["counter"]) / 600, 0.003, 0.06))) G.mole = 1;
    if (G.mole) { st["intel"] = clamp(st["intel"] - 0.3); if (chance(st["counter"] / 1200)) { G.mole = 0; queueEvent("moleFound"); } }
    for (auto c : list([](const Country& c) { return c.net > 0; })) c->net = clamp(c->net - 0.3 - (c->b == "west" ? 0.3 : 0));
}

Legacy legacy() {
    Leader& L = G.L; auto& s0 = L.s0; auto& st = G.st;
    double yrs = (G.t - L.start) / 4.0, terr = ssrs().size() * 2.0 + sats().size();
    Legacy lg;
    lg.parts = {{"Years in office", (int)std::round(yrs * 1.5)}, {"Economy", (int)std::round((revenue() - s0["rev"]) * 0.8)},
                {"Prestige", (int)std::round(st["prestige"] - s0["prestige"])}, {"The people", (int)std::round((st["morale"] - s0["morale"]) * 0.8)},
                {"Territory", (int)std::round((terr - s0["terr"]) * 4)}, {"Science", (int)std::round((st["tech"] - s0["tech"]) * 0.6)}};
    int dead = (int)std::round(G.dead - s0["dead"]);
    if (dead > 0) lg.parts.push_back({"Lives lost (millions)", -dead});
    for (auto& p : lg.parts) lg.score += p.second;
    auto best = std::max_element(lg.parts.begin() + 1, lg.parts.begin() + 6, [](auto& a, auto& b) { return a.second < b.second; });
    static const std::map<Str,Str> titles = {{"Economy","the Great Builder"},{"Prestige","the Glorious"},{"The people","the Beloved"},{"Territory","the Gatherer of Lands"},{"Science","the Enlightened"}};
    lg.title = lg.score < -20 ? "the Ruinous" : best->second <= 5 ? "the Caretaker" : titles.at(best->first);
    if (has("gpwWon") && F("gpwWon") >= L.start && F("gpwWon") <= G.t) { lg.title = "the Victor"; lg.score += 30; lg.parts.push_back({"Victory in the Great Patriotic War", 30}); }
    return lg;
}
static PastLeader pastOf(const Str& fate, const Str& text, const Legacy& lg) {
    PastLeader p; p.name = G.L.name; p.fate = fate; p.text = text; p.title = lg.title; p.from = G.L.start; p.to = G.t;
    p.born = G.L.born; p.fem = G.L.fem; p.seed = G.L.seed; p.legacy = lg.score; p.traits = G.L.traits; return p;
}
void endLeader(const Str& fate, const Str& text) {
    if (G.over.on) return;
    Legacy lg = legacy();
    G.past.push_back(pastOf(fate, text, lg));
    log(text, "big");
    G.over = Over{true, "leader", fate, text, lg};
    G.queue.clear();
}
void gameOver(const Str& kind) {
    static const std::map<Str,Str> texts = {
        {"conquered", "The front collapses. German armies take Moscow, and the Soviet state ceases to exist."},
        {"centenary", "The Union of Soviet Socialist Republics celebrates its hundredth anniversary."},
        {"dissolved", "The last republics leave. The red flag comes down over the Kremlin."},
        {"collapse", "Strikes, mutinies, republics declaring independence one by one. The Union falls apart."},
        {"nuclear", "The missiles fly. Nobody is left to write the history of the Soviet Union."},
    };
    Legacy lg = legacy();
    Str text = texts.count(kind) ? texts.at(kind) : kind;
    G.past.push_back(pastOf(kind, text, lg));
    G.over = Over{true, "end", kind, text, lg};
    G.queue.clear();
    log(text, "big");
}
static void leaderDies(bool slow) {
    static const char* sudden[] = {"dies of a stroke at the dacha", "dies of a heart attack in the Kremlin", "is found dead in the study one morning"};
    Str how = slow ? "dies after a long illness" : sudden[(int)(rnd() * 3) % 3];
    endLeader("died", G.L.name + " " + how + ", aged " + std::to_string(age()) + ".");
}
static void checkLeaderEnd() { if (G.L.health <= 0 && !G.over.on) leaderDies(true); }
static void leaderChecks() {
    Leader& L = G.L; int a = age();
    if (L.health <= 0) { leaderDies(true); return; }
    if (L.health < 28 && chance((28 - L.health) * 0.006 + (a > 75 ? 0.01 : 0))) { leaderDies(false); return; }
    Str ill = "ill" + std::to_string(L.start);
    if (L.health < 35 && !has(ill)) { F(ill) = 1; queueEvent("illness"); }
    double auth = authority();
    double risk = auth < 28 ? (28 - auth) * 0.012 - mod("coupDef") / 200 : 0;
    bool queued = false; for (auto& q : G.queue) if (q.id == "plot") queued = true;
    if (risk > 0 && chance(risk) && !queued) {
        Str worst; double ws = 1e9; for (auto& f : G.fac) if (f.second.sup < ws) { ws = f.second.sup; worst = f.first; }
        queueEvent("plot", worst);
    }
    if (mod("paranoid") > 0 && chance(0.04)) queueEvent("paranoia");
    if (mod("drunk") > 0 && chance(0.04)) queueEvent("drunk");
}

std::vector<Str> warnings() {
    std::vector<Str> w; auto& st = G.st;
    if (st["food"] < 22) w.push_back("Famine: people are dying of hunger.");
    else if (st["food"] < 35) w.push_back("Food shortages: queues for bread.");
    if (stability() < 25) w.push_back("Unrest: strikes and riots. The state is close to breaking.");
    if (authority() < 30) w.push_back("Your authority is weak: the Politburo may move against you.");
    if (planEconomy() && !G.plan.on) w.push_back("Gosplan awaits your next Five-Year Plan (Economy).");
    if (st["morale"] < 15) w.push_back("The people are in despair: morale has collapsed.");
    if (G.rub < 0) w.push_back("The treasury is in debt.");
    if (G.L.health < 35) w.push_back("Your health is failing.");
    if (st["corrupt"] > 60) w.push_back("Corruption is rotting the state.");
    if (st["tension"] > 85) w.push_back("World tension is near breaking point.");
    for (auto c : ssrs()) if (c->hasNat && !c->core) {
        if (c->unrest >= 4) w.push_back(c->n + " has declared sovereignty. Independence is next (Republics).");
        else if (c->unrest == 3) w.push_back(c->n + ": " + frontName(c->id) + " rules the streets (Republics).");
    }
    for (auto c : sats()) if (c->stab < 25) w.push_back(c->n + " is close to revolt.");
    return w;
}

bool endQuarter() {
    if (!G.queue.empty() || G.over.on) return false;
    auto& st = G.st; auto& b = G.budget; double R = revenue();
    G.report = Report{}; G.report.on = true; G.report.rev = R; G.report.before = st; G.report.pop0 = ussrPop(); G.report.rub0 = G.rub; G.report.hard0 = G.hard;
    std::map<Str,double> e; for (auto& x : b) e[x.first] = R * x.second / 100;

    // the economy: each sector settles where its share of the budget can hold it against wear and tear
    auto settle = [&](const char* k, double share, double kk, double m, double dep) {
        double x = st[k]; return clamp(x + kk * share / 100 * m * (1 - x / 100) - x * dep);
    };
    st["industry"] = settle("industry", b["ind"], 5, mulInd(), 0.012) - G.exp["timber"] * 0.03;
    st["agri"] = settle("agri", b["agr"], 5, mulAgr(), 0.01);
    st["infra"] = clamp(settle("infra", b["inf"], 4.5, planMul("inf"), 0.008) + lawAdd("infraD"));
    st["tech"] = clamp(settle("tech", b["sci"], 8, mulTech(), 0.01) - (G.mole ? 0.15 : 0));
    auto tgt = [](double x, double scale) { return 100 * (1 - std::exp(-x / scale)); };
    st["army"] = clamp(st["army"] + (armyTarget() - st["army"]) * 0.15 - G.exp["arms"] * 0.4);
    st["consumer"] = clamp(st["consumer"] + (conTarget() - st["consumer"]) * 0.25);
    st["welfare"] = clamp(st["welfare"] + (welTarget() - st["welfare"]) * 0.2);
    st["counter"] = clamp(st["counter"] + (counterTarget() - st["counter"]) * 0.2);
    st["intel"] = clamp(st["intel"] + (tgt(b["sec"] * (0.5 + st["tech"] / 200), 10) - st["intel"]) * 0.15);
    G.rub += e["res"];
    if (G.rub < 0) { st["morale"] = clamp(st["morale"] - 1); G.report.notes.push_back("The treasury is in debt: the printing presses run, and prices rise."); }

    // trade
    double earned = 0;
    for (auto c : list([](const Country& c) { return c.trade; })) {
        if (c->b == "west" && embargo()) continue;
        earned += c->e * 0.02 * lawMul("trade") * (c->r < 0 ? 0.5 : 1);
    }
    double grainOut = 0;
    for (auto& x : EXPORTS) {
        int lv = (int)G.exp[x.id]; if (!lv) continue;
        if (!x.req()) { G.exp[x.id] = 0; continue; }
        earned += lv * exportEarn(x);
        if (x.id == "grain") grainOut = lv * 4;
        if (x.id == "gold") G.rub -= lv * 2;
        if (x.id == "arms") G.inf += lv * 0.25;
    }
    G.hard += earned; G.report.earned = earned;

    // great projects
    std::vector<Str> running; for (auto& p : G.proj) running.push_back(p.first);
    for (auto& id : running) {
        const Proj* p = proj(id); double payq = projCost(*p) / p->t;
        if (G.rub >= payq) { G.rub -= payq; G.proj[id]++; }
        else G.report.notes.push_back(p->n + " is stalled: the treasury is empty.");
        if (G.proj[id] >= p->t) {
            G.proj.erase(id); G.built[id] = G.t;
            applyFx(p->done);
            for (auto& x : p->per) G.bonus[x.first] += x.second;
            log(p->n + " is completed.", "good");
            if (!p->ev.empty()) queueEvent(p->ev);
            if (!p->ev2.empty()) schedule(p->ev2, 12 + (int)rr(0, 8));
        }
    }

    stepCampaigns();
    stepPlan();

    // food and people
    if (qtr() == 1) G.harvest = clamp(rr(0.82, 1.12) + (chance(0.08) ? -0.15 : 0), 0.65, 1.15);
    double supply = st["agri"] * 1.55 * lawMul("foodX") * G.harvest * (G.mob == 3 ? 0.85 : 1) + G.foodImp - grainOut + st["infra"] * 0.08;
    double foodT = clamp(supply / foodNeed() * 50);
    st["food"] = clamp(st["food"] + (foodT - st["food"]) * 0.6);
    G.foodImp = G.foodImp2; G.foodImp2 = 0;
    if (st["food"] < 22) { double dead = (22 - st["food"]) * 0.12; killPop(dead); G.famine += dead; G.report.notes.push_back(fmt("Famine: about %.1f million dead this quarter.", dead)); }
    bool atWar = !G.wars.empty();
    for (auto c : ssrs()) {
        double urban = clamp(st["industry"] / 110 + st["welfare"] / 400, 0, 0.85);
        double g = 0.0052 * clamp(st["food"] / 50, 0.3, 1.1) * (1 - urban) * (atWar ? 0.6 : 1) * (c->ca ? 1.6 : 1) * lawMul("popG");
        if (c->occ) g = -0.005;
        c->pop *= 1 + g;
    }

    // society
    double wear = warWeariness();
    double mt = 15 + st["consumer"] * 0.35 + (st["food"] - 30) * 0.45 + st["welfare"] * 0.15 + st["culture"] * 0.06 + st["prestige"] * 0.12 - st["fear"] * 0.12
              + lawAdd("moraleT") + mod("moraleT") - std::min(25.0, wear * 0.4) - std::max(0.0, st["corrupt"] - 40) * 0.2 - (G.mob == 3 ? 3 : 0);
    st["morale"] = clamp(st["morale"] + (mt - st["morale"]) * 0.2 + rr(-1, 1));
    double ft = 8 + st["counter"] * 0.2 + lawAdd("fearT") + mod("fearT");
    st["fear"] = clamp(st["fear"] + (ft - st["fear"]) * 0.2);
    double ct = 15 + st["welfare"] * 0.3 + lawAdd("culT") + st["tech"] * 0.1 - st["fear"] * 0.15;
    st["culture"] = clamp(st["culture"] + (ct - st["culture"]) * 0.15);
    double pb = 15 + st["industry"] * 0.2 + st["army"] * 0.08 + sats().size() * 2 + allies().size() * 0.5 + st["space"] * 5 + st["nuclear"] * 3 + st["culture"] * 0.1;
    st["prestige"] = clamp(st["prestige"] + (pb - st["prestige"]) * 0.04 + lawAdd("prestigeD") + mod("prestigeD"));
    st["corrupt"] = clamp(st["corrupt"] + 0.22 + lawAdd("corruptD") + mod("corruptD") - st["fear"] * 0.006);
    double tt = 35 + lawAdd("tensionT") + st["nuclear"] * 3 + G.wars.size() * 4 + sats().size() * 0.8 + (has("usBomb") ? 5 : 0);
    st["tension"] = clamp(st["tension"] + (tt - st["tension"]) * 0.08);

    // the Politburo
    for (auto& f : G.fac) { f.second.sup = clamp(f.second.sup + (facTarget(f.first) - f.second.sup) * 0.15 + rr(-1.5, 1.5)); f.second.mem *= 0.97; }
    stepPolitics();

    stepWorld();
    stepWars();
    if (G.over.on) return true;
    stepSpies();

    // the leader grows older
    int a = age(); double hd = a < 50 ? 0.15 : a < 60 ? 0.3 : a < 70 ? 0.55 : a < 78 ? 0.9 : 1.4;
    bool bigWar = false; for (auto& w : G.wars) if (w.big) bigWar = true;
    G.L.health = clamp(G.L.health - hd * (1 + mod("healthDecay")) - (bigWar ? 0.3 : 0));

    G.pc = std::min(15.0, G.pc + pcIncome());
    G.inf = std::min(40.0, G.inf + infIncome());

    double stab = stability();
    if (stab < 18) G.crisis++; else G.crisis = std::max(0, G.crisis - 1);
    G.report.pop1 = ussrPop();
    G.hist.push_back(Hist{G.t, (float)R, (float)st["morale"], (float)stab, (float)ussrPop(), (float)st["industry"], (float)authority()});
    if (G.hist.size() > 500) G.hist.erase(G.hist.begin());

    G.t++;
    if (G.t >= Q(2022, 4)) { gameOver("centenary"); return true; }
    if (ssrs().size() <= 1) { gameOver("dissolved"); return true; }
    if (G.crisis >= 6) queueEvent("collapse");
    leaderChecks();
    if (G.over.on) return true;
    gatherEvents();
    return true;
}

// ---------------------------------------------------------------------------- leaders
int traitSum(const std::vector<Str>& t) { int s = 0; for (auto& k : t) if (auto x = trait(k)) s += x->v; return s; }
bool traitsValid(const std::vector<Str>& t, Str* why) {
    int pos = 0; for (auto& k : t) if (trait(k) && trait(k)->v > 0) pos++;
    if (pos > 3) { if (why) *why = "At most three strengths"; return false; }
    if (t.size() > 6) { if (why) *why = "At most six traits"; return false; }
    for (auto& p : TRAIT_CLASH) if (std::count(t.begin(), t.end(), p.first) && std::count(t.begin(), t.end(), p.second)) {
        if (why) *why = trait(p.first)->n + " and " + trait(p.second)->n + " cannot go together"; return false; }
    int s = traitSum(t);
    if (s != 0) { if (why) *why = s > 0 ? fmt("Strengths outweigh weaknesses by %d: add a weakness or drop a strength", s) : fmt("Weaknesses outweigh strengths by %d", -s); return false; }
    return true;
}
std::vector<Str> randomTraits() {
    std::vector<Str> pos, neg;
    for (auto& t : TRAITS) (t.v > 0 ? pos : neg).push_back(t.id);
    for (int tries = 0; tries < 300; tries++) {
        int n = 1 + (int)(rnd() * 3); std::vector<Str> t; int sum = 0;
        while ((int)t.size() < n) { Str p = pick(pos); if (!std::count(t.begin(), t.end(), p)) { t.push_back(p); sum += trait(p)->v; } }
        for (int g = 0; sum > 0 && g < 50; g++) {
            std::vector<Str> cand; for (auto& k : neg) if (!std::count(t.begin(), t.end(), k) && -trait(k)->v <= sum) cand.push_back(k);
            if (cand.empty()) break;
            Str q = pick(cand); t.push_back(q); sum += trait(q)->v;
        }
        if (traitsValid(t)) return t;
    }
    return {"orator", "corrupt"};
}
Str randomName(bool fem) {
    Str first = pick(fem ? FIRST_F : FIRST_M), last = pick(LAST);
    if (fem && !last.empty() && (last.back() == 'v' || last.back() == 'n')) last += "a";
    else if (fem && last.size() > 3 && last.compare(last.size() - 3, 3, "sky") == 0) last = last.substr(0, last.size() - 1) + "aya";
    return first + " " + last;
}
std::vector<NewLeader> candidates() {
    std::vector<NewLeader> out; std::vector<Str> bgs = {"hard", "reform", "mil", "sec"};
    std::vector<Str> orig; for (auto& o : ORIGINS) if (C(o.first) && C(o.first)->b == "ussr") orig.push_back(o.first);
    Rival& R = G.riv;
    if (R.on && R.stand >= 35 && year() - R.born < 80) {   // the rival stands first in line
        NewLeader n; n.fem = R.fem; n.bg = R.fac; n.name = R.name; n.born = R.born; n.traits = randomTraits(); n.pseed = R.seed;
        n.origin = orig.empty() ? "RUS" : pick(orig);
        bgs.erase(std::remove(bgs.begin(), bgs.end(), R.fac), bgs.end());
        out.push_back(n);
    }
    while (out.size() < 3 && !bgs.empty()) {
        NewLeader n; n.fem = chance(year() > 1960 ? 0.15 : 0.05);
        size_t k = (size_t)(rnd() * bgs.size()) % bgs.size(); n.bg = bgs[k]; bgs.erase(bgs.begin() + k);
        n.name = randomName(n.fem); n.born = year() - (int)rr(48, 68); n.traits = randomTraits();
        n.origin = orig.empty() ? "RUS" : pick(orig); n.pseed = (uint32_t)(rnd() * 4e9);
        out.push_back(n);
    }
    return out;
}
static void beginLeader(const NewLeader& nl, bool first) {
    Leader L; L.name = nl.name; L.born = nl.born; L.traits = nl.traits; L.bg = nl.bg; L.origin = nl.origin; L.fem = nl.fem; L.seed = nl.pseed; L.start = G.t;
    int a = year() - nl.born;
    L.health = first ? clamp(100 - std::max(0, a - 35) * 0.6, 40, 98) : clamp(100 - std::max(0, a - 45) * 1.1, 45, 95);
    G.L = L;
    G.L.s0 = {{"rev", revenue()}, {"prestige", G.st["prestige"]}, {"morale", G.st["morale"]}, {"tech", G.st["tech"]},
              {"terr", ssrs().size() * 2.0 + sats().size()}, {"dead", G.dead}};
    if (!first) { for (auto& f : G.fac) f.second.mem = f.second.mem * 0.4 + 6; G.pc = std::max(G.pc, 4.0); }
    if (G.fac.count(L.bg)) { G.fac[L.bg].mem += 15; G.fac[L.bg].sup = clamp(G.fac[L.bg].sup + 10); }
    for (const char* k : {"hard", "reform", "mil"}) { double v = mod(Str("fac_") + k); if (v) { G.fac[k].mem += v; G.fac[k].sup = clamp(G.fac[k].sup + v / 2); } }
    double all = mod("fac_all"); if (all) for (auto& f : G.fac) f.second.mem += all;
    if (Country* home = C(L.origin)) if (home->b == "ussr" && home->hasNat) home->nat = clamp(home->nat - 10);
    if (!G.riv.on || G.riv.name == L.name) { G.riv.on = 0; G.riv.since = G.t + (first ? 4 : 2); }
    else G.riv.stand = clamp(G.riv.stand - 10);      // a new leader's honeymoon
}
void newGame(const NewLeader& nl, uint32_t seed) {
    initData(); initEvents();
    G = State{};
    G.seed = seed ? seed : 12345; G.t = Q(1922, 2);
    G.budget = {{"mil",25},{"ind",15},{"agr",15},{"con",10},{"inf",8},{"sci",6},{"sec",8},{"soc",8},{"res",5}};
    G.laws = START_LAWS;
    G.fac = {{"hard", {35, 45, 0}}, {"reform", {20, 55, 0}}, {"mil", {25, 55, 0}}, {"sec", {20, 55, 0}}};
    G.exp = {{"grain",1},{"gold",0},{"timber",1},{"arms",0},{"oil",0},{"gas",0}};
    G.st = {{"industry",12},{"agri",28},{"infra",10},{"tech",10},{"consumer",18},{"army",38},{"welfare",15},{"culture",40},{"morale",34},
            {"fear",25},{"prestige",22},{"intel",25},{"counter",30},{"corrupt",25},{"food",50},{"tension",45},{"nuclear",0},{"space",0}};
    for (auto& d : COUNTRIES) {
        Country c; c.id = d.id; c.n = d.n; c.a = d.a; c.pieces = splitWords(d.pieces); c.b = d.b; c.g = d.g; c.pop = d.pop; c.e = d.e; c.p = d.p;
        c.r = d.r; c.red = d.red; c.hasNat = d.nat >= 0; c.nat = d.nat >= 0 ? d.nat : 0; c.stab = d.b == "ussr" ? 60 : 55;
        c.hidden = d.hidden; c.core = d.core; c.ca = d.ca;
        // old wounds: the Red Army's invasion of Georgia in 1921, the Basmachi war in Central Asia, the civil war in Ukraine
        static const std::map<Str,double> GRIEF = {{"GEO",20},{"UKR",8},{"UZB",10},{"TJK",12},{"KAZ",6},{"AZE",8},{"ARM",4},{"TKM",6},{"KGZ",6}};
        if (GRIEF.count(c.id)) c.griev = GRIEF.at(c.id);
        if (c.b == "ussr" && !c.core && c.hasNat) initRepublic(c);
        G.C.push_back(c);
    }
    beginLeader(nl, true);
    log("The Central Committee elects " + G.L.name + " General Secretary.", "big");
    gatherEvents();
}
void takeOver(const NewLeader& c) {
    G.over = Over{};
    beginLeader(c, false);
    log(G.L.name + " becomes General Secretary.", "big");
    gatherEvents();
}

}  // namespace gs
