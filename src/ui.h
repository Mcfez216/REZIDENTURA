// ui.h - the screens. Everything is drawn with Dear ImGui and is the same on every platform; the
// platform file (main_win32.cpp) opens the window, supplies textures, and calls App::frame().
//
//   ui.cpp       the frame, the title screen, the header and the folder tabs, popups, the order form
//   ui_tabs.cpp  the desk screens: planner, files, map, sites, material, Centre, report ...
//   ui_extra.cpp the conveniences: windows lifted off the desk, settings, keys, the checklist and notebook, the handbook
#pragma once
#define REZ_VERSION "1.7"
#include "gfx.h"
#include "skin.h"
#include "sim.h"
#include "net.h"
#include <deque>
#include <array>
#include <functional>
#include <set>

extern const char* const ORDER_HINT[N_OTYPE];     // one line on each kind of order (ui.cpp)
#include <map>

/** What the player has chosen about the program itself (kept in settings.ini beside the saved games, not in a save). */
struct Settings {
    bool multiMonitor = true;                 // windows may be dragged out of the main window, on to another screen
    bool rememberWindows = true;              // where the windows were is remembered between sessions
    float uiScale = 1.0f;                     // size of everything; takes effect when the game is next started
    bool fullscreen = false;
    bool monthlyBackups = true;               // keep the autosaves of the last three months as well
    bool runStopMeeting = true, runStopCable = false, runStopAlert = true;     // what stops "Run to the next event"
    int runMaxDays = 30;
    bool jumpAfterDay = true;                 // after End Day, turn to the report or the cables by itself
    bool musicOn = true;                      // the title music
    int musicVol = 40;                        // 0-100
    bool musicInGame = false;                 // and on the desk, not only on the title screen
    bool moodMusic = true;                    // a tense cue when a team is on you, a climax when an operation comes to its end
    bool sfxOn = true;                        // sound effects
    int sfxVol = 70;
    bool sfxClicks = true;                    // a soft click on buttons
    bool ambOn = true;                        // the city, quietly, under everything at the desk
    int ambVol = 30;
    int lang = 0;                             // the interface: 0 English, 1 Russian
    int pictures = 1;                         // faces and streets: 0 pixel art, 1 period photographs (config key "pics")
    bool coach = true;                        // the guide on the course: each step outlined
    bool walks = false;                       // play the walk to each of your meetings and drops on a street map
    bool simple = true;                       // Simple mode: only the screens a new player needs; the rest a click away
    bool tourDone = false;                    // the tour of the desk has been seen
    bool tooltips = true;
    bool oneClickPlan = true;                 // one click on a planner block opens its order form
    bool toasts = true;                       // after each day, short notices of what happened
    bool streetChoices = true;
    bool closeCalls = true;                   // after a close call with surveillance, show the replay
    bool dayReplay = false;                  // after End day, show the day on the map when something happened in the street
    bool scenes = true;                       // play your own long meetings and recruitment approaches as scenes                // decide yourself when a meeting or a drop meets surveillance
    bool confirmEndDay = false;               // ask before ending a day on which something urgent is still undone
    int palette = 0;                          // 0 the usual inks, 1 for colour-blind eyes (blue and vermilion)
    bool contrast = false;                    // faded ink drawn dark
    bool plain = false;
    std::string cases;                        // the training files: best mark for each ('-' not tried)                       // plain paper: no grain, wear, film or weather drawn over the desk
    int textPct = 100;                        // the size of the interface's text, at once (FontGlobalScale): 85-140
    int themeFor = -1;                        // the readability settings the colours of the controls were last made for
};

/** One finished career, as read back from service-records.txt. */
struct Record {
    std::string officer, rank, seed, ended, ending, postings;
    int background = 0, start = 0, difficulty = 1, recruited = 0, awards = 0;
    bool ironman = false;
    std::vector<int> cites;
};

