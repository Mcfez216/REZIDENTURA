// game.h - GENSEK: the Soviet Union from 1922, run by you. The rules and the state of the game.
// Nothing here knows how it is drawn: the interface (ui.cpp) and the tests (test.cpp) both use it.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gs {
using Str = std::string;

// ---------------------------------------------------------------------------- effects
/** One change, keyed like "morale", "rub", "fac.hard", "rel.USA", "nat.ssr", "flag.nazi". */
struct FxItem { Str k; double v; };
using Fx = std::vector<FxItem>;

// ---------------------------------------------------------------------------- the state
struct Country {
    Str id, n, a;                       // id, name, a note under the name ("British Raj")
    std::vector<Str> pieces;            // pieces of the real map (mapdata.h)
    Str b, g;                           // bloc: ussr sat ally neutral west axis; government
    double pop = 0, e = 0, p = 0, r = 0, red = 0, net = 0, stab = 55, nat = 0;
    bool hasNat = false;
    int trade = 0, hidden = 0, occ = 0, core = 0, ca = 0;
    // a Soviet republic's own life (republics.cpp)
    std::map<Str,double> need, lift;    // how well each of its needs is met (0-100); what Moscow has done for it locally
    double griev = 0, dev = 45;         // its memory of wrongs; investment in the republic
    int unrest = 0, cadre = 0, sovQ = 0; // stage 0-4; 1 when its First Secretary is a man from Moscow; quarters of sovereignty
};
struct Fac { double pow = 25, sup = 50, mem = 0; };
struct War {
    Str id, n, foe, kind;               // kind: def off guer proxy
    double front = 50, wear = 0, foeX = 1, cas = 0.05, help = 0, cap = 100;
    int t = 0, surprise = 0, pat = 0, big = 0;
};
struct QEv { Str id, ctx; };
struct Sched { Str id; int at = 0; Str ctx; };
struct LogE { int t = 0; Str txt, k; };
struct Hist { int t = 0; float rev = 0, mor = 0, stab = 0, pop = 0, ind = 0, auth = 0; };
struct Leader {
    Str name; int born = 1880; double health = 80; std::vector<Str> traits; Str bg, origin;
    int start = 0, fem = 0; uint32_t seed = 1;
    std::map<Str,double> s0;            // the country as this leader found it, for the legacy
};
struct Legacy { double score = 0; Str title; std::vector<std::pair<Str,int>> parts; };
struct PastLeader {
    Str name, fate, text, title; int from = 0, to = 0, born = 0, fem = 0; uint32_t seed = 1;
    double legacy = 0; std::vector<Str> traits;
};
/** Set when a leader's time is up (kind "leader") or the whole game is (kind "end"). */
struct Over { bool on = false; Str kind, fate, text; Legacy lg; };
/** What happened in the last quarter, for the report. */
/** The Five-Year Plan in force: targets set by Gosplan at its start, judged at its end. */
struct Plan { int on = 0, start = 0, num = 0, amb = 1; Str prio; std::map<Str,double> base, goal; Str lastResult; };
/** A promise made at a Party Congress, judged at the next: id is a stat, or loyal, union, bloc, peace. */
struct Promise { Str id; double target = 0, base = 0; };
struct Congress { int num = 0, next = 0, held = 0, at = 0; Str prog, fac, lastResult; std::vector<Promise> pr; };
/** The ambitious comrade in the Politburo who wants your chair. stand: standing, 0-100; amb: ambition. */
struct Rival { int on = 0, fem = 0, born = 1880, since = 0, dossier = 0, deputy = 0; Str name, fac; uint32_t seed = 1; double stand = 30, amb = 60; };
struct Report { bool on = false; double rev = 0, earned = 0, pop0 = 0, pop1 = 0, rub0 = 0, hard0 = 0; std::map<Str,double> before; std::vector<Str> notes; };

