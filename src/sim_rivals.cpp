// sim_rivals.cpp - two kinds of pressure from inside your own service:
//   a rival at the station, a colleague who wants your place and works on the chief to get it;
//   an inspector from Centre, announced a week ahead, who goes through your books and your files.
#include "sim.h"

Officer* Sim::rival() {
    if (g.rivalId < 0) return nullptr;
    Officer* o = officer(g.rivalId);
    return o && !o->gone ? o : nullptr;
}

static Person* ownAgent(GameState& g, int pick) {
    std::vector<Person*> v;
    for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0) v.push_back(&p);
    return v.empty() ? nullptr : v[pick % v.size()];
}

// ============================================================================ THE RIVAL
void Sim::rivalDawn() {
    if (training() || g.phase != PH_PLAY || g.scenario || g.illegal || T().role == 3 || g.rivalId == -2) return;
    if (g.rivalId >= 0 && !rival()) {                        // he has gone: posted home, or worse
        g.rivalId = -2;
        return;
    }
    if (g.rivalId < 0) {
        if (g.rivalNext < 0) { g.rivalNext = g.day + 15 + r().n(15); return; }
        if (g.day < g.rivalNext) return;
        std::vector<Officer*> c;
        for (auto& o : g.officers) if (!o.gone && o.role == ROLE_COLLEAGUE && o.rank >= g.rank) c.push_back(&o);
        if (c.empty()) for (auto& o : g.officers) if (!o.gone && o.role == ROLE_COLLEAGUE) c.push_back(&o);
        if (c.empty()) { g.rivalId = -2; return; }
        Officer* o = c[r().n((int)c.size())];
        g.rivalId = o->id; g.rivalPull = 35; g.rivalWins = 0;
        g.rivalNext = g.day + 8 + r().n(8);
        o->file.push_back(pad(fmtShort(g.day), 11) + "Regards you as his competition for the next post at the station.");
        cable("A colleague", "A word in your ear",
              o->title() + " has let it be known that he expects the next senior post at this station, and that he regards you as the man in his way. "
              "Expect him to claim credit for your results, to talk about you to the Rezident, and to send his own reports to Centre.\n\n"
              "WHAT IS AT STAKE: if his influence with the Rezident reaches the top of the scale he is put over you, and your standing falls sharply. "
              "If you beat him often enough he loses the Rezident's confidence and is sent home. His influence is shown on the Checklist under AT STAKE.");
        attention = true;
        return;
    }
    Officer* o = rival();
    if (!o || g.day < g.rivalNext) return;
    for (auto& d : g.decisions) if (d.kind == DK_RIVAL) return;
    g.rivalNext = g.day + 12 + r().n(14);
    std::string n = o->title();
    Person* a = ownAgent(g, r().n(1000));
    int kind = r().n(4);
    if (kind == 0 && !a) kind = 1;
    switch (kind) {
        case 0:
            addDecision(DK_RIVAL, 0, "Your rival takes the credit",
                        gx(a, "At this morning's meeting " + n + " described the material from your agent " + a->codename + " as 'developed jointly with me'. The Rezident nodded.\n\n"
                              "Correcting him in front of the Rezident works if your recent results speak for themselves (your monthly review figures); if they do not, it looks petty."),
                        {"Correct him there and then, in front of the Rezident", "Put the record straight in a note to the Rezident (2 hours of paperwork)", "Let it go"});
            break;
        case 1:
            addDecision(DK_RIVAL, 1, "Your rival talks about you",
                        n + " has been telling the Rezident that you are careless about security and that the watchers follow you more than anyone.\n\n"
                        "A friend at the station can vouch for you (it works if any officer is a close friend). Answering it yourself works if the watchers really are taking little interest in you.",
                        {"Ask a friend at the station to vouch for you", "Go to the Rezident and answer it yourself", "Ignore it"});
            break;
        case 2:
            addDecision(DK_RIVAL, 2, "Your rival writes to Centre",
                        n + " has sent his own account of the station's results to Centre. Your name is not in it.\n\n"
                        "A report of your own costs 3 hours of paperwork. The Rezident will correct it for you only if he thinks well of you.",
                        {"Send your own report to Centre (3 hours)", "Ask the Rezident to correct it", "Let it go"});
            break;
        default:
            addDecision(DK_RIVAL, 3, "Something on your rival",
                        "You have learned that " + n + " has been claiming expenses for meetings that did not take place.\n\n"
                        "Reporting it to the Rezident may finish him - or, if he talks his way out of it, it will make the station cooler towards you.",
                        {"Report it to the Rezident", "Let him know that you know", "Say nothing"});
            break;
    }
}

