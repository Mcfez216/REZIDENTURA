// sim_west.cpp - a double life, and the friends who might save you or come for you.
//
// The West's approach (the man who lunches on Thursdays) can be heard out instead of reported. A few lunches, an
// offer, a codename, and then, every month or so, an evening in a flat where you decide what to give them: your
// station, Moscow's cables, the names of your own agents - or nothing, and the escape plan. What the West does with
// it feeds a mole hunt in Moscow, which you never see except through what people say. When it closes, there is the
// summons and the dacha, or a friend sent to bring you home; and, if the plan was rehearsed, the signal at the
// corner with a carrier bag, a man eating a chocolate bar, and the long drive north in the boot of a car.
//
// Friends at the station: drinks with a colleague make a friend. Friends vouch for you when Directorate K asks
// about you, and tell you what is being said. It is a friend Moscow sends when it wants you to come home quietly.
#include "sim.h"

static const char* const WCODES[] = {"NOCTURNE", "SUNBEAM", "OVATION", "TICKLE", "GLADIOLUS", "BACKGAMMON", "LARKSPUR", "HALCYON"};
static const char* const WMEN[] = {"Mr Hartley", "Mr Weston", "Mr Fairbanks", "Mr Calloway", "Mr Ingram", "Mr Prentice"};

/** Directorate K learns a little more. Friends who vouch for you slow it down. */
void Sim::addMolehunt(float x) {
    if (x > 0) {
        int friends = 0;
        for (auto& o : g.officers) if (!o.gone && !o.mole && o.friendship >= 60) friends++;
        x *= 1.f - std::min(0.5f, 0.15f * friends);
    }
    g.molehunt = clampf(g.molehunt + x, 0, 100);
}

void Sim::westStart() {
    g.west = 1;
    g.westMan = WMEN[r().n(6)];
    g.westLunch = 0;
    g.westNext = g.day + 3 + r().n(4);
    g.molehunt = 0;
    g.mhHint = 0;
}

std::string Sim::westBlocked() const {
    if (g.phase != PH_PLAY) return "Not now.";
    if (training()) return "Not on the course.";
    if (g.internal || T().slot < 0) return "There is nobody from the other side to go to in Moscow.";
    if (g.west == 4) return "You have made your offer. Now you wait for their answer.";
    if (g.west == 1 || g.west == 2) return "You are already theirs, or nearly.";
    if (g.west == 3) return "That is over.";
    if (g.game == 1 || g.game == 2) return "You are already in an operational game.";
    return "";
}

std::string Sim::offerToWest(int how) {
    std::string no = westBlocked();
    if (!no.empty()) return no;
    how = std::max(0, std::min(2, how));
    g.west = 4;
    g.westMan = WMEN[r().n(6)];
    g.westLunch = how;
    g.molehunt = 0; g.mhHint = 0;
    g.westNext = g.day + (how == 0 ? 10 + r().n(16) : how == 1 ? 5 + r().n(6) : 1);
    // who might have seen it: a source of ours inside their service, a colleague at the reception, our own people across the street from their Embassy
    float seen = how == 0 ? 8 : how == 1 ? 15 + g.you.heat / 6 : 35 + g.you.heat / 4;
    if (pct(seen)) {
        g.molehunt = how == 2 ? 35 : 20;
        pend(g.day + 15 + r().n(60), P_SECRET, 0, 3);
    }
    say(std::string("  ") + (how == 0 ? "You posted the letter at a box across town, wearing gloves. Unsigned; a way to answer you, and something to prove you are who you say."
                           : how == 1 ? "At the reception you found their man by the window, and said quietly that you would like to talk to him, somewhere else, about your future."
                                      : "You walked in through the front gate of their Embassy in daylight, and asked to see somebody from security. They kept you waiting forty minutes."));
    return how == 0 ? "The letter is in the post. If they answer, it will be in their own time: a week or three. They may think it a provocation."
         : how == 1 ? "He heard you out and gave nothing away. An answer, if there is one, in a week or so. Somebody may have seen you talking."
                    : "You are on their books now, one way or the other. Their answer tomorrow. Our own people photograph everyone who goes in at that gate.";
}

std::string Sim::proposeDangle() {
    std::string no = westBlocked();
    if (!no.empty()) return no;
    g.paperwork += 3;
    g.gameLog = "dangle";
    gameStart();
    cable("Line KR", "Your proposal", "Your proposal to offer yourself to the adversary's service as a disaffected officer has gone to Centre with this Line's support. "
          "Until Centre answers you will do nothing, and discuss it with nobody, including your wife.\n\nLINE KR");
    return "Your proposal has gone to Centre through Line KR. If Centre sanctions it, you will be put in his way.";
}

