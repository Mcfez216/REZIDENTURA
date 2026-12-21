// sim.h - the rules. One call to endDay() resolves the three blocks of the current day, then the
// other officers' work, then the night (agents working, drops being serviced, the adversary
// investigating, the lab, the cipher room, the pouch), then rolls the dawn of the next day.
//
//   sim_day.cpp     orders and everything that happens in the street
//   sim_night.cpp   night, dawn, Centre's answers, the other officers, history
//   sim_career.cpp  starting a posting, ending it, the years at Centre, the end of the career
//   sim_spy.cpp     officers of foreign services, exfiltration, listening devices
//   sim_tutorial.cpp the training course
//   sim_life.cpp    the watchers' cars, getting about, agents' own lives, the monthly returns
//   sim_world.cpp   weather and light, holidays, safe flats, Centre's verification, the operational game
//   sim_events.cpp  the events deck, the changing city, agents' skills
//   sim_trade.cpp   chicken feed and playback, confidential contacts, walk-in letters, escape plans, the summons
//   sim_office.cpp  the year's plan and attestation, home and leave, your own money, your patron, compromise operations
//   sim_text.cpp    the texts the screens show (dossier, stores, station, accounts ...)
//
// The screens never change the game except through the public functions of this class.
#pragma once
#include "content.h"
#include "core.h"
#include <set>

std::string gx(const Person* p, const std::string& s);      // "he/his/him" -> "she/her/her" when p is a woman
// A text in both languages: the English, then the Russian after an invisible separator. Only the decision window shows it,
// and it shows the half for the language chosen in Settings (enOf / ruOf). Saves keep it as one string.
inline const char BILINGUAL = '\x1f';
inline std::string bil(const std::string& en, const std::string& ru) { return en + BILINGUAL + ru; }
inline std::string enOf(const std::string& s) { size_t k = s.find(BILINGUAL); return k == std::string::npos ? s : s.substr(0, k); }
inline std::string ruOf(const std::string& s) { size_t k = s.find(BILINGUAL); return k == std::string::npos ? s : s.substr(k + 1); }
std::string ruCurrency(const char* en);                     // "pounds" -> "фунтов"
std::string ruYears(int n);                                 // "1 год", "3 года", "5 лет"
std::string word(float v, const char* const* w, int n);
int ulen(const std::string& s);                             // length in characters (UTF-8 aware)
std::string pad(const std::string& s, int n);
std::string pad(const std::string& s, int n, char fill);
std::string clip(const std::string& s, int n);
std::string fstr(const char* fmt, ...);
bool strikeToday(const GameState& g);                       // a transport strike today (sim_events.cpp)
bool meetsAllowed(const GameState& g);                      // stood down, but agents' agreed meetings are kept

extern const char* W_RAPPORT[5];
extern const char* W_COMMIT[5];
extern const char* W_LEVEL[5];
extern const char* W_STAND[5];
extern const char* const RADIO_MODE_LABEL[3];
struct NumEntry { const char* group; const char* text; };
constexpr int N_NUMBOOK = 6;
extern const NumEntry NUMBOOK[N_NUMBOOK];       // the illegal's codebook: what a group from the broadcast means (sim_life3.cpp)
extern const char* const DESK_VERDICT[3];   // what the radio post on the roof listens to (sim_life2.cpp)

/** A short scenario: one posting, one operation, a few months, and a graded result (sim_ops.cpp). */
struct ScenarioDef { const char* name; const char* blurb; int theatre; int opKind; };
extern const ScenarioDef SCENARIOS[];
extern const int N_SCENARIO;

