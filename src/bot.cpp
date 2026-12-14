// bot.cpp - a test player with no screen. It plays whole careers on many worlds and prints how
// they went. Use it after changing a rule to see what you did to the balance, and to catch crashes.
//
//   bot [careers] [careful|reckless] [immortal] [first-seed]
//
// "immortal" wipes the expulsion count between postings so that every career reaches 1991
// (useful for exercising the late game).
#include "bot.h"

// ---- the internal career: the Second Chief Directorate in Moscow, played by a simple policy
static int botInternal(int n, uint64_t first, bool careful) {
    int saveFail = 0, bad = 0;
    double caught = 0, handlers = 0, innocents = 0, fled = 0, expelled = 0, political = 0, still = 0, rank = 0, cases = 0, leaks = 0;
    std::map<std::string, int> endings;
    for (uint64_t seed = first; seed < first + (uint64_t)n; seed++) {
        Sim s;
        Sim::CareerOpts o;
        o.internal = seed % 3 == 0 ? 1975 : seed % 5 == 0 ? 1980 : 1968;
        o.delegate = seed % 2 ? DL_ALL : 0;     // half leave the routine to the deputy; half have it done by the policy below
        s.newCareer(seed, "Testov", o);
        int guard = 0, checked = 0;
        auto policy = [&](Sim& x) {
            IState& in = x.g.in;
            while (!x.g.decisions.empty()) { Decision d = x.g.decisions.front(); x.decide(d.id, (int)((seed + (uint64_t)d.id) % d.opts.size())); }
            if (!(x.g.delegate & DL_ROUTINE)) {
                for (int i = 0; i < (int)in.teams.size(); i++) {
                    if (in.teams[(size_t)i].kind != 0) continue;
                    int best = -1; float bs = -1;
                    for (auto& f : in.fx) {
                        if (f.gone || f.arrived > x.g.day) continue;
                        bool taken = false;
                        for (auto& t : in.teams) if (t.kind == 1 && t.target == f.id) taken = true;
                        if (!taken && f.susp > bs) { bs = f.susp; best = f.id; }
                    }
                    if (best >= 0) x.iAssign(i, 1, best, !careful);
                }
                for (auto& c : in.cases) if (c.state == 0 && c.drop >= 0) {
                    bool on = false;
                    for (auto& t : in.teams) if (t.kind == 3 && t.target == c.id) on = true;
                    if (!on) for (int i = 0; i < (int)in.teams.size(); i++) if (in.teams[(size_t)i].kind == 1) { x.iAssign(i, 3, c.id, false); break; }
                }
            }
            if (!(x.g.delegate & DL_ROUTES)) for (auto& c : in.cases) if (c.state == 0 && c.fits < 0) x.iDrawList(c.id);
            if (!(x.g.delegate & DL_AGENDA)) for (auto& su : in.sus) if (su.state == 0 && su.busy < 0) for (int k = 0; k < QK_N; k++) if (!(su.checks & (1 << k))) { if (x.iCheck(su.id, k).find("in hand") != std::string::npos) break; }
            std::vector<int> arrest;
            for (auto& su : in.sus) if (su.state == 0 && su.evid >= (careful ? 60 : 35)) arrest.push_back(su.id);
            for (int id : arrest) x.iArrest(id);
            while (!x.g.decisions.empty()) { Decision d = x.g.decisions.front(); x.decide(d.id, (int)((seed + (uint64_t)d.id) % d.opts.size())); }
            // cases that have gone nowhere for two years are shelved
            for (auto& c : in.cases) if (c.state == 0 && x.g.day - c.opened > 730 && c.drop < 0) x.iShelve(c.id);
        };
        while (s.g.phase == PH_PLAY && guard++ < 9000) {
            policy(s);
            int d0 = s.g.day;
            s.endDay();
            if (s.g.day == d0 && s.g.phase == PH_PLAY && s.g.decisions.empty()) { printf("STUCK seed %llu day %d\n", (unsigned long long)seed, s.g.day); bad++; break; }
            if (s.g.funds < 0 || s.g.fatigue != s.g.fatigue || s.g.standCentre != s.g.standCentre) { printf("BAD STATE seed %llu day %d\n", (unsigned long long)seed, s.g.day); bad++; break; }
            if (guard % 900 == 450 && checked < 5) {
                checked++;
                std::vector<uint8_t> buf = s.save();
                Sim t, u;
                if (!t.load(buf) || !u.load(buf)) { saveFail++; printf("LOAD FAILED seed %llu day %d\n", (unsigned long long)seed, s.g.day); continue; }
                for (int k = 0; k < 30 && t.g.phase == PH_PLAY; k++) { policy(t); t.endDay(); policy(u); u.endDay(); }
                if (t.save() != u.save()) { saveFail++; printf("NON-DETERMINISTIC after load: seed %llu\n", (unsigned long long)seed); }
            }
        }
        IState& in = s.g.in;
        caught += in.caught; handlers += in.handlers; innocents += in.innocents; fled += in.fled; expelled += in.expelled; political += in.political; rank += s.g.rank;
        cases += (double)in.cases.size();
        for (auto& t : in.tr) if (t.state == 0 || t.state == 1) still++;
        for (auto& y : in.years) { size_t p = y.find("leaks reported from abroad "); if (p != std::string::npos) leaks += atoi(y.c_str() + p + 27); }
        endings[s.g.phase == PH_OVER ? s.g.overTitle : std::string("(unfinished)")]++;
        if (seed == first) printf("%s\n\n", s.internalSummary().c_str());
    }
    double k = std::max(1, n);
    printf("%d internal careers (%s)\n", n, careful ? "careful" : "reckless");
    printf("  per career: traitors arrested %.1f  handlers taken %.1f  expelled %.1f  innocents %.1f  fled %.1f  still at work at the end %.1f\n", caught / k, handlers / k, expelled / k, innocents / k, fled / k, still / k);
    printf("  per career: cases %.1f  political favours %.1f  leaks %.1f  final rank %.1f\n", cases / k, political / k, leaks / k, rank / k);
    for (auto& e : endings) printf("  ending: %-40s %d\n", e.first.c_str(), e.second);
    printf("  bad states: %d\n  save/load failures: %d\n", bad, saveFail);
    return 0;
}