/** Each morning: lunches, meetings, the hunt, the hints, and the end of it. */
void Sim::westDawn() {
    if (g.phase != PH_PLAY || training() || !g.decisions.empty()) return;
    if (g.west == 4 && g.day >= g.westNext) {                 // their answer to an officer who came to them
        float yes = g.westLunch == 0 ? 55 : g.westLunch == 1 ? 75 : 95;
        if (!pct(yes)) {
            g.west = 0;
            cable("(private)", "No answer", g.westLunch == 0 ? "No answer came to the letter: not in the small ads, not at the box. Either it never reached them, or they took it for one of ours."
                                                             : "Their man looked through you at the next reception. Whatever they made of you, they have decided it is a provocation.");
            return;
        }
        g.west = 1; g.westLunch = 2;
        addDecision(DK_WEST, 2, "Their answer: " + g.westMan,
                    std::string("A man who called himself ") + g.westMan + " sat down beside you on a bench in the park, opened a newspaper, and spoke without looking at you.\n\n"
                    "They have checked you, he said, as far as they can. They are prepared to believe you. If you mean it, you will work for them from where you are, for as long as you can bear it, "
                    "and when the day comes they will bring you and your family out. If you do not mean it, he would rather know now: they are patient people, but not that patient.",
                    {"Yes: for what my country has become", "Yes, and they will pay for it, into an account in their country", "No. It was a mistake. Walk away, and pray nobody saw"});
        return;
    }
    if (g.west == 1 && g.day >= g.westNext) {
        if (g.westLunch < 2) {
            addDecision(DK_WEST, 1, "Lunch on Thursday: " + g.westMan,
                        g.westMan + " had taken a table at the back, and ordered for both of you. He talked about books, and about the war, and about your daughter's school. "
                        "He asked for nothing. At the end he said that men like you are the ones who will matter when things change in your country, and that things always change.\n\n"
                        "You have not reported him. Every lunch makes it harder to report him at all.",
                        {"Listen, and say little. Agree to lunch again", "Tell him it is finished, and do not come again"});
        } else {
            addDecision(DK_WEST, 2, "The offer: " + g.westMan,
                        "This time he did not talk about books. He said plainly that his service would like you to work with it: to tell them what you know, for as long as you are able, "
                        "and that when the day comes (it always comes) they will bring you and your family out. They have done it before. They are good at it.\n\n"
                        "He did not ask for an answer today. He asked for one before the coffee.",
                        {"Yes: for what my country has become", "Yes, and they will pay for it, into an account in their country", "No. And report the whole thing to Line KR, late as it is"});
        }
        return;
    }
    if (g.west != 2) return;
    // the hunt goes on whether you are careful or not; and sometimes somebody in their own service sells you
    g.molehunt = std::max(0.f, g.molehunt - 0.04f);
    if (pct(0.05f)) addMolehunt(35);
    if (g.mhHint < 1 && g.molehunt >= 40) {
        g.mhHint = 1;
        Officer* f = nullptr;
        for (auto& o : g.officers) if (!o.gone && o.friendship >= 50 && (!f || o.friendship > f->friendship)) f = &o;
        cable(f ? f->title() : std::string("Line KR"), f ? "Over a drink" : "A circular",
              f ? "He said, quietly, that Directorate K has been asking who in the station saw certain papers last spring. 'Nothing to do with you or me, I am sure. But you know what they are like.'"
                : "All officers are reminded that classified documents are not to leave the referentura, and that the circle of those with access to Centre's cables is to be kept to the minimum.\n\nLINE KR");
    }
    if (g.mhHint < 2 && g.molehunt >= 65) {
        g.mhHint = 2;
        cable("Centre", "Circle of access", "With immediate effect the circulation of the directorate's cables to your rezidentura is restricted. Copies will be numbered. You will sign for each.\n\nCENTRE");
    }
    if (g.molehunt >= 85) {
        Officer* f = nullptr;
        for (auto& o : g.officers) if (!o.gone && !o.mole && o.friendship >= 70 && (!f || o.friendship > f->friendship)) f = &o;
        g.molehunt = 70;
        if (f) {
            addDecision(DK_CONFRONT, f->id, "A visit from a friend: " + f->title(),
                        f->title() + " came to your flat at nine in the evening with a bottle, as he has a hundred times. He did not open it.\n\n"
                        "'They know,' he said. 'Not everything. Enough. They sent me because they thought you would listen to me. Come home with me, tell them all of it, and I give you my word: "
                        "they have given me theirs: that you will live, and keep your pension. Otherwise it will be the others who come, and they will not bring a bottle.'\n\n"
                        "He looked at you the way he always has. That was the worst of it.",
                        {"Tell him everything, and go home with him", "Deny it. Laugh at him. Ask who has been telling him stories", g.escapeReady ? "Ask for a day to think, and use the escape plan tonight" : "Ask for a day to think, and run for the Embassy"});
        } else summons();
        return;
    }
    if (g.westNext >= 0 && g.day >= g.westNext && g.day > g.busyUntil && !onLeave(g.day)) {
        int agents = 0;
        for (auto& p : g.persons) if (p.stage == AGENT && p.handler == 0) agents++;
        std::string dist = T().district[r().n(8)];
        addDecision(DK_WEST, 3, "Evening: a flat in " + dist,
                    g.westMan + " let you in, as always, and put the kettle on, as always. The microphones are in the lamp; you have never asked. " + fstr("It is your %d", g.westMeets + 1)
                        + std::string(g.westMeets == 0 ? "st" : g.westMeets == 1 ? "nd" : g.westMeets == 2 ? "rd" : "th") + " meeting.\n\n"
                        + "What do you give them tonight?" + (g.westSit ? "  (They have agreed to sit on what you give them until you are out.)" : "  (They act on what you give them.)"),
                    {"Your station: its officers, what they do and how they do it",
                     T().role >= 2 ? "Moscow's cables and plans: you see all of them now" : "Moscow's cables and plans, as much as reaches you",
                     fstr("The names of your agents (%d)", agents),
                     g.escapeReady ? "Nothing tonight. Talk, and go over the escape plan again" : "Nothing tonight. Ask them for an escape plan, and rehearse it"});
    }
}

