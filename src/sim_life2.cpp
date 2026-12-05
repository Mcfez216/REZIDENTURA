// sim_life2.cpp - the officer's own life, and the station's year:
//   a trap baited for you personally; your health (the drinking, the heart, the ulcer, the doctor's orders);
//   a Western officer who wants to come over, and the work of getting him out; what the radio post on the roof
//   listens to; and the Embassy calendar (the Revolution, May Day, Victory Day, the New Year, the host's own day).
#include "sim.h"

static std::string upper2(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
static bool german2(int theatre) { return theatre == TH_VIENNA || theatre == TH_BERLIN1 || theatre == TH_BONN || theatre == TH_BERLIN2; }

// ============================================================================ new posting
void Sim::life2Posting() {
    g.honeyStage = 0; g.honeyNext = -1; g.honeyDay = -1; g.honeyName.clear();
    g.dfStage = 0; g.dfNext = -1; g.dfDay = -1; g.dfHide = 0; g.dfVerdict = -1; g.dfHelper.clear();
    g.radioOff = -1; g.radioLog.clear();
    if (g.radioMode < 0 || g.radioMode > 2) g.radioMode = 0;
}

// ============================================================================ health
std::string Sim::healthWords() const {
    float h = g.health;
    if (h >= 75) return "in good health";
    if (h >= 55) return "tired, but well enough";
    if (h >= 40) return "run down";
    if (h >= 25) return "unwell";
    return "ill";
}

std::string Sim::drinkWords() const {
    float d = g.drink;
    if (d < 15) return "you hardly drink";
    if (d < 35) return "you drink what the work requires";
    if (d < 55) return "you drink more than the work requires";
    if (d < 75) return "you drink every day";
    return "you are drinking heavily";
}

void Sim::healthDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY) return;
    g.drink = clampf(g.drink - 0.35f, 0, 100);
    if (g.fatigue > 70) g.drink = clampf(g.drink + 0.25f, 0, 100);          // a tired man drinks to sleep
    if (!g.wifeHere) g.drink = clampf(g.drink + 0.1f, 0, 100);
    float years = std::max(0.f, (g.day - dayOf(1968, 6, 1)) / 365.f);
    float target = 92 - g.drink * 0.45f - g.fatigue * 0.25f - years * 0.5f - ((g.ailments & 1) ? 8 : 0) - ((g.ailments & 2) ? 12 : 0);
    g.health = clampf(g.health + (target - g.health) * 0.03f, 5, 100);
    if (g.health < 45) g.fatigue = clampf(g.fatigue + (45 - g.health) * 0.04f, 0, 100);
    if (g.day <= g.busyUntil) return;
    // the ulcer: tiredness, worry and drink, for long enough
    if (!(g.ailments & 1) && g.fatigue > 70 && g.drink > 35 && pct(0.4f)) {
        g.ailments |= 1;
        g.busyUntil = std::max(g.busyUntil, g.day + 4); g.busyWhy = "in the Embassy sick bay with a stomach ulcer";
        g.fatigue = std::max(0.f, g.fatigue - 30);
        cable("The Embassy doctor", "Your stomach", "You have an ulcer. You will eat at regular hours, give up coffee and spirits, and spend the next five days lying down. "
              "You will not do the first and third, but I have written it down so that it is on your file and not on mine.\n\nDR. SOKOLOV");
        moment(MO_OTHER, "A stomach ulcer: five days in the sick bay");
        return;
    }
    // the heart
    if (g.health < 22 && pct((g.ailments & 2) ? 1.2f : 0.8f)) {
        bool second = g.ailments & 2;
        g.ailments |= 2;
        g.busyUntil = std::max(g.busyUntil, g.day + (second ? 20 : 12)); g.busyWhy = "in hospital after a heart attack";
        g.health = 45; g.fatigue = 0; g.drink = std::min(g.drink, 10.f);
        g.standCentre = clampf(g.standCentre - (second ? 8 : 4), 0, 100);
        cable("The Embassy doctor", "Your heart", std::string(second ? "A second infarction, and a worse one. " : "A small infarction. You were lucky: it happened in the corridor and not in a car on the way to a meeting. ")
              + "You are in the hospital the Embassy uses, under a name that is not yours, and you will stay there until I say otherwise. "
              "Centre has been told. Centre will now decide whether you are fit for operational work, and Centre will take my word for it.\n\nDR. SOKOLOV");
        moment(MO_OTHER, second ? "A second heart attack" : "A heart attack");
        return;
    }
    if (g.health < 38 && (g.healthNext < 0 || g.day >= g.healthNext)) {
        g.healthNext = g.day + 60 + r().n(40);
        for (auto& d : g.decisions) if (d.kind == DK_HEALTH) return;
        addDecision(DK_HEALTH, 0, "The Embassy doctor",
            "Dr. Sokolov stopped you on the stairs and took you into his room, which smells of ether and Bulgarian cigarettes. He listened to your chest for a long time.\n\n"
            "\"Your blood pressure is that of a man of sixty. You sleep four hours, you drink at every reception and after it, and your hands shake in the mornings. "
            "I can write you off sick for ten days now, or I can write you off for good next year. Choose.\"",
            {"Take the ten days' sick leave", "Promise him you will give up drink, and mean it", "Thank him, and carry on as before"});
    }
}

