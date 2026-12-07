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
}

// ============================================================================ the answers
void Sim::engageDecide(const Decision& d, int option) {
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
