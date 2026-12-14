// sim_service.cpp - the service around you: Centre's line as the leadership changes, a defector who knew your agents,
// decorations for what you have done, the illegal in your city whom you keep supplied (Line N), and the interrogation
// that follows an arrest (an illegal's, by the adversary) or a recall under a cloud (a debrief by Directorate K).
#include "sim.h"
#include "content.h"
#include <algorithm>

static std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
static bool has(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// ============================================================================ Centre's line
// What Centre values most changes with the men at the top: RYAN under Andropov, technology under Gorbachev's
// "acceleration", and from Kryuchkov's appointment the West's real intentions. Material in the line counts for more.
namespace {
struct LineT { int y, m, d, sector; const char* title; const char* text; };
const LineT LINES[] = {
    {1981, 5, 15, MILITARY, "Centre's line: the military threat",
     "The Chairman has made the detection of preparations for a nuclear missile attack the first task of every station. "
     "Until further notice, military material is read first and counts for more in the assessment of every officer. Political reporting is not wanted for its own sake.\n\nCENTRE"},
    {1985, 3, 20, SCITECH, "Centre's line: science and technology",
     "The new leadership has set the economy the task of acceleration, and the service the task of helping it. "
     "Until further notice, scientific and technical material (designs, processes, samples, the embargo lists and the ways round them) counts for more in the assessment of every officer.\n\nCENTRE"},
    {1988, 10, 1, POLITICAL, "Centre's line: the adversary's intentions",
     "The new Chairman requires to know what the adversary really intends towards our reforms: whether he means to help them, wait for them to fail, or hasten the failure. "
     "Until further notice, political material from inside the adversary's governments counts for more in the assessment of every officer.\n\nCENTRE"},
};
const int N_LINES = 3;
}

int Sim::centreLine(int day) const {
    int line = -1;
    for (int i = 0; i < N_LINES; i++) if (day >= dayOf(LINES[i].y, LINES[i].m, LINES[i].d)) line = i;
    return line;
}
int Sim::centreLineSector(int day) const { int l = centreLine(day); return l < 0 ? -1 : LINES[l].sector; }

void Sim::centreLineDawn() {
    int l = centreLine(g.day);
    if (l < 0 || training() || g.scenario) return;
    if (has(g.histDone, 3000 + l)) return;
    g.histDone.push_back(3000 + l);
    if (centreLine(g.day - 1) == l) return;             // in force before this posting began: it is in the brief, not a cable
    cable("Centre", LINES[l].title, LINES[l].text);
}

std::string Sim::centreLineBrief() const {
    int s = centreLineSector(g.day);
    if (s < 0 || training()) return "";
    return std::string("CENTRE'S LINE: ") + SECTOR_LABEL[s] + ". Material in it counts for more.\n";
}

// ============================================================================ a defector who knew your agents
std::string Sim::betrayal(const HistT& h) {
    bool london = g.theatre == TH_LONDON;
    if (london) extra("RUSSIANS EXPELLED: DEFECTOR NAMES 25", "Twenty-five Soviet officials were ordered to leave the country last night after a senior KGB officer who had worked secretly for Britain for many years was brought out of Moscow. "
                      "The Foreign Secretary told the House that the expelled men had been \"engaged in activities incompatible with their status\".", "", "");
    else extra("SOVIET OFFICIAL DEFECTS", "A senior official of the Soviet security service has defected to the West, according to reports from Rome. American officials would neither confirm nor deny that he is now in the United States.",
               "SOWJETISCHER GEHEIMDIENSTLER ÜBERGELAUFEN", "Ein hoher Offizier des sowjetischen Geheimdienstes ist nach Berichten aus Rom in den Westen übergelaufen. Amerikanische Stellen wollten nicht bestätigen, dass er sich in den Vereinigten Staaten aufhält.");
    if (london && !g.illegal) {
        float chance = clampf(6 + g.you.heat * 0.5f, 8, 70);
        if (pct(chance)) {
            endPosting(END_EXPELLED, "EXPELLED: " + upper(fmtDay(g.day)),
                       "The British government has today expelled twenty-five officials of the Embassy, the trade delegation and the press, on the information of a defector: "
                       "an officer of this rezidentura who had worked for them for years. Your name is on the list.\n\n"
                       "Whatever he knew of your agents, they now know. Your successor will be told which of them are still at liberty.");
            return "";
        }
    }
    std::vector<int> names;
    for (auto& p : g.persons)
        if (p.stage == AGENT && !p.codename.empty() && pct(london ? 45 : 30)) names.push_back(p.id);
    std::string head = london
        ? "The British have expelled twenty-five of our people, on the information of a defector who was, for years, an officer of this rezidentura. You are not on the list.\n\n"
        : "A senior officer of the department responsible for this country has gone over to the adversary in Rome. He read this station's traffic.\n\n";
    if (names.empty()) {
        return head + "So far as the record shows he knew none of your agents by name. Look at your own routines all the same: he knew how this station works.\n\n" + std::string(h.from == std::string("Centre") ? "CENTRE" : "REZIDENT");
    }
    for (int id : names) { g.betrayed.push_back(id); g.betrayedDay.push_back(g.day + 10 + r().n(40)); }
    addDecision(DK_BETRAYED, 0, "A defector may have named your agents",
        head + "Centre cannot tell you which of your agents he knew of. He may have known none; he may have known all. If he gave them, the adversary will not arrest them at once: "
        "it will watch them for a few weeks, to see whom they meet.\n\nWhat do you do?",
        {"Put every agent on ice for two months and warn them all by the emergency signal",
         "Bring out the most valuable agent now; put the rest on ice",
         "Carry on as before: he cannot have known them all, and the station has requirements to meet"});
    return head + "Instructions follow by separate cable.\n\nCENTRE";
}

void Sim::betrayedDecide(const Decision& d, int option) {
    (void)d;
    if (option == 2) {
        cable(T().chief, "The defector", "Noted. The station carries on. If any of your agents is arrested in the coming weeks, the damage report will say what was decided today.");
        return;
    }
    int bestId = -1; float best = -1;
    for (auto& p : g.persons) {
        if (p.stage != AGENT || p.codename.empty()) continue;
        p.tempo = 0;                                         // on ice
        p.commitment = clampf(p.commitment - 6, 0, 100);
        p.stress = clampf(p.stress + 10, 0, 100);
        if (p.tru[A_ACCESS] > best) { best = p.tru[A_ACCESS]; bestId = p.id; }
    }
    std::string text = "Every agent has been put on ice and warned. Collection stops for two months; the requirements will wait, and Centre knows why.";
    g.standCentre = clampf(g.standCentre - 2, 0, 100);
    if (option == 1 && bestId >= 0) {
        Person* p = person(bestId);
        p->stage = EXFILTRATED; p->tempo = 0;
        clearAppointments(*p);
        g.totExfil++;
        file(*p, "BROUGHT OUT after the defection, before the adversary could act on what he was told.");
        text = p->codename + " HAS BEEN BROUGHT OUT, with his family, by the emergency route. The rest are on ice and warned.";
        g.standCentre = clampf(g.standCentre - 1, 0, 100);
    }
    g.betrayed.clear(); g.betrayedDay.clear();              // on ice and warned: the watchers find nothing to arrest
    cable(T().chief, "The defector: measures taken", text);
}

void Sim::betrayalDawn() {
    for (size_t i = 0; i < g.betrayed.size();) {
        if (g.day < g.betrayedDay[i]) { i++; continue; }
        Person* p = person(g.betrayed[i]);
        g.betrayed.erase(g.betrayed.begin() + (long)i); g.betrayedDay.erase(g.betrayedDay.begin() + (long)i);
        if (p && p->stage == AGENT) arrest(*p, "ARRESTED. He had been watched for some weeks: the defector named him.");
    }
}

// ============================================================================ decorations for deeds
namespace {
enum { D_FIRST_REC, D_THREE_REQ, D_BROUGHT_OUT, D_TEN, D_FIFTEEN, D_TWENTY, D_FIVE_AGENTS, D_OPS, D_LINEN, D_SILENT };
}

void Sim::awardDeed(int bit, const std::string& ru, const std::string& gdr, const std::string& citation) {
    if (g.deeds & (1 << bit)) return;
    g.deeds |= 1 << bit;
    std::string name = g.agency == 2 ? gdr : ru;
    g.awards.push_back(fstr("%d  ", dateOf(g.day).y) + name + " (" + (training() ? std::string("the course") : std::string(T().city)) + ")");
    cable("Centre", "Decoration: " + name,
          "By order of the Chairman of the Committee you are awarded the " + name + ".\n\nCITATION. " + citation + "\n\n"
          "The decoration is held at Centre and will be presented to you at home. It is not to be mentioned outside the service.\n\nCENTRE");
}

void Sim::deedsDawn() {
    if (training() || g.scenario || g.phase != PH_PLAY) return;
    int recruited = g.totRecruited, exfil = g.totExfil, ops = g.opsWon;
    for (auto& x : g.record) { recruited += x.recruited; exfil += x.exfil; }
    int agents = 0;
    for (auto& p : g.persons) if (p.stage == AGENT && !p.codename.empty() && !controlled(p)) agents++;
    int first = g.record.empty() ? g.postStart : g.record.front().startDay;
    int years = (g.day - first) / 365;
    if (recruited >= 1)
        awardDeed(D_FIRST_REC, "commendation of the head of the First Chief Directorate", "commendation of the head of the Main Directorate",
                  "For the recruitment of a first agent abroad, carried through with initiative and without loss.");
    if (g.totReqDone >= 3)
        awardDeed(D_THREE_REQ, "medal \"For Distinction in Military Service\", 2nd class", "Medal of Merit of the National People's Army (bronze)",
                  fstr("For meeting %d of Centre's requirements in a single tour, with material assessed as of value to the leadership.", g.totReqDone));
    if (exfil >= 1)
        awardDeed(D_BROUGHT_OUT, "medal \"For Military Merit\"", "Combat Order \"For Services to People and Fatherland\" (bronze)",
                  "For bringing an agent out of the adversary's country under threat of arrest, at personal risk.");
    if (agents >= 5)
        awardDeed(D_FIVE_AGENTS, "badge \"Honoured Officer of State Security\"", "badge \"Honoured Member of the Ministry for State Security\"",
                  fstr("For building and running a network of %d agents at one station.", agents));
    if (ops >= 3)
        awardDeed(D_OPS, "Order of the Badge of Honour", "Patriotic Order of Merit (bronze)", "For the successful conduct of three operations in a single tour.");
    if (years >= 10)
        awardDeed(D_TEN, "medal \"For Impeccable Service\", 3rd class", "Medal for Faithful Service in the National People's Army (bronze)", "For ten years of service in the organs of state security.");
    if (years >= 15)
        awardDeed(D_FIFTEEN, "medal \"For Impeccable Service\", 2nd class", "Medal for Faithful Service in the National People's Army (silver)", "For fifteen years of service in the organs of state security.");
    if (years >= 20)
        awardDeed(D_TWENTY, "medal \"For Impeccable Service\", 1st class", "Medal for Faithful Service in the National People's Army (gold)", "For twenty years of service in the organs of state security.");
}

std::string Sim::promotionCitation() const {
    int recruited = g.totRecruited;
    for (auto& x : g.record) recruited += x.recruited;
    std::string c = "The citation notes ";
    std::vector<std::string> parts;
    if (recruited) parts.push_back(fstr("%d agent%s recruited", recruited, recruited == 1 ? "" : "s"));
    if (g.totReqDone) parts.push_back(fstr("%d requirement%s met on this tour", g.totReqDone, g.totReqDone == 1 ? "" : "s"));
    if (g.totRolls) parts.push_back(fstr("%d consignment%s of material graded", g.totRolls, g.totRolls == 1 ? "" : "s"));
    if (g.opsWon) parts.push_back(fstr("%d operation%s carried through", g.opsWon, g.opsWon == 1 ? "" : "s"));
    if (parts.empty()) return "The citation notes sound work and good conduct.";
    for (size_t i = 0; i < parts.size(); i++) c += (i == 0 ? "" : i + 1 == parts.size() ? " and " : ", ") + parts[i];
    return c + ".";
}

// ============================================================================ Line N: the illegal in your city
namespace {
const char* const LN_NAME[] = {"BRUNO", "KANT", "ROLAND", "TEODOR", "GARRI", "MARTIN", "ELSA", "VERA", "FELIKS", "OSKAR"};
const char* const LN_COVER[] = {"a watchmaker with a shop of his own", "a dealer in photographic supplies", "a translator working from home",
                                "a jukebox repairer with a van", "a partner in a small import business", "a piano teacher", "a radio and television repairer", "a dealer in stamps and coins"};
}

void Sim::lineNStart() {
    g.lnState = 0; g.lnName.clear(); g.lnCover.clear(); g.lnTrust = 60; g.lnExposure = 0; g.lnDone = 0; g.lnMissed = 0;
    g.betrayed.clear(); g.betrayedDay.clear();
    g.lnNext = (training() || g.scenario || g.illegal || T().role >= 3) ? -1 : (pct(75) ? std::max(g.day, g.postStart) + 30 + r().n(60) : -1);
}

void Sim::lineNDawn() {
    if (g.lnNext < 0 || g.phase != PH_PLAY || g.illegal) return;
    if (g.lnState == 1 && g.day % 3 == 0) g.lnExposure = std::max(0, g.lnExposure - 1);
    if (g.day < g.lnNext) return;
    for (auto& d : g.decisions) if (d.kind == DK_LINEN) return;
    if (g.lnState == 0) {
        g.lnState = 1;
        g.lnName = LN_NAME[r().n(10)];
        g.lnCover = LN_COVER[r().n(8)];
        g.lnNext = g.day + 12 + r().n(16);
        cable("Centre", "Line N: " + g.lnName,
              "You are assigned to support the illegal " + g.lnName + ", who lives in " + T().city + " as " + g.lnCover + ". "
              "You will never meet him and you will never know his name. You will fill his dead drops, clear his signals and pass on what Centre sends him, "
              "and nothing you do for him may be seen by anyone.\n\nIf the adversary follows you to his drop, it will be waiting for him at the next one. "
              "An officer at the Embassy is expelled; an illegal goes to prison.\n\nCENTRE");
        return;
    }
    if (g.lnState != 1) { g.lnNext = -1; return; }
    g.lnNext = g.day + 22 + r().n(24);
    if (g.lnExposure >= 50 && pct(40 + (g.lnExposure - 50))) {
        addDecision(DK_LINEN, 2, "Line N: " + g.lnName + " has signalled danger",
            g.lnName + " has put up the danger signal: he believes he is being watched. He may be wrong; illegals who live alone often think so. "
            "If he is right, every day he stays makes it worse.\n\nCentre leaves the decision to you.",
            {"Bring him to the Embassy tonight and out on a Soviet passport", "Tell him by radio to sit tight and change nothing", "Order him to leave by his own emergency route"});
        return;
    }
    static const char* const TASK[][2] = {
        {"his dead drop: money, new one-time pads and a radio crystal", "Load "},
        {"his signal site and post his letter on to Centre", "Clear "},
        {"a container for him behind the station's own drop: new documents for his trip abroad", "Place "}};
    int k = r().n(3);
    addDecision(DK_LINEN, k, "Line N: a task for " + g.lnName,
        std::string(TASK[k][1]) + TASK[k][0] + ", by tomorrow night.\n\nGo yourself and it will be done properly, but if you are followed you lead them to him. "
        "A colleague is less likely to be watched, and less careful. Putting it off a week is safe for everyone today, and he will notice.",
        {"Go yourself tonight", "Send a colleague", "Ask Centre to put it back a week"});
}

void Sim::lineNDecide(const Decision& d, int option) {
    if (g.lnState != 1) return;
    std::string res;
    if (d.ref == 2) {                                        // the danger signal
        if (option == 0) {
            g.lnState = 2;
            g.you.heat = clampf(g.you.heat + 6, 0, 100);
            g.standCentre = clampf(g.standCentre + 2, 0, 100);
            res = g.lnName + " IS OUT. He came to the side gate at two in the morning and left the next day as a member of a trade delegation. "
                  "His legend is finished, and so are ten years of work. He is alive and he is free.";
        } else if (option == 1) {
            if (pct(g.lnExposure - 20)) { lineNArrested(); return; }
            g.lnExposure = std::max(0, g.lnExposure - 15);
            res = g.lnName + " sat tight. Two weeks later the danger signal came down. Whoever had been watching him has stopped, or never was.";
        } else {
            if (pct(50)) {
                g.lnState = 2;
                g.standCentre = clampf(g.standCentre + 1, 0, 100);
                res = g.lnName + " IS OUT. He left by his own route, alone, and reached the other side four days later.";
            } else { lineNArrested(); return; }
        }
        cable("Centre", "Line N: " + g.lnName, res);
        return;
    }
    if (option == 2) {
        g.lnTrust = std::max(0, g.lnTrust - 10); g.lnMissed++;
        g.standCentre = clampf(g.standCentre - 1, 0, 100);
        g.lnNext = std::min(g.lnNext, g.day + 7);
        if (g.lnMissed >= 3) {
            g.lnState = 4;
            g.standCentre = clampf(g.standCentre - 3, 0, 100);
            cable("Centre", "Line N: " + g.lnName, "Three of " + g.lnName + "'s tasks have now been put back. Centre has given his support to another officer.\n\nCENTRE");
        }
        return;
    }
    float watch = option == 0 ? g.you.heat * 0.6f + g.fatigue * 0.1f - g.you.tradecraft * 0.2f + 6 : 16.f;
    if (option == 0) g.fatigue = clampf(g.fatigue + 6, 0, 100);
    if (pct(clampf(watch, 3, 70))) {
        g.lnExposure += option == 0 ? 30 : 22;
        if (option == 0) g.you.heat = clampf(g.you.heat + 4, 0, 100);
        res = option == 0 ? "The task was done. On the way home you saw the same grey car twice. Perhaps it was nothing."
                          : "Your colleague did the task and came back pleased with himself. He did not check his route on the way out.";
        if (g.lnExposure >= 90) { lineNArrested(); return; }
    } else {
        g.lnDone++; g.lnTrust = std::min(100, g.lnTrust + 5);
        g.standCentre = clampf(g.standCentre + (option == 0 ? 1.5f : 1.f), 0, 100);
        res = "Done, and clean. " + g.lnName + " cleared it the next night and put up his signal: received.";
    }
    say("  LINE N. " + res);
}

void Sim::lineNArrested() {
    g.lnState = 3;
    extra("THE MAN WHO WASN'T THERE", "Neighbours of " + g.lnCover + " arrested on espionage charges this week described him as quiet, helpful and always in work. Police say he was a Soviet intelligence officer living under a false name, and that a radio was found under the floor.",
          "DER MANN, DEN ES NICHT GAB", "Nachbarn des diese Woche wegen Spionage verhafteten Mannes beschreiben ihn als ruhig und hilfsbereit. Nach Angaben der Polizei handelt es sich um einen sowjetischen Agenten unter falschem Namen; unter dem Fußboden fand man ein Funkgerät.");
    g.standCentre = clampf(g.standCentre - 10, 0, 100);
    g.you.heat = clampf(g.you.heat + 12, 0, 100);
    cable("Centre", "Line N: the arrest of " + g.lnName,
          "The newspapers report the arrest of " + g.lnCover + " on charges of espionage. He is " + g.lnName + ".\n\n"
          "He will not talk, or not for a long time. The officers who supported him will be looked at, here and there. A damage report is required.\n\nCENTRE");
}

std::string Sim::lineNEnd(float& score) {
    std::string note;
    if (g.lnState == 1 && g.lnDone >= 3) {
        score += 3;
        note = g.lnName + ", the illegal in your care, was handed to your successor safe and trusted.\n";
        awardDeed(D_LINEN, "Order of the Red Star", "Combat Order \"For Services to People and Fatherland\" (silver)",
                  "For the support of an illegal of the service through his most difficult years, without loss.");
    } else if (g.lnState == 2) { score += 1; note = g.lnName + ", the illegal in your care, was brought home alive.\n"; }
    else if (g.lnState == 3) { score -= 6; note = g.lnName + ", the illegal in your care, was arrested on your watch.\n"; }
    else if (g.lnState == 4) { score -= 2; note = "The illegal in your care was given to another officer: too many of his tasks were put off.\n"; }
    g.lnState = 0; g.lnNext = -1;
    return note;
}

std::string Sim::lineNBrief() const {
    if (g.lnState != 1) return "";
    std::string exp = g.lnExposure < 20 ? "no sign of trouble" : g.lnExposure < 50 ? "some risk: vary the routes" : "in danger";
    return "LINE N: " + g.lnName + " (" + g.lnCover + "): " + exp + fstr(". Tasks done: %d.\n", g.lnDone);
}

// ============================================================================ the interrogation
// kind 1: an illegal arrested, questioned by the adversary. kind 2: an officer recalled, questioned at home by Directorate K.
bool Sim::interroStart(int kind, const std::string& title, const std::string& text) {
    if (g.irDone || g.scenario || training()) return false;
    if (g.irRound > 0) return true;                          // already under way: whatever else happens waits for it
    g.irKind = kind; g.irRound = 1; g.irScore = 0; g.irGave = 0; g.irLied = 0;
    g.irTitle = title; g.irText = text;
    interroAsk();
    return true;
}

void Sim::interroAsk() {
    if (g.irKind == 1) {
        if (g.irRound == 1)
            addDecision(DK_INTERRO, 1, "Interrogation: the first night",
                "A room with no window and a table bolted to the floor. Two men: one asks the questions, one writes. They call you by the name on your papers, and smile when they do it.\n\n"
                "Nothing you say tonight can be taken back.",
                {"Keep to the legend: you are who your papers say", "Say nothing at all, to anyone, about anything", "Admit you are a Soviet officer, and nothing more"});
        else if (g.irRound == 2)
            addDecision(DK_INTERRO, 2, "Interrogation: the photographs",
                "On the third day they put photographs on the table: a dead drop, a bench, a man's back. They want a name for the man.\n\n"
                "They say the man is already under arrest. They may be lying.",
                {"Deny you have seen any of it", "Give them a dead drop you know is already burned", "Give them the name, to make it stop"});
        else
            addDecision(DK_INTERRO, 3, "Interrogation: the offer",
                "A different man, better dressed. He says the court will give you twenty years, and that it need not: a man who works for them could be home by Christmas, "
                "or in a house in the country with a new name.",
                {"Refuse", "Pretend to accept, to buy time and a softer trial", "Accept"});
    } else {
        if (g.irRound == 1)
            addDecision(DK_INTERRO, 1, "Directorate K: the first interview",
                "An office at the Centre, not your department's. A colonel of counter-intelligence with your file open in front of him, and a major who does not introduce himself.\n\n"
                "\"Tell us how your tour ended. In your own words, from the beginning.\"",
                {"Tell it straight, your own mistakes included", "Put the blame where it belongs: on the station's security", "Say as little as you can"});
        else if (g.irRound == 2)
            addDecision(DK_INTERRO, 2, "Directorate K: your notebooks",
                "\"You kept notebooks. Private ones, not the station's. We should like to read them.\"\n\nThere is nothing in them that is not in your reports. Almost nothing.",
                {"Hand them over", "Refuse: they are private, and nothing in them is the service's business", "Hand them over, after removing a page"});
        else
            addDecision(DK_INTERRO, 3, "Directorate K: the board",
                "The board meets on Thursday. The colonel tells you, not unkindly, that its decision is not yet made, and that men in your position sometimes help themselves.",
                {"Accept whatever the board decides, without argument", "Ask your protector at Centre to speak for you", "Write to the Chairman's office"});
    }
}

void Sim::interroDecide(const Decision& d, int option) {
    (void)d;
    bool truth = g.west < 2;                                 // you have nothing to hide (unless you worked for the other side)
    if (g.irKind == 1) {
        int pts[3][3] = {{2, 3, 1}, {2, 1, -3}, {3, 1, -6}};
        g.irScore += pts[std::max(0, std::min(2, g.irRound - 1))][std::max(0, std::min(2, option))];
        if (g.irRound == 2 && option == 2) {                 // a name given: the man is arrested, if he was not already
            g.irGave++;
            for (auto& p : g.persons) if (p.stage == AGENT && !p.codename.empty()) { arrest(p, "ARRESTED on the word of his case officer, under interrogation."); break; }
        }
        if (g.irRound == 3 && option == 2) g.irGave += 2;
    } else {
        int pts[3][3] = {{3, -1, 0}, {2, -2, -1}, {1, 2, -1}};
        int p = pts[std::max(0, std::min(2, g.irRound - 1))][std::max(0, std::min(2, option))];
        if (g.irRound == 3 && option == 1 && g.patron < 40) p = -1;      // a protector who will not come
        if (!truth && g.irRound == 1 && option == 0) { g.irLied++; p = 1; }
        if (!truth && g.irRound == 2 && option != 1) g.irLied++;         // the notebooks: what you did is in them
        g.irScore += p;
    }
    if (++g.irRound <= 3) { interroAsk(); return; }
    interroFinish();
}

void Sim::interroFinish() {
    g.irRound = 0;
    g.irDone = true;
    int kind = g.irKind, s = g.irScore;
    std::string title = g.irTitle, text = g.irText;
    if (kind == 1) {
        int years = std::max(3, 12 - s);
        bool swapped = g.irGave >= 2 ? pct(10) : pct(std::min(90, 45 + s * 6));
        std::string how = s >= 6 ? "You told them nothing they did not already have. They gave up on the fifth week." :
                          g.irGave >= 2 ? "You told them what they wanted, and then more, and they wrote it all down." :
                          "You gave them a little, the least you could, and they knew it was the least.";
        std::string end = "You were arrested. The legend held for a day; then they had your real name, from somewhere.\n\n" + text + "\n\n" + how +
            fstr("\n\nThe court gave you %d years. ", years + 4) +
            (swapped ? fstr("After %d of them, on a cold morning, you were driven to a bridge, walked across it past a man walking the other way, and met on the far side by men you had never seen, who called you by your own name.", std::max(1, years / 2))
                     : std::string("You served them. When you came home the country had changed, and the department that had sent you had other men's names on its doors."));
        if (swapped && s >= 6) {
            awardDeed(D_SILENT, "Order of the Red Banner", "Patriotic Order of Merit (gold)", "For courage and steadfastness under interrogation by the adversary.");
            end += "\n\nAt a small ceremony in a room at the Centre you were given the Order of the Red Banner. Nobody outside the room was told why.";
        }
        if (g.irGave >= 2) end += "\n\nAt home a second court was waiting, a closed one. What you told the adversary had been read in Moscow before you were.";
        finishCareer(g.irGave >= 2 ? "THE SECOND TRIAL" : swapped ? "EXCHANGED ON THE BRIDGE" : "PRISON", end);
        g.irDone = false;
        return;
    }
    if (g.irLied >= 2) {
        finishCareer("ARRESTED AT HOME",
                     text + "\n\nDirectorate K had read your notebooks, and the ones you did not hand over were found where you had put them. "
                     "You were arrested in the corridor after the board, by two men you had seen in the canteen for years.\n\nThe file is closed. The sentence was not announced.");
        g.irDone = false;
        return;
    }
    // the recall stands; how it reads depends on how you came through the debrief
    irScoreAdj = s * 3;                                   // read by endPosting: up to +27, down to -12
    std::string verdict = s >= 6 ? "Directorate K found nothing against you. The board recorded that the recall was a misfortune, not a fault."
                        : s >= 2 ? "Directorate K closed the inquiry without a finding. A note on file says you were 'not fully forthcoming'."
                                 : "Directorate K closed the inquiry with a reprimand. You will not be posted abroad soon.";
    endPosting(END_RECALLED, title, text + "\n\nTHE DEBRIEF. " + verdict);
    irScoreAdj = 0;
    g.irDone = false;
}

// ============================================================================ each morning
void Sim::serviceDawn() {
    moreDawn();
    centreLineDawn();
    betrayalDawn();
    deedsDawn();
    lineNDawn();
}