void Sim::healthDecide(int option) {
    if (option == 0) {
        g.busyUntil = std::max(g.busyUntil, g.day + 9); g.busyWhy = "on sick leave, by the doctor's orders";
        g.health = clampf(g.health + 22, 0, 100); g.fatigue = 0; g.drink = clampf(g.drink - 15, 0, 100);
        g.standRez = clampf(g.standRez - 2, 0, 100);
        say("  THE DOCTOR. Ten days at the Embassy's dacha by the sea, with the deputy minding your cases. You slept twelve hours the first night.");
    } else if (option == 1) {
        g.drink = 3; g.health = clampf(g.health + 6, 0, 100);
        g.standRez = clampf(g.standRez - 1, 0, 100);
        say("  THE DOCTOR. Mineral water at receptions from now on. Your colleagues have noticed; one of them asked, not quite joking, whether you are ill or whether you are being careful.");
    } else say("  THE DOCTOR. He wrote something in your file and did not show you what.");
}

/** A reception, a lunch, a meeting in a bar: what it does to the officer. */
void Sim::drinkUp(float d) { if (!training()) g.drink = clampf(g.drink + d, 0, 100); }

// ============================================================================ a trap baited for you
void Sim::honeyDawn() {
    if (training() || g.scenario || g.illegal || g.phase != PH_PLAY || g.honeyStage >= 9) return;
    if (g.honeyStage == 0) {
        if (g.honeyNext < 0) { g.honeyNext = g.day + 120 + r().n(260); return; }
        if (g.day < g.honeyNext || g.day <= g.busyUntil) return;
        g.honeyNext = g.day + 300 + r().n(300);
        if (!pct(g.wifeHere ? 55 : 85)) return;
        for (auto& d : g.decisions) if (d.kind == DK_HONEY) return;
        const auto& names = T().female;
        g.honeyName = names.empty() ? std::string("Eva") : std::string(names[(size_t)r().n((int)names.size())]);
        g.honeyStage = 1;
        addDecision(DK_HONEY, 1, "An interpreter at the reception",
            "At last night's reception the interpreter at the Deputy Minister's elbow was " + g.honeyName + ": thirty, clever, and interested, it seemed, in you. "
            "She laughed at the right places, knew your country's novels better than you do, and when the Deputy Minister moved on she stayed. "
            "Before she left she said she swims at the same baths as you on Wednesday mornings, which you had not known, and which nobody should know.\n\n"
            + std::string(g.wifeHere ? "Your wife was at the other end of the room, and saw you talking." : "Your wife is at home in Moscow."),
            {"Keep your distance: change your baths", "Report her to Line KR this morning", "See her again: she may be useful, and she is good company"});
        return;
    }
    if (g.honeyDay < 0 || g.day < g.honeyDay) return;
    for (auto& d : g.decisions) if (d.kind == DK_HONEY) return;
    if (g.honeyStage == 2) {
        addDecision(DK_HONEY, 2, "Wednesdays with " + g.honeyName,
            "You have seen " + g.honeyName + " four times now: the baths, a café, a walk in the park, and last week a flat she says belongs to a friend who is away. "
            "She asks nothing about your work. She asks about your childhood, and listens to the answers.\n\n"
            "An officer is trained to recognise this. An officer is also a man who is a long way from home.",
            {"End it now, before it is anything", "Go on seeing her"});
        g.honeyDay = -1;
    } else if (g.honeyStage == 3) {
        g.honeyDay = -1;
        addDecision(DK_HONEY, 3, "The photographs",
            "The man in the grey coat sat down on your bench in the park and put an envelope between you. In it: photographs of you and " + g.honeyName + ", in the flat that belongs to a friend, "
            "taken from a place in the wardrobe. They are very clear.\n\n"
            "\"Nobody need see them. Not your wife, not your Ambassador, not the men in Moscow who decide what becomes of officers who are careless. We ask for very little: a conversation, now and then.\"\n\n"
            "He will be on this bench again on Friday.",
            {"Go to Line KR at once and tell them everything", "Tell Line KR, and propose to play him back (an operational game)",
             "Say nothing to anybody, and let them do their worst", "Be on the bench on Friday"});
    }
}

