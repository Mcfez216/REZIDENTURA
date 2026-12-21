// sim_engage.cpp - the things that make the first hour and every month count:
//   the first case of a career (a volunteer at the door, a meeting, the walk home, the proposal);
//   the street walked step by step before you decide whether to go on;
//   the watcher you come to know by sight, who learns your tricks and one day sits down at your table;
//   Centre's goal for the month and the report card that grades it.
#include "sim.h"
#include <algorithm>
#include <cmath>

static std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

namespace {
const char* const TAIL_NICK[] = {"Grey Raincoat", "the Undertaker", "the Accountant", "Ginger", "the Professor", "the Boxer", "Galoshes", "the Student", "Moustache", "the Dentist"};
const char* const TAIL_LOOK[] = {"a man of about forty in a grey raincoat, who never once looks at you",
                                 "a tall, sad man in a black overcoat, always a little behind the others",
                                 "a neat man with a briefcase he never opens",
                                 "a young man with red hair under a cap he keeps forgetting to put on",
                                 "a stooping man in spectacles who reads the same newspaper every time",
                                 "a heavy man with a broken nose and very light feet",
                                 "a small man in galoshes whatever the weather",
                                 "a man who could be twenty-five or forty, with a scarf in a university's colours",
                                 "a man with a moustache he has twice tried to shave off",
                                 "a pale man with very clean hands who buys a newspaper at every kiosk"};
const char* const GOAL_KIND[] = {"Hold %d clandestine meetings", "Find %d new contacts", "Have %d batches of material graded", "Bring Line KR's danger reading down to %d or less",
                                 "End the month with no reports in arrears"};
const char* const GRADE[] = {"A", "B", "C", "D", "E"};
}

// ============================================================================ a new posting
void Sim::engagePosting() {
    g.tailName.clear(); g.tailStage = 0; g.tailSeen = 0; g.tailNext = -1; g.tailDay = -1;   // a new city, new faces
    for (int& m : g.streetMoves) m = 0;
    g.goalKind = -1;
    if (training() || g.internal) return;
    nemesisPosting();
    newGoal();
    if (g.fcStage == 0 && !g.illegal && g.scenario == 0) { g.fcStage = 1; g.fcDay = g.day + 1; }
}

// ============================================================================ each morning
void Sim::engageDawn() {
    if (training() || g.internal || g.phase != PH_PLAY) return;
    Person* p = g.fcId >= 0 ? person(g.fcId) : nullptr;
    // ---- the first case: a volunteer at the door on your second morning
    if (g.fcStage == 1 && g.day >= g.fcDay && g.decisions.empty()) {
        Person np = makePerson(r().n(3), 0);
        g.fcDangle = pct(22);
        np.walkIn = true; np.stage = DEVELOPING; np.rapport = 40; np.commitment = 50;
        np.tru[A_MONEY] = np.app[A_MONEY] = rnd(70, 90);
        np.tru[A_ACCESS] = np.app[A_ACCESS] = clampf(np.tru[A_ACCESS], 45, 75);
        np.firstDay = g.day;
        g.persons.push_back(np);
        Person& q = g.persons.back();
        if (g.fcDangle) makeDangle(q);
        g.fcId = q.id;
        g.totSpotted++; g.mSpotted++;
        file(q, "WALK-IN. Left a note at the " + std::string(g.agency == 2 ? "Mission" : "Consulate") + " door offering 'documents of interest'. Your first case at this post.");
        static const char* const PLACE[] = {"the café by the tram terminus", "the station buffet", "the bar of a hotel near the river", "a café opposite the main post office"};
        const char* where = pick(PLACE);
        g.fcStage = 2;
        addDecision(DK_FIRSTCASE, 1, "A volunteer at the door",
                    "Your first full morning at the desk. The duty officer puts an envelope in front of you: it was pushed under the door overnight.\n\n"
                    "Inside is a page of what looks like an internal telephone directory and a note in careful capitals. The writer gives his name as " + q.name + ", "
                    + q.job + " at " + q.employer + ". He has 'documents of interest' and wants to be paid for them. He will be in " + where
                    + " at seven this evening, with a newspaper folded under his arm.\n\nHalf the people who walk in like this are provocations. The other half include the best agents the service ever had. "
                    "Nobody at the station has seen him before. The case is yours.",
                    {"Go tonight yourself, and ask Centre for a trace on him this morning",
                     "Ask Centre for a trace first, and let him wait a week (he may lose his nerve)",
                     "Leave it alone. It has the smell of a provocation"});
        decisionWhys({"Volunteers lose their nerve fast; tonight he is still keen. The trace runs in parallel, so you learn who he is before anything is decided.",
                      "Safer: you know who he is before you meet. But a frightened man who waits a week may not come back, and he likes you less.",
                      "No risk at all, and no agent either. If he is genuine, somebody else may buy what he has."});
        return;
    }
    // ---- the meeting happened last night: the walk home
    if (g.fcStage == 3 && g.day >= g.fcDay && g.decisions.empty()) {
        if (!p || !p->live()) { g.fcStage = 6; return; }
        g.fcStage = 4;
        std::string met = g.fcDangle
            ? "He was there before you, at a table facing the door, very calm for a man selling his country's secrets. He talked easily, asked where you lived and how long you had been in the city, "
              "and gave you twelve pages without being asked twice. You read two of them in the lavatory. They are real, and they are worth very little."
            : "He was late, and you nearly left. He came in with his collar up, sat with his back to the room and talked too fast: money trouble, a wife who does not know, a superior who passed him over. "
              "He had twelve pages in his newspaper. You read two of them in the lavatory. They are real, and somebody in Moscow will want the rest.";
        p->meetings++; p->lastContact = g.day - 1; g.mMeetings++;
        p->rapport = clampf(p->rapport + 8, 0, 100);
        file(*p, "First meeting (in a café, at his choosing). Handed over twelve pages as a sample.");
        credit(p->sector, g.fcDangle ? 2 : 6, -1);
        addDecision(DK_FIRSTCASE, 2, "The walk home",
                    "Last night, seven o'clock.\n\n" + met + "\n\nIt is past nine now. He has gone. You have his twelve pages inside your coat and two kilometres between you and the Embassy. "
                    "If anybody was watching the café, they are watching you now.",
                    {"Take the long way: two hours of detection route before you go in",
                     "Go straight back: it is late, and you have the papers on you"});
        decisionWhys({"Tiring, but it is the only way to learn whether the café was watched. If it was, he chose the café, and that tells you whose man he is.",
                      "Quicker, and you are fresher tomorrow. If anybody was waiting at the café, you lead them home and never know it."});
        return;
    }
    // ---- Centre's trace is back: the proposal
    if (g.fcStage == 5 && g.day >= g.fcDay && g.decisions.empty()) {
        if (!p || !p->live()) { g.fcStage = 6; return; }
        bool revealed = g.fcDangle && (g.fcFollowed || pct(55));
        p->traceState = 2; p->traceBad = revealed;
        p->sanction = revealed ? 3 : 2;
        file(*p, revealed ? "Trace: his name appears on a list of informers of the local security service (1969)." : "Trace: nothing known against him. Centre sanctions recruitment.");
        std::string trace = revealed
            ? "CENTRE: The name appears on a list of informers of the local security service obtained in 1969. Treat as a probable provocation. Recruitment NOT sanctioned."
            : "CENTRE: Nothing known against him. His employer is of interest. Recruitment is sanctioned, on a material basis, at your discretion.";
        std::string walk = g.fcFollowed ? "\n\nAnd you know what you saw on the long way home the other night." : "";
        g.fcStage = 6;
        addDecision(DK_FIRSTCASE, 3, "The proposal: " + p->name,
                    "Centre has answered the trace on your volunteer.\n\n" + trace + walk + "\n\nHe has left a second note: he will be at the same café on Thursday, with more, and he wants an answer about money.",
                    {"Recruit him on Thursday: a monthly payment, a codename and proper meetings from now on",
                     "Pay him for the pages and keep developing him. There is no hurry",
                     "Drop him: send nobody on Thursday"});
        decisionWhys({revealed || g.fcFollowed ? "Against the trace and what you saw. If he is theirs, the money and the codename are evidence against you."
                                               : "A recruited agent is the whole point of the work. Money is his motive, so money is the hold. If he is false, it will show later.",
                      "Costs a little money and buys time: more meetings, more of his material to judge him by before you commit.",
                      revealed || g.fcFollowed ? "The trace and the watched café both say provocation. Dropping him costs nothing that was ever real."
                                               : "Safe, but you lose a source Centre has already approved."});
        return;
    }
    // ---- the watcher sits down at your table
    if (g.tailStage == 1 && g.tailNext >= 0 && g.day >= g.tailNext && g.decisions.empty() && !g.tailName.empty()) {
        g.tailNext = -1;
        addDecision(DK_TAIL, 0, "A face you know",
                    "Saturday morning, a café you use because it is not on the way to anything. You are halfway through the newspaper when a man sits down across the table without asking.\n\n"
                    "It is the one you call " + g.tailName + fstr(". You have seen him on the teams behind you %d times this posting. ", g.tailSeen)
                    + "He orders a coffee, stirs it for a long time and says, in good Russian: 'You turn left at the bakery on Tuesdays. Everybody does something. Yours is the bakery.'\n\n"
                    "He does not seem to be in any hurry.",
                    {"Finish your coffee, pay and leave without a word",
                     "Talk to him, one professional to another, and listen to what he lets slip",
                     "Report him to Line KR and have the Ambassador protest at the harassment",
                     "Make him an offer. Watchers are badly paid"});
        decisionWhys({"Gives nothing away. He stays on you, and he still knows the bakery.",
                      "He may let slip where they wait for you, which is worth more than any route. Line KR may not like you chatting with the adversary.",
                      "He is taken off you, but the protest is on paper, and his replacement starts fresh with nothing to learn.",
                      "A long shot. A watcher who says yes is gold; one who says no tells his superiors you tried, and they double the teams."});
    }
    if (g.scenario) return;
    nemesisDawn();
    arcDawn();
}