class Sim {
public:
    // ---- colleagues who are other players (sim_world2.cpp)
    bool extHelped(int b, std::string* helper = nullptr) const;
    std::vector<uint8_t> exportPerson(int id, const std::string& to);      // hands a contact or agent over; empty if he cannot be
    bool importPerson(const std::vector<uint8_t>& data, const std::string& from, bool legacy);
    std::vector<uint8_t> personBytes(const Person& p) const;               // for leaving agents in the station safe
    // ---- a double life, and friends (sim_west.cpp)
    std::string drinksWith(Officer& o);
    // ---- the shared world (sim_world2.cpp)
    /** Applies one event from the server (another player's act). Events at or below g.extSeq are ignored. Returns what to tell the player, if anything. */
    std::string applyExternal(int64_t seq, const std::vector<std::string>& ev);
    bool extCovered(int b, int* quality = nullptr, std::string* owner = nullptr) const;
    void ciObserve(int b, int district, int act, const Site* s, const Person* p, bool spotted, bool identified);
    // ---- real time and the city grid (sim_realtime.cpp). The wall-clock time is always passed in.
    static const int RT_SPEED = 7;                          // game seconds per real second: one real day is a game week
    static const int GRID_W = 32, GRID_H = 22;              // the city grid
    int64_t gameMinuteAt(int64_t unixNow) const;            // game minutes since day 0, 00:00
    static int blockAt(int64_t gameMin);
    void startRealtime(int64_t unixNow);
    int defaultOption(const Decision& d) const;
    Pt sitePt(const Site& s) const;
    void cellOf(Pt p, int& x, int& y) const;
    void embassyCell(int& x, int& y) const;
    int cellDistrict(int x, int y) const;
    int travelMinutes(int fx, int fy, int tx, int ty, int mode) const;
    void updatePosition(int64_t nowMin);
    std::string moveTo(int x, int y, int mode, int64_t nowMin);
    Pt positionAt(int64_t nowMin) const;
    std::string actHere(int kind, int arg, int64_t nowMin);
    /**
     * Brings a real-time career up to the given moment: every game day the clock has finished is ended. When the
     * player is away (present == false), a decision that stops the day is taken as a sensible officer would take it.
     * Returns the number of days ended; autos counts the decisions taken for him. Used by the screens and the server.
     */
    int catchUp(int64_t unixNow, bool present, bool street, bool scenes, int& autos, int maxDays = 400);   // 0 look about, 1 search for a site (arg: type), 2 case a site (arg: id), 3 a cafe
    // ---- operations (sim_ops.cpp)
    Operation* activeOp();
    /** Everything at stake now: deadlines, dangers, the coming review - the most urgent first. */
    struct Stake { std::string what, detail; int days = -1; int level = 0; std::string screen; };
    std::vector<Stake> stakes();
    void crashDawn();
    void opOffer(int kind);
    void rivalDawn();                                   // a colleague who wants your place (sim_rivals.cpp)
    void inspectDawn();                                 // an inspector from Centre
    Officer* rival();
    // the day in numbers, ambitions, agents' requests (sim_ambition.cpp)
    void statDawn();
    const MorningFigures* statAgo(int days) const;
    int trend(int what, int days) const;                // 0 Centre, 1 chief, 2 cover, 3 fatigue, 4 surveillance, 5 funds, 6 agents
    std::string sinceYesterday() const;
    void ambitionDawn();
    void ambitionDecide(const Decision& d, int option);
    std::string ambitionEnd(int how, float& score);
    std::string ambitionName(int a) const;
    std::string ambitionText(int a) const;
    int ambitionNow(int a) const;
    int ambitionNeed(int a) const;
    bool ambitionProgress(int& have, int& need) const;
    void agentAskDawn();
    void agentAskDecide(const Decision& d, int option);
    int careerGen = 0;                                  // counts careers begun or loaded, so a window left from the last one can close
    std::vector<std::string> closeCalls;                // today's close calls with surveillance, told as a replay (not saved)                                   // emergency meetings: an agent's call for help, with a deadline
    std::vector<std::pair<std::string, bool>> opStages(const Operation& o);   // each stage, and whether it is done
    std::string nameTraitor();                              // opens the decision that ends a leak hunt
    /** The deputy: on each morning he is on, he puts the routine in order (sim_deputy.cpp). Safe to call more than once a day. */
    void deputyPlan();
    std::string deputyLog;                                  // what he did this morning, for the brief and the report
    /** What an experienced officer puts on the agenda of an ordinary meeting with his agent. */
    void usualAgenda(Order& o, const Person& p, int day) const;
    /** When set, a meeting or a drop of yours that meets surveillance stops the day and asks you (DK_STREET). The screens set it from the settings. */
    bool askInStreet = false;
    /** When set, your own meetings with agents, and recruitment approaches, are played as a scene (DK_SCENE). */
    bool askScenes = false;
    /** When set, the walk to each of your own meetings and drops is played by hand on a street map (DK_WALK). */
    bool askWalk = false;
    /** The walk's set-up, packed into the decision's ref (see approach()). */
    struct Walk { int block = 0, watchers = 0, skill = 0; bool sdr = false, cs = false, meet = false; uint32_t seed = 0; };
    static Walk walkOf(int ref);
    bool walkCourse() const;                // on the course, the exercises that are walked by hand (tail check, meeting, hiding place)
    /** Your own operational acts, as your surveillance log records them: when and where. Nothing hidden. */
    struct Pattern { int grid[7][3] = {}; int dist[8] = {}; int n = 0, slotDow = -1, slotB = -1, slotN = 0, topDist = -1, topDistN = 0; };
    Pattern myPattern(int days) const;
    std::string patternWord(const Pattern& p) const;        // how predictable it looks: "varied" ... "a timetable"
    // ---- birthdays: everybody has one, drawn from the world number, and Centre's files note the round ones
    int birthday(const Person& p, int year) const;          // the day (game day number) of his birthday in that year
    int birthYear(const Person& p) const { return dateOf(p.firstDay).y - p.age; }
    int nearBirthday(const Person& p, int day) const;       // the birthday within ten days of that day, or -99999
    bool presentDue(const Person& p, int day) const;        // a present on that day would be in time, and none has been given
    GameState g;
    /** Set when something happened that the player should look at ("run until event" stops on it). */
    bool attention = false;

    static const int FRAMES = 50;                           // exposures on one Minox cassette