struct App {
    Sim sim;
    Settings cfg;
    bool viewportsOk = false;                 // the platform can put windows outside the main one
    std::string iniPath;                      // where window positions are kept
    std::string pdfPath;                      // the handbook as a PDF, if it is installed
    std::string musicPath;                    // music\title.mp3 beside the program, if it is there
    std::string soundDir;                     // sounds\ beside the program: a <name>.wav there replaces a sound made in code
    std::string photoDir = "photos";          // photos\ beside the program: period street photographs, one folder per city
    int writingFrame = -10;                   // the frame the report to Centre was last on screen (for the sound of typing)
    bool haveSound(const std::string& name);  // sounds\<name>.mp3 or .wav is there
    std::string placeSound(const Site* s);    // amb_park..., amb_cafe... for a site that is a park or a café (if there is a recording), else ""
    void sfx(const char* name);
    int paceNow() const;                      // 0 story, 1 brisk, 2 fast, -1 a mixture of your own (ui_extra.cpp)
    void setPace(int k);               // a sound effect, if they are on
    void soundWatch();                        // every frame: sounds for what has just happened
    std::function<void(const std::string&)> openFile;   // open a file with whatever the system uses for it
    void loadSettings();
    void saveSettings();
    bool inGame = false, wantQuit = false, wantMinimise = false;
    // the launcher: the small window the game opens in (ui_launch.cpp)
    ImVec2 launcherSize() const;
    bool launcherDragAt(float x, float y) const;   // may the window be dragged from this point (it has no frame)?
    void recordCareer();                      // enter a finished career in the service records
    std::string saveDir = "saves";
    std::string manual = "manual.txt was not found beside the program.";
    float S = 1;                              // size of everything, relative to the design size

    void theme();                             // colours and spacing; call once after the fonts are loaded
    void frame();                             // draw one frame

    bool saveTo(const std::string& path);
    bool loadFrom(const std::string& path);
    void autosave();
    void doEndDay(bool run);
    std::string skipText;
    const std::string& noteText() const { return note; }       // (for the UI test)
    void selectSite(int id) { selSite = id; }
    const Order& editing() const { return ed; }                    // what happened while the days were run through, and why the run stopped

    enum { T_PLAN, T_NOTES, T_PEOPLE, T_MAP, T_SITES, T_BOARD, T_MAT, T_CENTRE, T_REPORT, T_STATION, T_SURV, T_ACC, T_STATS, T_HOME, T_CAREER, T_MANUAL, T_ONLINE, N_TAB };
    int tab = T_PLAN;
    int stationView = 0;
    bool openCases = false;                   // the training files (ui_cases.cpp)
    int caseSel = -1, caseDoc = 0;
    std::vector<int> caseAns;
    bool caseGraded = false;
    int caseRight = 0, caseAnswered = 0;
    void casesWindow(ImVec2 centre);
    int caseBest(int i) const;                      // the Station screen: 0 the station, 1 its management (ui_station.cpp)
    void stationMgmt();
    // the internal career (ui_internal.cpp)
    static bool internalTab(int t);
    static const char* internalTabLabel(int t);
    static const char* internalGroup(int t);
    bool drawInternalTab(int t);
    std::string iTeamText(const ITeam& t);
    void tabIOps();
    void tabIForeigners();
    void tabICases();
    void tabIInformers();
    void tabIRecord();
    int iFxSel = -1, iCaseSel = -1, iSusSel = -1;
    int newInternal = 0;                      // a year: begin in the Second Chief Directorate in Moscow
    void setDelegate(int mask);               // what the deputy decides (DL_*), and whether he is on at all
    static const char* depthName(int mask);
    static int depthPreset(int i);            // 0 light, 1 standard, 2 full control
    bool popped[N_TAB] = {};                  // which screens have been lifted off the desk into windows of their own
    void popOut(int t, bool out);
    void resetWindows();
    void closeWindows();

