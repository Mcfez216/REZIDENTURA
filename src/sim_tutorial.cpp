// sim_tutorial.cpp - the training course: Moscow, June 1968.
//
// Before a new officer is sent abroad he spends some weeks on practical exercises in the city. The
// training brigade of the Seventh Directorate plays the adversary's watchers; retired officers play the
// contacts. Nothing here counts against you, and - unlike anywhere else in the game - after each exercise
// the instructor tells you what was REALLY going on. That is the point of the course.
//
// The course is a list of lessons. Each morning the instructor sets one (tutorialIssue), each night he
// marks it (tutorialNight). A lesson not done is simply set again.
#include "sim.h"

enum { L_NONE, L_SCOUT, L_CASE, L_SITES, L_ROUTE, L_CONTACT, L_PREPARE, L_MEETING, L_DROP, L_EXAM, L_DONE };
static const char* LESSON[] = {"", "Finding a place", "Casing", "A dead drop and a signal", "The route", "A contact", "Before a meeting",
                               "The meeting", "The dead drop", "Passing-out test", ""};

static std::string up(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

void Sim::tutorialSetup() {
    g.tut = L_SCOUT; g.tutTries = 0; g.tutMarks = 0; g.tutMax = 0;
    g.tutA = g.tutB = g.tutMeet = g.tutDrop = g.tutSignal = g.tutRoll = -1;
    g.tutLog.clear(); g.tutText.clear();
    g.funds = 0;
    money(60, "Exercise allowance drawn from the bursar");
    g.film = 0; g.cameras = 0; g.containers = 2; g.pads = 0;
    Officer in;
    in.id = g.nextId++; in.role = ROLE_REZIDENT; in.rank = 3; in.name = officerName();
    g.officers.push_back(in);
    for (int i = 0; i < 2; i++) {
        Officer o;
        o.id = g.nextId++; o.role = ROLE_COLLEAGUE; o.rank = 0; o.name = officerName();
        o.a.tradecraft = rnd(28, 40); o.a.street = rnd(20, 40);
        g.officers.push_back(o);
    }
    cable("Instructor", "Course orders",
          "Trainee " + g.officer + ",\n\n"
          "WHAT THIS COURSE IS\n"
          "Nine short exercises over three weeks, in Moscow, treated as if it were a foreign city. The School plays your Embassy. "
          "A training team may follow you, as the real watchers will abroad. The people you meet are instructors playing parts.\n\n"
          "HOW EVERY DAY WORKS\n"
          "  1. Read today's exercise card (Planner, right-hand side; also pinned under the list of screens on the left).\n"
          "  2. Give your orders in the Planner: double-click a block (Morning, Afternoon or Evening), choose the activity, press OK.\n"
          "     The control to use next is outlined in flashing red, with an instruction beside it.\n"
          "  3. Press END DAY (top right). The day is played out.\n"
          "  4. Read the Daily report. My assessment is at the bottom of it. If you did not complete the exercise, it is set again.\n\n"
          "THE FIGURES ALONG THE TOP (hover over any of them for an explanation)\n"
          "  Funds: money for operations.   Fatigue: 0-100, how tired you are; keep it under 50.\n"
          "  Cover: how convincing you are as a diplomat. It drops if you neglect your official job (cover duties); low cover draws the watchers.\n"
          "  Reports: hours of paperwork you owe. Over 8 counts against you.\n"
          "  Rezident / Centre: what your chief and Moscow think of you. If your chief's opinion falls too low you are sent home.\n"
          "  Surveillance: how closely you are estimated to be watched.\n\n"
          "On the course my reports also show the actual values behind your estimates, so you can learn how far to trust them. "
          "On a real posting you will see only the estimates.\n\n"
          "To skip the course, use the button on the card.\n\n" + up(g.officers[0].title()));
    attention = false;
    tutorialIssue();
    dawn();
}

static std::string blockHint() {
    return "HOW TO GIVE AN ORDER\n  1. Open the Planner. Each row is a day (today is the top row); each day has a Morning, an Afternoon and an Evening block.\n"
           "  2. Double-click a block, choose the Activity, complete the fields and press OK.\n  3. Press End day (top right).\n"
           "The on-screen guide outlines each control in turn.";
}
static std::string card(const std::string& objective, const std::string& orders, const std::string& why, const std::string& terms = "") {
    return "OBJECTIVE\n  " + objective + "\n\nTODAY'S ORDERS\n" + orders + (why.empty() ? std::string() : "\n\nWHY IT MATTERS\n  " + why)
           + (terms.empty() ? std::string() : "\n\nKEY TERMS\n" + terms);
}

/** Set today's exercise: the card on the desk, and a cable. */
void Sim::tutorialIssue() {
    const Theatre& t = T();
    std::string s;
    Site* meet = site(g.tutMeet);
    switch (g.tut) {
        case L_SCOUT:
            s = card("Find a place where you could meet an agent.",
                     "  Afternoon:  Scout district for a new site or route.  District: " + std::string(t.district[4]) + ".  Looking for: Meeting site.",
                     "Everything you do with an agent happens somewhere: a meeting, a hand-over, a signal. A place used too often becomes a pattern the watchers can learn, "
                     "so a working officer is always finding new ones. A good meeting site is somewhere two strangers can sit together without anyone wondering why, "
                     "with approaches you can watch.",
                     "  Site: a place you use for spy work. There are four kinds: meeting site, dead drop, signal site and detection route.\n"
                     "  Meeting site: where you meet an agent face to face.\n"
                     "  District: an area of the city. Each one suits some kinds of site better than others (click it on the City map).\n"
                     "  Block: a third of a day (Morning, Afternoon or Evening). You give one order per block.") + "\n\n" + blockHint();
            break;
        case L_CASE:
            s = card("Examine yesterday's meeting site properly.",
                     "  Afternoon:  Case a site or walk a route (the meeting site you found yesterday).",
                     "Your first look at a place is an impression, and impressions are often a whole step wrong. If you think a site has good cover and it has not, you are noticed there; "
                     "if you think you can watch the approaches and you cannot, a team can wait there unseen. Casing costs an afternoon. Being wrong costs an agent.",
                     "  Casing: examining a site again, carefully, to judge it better. Up to three casings are useful.\n"
                     "  Natural cover: how ordinary it looks for you to be there. High cover (a busy cafe, a park, a station) means you attract\n"
                     "    little notice; low cover means a package hidden there is more likely to be found by someone else.\n"
                     "  View (of the approaches): how well you can see people arriving or waiting there, so you spot surveillance before you act.\n"
                     "  Both are shown as words: very low, low, moderate, high, very high. Moderate or better is usable; high is good.\n"
                     "  To see them: open the Sites screen and click the site. Hover over a column heading for a reminder.");
            break;
        case L_SITES:
            s = card("Complete an agent's set of places: somewhere to leave things, and somewhere to signal that they have been left.",
                     "  Morning:    Scout " + std::string(t.district[6]) + " for a Dead drop.\n  Afternoon:  Scout " + std::string(t.district[1]) + " for a Signal site.",
                     "A meeting is the most dangerous thing you do: two people in one place, and one photograph is enough. Drops and signals let an agent pass material without ever "
                     "being seen with you. The price is time and fatigue: two acts in a day tire you, and above 50 you start to miss things in the street.",
                     "  Dead drop: a hiding place (a loose brick, a hollow tree) where an agent leaves film or you leave money, so you never meet.\n"
                     "  Signal site: a place where a chalk mark or a drawing pin tells the other person 'the drop is loaded' or 'danger'.\n"
                     "  Fatigue (0 to 100, top bar): how tired you are. Every act adds to it; Rest and each night take it off. Keep it under 50.");
            break;
        case L_ROUTE:
            s = card("Check for surveillance before an operational act. You may be followed today.",
                     "  Afternoon:  Surveillance detection route (improvise).\n  Evening:    Case a site or walk a route (your dead drop).",
                     "Followed to a drop, you lose the drop; followed to a meeting, you lose the agent. A detection route gives anyone following you the chance to show himself first, "
                     "and it protects only the block immediately after it. On the evening order leave 'If surveillance is seen' at its default: break off if you are certain, "
                     "continue if you are not. An officer who aborts at every shadow never does any work.",
                     "  Surveillance: the other side's watchers (teams on foot and in cars) following you to see where you go and whom you meet.\n"
                     "  Surveillance detection route (SDR): a long walk through the city, planned so that anyone following you has to show himself.\n"
                     "  Operational act: anything that would expose an agent if watched (a meeting, emptying a drop, reading a signal).\n"
                     "  Break off (abort): if you see surveillance, you do not go to the site. It costs a day; being watched costs the agent.");
            break;
        case L_CONTACT: {
            Person* a = person(g.tutA);
            s = card("Have a first, open meeting with a new contact: " + (a ? a->name : std::string("a contact")) + " (on the Contacts screen; you 'met' at a reception).",
                     "  Afternoon:  Overt social meeting with him. Lunch costs four roubles of your allowance.",
                     "Recruitment is a slow walk, not a leap. An open lunch costs little and risks nothing, and it is how you learn what a man can reach, what he wants and how far "
                     "he can be trusted. Ask too early and he refuses, and may report you. Afterwards read his file: the bars under ASSESSMENT show your estimate and how unsure you still are.",
                     "  Contact: someone you know but who is not working for you. An agent is someone who is.\n"
                     "  Overt social meeting: an ordinary lunch or drink in the open, which any diplomat might have.\n"
                     "  Assessment: your estimate of his qualities (access to secrets, motive, reliability ...), each on a scale of 0 to 100.\n"
                     "    The pale band around each bar is how unsure you are; it narrows each time you meet him.");
            s = gx(a, s);
            break;
        }
        case L_PREPARE: {
            Person* b = person(g.tutB);
            s = card("Prepare tomorrow's meeting with an agent you have taken over, codename " + (b ? b->codename : std::string("?")) + ". He photographs documents with a Minox and is owed his month's pay.",
                     "  1. Material screen: press 'Requisition film'.\n"
                     "  2. Planner, TOMORROW EVENING (in red, marked MEET*, at " + (meet ? meet->name : std::string("your meeting site")) + "): set Money to what he is owed and tick 'Give instruction'.\n"
                     "  3. Tomorrow afternoon: Surveillance detection route.\n"
                     "  4. This afternoon: Rezidentura: paperwork.",
                     "An agent risks prison every time he photographs a document. What keeps him going is that you are reliable: the film he needs, the money he is owed, a route that "
                     "keeps him safe. The meeting is short and happens only on the agreed evening, so all of it is arranged before you go.",
                     "  Codename: the cover name used for an agent in cables, so his real name never appears.\n"
                     "  Minox: a small camera for photographing documents. Each film is one cassette; without film he produces nothing.\n"
                     "  MEET*: a block in red marked MEET* is a meeting already agreed with the agent. Double-click it to set what you bring.\n"
                     "  Paperwork (Reports, top bar): hours of reports you owe. Over 8 hours counts against you; a block of paperwork clears it.");
            s = gx(b, s);
            break;
        }
        case L_MEETING: {
            Person* b = person(g.tutB);
            s = card("Meet " + (b ? b->codename : std::string("your agent")) + " tonight.",
                     "  Afternoon:  Surveillance detection route (if it is not already in the Planner).\n  Evening:    the meeting (already in the Planner, marked MEET*).",
                     "The meeting is where you learn how he is: frightened, careless, greedy, ill. Read the report for that as much as for what he brought. His film starts a chain "
                     "(the lab, the pouch, Centre's grade weeks later), and the grade is the only proof that he is worth the risk he runs.",
                     "  Material: what an agent hands over (film, a spoken report or a tape). It goes through the lab, then the diplomatic pouch to Moscow.\n"
                     "  Pouch: the sealed diplomatic bag that leaves once a week (Thursday). Material misses it if it is not ready.\n"
                     "  Grade: Centre's mark for the material, from 'of no value' to 'of great value', three to five weeks later.");
            break;
        }
        case L_DROP: {
            Person* b = person(g.tutB);
            Site* d = site(g.tutDrop); Site* sg = site(g.tutSignal);
            s = card((b ? b->codename : std::string("Your agent")) + " filled the dead drop last night and put up his mark. Collect what he left.",
                     "  Morning:    Read signal site, " + (sg ? sg->name : std::string("your signal site")) + ".\n  Afternoon:  Surveillance detection route.\n"
                     "  Evening:    Unload dead drop, " + (d ? d->name : std::string("your dead drop")) + ".",
                     "Signal first: the mark tells you whether there is anything to collect, and whether he has warned you off. Route second: a drop you are followed to is a drop "
                     "they now know. Drop last. Each step protects the next, and skipping one puts everything after it at risk.",
                     "  Read signal site: walk past the signal site and see what mark is there, without stopping.\n"
                     "  Unload dead drop: collect what was left in the drop.");
            break;
        }
        case L_EXAM: {
            Person* a = person(g.tutA); Person* b = person(g.tutB);
            s = card("The passing-out test. One of your two people, " + (a ? a->name : std::string("the contact")) + " or " + (b ? b->full() : std::string("the agent")) +
                     ", was told to play a man controlled by the adversary. The other played it straight. Identify the controlled one.",
                     "  1. Read both files on Contacts again, slowly: the log lines beginning 'Note:', the manner each showed, how each behaved.\n"
                     "  2. Select the one you believe is controlled, open More actions and choose 'Terminate contact'. Leave the other alone.\n  3. End day.",
                     "Every service plants people on its opponents. A controlled agent is built to look like your best source: he wastes your time, feeds you what they want believed "
                     "and shows them how you work. The signs are small (calm when he should be nervous, never in difficulty, material a little too good), and you see them only by reading slowly.",
                     "  Controlled (provocation, 'dangle'): someone who is really working for the other side and pretends to work for you.\n"
                     "  Warning signs: he is calm when he should be nervous, never in difficulty, always available, or his material is too good.\n"
                     "  Terminate contact: you stop seeing him for good.");
            break;
        }
        default: break;
    }
    g.tutText = fstr("EXERCISE %d: ", g.tut) + up(LESSON[g.tut]) + "\n\n" + s;
    cable("Instructor", fstr("Exercise %d: ", g.tut) + LESSON[g.tut], s);
    attention = true;
}

/** Each morning of the course: the brigade follows you only when the exercise calls for it. */
void Sim::tutorialDawn() {
    for (int b = 0; b < 3; b++) { g.you.covered[b] = false; g.you.teamQ[b] = 45; }
    for (int i = 0; i < 8; i++) g.hot[i] = false;
    if (g.tut == L_ROUTE) g.you.covered[1] = g.you.covered[2] = true;
    g.brief = "MORNING BRIEF: " + fmtDay(g.day) + "\n\nTHE INSTRUCTOR'S CARD:\n\n" + g.tutText
              + "\n\n(In the field this sheet carries the Zenit intercept of the watchers' radio and Line KR's weekly opinion of your position. The School has neither.)\n";
}

/** Each night of the course: the instructor marks the exercise and says what really happened. */
void Sim::tutorialNight() {
    if (g.tut == L_NONE || g.tut >= L_DONE) return;
    const Theatre& t = T();
    std::string d;                 // the debrief
    bool pass = false;
    int lesson = g.tut;
    auto words = [&](const Site& s) { return "natural cover '" + word(s.estCover, W_LEVEL, 5) + "', view of the approaches '" + word(s.estSight, W_LEVEL, 5) + "'"; };
    auto truth = [&](const Site& s) {
        return fstr("natural cover %d out of 100 (", (int)std::lround(s.cover)) + word(s.cover, W_LEVEL, 5) + fstr("), view %d out of 100 (", (int)std::lround(s.sight))
               + word(s.sight, W_LEVEL, 5) + ")";
    };
    const std::string scale = "\n\nHOW TO READ THIS\n  Natural cover: how ordinary it looks for you to be there (the higher, the less you and anything hidden there are noticed).\n"
                              "  View: how well you can see anyone arriving or waiting (the higher, the easier it is to spot surveillance).\n"
                              "  The words stand for numbers: very low 0-19, low 20-39, moderate 40-59, high 60-79, very high 80-100.\n"
                              "  Moderate or better is usable; high is good. In play you see only the words, never the numbers.";
    switch (g.tut) {
        case L_SCOUT: {
            Site* found = nullptr;
            for (auto& s : g.sites) if (s.type == ST_MEET && !s.retired) found = &s;
            if (found) {
                pass = true; g.tutMeet = found->id;
                d = "You found " + found->name + ". Your estimate: " + words(*found) + ".\n\nActual values (shown on the course only): " + truth(*found)
                    + ". A single visit gives a rough estimate, so the two can differ by a whole step or more." + scale;
            } else d = "You did not bring back a meeting site. Planner: double-click this afternoon; Activity 'Scout district for a new site or route'; Looking for 'Meeting site'; OK; then END DAY.";
            break;
        }
        case L_CASE: {
            Site* s = site(g.tutMeet);
            if (s && s->casing >= 2) {
                pass = true;
                d = "A second visit to " + s->name + ". Your estimate is now: " + words(*s) + ". Actual values: " + truth(*s)
                    + ".\n\nEach casing reduces the error, up to three visits. A well-cased site also makes it easier to spot surveillance waiting there." + scale;
            } else d = "The place has not been cased. Planner: this afternoon, 'Case a site or walk a route', and choose it from the list.";
            break;
        }
        case L_SITES: {
            Site* dr = nullptr; Site* sg = nullptr;
            for (auto& s : g.sites) { if (s.type == ST_DROP && !s.retired) dr = &s; if (s.type == ST_SIGNAL && !s.retired) sg = &s; }
            if (dr) g.tutDrop = dr->id;
            if (sg) g.tutSignal = sg->id;
            if (dr && sg) {
                pass = true;
                d = "Dead drop: " + dr->name + ". Signal site: " + sg->name + fstr(".\n\nYour fatigue tonight stands at %d. Above 50 you start to miss signs of surveillance; above 70 you miss most of them; at 92 you fall ill and lose the day. "
                    "A block of Rest takes off 22, and every night takes off 10.", (int)std::lround(g.fatigue));
            } else d = std::string("Still wanted: ") + (dr ? "" : "a Dead drop (scout " + std::string(t.district[6]) + ")") + (!dr && !sg ? " and " : "") + (sg ? "" : "a Signal site (scout " + std::string(t.district[1]) + ")") + ".";
            break;
        }
        case L_ROUTE: {
            const SdrLog* log = nullptr;
            for (auto& l : g.sdrLog) if (l.day == g.day && l.block == 2) log = &l;
            bool full = log && log->route.find("route") != std::string::npos;
            if (log && full) {
                pass = true;
                float det = clampf(66 - 5 + (g.you.tradecraft - 50) * 0.5f + g.you.street * 0.25f - 45 * 0.3f, 4, 95);
                float quick = clampf(36 + (g.you.tradecraft - 50) * 0.5f + g.you.street * 0.25f - 45 * 0.3f, 4, 95);
                d = fstr("RESULT: you were followed by a team of four and a car from 14:00 until you went home. With a full route your chance of confirming it was about %d in 100; "
                         "with only a short check on the way, about %d in 100.\n\n", (int)det, (int)quick);
                if (log->signs == 2 && log->abort) d += "You confirmed surveillance and broke off. Correct: an aborted act costs an evening, an observed one can cost an agent.";
                else if (log->signs == 2) d += "You confirmed surveillance and continued. On a posting, the site you visited would now be known to the adversary.";
                else if (log->signs == 1) d += std::string("You saw possible signs and ") + (log->abort ? "broke off." : "continued, as ordered. On a posting, the site would now be known to the adversary, with no warning in your reports.");
                else d += "You saw nothing and continued. On a posting, the site would now be known to the adversary. 'No surveillance detected' does not mean there was none.";
                d += "\n\nExperience, prepared routes and countersurveillance teams all improve the odds.";
                for (auto& s : g.sites) { s.burned = false; s.staked = false; }
                g.you.heat = g.you.peakHeat = 10;
            } else if (log) d = "You went to the drop without a route before it. The route goes in the block BEFORE the act: afternoon 'Surveillance detection route', evening 'Case a site'. Again tomorrow.";
            else d = "No approach was made this evening. Afternoon: 'Surveillance detection route'. Evening: 'Case a site or walk a route' (your dead drop). Again tomorrow.";
            break;
        }
        case L_CONTACT: {
            Person* a = person(g.tutA);
            if (a && a->lastContact == g.day) {
                pass = true;
                d = "You have lunched with " + a->name + ". Your estimates compared with the actual values (shown on the course only):\n\n";
                int shown = 0;
                for (int i = 0; i < A_INFL && shown < 3; i++) if (a->estC[i] >= 5) {
                    d += "  " + pad(ATTR[i], 22) + fstr("estimate %d (+/-%d)     presented %d     actual %d\n", (int)std::lround(a->estV[i]), (int)std::lround((100 - a->estC[i]) * 0.3f),
                                                    (int)std::lround(a->app[i]), (int)std::lround(a->tru[i]));
                    shown++;
                }
                d += "\nHOW TO READ THIS\n  Each quality is on a scale of 0 to 100 (50 is average).\n"
                     "  estimate: what your file says (the only figure you see in play, shown as a bar). The +/- is how far off it may be.\n"
                     "  presented: what he lets you see. Your estimate moves towards this with every meeting.\n"
                     "  actual: the real value. It differs from 'presented' only if he is hiding something, which matters in the final exercise.";
            } else d = "The lunch did not take place. Planner: this afternoon, 'Overt social meeting', and choose him.";
            break;
        }
        case L_PREPARE: {
            pass = true;
            bool film = g.film > 0;
            for (auto& x : g.pending) if (x.kind == P_FILM) film = true;
            bool route = order(g.day + 1, 1).type == O_SDR;
            Order m = order(g.day + 1, 2);
            Person* b = person(g.tutB);
            bool paid = b && m.appointment && m.pay >= b->owed;
            d = std::string("Preparations.\n\n  Film requisitioned ............ ") + (film ? "yes" : "NO: film takes several days to arrive; without it the agent cannot photograph")
                + "\n  Route planned for tomorrow .... " + (route ? "yes" : "NO: put it in tomorrow AFTERNOON before you end the day")
                + "\n  Money on the agenda ........... " + (paid ? "yes" : "no: late payment lowers an agent's commitment")
                + "\n\nOutstanding paperwork over 8 hours is 'in arrears' and is held against you. Every act you carry out adds to the pile.";
            if (film && route && paid) g.tutMarks++;
            g.tutMax++;
            break;
        }
        case L_MEETING: {
            Person* b = person(g.tutB);
            if (b && b->lastContact == g.day) {
                pass = true;
                int inHand = 0;
                for (auto& x : g.rolls) if (x.agentId == b->id && (x.state == R_LAB || x.state == R_READY || x.state == R_YOU)) inHand++;
                d = fstr("Meeting held. %d item(s) of his are now in the chain: look at Material. Film goes to the lab, then by Thursday's pouch to Centre, and is graded there three to five weeks after it was taken. "
                         "The grade is Centre's only feedback on an agent's material.\n\n", inHand)
                    + gx(b, "His next meeting has been agreed and is in your Planner. News from him (changes at his office, questions from his security officer) comes only at meetings.");
            } else {
                d = "The meeting did not take place. For the exercise, he will be at the same place TOMORROW evening. Afternoon: route. Evening: the red MEET*.";
                if (b) { b->misses = 0; b->nextMeet = g.day + 1; b->meetIdx = 0; schedule(*b); }
            }
            break;
        }
        case L_DROP: {
            Roll* x = roll(g.tutRoll);
            Site* sg = site(g.tutSignal);
            if (x && x->state != R_DROP) {
                pass = true;
                bool read = sg && sg->markSeenDay >= g.day - 1;
                bool route = false;
                for (auto& l : g.sdrLog) if (l.day == g.day && l.act.find("Unload") != std::string::npos && l.route.find("route") != std::string::npos) route = true;
                d = std::string("The drop is emptied.\n\n  Signal read first ....... ") + (read ? "yes" : "no: you went to the place without knowing whether anything was there, or whether he had warned you off")
                    + "\n  Route before the act .... " + (route ? "yes" : "no")
                    + "\n\nA drop is safer than a meeting but gives you no news of the agent. A loaded drop can also be found by someone else; if so, you simply find it empty.";
                if (read && route) g.tutMarks++;
                g.tutMax++;
            } else d = "His film is still in the drop. Morning: 'Read signal site'. Afternoon: 'Surveillance detection route'. Evening: 'Unload dead drop'.";
            break;
        }
        case L_EXAM: {
            Person* a = person(g.tutA); Person* b = person(g.tutB);
            if (!a || !b) { pass = true; break; }
            bool ga = !a->live(), gb = !b->live();
            Person* bad = a->dangle ? a : b; Person* good = a->dangle ? b : a;
            g.tutMax += 3;
            if (ga != gb) {
                pass = true;
                bool right = !bad->live();
                if (right) g.tutMarks += 3;
                d = std::string(right ? "CORRECT. " : "WRONG. ") + bad->label() + " was the provocation. " + good->label() + " was genuine"
                    + (right ? "." : ", and you have thrown away a good source to keep a bad one.") + "\n\n"
                    + gx(bad, "The sign was in " + bad->label() + "'s file: the line beginning 'Note:'." + (bad == b ? " He was also unusually calm for someone in his position." : "")) + "\n\n"
                    "On a posting, the warning signs are file notes, manner at meetings, grades marked 'queried', and material that is consistently too regular or too good.";
            } else if (g.tutTries >= 1) {
                pass = true;
                d = std::string(ga ? "You closed both files. " : "You closed neither. ") + "I asked for one. " + bad->label() + " was the provocation; the 'Note:' line in the file was the sign.";
            } else d = std::string(ga ? "You closed both files; I asked for one. " : "You have not closed a file. ") + "Contacts: select the one you believe is controlled, press 'Terminate contact', END DAY."
                       + (ga ? " (For the exercise both are restored.)" : "");
            if (!pass && ga) { a->stage = DEVELOPING; b->stage = AGENT; }
            break;
        }
        default: break;
    }
    if (pass) {
        if (lesson != L_PREPARE && lesson != L_DROP && lesson != L_EXAM) { g.tutMax++; if (g.tutTries == 0) g.tutMarks++; }
        g.tut++; g.tutTries = 0;
    } else g.tutTries++;
    say("");
    say("THE INSTRUCTOR: " + up(LESSON[lesson]) + (pass ? "" : "  (to be done again)"));
    say(d);
    g.tutLog.push_back(fmtShort(g.day) + "  " + LESSON[lesson] + (pass ? ": done." : ": not done."));
    attention = true;

    // set the scene for the next exercise
    if (pass) switch (g.tut) {
        case L_CONTACT: {
            Person a = makePerson(POLITICAL, 0);
            Person b = makePerson(MILITARY, 0);
            bool aBad = r().coin();
            a.fabricator = b.fabricator = false;
            for (int i = 0; i < N_ATTR; i++) { a.app[i] = a.tru[i]; b.app[i] = b.tru[i]; }
            if (aBad) makeDangle(a); else makeDangle(b);
            a.stage = SPOTTED; a.rapport = 22; a.firstDay = g.day;
            a.file.push_back(pad(fmtShort(g.day), 11) + "Met 'at a reception' (exercise). A retired officer playing a ministry clerk.");
            g.tutA = a.id; g.tutB = b.id;
            g.persons.push_back(a);
            // the agent is prepared now but only handed to you two lessons on
            b.stage = BROKEN;
            g.persons.push_back(b);
            break;
        }
        case L_PREPARE: {
            Person* b = person(g.tutB);
            if (!b) break;
            b->stage = AGENT;
            b->codename = CODENAMES[g.codenameIdx++ % CODENAMES.size()];
            b->rapport = 36; b->commitment = 80; b->stress = b->dangle ? 12.f : 38.f; b->craft = 30;
            b->camera = true; b->film = 1; b->tempo = 1;
            b->salary = 20; b->owed = 20;
            b->meetEvery = 28; b->meetSites = {g.tutMeet}; b->meetIdx = 0;
            b->dropEvery = 0; b->dropSite = g.tutDrop; b->signalSite = g.tutSignal;
            b->nextMeet = g.day + 2;                 // "tomorrow evening" as seen from tomorrow morning's card
            b->sanction = 2; b->traceState = 2; b->firstDay = g.day - 200; b->meetings = 6; b->lastContact = g.day - 20;
            for (int i = 0; i < N_ATTR; i++) { b->estC[i] = 40; b->estV[i] = clampf(b->app[i] + r().gauss() * 11, 0, 100); }
            b->file.clear();
            b->file.push_back(gx(b, pad("1967", 11) + "'Recruited' (exercise) on a material basis. Photographs papers at his office with a Minox."));
            b->file.push_back(pad(fmtShort(g.day + 1), 11) + "Handed over to you for the course.");
            Roll& x = newRoll(*b);
            x.frames = FRAMES; x.value = b->dangle ? 38.f : b->tru[A_ACCESS] * 0.8f; x.state = R_AGENT;
            b->held.push_back(x.id);
            schedule(*b);
            break;
        }
        case L_DROP: {
            Person* b = person(g.tutB);
            Site* dsite = site(g.tutDrop); Site* sg = site(g.tutSignal);
            if (!b || !dsite) break;
            Roll& x = newRoll(*b);
            x.frames = FRAMES; x.value = b->dangle ? 35.f : b->tru[A_ACCESS] * 0.8f; x.state = R_DROP;
            g.tutRoll = x.id;
            dsite->rolls.push_back(x.id); dsite->loadedDay = g.day;
            if (sg) sg->mark = 1;
            break;
        }
        case L_EXAM: {                              // both must be there to choose between
            Person* a = person(g.tutA); Person* b = person(g.tutB);
            if (a && !a->live()) a->stage = DEVELOPING;
            if (b && !b->live()) b->stage = AGENT;
            break;
        }
        default: break;
    }
    if (g.tut >= L_DONE) { endTraining(true); return; }
    tutorialIssue();
}

void Sim::endTraining(bool completed) {
    int pc = g.tutMax > 0 ? g.tutMarks * 100 / g.tutMax : 0;
    std::string verdict = !completed ? "Course not completed" : pc >= 85 ? "Excellent" : pc >= 60 ? "Good" : "Satisfactory";
    std::string rep_ = "RED BANNER INSTITUTE: PASSING-OUT REPORT\nTrainee " + g.officer + "\n\n";
    for (auto& l : g.tutLog) rep_ += "  " + l + "\n";
    rep_ += fstr("\n  Marks: %d of %d.   Assessment: ", g.tutMarks, g.tutMax) + verdict + ".\n";
    g.courseReport = rep_;
    g.decisions.clear();
    g.tut = L_NONE; g.tutText.clear();
    g.nextTheatre = TH_LONDON;
    g.phase = PH_INTERLUDE;
    g.interludeTitle = completed ? "END OF THE COURSE" : "THE COURSE CUT SHORT";
    g.interludeText = rep_ + "\n------------------------------------------------------------\n"
        "By order of the head of the First Chief Directorate you are commissioned Captain and posted to the London rezidentura, under cover of Third Secretary (Press), with effect from 2 September 1968.\n\n"
        "From now on actual values are not shown: you work from your files, your surveillance checks and Centre's grades.\n\n"
        "The Handbook (F1) has the full rules; section 14 is a plan for your first week.\n\nChoose one specialisation:";
    g.interludeOpts = {"Advanced operational course (tradecraft)", "Faculty of agent psychology (assessment of people)", "Language immersion: English"};
    attention = true;
}

void Sim::skipTraining() {
    if (!training() || g.phase != PH_PLAY) return;
    endTraining(false);
}