void Sim::honeyDecide(const Decision& d, int option) {
    std::string res;
    if (d.ref == 1) {
        if (option == 0) { g.honeyStage = 0; res = "You swim at another baths now, at another hour. She was at the next reception, and did not look at you."; }
        else if (option == 1) {
            g.honeyStage = 9; g.paperwork += 2; g.standRez = clampf(g.standRez + 2, 0, 100); g.feats |= FEAT_HONEY;
            cable("Line KR", "Your report of the interpreter " + g.honeyName, "Noted, and correctly done. She is known to us: twice before, with two of our people in other cities, and the second did not report it. "
                  "You will avoid her. You will tell your wife nothing that you would not tell us.\n\nLINE KR");
            res = "Line KR took a statement and thanked you, which they do not often do.";
        } else {
            g.honeyStage = 2; g.honeyDay = g.day + 14 + r().n(14); drinkUp(4);
            if (g.wifeHere) g.home = clampf(g.home - 4, 0, 100);
            res = "You were at the baths on Wednesday. So was she.";
        }
    } else if (d.ref == 2) {
        if (option == 0) {
            if (pct(55)) { g.honeyStage = 3; g.honeyDay = g.day + 6 + r().n(8); res = "You told her it was over. She was not surprised. She was not, you realise afterwards, anything at all."; }
            else { g.honeyStage = 9; res = "You told her it was over. She cried, which you had not expected, and you never saw her again."; }
        } else {
            g.honeyStage = 3; g.honeyDay = g.day + 5 + r().n(8); drinkUp(5);
            if (g.wifeHere) g.home = clampf(g.home - 6, 0, 100);
            res = "Wednesday mornings, and some Saturdays. You tell yourself you are developing her.";
        }
    } else if (d.ref == 3) {
        g.honeyStage = 9;
        bool game = option == 1 && g.game == 0;
        if (option <= 1) g.feats |= FEAT_HONEY;
        if (option == 0 || (option == 1 && !game)) {
            g.standRez = clampf(g.standRez - 6, 0, 100); g.standCentre = clampf(g.standCentre - 4, 0, 100); g.paperwork += 5;
            if (g.wifeHere) g.home = clampf(g.home - 15, 0, 100);
            cable("Line KR", "Your report", "Your report and the photographs have gone to Centre. You were stupid, and then you were honest. Centre will remember both, in that order. "
                  "You will be interviewed again. Your wife has been told what she needs to be told.\n\nLINE KR");
            moment(MO_OTHER, "Reported a compromise by the other side to Line KR");
            res = "You went upstairs with the envelope. It was the worst hour of your career, and it was the right one.";
        } else if (game) {
            g.standRez = clampf(g.standRez - 3, 0, 100); g.paperwork += 5;
            if (g.wifeHere) g.home = clampf(g.home - 10, 0, 100);
            cable("Line KR", "Your report, and your proposal", "Your report and the photographs have gone to Centre with your proposal, and with this Line's support. "
                  "If they want conversations, they shall have them, and we shall write both sides.\n\nLINE KR");
            gameStart();
            moment(MO_OTHER, "Turned a compromise into an operational game");
            res = "On Friday you will be on the bench, with Line KR's words in your mouth.";
        } else if (option == 2) {
            g.dirt = clampf(g.dirt + 30, 0, 100);
            if (pct(40)) {
                if (g.wifeHere) g.home = clampf(g.home - 25, 0, 100);
                g.standRez = clampf(g.standRez - 8, 0, 100);
                res = "They did their worst. A copy came to the Rezident in the ordinary post" + std::string(g.wifeHere ? ", and another to your wife." : ".") + " Nobody has said anything to you yet.";
            } else res = "Nothing happened on Friday, or the Friday after. That is not the same as nothing happening.";
        } else {
            g.dirt = clampf(g.dirt + 20, 0, 100);
            if (g.west == 0) { westStart(); g.westLunch = 2; g.westNext = g.day + 3; }
            res = "You were on the bench on Friday. He was pleased with you, and talked about lunch.";
        }
    }
    say("  " + upper2(g.honeyName.empty() ? std::string("The interpreter") : g.honeyName) + ". " + res);
}

// ============================================================================ a Western officer who wants to come over
namespace {
const char* const DF_FIRST[] = {"Robert", "James", "Peter", "Michael", "Thomas", "Richard", "Edward", "William"};
const char* const DF_LAST[] = {"Hale", "Brennan", "Whitcombe", "Lindqvist", "Garrett", "Foley", "Ashworth", "Kessler"};
const char* const DF_FIRST_DE[] = {"Klaus", "Jürgen", "Hans-Peter", "Wolfgang", "Dieter", "Rainer"};
const char* const DF_LAST_DE[] = {"Hartung", "Wenzel", "Brandes", "Kohlhaas", "Rieger", "Seidel"};
}