void Sim::westDecide(const Decision& d, int option) {
    if (d.ref == 1) {                                     // a lunch
        if (option == 0) {
            g.westLunch++;
            g.westNext = g.day + 7 + r().n(8);
            if (g.you.covered[1] && pct(30)) addMolehunt(10);
        } else {
            g.west = 0;
            if (pct(35)) pend(g.day + 30 + r().n(150), P_SECRET, 0, 3);       // he reports that you lunched with him
        }
        return;
    }
    if (d.ref == 2) {                                     // the offer
        if (option == 2 && d.title.rfind("Their answer", 0) == 0) {     // you went to them, and lost your nerve
            g.west = 0;
            if (pct(20)) pend(g.day + 30 + r().n(120), P_SECRET, 0, 3);
            return;
        }
        if (option == 2) {
            g.west = 0;
            g.standRez = clampf(g.standRez - 6, 0, 100); g.paperwork += 6;
            cable("Line KR", "Your report, late", "Your report of an approach is noted, and so is its date. You will explain in writing why it was not made at the first contact. You will not see the man again.\n\nLINE KR");
            return;
        }
        g.west = 2;
        g.westMotive = option;
        g.westCode = WCODES[r().n(8)];
        g.westNext = g.day + 21 + r().n(14);
        g.westMeets = 0;
        cable(g.westMan, "Thursday", "A postcard of the cathedral, unsigned. On the back, in pencil: 'Welcome. We will call you " + g.westCode + ".' And a telephone number you are to learn by heart and burn.");
        addDecision(DK_WEST, 4, "What they do with it",
                    "Before you left, " + g.westMan + " asked one more thing. What you give them can be used (officers expelled, agents arrested, plans countered) and every use of it is a thread "
                    "that leads back to the few who knew. Or they can sit on it, use it only to understand, and wait until you are out.",
                    {"Use it. It is what it is for", "Sit on it until I am out"});
        return;
    }
    if (d.ref == 4) { g.westSit = option == 1; return; }
    // d.ref == 3: an evening in the flat
    g.westMeets++;
    g.westNext = g.day + 28 + r().n(15);
    float mult = g.westSit ? 0.6f : 1.f, mh = g.westSit ? 0.4f : 1.f;
    if (g.you.covered[2] && pct(25 + g.you.heat / 4)) addMolehunt(12);                 // somebody saw you go in
    if (g.westMotive == 1) g.westMoney += P(150);
    switch (option) {
        case 0: g.westValue += (12 + 3 * T().role) * mult; addMolehunt(3 * mh);
            if (!g.westSit && pct(25)) {                  // they act: a colleague is expelled
                std::vector<Officer*> c;
                for (auto& o : g.officers) if (!o.gone && (o.role == ROLE_COLLEAGUE || o.role == ROLE_SUB)) c.push_back(&o);
                if (!c.empty()) {
                    Officer* o = c[r().n((int)c.size())];
                    o->gone = true;
                    o->file.push_back(pad(fmtShort(g.day), 11) + "Declared persona non grata. The host government's note was precise.");
                    for (auto& p : g.persons) if (p.live() && p.handler == o->id) { p.handler = 0; if (p.stage == AGENT) schedule(p); }
                    cable(T().role == 3 ? "Centre" : "Rezident", "Expulsion of " + o->title(), o->title() + " has been declared persona non grata. The note names his operational activity in detail. Somebody knew a great deal.");
                    addMolehunt(10);
                }
            }
            break;
        case 1: g.westValue += (8 + 8 * T().role) * mult; addMolehunt(5 * mh); break;
        case 2: {
            int n = 0;
            for (auto& p : g.persons) {
                if (p.stage != AGENT || p.handler != 0 || controlled(p)) continue;
                n++;
                if (!g.westSit) { p.suspicion = std::max(p.suspicion, 70.f); p.knownAdv = true; }
            }
            g.westValue += 10.f * n * mult;
            addMolehunt((g.westSit ? 3.f : 8.f) * n);
            break;
        }
        case 3: g.escapeReady = true; break;
        default: break;
    }
}