    // --- for the automated UI test: where each named widget was drawn last frame
    static bool recordRects;
    static std::map<std::string, std::array<float, 4>> rects;
    static std::map<std::string, std::array<float, 4>> rectClip;   // the visible part of the window it was drawn in (a list scrolled past it)
    static std::map<std::string, void*> rectRoot;        // the top window each control was drawn in (the guide: is it under a form?)
    static std::map<std::string, int> rectFrame;        // the frame each control was last drawn in (for the guide)
    static int comboOpenFrame;                          // the last frame a drop-down list was open (the guide keeps out of its way)
    // the guide (ui_coach.cpp)
    struct CoachStep { std::string key, text; std::function<bool()> done; std::string why; };
    std::vector<CoachStep> coachSteps();
    void coachDraw();
    int tourStep = 0, tourLen = 0;
    bool orderShown = false;                  // the order form was on the screen in the last frame
    Order& orderBeingEdited() { return ed; }  // (for the tests)
    bool openKeys = false;                    // the card of keyboard shortcuts (F3)
    std::string cableFind;                    // the search box over the cables
    struct Undo { int day = -1, block = 0; bool wasSet = false; Order before; };
    std::vector<Undo> undo;                   // the Planner's last changes, for Ctrl+Z
    void rememberForUndo(int day, int block);
    void undoPlan();

    void showMoment(const char* ru, const char* en, unsigned ink);
    int page = 0;                             // 0 home, 1 a new career, 2 load, 3 service records, 4 play online

    // ---- real time: the wall clock drives the world (ui_realtime.cpp)
    int64_t clockOffset = 0;                  // seconds added to the wall clock (the tests move time on with it)
    int64_t nowReal() const;
    int64_t nowGameMin() const { return sim.gameMinuteAt(nowReal()); }
    void realtimeTick();                      // called every frame: ends the days the clock has finished
    bool blockLocked(int day, int block) const;   // that block has already begun
    std::string awayNote;                     // what happened while you were away, shown once
    int mapMode = 0;                          // how you travel when you click the grid: 0 on foot, 1 the Embassy car, 2 a taxi
    int lookType = ST_MEET;                   // what kind of site to look for where you stand
    int selCellX = -1, selCellY = -1;         // the square chosen on the city grid
    std::string lastHere;                     // what came of the last thing you did on the spot
    // ---- online: a career kept on a world server (ui_online.cpp)
    struct Online {
        net::Conn c;
        int state = 0;                        // 0 off, 1 connecting, 2 connected, 3 greeted, 4 logged in
        bool reg = false, inWorld = false;    // registering a new name; the game on the desk is the online career
        std::string host = "localhost", user, pass, status, world, city, motd, title, corp;
        int port = 7468, faction = 0, theatre = TH_LONDON, saveVer = 0, lastUpDay = -1;
        int64_t worldStart = 0, lastMsg = 0;
        double t0 = 0, lastWho = -99, lastMsgs = -99, lastPres = -99, lastUp = 0;
        bool uploading = false;
        std::deque<std::function<void(const std::vector<std::string>&)>> waiting;
        std::vector<std::vector<std::string>> who, msgs, corps;
        int chan = 0, sel = -1;               // channel shown: 0 all, 1 world, 2 faction, 3 corporation, 4 private
        std::string input, newCorp, newCorpDesc, post;
        char hostBuf[96] = "localhost:7468", userBuf[24] = "", passBuf[40] = "";
        double lastEv = -99;
        bool ciMode = false;                  // signed in as an officer of the security service: the desk, not a career
        // the counter-intelligence desk, as the server last described it
        int wd = 0, expelled = 0, arrested = 0, turned = 0, team = 0, teamMask = 7, teamOff = 0;
        std::vector<std::vector<std::string>> ciOff, ciTeams, ciSites, ciPersons, ciTargets, ciReports;
        std::string ciSel, pitchText;
        double lastCi = -99;
        // the social side
        std::vector<std::vector<std::string>> gaz, board;
        double lastGaz = -99;
        int view = 0, favBlock = 2, favOff = 1, giftSel = -1;
        bool helpOn = true;
        // the one world (world_config.h): which war, its calendar, and signing up
        int era = 0, fromDay = 0, toDay = 0, home = TH_LONDON, cityIdx = 0;
        bool mailing = true, remember = true, forceNew = false, newMode = false, credsRead = false;
        bool forgot = false, resetting = false;          // "Forgotten your password?": a new one by e-mail
        bool tlsMode = false, triedPlain = false;
        bool illegal = false;                            // new careers in the world as an illegal        // encrypted (wss://); and whether it has already fallen back to ws://
        std::string forceUrl;
        char emailBuf[128] = "";
        std::vector<std::vector<std::string>> hall, notes, joints;
        std::string noteInput;
        int depositAmt = 50, payAmt = 20, jointPerson = -1, jointCol = -1, dfCol = -1;
        double lastNotes = -99;
    } on;
    std::string passShow;                      // a password just made by the server: the note offers to copy it or save it
    bool passPeek = false;                     // the launcher shows the remembered password
    std::string savePasswordFile();            // writes it to a text file in the saves folder; returns the full path
    int onlineWorldDay() const;                // today's date in the world, from its clock
    void onlineCreds(bool write);              // the name and password remembered on this computer
    bool online() const { return on.state == 4; }
    bool tabShown(int i) const;               // in Simple mode the specialist screens are left out of the list
    void onlineConnect(bool reg);
    void onlinePoll();                        // every frame
    void onlineSend(const std::vector<std::string>& req, std::function<void(const std::vector<std::string>&)> cb = nullptr);
    void onlineDrop(const std::string& why);
    void onlineUpload();
    void onlineEnterWorld(const std::vector<uint8_t>& save, int ver);
    void tabOnline();
    void launchOnline();
    void ciScreen();                          // the security service's desk (ui_online.cpp)
    void ciRefresh();
    void whereYouAre();                       // the panel beside the map in a real-time career     // for the tests: bring a stamp down now
private:
    int wantTab = -1;
    int selRow = 0, selCol = 1;               // planner cell
    int selPerson = -1, selSite = -1, selRoll = -1, selReq = -1, selCable = -1, selOfficer = -1, selLog = -1, selDistrict = -1;
    int reportDay = -1;
    int calDay = -1, tornDay = -1;            // the calendar page torn off when a day ends
    double tornT = -10;
    bool showClosed = false, showRetired = false, cardOpen = true, showRoutine = true;
    Order copied;
    bool hasClip = false;

