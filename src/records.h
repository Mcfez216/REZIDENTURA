// records.h - the service records kept across careers: the citations a career can earn, and the ways a
// career can end. The game writes one line per finished career to "service-records.txt" beside the saves.
#pragma once

struct Citation { const char* title; const char* text; };
enum {
    CI_FULL, CI_GENERAL, CI_BANNER, CI_CLEAN, CI_RECRUITER, CI_NETWORK, CI_NOBODY, CI_WASHINGTON, CI_BONN,
    CI_HARD, CI_IRONMAN, CI_PNG, CI_TAKEN, CI_LATE, CI_ALLBACK, CI_BROUGHT_OUT,
    CI_HONEY, CI_DEFECTOR, CI_STEADY, CI_CIPHER, CI_ADS, CI_NUMBERS, CI_DESK, CI_WIFE, CI_LATIN, CI_SOBER, CI_MOLEHUNT, CI_INTHEACT, N_CITATION
};
inline const Citation CITATIONS[N_CITATION] = {
    {"Full term", "Serve until August 1991."},
    {"General's stars", "Retire as a Major-General."},
    {"Red Banner", "Be awarded the Order of the Red Banner for a tour."},
    {"Clean record", "Reach 1991 without being expelled or recalled."},
    {"Recruiter", "Recruit ten agents in one career."},
    {"A network", "Leave six agents in place at the end of a tour."},
    {"Nobody lost", "Recruit three agents in one tour and lose none of them."},
    {"The main adversary", "Complete a tour in Washington."},
    {"Rezident", "Command the station in Bonn."},
    {"Unforgiving", "Reach 1991 on the Unforgiving setting."},
    {"One life", "Reach 1991 in an ironman career."},
    {"Persona non grata", "Be expelled by name."},
    {"Taken in", "Recruit a man who was the adversary's all along."},
    {"Late start", "Reach 1991 in a career begun after 1968."},
    {"Every road", "Finish careers with all four backgrounds."},     // counted across careers, not within one
    {"Nobody left behind", "Bring an agent out to the Soviet Union before the other side can take him."},
    {"Not for sale", "Report a compromise by the other side, or turn it into a game."},
    {"Came over", "Bring a genuine Western defector out."},
    {"Steady hands", "Develop a film yourself at 90 or better."},
    {"Hand cipher", "Encipher twenty cables yourself with the pad."},
    {"Personal column", "Bring an agent to a meeting with a small advertisement."},
    {"Every broadcast", "As an illegal, decode ten broadcasts from Centre correctly."},
    {"A good eye", "Judge all three cases right at the desk in Centre."},
    {"Both of you", "See the other side's approach to your wife played back to the end."},
    {"The Latin quarter", "Serve tours in both Rome and Paris."},
    {"On mineral water", "Reach 1991 hardly drinking at all."},
    {"Molehunter", "In the Second Chief Directorate, arrest three traitors in one career."},
    {"In the act", "In the Second Chief Directorate, take a Western intelligence officer at a drop in Moscow."},
};

struct Ending { const char* key; const char* title; };
inline const Ending ENDINGS[] = {
    {"1991-general", "August 1991: a department in the new service"},
    {"1991-kept", "August 1991: kept on"},
    {"1991-retired", "August 1991: retired to a bank in the Arbat"},
    {"1991-committee", "August 1991: on the State Committee's list"},
    {"1991-whitehouse", "August 1991: at the White House"},
    {"1991-burned", "August 1991: the files burned"},
    {"internal-kept", "August 1991: the Lubyanka, kept on"},
    {"internal-retired", "August 1991: the Lubyanka, retired"},
    {"archives", "A desk in the archives"},
    {"reserve", "Transferred to the reserve"},
    {"lefortovo", "Lefortovo"},
    {"defector", "Defector"},
};
constexpr int N_ENDING = (int)(sizeof(ENDINGS) / sizeof(ENDINGS[0]));