static const char* dfService(int theatre) {
    switch (theatre) {
        case TH_LONDON: return "the Secret Intelligence Service";
        case TH_BONN: return "the Federal Intelligence Service (BND)";
        case TH_BERLIN1: case TH_BERLIN2: return "the Federal Office for the Protection of the Constitution";
        case TH_HELSINKI: return "the CIA station at the American Embassy";
        case TH_PARIS: return "the DST";
        case TH_ROME: return "the CIA station at the Via Veneto";
        default: return "the CIA";
    }
}

void Sim::defectorDawn() {
    if (training() || g.scenario || g.illegal || g.phase != PH_PLAY) return;
    if (g.dfStage == 0) {
        if (g.dfNext < 0) { g.dfNext = g.day + 220 + r().n(400); return; }
        if (g.day < g.dfNext || g.day <= g.busyUntil) return;
        g.dfNext = g.day + 700 + r().n(500);
        for (auto& d : g.decisions) if (d.kind == DK_DEFECT) return;
        bool de = german2(g.theatre);
        g.dfName = de ? std::string(DF_FIRST_DE[r().n(6)]) + " " + DF_LAST_DE[r().n(6)] : std::string(DF_FIRST[r().n(8)]) + " " + DF_LAST[r().n(8)];
        g.dfService = dfService(g.theatre);
        g.dfGenuine = pct(58);
        g.dfStage = 1;
        addDecision(DK_DEFECT, 1, "A man who wants to come over",
            "A letter came in the Embassy's ordinary post, addressed to you by your real name. It is from " + g.dfName + ", who says he is an officer of " + g.dfService
            + ", and gives three facts about his own service's work against this Embassy to prove it. Two of them Line KR can confirm at once.\n\n"
            "He says he wants to come to the Soviet Union: for good, with what he knows in his head and in a suitcase. He will be at a cinema on Saturday, in the back row.\n\n"
            "A real defector from a Western service is the best thing that can happen to a station. A false one is the worst.",
            {"Meet him, and ask Centre to check him before anything else", "Meet him, and bring him straight into the Embassy", "Ignore it: it is a provocation"});
        return;
    }
    if (g.dfDay < 0 || g.day < g.dfDay) return;
    for (auto& d : g.decisions) if (d.kind == DK_DEFECT) return;
    if (g.dfStage == 2) {                                       // Centre's answer
        g.dfDay = -1;
        bool right = pct(80);
        g.dfVerdict = (g.dfGenuine == right) ? 1 : 0;        // 1 Centre believes him
        addDecision(DK_DEFECT, 2, "Centre's answer on " + g.dfName,
            std::string("Directorate K has checked what " + g.dfName + " gave you against its own files.\n\n")
            + (g.dfVerdict ? "\"What he says is true, as far as we can check it, and some of it we could not have known from anybody else. We think he is what he says he is.\""
                           : "\"Too much of what he says is true, and none of it costs his service anything. We think he was sent.\"")
            + "\n\nCentre leaves the decision to the station. He has been waiting a week, and is becoming frightened.",
            {"Bring him in", "Let him go: tell him there is nothing for him here"});
    } else if (g.dfStage == 3) {
        g.dfDay = -1;
        addDecision(DK_DEFECT, 3, "Getting " + g.dfName + " out",
            g.dfName + " has been hidden for " + (g.dfHide == 0 ? "four days in a room at the top of the Embassy, where the police cannot go but can see the windows." : "four days in a safe flat on the edge of the city.")
            + " His service will have noticed by now that he has not come to work. The local service will be watching the airport, the ports and the Embassy's cars.\n\n"
              "There are three ways out.",
            {"A diplomatic car to the frontier, with him in a crate in the boot", "A Soviet ship in the port, as a sick seaman", "Hand him to the GRU neighbours, and their route"});
    }
}

