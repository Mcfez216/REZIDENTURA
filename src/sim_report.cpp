// sim_report.cpp - writing material up for Centre.
//
// Material that reaches you - film, tape, an agent's account of a conversation - goes to Centre with a covering
// report. Left alone it goes with the usual covering note. Written up, the report says how the source is described
// (and so how far the report itself could betray him), how you rate him and his information on the service's
// scale (source A-F, information 1-6), which line you lead with, and whether it is a full report or a short note.
// Centre weighs the material by what you wrote, and when the material is graded it also judges your judgement:
// a source you rated reliable whose material proves false is noted on your file; doubts that prove founded are
// noted too. Over a tour, an officer whose ratings can be trusted is worth more to Centre than one who praises
// everything he sends.
#include "sim.h"

const char* const Sim::REL_LABEL[6] = {"A - reliable", "B - usually reliable", "C - fairly reliable", "D - not usually reliable", "E - unreliable", "F - cannot be judged"};
const char* const Sim::CRED_LABEL[6] = {"1 - confirmed by other sources", "2 - probably true", "3 - possibly true", "4 - doubtful", "5 - improbable", "6 - cannot be judged"};
static const char* const LEAD_TEXT[] = {"the political position", "military matters", "scientific and technical matters", "the adversary's security services"};
static std::string up(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }

bool Sim::spendOwnFunds(int amount, const std::string& what) {
    if (amount <= 0 || g.funds < amount || g.phase != PH_PLAY) return false;
    money(-amount, what);
    return true;
}

bool Sim::canWriteUp(const Roll& x) const {
    return x.wSrc < 0 && (x.state == R_YOU || x.state == R_LAB || x.state == R_READY);
}

/** What the file says of the source: what you have to judge him by. */
std::string Sim::sourceNotes(const Roll& x) const {
    const Person* p = const_cast<Sim*>(this)->person(x.agentId);
    if (!p) return "The source is not on file.";
    std::string s = p->full() + ", " + p->job + ", " + p->employer + ".\n";
    int graded = 0, good = 0, queried = 0, lost = 0;
    for (auto& r : g.rolls) {
        if (r.agentId != p->id || r.id == x.id) continue;
        if (r.state == R_GRADED) { graded++; if (r.grade.find("VALUABLE") != std::string::npos || r.grade.find("CONSIDERABLE") != std::string::npos) good++; if (r.grade.find("queried") != std::string::npos) queried++; }
        if (r.state == R_LOST) lost++;
    }
    if (graded == 0) s += "Nothing of his has been graded yet: his reliability is untested.\n";
    else s += fstr("Centre has graded %d item(s) of his: %d valuable or better", graded, good) + (queried ? fstr(", %d queried as contradicting reliable sources", queried) : std::string()) + ".\n";
    if (p->verify == 2) s += "Centre's verification of him is under way.\n";
    if (p->verify == 3) s += "Centre has verified him.\n";
    if (x.oral) s += "This is his own account of what he saw or heard: there is no document to check it against.\n";
    else if (x.tech) s += "This is a recording: what was said, if not whether it was true.\n";
    else s += fstr("This is film, %d frames of documents.\n", x.frames);
    if (lost) s += fstr("%d item(s) of his have been lost on the way.\n", lost);
    s += std::string("Line: ") + SECTOR_SHORT[std::max(0, std::min(3, x.sector))] + ".";
    return s;
}

/** The report as it will go: the covering report, typed. */
std::string Sim::reportDraft(const Roll& x, int src, int rel, int cred, int lead, bool full) const {
    const Theatre& t = T();
    const Person* p = const_cast<Sim*>(this)->person(x.agentId);
    std::string code = p ? (p->codename.empty() ? std::string("(no codename)") : p->codename) : "?";
    std::string srcLine = src == 0 ? "Source " + up(code) + "."
                        : src == 1 ? "Source " + up(code) + (p ? ", " + std::string(p->job.empty() ? "an official" : "a " + p->job) + " with access to " + p->employer : std::string()) + "."
                        : "Source " + up(code) + (p ? " - " + p->name + ", " + p->job + ", " + p->employer : std::string()) + ".";
    std::string kind = x.oral ? "an oral report by the source" : x.tech ? "a recording" : fstr("film, %d frames", x.frames);
    std::string r = "SECRET\nTo: Centre\nFrom: " + std::string(t.city) + " - " + g.officer + "\nDate: " + fmtDay(g.day) + "\n";
    r += fstr("Subject: material No. %d", x.id) + (lead >= 0 && lead < 4 ? std::string(" - ") + SECTOR_SHORT[lead] : std::string()) + "\n\n";
    r += srcLine + "\n";
    r += "Evaluation: source " + std::string(rel >= 0 && rel < 6 ? REL_LABEL[rel] : "not given") + "; information " + std::string(cred >= 0 && cred < 6 ? CRED_LABEL[cred] : "not given") + ".\n\n";
    r += "Herewith " + kind + ", obtained " + fmtShort(x.shotDay) + ".";
    if (lead >= 0 && lead < 4) r += " Of chief interest is what it shows of " + std::string(LEAD_TEXT[lead]) + ".";
    r += "\n";
    if (full) {
        r += "\n";
        r += x.oral ? "The source's account was taken down at the meeting and is given in his own words, without correction. "
                    : x.tech ? "The recording has been transcribed at the rezidentura; passages of poor quality are marked. "
                             : "The film was developed at the rezidentura; frames are numbered in the order taken. ";
        if (rel == 5 || cred == 5) r += "The rezidentura is not in a position to judge the material and asks for Centre's assessment. ";
        else if (rel >= 3) r += "The rezidentura has doubts about the source, and recommends that the material be checked against other sources before use. ";
        else if (rel <= 1) r += "The source has been run without incident, and the rezidentura regards him as dependable. ";
        if (cred <= 1) r += "Parts of the material agree with what is already known from other sources. ";
        if (cred >= 3 && cred < 5) r += "Parts of the material are hard to reconcile with what is already known. ";
        if (src == 2) r += "The source is named in full so that Centre can trace him against its own records. ";
        if (src == 0) r += "The source's identity is withheld from this report for his protection. ";
        r += "\n";
    } else r += "\nA full report follows by the pouch if Centre requires it.\n";
    r += "\n" + up(g.officer) + "\n";
    return r;
}