    // ---- starting, saving, loading
    void newCareer(uint64_t seed, const std::string& officer, int difficulty = 1, bool withTraining = false);
    /** A career begun anywhere: at the course (TH_MOSCOW) or at any posting, with a background, difficulty and ironman rule. */
    struct CareerOpts { int start = TH_MOSCOW; int background = 0; int difficulty = 1; bool ironman = false; int scenario = 0; int challenge = 0; int caseTheatre = -1, caseOp = 0, week = 0;
                        int worldDay = 0, worldEnd = 0;
                        bool illegal = false;           // under a false identity: no Embassy, no colleagues, no immunity
                        int internal = 0;               // a year: the Second Chief Directorate in Moscow from that year (0: a career abroad)
                        int agency = 0;
                        int nature = 0;                 // NATURE_LABEL
                        int kids = -1;
                        int delegate = DL_ALL;          // what the deputy decides (DL_*): the "depth" of the game
                        int sbWatch = 100, sbBudget = 100, sbEvents = 100; };   // sandbox rules, per cent of the usual               // -1: as the world number decides              // 2: an officer of the East German service (the HVA of the GDR)      // worldDay > 0: a career in a server's shared world, 1955-1991
    static const int WORLD_TOUR = 3 * 365 + 60;   // a tour in the shared world: a little over three years
    static int worldCity(int theatre, int day);    // Berlin is the Karlshorst of 1979 or of 1986 according to the date
    void newCareer(uint64_t seed, const std::string& officer, const CareerOpts& o);
    static int startRank(int theatre);
    const Officer* rezident() const;
    // the service records (records.h): how this career ended, what it earned, and the line kept for it
    std::string endingKey() const;
    std::vector<int> careerCitations() const;
    std::string archiveLine() const;
    void skipTraining();
    /** The course: fill in today's orders exactly as the exercise card gives them; what to tell the trainee. */
    std::string tutorialAutoPlan();
    /** The number of an exercise as the trainee sees it (1 to 7). */
    static int tutorialNumber(int tut);
    std::vector<uint8_t> save();
    bool load(const std::vector<uint8_t>& data);

    // ---- lookups
    const Theatre& T() const { return THEATRES[g.theatre]; }
    bool training() const { return T().training && !g.internal; }
    /** How hard the world pushes back: 0.75 forgiving, 1 standard, 1.25 unforgiving. */
    float hard() const { return g.difficulty == 0 ? 0.75f : (g.difficulty == 2 ? 1.25f : 1.f); }
    /** A district on our own side of a frontier, where the adversary cannot follow anybody. */
    bool eastSide(int district) const { return T().east[district] && !g.wallDown; }
    Person* person(int id);
    Site* site(int id);
    Roll* roll(int id);
    Requirement* req(int id);
    Officer* officer(int id);
    int P(int base) const { return (int)std::lround(base * T().price); }   // a price in local money
    int cipherQuota() const { return (int)std::lround((300 + 100 * T().role) * (1 + bonus(BN_CIPHER) / 100.f)); }
    int labPerDay() const { return 2 + T().role + (int)bonus(BN_LAB); }
    float& lang() { return g.langs[T().lang]; }
    std::string handlerName(const Person& p);
    bool controlled(const Person& p) const { return p.dangle || p.doubled; }
    Site* agreedSite(const Person& p);
    std::string shortSite(const Site* s);

    // ---- the day planner
    Order routine(int day, int b) const;
    bool isSet(int day, int b) const;
    Order order(int day, int b) const;
    void setOrder(int day, int b, Order o);
    void clearOrder(int day, int b);
    std::string describe(const Order& o);
    std::string validate(const Order& o, int day, int b);   // empty = legal

