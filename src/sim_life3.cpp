// sim_life3.cpp - more of the officer's own world:
//   the personal column of the city's newspaper as a way of calling an agent to a meeting; the numbers station
//   that speaks to an illegal in the night; the desk at Centre between postings (three cases to judge, and a
//   memorandum to sign or not); the friend your wife has made; and what drink and illness do to you in the street.
#include "sim.h"

static std::string upper3(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

// ============================================================================ new posting
void Sim::life3Posting() {
    g.adPerson.clear(); g.adDay.clear(); g.adText.clear(); g.adsPlaced = 0;
    g.numCode = -1; g.numDay = -1; g.numGroups.clear(); g.numKey.clear();
    g.numNext = g.illegal && !training() ? g.day + 3 + r().n(4) : -1;
    g.wsStage = 0;                                              // the friend does not follow you to another city
    g.wsNext = -1; g.wsDay = -1; g.wsScore = 0; g.wsName.clear();
    g.streetReal = -1;
}

// ============================================================================ the personal column
namespace {
const char* const AD_FORM[] = {
    "AUNT %s: THE CLOCK IS MENDED. COLLECT AFTER SIX. -- H.",
    "%s: ALL FORGIVEN. COME HOME FOR THE HOLIDAY. MOTHER.",
    "WANTED: STAMPS OF THE %s ISSUE, GOOD CONDITION. BOX 41.",
    "LOST: GREY GLOVE, %s PARK, THURSDAY. REWARD. BOX 17.",
    "%s - THE ROSES CAME. THANK YOU. Y.",
    "FOR SALE: PIANO, UPRIGHT, NEEDS TUNING. APPLY %s, EVENINGS."};
const char* const AD_WORD[] = {"KLARA", "HELENE", "MARTIN", "VICTORIA", "ALBERT", "SOPHIE", "BENEDIKT", "ROSA"};
}

/** Whether you could call him with an advertisement, and if not, why not. */
std::string Sim::adBlocked(const Person& p) const {
    if (training()) return "Not on the course.";
    if (g.illegal) return "An illegal has a broadcast of his own; the column is for the station's agents.";
    if (p.stage != AGENT) return "Only a recruited agent knows what your advertisement means.";
    if (p.handler != 0) return "His handling officer arranges his meetings.";
    if (p.meetSites.empty()) return "He has no meeting site in his plan to be called to.";
    for (size_t i = 0; i < g.adPerson.size(); i++)
        if (g.adPerson[i] == p.id && g.adDay[i] >= g.day - 6) return "Your advertisement for him is already in the paper.";
    if (g.funds < P(2)) return "The station cannot pay for the advertisement.";
    return "";
}

std::string Sim::placeAd(Person& p) {
    std::string why = adBlocked(p);
    if (!why.empty()) return why;
    uint32_t h = (uint32_t)p.id * 2654435761u + (uint32_t)g.seed;
    std::string text = fstr(AD_FORM[h % 6], AD_WORD[(h >> 8) % 8]);
    g.adPerson.push_back(p.id); g.adDay.push_back(g.day + 1); g.adText.push_back(text);
    g.adsPlaced++;
    money(-P(2), "Small advertisement, personal column");
    g.paperwork += 0.3f;
    file(p, "Called to a meeting by an advertisement in the personal column.");
    return gx(&p, "The advertisement appears tomorrow: \"" + text + "\" If " + p.label() + " reads his paper, he will be at "
                  + (agreedSite(p) ? agreedSite(p)->name : std::string("his meeting site")) + " three evenings after. The column is cheap and silent. It is also read by people who read it for a living.");
}

/** What the column holds this week, for the newspaper. */
std::vector<std::string> Sim::adsInPaper() const {
    std::vector<std::string> v;
    for (size_t i = 0; i < g.adDay.size(); i++)
        if (g.adDay[i] <= g.day && g.adDay[i] >= g.day - 6) v.push_back(g.adText[i]);
    return v;
}

void Sim::adsDawn() {
    for (size_t i = 0; i < g.adDay.size(); i++) {
        if (g.adDay[i] + 1 != g.day) continue;          // the morning after it appeared: he has read the paper, or not
        Person* p = person(g.adPerson[i]);
        if (!p || p->stage != AGENT || p->handler != 0) continue;
        bool lost = p->nextMeet < 0;
        float seen = p->diligence * 0.9f - p->stress * 0.2f + 10;
        // the more often the column carries the same kind of nonsense, the likelier somebody else notices it
        float noticed = 3 + std::max(0, g.adsPlaced - 1) * 5.f + g.advAlert * 2;
        if (pct(noticed)) { p->suspicion = clampf(p->suspicion + 10, 0, 100); g.you.heat = std::min(100.f, g.you.heat + 1); }
        if (pct(seen)) {
            p->misses = 0;
            p->nextMeet = g.day + 2;
            p->callout = true;
            schedule(*p);
            if (lost) g.feats |= FEAT_ADS;
            alert(p->label() + " has read the personal column: he will be at the meeting site on " + fmtDay(p->nextMeet) + ".");
        } else alert("Nothing to show that " + p->label() + " read your advertisement. It may still be in his kitchen, under the potatoes.");
    }
    // the column forgets after a month
    for (size_t i = g.adDay.size(); i-- > 0;)
        if (g.adDay[i] < g.day - 30) { g.adDay.erase(g.adDay.begin() + i); g.adPerson.erase(g.adPerson.begin() + i); g.adText.erase(g.adText.begin() + i); }
}

// ============================================================================ the numbers station
const NumEntry NUMBOOK[N_NUMBOOK] = {
    {"1047", "Clear the dead drop at the cemetery wall: money"},
    {"2210", "Lie low: no contact of any kind for two weeks"},
    {"3385", "Transmit your report on the next schedule"},
    {"4562", "Meet the courier: Sunday, the station buffet"},
    {"5719", "Move to your reserve address"},
    {"6803", "Prepare to receive a visitor from Centre"},
};

void Sim::numbersDawn() {
    if (!g.illegal || training() || g.scenario || g.phase != PH_PLAY) return;
    if (g.numCode >= 0 && g.day > g.numDay) {          // the night passed and the instruction was not carried out
        g.numMissed++;
        g.standCentre = clampf(g.standCentre - 3, 0, 100);
        g.legend = clampf(g.legend - 1, 0, 100);
        alert("The broadcast of " + fmtDay(g.numDay - 3) + " was never acted on. The next one began with your call sign twice: Centre noticed.");
        g.numCode = -1; g.numGroups.clear(); g.numKey.clear();
        g.numNext = g.day + 4 + r().n(5);
    }
    if (g.numNext < 0) g.numNext = g.day + 3 + r().n(4);
    if (g.numCode >= 0 || g.day < g.numNext) return;
    g.numCode = r().n(N_NUMBOOK);
    g.numDay = g.day + 3;
    std::string plain = NUMBOOK[g.numCode].group, key, ciph;
    for (int i = 0; i < 4; i++) {
        int k = r().n(10), pl = plain[i] - '0';
        key += (char)('0' + k);
        ciph += (char)('0' + (pl + k) % 10);
    }
    g.numKey = key; g.numGroups = ciph;
    alert("Last night's broadcast carried a group for you: " + ciph + ". Take it off with tonight's pad sheet (Centre's screen).");
}

std::string Sim::numbersAnswer(int code) {
    if (g.numCode < 0) return "There is no broadcast waiting for you.";
    code = std::max(0, std::min(N_NUMBOOK - 1, code));
    std::string res;
    if (code == g.numCode) {
        g.numDone++;
        g.legend = clampf(g.legend + 1, 0, 100);
        g.standCentre = clampf(g.standCentre + 2, 0, 100);
        switch (code) {
            case 0: g.funds += P(30); res = "The tin behind the loose brick held what Centre promised."; break;
            case 1: g.you.heat = std::max(0.f, g.you.heat - 6); res = "Two quiet weeks. Whatever was looking at you has looked elsewhere."; break;
            case 2: g.standCentre = clampf(g.standCentre + 2, 0, 100); g.fatigue = clampf(g.fatigue + 4, 0, 100); res = "Your report went out at 02:10, in four minutes, with the set packed away by a quarter past."; break;
            case 3: g.legend = clampf(g.legend + 2, 0, 100); res = "The courier had new papers for you, and a letter from home three months old."; break;
            case 4: g.legend = clampf(g.legend + 3, 0, 100); g.funds = std::max(0, g.funds - P(8)); res = "You moved on a Saturday, with a story for the landlady that she seemed to believe."; break;
            default: g.fatigue = clampf(g.fatigue + 5, 0, 100); g.standCentre = clampf(g.standCentre + 2, 0, 100); res = "The visitor came, asked his questions, and went. He seemed satisfied."; break;
        }
        res = "Decoded: " + std::string(NUMBOOK[code].group) + ", \"" + NUMBOOK[code].text + "\". Done. " + res;
    } else {
        g.legend = clampf(g.legend - 3, 0, 100);
        g.you.heat = std::min(100.f, g.you.heat + 3);
        g.standCentre = clampf(g.standCentre - 2, 0, 100);
        res = "You did what you thought the group said: \"" + std::string(NUMBOOK[code].text) + "\". It was not what Centre meant (" + NUMBOOK[g.numCode].group + ", \""
              + NUMBOOK[g.numCode].text + "\"). An illegal who goes where he was not sent is noticed.";
    }
    g.numCode = -1; g.numGroups.clear(); g.numKey.clear();
    g.numNext = g.day + 5 + r().n(6);
    return res;
}

// ============================================================================ the desk at Centre
namespace {
const char* const DESK_GOOD[] = {
    "His material checks against two other sources, one of them technical.",
    "He has asked for less money, not more, since his divorce.",
    "His reports have gaps exactly where his access would have gaps.",
    "He once reported, unasked, that a document he had sent was a draft and had been changed.",
    "What he gave us on the new radar was confirmed by the GRU a year later."};
const char* const DESK_BAD[] = {
    "Every report arrives the week before his money is due.",
    "He describes meetings his office diary shows he did not attend.",
    "His material is always what the department wanted to hear.",
    "His sub-source has never been seen by anybody but him.",
    "His last three reports read as if from the same newspaper article."};
const char* const DESK_MIX[] = {
    "Some of it checks out, some cannot be checked.",
    "He has been dropping hints that he could do more for more.",
    "The station is fond of him, and says so in every cable."};
const char* const DESK_CODE[] = {"ORPHEUS", "KEDR", "BALLAST", "VERA", "SAPPER", "LUCERNE", "MAYAK", "GRANIT", "TULIP", "PATRICIAN"};
const char* const DESK_CITY[] = {"Copenhagen", "Ottawa", "Tokyo", "Brussels", "Athens", "Stockholm", "Mexico City", "Oslo"};
}

const char* const DESK_VERDICT[3] = {"Genuine", "Doubtful", "Fabricated"};

void Sim::deskStart() {
    g.deskTruth.clear(); g.deskRate.clear(); g.deskText.clear(); g.deskSide = -1;
    if (g.world || g.scenario) return;
    for (int i = 0; i < 3; i++) {
        int t = r().n(3);
        std::string ev;
        int a = r().n(5), b = (a + 1 + r().n(4)) % 5;
        if (t == 0) ev = std::string(DESK_GOOD[a]) + " " + DESK_GOOD[b] + (pct(40) ? std::string(" ") + DESK_MIX[r().n(3)] : std::string());
        else if (t == 2) ev = std::string(DESK_BAD[a]) + " " + DESK_BAD[b] + (pct(40) ? std::string(" ") + DESK_MIX[r().n(3)] : std::string());
        else ev = std::string(DESK_GOOD[a]) + " " + DESK_BAD[b] + " " + DESK_MIX[r().n(3)];
        g.deskTruth.push_back(t);
        g.deskRate.push_back(-1);
        g.deskText.push_back(std::string(DESK_CODE[(i * 3 + r().n(3)) % 10]) + "|" + DESK_CITY[r().n(8)] + "|" + ev);
    }
}

void Sim::deskRateCase(int i, int verdict) {
    if (i < 0 || i >= (int)g.deskRate.size()) return;
    g.deskRate[i] = std::max(0, std::min(2, verdict));
}

void Sim::deskSign(int side) { if (!g.deskTruth.empty()) g.deskSide = std::max(0, std::min(2, side)); }

/** Applied when you leave for the next posting: what the desk thought of your weeks in it. */
std::string Sim::deskFinish() {
    if (g.deskTruth.empty()) return "";
    int right = 0, rated = 0;
    for (size_t i = 0; i < g.deskTruth.size(); i++) { if (g.deskRate[i] >= 0) rated++; if (g.deskRate[i] == g.deskTruth[i]) right++; }
    std::string s;
    if (rated == 0) s = "You left the three files on the desk unread. The department noticed.";
    else s = fstr("Of the three cases you judged, %d stood up when the files were looked at again.", right);
    g.standCentre = clampf(g.standCentre + right * 2.5f - (rated == 0 ? 4 : 3), 0, 100);
    if (right == 3) { g.assessment = std::min(92.f, g.assessment + 3); g.feats |= FEAT_DESK; s += " The head of the department asked for you by name."; }
    if (g.deskSide == 0) { g.patron = clampf(g.patron + 8, 0, 100); s += " " + (g.patronName.empty() ? std::string("Your patron") : g.patronName) + " remembered your signature."; }
    else if (g.deskSide == 1) { g.patron = clampf(g.patron - 10, 0, 100); g.standCentre = clampf(g.standCentre + 4, 0, 100); s += " The other camp now counts you as theirs; your patron counts you as nobody's."; }
    else if (g.deskSide == 2) s += " You signed nothing. Nobody thanked you for it, and nobody can hold it against you.";
    moment(MO_OTHER, fstr("The desk at Centre: %d of 3 cases judged right", right));
    g.deskTruth.clear(); g.deskRate.clear(); g.deskText.clear(); g.deskSide = -1;
    return s;
}

// ============================================================================ the friend your wife has made
void Sim::wifeFriendDawn() {
    if (training() || g.scenario || g.illegal || g.phase != PH_PLAY || g.wsStage == 9) return;
    if (!g.wifeHere) return;
    if (g.wsStage == 0) {
        if (g.wsNext < 0) { g.wsNext = g.day + 100 + r().n(240); return; }
        if (g.day < g.wsNext) return;
        g.wsNext = -1;
        if (!pct(55)) { g.wsStage = 9; return; }
        for (auto& d : g.decisions) if (d.kind == DK_WIFEFRIEND) return;
        const auto& names = T().female;
        g.wsName = names.empty() ? std::string("Margit") : std::string(names[(size_t)r().n((int)names.size())]);
        g.wsStage = 1;
        addDecision(DK_WIFEFRIEND, 1, "Your wife's new friend",
            "Your wife has a friend: " + g.wsName + ", from the language course for diplomats' wives at the university. They have coffee on Tuesdays. "
            + g.wsName + " is kind, a little lonely, and married to somebody in the ministry of trade, she says.\n\n"
            "Last Tuesday she asked, laughing, whether your wife's husband was one of the ones who works late. Your wife thought it was a joke, and told you so at dinner.",
            {"Tell your wife to let the friendship lapse", "Report it to Line KR", "Let it run, and see what she wants"});
        return;
    }
    if (g.wsDay < 0 || g.day < g.wsDay) return;
    for (auto& d : g.decisions) if (d.kind == DK_WIFEFRIEND) return;
    g.wsDay = -1;
    if (g.wsStage == 1) {
        addDecision(DK_WIFEFRIEND, 3, g.wsName + " asks again",
            g.wsName + " asked your wife which floor of the Embassy you work on, and whether you travel much. She asked nicely, between the cake and the bill. "
            "Your wife answered that she did not know, which is true, and came home frightened.",
            {"Report it to Line KR now", "Tell your wife to answer, and to tell you everything she is asked", "End it"});
    } else if (g.wsStage == 2 || g.wsStage == 3) {
        bool own = g.wsStage == 3;
        addDecision(DK_WIFEFRIEND, 4, fstr("Tuesday with %s (%d of 3)", g.wsName.c_str(), g.wsScore + 1),
            std::string(own ? "Your wife has her questions ready, and the answers you wrote her." : "Line KR has written what your wife is to let slip this week: a small truth, and a larger untruth beside it.")
                + " She has done this " + (g.wsScore == 0 ? std::string("once, in rehearsal, in your kitchen.") : fstr("%d time%s now, and she is %s.", g.wsScore, g.wsScore == 1 ? "" : "s", g.home >= 55 ? "steadier than you are" : g.home >= 35 ? "managing" : "not sleeping")),
            {"Give her the whole story to tell", "Keep it thin this week", "End it now"});
    }
}

void Sim::wifeFriendDecide(const Decision& d, int option) {
    std::string res;
    auto kr = [&]() {
        g.wsStage = 2; g.wsScore = 0; g.wsDay = g.day + 10 + r().n(8);
        g.standRez = clampf(g.standRez + 2, 0, 100); g.paperwork += 2;
        cable("Line KR", "Your wife's acquaintance " + g.wsName, "Noted. The lady is known to the host's service. Your wife will continue to see her, and will say what this Line gives her to say, "
              "and nothing else. You will not discuss it with her outside the Embassy.\n\nLINE KR");
    };
    if (d.ref == 1) {
        if (option == 0) { g.wsStage = 9; g.home = clampf(g.home - 3, 0, 100); res = "Your wife stopped going on Tuesdays. She misses it, and says so."; }
        else if (option == 1) { kr(); res = "Line KR took it seriously, and gave your wife a part to play."; }
        else { g.wsDay = g.day + 12 + r().n(10); res = "Your wife goes on seeing her. You listen, at dinner, more carefully than before."; }
    } else if (d.ref == 3) {
        if (option == 0) { kr(); res = "Late, but Line KR was glad to have it."; }
        else if (option == 1) { g.wsStage = 3; g.wsScore = 0; g.wsDay = g.day + 9 + r().n(8); g.dirt = clampf(g.dirt + 10, 0, 100); res = "A game of your own, with nobody's permission. If it goes well, you will tell them. If it does not, they will tell you."; }
        else { g.wsStage = 9; g.home = clampf(g.home - 4, 0, 100); res = "Your wife does not go on Tuesdays now."; }
    } else if (d.ref == 4) {
        bool own = g.wsStage == 3;
        if (option == 2) {
            g.wsStage = 9; g.home = clampf(g.home + 3, 0, 100);
            res = "It is over. Your wife slept through the night for the first time in a month.";
        } else {
            float slip = (option == 0 ? 18 : 6) + std::max(0.f, 55 - g.home) * 0.4f + (own ? 6 : 0);
            g.home = clampf(g.home - (option == 0 ? 5 : 2), 0, 100);
            if (pct(slip)) {
                g.wsStage = 9;
                g.you.heat = std::min(100.f, g.you.heat + (own ? 8 : 4));
                if (own) g.standRez = clampf(g.standRez - 5, 0, 100);
                res = g.wsName + " did not come on Tuesday, or after. Your wife said something that did not fit, and saw it land. " + (own ? "Line KR heard of it from the host's side first." : "Line KR says it was nobody's fault, and closes the file.");
            } else {
                g.wsScore += option == 0 ? 1 : 0;
                g.wsDay = g.day + 12 + r().n(10);
                res = option == 0 ? "She told it well. " + g.wsName + " wrote nothing down, and remembered all of it." : "A thin week: coffee, the children, the weather.";
                if (g.wsScore >= 3) {
                    g.wsStage = 9; g.feats |= FEAT_WIFE;
                    g.standCentre = clampf(g.standCentre + 5, 0, 100); g.standRez = clampf(g.standRez + 4, 0, 100);
                    g.you.heat = std::max(0.f, g.you.heat - 6);
                    if (own) g.dirt = std::max(0.f, g.dirt - 10);
                    moment(MO_OTHER, "The other side's approach to your wife, played back to the end");
                    cable(own ? "Centre" : "Line KR", "The acquaintance " + g.wsName,
                          "What the host's service now believes of you was written in this building. Your wife has done the work of an officer, and will be told so, in the proper form.\n\n" + std::string(own ? "CENTRE" : "LINE KR"));
                    res += " It is finished: the other side's file on you is now partly written by Line KR.";
                }
            }
        }
    }
    say("  YOUR WIFE'S FRIEND. " + res);
}

// ============================================================================ the officer's body in the street
/** Points off the chance of seeing watchers: a drinker's morning and a sick man's legs. */
float Sim::fieldPenalty() const {
    if (training()) return 0;
    float p = 0;
    if (g.drink > 45) p += (g.drink - 45) * 0.25f;
    if (g.health < 55) p += (55 - g.health) * 0.25f;
    return std::min(p, 18.f);
}

/** At a reception, the drink talks. */
void Sim::talkTooMuch() {
    if (training() || g.drink < 50) return;
    if (!pct((g.drink - 45) * 0.5f)) return;
    g.you.heat = std::min(100.f, g.you.heat + 2);
    g.standRez = clampf(g.standRez - 1.5f, 0, 100);
    say("  You stayed too long at the bar, and said more than you meant to about the Embassy's internal arrangements to a man you had just met. The Rezident heard about it before you did.");
}

// ============================================================================ each morning
void Sim::life3Dawn() {
    adsDawn();
    numbersDawn();
    wifeFriendDawn();
}