void Sim::defectorDecide(const Decision& d, int option) {
    std::string res;
    if (d.ref == 1) {
        if (option == 0) { g.dfStage = 2; g.dfDay = g.day + 5 + r().n(6); g.paperwork += 3; res = "You met him in the back row. He gave you more, and you sent all of it to Centre."; }
        else if (option == 1) { g.dfStage = 3; g.dfHide = 0; g.dfDay = g.day + 3 + r().n(3); heat(8); res = "He came out of the cinema with you and into the Embassy by the garage. There is no going back for him now, or for you."; }
        else {
            g.dfStage = 0;
            if (g.dfGenuine && pct(50)) {
                pend(g.day + 20 + r().n(30), P_LOSTOFFER, 0, 0);
                res = "You did not go. He did not write again, to you.";
            } else res = "You did not go. The back row at the cinema, Line KR learned later, had been full of men with nothing to watch.";
        }
    } else if (d.ref == 2) {
        if (option == 0) {
            g.dfStage = 3; g.dfDay = g.day + 3 + r().n(3);
            g.dfHide = pct(50) ? 0 : 1;
            heat(5);
            res = std::string("He is yours now. ") + (g.dfHide == 0 ? "He came in by the garage, and the Embassy is his country for the next few days." : "He is in a safe flat, with an officer at the door and orders not to go to the window.");
        } else { g.dfStage = 0; res = "You told him there was nothing for him. He looked at you for a long time, and went."; }
    } else if (d.ref == 3) {
        int chance = option == 0 ? 62 : option == 1 ? 70 : 66;
        if (g.dfHide == 0 && option == 0) chance -= 10;           // the police watch the Embassy's cars
        if (g.dfHide == 1 && option == 1) chance += 6;
        if (T().friends) chance += 10;
        if (option == 2) chance += (int)((g.gru - 50) * 0.3f);
        if (!g.dfHelper.empty()) chance += 15;                       // a colleague at the other end has the reception ready
        g.dfHelper.clear();
        chance += (int)((g.standRez - 50) * 0.1f);
        bool out = pct((float)chance);
        g.dfStage = 0;
        if (out && g.dfGenuine) {
            g.standCentre = clampf(g.standCentre + 12, 0, 100); g.standRez = clampf(g.standRez + 6, 0, 100);
            g.totValue += 180; g.mValue += 180;
            if (option == 2) g.gru = clampf(g.gru + 6, 0, 100);
            g.dfDone++;
            moment(MO_OTHER, "Brought out a defector from " + g.dfService + ": " + g.dfName);
            cable("Centre", "The arrival of " + g.dfName, g.dfName + " is in Moscow, and is talking. What he has told us in the first week is worth more than some stations give in a year. "
                  "Centre thanks you, and will say so in the proper form.\n\nCENTRE");
            extra(upper2(g.dfService.find("CIA") != std::string::npos ? "AMERICAN OFFICIAL MISSING" : "SECURITY MAN VANISHES"),
                  "An official of " + g.dfService + " has not been seen for ten days, and his flat was found empty. Officials refused to say whether he had gone East.",
                  "BEAMTER VERSCHWUNDEN", g.dfName + ", Beamter des Nachrichtendienstes, ist seit zehn Tagen verschwunden. Die Behörden wollen nicht sagen, ob er sich in den Osten abgesetzt hat.");
            res = "He is out. The crate, or the ship, or the neighbours' route, worked. He was in Moscow two days later.";
        } else if (out) {
            g.standCentre = clampf(g.standCentre + 4, 0, 100);
            moment(MO_OTHER, "Brought out a defector: " + g.dfName);
            g.dfVerdict = 2;                                            // the truth will come out
            g.dfDay = g.day + 120 + r().n(120);
            g.dfStage = 4;
            res = "He is out, and in Moscow. Centre is pleased, for now.";
        } else {
            heat(g.dfGenuine ? 14 : 20);
            g.standCentre = clampf(g.standCentre - (g.dfGenuine ? 6 : 9), 0, 100); g.standRez = clampf(g.standRez - 5, 0, 100);
            moment(MO_OTHER, "Failed to bring out " + g.dfName);
            extra("RUSSIANS IN BORDER INCIDENT", "Police stopped a car with diplomatic plates near the frontier yesterday and found a man in a packing case. He is said to be a government official.",
                  "ZWISCHENFALL AN DER GRENZE", "Die Polizei hielt gestern nahe der Grenze einen Wagen mit Diplomatenkennzeichen an und fand einen Mann in einer Kiste. Er soll Regierungsbeamter sein.");
            res = g.dfGenuine ? "They were waiting. He is in prison, and will be for a long time, and his service knows how he got there."
                              : "They were waiting, with cameras. He was theirs from the beginning, and the whole business was written for the newspapers.";
        }
    }
    say("  " + upper2(g.dfName.empty() ? std::string("The defector") : g.dfName) + ". " + res);
}

/** After a false defector has been in Moscow for some months, Directorate K finds him out. */
void Sim::defectorLate() {
    if (g.dfStage != 4 || g.dfDay < 0 || g.day < g.dfDay) return;
    g.dfStage = 0; g.dfDay = -1;
    g.standCentre = clampf(g.standCentre - 7, 0, 100);
    cable("Centre", "The case of " + g.dfName, g.dfName + ", whom your station brought out, has been found to be an officer still loyal to his service, sent to us to mislead. "
          "Several of the things he told us were believed, and acted on. Centre does not blame the station alone; Centre does not forget either.\n\nCENTRE");
}