    // ---- staff actions (no time cost, but cables queue)
    std::string requestTrace(Person& p);
    std::string requestSanction(Person& p);
    std::string requestFunds();
    std::string requestFilm();
    std::string requestCamera();
    std::string requestContainers();
    std::string requestPads();
    std::string requestCS(int day);
    std::string cableSummary(Roll& x);
    // ---- writing up material for Centre (sim_report.cpp)
    static const char* const REL_LABEL[6];
    static const char* const CRED_LABEL[6];
    bool canWriteUp(const Roll& x) const;
    std::string reportDraft(const Roll& x, int src, int rel, int cred, int lead, bool full) const;
    std::string writeUp(int rollId, int src, int rel, int cred, int lead, bool full);
    bool spendOwnFunds(int amount, const std::string& what);
    std::vector<std::string> newspaper() const;      // the week's paper: masthead, date, headline, its story, then other stories (sim_centre.cpp)
    void centreDawn();
    void weekReview();
    // the family, the illegal, the friends (sim_family.cpp)
    std::string agencyText(const std::string& s) const;
    void familySetup(int kids = -1);
    void familyDawn();
    void familyDecide(int ref, int option);
    std::string familyText() const;
    int kidAge(const Kid& k) const;
    void illegalSetup();
    void afterPosting();                     // what an illegal's or a friend's new posting needs on top of the usual
    void illegalCaught(const std::string& text);
    void centreDecide(int option);        // money out of your safe for something outside the game (a corporation)
    std::string sourceNotes(const Roll& x) const;    // what you know of the source, to judge him by
    void judgeWriteUp(Roll& x, float& pts, std::string& line);
    std::string terminate(Person& p);
    std::string setHandler(Person& p, int officerId);
    std::string radioMsg(Person& p, int tempo, int reqId, bool callout);
    std::string instruct(Person& p, int tempo, int reqId);
    std::string requestExfil(Person& p);
    std::string requestBug();
    std::string denounce(Officer& o);
    void strikeWatcher(int id, bool struck);
    std::string rentFlat(int district);
    int flatCost(int district) const;
    std::string requestVerify(Person& p);
    bool dayOff(int day) const;
    std::string holiday(int day) const;
    std::string weatherLine() const;
    // ---- the officer's own affairs (sim_office.cpp)
    std::string bookLeave(int startDay);
    std::string cancelLeave();
    bool onLeave(int day) const;
    std::string setWifeSignal(int siteId);
    std::string buyHomeGift();
    std::string buyGoods();
    std::string giftChief();
    std::string setSkim(int tenths);
    std::string buyAsset(int k);
    std::string prepareCompromise(Person& p, int kind);
    int kompCost(int kind) const;
    std::string privateText();
    // ---- the trade (sim_trade.cpp)
    std::string proposePlayback(Person& p);
    std::string registerContact(Person& p);
    std::string padReport();
    // ---- conveniences for the player (sim_text.cpp)
    enum { TD_PLAN, TD_PEOPLE, TD_SITES, TD_MAT, TD_CENTRE, TD_STATION, TD_ACC, TD_HOME };
    struct Todo { int level; int tab; std::string text; };       // level: 2 urgent, 1 soon, 0 worth knowing; tab: which screen deals with it
    std::vector<Todo> todo();
    std::string renameAgent(Person& p, const std::string& name);
    std::string personalFile();
    std::string planText();
    void retireSite(Site& s) { s.retired = true; }
    void decide(int decisionId, int option);
    void chooseInterlude(int option);

    // ---- the turn
    void endDay();
    static bool isOp(int t);

    // ---- texts for the screens (sim_text.cpp)
    std::string status1();
    std::string status2();
    std::string diary(int day);
    std::string siteNotes(const Site& s);
    std::string dossier(const Person& p, bool withHead = true);
    std::string siteReport(const Site& s);
    std::string districtText(int d);
    std::string serviceNote(const Person& p);
    std::string officerFile(const Officer& o);
    std::string storesText();
    std::string stationText();
    std::string survSummary();
    std::string accSummary();
    std::string careerText();
    std::string summary();
    std::string commsText(const Person& p);
    std::string wittingText(const std::vector<int>& w);
    int unread() const;