    // popups
    std::string note;
    std::string confirmText;
    std::function<void()> confirmAction;
    bool openEditor = false, openNew = false, openSave = false, openLoad = false, openInstr = false;
    int edDay = 0, edBlock = 0;
    std::set<long long> prefilled;           // agreed meetings whose agenda has been filled in this session
    Order ed;
    std::string edError;
    char saveBuf[40] = "posting";
    int newDifficulty = 1;
    std::vector<std::string> loadList;
    int instrPerson = -1, instrTempo = -1, instrReq = -2;
    bool instrCallout = false;
    bool openFlat = false;
    bool openWrite = false;
    bool openPaper = false;                   // the week's newspaper
    int extraSeen = -1;                       // the special edition last opened by itself
    bool openAlbum = false;                   // the career album
    void albumPopup();
public:                                   // (the tests fill in the pad and pick the item)
    int& testSelRoll() { return selRoll; }
    bool openDark = false, openPad = false;   // the darkroom and the cipher pad: the officer's own hands
    int darkRoll = -1;
    double darkT0 = 0;
    float darkSecs = 6;
    int padPlain[20] = {}, padKey[20] = {};
    char padIn[4][8] = {};
    void darkroomPopup();
    void padPopup();
    void numbersPopup();                      // an illegal takes Centre's broadcast off with the pad
    bool openNums = false;
    bool deskJump = false;                    // the order's page: scroll down to the desk at Centre
    char numIn[8] = {};
    int spotDecision = -1, spotPick = -2;     // watcher-spotting on a street decision: which decision, and which face you picked (-1 none of them)
    void spotPanel(const Decision& d, float PW);
    int wRoll = -1, wSrc = 1, wRel = 5, wCred = 5, wLead = -1;
    bool wFull = true;
    int flatDistrict = -1;
    bool openKomp = false;
    int kompPerson = -1, kompKind = 0;
    int leaveWeeks = 3, wifeSite = -1, skimSel = 0;
    // conveniences (ui_extra.cpp)
    bool openSettings = false, resetPending[N_TAB] = {};
    int focusTab = -1;
    bool sureEndDay = false;
    std::string filter;                       // the card index, filtered
    std::string manualFind;
    int manualSection = -1;
    int renamePerson = -1, notePerson = -1;
    std::string renameBuf;
    int edRepeat = 0;
    std::string lastQuick;
    struct Toast { std::string text; int tab; double t0; bool cable; };
    std::vector<Toast> toastList;
    void pushToasts(int fromDay, size_t cablesBefore);
    void drawToasts();
    // a rubber stamp brought down across the desk for the moments that matter: a recruitment, a man brought out, a promotion
    struct Moment { std::string ru, en; unsigned ink = 0; double t0 = -100; };
    Moment moment;
    int closeCallGen = 0;                     // the career the close call shown belongs to
    std::string closeCallText;                // the replay of today's close call, while it is shown
    void drawMoment();
    void drawTab(int t);
    void poppedWindows();
    void settingsPopup(ImVec2 centre);
    void extraPopups(ImVec2 centre);
    void shortcuts();
    void tabNotes();
    void rotateBackups();

public:
    // the launcher (ui_launch.cpp): the New career choices are public, so that the tests can set them
    bool peekDone = false, peekOk = false, lastInGame = false;
    std::string peekLine1, peekLine2;
    std::string newName = "Sokolov", newSeed;
    int newStart = 0, newBackground = 0, newScenario = 0;
    bool quickGo = false;                     // 'One evening' on the title screen: begin a short scenario at once
    int newDepth = 0;                            // how much you run yourself: 0 light, 1 standard, 2 full control (depthPreset)
    int newSbWatch = 100, newSbBudget = 100, newSbEvents = 100;   // sandbox rules for a new career
    int newNature = 0, newKids = -1;             // the officer's nature; children (-1: as the world number decides)
    std::string previewKey, previewText;         // the personnel file shown on the New career page, made again when a choice changes
    std::string careerPreview(uint64_t seed);
    bool newRealtime = true;
    int newRtPace = 0;                        // real time: several times a day, once a day, unhurried
    int newAgency = 0;                        // 0 the KGB, 2 the friends (HVA)
    bool newIllegal = false;                  // an illegal: no Embassy, no immunity
    bool newIronman = false;
private:
    std::vector<std::string> loadInfo;
    std::vector<Record> archive;
    bool archiveRead = false;
    void peekAutosave();
    void readArchive();
    std::vector<bool> citationsEarned();
    void launchHome();
    void launchNew();
    void launchLoad();
    void launchRecords();