std::string Sim::writeUp(int rollId, int src, int rel, int cred, int lead, bool full) {
    Roll* x = roll(rollId);
    if (!x || !canWriteUp(*x)) return "That material has already gone, or has been written up.";
    x->wSrc = std::max(0, std::min(2, src)); x->wRel = std::max(0, std::min(5, rel)); x->wCred = std::max(0, std::min(5, cred));
    x->wLead = lead >= 0 && lead < 4 ? lead : -1; x->wFull = full;
    // writing it is the paperwork: it comes off what is in arrears, and costs a little effort
    g.paperwork = std::max(0.f, g.paperwork - (full ? 1.5f : 0.5f));
    g.fatigue = clampf(g.fatigue + (full ? 3.f : 1.f), 0, 100);
    if (x->wSrc == 2) if (Person* p = person(x->agentId)) {
        // a name in a report is a name in somebody's safe: more so if there is somebody at the station reading other men's reports
        bool mole = false;
        for (auto& o : g.officers) if (o.mole && !o.gone) mole = true;
        p->suspicion += mole ? 6 : 2;
    }
    return fstr("Your report on material No. %d is signed and goes with it", x->id) + (full ? " (a full report: an hour and a half off the paperwork)." : " (a short covering note).");
}

/**
 * At grading: the write-up changes what the material is worth to Centre, and Centre compares your rating of the source
 * and of the information with what it now knows.
 */
void Sim::judgeWriteUp(Roll& x, float& pts, std::string& line) {
    if (x.wSrc < 0) return;
    Person* p = person(x.agentId);
    float m = 1;
    m *= x.wFull ? 1.12f : 0.96f;                                     // a full report is worth reading
    m *= x.wSrc == 0 ? 0.92f : x.wSrc == 2 ? 1.06f : 1.f;             // a source Centre can weigh is worth more
    if (x.wLead >= 0) m *= x.wLead == x.sector ? 1.08f : 0.95f;       // leading with the right line
    // the truth about the source, on the same scale as your rating
    int truthRel = !x.genuine ? 4 : (p && p->fabricator) ? 2 : (p && controlled(*p)) ? 3 : (x.value >= 45 ? 0 : 1);
    int truthCred = !x.genuine ? 4 : x.value >= 72 ? 0 : x.value >= 45 ? 1 : x.value >= 25 ? 2 : 3;
    float stand = 0;
    std::string c;
    if (x.wRel == 5) c = "You did not rate the source.";
    else {
        int d = std::abs(x.wRel - truthRel);
        if (!x.genuine && x.wRel >= 3) { stand += 2; c = "Your doubts about this source were well founded: the material is false."; }
        else if (!x.genuine && x.wRel <= 1) { stand -= 2.5f; c = "You rated as reliable a source whose material is false. It has been noted."; }
        else if (d <= 1) { stand += 0.4f; c = "Your rating of the source is borne out."; }
        else { stand -= 0.3f * (d - 1); c = std::string(x.wRel < truthRel ? "You rated the source higher" : "You rated the source lower") + " than his material bears out."; }
    }
    if (x.wCred != 5) {
        int d = std::abs(x.wCred - truthCred);
        if (d <= 1) { stand += 0.2f; c += " Your view of the information is borne out."; }
        else if (x.wCred < truthCred) { stand -= 0.5f * (d - 1); c += " You claimed more for the information than it holds."; }
        else c += " The information is better than you thought.";
    }
    pts *= m;
    g.standCentre = clampf(g.standCentre + stand, 0, 100);
    if (stand > 0) g.assessment = std::min(92.f, g.assessment + 0.5f * stand);   // judging sources is a skill, and it is learned
    x.wComment = c;
    line = " Your report (" + std::string(REL_LABEL[x.wRel]).substr(0, 1) + (x.wCred == 5 ? std::string("6") : std::to_string(x.wCred + 1)) + "): " + c;
}