    // the service around you (sim_service.cpp)
    int centreLine(int day) const;
    int centreLineSector(int day) const;
    void centreLineDawn();
    std::string centreLineBrief() const;
    std::string betrayal(const HistT& h);
    void betrayedDecide(const Decision& d, int option);
    void betrayalDawn();
    void awardDeed(int bit, const std::string& ru, const std::string& gdr, const std::string& citation);
    void deedsDawn();
    std::string promotionCitation() const;
    void lineNStart();
    void lineNDawn();
    void lineNDecide(const Decision& d, int option);
    void lineNArrested();
    std::string lineNEnd(float& score);
    std::string lineNBrief() const;
    bool interroStart(int kind, const std::string& title, const std::string& text);
    void interroAsk();
    void interroDecide(const Decision& d, int option);
    void interroFinish();
    void serviceDawn();
    int irScoreAdj = 0;                       // how the debrief went, while the recall is being written up
    // sim_more.cpp: the coup, the traitor's traces, the gate, agents' families, old agents, special editions, the timeline, crises
    bool coupStart(const std::string& eval, const std::string& fate, int how);
    void coupDecide(const Decision& d, int option);
    void moleDawn();
    void moleDecide(const Decision& d, int option);
    void gateDawn();
    void gateDecide(const Decision& d, int option);
    void gateOutcome(int kind, int option, bool questioned);
    void agFamDawn();
    void agFamDecide(const Decision& d, int option);
    void lossDecide(const Decision& d, int option);
    void lossScene(Person& p);
    int meetProblem(const Person& p, int b) const;
    int meetPause = 0;                         // set by tonight's scene: the next meeting is put back this many days
    bool meetProblemPlay(Order& o, Person& p, int prob, int f);
    std::string sceneText(Order& o, Person& p, int b);    // (for the tests) the text a meeting scene would stop the evening with, or ""
    void alumniLeave();                       // at the end of a posting: the agents you leave behind
    void alumniDawn();
    void alumniDecide(const Decision& d, int option);
    void extra(const std::string& enHead, const std::string& enBody, const std::string& deHead, const std::string& deBody);
    void moment(int kind, const std::string& text);
    void momentsDawn();
    void shockDawn();
    int shockSector(int day) const { return day <= g.shockUntil ? g.shockSector : -1; }
    void moreDawn();
    std::string careerTimeline() const;      // the whole career, for the album and for printing
    int rtSpeed() const { return g.rtPace == 2 ? 3 : RT_SPEED; }
    // sim_life2.cpp: a trap for you, your health, a Western defector, the radio post, the calendar, the darkroom and the pad
    void life2Posting();
    void life2Dawn();
    void healthDawn();
    void healthDecide(int option);
    void drinkUp(float d);
    std::string healthWords() const;
    std::string seeDoctor();
    /** You go to them: 0 an unsigned letter, 1 a word with their man at a reception, 2 the front door of their Embassy. */
    std::string offerToWest(int how);
    /** Propose to Line KR that you offer yourself to the other side as a traitor, on Centre's orders. */
    std::string proposeDangle();
    /** Why you cannot go to the other side now ("" if you can). */
    std::string westBlocked() const;
    std::string drinkWords() const;
    void honeyDawn();
    void honeyDecide(const Decision& d, int option);
    void defectorDawn();
    void defectorDecide(const Decision& d, int option);
    void defectorLate();
    bool radioWorking() const;
    std::string setRadioMode(int m);
    float radioHitChance() const;
    void radioDawn();
    std::string holidayOn(int day) const;
    std::vector<std::pair<int, std::string>> holidaysAhead(int days) const;
    void calendarDawn();
    bool canDarkroom(const Roll& x) const;
    std::string darkroom(Roll& x, int score);  // you develop it yourself: score 0..100 from the enlarger
    bool canPad() const;
    std::string cipherByHand(int score);      // you encipher the head of the queue yourself: score 0..100 from the pad
    // sim_life3.cpp: the personal column, the numbers station, the desk at Centre, your wife's friend, the body in the street
    void life3Posting();
    void life3Dawn();
    // sim_engage.cpp: the first case of a career, the street walked step by step, the watcher with a name, Centre's goal for the month
    void engageDawn();
    void engagePosting();
    void engageDecide(const Decision& d, int option);
    std::string streetWalk(int b, bool& cov, int& signs, int q, bool tailOn);
    static int streetMoveCount(int v) { int n = 0; while (v) { n++; v /= 4; } return n; }
    bool tailOnTeam(bool cov, bool home, float& det);
    void tailSighting(int signs, bool cov, bool home, bool tailOn, std::string& txt);
    void reportCard(float score, float par);
    void newGoal();
    std::string goalText() const;
    /** What the order form shows before you commit to a street act: how likely trouble is, and why (sim_engage.cpp). */
    struct Risk { int level = -1; std::string word; std::vector<std::pair<bool, std::string>> why; };
    Risk riskPreview(const Order& o, int day, int b);
    float habitLiftAt(int day, int b) const;
    /** Fill the empty blocks of the coming seven days with a sound routine; returns what was placed. */
    std::string fillWeek();
    std::string routeBefore(int day, int b);
    std::string decideText;                  // what came of the last decision answered at the desk (the UI shows it)
    // ---- (fun batch, sim_fun.cpp) the day on the map, moments played by hand, tradecraft, the daily challenge
    /** One of your trips into the city today, as it really was: what you did, and whether a team was on you. Not saved. */
    struct Trail { int block = 0, district = 0, site = -1, route = -1, travel = 0, q = 0, signs = 0, team = 0; bool cov = false, abort = false, home = false; std::string act, where; };
    std::vector<Trail> trail;                // today's trips (filled as the day is played)
    int trailDay = -1;                       // the day they belong to
    std::string trailCaption(const Trail& t) const;     // one line for the replay: what you did, what you saw, what was there
    bool encPlanned = false, encUsed = false;           // a chance encounter is due today; it has happened
    std::vector<Person> encNew;              // people met by chance today (added to g.persons when the trips are over: references into it are live)
    void encounter(int b, int district);                // may stop the day to ask (DK_ENCOUNTER)
    void encounterDecide(int b, int option);
    float pitchMod = 0;                      // the second exchange of an approach, added to its chance (transient)
    std::string pitchTell(const Person& p, int angle) const;   // how he takes the first words
    void brushScene(const Order& o, Person& p, int b, bool& observed, bool& skip);   // may stop the day to ask (DK_BRUSH)
    /** Tradecraft: points earned by results, spent on things you have learned to do. */
    struct Perk { const char* name; const char* what; int cost; };
    static const Perk PERKS[];
    static const int N_PERK;
    bool hasPerk(int k) const { return (g.perks >> k) & 1; }
    std::string buyPerk(int k);
    void earnPerk(int n, const std::string& why);
    float perkBonus(int k) const;
    /** The daily challenge: the same short case for everybody on a calendar day. */
    static int challengeScenario(int day);
    float scenarioScore() const;
    // ---- (batch 7, sim_fun2.cpp) a reception and a dead drop played by hand, the man at the gate questioned, letters, cases of your own
    bool receptionScene(const Order& o, int b);         // may stop the day to ask (DK_RECEPTION); true if the evening was played by hand
    void dropScene(const Site& s, int b, bool load, bool& observed, bool& skip);    // may stop the day to ask (DK_DROP)
    std::string vetText(int ref) const;
    void vetStart(int kind);
    void vetDecide(const Decision& d, int option);
    void agentLetter(Person& p);                        // a few lines in his own words, with his material
    std::string flagLetter(int personId, int idx);      // mark a letter as suspect for Centre's analysts
    static const char* const CASE_OP_NAME[4];
    static std::string caseCode(int theatre, int opIdx, int difficulty, uint32_t seed);
    static bool parseCaseCode(const std::string& code, int& theatre, int& opIdx, int& difficulty, uint32_t& seed);
    static void weekCase(int week, int& theatre, int& opIdx, uint32_t& seed);
    static int caseOpKind(int opIdx);
    std::string scenarioName() const;
    void materialEcho(const Roll& x, Person* p);
    void nemesisPosting();
    void nemesisDawn();
    void nemesisDecide(const Decision& d, int option);
    void nemesisLog(const std::string& t);
    void nemesisAtFunction();
    std::string nemesisMemory() const;
    void arcDawn();
    bool arcKindness(const Person& p) const;
    void rezNote();
    enum AdviceAct { AV_NONE, AV_LIELOW, AV_REST, AV_ROUTE, AV_PAPER, AV_FUNCTION, AV_SCOUT, AV_CASE, AV_PLANWEEK };
    struct Advice { int tab; std::string text, why; int act = AV_NONE, d = -1, b = -1; };
    std::vector<Advice> advice();
    std::string doAdvice(const Advice& a);    // the one-click version: puts the orders in the planner, says what it did
    bool freeBlock(int& d, int& b, const Order& o, bool evening = false);
    /** One click from his file: the next thing to do with him put in the Planner (a lunch, the approach once sanctioned,
     *  or the standard agenda on an agent's next agreed meeting). Says what was done, or why not. (sim_engage.cpp) */
    std::string quickMeet(int personId);
    std::string quickMeetLabel(const Person& p) const;   // the button's words; empty when there is nothing to do in one click   // the first block from today that is left to routine and takes o
    void arcDecide(const Decision& d, int option);
    int goalNow() const;
    void rescaleOldMoney();                       // a save from before the real currencies, put into them
    float tourForecast() const;                  // the tour's score as Centre would mark it today, before the reckoning at the end
    int promotionNeed() const;                   // the tour score that brings the next rank on this posting; 0 if none can
    std::string adBlocked(const Person& p) const;
    std::string placeAd(Person& p);
    std::vector<std::string> adsInPaper() const;
    void adsDawn();
    void numbersDawn();
    std::string numbersAnswer(int code);      // what you decoded the broadcast to mean (an index into NUMBOOK)
    void deskStart();
    void deskRateCase(int i, int verdict);    // 0 genuine, 1 doubtful, 2 fabricated
    void deskSign(int side);                  // 0 your patron's line, 1 the other camp's, 2 nothing
    std::string deskFinish();
    void wifeFriendDawn();
    void wifeFriendDecide(const Decision& d, int option);
    float fieldPenalty() const;
    // ---- the station's development (sim_station.cpp): the monthly grant, its lines, the technical projects
    struct Project { const char* name; int year; int cost; int b1; float a1; int b2; float a2; const char* text; };
    static int projectCount();
    static const Project& project(int i);
    bool projectOpen(int i) const;               // the year allows it and it is not yet done
    bool projectIsDone(int i) const;
    float bonus(int k) const;                    // what the station's lines and finished projects add (BN_*)
    float lineEffect(int line) const;            // 0-1: how much of a line's full effect its recent money buys
    bool stationLayer() const;                   // there is a station to develop (not on the course, not as an illegal)
    int devGrantNext() const;                    // next month's grant, as things stand
    void stationMonth();                         // the first of the month: the grant, split, spent
    std::array<int, AL_N> autoAlloc() const;     // how your deputy would split it
    int autoProject() const;                     // which project he would start next
    std::string setAlloc(std::array<int, AL_N> a);
    std::string startProject(int i);             // put a project in hand (or in the queue, if one is)
    void retireWornRoutes(std::vector<std::string>& did);
    // ---- the internal career (sim_internal.cpp): the Second Chief Directorate in Moscow
    void internalStart(int year);
    void internalDay();
    void internalDecide(const Decision& d, int option);
    IForeigner* iFx(int id);
    ISuspect* iSus(int id);
    ICase* iCase(int id);
    ITraitor* iTr(int id);
    IInformer* iInf(int id);
    int iTeams() const;
    int iStaff() const;
    int iStaffBusy() const;
    std::string iPost() const;
    int iNextOut(const IForeigner& f) const;         // the day his next evening out is due, if an informer has dated them; else -1
    std::string iAssign(int team, int kind, int target, bool close);
    std::string iDrawList(int caseId);
    std::string iIgnoreClue(int caseId, int clue, bool ignore);
    std::string iShelve(int caseId);
    bool iSanction(const ISuspect& s, int check) const;
    std::string iCheck(int suspectId, int check);
    std::string iArrest(int suspectId);
    std::string iClueText(const IClue& k) const;
    bool iFits(const ICase& c, const std::array<int, QA_N>& a) const;
    int iFitCount(const ICase& c) const;
    std::vector<Todo> iTodo();
    std::string internalSummary() const;
    static int iInformerPay(int fid, int k);
    void talkTooMuch();
    void endPosting(int how, const std::string& title, const std::string& text);
private:
    // the internal career's machinery
    std::string iName(int nation);
    std::string iRuName();
    IForeigner& iNewForeigner(int nation, bool spy, int arriveDay);
    void iNewTraitor(int sinceDay);
    ICase& iCaseFor(ITraitor* t);
    void iClue(ITraitor& t, int attr, int grade, const std::string& source);
    void iCheckDone(ISuspect& s);
    void iAlarm(ITraitor& t, const std::string& why);
    void iCaught(ITraitor& t, int how, bool handlerTaken);
    void iExpel(IForeigner& f, bool redHanded);
    void iWitness(ITraitor& t, IForeigner& h, bool close);
    void iPlaybackDay(ITraitor& t, IForeigner& h);
    void iWorldDay();
    void iMonth();
    void iAttestation();
    void iEnd();
    void iEvents();
    void iHistory();
    void iDeputy();
    void iBrief();
    void addMolehunt(float x);
    void westStart();
    void westDawn();
    void westDecide(const Decision& d, int option);
    void escapeBegin(int bonus);
    void escapeDecide(const Decision& d, int option);
    void confrontDecide(const Decision& d, int option);
    bool freeAct = false;                                   // an act on the spot, outside the day's orders
    void opsDawn();
    void rivalDecide(const Decision& d, int option);
    void reviewScore(float& score, float& par);
    void scenarioSetup(int k);
    void scenarioFinish(bool forced, const std::string& why);
    void opEnd(Operation& o, bool won, const std::string& why);
    void opDecide(const Decision& d, int option);
    struct StreetHalt { int block; std::string title, text; std::vector<std::string> opts, whys; int kind = DK_STREET; int real = -1; };
    void scene(Order& o, Person& p, int b);
    void endDayInner();
    std::string streetStakes(const Order& o, Site* st);
    std::string streetStakesRu(const Order& o);
    void birthdayMeeting(const Order& o, Person& p);
    Rng& r() { return g.rng; }
    float rnd(float lo, float hi) { return g.rng.rnd(lo, hi); }
    bool pct(float c) { return g.rng.pct(c); }
    template <size_t N> const char* pick(const char* const (&a)[N]) { return a[g.rng.n((int)N)]; }