// ============================================================================ the radio post on the roof
const char* const RADIO_MODE_LABEL[3] = {"The watchers' radio nets", "The police and the army", "The government's telex lines"};

bool Sim::radioWorking() const { return !(g.radioOff >= 0 && g.day <= g.radioOff); }

std::string Sim::setRadioMode(int m) {
    if (m < 0 || m > 2) return "No such task.";
    if (m == g.radioMode) return "The post is already on that.";
    g.radioMode = m;
    static const char* const WHY[3] = {
        "The post will listen to the watchers' nets: the morning summary will say where their teams are working.",
        "The post will listen to the police and army nets. The morning summary will be thinner; what it hears goes to Centre.",
        "The post will work the government telex lines. There will be no morning summary of the watchers. What it takes goes to Centre, and Centre values it."};
    return WHY[m];
}

/** How sure the morning summary is of the watchers' districts, by what the post is listening to. */
float Sim::radioHitChance() const {
    if (!radioWorking()) return 0;
    return g.radioMode == 0 ? 78.f : g.radioMode == 1 ? 45.f : 0.f;
}

void Sim::radioDawn() {
    if (training() || g.scenario || g.illegal || g.phase != PH_PLAY) return;
    if (!radioWorking()) return;
    auto log = [&](const std::string& s) {
        g.radioLog.push_back(fmtShort(g.day) + ": " + s);
        if (g.radioLog.size() > 30) g.radioLog.erase(g.radioLog.begin());
    };
    if (pct(0.25f)) {
        g.radioOff = g.day + 3 + r().n(5);
        log("receiver fault; the technicians expect it back in a few days");
        return;
    }
    float exposure = g.radioMode == 2 ? 0.30f : g.radioMode == 1 ? 0.18f : 0.10f;
    if (pct(exposure)) {
        g.radioOff = g.day + 10 + r().n(20);
        g.standRez = clampf(g.standRez - 1, 0, 100);
        log("stood down: the host government has complained about the aerials");
        extra("THE AERIALS ON THE EMBASSY ROOF", "A forest of aerials on the roof of the Soviet Embassy has been the subject of a formal protest. The Embassy says they are for receiving Moscow television.",
              "ANTENNEN AUF DEM BOTSCHAFTSDACH", "Gegen die Antennen auf dem Dach der sowjetischen Botschaft ist formell protestiert worden. Die Botschaft sagt, sie dienten dem Empfang des Moskauer Fernsehens.");
        say("  THE RADIO POST is stood down while the aerials are \"repaired\": the host government has protested.");
        return;
    }
    if (g.radioMode == 1 && pct(7)) {
        static const char* const P[] = {"a police raid planned for Thursday on a flat in the old town", "an army exercise moved forward by a week",
                                        "the police guarding a visiting minister, and the route", "a special branch team detached to the airport for a week"};
        std::string what = P[r().n(4)];
        g.totValue += 6; g.mValue += 6; g.standCentre = clampf(g.standCentre + 0.5f, 0, 100);
        log("the police and army nets: " + what);
        say("  THE RADIO POST: from the police and army nets, " + what + ". Sent to Centre.");
    } else if (g.radioMode == 2 && pct(6)) {
        static const char* const P[] = {"the Foreign Ministry's instructions to its delegation at the disarmament talks", "a trade ministry's position on credits to the socialist countries",
                                        "the defence ministry's telex on a contract for radar", "the Prime Minister's office on the coming summit"};
        std::string what = P[r().n(4)];
        g.totValue += 14; g.mValue += 14; g.standCentre = clampf(g.standCentre + 1, 0, 100); g.paperwork += 1;
        log("the telex lines: " + what);
        say("  THE RADIO POST: from the telex lines, " + what + ". Sent to Centre (one hour of your time).");
    }
}

// ============================================================================ the Embassy calendar
namespace {
struct Holiday { int m, d; const char* name; int kind; };   // kind: 0 Soviet reception, 1 Embassy party, 2 the neighbours, 3 the host's day
const Holiday HOLIDAYS[] = {
    {1, 1, "New Year: the Embassy party", 1},
    {2, 23, "Soviet Army Day: the military attaché's reception", 2},
    {5, 1, "May Day: the Embassy picnic", 1},
    {5, 9, "Victory Day: the veterans' reception", 0},
    {11, 7, "The anniversary of the Revolution: the great reception", 0},
    {12, 20, "The Day of the Chekist: drinks at the station", 1},
};
struct HostDay { int theatre, m, d; const char* name; };
const HostDay HOSTDAYS[] = {
    {TH_LONDON, 6, 10, "The Queen's Official Birthday: a garden party"},
    {TH_VIENNA, 10, 26, "Austria's National Day: the Chancellor's reception"},
    {TH_WASHINGTON, 7, 4, "Independence Day: the State Department's reception"},
    {TH_BONN, 6, 17, "The Day of German Unity: the Federal President's reception"},
    {TH_DELHI, 1, 26, "Republic Day: the parade on Rajpath, and the reception"},
    {TH_BERLIN1, 10, 7, "The GDR's Republic Day: the reception at the Palace"},
    {TH_BERLIN2, 10, 7, "The GDR's Republic Day: the reception at the Palace"},
    {TH_ROME, 6, 2, "Italy's Republic Day: the President's garden party at the Quirinale"},
    {TH_PARIS, 7, 14, "Bastille Day: the parade, and the President's garden party at the Elysée"},
    {TH_HELSINKI, 12, 6, "Finland's Independence Day: the reception at the Presidential Palace"},
};
}