struct State {
    int v = 1, t = 0; uint32_t seed = 1;
    Leader L; std::vector<PastLeader> past;
    std::map<Str,double> st, budget, flags, bonus, exp, cd;
    std::map<Str,int> acted, lawT, proj, built, camp;    // camp: campaigns under way, quarters run
    Plan plan; Congress cong; Rival riv;
    std::map<Str,Str> laws;
    std::map<Str,Fac> fac;
    std::vector<Country> C;
    std::vector<War> wars;
    double rub = 12, hard = 0.5, pc = 4, inf = 3, foodImp = 0, foodImp2 = 0, harvest = 1, oilPrice = 1, dead = 0, famine = 0;
    int mob = 1, mole = 0, purges = 0, stolen = 0, crisis = 0;
    std::set<Str> fired;
    std::vector<QEv> queue; std::vector<Sched> sched;
    std::vector<LogE> log; std::vector<Hist> hist;
    Over over; Report report;
};
extern State G;

// ---------------------------------------------------------------------------- the data
struct Trait { Str id, n; int v; Str d; std::map<Str,double> m; };
struct LawOpt { Str id, n, d; int y = 0; bool reform = false; std::map<Str,double> m, f; std::function<bool()> req; Str rq; };
struct LawCat { Str id, n; std::vector<LawOpt> o; Str grp; };
struct Proj { Str id, n; int y; double c; int t; Str d; Fx done; std::map<Str,double> per; std::function<bool()> req; Str rq, ev, ev2; };
struct CountryDef { Str id, n, a, pieces, b, g; double pop, e, p, r, red, nat; int hidden, core, ca; };
struct Budget { Str id, n, d; };
/** A real Soviet campaign: started for pc and rub, it runs t quarters, applying per each quarter and done at the end. */
struct Campaign {
    Str id, n; int y, until; Str d; double pc, rub; int t; Fx per, done; std::map<Str,double> f;
    std::function<bool()> req; Str rq;
};
struct Background { Str fac, n, d; };

extern std::vector<Trait> TRAITS;
extern std::vector<std::pair<Str,Str>> TRAIT_CLASH;
extern std::vector<LawCat> LAWS;
extern std::map<Str,Str> START_LAWS;
extern std::vector<Proj> PROJECTS;
extern std::vector<Campaign> CAMPAIGNS;
extern std::vector<CountryDef> COUNTRIES;
extern std::vector<Budget> BUDGET;
extern std::vector<Background> BACKGROUNDS;
extern std::vector<std::pair<Str,Str>> ORIGINS;        // republic id, "a Georgian"
extern std::map<Str,std::pair<Str,Str>> FACTIONS;     // id -> name, description
extern std::vector<Str> FIRST_M, FIRST_F, LAST;
void initData();
const Trait* trait(const Str& id);
const LawCat* lawCat(const Str& id);
const LawOpt* lawOpt(const Str& cat, const Str& id);
const Proj* proj(const Str& id);
Str secName(int year);

// ---------------------------------------------------------------------------- events
struct Choice {
    Str t; Fx fx;
    std::function<void(const Str& ctx)> run;
    std::function<bool(const Str& ctx)> req;
    Str rq, tip;
};
struct Event {
    Str id, title; int y = 0, q = 1, until = 0; double p = -1; bool rep = false, manual = false, big = false; int cdq = 12;
    Str pic;                                         // which picture heads the paper: war, famine, space, crowd, kremlin, spy, atom, map
    std::function<bool()> cond;
    std::function<double()> pf;                      // a chance that changes with the state
    std::function<Str(const Str& ctx)> text, titleF;
    std::function<std::vector<Choice>(const Str& ctx)> ch;
};
extern std::vector<Event> EV;
void initEvents();
const Event* event(const Str& id);
Str eventTitle(const Event& e, const Str& ctx);