/** You have come back from the dacha, or out of a friend's flat, and tonight you go. */
void Sim::escapeBegin(int bonus) {
    g.escapeStage = 1;
    g.escapeTries = 0;
    g.escapeMod = bonus;
    addDecision(DK_ESCAPE, 1, "The watchers",
                "There is a car outside your building, and another at the corner, and they no longer trouble to hide. The signal is to be given at half past seven, at the corner by the bakery, "
                "and the men in the cars must not be with you when you give it.",
                {"Go running, as you do every evening, and leave them on the paths in the park", "Lose them in the crowds of the department store", "The metro: change three times, and get off as the doors close"});
}

void Sim::escapeDecide(const Decision& d, int option) {
    if (d.ref == 1) {
        float shake = 45 + g.you.tradecraft * 0.35f + (option == 0 ? 10 : option == 2 ? 5 : 0) - g.you.heat * 0.15f;
        bool shook = pct(shake);
        g.escapeMod += shook ? 15 : -15;
        g.escapeStage = 2;
        addDecision(DK_ESCAPE, 2, "The signal",
                    std::string(shook ? "By the time you reached the corner nobody was behind you, as far as you could tell. " : "You could not be sure. A man in a raincoat had been on the same platform twice. ")
                        + "You stood at the corner by the bakery with the carrier bag from the shop you had been told to name, at half past seven, and waited, and tried to look like a man waiting for nobody.",
                    {"Wait"});
        return;
    }
    if (d.ref == 2) {
        bool seen = g.escapeReady ? pct(82 - g.escapeTries * 10) : pct(10);
        if (seen) {
            g.escapeStage = 3;
            addDecision(DK_ESCAPE, 3, "The chocolate bar",
                        "At twenty-five to eight a man in a grey cap walked past, eating a chocolate bar. He looked straight through you. The signal had been seen.\n\n"
                        "Three days later you took the overnight train north, and in the morning a car stopped at a lay-by you had memorised. Then the boot of another car, a blanket, "
                        "the smell of petrol, and a small bottle of pills 'for the frontier'.",
                        {"Take the pills, as they told you", "Stay awake. You want to know what happens to you"});
        } else {
            g.escapeTries++;
            addDecision(DK_ESCAPE, 2, "Nobody came",
                        "Half past seven came and went, and eight. Nobody walked past eating anything. A woman with a pram looked at you, and away.\n\n"
                        "The plan says: the same corner, the same hour, next week. The men in the cars will be there next week too.",
                        {"Try again next week", "Walk into the British Embassy tomorrow morning, past the militia at the gate"});
        }
        return;
    }
    if (d.ref == 3 || d.ref == 4) {
        float ok = d.ref == 4 ? 18 : 62 + g.escapeMod * 0.6f + (option == 0 ? 6 : -4) - g.escapeTries * 6;
        bool out = pct(clampf(ok, 5, 92));
        g.west = 3;
        g.escapeStage = 0;
        if (out) {
            finishCareer("DEFECTOR",
                         std::string(d.ref == 4 ? "The militiaman at the gate looked at your diplomatic card for a long moment, and let you through. Inside, a young man with a public-school voice listened to you for three minutes and went to fetch somebody older. "
                                                : (option == 0 ? "You slept through most of it. You woke at the frontier to dogs, and music turned up loud on the car radio, and someone outside laughing at a joke you could not hear. "
                                                               : "You heard all of it: the dogs at the frontier, the music turned up loud, the boots on the gravel beside your head, the laugh of a guard at a joke you could not hear. "))
                             + "Then the road changed under the wheels, and somebody tapped twice on the lid of the boot.\n\n"
                             "In Moscow you were tried in your absence and sentenced to death. Your family was kept there, as a hostage to your silence, for six years.\n\n"
                             "Over the years that followed you were debriefed in a house in the country by people who called you " + g.westCode + fstr(", and once, privately, by a head of government. What you had given them was worth, they said, %d of whatever it is they count in.", (int)std::lround(g.westValue))
                             + (g.westMoney > 0 ? fstr(" There was an account waiting, with %d %s in it.", g.westMoney, T().currency) : ""));
        } else {
            finishCareer("LEFORTOVO",
                         std::string(d.ref == 4 ? "You did not reach the gate. Two men in civilian coats stepped out of a car and took an arm each, quite gently. "
                                                : "The car was stopped twenty kilometres short of the frontier. When the boot was opened there were torches, and a man you had once shared an office with. ")
                             + "\n\nThe investigation took eleven months. The court took a morning. In the West, a file marked " + g.westCode + " was closed, and a man who had lunched on Thursdays was posted somewhere quieter.");
        }
    }
}

