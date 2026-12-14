// core.h - everything the game REMEMBERS. No rules live here (they are in sim_*.cpp).
//
//   Rng      our own random generator, so a world number gives the same world on every machine
//   Ar       the save-game archive: every struct has an io() that lists its fields once,
//            and that one list is used for both saving and loading
//   dates    day 0 = Monday 1 January 1968; everything else is counted from there
//   model    Person, Site, Roll, Order, Requirement, Officer ... and GameState, which holds it all
//
// Convention: fields the PLAYER MUST NEVER SEE DIRECTLY are marked HIDDEN. The screens only ever
// show estimates, reports and things an officer could really know.
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

// ============================================================================ random numbers
struct Rng {
    uint64_t s = 1;
    uint64_t next() {                       // splitmix64
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float f() { return (float)((next() >> 40) / 16777216.0); }          // 0 <= f < 1
    int n(int k) { return k <= 0 ? 0 : (int)(next() % (uint64_t)k); }    // 0 .. k-1
    bool pct(float chance) { return f() * 100.f < chance; }
    float rnd(float lo, float hi) { return lo + f() * (hi - lo); }
    bool coin() { return (next() & 1) != 0; }
    float gauss() {                         // normal distribution, mean 0, deviation 1
        float u = std::max(f(), 1e-7f), v = f();
        return std::sqrt(-2.f * std::log(u)) * std::cos(6.2831853f * v);
    }
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ============================================================================ save-game archive
struct Ar {
    std::vector<uint8_t> buf;
    size_t pos = 0;
    bool writing = true, ok = true;
    uint32_t ver = 12;                       // the version of the save being read (older saves lack the newer fields)

    void raw(void* p, size_t n) {
        if (writing) { const uint8_t* b = (const uint8_t*)p; buf.insert(buf.end(), b, b + n); }
        else if (pos + n <= buf.size()) { std::memcpy(p, buf.data() + pos, n); pos += n; }
        else { ok = false; std::memset(p, 0, n); }
    }
    template <class T> Ar& operator&(T& v) {
        if constexpr (std::is_arithmetic<T>::value || std::is_enum<T>::value) raw(&v, sizeof(T));
        else v.io(*this);
        return *this;
    }
    Ar& operator&(std::string& s) {
        uint32_t n = (uint32_t)s.size(); raw(&n, 4);
        if (!writing) { if (n > buf.size()) { ok = false; n = 0; } s.resize(n); }
        if (n) raw(&s[0], n);
        return *this;
    }
    template <class T> Ar& operator&(std::vector<T>& v) {
        uint32_t n = (uint32_t)v.size(); raw(&n, 4);
        if (!writing) { if (n > buf.size()) { ok = false; n = 0; } v.clear(); v.resize(n); }
        for (auto& x : v) *this & x;
        return *this;
    }
    template <class K, class V> Ar& operator&(std::map<K, V>& m) {
        uint32_t n = (uint32_t)m.size(); raw(&n, 4);
        if (writing) { for (auto& kv : m) { K k = kv.first; *this & k & kv.second; } }
        else { m.clear(); if (n > buf.size()) { ok = false; n = 0; } for (uint32_t i = 0; i < n; i++) { K k{}; *this & k; *this & m[k]; } }
        return *this;
    }
    template <class T, size_t N> Ar& operator&(T (&v)[N]) { for (size_t i = 0; i < N; i++) *this & v[i]; return *this; }
    template <class T, size_t N> Ar& operator&(std::array<T, N>& v) { for (auto& x : v) *this & x; return *this; }
};

// ============================================================================ dates
// Civil-date arithmetic (Howard Hinnant's public-domain algorithms).
inline int daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int)doe - 719468;
}
struct Date { int y, m, d, dow; };          // dow: 0 = Monday ... 6 = Sunday
inline const int EPOCH = daysFromCivil(1950, 1, 1);     // day 0 (save version 22 on: the shared world begins in 1955)
inline int dayOf(int y, int m, int d) { return daysFromCivil(y, m, d) - EPOCH; }
inline Date dateOf(int day) {
    int z = day + EPOCH + 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    Date r;
    r.d = (int)(doy - (153 * mp + 2) / 5 + 1);
    r.m = (int)(mp < 10 ? mp + 3 : mp - 9);
    r.y = (int)yoe + era * 400 + (r.m <= 2);
    r.dow = ((((day + 6) % 7) + 7) % 7);    // day 0 (1 January 1950) was a Sunday
    return r;
}
inline bool weekend(int day) { return dateOf(day).dow >= 5; }
inline const char* DOW[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
inline const char* MON[] = {"", "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
inline const char* MONTH[] = {"", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
inline std::string fmtDay(int day) {         // "Mon 2 Sep 1968"
    if (day < -100000) return "-";
    Date d = dateOf(day); char b[40];
    std::snprintf(b, sizeof b, "%s %d %s %d", DOW[d.dow], d.d, MON[d.m], d.y);
    return b;
}
inline std::string fmtShort(int day) {       // "2 Sep 68"
    Date d = dateOf(day); char b[40];
    std::snprintf(b, sizeof b, "%d %s %02d", d.d, MON[d.m], d.y % 100);
    return b;
}

// ============================================================================ the model
enum Sector { POLITICAL, MILITARY, SCITECH, SECURITY, N_SECTOR };
inline const char* SECTOR_LABEL[] = {"Political (Line PR)", "Military", "Science & Technology (Line X)", "Security services (Line KR)"};
inline const char* SECTOR_SHORT[] = {"Political", "Military", "Sci-tech", "Security"};

enum Stage { SPOTTED, DEVELOPING, AGENT, BROKEN, ARRESTED, TERMINATED, EXFILTRATED };
inline const char* STAGE_LABEL[] = {"Spotted", "Developing", "Agent", "Contact broken", "Arrested", "Terminated", "Exfiltrated"};

/** Is this person an officer of somebody else's intelligence or security service? */
enum Service { SVC_NONE, SVC_SECURITY, SVC_ADVERSARY, SVC_THIRD };
//             civilian   the local security service (the people who follow you)
//                                       an intelligence service of the main adversary or its close allies
//                                                      the service of some third country
inline const char* SERVICE_LABEL[] = {"", "local security service", "adversary's intelligence service", "third-country service"};

enum SiteType { ST_MEET, ST_DROP, ST_SIGNAL, ST_ROUTE, N_SITETYPE };
inline const char* SITETYPE_LABEL[] = {"Meeting place", "Hiding place (dead drop)", "Chalk-mark place (signal site)", "Tail-check walk (detection route)"};

inline const char* BLOCK_LABEL[] = {"Morning", "Afternoon", "Evening"};

/** Everything you can put in one block of the day planner. */
enum OType { O_COVER, O_OFFICE, O_REST, O_FUNCTION, O_CASE, O_SCOUT, O_SDR, O_MEET_OVERT, O_MEET_CLAN,
             O_LOAD_DROP, O_UNLOAD_DROP, O_READ_SIGNAL, O_PLACE_SIGNAL, O_LINE_N, O_CONTROL, N_OTYPE };
inline const char* OTYPE_LABEL[] = {
    "Diplomat's day job (cover duties)", "Write reports (paperwork)", "Rest", "Reception: meet new people", "Re-check a place (casing)",
    "Scout for a new place", "Check for a tail (SDR)", "Open lunch with a contact", "Secret meeting",
    "Fill a hiding place (load dead drop)", "Empty a hiding place (dead drop)", "Check a chalk mark (signal site)", "Leave a chalk mark (call-out signal)",
    "Line N: fill a hiding place for an illegal", "Control operation (marked card)"};

// Attribute indexes for a person. tru[] is reality, app[] is what they SHOW, est*[] is your file.
enum { A_ACCESS, A_MONEY, A_IDEO, A_EGO, A_VULN, A_NERVE, A_DISC, A_HONEST, A_INFL, N_ATTR };
inline const char* ATTR[] = {"Access", "Money motive", "Ideological sympathy", "Ego / resentment", "Vulnerability",
                             "Nerve", "Discretion", "Reliability", "Influence (press etc.)"};
inline const char* TEMPO[] = {"On ice (no collection)", "Low", "Normal", "High"};
inline const char* POLICY[] = {"Strict: abort on any doubt", "Normal: abort on confirmed surveillance", "Press on regardless"};
inline const char* TRAVEL[] = {"On foot and by public transport", "Embassy car (diplomatic plates)", "Taxi"};
inline const char* SKILL_LABEL[] = {"Security (his own tradecraft)", "Photography of documents", "Elicitation (drawing out colleagues)", "Talent-spotting", "Communications (drops, signals, radio)"};
inline const char* SKILL_SHORT[] = {"Security", "Photography", "Elicitation", "Talent-spotting", "Communications"};
inline const char* PITCH[] = {"Money", "Ideology", "Ego / recognition", "Coercion"};

// Material states - the supply chain from the agent's office to Moscow.
enum { R_AGENT, R_DROP, R_YOU, R_LAB, R_READY, R_POUCH, R_CENTRE, R_GRADED, R_LOST };
inline const char* RSTATE[] = {"Held by agent", "In dead drop", "With the case officer", "Rezidentura lab queue", "Developed: awaiting pouch",
                               "In diplomatic pouch", "At Centre: under evaluation", "Evaluated", "LOST"};

// Pending (delayed) event kinds.
enum { P_TRACE = 1, P_SANCTION, P_FUNDS, P_FILM, P_CAMERA, P_CONTAINER, P_GRADE, P_POUCH_ARRIVE, P_RETURN,
       P_RESUPPLY, P_KR, P_RADIO, P_PADS, P_SECRET, P_LINEN_PKG, P_EXFIL, P_BUG, P_FLAT, P_VERIFY, P_GAME, P_REFERRAL, P_KOMP, P_SKIM, P_WALKIN, P_PLAY, P_CONFID, P_LETTER, P_KOBA, P_ESCAPE, P_LOSTOFFER };
// Outgoing cable kinds (they queue for the cipher clerk).
enum { C_TRACE = 1, C_SANCTION, C_FUNDS, C_SUMMARY, C_KR, C_RADIO, C_EXFIL, C_FLAT, C_VERIFY, C_GAME, C_KOMP, C_PLAY, C_CONFID };

// Requirement kinds.
enum { RK_COLLECT, RK_ACTIVE, RK_LINEN };

// Officer roles and assignments.
enum { ROLE_REZIDENT, ROLE_KR, ROLE_TECH, ROLE_COLLEAGUE, ROLE_SUB };
enum { AS_SUPPORT, AS_SPOT, AS_HANDLE, AS_REST };
inline const char* ASSIGN_LABEL[] = {"Support you (countersurveillance on call)", "Spotting", "Handling / developing his cases", "Stood down"};

// Where the officer came from. Each starts the career with different strengths.
inline const char* BACKGROUND_LABEL[] = {"Political line", "Counter-intelligence", "Institute of Languages", "Well connected"};
inline const char* BACKGROUND_TEXT[] = {
    "Line PR (political intelligence), the Higher School and two years on the British desk at Centre. Well rounded, with no particular strength or weakness.",
    "Six years in the Second Chief Directorate, keeping foreigners in Moscow under observation. Strong at detecting surveillance; weaker at winning people's confidence.",
    "The Maurice Thorez Institute of Foreign Languages, then interpreting for official delegations. Excellent languages and a good judge of people; little experience of street work.",
    "Your father-in-law sits on a Central Committee commission. Centre receives your reports favourably and doors open for you; the operational work itself you will learn on the job."};
// The officer's own nature, chosen at the start of a career (version 28).
inline const char* NATURE_LABEL[] = {"Steady", "Cautious", "Sociable", "Ambitious", "Thrifty"};
inline const char* NATURE_TEXT[] = {
    "Even-tempered and dependable. No particular strength or weakness.",
    "Checks everything twice. Better at spotting surveillance, and the other side starts with less interest in you; your chief finds you slow.",
    "At ease at any reception. A better judge of people and convincing in your Embassy job; careless about the street.",
    "Wants to be noticed in Moscow. Centre thinks well of you from the start, and so does the other side: the watchers start with more interest in you, and you begin tired.",
    "Counts every kopeck. The station's funds go further (you start with half as much again); Centre's accountants like you, your agents less so."};
// How a Rezident runs his station. You learn which kind you have by working for him.
inline const char* TEMPER_LABEL[] = {"steady", "a careerist", "cautious", "an old hand", "a stickler"};
inline const char* TEMPER_TEXT[] = {
    "He judges by results over months, not weeks.",
    "He wants numbers for his own returns. Good months are praised loudly; bad ones are remembered.",
    "He fears a scandal more than a thin month. Attention from the watchers worries him more than a short return.",
    "He has seen everything twice. Neither praise nor blame moves him far, and he forgives late paperwork.",
    "Paperwork, cover duties and the rules. Late reports and a neglected cover cost twice as much with him."};
inline const char* RANK[] = {"Captain", "Major", "Lieutenant-Colonel", "Colonel", "Major-General"};
inline const char* RANK_ABBR[] = {"Capt.", "Maj.", "Lt-Col.", "Col.", "Maj-Gen."};

// Game phases.
enum { PH_PLAY, PH_INTERLUDE, PH_OVER };
// How a posting ended.
enum { END_TOUR, END_PNG, END_EXPELLED, END_RECALLED };

/** Somebody who walks the streets for the service: you, or one of the other officers. */
struct Actor {
    float tradecraft = 40, street = 8;
    float heat = 14, peakHeat = 14;         // HIDDEN - the adversary's interest in this officer
    bool covered[3] = {false, false, false}; // HIDDEN - today's surveillance, rolled at dawn
    int teamQ[3] = {50, 50, 50};             // HIDDEN - quality of the team on him
    template <class A> void io(A& a) { a & tradecraft & street & heat & peakHeat & covered & teamQ; }
};

/** A letter or written report from an agent, in his own words. (version 38) */
struct Letter {
    int day = 0;
    int tell = 0;                            // HIDDEN - what gives it away: 0 nothing, 1 too eager (run by them), 2 vague sources (invents), 3 fear, 4 a harmless oddity
    bool flagged = false;                    // you marked it for Centre's analysts
    std::string text;
    template <class A> void io(A& a) { a & day & tell & flagged & text; }
};

struct Person {
    int id = 0;
    std::string name, job, employer, codename;
    int age = 0;
    bool female = false;
    int sector = 0, district = 0, stage = SPOTTED;

    float tru[N_ATTR] = {};                  // HIDDEN - reality
    float app[N_ATTR] = {};                  // HIDDEN - what the person presents
    float estV[N_ATTR] = {};                 // your assessment
    float estC[N_ATTR] = {};                 // your confidence in it, 0-100
    float empSec = 0;                        // HIDDEN - how good the employer's security is
    float craft = 0;                         // agent's own tradecraft (you train this)
    float diligence = 0;                     // HIDDEN - how reliably they service drops / signals / radio
    bool dangle = false;                     // HIDDEN - controlled by the adversary from the start
    bool doubled = false;                    // HIDDEN - caught and turned
    bool fabricator = false;                 // HIDDEN - pads / invents material
    bool walkIn = false, orphan = false;
    int trapDay = -1;                        // HIDDEN - when the adversary intends to close the trap
    int exposeDay = -1;                      // HIDDEN - an inherited source whose name is in somebody else's files

    float rapport = 0, commitment = 0;       // HIDDEN exact values, shown as words
    float stress = 0;                        // HIDDEN, you read their mood at meetings
    float suspicion = 0;                     // HIDDEN - investigation progress at his office
    bool knownAdv = false;                   // HIDDEN - the adversary has noticed your contact with them

    // --- agent handling
    int tempo = 0, reqId = -1;
    bool camera = false, radio = false;
    int film = 0, frames = 0, pads = 0;
    float frameVal = 0;                      // HIDDEN running quality of the cassette in the camera
    std::vector<int> held;                   // finished roll ids still with the agent
    int salary = 0, owed = 0, paidTotal = 0, paid90 = 0;

    // --- communications plan
    int meetEvery = 0;
    std::vector<int> meetSites;
    int meetIdx = 0, nextMeet = -1, misses = 0;
    bool callout = false;
    int dropEvery = 0, dropSite = -1, signalSite = -1, nextDrop = -1;
    int fetchDay = -1;                       // when a handling officer means to empty the drop

    // --- bureaucracy
    int sanction = 0;                        // 0 none, 1 requested, 2 granted, 3 refused
    int traceState = 0;                      // 0 none, 1 requested, 2 answered
    bool traceBad = false;
    int firstDay = 0, lastContact = -1, meetings = 0, overtObserved = 0, lastPitchDay = -9999, lastAmDay = -9999;
    std::vector<std::string> warn;           // things they will tell you next meeting
    std::vector<std::string> file;           // the dossier log

    // --- who runs him, and who knows
    int handler = 0;                         // 0 = you, otherwise an officer id
    bool pitchAuth = false;                  // you have authorised the handling officer to make the approach
    bool recommended = false;                // the handling officer has already told you he thinks the man is ripe
    int instrTempo = -1, instrReq = -2;      // your standing instruction to the handling officer, passed on at his next meeting

    // --- an officer of a foreign service, and what he has told you about your own affairs
    int service = SVC_NONE;
    std::vector<int> told;                   // counter-intelligence items he has already given (so he does not repeat himself)
    int ciBy = -1, ciDay = -9999;            // on the person NAMED by a source: which source, and when
    // --- getting him out; a listening device in his office
    int exfil = 0;                           // 0 nothing, 1 asked of Centre, 2 travel documents are in your safe
    int bug = 0;                             // 0 none, 1 he has the device, 2 planted and live, 3 silent
    int bugDay = -1, bugUntil = -1, bugNext = -1;   // HIDDEN: when he plants it, when the battery dies, when the next tape is due
    // --- his skills, besides his own security (craft): you raise them by instruction at long meetings
    float skPhoto = 0, skElicit = 0, skSpot = 0, skComms = 0;
    int referrals = 0;                       // colleagues he has put your way
    // --- verification by Centre: 0 none, 1 asked, 2 control questions put to him, 3 done
    int verify = 0, verifyLeft = 0;
    int giftYear = -1;
    std::string worldKey;                    // a target the whole world's officers know of (version 19)
    std::string jointWith;                   // a colleague (another player) working this man with you (version 24)
    int jointId = 0;                       // the year whose birthday has been marked (or missed) - version 13
    std::string verifyResult;
    // --- his own life
    int sickUntil = -1;                      // off work, photographing nothing
    int postDay = -1, postGo = 0;            // a posting abroad: when he leaves; 1 = agreed that he goes
    bool postAsked = false;                  // you have been asked what to do about it
    std::string postCity;
    std::vector<int> witting;                // officer ids who know this person is ours
    // --- compromising material prepared against him: 0 none, 1 asked of Centre, 2 sanctioned (staged at the next long social meeting), 3 held, 4 failed
    int kompState = 0, kompKind = 0, kompDay = -9999;
    float komp = 0;                          // HIDDEN - how hard it really bites
    int shortPaid = 0;                       // HIDDEN from the books - what you kept back from his money
    // --- the trade (sim_trade.cpp)
    int fed = 0;                             // HIDDEN - deliveries made while under the adversary's control (the first are chicken feed)
    int play = 0, playMeets = 0;             // playback: 0 none, 1 proposed to Centre, 2 running, 3 ended
    int confid = 0, lastConfid = -9999;      // confidential contact: 0 no, 1 registration asked, 2 registered
    int escape = 0, escapeDay = -1;          // standing escape plan: 0 none, 2 rehearsed and standing, 3 he has signalled, 4 seen: the pick-up is on
    std::string note;                        // the player's own pencilled note on the file

    std::string label() const { return codename.empty() ? name : codename; }
    std::string full() const { return codename.empty() ? name : codename + " (" + name + ")"; }
    bool live() const { return stage == SPOTTED || stage == DEVELOPING || stage == AGENT; }

    // (version 36) his own story: what he wants, what he fears, and how far it has gone at this posting
    int want = -1, fear = -1, arcBeat = 0, arcNext = -1;
    std::vector<Letter> letters;             // what he has written to you, newest last (version 38)
    template <class A> void io(A& a) {
        a & id & name & job & employer & codename & age & female & sector & district & stage & tru & app & estV & estC
          & empSec & craft & diligence & dangle & doubled & fabricator & walkIn & orphan & trapDay & exposeDay
          & rapport & commitment & stress & suspicion & knownAdv & tempo & reqId & camera & radio & film & frames & pads
          & frameVal & held & salary & owed & paidTotal & paid90 & meetEvery & meetSites & meetIdx & nextMeet & misses
          & callout & dropEvery & dropSite & signalSite & nextDrop & fetchDay & sanction & traceState & traceBad
          & firstDay & lastContact & meetings & overtObserved & lastPitchDay & lastAmDay & warn & file
          & handler & pitchAuth & recommended & instrTempo & instrReq & witting
          & service & told & ciBy & ciDay & exfil & bug & bugDay & bugUntil & bugNext
          & sickUntil & postDay & postGo & postAsked & postCity & verify & verifyLeft & verifyResult
          & skPhoto & skElicit & skSpot & skComms & referrals;
        if (a.ver >= 9) a & kompState & kompKind & kompDay & komp & shortPaid;
        if (a.ver >= 10) a & fed & play & playMeets & confid & lastConfid & escape & escapeDay;
        if (a.ver >= 11) a & note;
        if (a.ver >= 13) a & giftYear;
        if (a.ver >= 19) a & worldKey;
        if (a.ver >= 24) a & jointWith & jointId;
        if (a.ver >= 36) a & want & fear & arcBeat & arcNext;
        if (a.ver >= 38) a & letters;
    }
};

struct Site {
    int id = 0;
    std::string name;
    int type = ST_MEET, district = 0;
    float cover = 50, sight = 50;            // HIDDEN - natural cover; how well you can see watchers there (for a route: its quality)
    float estCover = 50, estSight = 50;      // what your casing says
    int casing = 0;                          // 0-3
    float exposure = 0;                      // pattern built up by use; decays slowly
    int uses = 0, lastUsed = -1;
    bool burned = false;                     // HIDDEN - the adversary knows the site
    bool staked = false;                     // HIDDEN - they are physically waiting there
    int stakedDay = -1;
    bool retired = false;
    // dead drop contents
    std::vector<int> rolls;
    int cash = 0, film = 0;
    bool camera = false, container = false;
    int tempoNote = -1, reqNote = -2;
    int forAgent = -1, loadedDay = -1;
    // signal: HIDDEN truth 0 none, 1 "drop loaded", 2 DANGER, 3 your call-out
    int mark = 0, markSeen = -1, markSeenDay = -1;
    std::vector<int> witting;                // officer ids who know the site
    // a safe flat (a meeting site indoors, rented through a cut-out)
    bool flat = false;
    int rent = 0;
    float neighbours = 0;                    // HIDDEN - how much the neighbours and the concierge have noticed
    template <class A> void io(A& a) {
        a & id & name & type & district & cover & sight & estCover & estSight & casing & exposure & uses & lastUsed
          & burned & staked & stakedDay & retired & rolls & cash & film & camera & container & tempoNote & reqNote
          & forAgent & loadedDay & mark & markSeen & markSeenDay & witting & flat & rent & neighbours;
    }
};

struct Roll {
    int id = 0, agentId = 0, reqId = -1, frames = 0, state = 0, stateDay = 0, shotDay = 0, sector = 0;
    float value = 0;                         // HIDDEN until graded
    bool genuine = true;                     // HIDDEN
    bool oral = false, cabled = false;
    bool tech = false;                       // a tape from a listening device rather than film
    std::string grade;
    // your write-up for Centre (version 23): -1 = not written up (it goes in the pouch with the usual covering note)
    int wSrc = -1;                           // how the source is described: 0 codename only, 1 his access, 2 name and post
    int wRel = -1;                           // your rating of the source: 0 A reliable .. 4 E unreliable, 5 F cannot be judged
    int wCred = -1;                          // and of the information: 0 (1) confirmed .. 4 (5) improbable, 5 (6) cannot be judged
    int wLead = -1;                          // the line you lead with (a Sector)
    bool wFull = false;                      // a full report (true) or a short covering note
    std::string wComment;                    // Centre's comment on your assessment, once graded
    template <class A> void io(A& a) {
        a & id & agentId & reqId & frames & state & stateDay & shotDay & sector & value & genuine & oral & cabled & tech & grade;
        if (a.ver >= 23) a & wSrc & wRel & wCred & wLead & wFull & wComment;
    }
};

struct Order {
    bool set = false;                        // false = "follow routine"
    int type = O_COVER;
    int person = -1, site = -1, district = 0, sector = 0, siteType = ST_MEET;
    int policy = 1;                          // abort policy, see POLICY
    bool cs = false;                         // countersurveillance team requested for this act
    int route = -1;                          // prepared route to walk (SDR), -1 = improvise
    // meeting agenda
    bool longMeet = true, train = false, favour = false, collect = true;
    int pay = 0, film = 0, tempo = -1, reqId = -2, pitch = -1, pads = 0;
    bool camera = false, container = false;
    int am = -1;                             // active-measure requirement to place through this person
    bool brush = false;                      // a brush pass: seconds, packages only, no talk
    bool exfil = false;                      // hand over travel documents: he leaves tonight
    bool bug = false;                        // give him a listening device to plant in his office
    int travel = 0;                          // how you get there: see TRAVEL
    bool docs = false;                       // at a safe flat: he brings the documents themselves, and you photograph them
    int trainWhat = 0;                       // what the instruction is in: see SKILL_LABEL
    int docMode = 0;                         // documents at a safe flat: 0 every page, carefully; 1 the key pages; 2 notes by hand (version 25)
    bool present = false;                    // a present for his birthday (version 13)
    bool standing = false;                   // rehearse the escape plan and leave it standing (he stays in place)
    // communications plan changes (-1 / -2 = leave alone)
    int meetEvery = -1, dropEvery = -1, dropSite = -2, signalSite = -2;
    bool setMeetSites = false;
    std::vector<int> meetSites;
    bool appointment = false;                // generated from an agent's communications plan
    // special operations
    int officer = -1;                        // control operation: the one colleague who is told
    int lineN = -1;                          // Line N requirement being carried out
    template <class A> void io(A& a) {
        a & set & type & person & site & district & sector & siteType & policy & cs & route & longMeet & train & favour & collect
          & pay & film & tempo & reqId & pitch & pads & camera & container & am & meetEvery & dropEvery & dropSite & signalSite
          & setMeetSites & meetSites & appointment & officer & lineN & brush & exfil & bug & travel & docs & trainWhat;
        if (a.ver >= 10) a & standing;
        if (a.ver >= 13) a & present;
        if (a.ver >= 25) a & docMode;
    }
};
typedef std::array<Order, 3> DayPlan;

struct Requirement {
    int id = 0, issued = 0, due = -1, priority = 2, sector = 0, kind = RK_COLLECT, district = -1;
    std::string title, text;
    float need = 100, progress = 0;
    bool closed = false, failed = false;
    template <class A> void io(A& a) { a & id & issued & due & priority & sector & kind & district & title & text & need & progress & closed & failed; }
};

struct Cable {
    int day = 0;
    std::string from, subject, body;
    bool read = false;
    /** The everyday traffic - grades of material, stores issued, the car log - filed without being marked as new. */
    bool routine() const {
        return subject.rfind("Evaluation of material", 0) == 0 || subject == "Stores issued" || subject == "Station stores" || subject == "Vehicles in your log";
    }
    template <class A> void io(A& a) { a & day & from & subject & body & read; }
};

struct OutCable {
    int kind = 0, ref = 0, groups = 0, queued = 0, p1 = -1, p2 = -2, p3 = 0;
    std::string subject;
    template <class A> void io(A& a) { a & kind & ref & groups & queued & p1 & p2 & p3 & subject; }
};

struct Pending {
    int day = 0, kind = 0, ref = 0, amt = 0, p2 = -2, p3 = 0;
    template <class A> void io(A& a) { a & day & kind & ref & amt & p2 & p3; }
};

struct Ledger {
    int day = 0, amt = 0, bal = 0;
    std::string what;
    template <class A> void io(A& a) { a & day & amt & bal & what; }
};

/** One morning's figures, kept so that the desk can show what has moved and why (version 28). */
struct MorningFigures {
    int day = 0;
    int16_t centre = 0, rez = 0, cover = 0, fatigue = 0, kr = -1, agents = 0;
    int funds = 0, value = 0;
    template <class A> void io(A& a) { a & day & centre & rez & cover & fatigue & kr & agents & funds & value; }
};

struct SdrLog {
    int day = 0, block = 0, district = 0, signs = 0;   // signs: 0 nothing, 1 possible, 2 confirmed
    std::string act, route;
    bool abort = false;
    template <class A> void io(A& a) { a & day & block & district & signs & act & route & abort; }
};

struct Officer {
    int id = 0, role = ROLE_COLLEAGUE, rank = 0;
    std::string name;
    Actor a;
    float nose = 40, diligence = 70;         // assessment of people; reliability
    bool mole = false;                       // HIDDEN - works for the adversary
    int moleDay = -1;                        // HIDDEN - from which day
    int defectDay = -1;                      // HIDDEN - the day he goes over
    bool cautious = false;                   // HIDDEN - a mole who knows he has been looked at
    bool gone = false;
    int temper = 0;                          // a Rezident's way of running his station (TEMPER_LABEL)
    int assign = AS_SUPPORT, sector = 0, policy = 1;
    int lastAct = -99;
    int waryUntil = -1;
    float friendship = 0;                    // how close a friend of yours he is (version 20)
    int lastDrinks = -99;                      // he saw surveillance, or Line KR named him: lying low until then (version 14)
    std::vector<std::string> file;
    std::string title() const { return std::string(RANK_ABBR[rank]) + " " + name; }
    template <class A> void io(A& ar) { ar & id & role & rank & name & a & nose & diligence & mole & moleDay & defectDay & cautious & gone & assign & sector & policy & lastAct & file; if (ar.ver >= 12) ar & temper; if (ar.ver >= 14) ar & waryUntil; if (ar.ver >= 20) ar & friendship & lastDrinks; }
};

struct Decision {
    int id = 0, kind = 0, ref = 0, day = 0;
    std::string title, text;
    std::vector<std::string> opts;
    std::vector<std::string> whys;           // (version 35) beside each choice: what it costs, what it buys, and why
    template <class A> void io(A& a) { a & id & kind & ref & day & title & text & opts; if (a.ver >= 35) a & whys; }
};
enum { DK_APPROACH = 1, DK_RYAN, DK_ORPHANS, DK_POSTED, DK_GAME, DK_GAME_OFFER, DK_EVENT, DK_PLAN, DK_LEAVE, DK_WIFE, DK_WALKIN, DK_SUMMONS, DK_STREET,
       DK_OP_OFFER, DK_OP_NAME, DK_SCENE, DK_PLAYER_PITCH, DK_WEST, DK_ESCAPE, DK_CONFRONT, DK_CENTRE, DK_FAMILY, DK_RIVAL, DK_AMBITION, DK_AGENTASK,
       DK_BETRAYED, DK_LINEN, DK_INTERRO, DK_COUP, DK_MOLE, DK_GATE, DK_AGFAM, DK_ALUMNUS,
       DK_HONEY, DK_HEALTH, DK_DEFECT, DK_WIFEFRIEND, DK_INTERNAL, DK_FIRSTCASE, DK_TAIL, DK_OPPO, DK_ARC,
       DK_BRUSH, DK_ENCOUNTER, DK_SCENE2, DK_RECEPTION, DK_DROP, DK_VET, DK_WALK, DK_LOSS };
enum { FEAT_ADS = 1, FEAT_DESK = 2, FEAT_WIFE = 4, FEAT_HONEY = 8 };

/** An operation: a piece of work with a name, a goal, a deadline, stages you can see, and a reckoning at the end (sim_ops.cpp). */
enum { OP_RECRUIT = 1, OP_LEAK, OP_RESCUE, OP_FLASH, OP_CRASH, OP_DOUBLE };
enum { OPS_OFFERED, OPS_ACTIVE, OPS_WON, OPS_LOST, OPS_DECLINED };
struct Operation {
    int id = 0, kind = 0, ref = -1, ref2 = -1, state = OPS_OFFERED, start = 0, due = 0, ended = -1, stage = 0;
    std::string name, title, brief, stakes;
    template <class A> void io(A& a) { a & id & kind & ref & ref2 & state & start & due & ended & stage & name & title & brief & stakes; }
};
inline const char* KOMP_LABEL[] = {"Money against signed receipts", "An arranged acquaintance, photographed", "Photographs of him taking an envelope from you"};
inline const char* PLAN_LABEL[] = {"modest", "firm", "ambitious"};
inline const char* ASSET_LABEL[] = {"A Zhiguli, through the cheque shop", "A cooperative flat in Moscow", "A dacha outside Moscow"};
inline const int ASSET_COST[] = {260, 600, 1100};
// the weather of the day
enum { WX_CLEAR, WX_CLOUD, WX_RAIN, WX_FOG, WX_SNOW };
inline const char* WX_LABEL[] = {"clear", "overcast", "rain", "fog", "snow"};

struct CsDay {
    int state = 0;                           // 1 requested, 2 approved, 3 refused
    int o1 = -1, o2 = -1;                    // the two officers detailed
    template <class A> void io(A& a) { a & state & o1 & o2; }
};

/** One of the cars the watchers use. HIDDEN: you only ever see what you wrote down. */
struct Car {
    std::string make, colour, plate;
    template <class A> void io(A& a) { a & make & colour & plate; }
};
/** An entry in your own log of the vehicles you believe the watchers use. */
struct Watcher {
    int id = 0;
    std::string make, colour, plate;
    int firstDay = 0, lastDay = 0, seen = 0;
    std::vector<int> districts;
    int kr = 0;                              // Line KR's word on it: 0 none, 1 theirs, 2 innocent, 3 no longer in use
    bool struck = false;                     // you have struck it off
    int pool = -1;                           // HIDDEN - which of their cars it is (-1: an innocent car)
    template <class A> void io(A& a) { a & id & make & colour & plate & firstDay & lastDay & seen & districts & kr & struck & pool; }
};
/** The month's returns, kept for the whole career. */
struct MonthRec {
    int day = 0, theatre = 0, spotted = 0, meetings = 0, aborts = 0, rolls = 0, agents = 0, funds = 0;
    float value = 0, rez = 0, centre = 0, kr = -1;     // kr: Line KR's estimate (as told), -1 none that month
    template <class A> void io(A& a) { a & day & theatre & spotted & meetings & aborts & rolls & agents & funds & value & rez & centre & kr; }
};

/** The record of one finished posting, for the Career screen and the final reckoning. */
struct PostRec {
    int theatre = 0, startDay = 0, endDay = 0, how = END_TOUR, rankAtEnd = 0, cause = 0;   // cause of a PNG: 1 provocation, 2 turned agent, 3 watched
    int spotted = 0, recruited = 0, agentsAtEnd = 0, arrested = 0, rolls = 0, reqDone = 0, aborts = 0, exfil = 0;
    float value = 0, score = 0;
    std::string verdict, award;
    std::vector<std::string> agents;         // one line per agent, with the truth about each
    template <class A> void io(A& a) { a & theatre & startDay & endDay & how & rankAtEnd & cause & exfil & spotted & recruited & agentsAtEnd & arrested & rolls & reqDone & aborts & value & score & verdict & award & agents; }
};

/** A child of the officer's (version 26). */
/** An agent you left behind at the end of a posting: he goes on living, and may come back into your life (version 30). */
struct Alumnus {
    std::string name, codename, job, city;
    int theatre = 0, left = 0;               // where, and the day you left him
    int fate = 0, fateDay = -1;              // 0 quiet, 1 arrested, 2 went over to the other side, 3 asked for you, 4 retired in peace
    bool plant = false;                      // HIDDEN - he was the adversary's all along
    bool female = false;
    template <class A> void io(A& a) { a & name & codename & job & city & theatre & left & fate & fateDay & plant & female; }
};
/** A line on the timeline of a career (version 30). */
struct Moment {
    int day = 0, kind = 0;                   // MO_*
    std::string text;
    template <class A> void io(A& a) { a & day & kind & text; }
};
enum { MO_POSTING, MO_DECORATION, MO_RECRUIT, MO_ARREST, MO_EXPULSION, MO_HISTORY, MO_PROMOTION, MO_OTHER };

struct Kid {
    std::string name;
    int born = 0, school = 0;                // school: 0 here with you, 1 at boarding school at home
    bool girl = false;
    template <class A> void io(A& a) { a & name & born & school & girl; }
};

// --- the station's development (version 33): the grant Centre makes beyond the operational advance, how you split it,
// the technical projects it pays for, what your deputy decides for you, and the rules of a sandbox career
enum Alloc { AL_TECH, AL_REP, AL_CS, AL_TRAIN, AL_RESERVE, AL_N };
inline const char* const ALLOC_LABEL[] = {"Technical projects", "Representation", "Counter-surveillance", "Training", "Operational reserve"};
inline const char* const ALLOC_HINT[] = {
    "Pays for the technical projects: workshops, listening posts, new equipment. Nothing comes of it until a project is finished.",
    "Receptions, lunches, theatre tickets, a good table at the right restaurant: more people of interest met at functions, and a cover that wears more slowly.",
    "A rota of officers who watch the watchers, the station's own radio monitoring, cars changed more often: you see more of the teams, and more often lose them.",
    "Courses, exercises in the city, a language teacher: your own tradecraft and your officers' improve month by month.",
    "Kept as money in the safe: added to the station's operational funds for agents' pay and expenses."};
enum Delegate { DL_ROUTINE = 1, DL_STORES = 2, DL_AGENDA = 4, DL_ROUTES = 8, DL_BUDGET = 16, DL_PROJECTS = 32, DL_SITES = 64, DL_ALL = 127 };
inline const char* const DELEGATE_LABEL[] = {"Routine: reports, rest, signal sites", "Stores: film, cameras, containers, funds", "Meeting agendas: pay, film, training",
                                            "Detection routes before every act", "The station's budget", "Technical projects", "Worn detection routes retired"};
inline const char* const DELEGATE_HINT[] = {
    "Paperwork before it falls into arrears, an afternoon off when you are tired, each agent's signal site read on time.",
    "Film, cameras and containers requisitioned before they run out; supplementary funds asked of Centre when the safe is low.",
    "An agreed meeting nobody has looked at gets the usual agenda: what he is owed, film for his camera, training in his weakest skill.",
    "A detection route booked in the block before every meeting, drop and Line N task of the coming week, on the least-worn prepared route.",
    "Each month's development grant split across the lines by your deputy, by what the station needs now (more on counter-surveillance when the heat is up).",
    "The next technical project chosen for you when one is finished: the most useful one the money and the year allow.",
    "A prepared route that is burned, or that the watchers know too well, taken out of use (one is always kept)."};
enum Bonus { BN_SIGHT, BN_SHAKE, BN_SPOT, BN_VALUE, BN_PAPER, BN_COVER, BN_CIPHER, BN_LAB, BN_N };
inline const char* const BONUS_LABEL[] = {"seeing watchers", "losing a team on a job", "contacts met at functions", "value of material", "paperwork written per block",
                                          "cover worn more slowly", "cipher groups a day", "items through the lab a day"};
inline const char* const BONUS_UNIT[] = {" points", "%", " points", "%", "%", "%", "%", ""};

// --- the internal career (version 34): the Second Chief Directorate in Moscow, hunting the Western services' agents
// among Soviet citizens. The foreigners are watched; the traitors are HIDDEN until a case is made against one of them.
enum { QA_AGE, QA_SECTOR, QA_DISTRICT, QA_CAR, QA_ABROAD, QA_N };
inline const char* const QA_LABEL[QA_N] = {"Age", "Works in", "Lives in", "Car", "Abroad"};
inline const int QA_COUNT[QA_N] = {4, 5, 8, 2, 2};
inline const char* const QA_VALUE[QA_N][8] = {
    {"in his thirties", "in his forties", "in his fifties", "over sixty"},
    {"the defence industry", "the Foreign Ministry", "the armed forces", "the Academy of Sciences", "the Committee itself"},
    {"Arbat", "Zamoskvorechye", "Krasnaya Presnya", "Sokolniki", "Lenin Hills", "Izmailovo", "Fili", "Cheryomushki"},
    {"no car", "drives his own car"},
    {"never been abroad", "has travelled abroad"}};
inline const char* const QA_SHORT[QA_N][8] = {
    {"30s", "40s", "50s", "60+"},
    {"Defence", "Foreign Min.", "Army", "Academy", "KGB"},
    {"Arbat", "Zamoskv.", "Presnya", "Sokolniki", "Lenin Hills", "Izmailovo", "Fili", "Cheryom."},
    {"no", "yes"},
    {"no", "yes"}};
enum { QM_DROP, QM_BRUSH, QM_POST, QM_RADIO, QM_N };
inline const char* const QM_LABEL[QM_N] = {"dead drops", "brush passes in the street", "letters in secret writing", "a short-range radio set"};
enum { QK_MAIL, QK_PHONE, QK_WATCH, QK_SEARCH, QK_WORK, QK_N };
inline const char* const QK_LABEL[QK_N] = {"Open his post", "Tap his telephone", "Put a team on him", "Search his flat", "An informer at his work"};
inline const int QK_DAYS[QK_N] = {10, 14, 14, 1, 21};
inline const char* const QK_HINT[QK_N] = {
    "Department PK opens his letters for ten days. Finds secret writing if that is how he reports.",
    "Fourteen days on his telephone. Needs the leadership's sanction. Careful men say little on the telephone; innocent men say a great deal that sounds bad.",
    "One of your watch teams follows him for fourteen days. If he goes to a drop or meets his handler in that time, you will see it. If he is careful, he may see you.",
    "A secret search of his flat while he is at work. Needs the leadership's sanction. Finds a traitor's equipment if it is there; a careful man may notice the search.",
    "A colleague of his reports on him for three weeks. Costs 30 roubles. Offices are full of gossip."};
inline const char* const QSTATE_LABEL[] = {"open", "cleared", "arrested", "released"};

struct IForeigner {
    int id = 0, nation = 0;                   // 0 American, 1 British, 2 West German
    std::string name, post;
    int service = 0;                          // HIDDEN: 1 an intelligence officer under diplomatic cover
    float skill = 50, wary = 0;               // HIDDEN: how good at losing a team, and how alert he is now
    float susp = 10;                          // the department's estimate of him, 0-100
    int arrived = 0, leaves = 0, gone = 0;    // gone: 0 here, 1 his tour ended, 2 expelled
    int quietUntil = 0;                       // HIDDEN: he has stood down after seeing your teams
    int pattern = 0;                          // the rhythm of his evenings out, in days, once an informer has noticed it
    int lastOut = -1;                         // the last evening out your people saw (with the rhythm, it dates the next)
    std::vector<std::string> log;
    template <class A> void io(A& a) { a & id & nation & name & post & service & skill & wary & susp & arrived & leaves & gone & quietUntil & pattern & lastOut & log; }
};
struct ITraitor {                             // HIDDEN: a Soviet citizen working for a Western service
    int id = 0;
    std::string name, job;
    std::array<int, QA_N> attr{};
    int method = 0, handler = -1, every = 30, next = 0, since = 0;
    float damage = 0, care = 50;              // what he has given away; how careful he is
    int state = 0;                            // 0 working, 1 no handler, 2 arrested, 3 fled to the West, 4 dead, 5 played back
    int alarmed = 0, caseId = -1, quietUntil = 0, drop = 0;
    template <class A> void io(A& a) { a & id & name & job & attr & method & handler & every & next & since & damage & care & state & alarmed & caseId & quietUntil & drop; }
};
struct IClue {
    int attr = 0, val = 0, day = 0, grade = 0;   // grade: 0 reliable, 1 probably right, 2 doubtful
    bool wrong = false;                       // HIDDEN
    bool ignored = false;                     // you have chosen to disregard it
    std::string source;
    template <class A> void io(A& a) { a & attr & val & day & grade & wrong & ignored & source; }
};
struct ICase {
    int id = 0, traitor = -1;                 // traitor HIDDEN: -1 when there is nothing behind the case
    std::string code;
    std::vector<IClue> clues;
    int opened = 0, state = 0;                // 0 open, 1 solved, 2 shelved
    int handler = -1, drop = -1;              // the foreigner seen servicing it, the district of a drop found
    int fits = -1;                            // how many people the records found to fit, at the last count
    std::vector<std::string> notes;
    template <class A> void io(A& a) { a & id & traitor & code & clues & opened & state & handler & drop & fits & notes; }
};
struct ISuspect {
    int id = 0, caseId = -1, traitor = -1;    // traitor HIDDEN
    std::string name, job;
    std::array<int, QA_N> attr{};
    float evid = 0;
    int checks = 0, busy = -1, busyUntil = 0, state = 0;
    std::vector<std::string> file;
    template <class A> void io(A& a) { a & id & caseId & traitor & name & job & attr & evid & checks & busy & busyUntil & state & file; }
};
struct IInformer {
    int id = 0, target = -1, pay = 0, next = 0, gone = 0;
    std::string name, cover;
    float rel = 50;                           // HIDDEN: how much of what he says is true
    template <class A> void io(A& a) { a & id & target & pay & next & gone & name & cover & rel; }
};
struct ITeam {
    int kind = 0, target = -1, until = 0;     // kind: 0 idle, 1 a foreigner, 2 a suspect (until a day), 3 a case's drop site, 4 lent out (until a day)
    bool close = false;
    template <class A> void io(A& a) { a & kind & target & until & close; }
};
struct IState {
    std::vector<IForeigner> fx;
    std::vector<ITraitor> tr;
    std::vector<ICase> cases;
    std::vector<ISuspect> sus;
    std::vector<IInformer> inf;
    std::vector<ITeam> teams;
    int nextId = 1, nextTraitor = 0, nextLead = 0, nextOffer = 0, nextDirective = 0, nextLetter = 0, codeN = 0;
    int caught = 0, handlers = 0, expelled = 0, innocents = 0, played = 0, fled = 0, political = 0, refused = 0, letters = 0;
    int yearCaught = 0, yearHandlers = 0, yearInnocents = 0, yearLeaks = 0, rankSince = 0, lowMonths = 0;
    float yearScore = 0;
    std::vector<int> histDone;
    std::vector<std::string> years;           // a line for each year's attestation
    template <class A> void io(A& a) {
        a & fx & tr & cases & sus & inf & teams & nextId & nextTraitor & nextLead & nextOffer & nextDirective & nextLetter & codeN
          & caught & handlers & expelled & innocents & played & fled & political & refused & letters
          & yearCaught & yearHandlers & yearInnocents & yearLeaks & rankSince & lowMonths & yearScore & histDone & years;
    }
};

struct GameState {
    uint32_t version = 39;
    std::string notes;                       // the player's notebook
    int background = 0;                      // where the officer came from (BACKGROUND_LABEL)
    int startTheatre = 0;                    // where the career was begun
    bool ironman = false;                    // one career, one file: no saving copies, no going back
    bool archived = false;                   // the career's end has been entered in the service records
    int lastPad = -9999;                     // the last time the newspapers were written up as a source
    float padded = 0;                        // how much of that there has been lately
    bool padCaught = false;                  // Centre has noticed, this year
    // --- the year's work plan, and the attestation each December
    int planYear = 0, planLevel = -1, planStart = 0, planEnd = 0;   // planLevel: -1 no plan in force, else see PLAN_LABEL
    int planRec = 0, planSpot = 0;           // what you undertook: recruitments, new contacts ...
    float planVal = 0;                       // ... and evaluation points of material
    int baseRec = 0, baseSpot = 0;           // where the counters stood when the plan began
    float baseVal = 0;
    std::vector<std::string> attest;         // the attestations, kept for the Career screen
    // --- private life
    float home = 65;                         // HIDDEN - how things are at home (shown as words)
    bool wifeHere = true;
    int wifeSignal = -1;                     // the signal site your wife passes on her shopping
    int leaveYear = 0, leaveFrom = -1, leaveTo = -1;
    int lastHomeGift = -9999, lastChiefGift = -9999;
    // --- the private purse (kept in London-1968 pounds; shown in local money)
    int purse = 30;
    // --- a rival at the station, and Centre's inspections (version 27)
    std::vector<MorningFigures> stats;              // one per morning, for the trend marks and the chart (version 28)
    int ambition = -1, ambState = 0, ambDay = -1;  // the posting's ambition: which, 0 running / 1 achieved / 2 missed, when chosen
    int ambBase = 0;                         // the counter it is measured against, as it stood when chosen
    int nature = 0;                          // the officer's own nature (NATURE_LABEL)
    int askNext = -1;                        // when one of your agents next comes to you with a request
    // --- version 29: decorations for deeds, a defector's list, the illegal you support (Line N), and the interrogation
    int deeds = 0;                           // the deeds already decorated (a bit each: sim_service.cpp)
    std::vector<int> betrayed, betrayedDay;  // agents a defector knew of, and the day each is to be arrested if nothing is done
    int lnState = 0;                         // the illegal in your city: 0 none, 1 in your care, 2 brought home, 3 arrested, 4 handed over
    std::string lnName, lnCover;             // his work name and his cover
    int lnTrust = 60, lnExposure = 0, lnNext = -1, lnDone = 0, lnMissed = 0;
    int irKind = 0, irRound = 0, irScore = 0, irGave = 0, irLied = 0;   // the interrogation: 1 by the adversary, 2 by Directorate K at home
    bool irDone = false;                     // the posting may now end as it was going to
    std::string irTitle, irText;             // how it was going to end
    // --- version 30: the end of the story, people from your past, and what the newspapers make of it
    std::vector<Alumnus> alumni;             // agents left behind, across the whole career
    int alNext = -1;                         // when one of them next comes back into your life
    std::vector<Moment> moments;             // the career's timeline
    int momCable = 0;                        // cables already read for the timeline
    int coupChoice = -1;                     // August 1991: 0 waited, 1 the Committee, 2 the White House, 3 burned the files
    std::string coupText;                    // the evaluation the ending will follow
    // the station's development (version 33)
    std::array<int, AL_N> alloc{{30, 20, 20, 10, 20}};        // per cent of each month's grant
    std::array<float, AL_N> stock{};                          // what each line has had lately (decays month by month)
    int devGrant = 0, devDay = -1;                            // the last grant and when
    float projBank = 0;                                       // money for technical projects not yet spent
    int projNow = -1;                                         // the project in hand
    std::vector<int> projDone, projQueue;
    int delegate = DL_ALL;                                    // what the deputy decides for you
    int sbWatch = 100, sbBudget = 100, sbEvents = 100;        // sandbox rules, per cent of the usual
    std::string devLog;
    int moleNext = -1, moleSuspect = -1, moleTipSite = -1, moleTipDay = -1;   // signs of a traitor at the station, and the test you set him
    int gateNext = -1;                       // a stranger at the Embassy gate
    int famNext = -1;                        // trouble in an agent's family
    int extraDay = -1;                       // a special edition of the newspaper
    std::string extraHead, extraBody;
    int shockSector = -1, shockUntil = -1;   // a crisis that sets Centre's first priority for a while
    int shocksDone = 0;                      // bits: which crises have been announced this career
    std::vector<std::string> wire;           // arrests in other capitals, from the wire services (online): "city\nstory"
    std::vector<int> wireDay;
    int rtPace = 0;                          // real time: 0 several times a day, 1 once a day (the deputy minds the routine while you are away), 2 unhurried
    // --- version 31: a trap baited for you, your health, a Western officer who comes over, the radio post, the darkroom and the pads
    int honeyStage = 0, honeyNext = -1, honeyDay = -1;   // 0 nothing, 1 met, 2 seeing her, 3 the photographs are coming, 9 over for this posting
    std::string honeyName;
    float health = 85, drink = 15;           // HIDDEN - shown as words on Private life
    int ailments = 0, healthNext = -1;       // bit 0 an ulcer, bit 1 the heart
    int dfStage = 0, dfNext = -1, dfDay = -1, dfHide = 0, dfVerdict = -1, dfDone = 0;   // 1 letter, 2 Centre checking, 3 hidden, 4 in Moscow (false)
    bool dfGenuine = false;
    std::string dfName, dfService;
    int radioMode = 0, radioOff = -1;        // what the post on the roof listens to (RADIO_MODE_LABEL); stood down until
    std::vector<std::string> radioLog;
    int darkroomBest = 0, padsDone = 0, padDay = -1;   // the officer's own hand at the enlarger and at the cipher pad
    // --- version 32: small advertisements, the numbers station, the desk at Centre, your wife's friend, deeds for the records
    std::vector<int> adPerson, adDay;        // advertisements in the personal column: for whom, and the day it appears
    std::vector<std::string> adText;
    int adsPlaced = 0;                       // this posting: the more you use the column, the more somebody else reads it
    int numNext = -1, numCode = -1, numDay = -1, numDone = 0, numMissed = 0;   // the broadcast for an illegal: when, which instruction, by when
    std::string numGroups, numKey;           // what was heard, and the sheet of the pad that unlocks it
    std::vector<int> deskTruth, deskRate;    // the desk at Centre between postings: three cases, and your verdict on each
    std::vector<std::string> deskText;       // "codename|city|evidence"
    int deskSide = -1;                       // the memorandum: 0 your patron's line, 1 the other camp's, 2 signed nothing
    int wsStage = 0, wsNext = -1, wsDay = -1, wsScore = 0;   // the friend your wife has made: 0 none, 1 met, 2 Line KR's game, 3 your own game, 9 over
    std::string wsName;
    int feats = 0;                           // deeds for the service records (FEAT_*)
    int streetReal = -1;                     // the street decision now open: 1 the watchers are really there, 0 nerves
    std::string dfHelper;                    // online: a colleague in another city who will receive the defector you are bringing out
    int rivalId = -1;                        // the officer who wants your place; -2 when the rivalry is over
    int rivalNext = -1;                      // the day of his next move
    float rivalPull = 0;                     // his influence with the chief, 0 to 100: at 100 he is put over you, at 0 he is gone
    int rivalWins = 0;                       // his moves you have turned against him
    int inspectNext = -1, inspectDay = -1;   // when the next inspection is announced; the day the inspector comes
    int inspections = 0;
    int skim = 0;                            // tenths of every agent's payment that you keep back
    int skimmed = 0;                         // what you have kept back at this station (local money)
    int goods = 0;                           // Western goods put by for taking home
    float patron = 20;                       // HIDDEN - how well your protector at Centre thinks of you
    std::string patronName;
    bool patronSaved = false;                // he has already spoken for you once at this station
    float dirt = 0;                          // HIDDEN - what the other side holds against you personally
    float gru = 50;                          // relations with the neighbours (the military intelligence rezidentura)
    int assets = 0;                          // what your savings have bought at home: bit 0 a car, 1 a cooperative flat, 2 a dacha
    int difficulty = 1;                      // 0 forgiving, 1 standard, 2 unforgiving
    int nextTheatre = -1;                    // where Centre is sending you next (decided when a posting ends)
    bool wallDown = false;                   // Berlin: after unification the East is no longer safe ground
    int bugs = 0;                            // listening devices in your safe
    int totExfil = 0;
    // --- the training course
    int tut = 0;                             // lesson number; 0 = not on the course
    int tutTries = 0, tutMarks = 0, tutMax = 0;
    int tutA = -1, tutB = -1;                // the two role-players
    int tutMeet = -1, tutDrop = -1, tutSignal = -1, tutRoll = -1;
    std::string tutText;                     // the instructor's current task
    std::vector<std::string> tutLog;         // his remarks so far
    std::string courseReport;                // kept for the Career screen
    // --- the watchers' cars, and the monthly returns
    std::vector<Car> pool;                   // HIDDEN
    std::vector<Watcher> watchers;
    int replateDay = -1;                     // HIDDEN - when they next change plates
    std::vector<MonthRec> months;
    float krEst = -1;                        // Line KR's last estimate of the interest in you (as told)
    // --- the weather and the light
    int wx = WX_CLOUD, wxNext = WX_CLOUD, temp = 10, tempNext = 10, sunset = 18 * 60, sunrise = 6 * 60;
    std::string forecast;
    // --- the other side's approach to you, played back under Line KR's control (an "operational game")
    int game = 0;                            // 0 none, 1 asked Centre, 2 running, 3 over
    int gameNext = -1, gameRounds = 0, gameFound = 0;
    float gameDoubt = 0, gameSuspect = 0;    // HIDDEN - Centre's doubt about you; the other side's doubt about the game
    std::string gameName, gameLog;
    // --- events of the day and the changing city
    int busyUntil = -1;                      // until this day your days belong to somebody else (a delegation, the doctor ...)
    int standDownUntil = -1;                 // Line KR has stood the station down: no operational acts
    std::string busyWhy;
    std::map<int, int> evLast;               // event -> the day it last happened
    // HIDDEN - what the adversary's analysts have learned of your habits from what their teams saw (version 14):
    // weight of your operational acts by weekday and block, and by district; and how hard they are pushing back
    float habit[7][3] = {}, habitD[8] = {}, advAlert = 0;
    int streetForce[3] = {-1, -1, -1};
    int streetMoves[3] = {0, 0, 0};          // (version 35) what you did in the street before deciding: moves in base 4, first move lowest
    bool deputy = false;                     // your deputy runs the routine (version 15)
    std::vector<Operation> ops;              // operations offered, running and finished this posting (version 16)
    int lastOpDay = -9999, opsWon = 0, opsLost = 0;
    int sceneForce[3] = {-1, -1, -1};
    // ---- (version 37) moments played by hand, and what you have learned to do
    int brushForce[3] = {-1, -1, -1};        // how the brush pass went, played by hand (0 walked past, 1 clean, 2 fumbled)
    int encForce[3] = {-1, -1, -1};          // your answer to a chance encounter in the street
    int scene2Force[3] = {-1, -1, -1};       // the second exchange of a recruitment approach (0 press, 1 soften, 2 withdraw)
    int perkPts = 0, perkEarned = 0, perks = 0;   // tradecraft: points to spend, points ever earned, what you have learned (bits of PERK_*)
    int challenge = 0;                       // a daily challenge: the calendar day (days since 1970) whose case this is; 0 for none
    // ---- (version 38) more moments played by hand; your own cases
    int recForce[3] = {-1, -1, -1};          // a reception worked by hand: 100 + the guests you talked to (bits)
    int dropForce[3] = {-1, -1, -1};         // a dead drop serviced by hand (0 walked on, 1 clean, 2 hurried)
    int walkForce[3] = {-1, -1, -1};         // (39) the walk to an act, played by hand: 0 turned back, 1 clean, 2 followed, 3 late; +4 shook them in the metro; 8 left to chance
    int scenTheatre = -1, scenOp = 0;        // a case of your own making (the scenario editor): the city and the operation
    int week = 0;                            // the weekly challenge: the week number (weeks since 1970); 0 for none
    int scenario = 0, scenarioEnd = -1;      // a short scenario instead of a career (version 17)
    // ---- real time (version 18): one real day is one game week, and the world runs while you are away
    bool realtime = false, wantRealtime = false;    // wantRealtime: chosen at the start, begins with the first real posting
    int64_t rtStart = 0;                     // a real moment (seconds since 1970)...
    int64_t rtMin0 = 0;                      // ...and the game minute (from day 0, 00:00) it corresponds to
    // where you are on the city grid, where you are going, and what you are doing there
    int posX = -1, posY = -1, goX = -1, goY = -1, goMode = 0;
    int64_t goStart = 0, goEnd = 0;          // game minutes
    int64_t busyUntilMin = 0;
    std::string busyWhat;
    // ---- the shared world (version 19): what other players did to you, and what their teams saw of you
    std::map<int, std::string> extCover;     // game day -> "mask|quality|owner": a player's surveillance team on you
    int64_t extSeq = 0;                      // the last event from the server applied to this career
    std::vector<std::string> ciSeen;         // what a team saw, for the server to pass on
    int ciSeq = 0;
    std::vector<std::string> extAnswers;     // your answers to other players, for the server: "id<US>answer"
    bool turned = false;                     // you work for the other side as well
    std::string turnedBy;
    // ---- a double life (version 20): working for the West from inside the service
    int west = 0;                            // 0 no, 1 being courted at lunches, 2 working for them, 3 finished, 4 you offered yourself and wait
    std::string westCode, westMan;           // the name they gave you; the man who runs you
    float westValue = 0;                     // what you have given them, as they value it
    float molehunt = 0;                      // HIDDEN - how close Directorate K is to the leak
    int westNext = -1, westMeets = 0, westMoney = 0, westLunch = 0, westMotive = 0;
    bool westSit = false, escapeReady = false;
    int escapeStage = 0, escapeTries = 0, escapeMod = 0, mhHint = 0;
    std::map<int, std::string> extHelp;     // game day -> "mask|helper": a colleague (another player) covering your back (version 21)
    // version 22: the shared world of a server, 1955-1991 - postings begin on the world's date, in any city
    bool world = false;
    int worldStartDay = 0, worldEnd = 0, worldTours = 0;
    int extPriority = -1, extPriorityUntil = -1;      // the line the head of your side has made this month's priority (version 24)
    int lastCentreVisit = -1, gloss = 0;              // the last summons to Moscow; rosy accounts given there (version 25)
    // version 26: the family, the illegal, the friends
    std::vector<Kid> kids;
    int familyNext = -1, parentsHealth = 0, famFlags = 0, famKid = -1, wifeBack = -1;
    bool wifeWorks = false;
    bool illegal = false;                             // under a false identity, with no diplomatic passport
    // ---- (version 35) the first case of a career, the watcher with a name, Centre's goal for the month and its report card
    int fcStage = 0, fcId = -1, fcDay = -1;           // 0 not yet, 1 due, 2 asked to meet, 3 met, 4 walked home, 5 trace back, 6 over
    bool fcDangle = false, fcFollowed = false;
    std::string tailName;                             // the face on the teams that you have come to know
    int tailStage = 0, tailSeen = 0, tailNext = -1, tailDay = -1;   // stage: 0 nobody yet, 1 named, 2 met him face to face
    int goalKind = -1, goalN = 0, goalBase = 0;
    std::vector<int> grades;                          // the month's grade, 0 (A) to 4 (E), one per month of the career
    std::string cardText;                             // the latest report card
    bool cardNew = false;
    // ---- (version 36) the opposite number who follows your career; what your material changed in the world
    std::string oppName, oppLook;
    int oppStage = 0, oppNext = -1, oppPost = 0, oppScore = 0;   // stage 0 unknown .. 5 the showdown done
    std::vector<std::string> oppFile;
    std::vector<std::string> echoes;                  // newspaper stories your material caused (headline, a new line, the story)
    std::vector<int> echoDays;
    int echoLast = -9999;
    bool internal = false;                            // (version 34) the Second Chief Directorate in Moscow, not a station abroad
    IState in;
    float legend = 0;                                 // how well the false identity holds (0-100)
    std::string legendName, legendJob;
    int agency = 0;                                   // 0 the KGB (and the GRU, online); 2 the friends' service (HVA)
    int deputyDay = -1;                      // the last day he planned      // what you decided in the street today, block by block (the day is replayed with it)
    float distMod[8] = {1, 1, 1, 1, 1, 1, 1, 1};   // HIDDEN - how hard the watchers are working each district, as the months go by
    int lastCarDay = -99;
    uint64_t seed = 0;
    Rng rng;
    int day = 0;                             // 0 = Monday 1 January 1968
    std::string officer = "Sokolov";
    int rank = 0;
    int phase = PH_PLAY;

    // --- the career
    int theatre = 0;                         // index into THEATRES
    int postStart = 0, postEnd = 0;
    int png = 0, recalls = 0, blown = 0, poorPostings = 0;
    std::vector<PostRec> record;
    std::vector<std::string> awards;
    std::string interludeTitle, interludeText;
    std::vector<std::string> interludeOpts;
    std::string overTitle, overText;
    float langs[2] = {58, 20};               // English, German

    // --- you
    Actor you;
    float assessment = 40, fatigue = 10;
    float cover = 70;                        // credibility of your cover job
    float standRez = 50, standCentre = 45;
    float paperwork = 2;                     // hours of reports outstanding
    int overdueDays = 0;
    int funds = 120;
    int film = 6, cameras = 0, containers = 3, pads = 0, lineNPkgs = 0;
    int stationFilm = 40, stationCameras = 2, stationPads = 6;
    bool resupplyOrdered = false;
    int secBonusUntil = -1;                  // good Line KR material sharpens your eye for watchers
    int ryanPolicy = -1;                     // -1 not yet asked, 0 report as observed, 1 report what Centre expects

    // --- the world of this posting
    std::vector<Person> persons;
    std::vector<Site> sites;
    std::vector<Roll> rolls;
    std::vector<Requirement> reqs;
    std::vector<Cable> cables;
    std::vector<OutCable> outQ;
    std::vector<Pending> pending;
    std::vector<Officer> officers;
    std::vector<Decision> decisions;
    std::map<int, DayPlan> plan;
    std::map<int, std::vector<std::string>> reports;
    std::map<int, CsDay> csDays;
    std::vector<Ledger> ledger;
    std::vector<SdrLog> sdrLog;
    std::map<int, std::string> zenit;        // day -> what the morning summary said
    std::vector<std::string> krLog;          // Line KR's weekly assessments, as given
    int nextId = 1, nextReqNo = 1, codenameIdx = 0;
    std::vector<int> usedReqTemplates, histDone;
    std::vector<std::string> usedNames;

    // --- today's (hidden) surveillance picture, rolled at dawn
    float a4 = 0.8f;                         // HIDDEN - how stretched the watchers are
    float a4Base = 0.85f;                    // HIDDEN - long-run level; history moves it
    int lastReqIssue = -99, lastFundsReq = -9999, lastLineN = -9999, lastApproach = -9999;
    bool hot[8] = {};                        // HIDDEN - districts saturated today
    std::string brief;
    int groupsToday = 0;
    bool krPending = false;
    bool warnedLow = false;                  // your chief has already told you that you are close to recall

    // --- counters for the monthly review and the posting record
    int mSpotted = 0, mMeetings = 0, mAborts = 0, mRolls = 0;
    float mValue = 0;
    int totSpotted = 0, totRecruited = 0, totRolls = 0, totReqDone = 0, totArrested = 0, totAborts = 0;
    float totValue = 0;

    template <class A> void io(A& a) {
        a & version;
        a.ver = version;
        if (!a.writing) version = 39;          // a loaded game is saved again in the present version
        a & difficulty & nextTheatre & wallDown & bugs & totExfil & tut & tutTries & tutMarks & tutMax & tutA & tutB
          & tutMeet & tutDrop & tutSignal & tutRoll & tutText & tutLog & courseReport & pool & watchers & replateDay & months & krEst
          & wx & wxNext & temp & tempNext & sunset & sunrise & forecast & game & gameNext & gameRounds & gameFound & gameDoubt & gameSuspect & gameName & gameLog
          & busyUntil & standDownUntil & busyWhy & evLast & distMod & lastCarDay
          & seed & rng.s & day & officer & rank & phase & theatre & postStart & postEnd & png & recalls & blown & poorPostings
          & record & awards & interludeTitle & interludeText & interludeOpts & overTitle & overText & langs
          & you & assessment & fatigue & cover & standRez & standCentre & paperwork & overdueDays & funds
          & film & cameras & containers & pads & lineNPkgs & stationFilm & stationCameras & stationPads & resupplyOrdered
          & secBonusUntil & ryanPolicy & persons & sites & rolls & reqs & cables & outQ & pending & officers & decisions
          & plan & reports & csDays & ledger & sdrLog & zenit & krLog & nextId & nextReqNo & codenameIdx & usedReqTemplates
          & histDone & usedNames & a4 & a4Base & lastReqIssue & lastFundsReq & lastLineN & lastApproach & hot & brief
          & groupsToday & krPending & warnedLow & mSpotted & mMeetings & mAborts & mRolls & mValue & totSpotted & totRecruited & totRolls
          & totReqDone & totArrested & totAborts & totValue;
        if (a.ver >= 9)
            a & planYear & planLevel & planStart & planEnd & planRec & planSpot & planVal & baseRec & baseSpot & baseVal & attest
              & home & wifeHere & wifeSignal & leaveYear & leaveFrom & leaveTo & lastHomeGift & lastChiefGift
              & purse & skim & skimmed & goods & patron & patronName & patronSaved & dirt & gru & assets;
        if (a.ver >= 10) a & lastPad & padded & padCaught;
        if (a.ver >= 11) a & notes;
        if (a.ver >= 12) a & background & startTheatre & ironman & archived;
        if (a.ver >= 14) a & habit & habitD & advAlert & streetForce;
        if (a.ver >= 15) a & deputy & deputyDay;
        if (a.ver >= 16) a & ops & lastOpDay & opsWon & opsLost & sceneForce;
        if (a.ver >= 17) a & scenario & scenarioEnd;
        if (a.ver >= 18) a & realtime & wantRealtime & rtStart & rtMin0 & posX & posY & goX & goY & goMode & goStart & goEnd & busyUntilMin & busyWhat;
        if (a.ver >= 19) a & extCover & extSeq & ciSeen & ciSeq & extAnswers & turned & turnedBy;
        if (a.ver >= 20) a & west & westCode & westMan & westValue & molehunt & westNext & westMeets & westMoney & westLunch & westMotive & westSit & escapeReady
                           & escapeStage & escapeTries & escapeMod & mhHint;
        if (a.ver >= 21) a & extHelp;
        if (a.ver >= 22) a & world & worldStartDay & worldEnd & worldTours;
        if (a.ver >= 24) a & extPriority & extPriorityUntil;
        if (a.ver >= 25) a & lastCentreVisit & gloss;
        if (a.ver >= 26) a & kids & familyNext & parentsHealth & famFlags & famKid & wifeBack & wifeWorks & illegal & legend & legendName & legendJob & agency;
        if (a.ver >= 27) a & rivalId & rivalNext & rivalPull & rivalWins & inspectNext & inspectDay & inspections;
        if (a.ver >= 28) a & stats & ambition & ambState & ambDay & ambBase & askNext & nature;
        if (a.ver >= 29) a & deeds & betrayed & betrayedDay & lnState & lnName & lnCover & lnTrust & lnExposure & lnNext & lnDone & lnMissed
                           & irKind & irRound & irScore & irGave & irLied & irDone & irTitle & irText;
        if (a.ver >= 30) a & alumni & alNext & moments & momCable & coupChoice & coupText & moleNext & moleSuspect & moleTipSite & moleTipDay & gateNext & famNext
                           & extraDay & extraHead & extraBody & shockSector & shockUntil & shocksDone & rtPace & wire & wireDay;
        if (a.ver >= 31) a & honeyStage & honeyNext & honeyDay & honeyName & health & drink & ailments & healthNext & dfStage & dfNext & dfDay & dfHide & dfVerdict & dfDone
                           & dfGenuine & dfName & dfService & radioMode & radioOff & radioLog & darkroomBest & padsDone & padDay;
        if (a.ver >= 32) a & adPerson & adDay & adText & adsPlaced & numNext & numCode & numDay & numDone & numMissed & numGroups & numKey
                           & deskTruth & deskRate & deskText & deskSide & wsStage & wsNext & wsDay & wsScore & wsName & feats & streetReal & dfHelper;
        if (a.ver >= 33) a & alloc & stock & devGrant & devDay & projBank & projNow & projDone & projQueue & delegate & sbWatch & sbBudget & sbEvents & devLog;
        else if (!a.writing) delegate = deputy ? DL_ALL : (DL_BUDGET | DL_PROJECTS);
        if (a.ver >= 34) a & internal & in;
        if (a.ver >= 35) a & streetMoves & fcStage & fcId & fcDay & fcDangle & fcFollowed & tailName & tailStage & tailSeen & tailNext & tailDay
                           & goalKind & goalN & goalBase & grades & cardText & cardNew;
        else if (!a.writing) fcStage = 6;            // an older career is past its first case
        if (a.ver >= 36) a & oppName & oppLook & oppStage & oppNext & oppPost & oppScore & oppFile & echoes & echoDays & echoLast;
        if (a.ver >= 37) a & brushForce & encForce & scene2Force & perkPts & perkEarned & perks & challenge;
        if (a.ver >= 38) a & recForce & dropForce & scenTheatre & scenOp & week;
        if (a.ver >= 39) a & walkForce;
    }
};