// ---------------------------------------------------------------------------- basics
double clamp(double x, double a = 0, double b = 100);
double rnd(); double rr(double a, double b); bool chance(double p);
template <class T> const T& pick(const std::vector<T>& v) { return v[(size_t)(rnd() * v.size()) % v.size()]; }
inline int Q(int y, int q = 1) { return y * 4 + q - 1; }
int year(); int qtr(); int age(const Leader& L); int age();
Str dateStr(int t = -1);
Str fmt(const char* f, ...);
void log(const Str& txt, const Str& k = "");
double& F(const Str& flag);                       // a flag (0 when never set)
bool has(const Str& flag);

// ---------------------------------------------------------------------------- the world
Country* C(const Str& id);
std::vector<Country*> list(const std::function<bool(const Country&)>& f);
std::vector<Country*> ssrs(); std::vector<Country*> sats(); std::vector<Country*> allies();
double ussrPop();
std::vector<Str> neighbours(const Str& id);
bool bordersBloc(const Str& id); bool bordersUnion(const Str& id);
void setBloc(const Str& id, const Str& b);
void revolution(const Str& id, bool coup);
/** Moves pieces of the map ("GDR", "NVN LAO") from one country to another, with that share of its people. */
void transfer(const Str& from, const Str& pieces, const Str& to, double popShare);
void partition(const Str& oldId, const Str& give, const Str& newId, double popShare, const Str& rename);
std::vector<Str> splitWords(const Str& s);
Str tname(const Str& id);

// ---------------------------------------------------------------------------- modifiers and figures
const LawOpt* law(const Str& cat);
double lawMul(const Str& k); double lawAdd(const Str& k);
double mod(const Str& k); double bonus(const Str& k);
double revenue(); double stability(); double authority(); double facTarget(const Str& k);
double pcIncome(); double infIncome(); double warWeariness(); double foodNeed(); double tradeMul(); bool embargo();

// ---------------------------------------------------------------------------- effects
void applyFx(const Fx& fx, const Str& ctx = "");
struct Chip { Str t; bool good; };
std::vector<Chip> describe(const Fx& fx);
void killPop(double m, const Str& where = "");
void shiftPow(const Str& f, double v);
Str statName(const Str& k);
/** The Russian for an interface label (lang.cpp), or null. */
const Str* russianOf(const Str& en);

// ---------------------------------------------------------------------------- events
void schedule(const Str& id, int delay, const Str& ctx = "");
void queueEvent(const Str& id, const Str& ctx = "");
void gatherEvents();
bool choiceOK(const Choice& c, const Str& ctx);
void choose(int i);

// ---------------------------------------------------------------------------- the player's actions
bool canPay(double pc, double inf = 0, double rub = 0, double hard = 0);
void pay(double pc, double inf = 0, double rub = 0, double hard = 0);
int lawCost(const Str& cat, const Str& id); Str lawAvail(const Str& cat, const Str& id); bool enactLaw(const Str& cat, const Str& id);
void setBudget(const Str& k, int v);
double projCost(const Proj& p); Str projAvail(const Proj& p); bool startProject(const Str& id); void cancelProject(const Str& id);

struct Act { Str id, n, d; double pc = 0, inf = 0, rub = 0, hard = 0; Str why; Fx fx; };
extern std::vector<Act> POLIT, STATE_ACTS, SPY;
int politCost(const Act& a);
Str factionAvail(const Str& aid, const Str& f);
bool factionAct(const Str& aid, const Str& f);
Str stateAvail(const Str& id);
bool stateAct(const Str& id);
std::vector<Act> countryActions(const Str& id);
bool doCountry(const Str& aid, const Str& id);
double spyExposure(const Country& c, const Str& op); double coupChance(const Country& c);
Str spyAvail(const Str& op, const Str& id);
Str spyOp(const Str& op, const Str& id);
Str moleHunt();

struct Export { Str id, n, d; double earn; std::function<bool()> req; Str rq; };
struct Import { Str id, n, d; double hard; Fx fx; bool west; };
extern std::vector<Export> EXPORTS; extern std::vector<Import> IMPORTS;
double exportEarn(const Export& e);
Str importAvail(const Import& i); bool doImport(const Str& id);