std::string Sim::holidayOn(int day) const {
    Date d = dateOf(day);
    for (auto& h : HOLIDAYS) if (h.m == d.m && h.d == d.d) return h.name;
    for (auto& h : HOSTDAYS) if (h.theatre == g.theatre && h.m == d.m && h.d == d.d) return h.name;
    return "";
}

std::vector<std::pair<int, std::string>> Sim::holidaysAhead(int days) const {
    std::vector<std::pair<int, std::string>> v;
    for (int k = 0; k <= days; k++) { std::string s = holidayOn(g.day + k); if (!s.empty()) v.push_back({g.day + k, s}); }
    return v;
}

void Sim::calendarDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY) return;
    Date d = dateOf(g.day);
    int kind = -1;
    const char* name = nullptr;
    for (auto& h : HOLIDAYS) if (h.m == d.m && h.d == d.d) { kind = h.kind; name = h.name; }
    for (auto& h : HOSTDAYS) if (h.theatre == g.theatre && h.m == d.m && h.d == d.d) { kind = 3; name = h.name; }
    if (kind < 0) return;
    if (d.m == 11 && d.d == 7 && !g.illegal) { drinkUp(8); return; }     // the great reception has its own scene (sim_world.cpp)
    if (g.illegal) {
        if (kind == 0 || (d.m == 1 && d.d == 1)) say(std::string("  ") + name + ". Not for you: you drank to it alone, in the kitchen, with the radio low.");
        return;
    }
    bool busy = g.day <= g.busyUntil;
    std::string sb = std::string("  THE CALENDAR: ") + name + ". ";
    if (busy) { say(sb + "You were not there."); return; }
    switch (kind) {
        case 0:
            drinkUp(8); g.fatigue = clampf(g.fatigue + 5, 0, 100); g.cover = std::min(100.f, g.cover + 1.5f);
            sb += "Six hundred guests, vodka and caviar, and the local service's photographers at the gate. ";
            if (pct(35)) { say(sb + "Somebody worth knowing was there."); spot(pct(50) ? POLITICAL : SCITECH, "at the Embassy reception", 0); return; }
            sb += "You worked the room until midnight and found nobody you did not already know.";
            break;
        case 1:
            drinkUp(d.m == 5 ? 2 : 6);
            g.home = clampf(g.home + (g.wifeHere ? 4 : 1), 0, 100);
            g.fatigue = clampf(g.fatigue - (d.m == 5 ? 6 : 0), 0, 100);
            g.standRez = clampf(g.standRez + 0.5f, 0, 100);
            sb += d.m == 1 ? (g.kids.empty() ? "Champagne at midnight, the Ambassador's speech, and Grandfather Frost for the children." : "Champagne at midnight, and Grandfather Frost for the children, yours among them.")
                  : d.m == 5 ? "A day in the country with the whole colony, and football against the trade mission."
                             : "Toasts to Felix Edmundovich, and to the absent. The Rezident made a speech and nobody listened to it.";
            break;
        case 2:
            drinkUp(6); g.gru = clampf(g.gru + 3, 0, 100);
            sb += "The neighbours' party, which is always louder than ours. Relations with the GRU are a little warmer this morning.";
            break;
        default:
            drinkUp(4); g.fatigue = clampf(g.fatigue + 4, 0, 100); g.cover = std::min(100.f, g.cover + 2);
            sb += "The whole diplomatic corps, in its best clothes. ";
            if (pct(30)) { say(sb + "You met somebody new."); spot(POLITICAL, "at the host's national day reception", 0); return; }
            sb += "Polite conversation and nothing more.";
    }
    say(sb);
}

// ============================================================================ each morning
void Sim::life2Dawn() {
    calendarDawn();
    healthDawn();
    radioDawn();
    honeyDawn();
    defectorDawn();
    defectorLate();
}

// ============================================================================ the darkroom and the pad: the officer's own hands
bool Sim::canDarkroom(const Roll& x) const {
    return !x.oral && !x.tech && (x.state == R_YOU || x.state == R_LAB);     // on the course too: the instructor watches
}