// ============================================================================ the answers
void Sim::engageDecide(const Decision& d, int option) {
    if (d.kind == DK_OPPO) { nemesisDecide(d, option); return; }
    if (d.kind == DK_ARC) { arcDecide(d, option); return; }
    Person* p = g.fcId >= 0 ? person(g.fcId) : nullptr;
    if (d.kind == DK_FIRSTCASE) {
        if (d.ref == 1) {
            if (!p) { g.fcStage = 6; return; }
            if (option == 2) {
                g.fcStage = 6;
                p->stage = BROKEN;
                file(*p, "No reply was made to his note.");
                cable(T().role == 3 ? "Duty officer" : "Rezident", "The volunteer",
                      g.fcDangle ? "You left the volunteer alone. A month from now we may learn whether you were right. For what it is worth, so would I.\n\nREZIDENT"
                                 : "You left the volunteer alone. It may have been the right thing. It may also have been a man with something to sell, now selling it to somebody else.\n\nREZIDENT");
                return;
            }
            p->traceState = 1;
            file(*p, "Trace requested from Centre.");
            g.paperwork += 0.5f;
            if (option == 1) { p->rapport = clampf(p->rapport - 10, 0, 100); g.fcDay = g.day + 7; say("You sent nobody to the café. A second note asks for a meeting next week."); }
            else g.fcDay = g.day + 1;
            g.fcStage = 3;
            return;
        }
        if (d.ref == 2) {
            g.fcStage = 5; g.fcDay = g.day + 2;
            if (option == 0) {
                g.fatigue = clampf(g.fatigue + 6, 0, 100);
                g.you.tradecraft = std::min(92.f, g.you.tradecraft + 1);
                if (g.fcDangle) {
                    g.fcFollowed = true;
                    alert("On the long way home from the café you were followed: a team of four, picked up outside the café and not before. They were waiting for you there.");
                    if (p) file(*p, "A surveillance team was waiting at the café he chose.");
                } else alert("You took the long way home from the café: two hours, and nobody behind you. The café was clean.");
            } else if (g.fcDangle) heat(6);           // you led them home and never knew it
            return;
        }
        if (d.ref == 3) {
            if (!p) return;
            if (option == 2) {
                p->stage = BROKEN;
                file(*p, "Dropped. Nobody went to the second meeting.");
                if (g.fcDangle) { g.standRez = clampf(g.standRez + 4, 0, 100); cable("Rezident", "The volunteer", "You were right to drop him. Line KR agrees: he was theirs. Good instinct, and it will be remembered.\n\nREZIDENT"); }
                else cable("Rezident", "The volunteer", "Dropped. Your choice, and your name is on it.\n\nREZIDENT");
                return;
            }
            int amt = std::min(g.funds, P(15));
            if (amt > 0) { money(-amt, "Payment for documents, " + p->name + " (receipt held)"); p->paidTotal += amt; p->paid90 += amt; }
            if (option == 1) {
                p->commitment = clampf(p->commitment + 10, 0, 100);
                file(*p, fstr("Paid %d %s for the sample; development continues.", amt, T().currency));
                cable("Rezident", "The volunteer", "Paid and kept warm. Meet him again, see what more he brings, and when you are sure of him, propose him for recruitment through the usual channel.\n\nREZIDENT");
                return;
            }
            p->lastPitchDay = g.day;
            if (g.fcDangle) {
                heat(14);
                g.standRez = clampf(g.standRez - 6, 0, 100);
                p->stage = BROKEN; p->knownAdv = true;
                file(*p, "Took the money and the codename, and was not seen again. A provocation.");
                alert(p->name + " took the money and did not come to the next meeting. Two days later a newspaper ran a story about a Soviet diplomat 'buying secrets in cafés'.");
                cable("Rezident", "The volunteer", "He was theirs. You will be more careful with the next one, and there will be a next one.\n\nREZIDENT");
                return;
            }
            p->stage = AGENT;
            int n = (int)CODENAMES.size();
            p->codename = std::string(CODENAMES[g.codenameIdx % n]) + (g.codenameIdx >= n ? "-2" : "");
            g.codenameIdx++;
            p->commitment = std::max(p->commitment, 70.f);
            p->salary = P(25);
            p->tempo = 1; p->meetEvery = 21; p->sanction = 2; p->traceState = 2;
            for (auto& s : g.sites) if (!s.retired && !s.burned && s.type == ST_MEET) { p->meetSites.push_back(s.id); if (p->meetSites.size() >= 2) break; }
            for (auto& q : g.reqs) if (!q.closed && q.kind == RK_COLLECT && q.sector == p->sector) { p->reqId = q.id; break; }
            schedule(*p);
            g.totRecruited++; g.standRez = clampf(g.standRez + 8, 0, 100); g.standCentre = clampf(g.standCentre + 4, 0, 100);
            file(*p, "RECRUITED on a material basis (first case). Codename " + p->codename + fstr(". Agreed remuneration %d %s a month.", p->salary, T().currency));
            alert(p->name + " has agreed to co-operate. Codename " + p->codename + fstr(". He asks %d %s a month. His meetings are on the Agents screen.", p->salary, T().currency));
            cable("Rezident", "Your first recruitment", "Congratulations. " + p->codename + " is yours to run: a meeting every three weeks, at the places on his file, with a detection route before every one.\n\n"
                  "Now the work begins.\n\nREZIDENT");
        }
        return;
    }
    if (d.kind == DK_TAIL) {
        std::string nm = g.tailName;
        if (option == 0) {
            heat(2);
            g.tailStage = 2;
            say("You finished the coffee, paid and left. He did not follow you. He did not need to.");
        } else if (option == 1) {
            g.tailStage = 2;
            if (pct(55)) {
                for (auto& row : g.habit) for (float& x : row) x *= 0.5f;
                for (float& x : g.habitD) x *= 0.5f;
                g.advAlert = std::max(0.f, g.advAlert - 2);
                alert("You talked about the weather, football and the price of flats. He talked about where he likes to wait. You will not turn left at the bakery again.");
            } else {
                heat(3);
                g.standRez = clampf(g.standRez - 3, 0, 100);
                alert("You talked for twenty minutes and learned nothing. Line KR learned that you talked for twenty minutes.");
            }
        } else if (option == 2) {
            g.standRez = clampf(g.standRez + 2, 0, 100);
            g.you.heat = clampf(g.you.heat - 4, 0, 100);
            g.advAlert = std::max(0.f, g.advAlert - 1);
            g.paperwork += 2;
            cable("Line KR", "Harassment reported", "The Ambassador protested this morning. The man you call " + nm + " will not be seen behind you again. His replacement will be younger and keener. Vary your routes.\n\nLINE KR");
            g.tailStage = 0; g.tailSeen = 0; g.tailName.clear();
        } else {
            float chance = clampf(6 + g.you.tradecraft * 0.1f + g.assessment * 0.05f, 4, 18);
            if (pct(chance)) {
                Person np = makePerson(SECURITY, 0);
                np.stage = DEVELOPING; np.rapport = 35; np.commitment = 40;
                np.tru[A_MONEY] = np.app[A_MONEY] = rnd(70, 90);
                np.job = "officer of a surveillance team"; np.firstDay = g.day;
                g.persons.push_back(np);
                Person& q = g.persons.back();
                file(q, "The watcher you called " + nm + ". Listened to an offer over coffee and did not say no.");
                g.tailStage = 0; g.tailSeen = 0; g.tailName.clear();
                g.standRez = clampf(g.standRez + 3, 0, 100);
                alert("He listened, stirred his coffee and said he would think about it. His name is " + q.name + ". He is on the Agents screen as a contact.");
            } else {
                heat(12);
                g.standRez = clampf(g.standRez - 4, 0, 100);
                g.advAlert = std::min(6.f, g.advAlert + 2);
                g.tailStage = 2;
                alert("He laughed, put money on the table for both coffees and left. From Monday there are two teams behind you instead of one.");
            }
        }
    }
}

// ============================================================================ the street, step by step
/**
 * What you did in the street before deciding: turn into a side street, stop at a shop window, jump on a bus.
 * Each move is replayed from the morning like the decision itself, so the dice fall the same way each time.
 * A move can show you the watchers were never there, confirm that they are, or (the bus) lose them.
 */
std::string Sim::streetWalk(int b, bool& cov, int& signs, int q, bool tailOn) {
    std::string out;
    int v = g.streetMoves[b];
    while (v > 0 && signs > 0) {
        int m = v % 4 - 1;
        v /= 4;
        if (m == 0) {                                // a side street
            tire(1);
            if (cov) {
                heat(0.5f);
                g.advAlert = std::min(6.f, g.advAlert + 0.3f);
                if (signs == 1 && pct(55 + A->street * 0.3f)) { signs = 2; out += " You turned into a side street. Two of them came round the corner after you, too quickly."; }
                else out += " You turned into a side street. Somebody came round the corner after you, and you could not be sure of him.";
            } else if (pct(70)) { signs = 0; out += " You turned into a side street. Nobody turned in after you: the street behind you was empty."; }
            else out += " You turned into a side street. A man turned in after you and went into a doorway. A resident, probably.";
        } else if (m == 1) {                         // a shop window
            if (cov) {
                if (signs == 1 && pct(35 + A->street * 0.3f)) { signs = 2; out += " You stopped at a shop window. In the glass: the same coat you saw at the corner."; }
                else out += " You stopped at a shop window. In the glass, nothing you could swear to.";
            } else if (pct(50)) { signs = 0; out += " You stopped at a shop window. In the glass, a street of strangers, none of them interested in you."; }
            else out += " You stopped at a shop window. In the glass, nothing you could swear to.";
        } else {                                     // a bus, at the last moment
            tire(1);
            money(-std::min(g.funds, 1), "Fares");
            if (cov) {
                float shake = clampf(25 + A->tradecraft * 0.35f - q * 0.25f - (tailOn ? 10 : 0), 5, 70);
                if (pct(shake)) { cov = false; out += " You jumped on a bus as the doors were closing. Nobody got on after you, or nobody you saw."; }
                else { signs = 2; out += " You jumped on a bus as the doors were closing. At the next stop a car you had seen before drew up alongside."; }
            } else if (pct(60)) { signs = 0; out += " You jumped on a bus as the doors were closing. Nobody got on after you, and nobody was waiting at the next stop."; }
            else out += " You jumped on a bus as the doors were closing. A man at the back looked at you once and then out of the window.";
        }
    }
    return out;
}