void Sim::rivalDecide(const Decision& d, int option) {
    Officer* o = rival();
    if (!o) return;
    std::string n = o->title(), res;
    float score = 0, par = 0;
    reviewScore(score, par);
    auto rez = [&](float x) { g.standRez = clampf(g.standRez + x, 0, 100); };
    auto ctr = [&](float x) { g.standCentre = clampf(g.standCentre + x, 0, 100); };
    auto pull = [&](float x) { g.rivalPull = clampf(g.rivalPull + x, 0, 100); };
    switch (d.ref) {
        case 0:
            if (option == 0) {
                if (pct(clampf(45 + (score - par * 0.5f) * 2 + (g.rivalPull < 50 ? 10 : 0), 15, 85))) { rez(4); pull(-18); g.rivalWins++; res = "Your figures spoke for you. The Rezident corrected the record, and " + n + " was put out."; }
                else { rez(-4); pull(10); res = "The Rezident thought it petty, with your figures as they are. " + n + " was the calmer of the two of you."; }
            } else if (option == 1) { g.paperwork += 2; rez(1); pull(-6); res = "Your note is on the Rezident's file. Nobody remarked on it, which is as it should be."; }
            else { rez(-3); pull(8); res = "The credit went to " + n + "."; }
            break;
        case 1: {
            bool friendly = false;
            for (auto& x : g.officers) if (!x.gone && x.id != o->id && x.friendship >= 40) friendly = true;
            if (option == 0) {
                if (friendly) { rez(2); pull(-12); g.rivalWins++; res = "A friend put in a word. The Rezident has heard enough from " + n + " on the subject."; }
                else { rez(-2); pull(4); res = "Nobody at the station is close enough to you to speak up. The story stands."; }
            } else if (option == 1) {
                if (g.krEst >= 0 && g.krEst < 45) { rez(3); pull(-10); g.rivalWins++; res = "Line KR's figures bore you out. The Rezident told " + n + " to mind his own work."; }
                else { rez(-3); pull(6); res = "Line KR's figures did not help you. The Rezident is now watching you more closely."; }
            } else { rez(-2); pull(6); res = "The story went round the station."; }
            break;
        }
        case 2:
            if (option == 0) { g.paperwork += 3; ctr(3); pull(-6); res = "Centre has your account as well as his."; }
            else if (option == 1) {
                if (g.standRez >= 50) { ctr(2); pull(-8); g.rivalWins++; res = "The Rezident sent a correction to Centre, and said a word to " + n + "."; }
                else { rez(-1); res = "The Rezident said he would see. He has not."; }
            } else { ctr(-3); pull(8); res = "Centre's picture of the station now has " + n + " in the middle of it."; }
            break;
        default:
            if (option == 0) {
                if (pct(60)) { pull(-28); rez(2); g.rivalWins++; res = "The Rezident checked the claims himself. " + n + " has been reprimanded, and his influence is broken."; }
                else { pull(10); for (auto& x : g.officers) if (!x.gone) x.friendship = clampf(x.friendship - 5, 0, 100); res = n + " produced receipts. The station thinks you went looking for dirt on a colleague."; }
            } else if (option == 1) { pull(-8); res = n + " is more careful with you now."; }
            else res = "You keep it to yourself.";
            break;
    }
    o->file.push_back(pad(fmtShort(g.day), 11) + "RIVALRY: " + res);
    std::string tail;
    if (g.rivalPull >= 100) {
        g.rivalId = -2;
        rez(-8); ctr(-3);
        o->rank = std::max(o->rank, g.rank + 1);
        tail = "\n\n" + n + " has been appointed deputy head of the line, over you. The rivalry is over, and you lost it. Your standing with the Rezident has fallen sharply.";
        cable(T().chief, "Rivalry - lost", res + tail);
    } else if (g.rivalPull <= 0 || g.rivalWins >= 4) {
        g.rivalId = -2;
        o->gone = true;
        rez(5); ctr(3);
        tail = "\n\n" + n + " has lost the Rezident's confidence and is being sent home at the end of the month. The rivalry is over, and you won it.";
        cable(T().chief, "Rivalry - won", res + tail);
    } else {
        say("RIVALRY: " + res + fstr(" (His influence with the Rezident: %d of 100.)", (int)std::lround(g.rivalPull)));
    }
    attention = true;
}