std::string Sim::darkroom(Roll& x, int score) {
    if (!canDarkroom(x)) return "Only film waiting for the laboratory can be developed by hand.";
    score = std::max(0, std::min(100, score));
    g.darkroomBest = std::max(g.darkroomBest, score);
    g.fatigue = clampf(g.fatigue + 2, 0, 100);
    x.state = R_READY; x.stateDay = g.day;
    std::string res;
    if (score >= 80) { x.value *= 1.08f; res = "Every frame sharp, the stamps and the initials legible. The technical officer looked at the prints and asked who had taught you."; }
    else if (score >= 50) res = "Good enough: the text is legible, and Centre will read it.";
    else if (score >= 25) { x.value *= 0.85f; res = "Some frames are thin and grey. The text can be read, with a glass, by somebody patient."; }
    else { x.value *= 0.5f; res = "The film is fogged on half its length. What is left is in the pouch, with an apology."; }
    if (training()) {
        if (score >= 80) g.you.tradecraft = std::min(92.f, g.you.tradecraft + 0.5f);
        return fstr("Exercise film developed in the School's darkroom (%d/100). ", score) + res + " The instructor: \""
               + (score >= 80 ? "That is how it is done. You will not always have a technician." : score >= 50 ? "Adequate. Watch the temperature of the developer." : "In the field that film would have been the agent's life. Again.") + "\"";
    }
    return fstr("Material No. %d developed in the station's darkroom (%d/100). ", x.id, score) + res;
}

bool Sim::canPad() const { return (training() || !g.outQ.empty()) && g.padDay != g.day; }

std::string Sim::cipherByHand(int score) {
    if (training()) {                                 // on the course the cable is an exercise, and the instructor marks it
        if (g.padDay == g.day) return "One exercise a day. The instructor has other students.";
        g.padDay = g.day;
        score = std::max(0, std::min(100, score));
        if (score >= 85) g.you.tradecraft = std::min(92.f, g.you.tradecraft + 0.5f);
        return fstr("Exercise cable enciphered by hand (%d/100). The instructor: \"", score)
               + (score >= 85 ? std::string("Clean. The cipher clerks will love you, and they love nobody.") : score >= 50 ? std::string("Two groups wrong. At the station that is a cable Centre cannot read.") : std::string("Subtract, do not add. Without carrying. Again, tomorrow.")) + "\"";
    }
    if (g.outQ.empty()) return "The cipher queue is empty.";
    if (g.padDay == g.day) return "You have already sat with the pad today. The cipher clerk would like his room back.";
    g.padDay = g.day;
    score = std::max(0, std::min(100, score));
    g.fatigue = clampf(g.fatigue + 3, 0, 100);
    if (score < 50) {
        g.paperwork += 1;
        return fstr("You enciphered it yourself (%d/100), and made mistakes in the groups. The clerk found them, and the cable goes with the rest tonight.", score);
    }
    int limit = score >= 85 ? 220 : 150, done = 0, sent = 0;
    while (!g.outQ.empty() && done + g.outQ.front().groups <= limit) {
        OutCable c = g.outQ.front();
        g.outQ.erase(g.outQ.begin());
        done += c.groups; sent++;
        sendCable(c);
    }
    if (sent == 0) return fstr("The first cable in the queue is %d groups: more than one sitting with the pad will take. It goes with the rest tonight.", g.outQ.front().groups);
    g.padsDone++;
    return fstr("You enciphered %d cable%s yourself (%d groups, %d/100) and handed %s straight to the radio room. Centre has %s today, outside the station's allotment.",
                sent, sent == 1 ? "" : "s", done, score, sent == 1 ? "it" : "them", sent == 1 ? "it" : "them");
}

/** The doctor's view, which is the truth or near it. */
std::string Sim::seeDoctor() {
    if (training()) return "Not on the course.";
    if (g.health < 38) {
        for (auto& d : g.decisions) if (d.kind == DK_HEALTH) return "The doctor is waiting for your answer (see the decision).";
        g.healthNext = g.day - 1;
        healthDawn();
        for (auto& d : g.decisions) if (d.kind == DK_HEALTH) return "Dr. Sokolov examined you, and did not like what he found. He has something to say to you (see the decision).";
    }
    std::string sb = "Dr. Sokolov examined you. \"You are " + healthWords() + ". As to drink: " + drinkWords() + ".";
    if (g.drink >= 45) sb += " Cut it down, or it will cut you down.";
    else if (g.fatigue >= 60) sb += " You need sleep more than you need medicine.";
    else if (g.health >= 75) sb += " Go away and stop wasting my time.";
    else sb += " Rest on Sundays. Actually rest.";
    return sb + "\"";
}