    // screens (ui.cpp)
    void titleScreen();
    void gameScreen();
    void interludeScreen();
    void overScreen();
    void header(ImVec2 a, ImVec2 b);
    void nav(ImVec2 a, ImVec2 b);
    void popups();
    void orderEditor();
    void beginEdit(int day, int block);
    void planAt(Order o, int block);           // open the order form, filled in, on the next free block of that kind
    void sitePlanButtons(const Site& s);       // 'meet here', 'empty this drop' ... under a site's card
    std::string place(Order o, int day, int block);
    void resetSelection();

    // desk screens (ui_tabs.cpp)
    void tabPlanner();
    void tabContacts();
    void tabMap();
    void tabSites();
    void tabMaterial();
    void tabCentre();
    void tabReport();
    // ---- (ui_fun.cpp) the day on the map, the brush pass, tradecraft, the daily challenge
public:                                   // (the tests open the replay and read the day)
    /** The thing a piece of text is about (a camera, film, money...), as a photograph from photos/objects: 0 when none. */
    ImTextureID itemPhoto(const std::string& text, uint32_t seed);
    bool openReplay = false;
    static int todayUnix();
    void testSelectPerson(int id) { selPerson = id; }      // (the tests pick a file, and read what was said)
    const std::string& testNote() const { return note; }
    void testClearNote() { note.clear(); }
private:
    bool mapReplay = false;
    double replayT0 = 0;
    int replayStep = 0;
    void replayWindow();
    bool replayReady() const;                 // the last day played has trips to show
    int brushDec = -1;                        // the decision the brush pass game was started for
    double brushT0 = 0;
    int brushGame(const Decision& d, float PW);    // -1 while it runs; else the option chosen
    void perkPanel(float h);
    int quickChallenge = 0;                   // the daily challenge: begin today's case at once
    std::map<int, int> chalBest;              // your best score on each day's challenge (kept in challenges.tsv)
    std::vector<std::vector<std::string>> chalBoard;   // today's board, from the server
    int chalBoardDay = -1;
    bool chalRead = false, chalRecorded = false;
    void readChallenges();
    void recordChallenge();                   // at the end of a challenge: keep the score, and send it if online
    void challengeRow(float w);
public:                                   // (the tests make a case, and read the reception and the letters)
    // cases of your own making, and the weekly challenge (ui_fun.cpp)
    int caseTh = 1, caseOpIdx = 0, caseDiff = 1;
    std::string caseSeedText, casePaste, caseErr;
    void launchCase();                        // launcher page 6: make a case, share it as a code, or play one from a code
    void weekRow(float w);
    void startCase(const Sim::CareerOpts& o, uint64_t seed);
    std::vector<std::vector<std::string>> weekBoard;
    int weekBoardWeek = -1;
    static int thisWeek() { return (todayUnix() + 3) / 7; }
    int recDec = -1, recMask = 0;             // the reception: whom you have chosen to talk to
    int receptionGame(const Decision& d, float PW);   // -1 while you choose; else 100 + the guests talked to (a bit each)
    int dropDec = -1;                         // the dead drop serviced by hand
    struct WalkPed { int x = 0, y = 0, coat = 0, hat = 0, extra = 0, base = 2; bool watcher = false, lost = false; };
    struct WalkSeen { int step = 0, kind = 0; std::vector<int> who; };
    struct WalkState {
        int dec = -1, x = 0, y = 0, steps = 0, looks = 0, limit = 0, phase = 0, result = -1, csLeft = 1;  // phase 0 walking, 1 at the place, 2 the truth
        bool metroHot = false;                // something a team writes down: the metro, or doubling back on them
        int gx = 7, gy = 0, fromX = 0, fromY = 0, doubles = 0;
        double moveT0 = -10;
        std::set<int> blocked;                // streets closed (roadworks): a*64+b, a < b
        uint32_t rng = 1;
        std::vector<int> node;                // 0 street, 1 shop window, 2 metro, 3 department store
        std::vector<std::pair<int, int>> path;
        std::vector<WalkPed> peds;
        std::vector<WalkSeen> seen;
        std::set<int> marked;                 // looks (coat, hat, extra) you have marked as suspect
        std::set<int> flagged;                // people your own team signalled
        std::string msg;
    } walk;
    int walkGame(const Decision& d, float PW);         // -1 while it runs; then the walk's result (Sim: walkForce)
    double dropT0 = 0;
    int dropGame(const Decision& d, float PW);         // -1 while it runs; 0 walked on, 1 clean, 2 in a hurry
    int lettersPerson = -1;                   // the agent whose letters are open
    void lettersWindow();
private:
    void reportView(const std::vector<std::string>& lines, int day);
    void tabStation();
    void tabSurveillance();
    void tabAccounts();
    void tabReturns();
    void tabPrivate();
    void vehicleCards(float width, float height);
    void tabCareer();
    void tabManual();
    void dossierView(const Person& p);
    void officerView(const Officer& o);
    void cableView(const Cable& c, int index);
    void drawMap(ImVec2 a, ImVec2 b);
    void instructorCard(float width);