    // --- who is acting, and who the text is about
    std::vector<std::string>* rep = nullptr;
    Person* subj = nullptr;
    Actor* A = nullptr;                                     // the officer in the street just now
    Officer* O = nullptr;                                   // null = you
    bool me() const { return O == nullptr; }
    void actAs(Officer* o) { O = o; A = o ? &o->a : &g.you; }
    float fatigueNow() const { return me() ? g.fatigue : 25.f; }
    float noseNow() const { return me() ? g.assessment : O->nose; }
    void tire(float f) { if (me()) g.fatigue += f; }
    void paper(float h) { g.paperwork += me() ? h : h * 0.3f; }

    bool sdrDone[3] = {false, false, false};
    int sdrRoute[3] = {-1, -1, -1};
    std::set<int> attempted;
    std::vector<std::string> gradeLines;
    int pngCause = 0;

    void say(const std::string& s);
    void alert(const std::string& s);
    void file(Person& p, const std::string& s);
    void cable(const std::string& from, const std::string& subject, const std::string& body);
    void money(int delta, const std::string& what);
    void queue(int kind, int ref, int groups, const std::string& subject, int p1 = -1, int p2 = -2, int p3 = 0);
    void pend(int day, int kind, int ref, int amt, int p2 = -2, int p3 = 0);
    void witness(std::vector<int>& list, int officerId);
    void heat(float d);