int main(int argc, char** argv) {
    int n = argc > 1 ? atoi(argv[1]) : 20;
    bool careful = true, immortal = false, course = false, world = false, illegal = false, hva = false;
    uint64_t first = 1;
    bool internal = false;
    for (int i = 2; i < argc; i++) if (std::string(argv[i]) == "internal") internal = true;
    for (int i = 2; i < argc; i++) {
        if (std::string(argv[i]) == "internal") continue;
        std::string a = argv[i];
        if (a == "reckless") careful = false; else if (a == "careful") careful = true; else if (a == "immortal") immortal = true; else if (a == "course") course = true; else if (a == "world") world = true; else if (a == "illegal") illegal = true; else if (a == "hva") hva = true; else first = (uint64_t)atoll(argv[i]);
    }
    if (internal) return botInternal(n, first, careful);
    int reached[N_THEATRE] = {}, n91 = 0, saveFail = 0;
    double score[N_THEATRE] = {}, value[N_THEATRE] = {}, recruited[N_THEATRE] = {}, arrested[N_THEATRE] = {};
    long problems = 0, losses = 0, streetAsked = 0, opsW = 0, opsL = 0, scenes = 0, writeUps = 0, brushes = 0, encounters = 0, seconds = 0, recs = 0, drops = 0, vets = 0;
    long opK[8][2] = {};
    auto opTally = [&](const GameState& g) { for (auto& o : g.ops) if (o.kind >= 0 && o.kind < 8 && (o.state == OPS_WON || o.state == OPS_LOST)) opK[o.kind][o.state == OPS_WON ? 0 : 1]++; };
    int how[N_THEATRE][4] = {}, cnt[N_THEATRE] = {}, moleCaught = 0, moles = 0, cause[N_THEATRE][8] = {}, exfil = 0, courses = 0, coursePass = 0;
    double days[N_THEATRE] = {};
    std::map<std::string, int> endings, judged;
    long paceBusy = 0, paceQuiet = 0, paceLong5 = 0; int paceLongest = 0;
    for (uint64_t seed = first; seed < first + (uint64_t)n; seed++) {
        Sim s;
        if (world) {                             // a career in the shared world: begun in some year after 1955, in any city
            Sim::CareerOpts o;
            static const int CITY[] = {TH_LONDON, TH_VIENNA, TH_HELSINKI, TH_ROME, TH_DELHI, TH_WASHINGTON, TH_PARIS, TH_BERLIN1, TH_BONN};
            o.start = CITY[seed % 9];
            o.worldDay = dayOf(1955 + (int)(seed * 7 % 30), 1 + (int)(seed % 12), 3);
            o.worldEnd = dayOf(1991, 12, 25);
            s.newCareer(seed, "Testov", o);
        } else if (illegal || hva) {
            Sim::CareerOpts o;
            o.start = hva ? (seed % 2 ? TH_BONN : TH_BERLIN1) : TH_LONDON;
            o.illegal = illegal; o.agency = hva ? 2 : 0;
            s.newCareer(seed, "Testov", o);
        } else s.newCareer(seed, "Testov", 1, course);
        s.askInStreet = seed % 2 == 0;
        s.askScenes = seed % 3 == 0;            // a third play their meetings as scenes
        s.askWalk = seed % 4 == 1;              // a quarter walk to their acts by hand (answering at random)
        s.g.deputy = false;                      // the test player does its own routine           // half the careers decide in the street, the other half leave it to the abort policy
        Bot bot(s, careful);
        int guard = 0, checked = 0;
        int paceStart = s.g.day, paceRun = 0, firstTheatre = s.g.theatre;
        while (s.g.phase != PH_OVER && guard++ < (world ? 16000 : 12000)) {
            // the pace of the first six months: a day with something to decide, or a quiet one
            if (s.g.phase == PH_PLAY && s.g.theatre == firstTheatre && s.g.day - paceStart < 182) {
                bool moment = !s.g.decisions.empty();
                if (moment) { paceBusy++; paceRun = 0; } else { paceQuiet++; paceRun++; paceLongest = std::max(paceLongest, paceRun); if (paceRun >= 5) paceLong5++; }
            }
            if (s.g.phase == PH_INTERLUDE) { opsW += s.g.opsWon; opsL += s.g.opsLost; opTally(s.g); if (immortal) { s.g.png = 0; s.g.recalls = 0; s.g.poorPostings = 0; } s.chooseInterlude((int)(seed % 3)); continue; }
            int dPlan = s.g.day;
            for (auto& d : s.g.decisions) if (d.kind == DK_STREET) streetAsked++; else if (d.kind == DK_SCENE) { scenes++; if (d.text.find("THE PROBLEM") != std::string::npos) problems++; } else if (d.kind == DK_LOSS) losses++; else if (d.kind == DK_BRUSH) brushes++; else if (d.kind == DK_ENCOUNTER) encounters++;
            if (seed % 2 == 0)                               // half the careers write their material up, rating every source B2
                for (auto& x : s.g.rolls) if (s.canWriteUp(x)) { s.writeUp(x.id, 1, 1, 1, x.sector, x.id % 2 == 0); writeUps++; }
            if (careful)                                     // a careful player takes WHAT NOW?'s advice on rest, reports and lying low
                for (auto& av : s.advice()) if (av.act == Sim::AV_REST || av.act == Sim::AV_PAPER || av.act == Sim::AV_LIELOW) { s.doAdvice(av); break; }
            bot.plan();
            // save / load round trip: a loaded game must play on exactly as the original does
            if (guard % 700 == 350 && checked < 6) {
                checked++;
                std::vector<uint8_t> buf = s.save();
                Sim t;
                if (!t.load(buf)) { saveFail++; printf("LOAD FAILED seed %llu day %d\n", (unsigned long long)seed, s.g.day); }
                else {
                    Sim u; u.load(buf);
                    t.askInStreet = u.askInStreet = s.askInStreet;
                    t.askScenes = u.askScenes = s.askScenes;
                    t.askWalk = u.askWalk = s.askWalk;
                    Bot b1(t, careful), b2(u, careful);
                    for (int k = 0; k < 25 && t.g.phase == PH_PLAY; k++) {
                        int d0 = t.g.day; b1.plan(); if (t.g.day == d0) t.endDay();
                        d0 = u.g.day; b2.plan(); if (u.g.day == d0) u.endDay();
                    }
                    { Sim v; if (!v.load(t.save())) { saveFail++; printf("A LOADED GAME, SAVED AGAIN, DID NOT LOAD: seed %llu\n", (unsigned long long)seed); } }
                    if (t.save() != u.save()) { saveFail++; printf("NON-DETERMINISTIC after load: seed %llu day %d\n", (unsigned long long)seed, s.g.day); }
                }
            }
            if (getenv("BOTDBG") && s.g.phase == PH_PLAY) {
                static int lastT = -1; static double od = 0, cov = 0, nd = 0, pw = 0, fat = 0; static int kr = 0;
                if (s.g.theatre != lastT) { if (lastT >= 0) printf("   [dbg] theatre %d: days %.0f overdue%% %.0f avg cover %.0f avg paperwork %.1f avg fatigue %.0f\n", lastT, nd, 100 * od / nd, cov / nd, pw / nd, fat / nd); lastT = s.g.theatre; od = cov = nd = pw = fat = 0; }
                nd++; if (s.g.paperwork > 8) od++; cov += s.g.cover; pw += s.g.paperwork; fat += s.g.fatigue;
                if (dateOf(s.g.day).d == 2) printf("   [dbg] %s rez %.0f centre %.0f funds %d heat %.0f agents %d\n", fmtShort(s.g.day).c_str(), s.g.standRez, s.g.standCentre, s.g.funds, s.g.you.heat, (int)std::count_if(s.g.persons.begin(), s.g.persons.end(), [](const Person& p) { return p.stage == AGENT; }));
                if (dateOf(s.g.day).d == 2 && getenv("BOTDBG")[0] == '2') for (int i = (int)s.g.cables.size() - 1; i >= 0 && i > (int)s.g.cables.size() - 12; i--) if (s.g.cables[i].subject.find("Monthly review") == 0) { printf("        %s\n", s.g.cables[i].body.substr(0, s.g.cables[i].body.find('\n')).c_str()); break; }
                (void)kr;
            }
            float h0 = s.g.you.heat; int th0 = s.g.theatre; std::string key;
            if (getenv("HEATDBG") && s.g.phase == PH_PLAY) for (int b = 0; b < 3; b++) { Order o = s.order(s.g.day, b); if (o.type != O_COVER && o.type != O_REST && o.type != O_OFFICE && o.type != O_SDR) key += std::string(key.empty() ? "" : "+") + (o.type == O_MEET_CLAN ? (o.appointment ? "AGENTMEET" : (o.pitch >= 0 ? "PITCH" : "CLANCONTACT")) : OTYPE_LABEL[o.type]); }
            if (s.g.day == dPlan) s.endDay();       // (answering a decision in the street finishes the day by itself)
            if (getenv("HEATDBG") && s.g.phase == PH_PLAY && s.g.theatre == th0) { static std::map<std::string, std::pair<double, int>> acc; static int nn = 0; auto& e = acc[key.empty() ? "(quiet day)" : key]; e.first += s.g.you.heat - h0; e.second++;
                if (++nn % 60000 == 0 || (seed == first + (uint64_t)n - 1 && guard > 11990)) {} 
                static bool reg = false; if (!reg) { reg = true; static auto* pacc = &acc; atexit([]() { for (auto& kv : *pacc) if (kv.second.second > 30) printf("   heat %+8.0f over %6d days (%+.2f/day)  %s\n", kv.second.first, kv.second.second, kv.second.first / kv.second.second, kv.first.c_str()); }); } }
            if (s.g.funds < 0 || s.g.fatigue != s.g.fatigue || s.g.standCentre != s.g.standCentre) { printf("BAD STATE seed %llu day %d (funds %d fatigue %.1f centre %.1f)\n", (unsigned long long)seed, s.g.day, s.g.funds, s.g.fatigue, s.g.standCentre); for (size_t li = s.g.ledger.size() > 4 ? s.g.ledger.size() - 4 : 0; li < s.g.ledger.size(); li++) printf("    ledger %+d -> %d  %s\n", s.g.ledger[li].amt, s.g.ledger[li].bal, s.g.ledger[li].what.c_str()); break; }
        }
        opsW += s.g.opsWon; opsL += s.g.opsLost; opTally(s.g);
        seconds += bot.asked2; recs += bot.recN; drops += bot.dropN; vets += bot.vetN;
        for (auto& rcd : s.g.record) {
            int t = rcd.theatre;
            reached[t]++; score[t] += rcd.score; value[t] += rcd.value; recruited[t] += rcd.recruited; arrested[t] += rcd.arrested; how[t][rcd.how]++; cnt[t]++; cause[t][rcd.cause & 7]++; days[t] += rcd.endDay - rcd.startDay;
            for (auto& a : rcd.agents) if (a.find("worked for the adversary") != std::string::npos) { moles++; if (a.find("did not finish") != std::string::npos) moleCaught++; }
        }
        endings[s.g.overTitle]++;
        for (auto& x : s.g.rolls) if (!x.wComment.empty()) { judged[x.wComment.substr(0, x.wComment.find('.'))]++; }
        for (auto& rc : s.g.record) exfil += rc.exfil;
        if (!s.g.courseReport.empty()) { courses++; if (s.g.courseReport.find("not completed") == std::string::npos) coursePass++; }
        if (s.g.overTitle.find("1991") != std::string::npos) n91++;
        if (n <= 12) { printf("seed %llu: %s, %s%s |", (unsigned long long)seed, s.g.overTitle.c_str(), RANK[s.g.rank], world ? (" from " + fmtShort(s.g.worldStartDay) + " to " + fmtShort(s.g.day)).c_str() : ""); static const char* H[] = {"tour", "PNG", "expelled", "RECALLED"}; for (auto& rc : s.g.record) printf(" %s %s %.0f (%dd, arr %d) |", THEATRES[rc.theatre].city, H[rc.how], rc.score, rc.endDay - rc.startDay, rc.arrested); printf("\n"); }
    }
    printf("\n%d careers (%s%s)\n", n, careful ? "careful" : "reckless", immortal ? ", immortal" : "");
    for (int t = 0; t < N_THEATRE; t++) if (cnt[t])
        printf("  %-11s played %3d  days %5.0f  score %5.1f  worth %6.0f  recruited %4.1f  arrested %4.1f  | tour %d  PNG %d (dangle %d, turned %d, agent watched %d, drop staked %d)  expelled %d  recalled %d\n", THEATRES[t].city, cnt[t], days[t] / cnt[t], score[t] / cnt[t], value[t] / cnt[t],
               recruited[t] / cnt[t], arrested[t] / cnt[t], how[t][0], how[t][1], cause[t][1], cause[t][2], cause[t][3], cause[t][4], how[t][2], how[t][3]);
    for (auto& e : endings) printf("  ending: %-32s %d\n", e.first.c_str(), e.second);
    printf("  traitors in stations: %d, removed before the end of the tour: %d\n", moles, moleCaught);
    printf("  exfiltrated agents: %d   courses taken: %d, completed: %d\n", exfil, courses, coursePass);
    printf("  decisions taken in the street: %ld   meetings played as scenes: %ld   operations won %ld, lost %ld\n", streetAsked, scenes, opsW, opsL);
    printf("  meetings with a problem to read: %ld   agents lost, with a letter from the family: %ld\n", problems, losses);
    printf("  brush passes played: %ld   street encounters: %ld   second exchanges of a pitch: %ld\n", brushes, encounters, seconds);
    printf("  receptions worked: %ld   drops serviced by hand: %ld   questions at the gate: %ld\n", recs, drops, vets);
    { static const char* const OK[] = {"", "recruit", "leak", "rescue", "flash", "crash", "double"};
      printf("  operations by kind (won/lost):");
      for (int k = 1; k <= 6; k++) printf("  %s %ld/%ld", OK[k], opK[k][0], opK[k][1]);
      printf("\n"); }
    printf("  material written up: %ld\n", writeUps);
    for (auto& j : judged) printf("    Centre on the write-up: %-60s %d\n", j.first.c_str(), j.second);
    printf("  first six months: %.0f%% of days bring a decision; longest quiet run %d days; days deep in a quiet run of 5+: %.0f%%\n",
           100.0 * paceBusy / std::max(1L, paceBusy + paceQuiet), paceLongest, 100.0 * paceLong5 / std::max(1L, paceBusy + paceQuiet));
    printf("  save/load failures: %d\n", saveFail);
    return saveFail ? 1 : 0;
}