    // documents and pictures
    /** A panel on the desk: a dark frame with brass trim and, if `title` is given, a title bar. A paper colour
        (C_PAPER, C_TELETYPE, ...) puts a sheet of that paper inside the frame, for documents; C_CARD and
        C_LEDGER make a dark register. The content goes in a child window; close it with docEnd(). */
    bool docPanel(const char* id, ImVec2 size, unsigned colour, float pad, const char* title, const char* hint = nullptr, ImGuiWindowFlags flags = 0);
    bool docBegin(const char* id, ImVec2 size, unsigned colour, float pad = 14, ImGuiWindowFlags flags = 0) { return docPanel(id, size, colour, pad, nullptr, nullptr, flags); }
    void docEnd();
    struct DocFrame { ImVec2 a, size; int colours; };
    std::vector<DocFrame> docStack;
    void docTitle(const char* ru, const char* title, const char* hint = nullptr);
    int era() const;
    ImTextureID facePhoto(const Person& p);
    void tabBoard();                          // the case board: who knows whom (ui_tabs.cpp)
    int boardFocus = -1;                      // card the pointer last rested on (key: kind * 1000000 + id)
    ImTextureID candidPhoto(const Person& p);
    ImTextureID officerPhoto(const Officer& o);
    ImTextureID myPhoto();
    ImTextureID sitePhoto(const Site& s);
    ImTextureID scenePhoto(int key, int scene);
    /** A real photograph of the city for this kind of scene, or 0 if the photos folder has none. */
    ImTextureID realPhoto(const std::string& key, uint32_t seed, int theatre, int scene, int era);
    /** Switch between pixel art (0) and old prints (1), and draw every face and street again. */
    void setPictures(int v);
};