    // --- foreign services, exfiltration, devices (sim_spy.cpp)
    Person makeSpy(float dangleChance);
    void ciReport(Person& src);
    void krTip();
    void exfiltrate(Person& p);
    void bugNight(Person& p, bool work);
    void arrest(Person& p, const std::string& how);

    // --- the watchers' cars, getting about, agents' lives, the monthly returns (sim_life.cpp)
    void makePool();
    std::string makePlate();
    void makeCar(Car& c);
    float recognise(int b);
    std::string noteVehicle(int b, int district, int signs, bool cov);
    void replate();
    void krVehicles();
    void lifeEvent(Person& p);
    void leaveForPost(Person& p);
    void postingDecision(Person& p);
    void monthRecord();

    // --- the weather, flats, verification, the operational game (sim_world.cpp)
    void weather(bool first);
    int sunTime(int day, bool set) const;
    void flatMeeting(Site& s, Person& p, bool observed, bool longMeet);
    void docSession(const Order& o, Person& p, Site& s);
    void verifyRoll(Person& p, Roll& x);
    void gameStart();
    void gameSanction();
    void gameRound();
    void gameDecide(int kind, int option);
    void embassyReception(int b);

    // --- events, the changing city, agents' skills (sim_events.cpp)
    void events();
    void eventDecide(int ref, int option);
    void cityChanges();
    void referral(Person& p);
    void referralArrives(int agentId);
    void trainAgent(Person& p, int what, bool flat);
    void initSkills(Person& p, bool officer);