// ---------------------------------------------------------------------------- campaigns and the Plan
Str campaignAvail(const Campaign& c);
bool startCampaign(const Str& id);
const Campaign* campaign(const Str& id);
struct PlanPrio { Str id, n, d; std::vector<std::pair<Str,double>> goals; std::map<Str,double> boost; };
extern std::vector<PlanPrio> PLAN_PRIOS;
extern const char* PLAN_AMB[3];
bool planEconomy();                       // the economic system works by Five-Year Plans
Str planAvail();                          // "" when a new plan can be adopted
void adoptPlan(const Str& prio, int amb);
double planScore();                       // 0..1.2: how much of the plan is fulfilled so far
Str planName(int num);
/** Where a budget sector settles if its share stays as it is (the stat it feeds, 0-100); -1 for the reserve. */
double outlook(const Str& budgetId);
Str outlookStat(const Str& budgetId);

// ---------------------------------------------------------------------------- the republics (republics.cpp)
struct NeedDef { Str id, n, d, act, actD; };
extern const std::vector<NeedDef> NEEDS;
const NeedDef* needDef(const Str& id);
std::vector<std::pair<Str,double>> needsOf(const Str& id);   // a republic's three needs, with their weights
double needTarget(const Country& c, const Str& need);         // where a need is heading
double contentment(const Country& c);
Str worstNeed(const Country& c);
Str unrestName(int stage); Str unrestText(const Country& c);
Str frontName(const Str& id); Str adjOf(const Str& id); Str capitalOf(const Str& id);
double unrestRevenue(const Country& c);                       // the share of its wealth that still reaches Moscow
void initRepublic(Country& c);
void stepRepublic(Country& c);
std::vector<Act> republicActions(const Country& c);
std::vector<Act> needActions(const Country& c);        // meeting a republic's or a satellite's needs
bool doNeed(const Str& aid, Country& c);
void stepSatellite(Country& c);
Str moodName(const Country& c);                         // the stage of unrest, in words fit for a republic or a satellite
bool doRepublic(const Str& aid, Country& c);

// ---------------------------------------------------------------------------- politics (politics.cpp)
int nextCongress(int after, int* num); Str roman(int n); Str congressName(int num);
double promiseNow(const Promise& p); bool promiseKept(const Promise& p); Str promiseText(const Promise& p); Str promiseWhere(const Promise& p);
Str congressText(); std::vector<Choice> congressChoices();
void newRival(); std::vector<Act> rivalActions(); bool rivalAct(const Str& aid);
void stepPolitics();
/** One line of the agenda: what most needs the General Secretary. go: "tab:Economy", "rep:UKR" (a republic or satellite), "map:POL". level 2 urgent, 1 warning, 0 an opportunity. */
struct AgendaItem { Str text, go, why; int level = 0; };
std::vector<AgendaItem> agenda();

// ---------------------------------------------------------------------------- wars
void startWar(const Str& kind);
void startWarOn(const Str& foe, const Str& name);
War* war(const Str& id);
double ourStrength(const War* w); double foeStrength(const War& w);
std::vector<Act> warActions(const War& w);
void doWar(const Str& aid, const Str& wid);
void endWar(const Str& wid, const Str& how);

// ---------------------------------------------------------------------------- the game
struct NewLeader { Str name; int born = 1880; std::vector<Str> traits; Str bg = "hard", origin = "RUS"; int fem = 0; uint32_t pseed = 1; };
void newGame(const NewLeader& nl, uint32_t seed);
bool endQuarter();
void endLeader(const Str& fate, const Str& text);
void gameOver(const Str& kind);
Legacy legacy();
std::vector<Str> randomTraits();
bool traitsValid(const std::vector<Str>& t, Str* why = nullptr);
int traitSum(const std::vector<Str>& t);
Str randomName(bool fem);
std::vector<NewLeader> candidates();
void takeOver(const NewLeader& c);
std::vector<Str> warnings();

// ---------------------------------------------------------------------------- saving
Str saveText();
bool loadText(const Str& s);

}  // namespace gs