// ============================================================================ INSPECTION
void Sim::inspectDawn() {
    if (training() || g.phase != PH_PLAY || g.scenario || g.illegal) return;
    if (g.inspectDay < 0) {
        if (g.inspectNext < 0) g.inspectNext = g.day + 70 + r().n(50);
        if (g.day < g.inspectNext) return;
        g.inspectDay = g.day + 7;
        cable("Centre", "Inspection of the rezidentura",
              "An inspector of the Department will arrive on " + fmtDay(g.inspectDay) + " to examine the work of the rezidentura, including yours.\n\n"
              "HE WILL CHECK:\n"
              "  - reports: none in arrears (Reports in the top bar at 8 hours or less)\n"
              "  - agents' pay: no agent owed more than a month's money\n"
              "  - cover: your diplomatic cover not thin\n"
              "  - cables from Centre: all read\n"
              "  - sites: none in use that is over-used\n"
              "  - accounts: every payment to an agent matches his receipt\n\n"
              "A clean inspection is a commendation; each fault found costs standing with Centre, and three or more is a formal reprimand.\n\nCENTRE");
        attention = true;
        return;
    }
    if (g.day < g.inspectDay) return;
    std::vector<std::string> faults;
    if (g.paperwork > 8) faults.push_back(fstr("Reports in arrears: %.0f hours.", std::ceil(g.paperwork)));
    int owed = 0;
    for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0 && p.salary > 0 && p.owed > p.salary) owed++;
    if (owed) faults.push_back(fstr("%d agent(s) owed more than a month's pay.", owed));
    if (g.cover < 40) faults.push_back("Cover duties neglected: the Ambassador's office has complained.");
    int unread = 0;
    for (auto& c : g.cables) if (!c.read && !c.routine()) unread++;
    if (unread > 5) faults.push_back(fstr("%d cables from Centre unread.", unread));
    int worn = 0;
    for (auto& s : g.sites) if (!s.retired && s.exposure > 55) worn++;
    if (worn) faults.push_back(fstr("%d site(s) still in use although over-used.", worn));
    bool caughtSkim = g.skim > 0 && pct(55);
    if (caughtSkim) faults.push_back("Agents' receipts do not match the sums recorded as paid to them.");
    g.inspections++;
    g.inspectDay = -1;
    g.inspectNext = g.day + 120 + r().n(60);
    std::string body;
    if (faults.empty()) {
        g.standCentre = clampf(g.standCentre + 5, 0, 100);
        g.standRez = clampf(g.standRez + 3, 0, 100);
        body = "The inspector found the work in order: reports up to date, agents paid, files and accounts as they should be. A commendation is entered on your file.\n\nResult: Centre's and your chief's opinion of you have risen.";
        cable("Centre", "Inspection - passed", body + "\n\nCENTRE");
    } else {
        std::string list;
        for (auto& f : faults) list += "  - " + f + "\n";
        float cost = faults.size() >= 3 ? 10.f : 3.f * faults.size();
        if (caughtSkim) {
            cost += 12;
            int back = std::min(g.purse, g.skimmed);
            g.purse -= back; g.skim = 0;
            list += fstr("\nThe discrepancy in the accounts has been referred to Directorate K. %d has been recovered from your own money, and the practice is to stop at once.\n", back);
        }
        g.standCentre = clampf(g.standCentre - cost, 0, 100);
        if (faults.size() >= 3) g.standRez = clampf(g.standRez - 5, 0, 100);
        body = "The inspector found the following faults:\n\n" + list + "\n" + (faults.size() >= 3 ? "A formal reprimand is entered on your file. " : "The faults are noted on your file. ")
               + "Result: Centre's opinion of you has fallen.";
        cable("Centre", faults.size() >= 3 ? "Inspection - reprimand" : "Inspection - faults found", body + "\n\nCENTRE");
    }
    say("INSPECTION: " + std::string(faults.empty() ? "passed, with a commendation." : fstr("%d fault(s) found.", (int)faults.size())));
    attention = true;
}