    // --- the plan, home and leave, the purse and the patron, compromise operations (sim_office.cpp)
    void planDawn(const Date& d);
    void planDecide(int option);
    void attestation(bool endOfTour);
    void homeNight();
    void officeMonthly();
    void officeHistory(const Date& d);
    void wifeDecide(int option);
    void leaveDawn();
    void leaveDecide(int option);
    int payAgent(Person& p, int amt);
    void skimExposed(const std::string& how);
    void patronFalls(const std::string& how);
    void stageCompromise(Person& p);
    void kompSanction(Person& p);
    void dirtDecide(int option);
    // --- chicken feed, confidential contacts, the letter through the door, escape plans, the summons (sim_trade.cpp)
    void playSanction(Person& p);
    void playbackMeet(Person& p, Site& s);
    void confidRegistered(Person& p);
    void confidTalk(Person& p);
    void walkInLetter();
    void letterTakenUp(bool genuine, int svc);
    void walkInDecide(int ref, int option);
    void letterAnswer(int ref);
    void rehearseEscape(Person& p);
    void escapeSignal(Person& p);
    void escapeSeen(Site& s);
    void escapePickup(Person& p);
    void summons();
    void summonsDecide(int option);

    // --- the training course (sim_tutorial.cpp)
    void tutorialSetup();
    void tutorialDawn();
    void tutorialNight();
    void tutorialIssue();
    void endTraining(bool completed);

    // --- generators (sim_career.cpp)
    int pickNext(float score, std::string& why);
    int pickNextWorld(float score, std::string& why);
    std::string personName(bool maleOnly, bool& female);
    Person makePerson(int sector, float dangleChance);
    void makeDangle(Person& p);
    Site makeSite(int type, int district);
    Site& inherit(int type, int district);
    Requirement* nextRequirement();
    std::string officerName();
    void startPosting(int theatre, bool first);
    void finishCareer(const std::string& title, const std::string& text);
    void casingEstimate(Site& s);

    // --- the day (sim_day.cpp)
    struct Ap { bool abort = false, observed = false; std::string txt; int signs = 0; };
    Ap approach(const Order& o, int b, int district, Site* site);
    void resolve(const Order& o, int b);
    void spot(int sector, const std::string& how, int handler);
    void caseSite(const Order& o, int b);
    void scout(const Order& o, int b);
    void meetOvert(const Order& o, int b);
    void meetClan(const Order& o, int b);
    void agentAgenda(const Order& o, Person& p, Site& s);
    void brushAgenda(const Order& o, Person& p);
    void contactAgenda(const Order& o, Person& p, Site& s);
    void commsPlan(const Order& o, Person& p);
    void pitch(const Order& o, Person& p, Site& s);
    void placeAM(const Order& o, Person& p);
    void socialGain(Person& p, float mult);
    void favour(Person& p);
    void gift(Person& p, int amount);
    void loadDrop(const Order& o, int b);
    void unloadDrop(const Order& o, int b);
    void readSignal(const Order& o, int b);
    void placeSignal(const Order& o, int b);
    void lineN(const Order& o, int b);
    void controlOp(const Order& o, int b);
    bool stakeoutSeen(const Order& o, Site& s);
    void stake(Site& s);
    void advNotices(Person& p);
    void flagrante(Person* p, Site* s);
    void learn(Person& p, int i, float power);
    void learnSome(Person& p, int n, float power);
    void tells(Person& p);
    std::string mood(Person& p);
    Roll& newRoll(Person& p);
    void csWitness(Person* p, Site* s);
    bool csToday(const Order& o) const;

    // --- appointments
    void clearAppointments(const Person& p);
    void schedule(Person& p);
    void fallback(Person& p);
    void nextAppointment(Person& p);

    // --- night and dawn (sim_night.cpp)
    void officersDay();
    void night();
    void sendCable(const OutCable& c);
    void agentNight(Person& p);
    void serviceDrop(Person& p);
    void caught(Person& p);
    void breakdown(Person& p);
    void contactNight(Person& p);
    void credit(int sector, float pts, int reqId);
    void grade(Roll& x);
    void dawn();
    void coverage(Actor& a, bool isYou);
    float habitLift(int b) const;
    void arrive(const Pending& x);
    void monthly();
    void requirements();
    void walkIn();
    void history(const Date& d);
    void moles();
    void defection(Officer& o);
    void blowTo(Officer& o, bool everything);
    void addDecision(int kind, int ref, const std::string& title, const std::string& text, std::vector<std::string> opts);
    void decisionWhys(std::vector<std::string> whys) { if (!g.decisions.empty()) g.decisions.back().whys = std::move(whys); }
    void orderResupply();
    std::vector<int> pickTeam();
};