// ---------------------------------------------------------------------------- widgets shared by ui.cpp and ui_tabs.cpp
void uiRec(const std::string& key);                       // remember where the last item was drawn (for the UI test)
// every clickable thing makes the same click: ImGui's own widgets, wrapped, mark the frame as uiBtn does
extern bool g_uiClicked;
template <class... A> inline bool uiSelectable(A&&... a) { bool r = ImGui::Selectable(std::forward<A>(a)...); if (r) g_uiClicked = true; return r; }
template <class... A> inline bool uiInvisibleButton(A&&... a) { bool r = ImGui::InvisibleButton(std::forward<A>(a)...); if (r) g_uiClicked = true; return r; }
template <class... A> inline bool uiCheckbox(A&&... a) { bool r = ImGui::Checkbox(std::forward<A>(a)...); if (r) g_uiClicked = true; return r; }
template <class... A> inline bool uiRadioButton(A&&... a) { bool r = ImGui::RadioButton(std::forward<A>(a)...); if (r) g_uiClicked = true; return r; }
template <class... A> inline bool uiMenuItem(A&&... a) { bool r = ImGui::MenuItem(std::forward<A>(a)...); if (r) g_uiClicked = true; return r; }
/** A tab: the click when it is chosen, not every frame it stays open. */
inline bool uiTabItem(const char* label) { bool r = ImGui::BeginTabItem(label); if (ImGui::IsItemClicked()) g_uiClicked = true; return r; }
template <class... A> inline bool uiSmallButton(A&&... a) { bool r = ImGui::SmallButton(std::forward<A>(a)...); if (r) g_uiClicked = true; return r; }
bool uiBtn(const char* label, ImVec2 size = ImVec2(0, 0));
/** The one button on a screen that matters most: filled, in red. */
bool uiPrimary(const char* label, ImVec2 size = ImVec2(0, 0));
bool uiCheck(const char* label, bool* v);
/** A dialogue: a framed modal with a title bar of its own (the part of `name` before "##"). End it with uiEndModal(). */
bool uiModal(const char* name, bool* open = nullptr, ImGuiWindowFlags flags = 0, const char* title = nullptr);
void uiEndModal();
/** A heading inside a panel: letter-spaced capitals in brass, and a rule. */
void uiSection(const char* title);
/** A table's header row, in the panel style. */
void uiHeaders(const std::vector<const char*>& tips = {});
/** True when the paper colour is a document (a sheet inside the frame) rather than a dark register. */
bool isPaper(unsigned colour);
struct Opt { std::string label; int value; };
bool uiCombo(const char* label, int& value, const std::vector<Opt>& opts, float width = 0);
/** A text box that edits a std::string (one line, or several if a height is given). */
bool uiText(const char* id, std::string& s, ImVec2 size = ImVec2(0, 0), bool multiline = false, const char* hint = nullptr);
/** How one line of typed text is to look: its colour and font may be changed. */
typedef std::function<void(const std::string& line, ImU32& col, ImFont*& f)> LineStyle;
/** Typewritten text, wrapped to the width available, laid out as ImGui items so that it scrolls. */
void uiTyped(const std::string& text, ImU32 col, ImFont* f = nullptr, const LineStyle& style = nullptr, uint32_t seed = 1);
/** A slip of paper that works as a button: a Russian word, and the English under it. */
bool uiSlip(const char* id, const char* ru, const char* en, ImVec2 size, float S, unsigned paper = gfx::C_CARD, ImU32 ink = 0);
