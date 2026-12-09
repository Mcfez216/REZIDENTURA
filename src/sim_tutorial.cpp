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
          "Seven short exercises in Moscow before you are posted abroad. Nothing here counts against you.\n\n"
          "EVERY DAY\n"
          "  1. Read the card on the Planner: one goal, and what to do.\n"
          "  2. Follow the yellow outline: it shows the very button to press next. (Or press 'Fill in today's orders for me'.)\n"
          "  3. Press End day. The Daily report says whether you passed. If not, you simply try again.\n\n"
          "To skip the course, use the button on the card.\n\n" + up(g.officers[0].title()));
    attention = false;
    tutorialIssue();
    dawn();
}

/** An exercise card: the goal in a line, what to do in two or three, and the rest folded away under TELL ME MORE. */
static std::string card(const std::string& goal, const std::string& todo, const std::string& more = "") {
    return goal + "\n\nDO THIS\n" + todo + (more.empty() ? std::string() : "\n\nTELL ME MORE\n" + more);
}
/** The exercises as the trainee sees them: seven, numbered 1 to 7 (two of the old nine are done for him). */
bool Sim::walkCourse() const { return training() && (g.tut == L_ROUTE || g.tut == L_MEETING || g.tut == L_DROP); }

int Sim::tutorialNumber(int tut) { static const int N[] = {0, 1, 1, 2, 3, 4, 5, 5, 6, 7, 7}; return tut >= 0 && tut <= 10 ? N[tut] : 0; }

/** Set today's exercise: the card on the desk, and a cable. */
void Sim::tutorialIssue() {
    const Theatre& t = T();
    std::string s;
    Site* meet = site(g.tutMeet);
    switch (g.tut) {
        case L_SCOUT:
            s = card("Find a place where you could meet an agent in secret.",
                     "  Afternoon:  Scout for a new place.  District: " + std::string(t.district[4]) + ".  Looking for: Meeting place.",
                     "Everything with an agent happens somewhere. A good meeting place is one where two strangers can sit together without anyone wondering why, "
                     "and where you can see who is coming. You give one order for each part of the day: Morning, Afternoon, Evening.");
            break;
        case L_SITES:
            s = card("Find a hiding place for packages, and a place to leave a chalk mark saying 'something is waiting'.",
                     "  Morning:    Scout " + std::string(t.district[6]) + ", looking for a Hiding place (dead drop).\n"
                     "  Afternoon:  Scout " + std::string(t.district[1]) + ", looking for a Chalk-mark place (signal site).",
                     "A meeting is the riskiest thing you do: one photograph of you together is enough. A hiding place (a loose brick, a hollow tree) lets an agent "
                     "leave film for you without ever being seen with you; a chalk mark on a lamp-post tells you it is there. Two jobs in a day tire you: keep Fatigue under 50.");
            break;
        case L_ROUTE:
            s = card("Learn to spot a tail. Today a training team WILL follow you.",
                     "  Afternoon:  Check for a tail (SDR).\n  Evening:    Re-check a place, and choose your hiding place.\n"
                     "  Then walk there yourself on the street map: stop at shop windows (blue), and if the same person turns up twice, turn back.",
                     "Followed to a hiding place, you lose it; followed to a meeting, you lose the agent. A long, winding walk first (a 'surveillance detection route') "
                     "makes anyone following you show himself. It protects only the next part of the day. If you spot them, calling off the evening is the right answer.");
            break;
        case L_CONTACT: {
            Person* a = person(g.tutA);
            s = card("Have an ordinary lunch with " + (a ? a->name : std::string("a new contact")) + ", someone you met at a reception.",
                     "  Afternoon:  Open lunch with a contact, and choose him.",
                     "Nobody becomes an agent in one step. Open lunches cost little and risk nothing, and show you what a man can reach and what he wants. "
                     "Afterwards his file (Contacts) has bars for each quality: the pale band is how unsure you still are.");
            s = gx(a, s);
            break;
        }
        case L_MEETING: {
            Person* b = person(g.tutB);
            s = card("Meet your agent " + (b ? b->codename : std::string("")) + " tonight, in secret. His pay and fresh film are already packed for you.",
                     "  Afternoon:  Check for a tail (SDR).\n  Evening:    nothing to do: the meeting is already in the Planner (red, marked MEET*) at " + (meet ? meet->name : std::string("your meeting place")) + ".\n"
                     "  Then walk to him yourself on the street map. Today, go through with it.",
                     "An agent risks prison each time he photographs a document; what keeps him going is that you are reliable. His film then goes to the lab, "
                     "to Moscow in the weekly diplomatic bag, and comes back weeks later with a grade: the only proof he is worth the risk.");
            break;
        }
        case L_DROP: {
            Person* b = person(g.tutB);
            Site* d = site(g.tutDrop); Site* sg = site(g.tutSignal);
            s = card((b ? b->codename : std::string("Your agent")) + " has left film in your hiding place. Collect it without being followed.",
                     "  Morning:    Check a chalk mark, at " + (sg ? sg->name : std::string("your chalk-mark place")) + ".\n"
                     "  Afternoon:  Check for a tail (SDR).\n"
                     "  Evening:    Empty a hiding place, at " + (d ? d->name : std::string("your hiding place")) + ".\n"
                     "  Then walk there yourself on the street map.",
                     "The mark tells you whether there is anything to collect (or a warning to stay away). The walk tells you whether you are followed. Then the hiding place. "
                     "Each step protects the next.");
            break;
        }
        case L_EXAM: {
            Person* a = person(g.tutA); Person* b = person(g.tutB);
            s = card("One of your two people is secretly working for the other side. Find him.",
                     "  1. Contacts: read the files of " + (a ? a->name : std::string("the contact")) + " and " + (b ? b->full() : std::string("the agent")) + ". Look for lines beginning 'Note:'.\n"
                     "  2. Select the one you think is false, press More actions, then Terminate contact.\n  3. End day.",
                     "Every service plants people on the other. A false agent looks like your best source: calm when he should be nervous, never in trouble, "
                     "material a little too good.");
            break;
        }
        default: break;
    }
    g.tutText = fstr("EXERCISE %d OF 7: ", tutorialNumber(g.tut)) + up(LESSON[g.tut]) + "\n\n" + s;
    cable("Instructor", fstr("Exercise %d of 7: ", tutorialNumber(g.tut)) + LESSON[g.tut], s);
    attention = true;
}