void Sim::confrontDecide(const Decision& d, int option) {
    Officer* f = officer(d.ref);
    std::string fn = f ? f->title() : std::string("your friend");
    if (option == 0) {
        g.west = 3;
        finishCareer("A DESK IN THE ARCHIVES",
                     "You told " + fn + " everything, that night, with the bottle open after all. He kept his word, as far as it was his to keep. There was no trial. There was a long year of questions in a house outside Moscow, "
                     "and then a pension, a flat in a town you had never heard of, and a man in the flat below who never seemed to go to work.\n\nYour friend was promoted. You never saw him again.");
        return;
    }
    if (option == 1) {
        if (pct(35)) {
            g.molehunt = 45;
            cable(fn, "A note", "'Forget I came. I hope to God I was wrong.' He has asked to be moved to another station.");
            if (f) f->friendship = 20;
        } else summons();
        return;
    }
    escapeBegin(g.escapeReady ? 5 : -40);
    if (!g.escapeReady) {                                 // no plan: only the Embassy gate is left
        g.decisions.erase(std::remove_if(g.decisions.begin(), g.decisions.end(), [](const Decision& x) { return x.kind == DK_ESCAPE; }), g.decisions.end());
        addDecision(DK_ESCAPE, 4, "The Embassy gate", "There is no plan, no signal, no car. There is the British Embassy, on the embankment, and a militiaman at its gate.", {"Go"});
    }
}

/** Drinks with a colleague: a friend, and what friends say over a drink. */
std::string Sim::drinksWith(Officer& o) {
    if (o.gone) return "He is no longer here.";
    if (g.day - o.lastDrinks < 7) return o.title() + " has had drinks with you this week already. Friendship is not made in a hurry.";
    o.lastDrinks = g.day;
    money(-std::min(g.funds, P(3)), "Drinks with " + o.title());
    g.fatigue = std::min(100.f, g.fatigue + 4);
    drinkUp(3);
    float gain = rnd(6, 12) * (o.friendship > 60 ? 0.5f : 1.f);
    o.friendship = clampf(o.friendship + gain, 0, 100);
    std::string sb = "An evening with " + o.title() + ". ";
    sb += o.friendship >= 70 ? "You are friends now, the kind who would vouch for each other." : o.friendship >= 40 ? "He is becoming a friend." : "He is pleasant company, and careful.";
    // what he says
    if (g.west == 2 && g.molehunt >= 40 && pct(o.friendship)) sb += "\n\nLate in the evening he said that Directorate K has been asking questions in the station. 'Somebody is leaking. God knows who.'";
    else if (o.mole && pct(25)) sb += "\n\nHe asked a great many questions about your agents, in a friendly way. You told him little. You are not sure why.";
    else {
        static const char* const GOSSIP[] = {"He told you who in the station is drinking, and who is going home early.", "He thinks the Rezident will not last another year.",
                                             "He told you a long story about the GRU, which you suspect was about himself.", "He talked about his children, and about nothing else."};
        sb += std::string("\n\n") + GOSSIP[r().n(4)];
    }
    if (o.file.empty() || o.file.back().find("Drinks") == std::string::npos) o.file.push_back(pad(fmtShort(g.day), 11) + "Drinks with you.");
    return sb;
}