// ============================================================================ the watcher with a name
bool Sim::tailOnTeam(bool cov, bool home, float& det) {
    if (!me() || !cov || home || g.tailStage == 0 || training()) return false;
    if (!pct(28 + std::min(30, g.tailSeen * 3))) return false;
    det -= std::min(10, 2 + g.tailSeen);            // he knows your tricks: the team he is on is harder to see
    return true;
}

void Sim::tailSighting(int signs, bool cov, bool home, bool tailOn, std::string& txt) {
    if (!me() || !cov || home || training()) return;
    if (g.tailStage == 0) {
        if (signs < 2) return;
        g.tailSeen++;
        if (g.tailSeen >= 2 && pct(60)) {
            int k = r().n(10);
            g.tailStage = 1; g.tailName = TAIL_NICK[k]; g.tailSeen = 1; g.tailDay = g.day;
            txt += " One of them you have seen before: " + std::string(TAIL_LOOK[k]) + ". You have started calling him " + g.tailName + ".";
            alert("A face you know: on the team behind you today was " + std::string(TAIL_LOOK[k]) + ". You call him " + g.tailName + ". He is on the Surveillance screen.");
        }
        return;
    }
    if (!tailOn) return;
    if (signs == 0) { g.advAlert = std::min(6.f, g.advAlert + 0.2f); return; }   // he was there, and you never saw him
    g.tailSeen++; g.tailDay = g.day;
    txt += " Among them: " + g.tailName + ".";
    if (g.tailStage == 1 && g.tailSeen >= 6 && g.tailNext < 0) g.tailNext = g.day + 2 + r().n(5);
}

// ============================================================================ Centre's goal and the report card
int Sim::goalNow() const {
    switch (g.goalKind) {
        case 0: return g.mMeetings;
        case 1: return g.mSpotted;
        case 2: return g.mRolls;
        case 3: return (int)std::lround(g.you.heat);
        case 4: return g.overdueDays;
        default: return 0;
    }
}

std::string Sim::goalText() const {
    if (g.goalKind < 0 || g.goalKind > 4) return "";
    if (g.goalKind == 4) return GOAL_KIND[4];
    return fstr(GOAL_KIND[g.goalKind], g.goalN);
}

void Sim::newGoal() {
    std::vector<int> k = {0, 1, 2};
    if (g.you.heat > 30) k.push_back(3);
    if (g.overdueDays > 0 || g.paperwork > 12) k.push_back(4);
    g.goalKind = k[r().n((int)k.size())];
    int role = T().role;
    switch (g.goalKind) {
        case 0: g.goalN = std::min(7, std::max(2 + role, g.mMeetings)); break;
        case 1: g.goalN = std::min(4, std::max(1, g.mSpotted)); break;
        case 2: g.goalN = std::min(6, std::max(1 + role / 2, g.mRolls)); break;
        case 3: g.goalN = std::max(15, (int)std::lround(g.you.heat) - 6); break;
        default: g.goalN = 0; break;
    }
    g.goalBase = goalNow();
}

void Sim::reportCard(float score, float par) {
    if (training() || g.internal) return;
    float delta = clampf((score - par) / 3.f, -3, 5);
    int grade = delta >= 3 ? 0 : delta >= 1 ? 1 : delta >= -1 ? 2 : delta >= -2.5f ? 3 : 4;
    bool had = g.goalKind >= 0;
    bool met = false;
    if (had) {
        int now = goalNow();
        met = g.goalKind == 3 ? now <= g.goalN : g.goalKind == 4 ? now == 0 : now >= g.goalN;
        if (met) {
            grade = std::max(0, grade - 1);
            g.standCentre = clampf(g.standCentre + 2, 0, 100);
            g.standRez = clampf(g.standRez + 2, 0, 100);
            money(P(15), "Centre's bonus: the month's goal met");
        } else g.standRez = clampf(g.standRez - 1, 0, 100);
    }
    g.grades.push_back(grade);
    if (grade == 0) { g.perkPts++; g.perkEarned++; }          // an A: a point of tradecraft
    Date prev = dateOf(g.day - 1);
    std::string t = upper(fstr("%s %d", MONTH[prev.m], prev.y)) + "\n\n";
    t += fstr("New contacts         %d\n", g.mSpotted);
    t += fstr("Meetings held        %d\n", g.mMeetings);
    t += fstr("Acts aborted         %d\n", g.mAborts);
    t += fstr("Material graded      %d\n", g.mRolls);
    t += fstr("Danger (Line KR)     %d\n", (int)std::lround(g.you.heat));
    t += fstr("Rezident's opinion   %d\n", (int)std::lround(g.standRez));
    t += fstr("Centre's opinion     %d\n\n", (int)std::lround(g.standCentre));
    if (had) {
        std::string gt = goalText();
        int now = goalNow();
        t += "CENTRE'S GOAL: " + gt + (g.goalKind == 4 ? (met ? ": MET." : ": NOT MET.") : fstr(": %s (%d).", met ? "MET" : "NOT MET", now));
        t += met ? fstr(" A bonus of %d %s has been credited to the operational account.\n\n", P(15), T().currency) : "\n\n";
    }
    static const char* const WORD[] = {"Excellent. The Department has asked who you are.", "Good work, above what the post expects.", "Satisfactory. Nobody will mention it, either way.",
                                       "Below what the post expects. It has been noticed.", "Unsatisfactory. One more month like this and it goes on your file."};
    t += WORD[grade];
    // the run of grades: what the year looks like so far
    if (g.grades.size() > 1) {
        t += "\n\nThe months so far: ";
        size_t from = g.grades.size() > 12 ? g.grades.size() - 12 : 0;
        for (size_t i = from; i < g.grades.size(); i++) t += std::string(GRADE[std::max(0, std::min(4, g.grades[i]))]) + (i + 1 < g.grades.size() ? " " : "");
    }
    newGoal();
    t += "\n\nNEXT MONTH: " + goalText() + ".";
    g.cardText = t;
    g.cardNew = true;
}

// ============================================================================ the odds, before you go
float Sim::habitLiftAt(int day, int b) const {
    float total = 0;
    for (auto& row : g.habit) for (float x : row) total += x;
    if (total < 2) return 0;
    float share = g.habit[dateOf(day).dow][b] / total;
    float conf = std::min(1.f, total / 6.f);
    return clampf((share * 21 - 1) * 0.25f, 0, 0.6f) * conf;
}

/**
 * Only what the officer himself could know: Line KR's last estimate, his own habits, his route, his fatigue, his sites.
 * Never the hidden truth (whether a team is out, whether a site is burned).
 */