/** "Fill in today's orders for me": today's orders exactly as the card gives them. */
std::string Sim::tutorialAutoPlan() {
    if (!training() || g.phase != PH_PLAY) return "";
    auto put = [&](int b, Order o) { o.set = true; setOrder(g.day, b, o); };
    auto lastSite = [&](int type) { int id = -1; for (auto& x : g.sites) if (x.type == type && !x.retired) id = x.id; return id; };
    Order o;
    switch (g.tut) {
        case L_SCOUT: o.type = O_SCOUT; o.district = 4; o.siteType = ST_MEET; put(1, o); break;
        case L_SITES: { Order a; a.type = O_SCOUT; a.district = 6; a.siteType = ST_DROP; put(0, a); o.type = O_SCOUT; o.district = 1; o.siteType = ST_SIGNAL; put(1, o); break; }
        case L_ROUTE: { Order a; a.type = O_SDR; put(1, a); o.type = O_CASE; o.site = g.tutDrop >= 0 ? g.tutDrop : lastSite(ST_DROP); put(2, o); break; }
        case L_CONTACT: o.type = O_MEET_OVERT; o.person = g.tutA; put(1, o); break;
        case L_MEETING: if (order(g.day, 1).type != O_SDR) { o.type = O_SDR; put(1, o); } break;
        case L_DROP: { Order a; a.type = O_READ_SIGNAL; a.site = g.tutSignal; put(0, a); Order r; r.type = O_SDR; put(1, r); o.type = O_UNLOAD_DROP; o.site = g.tutDrop; put(2, o); break; }
        case L_EXAM: return "This one is yours to decide: read both files on Contacts, then terminate the one you think is false.";
        default: return "";
    }
    return "Today's orders are in the Planner. Press End day.";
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
    auto words = [&](const Site& s) { return "hiding you: '" + word(s.estCover, W_LEVEL, 5) + "', seeing who comes: '" + word(s.estSight, W_LEVEL, 5) + "'"; };
    auto truth = [&](const Site& s) { return "hiding you: '" + word(s.cover, W_LEVEL, 5) + "', seeing who comes: '" + word(s.sight, W_LEVEL, 5) + "'"; };
    const std::string scale = "\n  Hiding you (natural cover): how ordinary it looks for you to be there. Seeing who comes (view): how easily you spot anyone waiting or following.\n"
                              "  Moderate or better is usable; high is good. On a real posting you only ever see your own guess.";
    switch (g.tut) {
        case L_SCOUT: {
            Site* found = nullptr;
            for (auto& s : g.sites) if (s.type == ST_MEET && !s.retired) found = &s;
            if (found) {
                pass = true; g.tutMeet = found->id;
                found->casing = std::max(found->casing, 2);            // (the course goes over it with you: the old casing exercise)
                d = "You found " + found->name + ". It is on the Sites screen now.\n\nTELL ME MORE\n  Your guess at it: " + words(*found) + ".\n  The truth (only the course tells you): " + truth(*found)
                    + ".\n  A first look can be a whole step out. Going back to a place ('Re-check a place') makes your guess better." + scale;
            } else d = "No meeting place found. Do it again: this afternoon, 'Scout for a new place', district " + std::string(t.district[4]) + ", looking for 'Meeting place'.";
            break;
        }
        case L_CASE: pass = true; break;                            // (no longer set: done with the first exercise)
        case L_SITES: {
            Site* dr = nullptr; Site* sg = nullptr;
            for (auto& s : g.sites) { if (s.type == ST_DROP && !s.retired) dr = &s; if (s.type == ST_SIGNAL && !s.retired) sg = &s; }
            if (dr) g.tutDrop = dr->id;
            if (sg) g.tutSignal = sg->id;
            if (dr && sg) {
                pass = true;
                d = "Hiding place: " + dr->name + ". Chalk-mark place: " + sg->name + "." + fstr("\n\nTELL ME MORE\n  Your Fatigue tonight: %d. Above 50 you start to miss people following you; at 92 you fall ill. "
                    "Rest takes 22 off, and every night 10.", (int)std::lround(g.fatigue));
            } else d = std::string("Not finished. Still missing: ") + (dr ? "" : "a hiding place (scout " + std::string(t.district[6]) + ")") + (!dr && !sg ? " and " : "") + (sg ? "" : "a chalk-mark place (scout " + std::string(t.district[1]) + ")") + ". Try again tomorrow.";
            break;
        }
        case L_ROUTE: {
            const SdrLog* log = nullptr;
            for (auto& l : g.sdrLog) if (l.day == g.day && l.block == 2) log = &l;
            bool full = log && log->route.find("route") != std::string::npos;
            if (log && full) {
                pass = true;
                if (log->signs == 2 && log->abort) d = "Well done: you spotted the team and called the evening off. That is exactly right.";
                else if (log->signs == 2) d = "You spotted the team, but carried on. Abroad, the other side would now know your hiding place. Next time, call it off.";
                else if (log->signs == 1) d = std::string("You thought you might be followed, and ") + (log->abort ? "called it off. Good instinct." : "carried on. You were followed: abroad, that place would now be known.");
                else d = "You went on, but you WERE followed all the way. 'Nobody seen' never means 'nobody there': that is the lesson.";
                float det = clampf(66 - 5 + (g.you.tradecraft - 50) * 0.5f + g.you.street * 0.25f - 45 * 0.3f, 4, 95);
                d += fstr("\n\nTELL ME MORE\n  A team of four and a car followed you from 14:00. With a full tail-check walk your chance of noticing them was about %d in 100; "
                          "experience, prepared walks and a team of your own watching your back all raise it.", (int)det);
                for (auto& s : g.sites) { s.burned = false; s.staked = false; }
                g.you.heat = g.you.peakHeat = 10;
            } else if (log) d = "Not yet: the tail-check walk must come in the part of the day BEFORE the errand. Tomorrow: afternoon 'Check for a tail', evening 'Re-check a place'.";
            else d = "Not yet: nothing was done this evening. Tomorrow: afternoon 'Check for a tail', evening 'Re-check a place' (your hiding place).";
            break;
        }
        case L_CONTACT: {
            Person* a = person(g.tutA);
            if (a && a->lastContact == g.day) {
                pass = true;
                d = gx(a, "Lunch done. Open his file on Contacts: the bars show what you have learned about him.\n\nTELL ME MORE\n");
                int shown = 0;
                for (int i = 0; i < A_INFL && shown < 3; i++) if (a->estC[i] >= 5) {
                    d += "  " + pad(ATTR[i], 22) + fstr("your guess %d (give or take %d), the truth %d\n", (int)std::lround(a->estV[i]), (int)std::lround((100 - a->estC[i]) * 0.3f), (int)std::lround(a->tru[i]));
                    shown++;
                }
                d += "  Every quality is 0 to 100 (50 is average). Each meeting narrows your guess. The truth is shown only on the course.";
            } else d = "Not yet: the lunch did not happen. Tomorrow afternoon: 'Open lunch with a contact', and choose him.";
            break;
        }
        case L_PREPARE: pass = true; break;                         // (no longer set: done for the trainee)
        case L_MEETING: {
            Person* b = person(g.tutB);
            if (b && b->lastContact == g.day) {
                pass = true;
                d = "Meeting done. His film is on its way: see the Material screen.\n\nTELL ME MORE\n  Film goes to the lab, then by Thursday's diplomatic bag to Moscow, and is graded there three to five weeks later. "
                    + gx(b, "His next meeting is already in your Planner. News from him comes only at meetings.");
            } else {
                d = "Not yet: the meeting did not happen. He will be at the same place TOMORROW evening. Afternoon: 'Check for a tail'. Evening: the red MEET* (already there).";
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
                for (auto& l : g.sdrLog) if (l.day == g.day && l.act == OTYPE_LABEL[O_UNLOAD_DROP] && l.route.find("route") != std::string::npos) route = true;
                d = std::string("Film collected.") + (read && route ? " Done in the right order: mark, tail-check, hiding place." : "")
                    + "\n\nTELL ME MORE\n  Chalk mark checked first: " + (read ? "yes" : "no (you went without knowing whether anything was there)")
                    + "\n  Tail-check before the hiding place: " + (route ? "yes" : "no")
                    + "\n  A hiding place is safer than a meeting, but tells you nothing about how the agent is.";
                if (read && route) g.tutMarks++;
                g.tutMax++;
            } else d = "Not yet: his film is still in the hiding place. Tomorrow: morning 'Check a chalk mark', afternoon 'Check for a tail', evening 'Empty a hiding place'.";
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
                d = std::string(right ? "CORRECT. " : "WRONG. ") + bad->label() + " was the false one; " + good->label() + " was genuine."
                    + "\n\nTELL ME MORE\n  " + gx(bad, "The clue was in " + bad->label() + "'s file: the line beginning 'Note:'." + (bad == b ? " He was also oddly calm for a man in his position." : ""))
                    + "\n  Abroad, the clues are the same kind: file notes, his manner at meetings, and material that is too regular or too good.";
            } else if (g.tutTries >= 1) {
                pass = true;
                d = std::string(ga ? "You closed both files. " : "You closed neither. ") + "I asked for one. " + bad->label() + " was the false one; the 'Note:' line in his file was the clue.";
            } else d = std::string(ga ? "Not yet: you closed both files, and I asked for one. (Both are back.) " : "Not yet: you have not closed a file. ") + "Contacts: select the one you think is false, More actions, Terminate contact, End day.";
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
    say("THE INSTRUCTOR: " + up(LESSON[lesson]) + (pass ? "  (passed)" : "  (not yet: again tomorrow)"));
    say(d);
    g.tutLog.push_back(fmtShort(g.day) + "  " + LESSON[lesson] + (pass ? ": passed." : ": not yet."));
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
    if (pass && g.tut == L_CASE) g.tut = L_SITES;               // the old casing exercise: done with the first one
    if (pass && g.tut == L_PREPARE) {                            // the old preparation exercise: done for him, and the meeting is tomorrow
        if (Person* b = person(g.tutB)) {
            b->nextMeet = g.day + 1; b->meetIdx = 0;
            schedule(*b);
            for (int k = 0; k < 3; k++) {
                Order m = order(g.day + 1, k);
                if (m.appointment && m.person == b->id) { m.pay = b->owed; m.train = true; setOrder(g.day + 1, k, m); }
            }
        }
        g.tut = L_MEETING;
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
