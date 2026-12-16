// save.cpp - the state as plain text: one record a line, fields separated by tabs.
#include "game.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace gs {

static Str num(double v) { char b[40]; snprintf(b, sizeof b, "%.17g", v); return b; }
static Str clean(Str s) { for (auto& ch : s) if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' '; return s; }
static Str join(const std::vector<Str>& v, char sep) { Str o; for (size_t i = 0; i < v.size(); i++) { if (i) o += sep; o += v[i]; } return o; }
static std::vector<Str> split(const Str& s, char sep) { std::vector<Str> o; Str cur; for (char ch : s) { if (ch == sep) { o.push_back(cur); cur.clear(); } else cur += ch; } o.push_back(cur); return o; }
static Str nl2esc(const Str& t) { Str o; for (char ch : t) { if (ch == '\n') o += "\\n"; else if (ch == '\\') o += "\\\\"; else o += ch; } return o; }
static Str esc2nl(const Str& t) { Str o; for (size_t i = 0; i < t.size(); i++) { if (t[i] == '\\' && i + 1 < t.size()) { o += t[i + 1] == 'n' ? '\n' : t[i + 1]; i++; } else o += t[i]; } return o; }
static Str joinWords(const std::vector<Str>& v) { Str o; for (auto& x : v) { if (!o.empty()) o += ' '; o += x; } return o; }

Str saveText() {
    std::ostringstream o; const State& s = G;
    auto L = [&](std::vector<Str> f) { o << join(f, '\t') << '\n'; };
    L({"GENSEK", "1"});
    L({"T", std::to_string(s.t), std::to_string(s.seed)});
    L({"R", num(s.rub), num(s.hard), num(s.pc), num(s.inf), num(s.foodImp), num(s.foodImp2), num(s.harvest), num(s.oilPrice), num(s.dead), num(s.famine),
       std::to_string(s.mob), std::to_string(s.mole), std::to_string(s.purges), std::to_string(s.stolen), std::to_string(s.crisis)});
    L({"L", clean(s.L.name), std::to_string(s.L.born), num(s.L.health), s.L.bg, s.L.origin, std::to_string(s.L.start), std::to_string(s.L.fem), std::to_string(s.L.seed), join(s.L.traits, ',')});
    for (auto& x : s.L.s0) L({"L0", x.first, num(x.second)});
    for (auto& p : s.past) L({"P", clean(p.name), p.fate, clean(p.text), clean(p.title), std::to_string(p.from), std::to_string(p.to), std::to_string(p.born),
                              std::to_string(p.fem), std::to_string(p.seed), num(p.legacy), join(p.traits, ',')});
    auto D = [&](const char* name, const std::map<Str,double>& m) { for (auto& x : m) L({"D", name, x.first, num(x.second)}); };
    D("st", s.st); D("budget", s.budget); D("flags", s.flags); D("bonus", s.bonus); D("exp", s.exp); D("cd", s.cd);
    auto I = [&](const char* name, const std::map<Str,int>& m) { for (auto& x : m) L({"I", name, x.first, std::to_string(x.second)}); };
    I("acted", s.acted); I("lawT", s.lawT); I("proj", s.proj); I("built", s.built); I("camp", s.camp);
    for (auto& x : s.laws) L({"LAW", x.first, x.second});
    { std::vector<Str> f = {"PLAN", std::to_string(s.plan.on), std::to_string(s.plan.start), std::to_string(s.plan.num), std::to_string(s.plan.amb), s.plan.prio, clean(s.plan.lastResult)};
      for (auto& g : s.plan.goal) { f.push_back(g.first); f.push_back(num(s.plan.base.count(g.first) ? s.plan.base.at(g.first) : 0)); f.push_back(num(g.second)); }
      L(f); }
    { std::vector<Str> f = {"CONG", std::to_string(s.cong.num), std::to_string(s.cong.next), std::to_string(s.cong.held), std::to_string(s.cong.at),
                            s.cong.prog, s.cong.fac, clean(nl2esc(s.cong.lastResult))};
      for (auto& p : s.cong.pr) { f.push_back(p.id); f.push_back(num(p.target)); f.push_back(num(p.base)); }
      L(f); }
    { const Rival& r = s.riv;
      L({"RIV", std::to_string(r.on), std::to_string(r.fem), std::to_string(r.born), std::to_string(r.since), std::to_string(r.dossier), std::to_string(r.deputy),
         clean(r.name), r.fac, std::to_string(r.seed), num(r.stand), num(r.amb)}); }
    for (auto& x : s.fac) L({"FAC", x.first, num(x.second.pow), num(x.second.sup), num(x.second.mem)});
    for (auto& c : s.C) L({"C", c.id, clean(c.n), clean(c.a), joinWords(c.pieces), c.b, c.g, num(c.pop), num(c.e), num(c.p), num(c.r), num(c.red), num(c.net),
                           num(c.stab), num(c.nat), std::to_string(c.hasNat), std::to_string(c.trade), std::to_string(c.hidden), std::to_string(c.occ),
                           std::to_string(c.core), std::to_string(c.ca)});
    for (auto& c : s.C) if (!c.need.empty() || c.griev > 0) {   // a republic's own life
        std::vector<Str> f = {"RP", c.id, num(c.griev), num(c.dev), std::to_string(c.unrest), std::to_string(c.cadre), std::to_string(c.sovQ)};
        for (auto& x : c.need) { f.push_back("n" + x.first); f.push_back(num(x.second)); }
        for (auto& x : c.lift) { f.push_back("l" + x.first); f.push_back(num(x.second)); }
        L(f);
    }
    for (auto& w : s.wars) L({"W", w.id, clean(w.n), w.foe, w.kind, num(w.front), num(w.wear), num(w.foeX), num(w.cas), num(w.help), num(w.cap),
                              std::to_string(w.t), std::to_string(w.surprise), std::to_string(w.pat), std::to_string(w.big)});
    for (auto& f : s.fired) L({"F", f});
    for (auto& q : s.queue) L({"Q", q.id, q.ctx});
    for (auto& q : s.sched) L({"S", q.id, std::to_string(q.at), q.ctx});
    for (auto it = s.log.rbegin(); it != s.log.rend(); ++it) L({"LOG", std::to_string(it->t), it->k, clean(it->txt)});
    for (auto& h : s.hist) L({"H", std::to_string(h.t), num(h.rev), num(h.mor), num(h.stab), num(h.pop), num(h.ind), num(h.auth)});
    if (s.over.on) {
        std::vector<Str> f = {"O", s.over.kind, s.over.fate, clean(s.over.text), num(s.over.lg.score), clean(s.over.lg.title)};
        for (auto& p : s.over.lg.parts) { f.push_back(clean(p.first)); f.push_back(std::to_string(p.second)); }
        L(f);
    }
    L({"END"});
    return o.str();
}