Sim::Risk Sim::riskPreview(const Order& o, int day, int b) {
    Risk r;
    bool street = isOp(o.type) || o.type == O_READ_SIGNAL || o.type == O_PLACE_SIGNAL;
    if (!street || training()) return r;
    Site* st = site(o.site);
    int district = st ? st->district : o.district;
    auto good = [&](const std::string& t) { r.why.push_back({true, t}); };
    auto bad = [&](const std::string& t) { r.why.push_back({false, t}); };
    float score = 0;          // higher is worse
    if (eastSide(district)) { r.level = 0; r.word = "SAFE GROUND"; good("Your own side's territory: nobody watches you here."); return r; }
    // how interested they are
    if (g.krEst < 0) { score += 1; bad("Line KR has no estimate yet. Assume a team may be out."); }
    else if (g.krEst >= 55) { score += 3; bad(fstr("Line KR puts the interest in you at %d: teams are often out.", (int)g.krEst)); }
    else if (g.krEst >= 30) { score += 1.5f; bad(fstr("Line KR puts the interest in you at %d: a team some days.", (int)g.krEst)); }
    else good(fstr("Line KR puts the interest in you at only %d.", (int)g.krEst));
    // your habits
    static const char* const DAYN[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
    static const char* const BLK[] = {"mornings", "afternoons", "evenings"};
    float hl = habitLiftAt(day, b);
    if (hl >= 0.3f) { score += 2; bad(fstr("You often act on %s %s. They expect you.", DAYN[dateOf(day).dow], BLK[b])); }
    else if (hl >= 0.12f) { score += 1; bad(fstr("A pattern is forming: %s %s.", DAYN[dateOf(day).dow], BLK[b])); }
    else good("No pattern on this day and hour.");
    // the route before
    bool hot = o.type == O_MEET_CLAN || o.type == O_LOAD_DROP || o.type == O_UNLOAD_DROP || o.type == O_LINE_N || o.type == O_CONTROL;
    Order prev = b > 0 ? order(day, b - 1) : Order();
    if (b > 0 && prev.type == O_SDR) {
        Site* rt = site(prev.route);
        if (rt && rt->exposure > 45) { score += 0.5f; bad("The route before it is worn: they know where you will turn."); }
        else if (rt) { score -= 1.5f; good("A prepared route in the block before."); }
        else { score -= 1; good("An improvised route in the block before (a prepared one is better)."); }
    } else if (hot) { score += 2; bad(b == 0 ? "In the morning there is no block before it for a detection route." : "No detection route in the block before."); }
    if (o.cs) { score -= 1.5f; good("A countersurveillance team covers you."); }
    if (o.travel == 1) { score += 1; bad("The Embassy car: its plates are known."); }
    else if (o.travel == 2) { score -= 0.5f; good("A taxi breaks a team's contact."); }
    // you
    float fat = day == g.day ? g.fatigue : std::max(10.f, g.fatigue - 8.f * (day - g.day));
    if (fat > 70) { score += 2; bad(fstr("You are exhausted (%d): you will miss things.", (int)fat)); }
    else if (fat > 50) { score += 1; bad(fstr("You are tired (%d).", (int)fat)); }
    // the place
    if (st) {
        if (st->exposure > 45) { score += 2; bad("This place has been used too often."); }
        else if (st->uses == 0) good("This place has never been used.");
        if (st->casing < 1) { score += 1; bad("You have never cased this place."); }
        else if (st->casing >= 2) good(fstr("You know this place well (cased %d of 3).", st->casing));
        if (st->estSight >= 65) good("You can see who comes.");
        else if (st->estSight <= 35) { score += 0.5f; bad("You cannot see who comes."); }
    }
    if (b == 2) good("Evening: the dark hides you, and them.");
    if (day == g.day && g.wx == WX_FOG) bad("Fog: easier to lose them, harder to see them.");
    if (day == g.day && o.person >= 0) if (Person* p = person(o.person)) if (p->knownAdv) { score += 1.5f; bad(p->label() + " has been seen with one of us before."); }
    static const char* const W[] = {"LOW", "MODERATE", "HIGH", "VERY HIGH"};
    r.level = score < 1 ? 0 : score < 3 ? 1 : score < 5.5f ? 2 : 3;
    r.word = W[r.level];
    std::stable_sort(r.why.begin(), r.why.end(), [](auto& a, auto& c) { return !a.first && c.first; });   // the dangers first
    return r;
}

/** Put a detection route in the block before an act: the least-worn prepared route, or an improvised one. "" if done. */
std::string Sim::routeBefore(int day, int b) {
    if (b <= 0) return "There is no block before a morning act.";
    if (isSet(day, b - 1)) return "The block before already has an order. Change it in the Planner.";
    Order r; r.type = O_SDR;
    Site* best = nullptr;
    for (auto& s : g.sites) if (s.type == ST_ROUTE && !s.retired && s.casing >= 1 && s.exposure < 40 && (!best || s.exposure < best->exposure)) best = &s;
    r.route = best ? best->id : -1;
    std::string e = validate(r, day, b - 1);
    if (!e.empty()) return e;
    setOrder(day, b - 1, r);
    return "";
}

// ============================================================================ a week planned in one press
std::string Sim::fillWeek() {
    if (g.phase != PH_PLAY) return "";
    int from = g.day + 1, to = std::min(g.postEnd, g.day + 7);
    int nSdr = 0, nFunc = 0, nCase = 0, nScout = 0, nPaper = 0, nRest = 0;
    auto freeDay = [&](int d) { return d > g.busyUntil && !onLeave(d) && d > g.standDownUntil; };
    auto put = [&](int d, int b, const Order& o) { if (isSet(d, b) || !validate(o, d, b).empty()) return false; setOrder(d, b, o); return true; };
    // a detection route before every act already planned
    for (int d = from; d <= to; d++) for (int b = 1; b < 3; b++) {
        if (!freeDay(d)) continue;
        int t = order(d, b).type;
        bool hot = t == O_MEET_CLAN || t == O_LOAD_DROP || t == O_UNLOAD_DROP || t == O_LINE_N || t == O_CONTROL;
        if (!hot) continue;
        Order r; r.type = O_SDR;
        Site* best = nullptr;
        for (auto& s : g.sites) if (s.type == ST_ROUTE && !s.retired && s.casing >= 1 && s.exposure < 40 && (!best || s.exposure < best->exposure)) best = &s;
        r.route = best ? best->id : -1;
        if (put(d, b - 1, r)) nSdr++;
    }
    // what the station is short of
    int meetSites = 0, drops = 0, routes = 0;
    for (auto& s : g.sites) if (!s.retired) { meetSites += s.type == ST_MEET; drops += s.type == ST_DROP; routes += s.type == ST_ROUTE; }
    int sector = (g.day / 7) % N_SECTOR;
    float paper = g.paperwork;
    int casedToday = -1;
    for (int d = from; d <= to; d++) {
        if (!freeDay(d) || dayOff(d)) continue;
        int dow = dateOf(d).dow;
        // the afternoon: reports first, then a site to case or a district to scout
        if (paper > 2.5f) { Order o; o.type = O_OFFICE; if (put(d, 1, o)) { nPaper++; paper -= 4.5f; continue; } }
        if (meetSites < 3 || drops < 1 || routes < 2) {
            Order o; o.type = O_SCOUT;
            o.siteType = meetSites < 3 ? ST_MEET : routes < 2 ? ST_ROUTE : ST_DROP;
            int bestD = 0, fewest = 1 << 20;
            for (int k = 0; k < 8; k++) {
                if (eastSide(k)) continue;
                int n = 0; for (auto& s : g.sites) if (s.district == k && !s.retired) n++;
                if (n < fewest) { fewest = n; bestD = k; }
            }
            o.district = bestD;
            if (put(d, 1, o)) { nScout++; (o.siteType == ST_MEET ? meetSites : o.siteType == ST_ROUTE ? routes : drops)++; continue; }
        }
        Site* least = nullptr;
        for (auto& s : g.sites) if (!s.retired && s.casing < 3 && s.id != casedToday && (!least || s.casing < least->casing)) least = &s;
        if (least && (dow == 1 || dow == 3)) { Order o; o.type = O_CASE; o.site = least->id; if (put(d, 1, o)) { nCase++; casedToday = least->id; } }
        // two evenings a week out among people
        if (dow == 1 || dow == 3) { Order o; o.type = O_FUNCTION; o.sector = sector; if (put(d, 2, o)) { nFunc++; sector = (sector + 1) % N_SECTOR; } }
    }
    // a tired man rests
    if (g.fatigue > 55) for (int d = from; d <= to && nRest < 2; d++) { Order o; o.type = O_REST; if (freeDay(d) && put(d, 1, o)) nRest++; }
    std::vector<std::string> parts;
    if (nSdr) parts.push_back(fstr("%d detection route%s, before acts already planned", nSdr, nSdr == 1 ? "" : "s"));
    if (nPaper) parts.push_back(fstr("%d afternoon%s of paperwork (you owe %.0f hours)", nPaper, nPaper == 1 ? "" : "s", g.paperwork));
    if (nScout) parts.push_back(fstr("%d scouting trip%s for the sites you lack", nScout, nScout == 1 ? "" : "s"));
    if (nCase) parts.push_back(fstr("%d site%s to case", nCase, nCase == 1 ? "" : "s"));
    if (nFunc) parts.push_back(fstr("%d function%s, to meet new people", nFunc, nFunc == 1 ? "" : "s"));
    if (nRest) parts.push_back(fstr("%d afternoon%s of rest", nRest, nRest == 1 ? "" : "s"));
    if (parts.empty()) return "Nothing to add: the coming week is already planned.";
    std::string s = "Added to the coming week:\n";
    for (auto& x : parts) s += "  - " + x + "\n";
    return s + "\nOnly blocks left to routine were filled. Change anything you like.";
}

bool Sim::freeBlock(int& d, int& b, const Order& o, bool evening) {
    int from = g.realtime ? g.day + 1 : g.day;               // on the clock, today has already begun
    for (int dd = from; dd <= std::min(g.postEnd, g.day + 7); dd++) {
        if (dd <= g.busyUntil || onLeave(dd) || dd <= g.standDownUntil) continue;
        static const int AFT[] = {1, 0, 2}, EVE[] = {2};
        const int* bs = evening ? EVE : AFT; int nb = evening ? 1 : 3;
        for (int k = 0; k < nb; k++) {
            int bb = bs[k];
            if (isSet(dd, bb) || !validate(o, dd, bb).empty()) continue;
            if (bb < 2 && isSet(dd, bb + 1) && isOp(order(dd, bb + 1).type) && o.type != O_SDR) continue;   // that one may want a route
            d = dd; b = bb; return true;
        }
    }
    return false;
}

std::string Sim::quickMeetLabel(const Person& p) const {
    if (g.phase != PH_PLAY || !p.live() || p.handler != 0 || training() || g.internal) return "";
    if (p.stage == AGENT) return p.nextMeet >= g.day ? "Prepare his next meeting" : "";
    if (p.stage == DEVELOPING && p.sanction == 2) return "Plan the approach";
    return "Plan a lunch with him";
}

std::string Sim::quickMeet(int personId) {
    Person* pp = person(personId);
    if (!pp) return "";
    Person& p = *pp;
    std::string what = quickMeetLabel(p);
    if (what.empty()) return gx(&p, p.handler != 0 ? p.label() + " is run by " + handlerName(p) + "." : std::string("There is nothing to plan with him in one click."));
    if (p.stage == AGENT) {
        int d = p.nextMeet;
        for (int b = 0; b < 3; b++) {
            Order o = order(d, b);
            if (!o.appointment || o.type != O_MEET_CLAN || o.person != p.id) continue;
            usualAgenda(o, p, d);
            setOrder(d, b, o);
            std::string got;
            if (o.pay) got += fstr(", %d %s for him", o.pay, T().currency);
            if (o.film) got += fstr(", %d cassette%s", o.film, o.film == 1 ? "" : "s");
            if (o.camera) got += ", a camera";
            if (o.train) got += std::string(", instruction in ") + SKILL_LABEL[o.trainWhat];
            if (o.present) got += ", a birthday present";
            return gx(&p, "The standard agenda for " + p.label() + "'s meeting on " + fmtShort(d) + ", " + BLOCK_LABEL[b] + ": a long meeting, his film collected" + got + ". Change it in the Planner if you like.");
        }
        return gx(&p, p.label() + "'s next meeting (" + fmtShort(d) + ") is not in the Planner yet.");
    }
    // one meeting with him in the coming week is enough
    for (int d = g.day; d <= std::min(g.postEnd, g.day + 7); d++)
        for (int b = 0; b < 3; b++)
            if (isSet(d, b)) { Order o = order(d, b); if ((o.type == O_MEET_OVERT || o.type == O_MEET_CLAN) && o.person == p.id) return gx(&p, "You are already seeing " + p.label() + ": " + fmtShort(d) + ", " + BLOCK_LABEL[b] + "."); }
    Order o;
    bool evening = false;
    if (p.stage == DEVELOPING && p.sanction == 2) {
        Site* best = nullptr;
        for (auto& s : g.sites) if (s.type == ST_MEET && !s.retired && s.casing >= 1 && (!best || s.exposure < best->exposure)) best = &s;
        if (!best) return "You have no cased meeting site yet. Case one first (Sites), and the approach can be planned.";
        o.type = O_MEET_CLAN; o.person = p.id; o.site = best->id; o.longMeet = true;
        const int at[3] = {A_MONEY, A_IDEO, A_EGO};
        int k = 0;
        for (int i = 1; i < 3; i++) if (p.estV[at[i]] > p.estV[at[k]]) k = i;
        o.pitch = k;
        evening = true;
    } else { o.type = O_MEET_OVERT; o.person = p.id; }
    int d, b;
    if (!freeBlock(d, b, o, evening) && !(evening && freeBlock(d, b, o, false))) return "No free part of a day in the coming week. Clear something in the Planner first.";
    setOrder(d, b, o);
    std::string r = "Planned. " + describe(o) + ": " + fmtShort(d) + ", " + BLOCK_LABEL[b] + ".";
    if (o.pitch >= 0) r += std::string("\n\nThe pitch is on ") + PITCH[o.pitch] + ", the motive your assessment rates highest. Change it in the Planner if you see him differently.";
    return gx(&p, r);
}

std::string Sim::doAdvice(const Advice& a) {
    if (g.phase != PH_PLAY) return "";
    auto placed = [&](const Order& o, int d, int b) { setOrder(d, b, o); return describe(o) + ": " + fmtShort(d) + ", " + BLOCK_LABEL[b] + "."; };
    auto one = [&](Order o, bool evening = false) -> std::string {
        int d, b; if (!freeBlock(d, b, o, evening)) return "No free part of a day in the coming week. Clear something in the Planner first.";
        return "Planned. " + placed(o, d, b);
    };
    switch (a.act) {
        case AV_REST: { Order o; o.type = O_REST; return one(o); }
        case AV_PAPER: { Order o; o.type = O_OFFICE; return one(o); }
        case AV_FUNCTION: { Order o; o.type = O_FUNCTION; o.sector = (g.day / 7) % N_SECTOR; return one(o, true); }
        case AV_ROUTE: {
            Order r; r.type = O_SDR;
            Site* best = nullptr;
            for (auto& s : g.sites) if (s.type == ST_ROUTE && !s.retired && s.casing >= 1 && s.exposure < 40 && (!best || s.exposure < best->exposure)) best = &s;
            r.route = best ? best->id : -1;
            if (a.d < 0 || isSet(a.d, a.b) || !validate(r, a.d, a.b).empty()) return "That part of the day is already taken. Open the Planner to change it.";
            return "Planned. " + placed(r, a.d, a.b);
        }
        case AV_SCOUT: {
            Order o; o.type = O_SCOUT; o.siteType = ST_MEET;
            int bestD = 0, fewest = 1 << 20;
            for (int k = 0; k < 8; k++) {
                if (eastSide(k)) continue;
                int n = 0; for (auto& s : g.sites) if (s.district == k && !s.retired) n++;
                if (n < fewest) { fewest = n; bestD = k; }
            }
            o.district = bestD;
            return one(o);
        }
        case AV_CASE: {
            Site* least = nullptr;
            for (auto& s : g.sites) if (!s.retired && (!least || s.casing < least->casing)) least = &s;
            if (!least) return "You have no places yet.";
            Order o; o.type = O_CASE; o.site = least->id;
            return one(o);
        }
        case AV_LIELOW: {
            // the risky work of the coming week is left where it is (an agent expects you); the empty parts filled with safe work
            int n = 0;
            for (int d = g.day + (g.realtime ? 1 : 0); d <= std::min(g.postEnd, g.day + 7); d++) {
                if (d <= g.busyUntil || onLeave(d)) continue;
                for (int b = 0; b < 3; b++) {
                    if (isSet(d, b)) continue;
                    Order o; o.type = b == 2 ? (dateOf(d).dow == 2 ? O_FUNCTION : O_REST) : g.paperwork > 2 && b == 1 ? O_OFFICE : O_COVER;
                    if (o.type == O_FUNCTION) o.sector = (g.day / 7) % N_SECTOR;
                    if (validate(o, d, b).empty()) { setOrder(d, b, o); n++; }
                }
            }
            return n ? fstr("Planned: a quiet week. %d parts of days given to ordinary diplomatic work, reports and rest.", n) : "The week is already planned. Open the Planner to change it.";
        }
        case AV_PLANWEEK: return fillWeek();
    }
    return "";
}

// ============================================================================ what your material did
namespace {
struct Echo { const char* centre; const char* head; const char* story; const char* said; };
const Echo ECHO[N_SECTOR] = {
    {"Your material was on the Minister's desk before the talks opened. Our delegation knew where the other side would give way, and waited for it.",
     "TALKS END IN SURPRISE CONCESSION", "The government's negotiators gave ground on the final day. Observers were puzzled at how well the Soviet side seemed to know their limits.",
     "'They argued about this for three days. I thought somebody should know how it ended.'"},
    {"The General Staff has revised its estimate. A division will be moved because of what your source photographed.",
     "EXERCISE PLANS CHANGED AT SHORT NOTICE", "This autumn's large allied exercise has been redrawn at the last minute. A spokesman spoke of 'routine adjustments'.",
     "'Nobody here even counts the copies any more.'"},
    {"The institute that received your material reports that it has saved two years of work and a great deal of money. They asked who to thank. They were not told.",
     "MOSCOW SHOWS NEW MACHINE AT TRADE FAIR", "Visitors to the Soviet pavilion were struck by a new instrument that closely resembles one still on the drawing board in this country.",
     "'It is only paper. They have so much of it.'"},
    {"Two of our people abroad were warned in time because of your material. They are alive and at liberty, and so is what they know.",
     "SECURITY INQUIRY QUIETLY DROPPED", "An investigation by the security service into a suspected leak has been wound up without charges. The ministry declined to say why.",
     "'Tell your friends to be careful in the north. That is all I can say.'"}};
}

void Sim::materialEcho(const Roll& x, Person* p) {
    if (!me() || training() || g.scenario || !p || p->handler != 0 || !x.genuine || x.value < 72) return;
    if (g.day - g.echoLast < 45) return;
    g.echoLast = g.day;
    const Echo& e = ECHO[std::max(0, std::min(N_SECTOR - 1, x.sector))];
    std::string cn = p->codename.empty() ? p->name : p->codename;
    cable("Centre", "What your material did",
          fstr("Roll No. %d from ", x.id) + cn + " has been read at the highest level.\n\n" + e.centre
          + "\n\nWhen he handed it over, " + cn + " said: " + e.said + "\n\nConvey Centre's thanks to him, in a form that does not frighten him.\n\nCENTRE");
    g.echoes.push_back(std::string(e.head) + "\n" + e.story);
    g.echoDays.push_back(g.day + 4);                 // the papers have it a few days later
    if (g.echoes.size() > 12) { g.echoes.erase(g.echoes.begin()); g.echoDays.erase(g.echoDays.begin()); }
    moment(MO_OTHER, cn + "'s material changed something: " + std::string(e.head));
    p->rapport = clampf(p->rapport + 5, 0, 100);
    file(*p, "Centre reports his material was read at the highest level.");
}

// ============================================================================ the opposite number
namespace {
const char* const OPP_FIRST[] = {"Walter", "Frank", "Desmond", "Harold", "Raymond", "Gordon", "Lionel", "Conrad"};
const char* const OPP_LAST[] = {"Kessler", "Ashby", "Whitcombe", "Brandt", "Marlow", "Pryce", "Hollis", "Dunmore"};
const char* const OPP_LOOK[] = {"tall, grey at the temples, with a pipe he never seems to light",
                                  "a compact man in a good suit who remembers everybody's name",
                                  "thin, sardonic, with an accent that changes with the company",
                                  "a big, friendly man who laughs at the right moments and listens at all the others"};
}

void Sim::nemesisLog(const std::string& t) { g.oppFile.push_back(fmtDay(g.day) + ": " + t); }

void Sim::nemesisPosting() {
    if (training() || g.internal || g.illegal || g.scenario) return;
    if (g.oppName.empty()) {
        g.oppName = std::string(pick(OPP_FIRST)) + " " + pick(OPP_LAST);
        g.oppLook = pick(OPP_LOOK);
        g.oppStage = 0; g.oppPost = 0; g.oppScore = 0;
        g.oppNext = g.day + 20 + r().n(20);
    } else if (g.oppStage > 0 && g.oppStage < 5) g.oppNext = g.day + 30 + r().n(25);   // he has followed you here
    g.oppPost++;
}

void Sim::nemesisDawn() {
    if (training() || g.internal || g.illegal || g.scenario || g.oppName.empty() || g.oppStage >= 5) return;
    if (g.oppNext < 0 || g.day < g.oppNext || !g.decisions.empty()) return;
    std::string nm = g.oppName;
    g.oppNext = g.day + 40 + r().n(35);
    if (g.oppStage == 0) {
        g.oppStage = 1;
        nemesisLog("First seen at a reception: " + g.oppLook + ". Introduced as a liaison officer from the American Embassy. Asked who you worked for, twice.");
        alert("At a reception last night an American introduced himself as " + nm + ", 'liaison'. " + std::string(1, (char)toupper(g.oppLook[0])) + g.oppLook.substr(1)
              + ". He asked who you really worked for and laughed before you could answer. You will see him again: his file is on the Surveillance screen.");
        moment(MO_OTHER, "First met " + nm + ", the opposite number");
        return;
    }
    if (g.oppStage == 1) {
        g.oppStage = 2;
        addDecision(DK_OPPO, 1, "A card at the gate",
                    "The gatekeeper hands you an envelope. Inside is a picture postcard of the city and, in a neat hand: 'Welcome. We shall be seeing a lot of each other. " + nm + ".'\n\n"
                    "He wants you to know that he knows who you are. The question is what you want him to know about you.",
                    {"Ignore it", "Send a card back, in kind", "Send it to Line KR and ask Centre for his file"});
        decisionWhys({"Tells him nothing at all. He learns that you do not rise to bait.",
                      "A professional courtesy. He learns that you are confident, and he may underrate you, or he may take more interest.",
                      "Costs an evening of paperwork. Centre's file may tell you how he works, which is worth more than any card."});
        return;
    }
    if (g.oppStage == 2) {
        Person* t = nullptr;
        for (auto& p : g.persons) if (p.live() && p.handler == 0 && (p.stage == AGENT || p.stage == DEVELOPING) && !controlled(p) && (!t || p.stage > t->stage)) t = &p;
        g.oppStage = 3;
        if (!t) { nemesisLog("Seen lunching with a junior official of the Foreign Ministry. Nobody of yours."); return; }
        addDecision(DK_OPPO, 2 + 100 * t->id, "He goes after one of yours",
                    t->label() + " mentions, without being asked, that a friendly American called " + nm + " bought him lunch last week and asked about 'the Russians you know'.\n\n"
                    "Either it is a coincidence, or " + nm + " has worked out who you are cultivating, and is trying to take him from you.",
                    {"Warn " + t->label() + " off him, gently", "Use it: feed the American something false through " + t->label(), "Drop " + t->label() + " before he is turned"});
        decisionWhys({"Safest for the case. " + t->label() + " is frightened a little, and the American learns he has been noticed.",
                      "A deception: if it works, " + nm + " wastes months on it, and you have won a round. If he sees through it, " + t->label() + " is known to them.",
                      "Nothing more can be lost through him. Nor can anything more be gained."});
        return;
    }
    if (g.oppStage == 3) {
        g.oppStage = 4;
        addDecision(DK_OPPO, 3, "The offer",
                    "A national day reception. " + nm + " finds you by the window, away from the others, and says quietly: 'You are better than the people you work for. "
                    "If you ever want a different life, a phone call is all it takes. Name your price.'\n\nThen he smiles, raises his glass to somebody across the room, and walks away.",
                    {"Report it to the Rezident tonight, word for word", "Say nothing to anybody", "Report it, and ask Centre's leave to string him along"});
        decisionWhys({"What the rules require. It is on your file that he tried, and that you reported it: that protects you later.",
                      "Nothing on paper. But if Line KR's people saw you talking by the window, an unreported pitch is the worst thing on a file.",
                      "A dangerous game: pretend interest and learn what he wants. If you play it well, you learn how they recruit. If not, Line KR will wonder whose side you are on."});
        if (g.oppPost < 2) g.oppNext = g.day + 300 + r().n(120);     // the last round comes later, very likely somewhere else
        return;
    }
    if (g.oppStage == 4) {
        g.oppStage = 5;
        int sc = g.oppScore;
        addDecision(DK_OPPO, 4, "The last round: " + nm,
                    std::string(g.oppPost >= 2 ? "He is here too. " : "") + nm + " has a new title at the American Embassy, and Centre has noticed him at last. "
                    "Your file on him is the best there is: " + fstr("%d entries", (int)g.oppFile.size()) + ", and Centre asks what you propose.\n\n"
                    + (sc >= 2 ? "You have had the better of him so far, and he knows it." : sc <= -1 ? "He has had the better of you so far, and you both know it." : "It has been even between you so far.")
                    + nemesisMemory(),
                    {"Expose him: his name and photograph to a friendly journalist", "Try to recruit him. You know his file better than his own service does", "Leave him be. A known opponent is better than an unknown one"});
        decisionWhys({fstr("If it works he goes home in disgrace. The more rounds you have won, the better your chances (%+d so far).", sc),
                      "The longest of long shots, and the greatest prize there is. If he refuses, he will make your life very hard.",
                      "Nothing gained, nothing risked. He stays, and so does the game."});
    }
}

/** Between the rounds he is simply there, across the room. */
void Sim::nemesisAtFunction() {
    if (training() || g.scenario || g.oppName.empty() || g.oppStage < 1 || g.oppStage >= 5 || !pct(12)) return;
    static const char* const SEEN[] = {"%s was there, across the room. He raised his glass to you.",
                                       "%s was talking to the man you had come to meet. He left as you arrived.",
                                       "%s asked after your health, in front of the Ambassador.",
                                       "%s was there with a camera, photographing the guests, and you among them."};
    int k = r().n(4);
    say("  " + fstr(SEEN[k], g.oppName.c_str()));
    if (k == 3) heat(1);
    if (pct(40)) nemesisLog(fstr(SEEN[k], "He") + " (a reception)");
}

/** What has passed between you, as he will remember it. */
std::string Sim::nemesisMemory() const {
    auto has = [&](const char* t) { for (auto& l : g.oppFile) if (l.find(t) != std::string::npos) return true; return false; };
    std::string m;
    if (has("You sent one back, in kind")) m += " He still has your postcard, they say, on his desk.";
    if (has("He took it: months wasted")) m += " He has not forgiven you the ministry reorganisation that never happened.";
    if (has("He saw through it")) m += " He still tells the story of your false papers at dinner parties.";
    if (has("Learned how they pay")) m += " You know how he pays his people and where he meets them. He knows you know.";
    if (has("Line KR found out")) m += " Line KR has not forgotten the conversation by the window that you never reported.";
    if (has("Reported the same night")) m += " Centre knows you reported his offer the same night: that counts in your favour now.";
    if (has("Dropped ")) m += " You gave up a contact rather than let him have one.";
    return m;
}

void Sim::nemesisDecide(const Decision& d, int option) {
    std::string nm = g.oppName;
    int stage = d.ref % 100;
    if (stage == 1) {
        if (option == 0) nemesisLog("Sent a welcome card. No reply was made.");
        else if (option == 1) { g.oppScore++; heat(2); nemesisLog("Sent a welcome card. You sent one back, in kind. He was seen to laugh at it."); }
        else {
            g.paperwork += 1.5f; g.standCentre = clampf(g.standCentre + 1, 0, 100); g.oppScore++;
            nemesisLog("Centre's file: CIA, counterintelligence staff. Previously Vienna and Helsinki. Recruited a Soviet trade official in 1966. Patient, social, works through third parties.");
            cable("Centre", "Your opposite number", "The man who calls himself " + nm + " is known to us. Counterintelligence, patient, works through third parties: he goes for the people around an officer before the officer himself. Watch your contacts.\n\nCENTRE");
        }
        return;
    }
    if (stage == 2) {
        Person* t = person(d.ref / 100);
        if (!t) return;
        if (option == 0) { t->stress = clampf(t->stress + 8, 0, 100); nemesisLog(t->label() + " was warned off him. He has not been seen with " + t->label() + " since."); }
        else if (option == 1) {
            if (pct(55 + g.you.tradecraft * 0.15f)) { g.oppScore += 2; t->commitment = clampf(t->commitment + 5, 0, 100); nemesisLog("Fed false material through " + t->label() + ". He took it: months wasted on a ministry reorganisation that will never happen.");
                alert("The deception worked. " + nm + " has spent the month on nothing, and " + t->label() + " enjoyed every minute of it."); }
            else { g.oppScore--; t->knownAdv = true; heat(5); nemesisLog("Tried to feed him false material through " + t->label() + ". He saw through it."); alert(nm + " saw through it. " + t->label() + " is known to them now."); }
        } else { t->stage = BROKEN; nemesisLog("Dropped " + t->label() + " rather than lose him to " + nm + "."); file(*t, "Contact broken: the Americans had found him."); }
        return;
    }
    if (stage == 3) {
        if (option == 0) { g.standRez = clampf(g.standRez + 2, 0, 100); nemesisLog("Made a pitch at a reception. Reported the same night."); }
        else if (option == 1) {
            if (pct(35)) { g.standRez = clampf(g.standRez - 8, 0, 100); nemesisLog("Made a pitch. You did not report it, and Line KR found out."); cable("Line KR", "An unreported conversation", "You were seen talking with the American by a window for some minutes, and you reported nothing. Explain.\n\nLINE KR"); }
            else { g.oppScore++; nemesisLog("Made a pitch. Nothing was reported. He thinks you may be open to it."); }
        } else {
            if (pct(45 + g.you.tradecraft * 0.2f)) { g.oppScore += 2; g.standCentre = clampf(g.standCentre + 4, 0, 100); nemesisLog("Played along on Centre's orders for three meetings. Learned how they pay, and where they meet.");
                alert("Three careful meetings with " + nm + ", every word reported to Centre. You know how the Americans pay their people now, and where they meet them."); }
            else { g.oppScore--; heat(6); g.standCentre = clampf(g.standCentre - 3, 0, 100); nemesisLog("Tried to play him. He broke it off after one meeting, smiling."); alert(nm + " broke it off after one meeting. He was playing you, too."); }
        }
        return;
    }
    // the last round
    int sc = g.oppScore;
    bool trusted = nemesisMemory().find("reported his offer") != std::string::npos;
    if (option == 0) {
        if (pct(35 + sc * 12 + (trusted ? 10 : 0))) { g.standCentre = clampf(g.standCentre + 8, 0, 100); g.standRez = clampf(g.standRez + 4, 0, 100);
            nemesisLog("EXPOSED. His photograph was in the papers; he was sent home within the week.");
            g.echoes.push_back("AMERICAN DIPLOMAT NAMED AS SPY\n" + nm + ", a member of the American Embassy, has been named in this newspaper as an intelligence officer. The Embassy said he was returning home 'for family reasons'.");
            g.echoDays.push_back(g.day + 2);
            alert(nm + "'s photograph is in tomorrow's papers. He will be gone within the week. At a farewell reception you are not invited to, he is said to have mentioned you by name, not unkindly.");
            moment(MO_OTHER, "Won the last round against " + nm); }
        else { heat(8); nemesisLog("Tried to expose him. The story never ran; somebody warned the editor."); alert("The story never ran. Somebody warned the editor, and " + nm + " sent you a postcard: 'Nice try.'"); moment(MO_OTHER, "Lost the last round against " + nm); }
    } else if (option == 1) {
        if (pct(6 + std::max(0, sc) * 5)) {
            Person np = makePerson(SECURITY, 0);
            np.name = nm; np.job = "officer of the American intelligence service"; np.employer = "American Embassy";
            np.stage = DEVELOPING; np.rapport = 40; np.commitment = 45; np.firstDay = g.day;
            np.tru[A_ACCESS] = np.app[A_ACCESS] = 90;
            g.persons.push_back(np);
            g.standCentre = clampf(g.standCentre + 12, 0, 100);
            nemesisLog("He listened. Then he asked how much. He is in your contacts now, as a man in development.");
            alert(nm + " listened for an hour and then asked, very quietly, how much. He is on the Contacts screen. Be very, very careful.");
            moment(MO_OTHER, "The opposite number listened: " + nm);
        } else { heat(14); g.standRez = clampf(g.standRez - 5, 0, 100); nemesisLog("Tried to recruit him. He laughed, and reported it."); alert(nm + " laughed, and reported it. Expect the teams behind you to double."); moment(MO_OTHER, "Lost the last round against " + nm); }
    } else { g.standRez = clampf(g.standRez + 1, 0, 100); nemesisLog("Left him be. The game goes on, without a winner."); }
}

// ============================================================================ an agent's own story
namespace {
struct ArcOpt { const char* t; const char* why; float rap, com, str, acc; int cost; float risk; const char* good; const char* bad; };
struct Arc { const char* label; const char* text; ArcOpt o[3]; };
const Arc WANT[5] = {
    {"promotion", "%s has been put up for promotion to head of his section. It would double what he can see. It also means an interview with the security officer.",
     {{"Coach him for the interview", "More access if it works. A man coached too hard can sound rehearsed.", 5, 5, 8, 15, 0, 20, "He was promoted. He can see twice as much now.", "He was too well prepared. The security officer noticed."},
      {"Tell him to stay where he is", "Nothing changes and nothing is risked. He will resent it.", -10, -3, 0, 0, 0, 0, "He stays where he is, sulking.", ""},
      {"Say nothing and let him decide", "His choice, his nerves. He may well be promoted anyway.", 0, 0, 5, 8, 0, 12, "He went for it alone, and got it.", "He went for it alone, and the interview went badly."}}},
    {"his son's university place", "%s's son failed the entrance examination for the university. He asks, not quite looking at you, whether 'your friends' could help.",
     {{"Arrange it through Centre's contacts", "A favour like this binds a man for years. Arranged clumsily, people ask how.", 10, 15, -5, 0, 10, 10, "The boy has his place. His father will not forget it.", "The place was arranged too obviously, and the boy's tutor talks."},
      {"Refuse, kindly", "Safe. He will understand, and he will remember.", -6, -2, 0, 0, 0, 0, "He nods, and changes the subject.", ""},
      {"Promise to help, later", "Costs nothing now. If he sees you never meant it, he never trusts you again.", 0, 5, 0, 0, 0, 30, "He waits, and you hear no more of it.", "He realised you never meant it."}}},
    {"money for a debt", "%s has lost money at cards, to the wrong people, and they want it back by the end of the month.",
     {{"Pay the debt", "Money is a hold. A man who owes you is a man who comes to meetings.", 5, 15, -15, 0, 20, 5, "The debt is paid. He brought more than usual to the next meeting.", "The men he owed asked where the money came from."},
      {"Lend it against a signed receipt", "The receipt is a stronger hold than the money. He knows exactly what it means.", -5, 20, -10, 0, 20, 10, "He signed. He did not like signing.", "His wife found the receipt."},
      {"Refuse", "Saves the money. A desperate man borrows elsewhere, and people notice where.", -8, -5, 15, 0, 0, 25, "He found the money somewhere else.", "He borrowed elsewhere, and people are asking where his money comes from."}}},
    {"to matter", "%s complains that nobody reads what he brings: 'Does anybody in Moscow even look at it?'",
     {{"Show him a letter of thanks from Centre", "Recognition costs nothing and works on most people better than money.", 12, 10, -5, 0, 0, 0, "He read the letter three times and gave it back to you, as he must.", ""},
      {"Give him a decoration, in secret", "He can never wear it. He will never forget it.", 10, 20, -5, 0, 0, 0, "A Soviet decoration, shown to him in a hotel room. He was close to tears.", ""},
      {"Tell him to be patient", "Free, and true. It is not what he wanted to hear.", -6, 0, 3, 0, 0, 0, "He says he will be patient. He does not look it.", ""}}},
    {"a new life with a woman at his office", "%s wants to leave his wife for a woman at his office. He asks what you think.",
     {{"Advise against it: a divorce draws attention", "Keeps his life quiet. He may not thank you for it.", -5, 0, 5, 0, 0, 0, "He stays at home, for now.", ""},
      {"Help him: a deposit on a flat", "He will be happier and closer to you. Flats are noticed, and so is money.", 10, 10, -10, 0, 15, 15, "He has his flat, and he sends you his thanks through the drop.", "Her brother is a policeman, and curious about the flat."},
      {"Find out who she is first", "She may be useful, or she may be a danger. Questions are noticed, too.", 0, 0, 0, 5, 0, 10, "She is a typist in the cipher section. Interesting.", "She noticed somebody was asking about her."}}}};
const Arc FEAR[4] = {
    {"his wife finding out", "%s's wife has found money in his coat that he cannot account for.",
     {{"Give him a cover story: a win on the lottery", "Usually works, if he can tell it well.", 5, 0, -15, 0, 0, 15, "She believes it. He bought her a coat.", "She checked the lottery results."},
      {"Lie low: fewer meetings for a while", "The pressure comes off. So does the flow of material.", 0, -3, -20, 0, 0, 0, "Meetings every few weeks more, until it blows over.", ""},
      {"Tell him to deal with it himself", "His problem. A frightened man makes mistakes.", -8, 0, 15, 0, 0, 25, "He dealt with it.", "He dealt with it badly: she is asking questions."}}},
    {"prison", "A colleague of %s's has been arrested for selling secrets, to somebody else. He is terrified.",
     {{"Reassure him, and raise his pay", "Money is reassuring. It is also a reminder of what he is doing.", 5, 5, -15, 0, 10, 0, "He calmed down.", ""},
      {"Lie low: fewer meetings for a while", "Takes the pressure off while the investigation runs.", 0, -3, -20, 0, 0, 0, "He breathes again.", ""},
      {"Press on: you need the material now", "The material keeps coming. A terrified man makes mistakes at work.", -5, 0, 15, 0, 0, 25, "He kept his nerve.", "He made mistakes at work, and his superior noticed."}}},
    {"his superior", "%s's superior has started asking who copies files after hours.",
     {{"Change his method: no more copying after hours", "Safer, and slower. He will see less.", 0, 0, -10, -8, 0, 5, "He works only in the daytime now.", "He was seen anyway."},
      {"Lie low: fewer meetings for a while", "Lets it blow over. Centre will ask why the material has dried up.", 0, -3, -15, 0, 0, 0, "He stops for a while.", ""},
      {"Press on, more carefully", "The material keeps coming, for as long as his luck holds.", 0, 0, 10, 0, 0, 30, "His luck held.", "His superior has put a note on his file."}}},
    {"being dropped by you", "%s thinks you are losing interest in him. He asks whether he is still 'any use'.",
     {{"Meet him more often for a while", "Reassures him. More meetings are more chances for the watchers.", 10, 10, -5, 0, 0, 10, "He seems himself again.", "One of the extra meetings was watched."},
      {"A bonus, and a word of praise", "Money and recognition. Most people need both.", 8, 10, -5, 0, 10, 0, "He spent the bonus on his children.", ""},
      {"Tell him the truth: his access matters, not him", "Honest. It does not make him like you.", -12, 0, 8, 0, 0, 0, "He took it badly, but he took it.", ""}}}};
const Arc CONSCIENCE = {"his conscience", "%s says he cannot go on. What he does is betrayal, and he cannot sleep.",
    {{"Remind him of the receipts he signed", "Fear works, for a while. A man who hates you can go to the police.", -20, 15, 10, 0, 0, 25, "He will go on. He no longer looks you in the eye.", "He stopped coming, and he has been seen near the police headquarters."},
     {"Appeal to what he believes in", "If he believes in anything, this is the strongest hold there is. If he does not, it rings hollow.", 10, 15, -10, 0, 0, 0, "", ""},
     {"Let him go: a final payment and a handshake", "You lose the agent, honourably. He will never betray you, and nor will his file.", 10, 0, -30, 0, 20, 0, "He left with tears in his eyes and an envelope in his coat.", ""}}};
}

/** Did you once do something real for him? (His file remembers.) */
bool Sim::arcKindness(const Person& p) const {
    for (auto& l : p.file)
        for (const char* t : {"The boy has his place", "close to tears", "read the letter three times", "He has his flat", "The debt is paid", "He was promoted"})
            if (l.find(t) != std::string::npos) return true;
    return false;
}

void Sim::arcDawn() {
    if (training() || g.internal || g.scenario || !g.decisions.empty()) return;
    for (auto& p : g.persons) {
        if (p.stage != AGENT || p.handler != 0 || controlled(p)) continue;
        if (p.want < 0) {
            p.want = r().n(5); p.fear = r().n(4); p.arcBeat = 0; p.arcNext = g.day + 30 + r().n(40);
            file(p, std::string("What he wants: ") + WANT[p.want].label + ". What he fears: " + FEAR[p.fear].label + ".");
            continue;
        }
        if (p.arcBeat >= 3 || p.arcNext < 0 || g.day < p.arcNext) continue;
        const Arc& a = p.arcBeat == 0 ? WANT[p.want] : p.arcBeat == 1 ? FEAR[p.fear] : CONSCIENCE;
        p.arcBeat++;
        p.arcNext = g.day + 45 + r().n(45);
        std::string title = p.arcBeat == 1 ? "What " + p.label() + " wants" : p.arcBeat == 2 ? "What " + p.label() + " fears" : p.label() + "'s conscience";
        std::string text = fstr(a.text, p.label().c_str());
        if (p.arcBeat == 3) {                        // his conscience remembers what you did for him, or did not
            text += std::string(" It began, he says, with ") + WANT[p.want].label + ".";
            if (arcKindness(p)) text += " He has not forgotten what you did for him then.";
        }
        addDecision(DK_ARC, p.id * 10 + p.arcBeat, title, text, {a.o[0].t, a.o[1].t, a.o[2].t});
        decisionWhys({a.o[0].why, a.o[1].why, a.o[2].why});
        return;                      // one at a time
    }
}

void Sim::arcDecide(const Decision& d, int option) {
    Person* p = person(d.ref / 10);
    if (!p || !p->live()) return;
    int beat = d.ref % 10;
    const Arc& a = beat == 1 ? WANT[std::max(0, std::min(4, p->want))] : beat == 2 ? FEAR[std::max(0, std::min(3, p->fear))] : CONSCIENCE;
    const ArcOpt& o = a.o[std::max(0, std::min(2, option))];
    if (o.cost > 0) { int amt = std::min(g.funds, P(o.cost)); if (amt > 0) money(-amt, "Operational expenses, " + p->label()); }
    p->rapport = clampf(p->rapport + o.rap, 0, 100);
    p->commitment = clampf(p->commitment + o.com, 0, 100);
    p->stress = clampf(p->stress + o.str, 0, 100);
    if (o.acc != 0) { p->tru[A_ACCESS] = clampf(p->tru[A_ACCESS] + o.acc, 0, 100); p->app[A_ACCESS] = clampf(p->app[A_ACCESS] + o.acc, 0, 100); }
    if (std::string(o.t).rfind("Lie low", 0) == 0) p->meetEvery = std::min(60, p->meetEvery + 14);
    std::string out;
    if (beat == 3 && option == 1) {                  // belief: it works on a believer, or on a man you once helped
        bool believer = p->tru[A_IDEO] >= 50, kind = arcKindness(*p);
        if (!believer && !kind) { p->rapport = clampf(p->rapport - 20, 0, 100); p->commitment = clampf(p->commitment - 15, 0, 100); }
        out = believer ? "He listened, and nodded, and went on. For him it was never about the money."
            : kind ? "You reminded him who stood by him when it mattered. He went on, for you if not for the cause."
                   : "It rang hollow, and he knew it. He will go on, for now, for the money.";
    } else if (beat == 3 && option == 2) {
        p->stage = TERMINATED;
        g.standRez = clampf(g.standRez + 1, 0, 100);
        out = o.good;
    } else if (o.risk > 0 && pct(o.risk)) {
        p->suspicion = clampf(p->suspicion + 20, 0, 100);
        p->stress = clampf(p->stress + 10, 0, 100);
        out = o.bad;
    } else {
        out = o.good;
        if (beat == 1 && p->want == 4 && option == 2) {        // the woman at his office: a cipher typist, and a contact of yours now
            Person np = makePerson(p->sector, 0);
            for (int k = 0; k < 30 && !np.female; k++) np.name = personName(false, np.female);
            np.job = "typist in the cipher section"; np.employer = p->employer;
            np.stage = SPOTTED; np.firstDay = g.day;
            g.persons.push_back(np);
            Person& q = g.persons.back();
            p = person(d.ref / 10);
            file(q, "Found through " + (p ? p->label() : std::string("an agent")) + ": the woman at his office.");
            out += " She is on the Contacts screen.";
        }
    }
    if (!out.empty()) { alert(p->label() + ": " + out); file(*p, out); }
}

// ============================================================================ the Rezident's note on your day
/** A few lines at the foot of the daily report: what went well, what went badly. Nothing said yesterday is said again today. */
void Sim::rezNote() {
    if (training() || g.internal || !rep) return;
    std::vector<std::string> good, bad;
    auto said = [&](const std::string& t) {           // in yesterday's note already?
        auto it = g.reports.find(g.day - 1);
        if (it == g.reports.end()) return false;
        for (auto& l : it->second) if (l.find(t) != std::string::npos) return true;
        return false;
    };
    for (auto& l : g.sdrLog) {
        if (l.day != g.day) continue;
        const char* blk = l.block == 0 ? "morning" : l.block == 1 ? "afternoon" : "evening";
        bool shortCheck = l.route.find("short check") != std::string::npos;
        bool hot = l.act == OTYPE_LABEL[O_MEET_CLAN] || l.act == OTYPE_LABEL[O_LOAD_DROP] || l.act == OTYPE_LABEL[O_UNLOAD_DROP] || l.act == OTYPE_LABEL[O_LINE_N];
        Site* rt = nullptr;
        if (l.block > 0) { Order pr = order(g.day, l.block - 1); if (pr.type == O_SDR) rt = site(pr.route); }
        if (l.signs == 2 && l.abort) good.push_back(fstr("You saw them in the %s and broke off. The act waits; the agent and the site are safe.", blk));
        else if (l.signs == 2) bad.push_back(fstr("You saw them in the %s and went on. That is how agents are lost.", blk));
        else if (hot && shortCheck) bad.push_back(fstr("No detection route before the %s act. You could not have known if they were there.", blk));
        else if (hot && rt && rt->exposure > 45) bad.push_back("Your route was worn: " + rt->name + ". Use another, or find a new one.");
        else if (hot && l.signs == 0) good.push_back(fstr("A clean approach in the %s, with a route before it.", blk));
    }
    for (size_t i = 0; i < g.echoDays.size() && i < g.echoes.size(); i++)
        if (g.echoDays[i] == g.day) good.push_back("Today's papers: \"" + g.echoes[i].substr(0, g.echoes[i].find('\n')) + "\". You know why.");
    if (g.fatigue > 75 && !said("close to exhaustion")) bad.push_back(fstr("You are close to exhaustion (%d). Rest a block or two.", (int)g.fatigue));
    if (g.paperwork > 8 && !said("in arrears")) bad.push_back(fstr("%.0f hours of reports in arrears. Centre reads your paper first.", g.paperwork));
    if (!gradeLines.empty()) good.push_back("Material graded this morning: Centre's verdict is in the cables.");
    bool worked = false;
    for (int b = 0; b < 3; b++) { int t = order(g.day, b).type; if (t != O_COVER && t != O_REST) worked = true; }
    if (!worked && !dayOff(g.day) && good.empty() && bad.empty() && g.day > g.postStart + 3 && !said("Only cover work"))
        bad.push_back("Only cover work today. Safe, but contacts come from functions and sites from scouting.");
    if (good.empty() && bad.empty()) return;
    say("");
    say("THE REZIDENT'S NOTE");
    for (auto& s : good) say("  + " + s);
    for (auto& s : bad) say("  - " + s);
}

// ============================================================================ what next?
/** The three things most worth doing now, each with a short reason. */
std::vector<Sim::Advice> Sim::advice() {
    std::vector<Advice> v;
    if (g.phase != PH_PLAY || g.internal) return v;
    auto add = [&](int tab, const std::string& t, const std::string& why, int act = AV_NONE, int d = -1, int b = -1) {
        if (v.size() >= 3) return;
        for (auto& x : v) if (x.text == t) return;
        Advice a; a.tab = tab; a.text = t; a.why = why; a.act = act; a.d = d; a.b = b;
        v.push_back(a);
    };
    bool funcBooked = false, scoutBooked = false, restBooked = false;
    for (int d = g.day; d <= g.day + 7; d++) for (int b = 0; b < 3; b++) if (isSet(d, b)) {
        int t = order(d, b).type;
        funcBooked |= t == O_FUNCTION; scoutBooked |= t == O_SCOUT && order(d, b).siteType == ST_MEET; restBooked |= t == O_REST && d <= g.day + 1;
    }
    for (auto& t : todo()) if (t.level == 2) add(t.tab, t.text, "It is due today.");
    if (!g.decisions.empty()) add(TD_PLAN, "Answer the decision that is waiting.", "Nothing moves until you do.");
    if (g.standRez < 25 && !training())             // the boss is losing patience: say so first, with the cure
        add(TD_PLAN, g.paperwork > 3 ? fstr("Your boss is losing patience: write up the %.0f hours of reports you owe.", g.paperwork) : std::string("Your boss is losing patience: rest, and bring in material."),
            fstr("His opinion of you is %d of 100. Below 6 he asks Centre to recall you. Reports on time and a rested officer win it back.", (int)g.standRez), g.paperwork > 3 ? AV_PAPER : AV_REST);
    if (g.krEst >= 60) add(TD_PLAN, "Lie low for a week: only safe, ordinary work.", fstr("The other side's interest in you is high (%d). A quiet week brings it down.", (int)g.krEst), AV_LIELOW);
    if (g.fatigue > 60 && !restBooked) add(TD_PLAN, "Rest for an afternoon.", fstr("Fatigue %d. A tired officer misses the people following him.", (int)g.fatigue), AV_REST);
    for (int d = g.day; d < g.day + 7 && v.size() < 3; d++) {
        bool found = false;
        for (int b = 1; b < 3 && !found; b++) {
            int t = order(d, b).type;
            bool hot = t == O_MEET_CLAN || t == O_LOAD_DROP || t == O_UNLOAD_DROP || t == O_LINE_N;
            if (hot && order(d, b - 1).type != O_SDR) {
                add(TD_PLAN, "Check for a tail (SDR) before " + describe(order(d, b)) + " (" + fmtShort(d) + ").", "Otherwise you cannot know whether you were followed.", isSet(d, b - 1) ? AV_NONE : AV_ROUTE, d, b - 1);
                found = true;
            }
        }
        if (found) break;
    }
    bool paperBooked = false;
    for (int d = g.day; d <= g.day + 2; d++) for (int b = 0; b < 3; b++) if (isSet(d, b) && order(d, b).type == O_OFFICE) paperBooked = true;
    if (g.paperwork > 7 && !paperBooked) add(TD_PLAN, fstr("Write up your reports: %.0f hours owed.", g.paperwork), "Unwritten reports count against you.", AV_PAPER);
    int dev = 0, agents = 0; Person* readyP = nullptr;
    for (auto& p : g.persons) {
        if (p.handler != 0 || !p.live()) continue;
        if (p.stage == AGENT) agents++;
        if (p.stage == DEVELOPING || p.stage == SPOTTED) { dev++; if (p.stage == DEVELOPING && p.rapport >= 60 && p.sanction != 3 && !readyP) readyP = &p; }
    }
    int meetSites = 0, uncased = 0;
    for (auto& s : g.sites) if (!s.retired) { meetSites += s.type == ST_MEET; uncased += s.casing == 0; }
    if (readyP) add(TD_PEOPLE, "Is " + readyP->label() + " ready to be recruited? Look at his file.", "He trusts you now. A contact kept waiting cools.");
    if (dev < 2 && agents < 3 && !funcBooked) add(TD_PLAN, "Go to a reception to meet new people.", "Every agent starts as someone you met at a reception.", AV_FUNCTION);
    if (meetSites < 2 && !scoutBooked) add(TD_PLAN, "Find a meeting place.", "You cannot meet anyone in secret without one.", AV_SCOUT);
    if (uncased > 0) add(TD_SITES, uncased == 1 ? std::string("Re-check the place you have never walked (casing).") : fstr("Re-check your places: %d never walked (casing).", uncased), "Until you have walked a place, you cannot tell whether it is watched.", AV_CASE);
    if (g.goalKind >= 0) {
        int now = goalNow();
        bool met = g.goalKind == 3 ? now <= g.goalN : g.goalKind == 4 ? now == 0 : now >= g.goalN;
        (void)met;                                // (shown on its own, above the advice, with its progress)
    }
    int empty = 0;
    for (int d = g.day + 1; d <= g.day + 7; d++) if (!dayOff(d)) for (int b = 1; b < 3; b++) empty += !isSet(d, b);
    if (empty >= 4) add(TD_PLAN, "Plan the coming week.", "Fills the empty days with a sound week's work. Nothing you ordered is changed.", AV_PLANWEEK);
    if (v.empty()) add(TD_PLAN, "Nothing presses. Play on to the next moment.", "Quiet days are when the groundwork gets done.");
    return v;
}
