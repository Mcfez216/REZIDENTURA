// casefiles.h - the training files: short cases made up of documents (a surveillance log, a dossier, a ledger ...) and
// questions about them, each answer explained. They teach the game's systems one at a time, away from the desk.
#pragma once
#include <string>
#include <vector>

struct CaseDoc {
    const char* title;
    const char* text;
};
struct CaseQ {
    const char* ask;
    std::vector<const char*> opts;
    int right;
    const char* why;                          // shown after the answers are handed in, right or wrong
};
struct CaseFile {
    const char* code;                         // "No. 1" etc.
    const char* title;
    const char* teaches;                      // the system of the game it is about
    const char* brief;
    std::vector<CaseDoc> docs;
    std::vector<CaseQ> qs;
    const char* debrief;                      // the instructor's last word
    const char* desk;                         // where this is at the desk
};

const std::vector<CaseFile>& caseFiles();