bool loadText(const Str& text) {
    initData(); initEvents();
    State s; std::istringstream in(text); Str line; bool head = false, end = false;
    auto d = [](const Str& x) { return strtod(x.c_str(), nullptr); };
    auto i = [](const Str& x) { return atoi(x.c_str()); };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto f = split(line, '\t'); const Str& k = f[0]; size_t n = f.size();
        if (k == "GENSEK") head = true;
        else if (k == "T" && n >= 3) { s.t = i(f[1]); s.seed = (uint32_t)strtoul(f[2].c_str(), nullptr, 10); }
        else if (k == "R" && n >= 16) { s.rub = d(f[1]); s.hard = d(f[2]); s.pc = d(f[3]); s.inf = d(f[4]); s.foodImp = d(f[5]); s.foodImp2 = d(f[6]); s.harvest = d(f[7]);
            s.oilPrice = d(f[8]); s.dead = d(f[9]); s.famine = d(f[10]); s.mob = i(f[11]); s.mole = i(f[12]); s.purges = i(f[13]); s.stolen = i(f[14]); s.crisis = i(f[15]); }
        else if (k == "L" && n >= 10) { s.L.name = f[1]; s.L.born = i(f[2]); s.L.health = d(f[3]); s.L.bg = f[4]; s.L.origin = f[5]; s.L.start = i(f[6]); s.L.fem = i(f[7]);
            s.L.seed = (uint32_t)strtoul(f[8].c_str(), nullptr, 10); s.L.traits = f[9].empty() ? std::vector<Str>{} : split(f[9], ','); }
        else if (k == "L0" && n >= 3) s.L.s0[f[1]] = d(f[2]);
        else if (k == "P" && n >= 12) { PastLeader p; p.name = f[1]; p.fate = f[2]; p.text = f[3]; p.title = f[4]; p.from = i(f[5]); p.to = i(f[6]); p.born = i(f[7]);
            p.fem = i(f[8]); p.seed = (uint32_t)strtoul(f[9].c_str(), nullptr, 10); p.legacy = d(f[10]); p.traits = f[11].empty() ? std::vector<Str>{} : split(f[11], ','); s.past.push_back(p); }
        else if (k == "D" && n >= 4) {
            std::map<Str,double>* m = f[1] == "st" ? &s.st : f[1] == "budget" ? &s.budget : f[1] == "flags" ? &s.flags : f[1] == "bonus" ? &s.bonus : f[1] == "exp" ? &s.exp : f[1] == "cd" ? &s.cd : nullptr;
            if (m) (*m)[f[2]] = d(f[3]);
        }
        else if (k == "I" && n >= 4) {
            std::map<Str,int>* m = f[1] == "acted" ? &s.acted : f[1] == "lawT" ? &s.lawT : f[1] == "proj" ? &s.proj : f[1] == "built" ? &s.built : f[1] == "camp" ? &s.camp : nullptr;
            if (m) (*m)[f[2]] = i(f[3]);
        }
        else if (k == "LAW" && n >= 3) s.laws[f[1]] = f[2];
        else if (k == "PLAN" && n >= 7) {
            s.plan.on = i(f[1]); s.plan.start = i(f[2]); s.plan.num = i(f[3]); s.plan.amb = i(f[4]); s.plan.prio = f[5]; s.plan.lastResult = f[6];
            for (size_t j = 7; j + 2 < f.size(); j += 3) { s.plan.base[f[j]] = d(f[j + 1]); s.plan.goal[f[j]] = d(f[j + 2]); }
        }
        else if (k == "CONG" && n >= 8) {
            s.cong.num = i(f[1]); s.cong.next = i(f[2]); s.cong.held = i(f[3]); s.cong.at = i(f[4]); s.cong.prog = f[5]; s.cong.fac = f[6]; s.cong.lastResult = esc2nl(f[7]);
            for (size_t j = 8; j + 2 < f.size(); j += 3) { Promise p; p.id = f[j]; p.target = d(f[j + 1]); p.base = d(f[j + 2]); s.cong.pr.push_back(p); }
        }
        else if (k == "RIV" && n >= 12) {
            Rival& r = s.riv; r.on = i(f[1]); r.fem = i(f[2]); r.born = i(f[3]); r.since = i(f[4]); r.dossier = i(f[5]); r.deputy = i(f[6]);
            r.name = f[7]; r.fac = f[8]; r.seed = (uint32_t)strtoul(f[9].c_str(), nullptr, 10); r.stand = d(f[10]); r.amb = d(f[11]);
        }
        else if (k == "FAC" && n >= 5) s.fac[f[1]] = Fac{d(f[2]), d(f[3]), d(f[4])};
        else if (k == "C" && n >= 21) {
            Country c; c.id = f[1]; c.n = f[2]; c.a = f[3];
            if (f[4].find(',') != Str::npos) return false;          // a save from before the real map
            c.pieces = splitWords(f[4]);
            c.b = f[5]; c.g = f[6]; c.pop = d(f[7]); c.e = d(f[8]); c.p = d(f[9]); c.r = d(f[10]); c.red = d(f[11]); c.net = d(f[12]); c.stab = d(f[13]); c.nat = d(f[14]);
            c.hasNat = i(f[15]); c.trade = i(f[16]); c.hidden = i(f[17]); c.occ = i(f[18]); c.core = i(f[19]); c.ca = i(f[20]);
            s.C.push_back(c);
        }
        else if (k == "RP" && n >= 7) {
            for (auto& c : s.C) if (c.id == f[1]) {
                c.griev = d(f[2]); c.dev = d(f[3]); c.unrest = i(f[4]); c.cadre = i(f[5]); c.sovQ = i(f[6]);
                for (size_t j = 7; j + 1 < f.size(); j += 2) { if (f[j].size() < 2) continue; (f[j][0] == 'n' ? c.need : c.lift)[f[j].substr(1)] = d(f[j + 1]); }
            }
        }
        else if (k == "W" && n >= 15) { War w; w.id = f[1]; w.n = f[2]; w.foe = f[3]; w.kind = f[4]; w.front = d(f[5]); w.wear = d(f[6]); w.foeX = d(f[7]); w.cas = d(f[8]);
            w.help = d(f[9]); w.cap = d(f[10]); w.t = i(f[11]); w.surprise = i(f[12]); w.pat = i(f[13]); w.big = i(f[14]); s.wars.push_back(w); }
        else if (k == "F" && n >= 2) s.fired.insert(f[1]);
        else if (k == "Q" && n >= 3) s.queue.push_back({f[1], f[2]});
        else if (k == "S" && n >= 4) s.sched.push_back({f[1], i(f[2]), f[3]});
        else if (k == "LOG" && n >= 4) s.log.insert(s.log.begin(), LogE{i(f[1]), f[3], f[2]});
        else if (k == "H" && n >= 8) s.hist.push_back(Hist{i(f[1]), (float)d(f[2]), (float)d(f[3]), (float)d(f[4]), (float)d(f[5]), (float)d(f[6]), (float)d(f[7])});
        else if (k == "O" && n >= 6) { s.over.on = true; s.over.kind = f[1]; s.over.fate = f[2]; s.over.text = f[3]; s.over.lg.score = d(f[4]); s.over.lg.title = f[5];
            for (size_t j = 6; j + 1 < n; j += 2) s.over.lg.parts.push_back({f[j], i(f[j + 1])}); }
        else if (k == "END") end = true;
    }
    if (!head || !end || s.C.empty() || s.laws.empty()) return false;
    for (auto& q : s.queue) if (!event(q.id)) return false;
    G = s;
    return true;
}

}  // namespace gs
