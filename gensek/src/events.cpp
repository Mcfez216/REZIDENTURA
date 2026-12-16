// events.cpp - what happens: the history that may come (and may not), and the crises your choices bring on.
// Dated events fire once their date comes and their conditions hold; the others are drawn by chance each quarter.
#include "game.h"
#include <algorithm>

namespace gs {

std::vector<Event> EV;
static std::map<Str,size_t> IDX;

const Event* event(const Str& id) { auto i = IDX.find(id); return i == IDX.end() ? nullptr : &EV[i->second]; }
Str eventTitle(const Event& e, const Str& ctx) { return e.titleF ? e.titleF(ctx) : e.title; }

using ChFn = std::function<std::vector<Choice>(const Str&)>;
static ChFn CH(std::vector<Choice> v) { return [v](const Str&) { return v; }; }
#define TEXT(s) [](const Str&) { return Str(s); }
#define RUN [](const Str& ctx)
#define REQ [](const Str& ctx)

static Event& ev(const Str& id, const Str& title, const Str& pic, int y = 0, int q = 1) {
    Event e; e.id = id; e.title = title; e.pic = pic; e.y = y; e.q = q;
    EV.push_back(e); return EV.back();
}
static void indiaFree() {
    Country* c = C("IND"); c->b = "neutral"; c->g = "democracy"; c->a = ""; c->n = "India";
    transfer("IND", "PAK BGD", "PAK", 0.25); transfer("IND", "MMR", "BUR", 0.05);
    for (const char* id : {"PAK", "BUR"}) { Country* x = C(id); x->b = "neutral"; x->a = ""; }
    C("PAK")->g = "military"; C("PAK")->r = -5; C("BUR")->g = "democracy";
}
static bool isComm(const char* id) { Country* c = C(id); return c && !c->hidden && c->g == "communist"; }
static bool bloc(const char* id, const char* b) { Country* c = C(id); return c && !c->hidden && c->b == b; }
static double st(const char* k) { return G.st[k]; }
static void fascist(const char* id) { Country* c = C(id); c->g = "fascist"; c->b = "axis"; c->r = std::min(c->r, -20.0); }

void initEvents() {
    if (!EV.empty()) return;

    // ======================================================================== 1922-1929
    { auto& e = ev("intro", "The General Secretary", "kremlin", 1922, 2);
      e.text = TEXT("The Central Committee has made you General Secretary: a dull post, everyone says, for keeping files and filling vacancies. "
                    "Lenin lies half-paralysed at Gorki. The Civil War is won, but the country is ruined: factories idle, villages hungry, "
                    "the capitalist powers waiting for the Bolsheviks to fall. Whoever controls the files controls the Party. Where do you begin?");
      e.ch = CH({{"Visit Lenin at Gorki every week", {{"fac.hard",5},{"prestige",2}}},
                 {"Fill every provincial post with your own people", {{"pc",3},{"fac.hard",-2},{"corrupt",2}}},
                 {"Cultivate the commanders of the Red Army", {{"fac.mil",7}}}}); }
    { auto& e = ev("mussolini", "The March on Rome", "crowd", 1922, 4);
      e.text = TEXT("Blackshirts have marched on Rome and the King has made Benito Mussolini prime minister. A new creed is born, sworn to destroy ours.");
      e.ch = CH({{"Recognise him: business is business", {{"rel.ITA",10}}, RUN { fascist("ITA"); F("fascistItaly") = 1; C("ITA")->r = 0; }},
                 {"Denounce fascism to the world", {{"red.ITA",6},{"inf",1}}, RUN { fascist("ITA"); F("fascistItaly") = 1; }}}); }
    { auto& e = ev("union", "The Treaty of Union", "map", 1922, 4);
      e.text = TEXT("Russia, Ukraine, Byelorussia and the Transcaucasian republics must be joined in one state. Lenin wants a union of equals, each "
                    "republic free in law to leave. Others want the republics simply absorbed into Russia. The choice will shape every quarrel to come.");
      e.ch = CH({{"A union of equal republics", {{"nat.ssr",-8},{"fac.reform",4},{"prestige",2}}},
                 {"Absorb them into Russia: one state, one centre", {{"nat.ssr",15},{"fac.hard",6},{"pc",2}}}}); }
    { auto& e = ev("scissors", "The Scissors Crisis", "chart", 1923, 3);
      e.text = TEXT("The prices of manufactured goods have soared while grain is cheap: drawn on a chart, the two lines open like scissors. "
                    "Peasants will not sell grain for money that buys nothing.");
      e.ch = CH({{"Pay the peasants more for grain", {{"agri",3},{"rub",-4},{"morale",2},{"fac.reform",3}}},
                 {"Force factories to cut their prices", {{"rub",-6},{"consumer",4},{"fac.hard",-2}}},
                 {"Let the market sort it out", {{"morale",-4}}}}); }
    { auto& e = ev("lenin", "Lenin Is Dead", "kremlin", 1924, 1); e.big = true;
      e.text = TEXT("Vladimir Ilyich died last night at Gorki. Before the end he dictated a letter to the Party Congress. It says the General "
                    "Secretary has concentrated unlimited power in his hands, and should be removed.");
      e.ch = CH({{"Read it only to the delegations, behind closed doors", {{"fac.hard",4},{"fac.reform",-4},{"pc",2}}},
                 {"Read it aloud and offer to resign: a gamble", {}, RUN {
                     if (chance(0.7)) { for (auto& f : G.fac) f.second.mem += 8; G.st["prestige"] += 4; log("The Congress begs you to stay. Your position is stronger than ever.", "good"); }
                     else { for (auto& f : G.fac) f.second.mem -= 10; log("Some delegates vote to accept. You survive, but weakened.", "bad"); } }},
                 {"Embalm him in a mausoleum on Red Square", {{"morale",3},{"prestige",3},{"fac.hard",3},{"culture",-2}}}}); }
    { auto& e = ev("leftopp", "The Left Opposition", "crowd", 1925, 4);
      e.text = TEXT("Trotsky and his followers attack the New Economic Policy as a surrender to the kulaks. They demand rapid industrialisation "
                    "at home and revolution abroad, and they are popular with the young.");
      e.ch = CH({{"Take up their programme", {{"fac.hard",6},{"fac.reform",-6},{"industry",1}}},
                 {"Expel them from the Party", {{"fac.sec",5},{"fear",3},{"pc",2},{"fac.reform",-2}}},
                 {"Deport Trotsky abroad", {{"pc",3},{"prestige",-2},{"flag.trotsky",1}}}}); }
    { auto& e = ev("warscare", "The War Scare", "war", 1927, 2);
      e.text = TEXT("Britain has raided our trade mission in London and broken off relations. Our envoy in Warsaw has been shot. The newspapers "
                    "say war is coming; peasants are hoarding grain and salt.");
      e.ch = CH({{"Rearm at once", {{"army",4},{"rub",-4},{"fac.mil",4},{"rel.UK",-10}}},
                 {"Blame the hoarders and arrest a few", {{"fear",3},{"food",-3},{"fac.sec",3}}},
                 {"Quiet diplomacy", {{"inf",-2},{"rel.UK",8},{"tension",-3}}}}); }
    { auto& e = ev("graincrisis", "The Grain Procurement Crisis", "famine", 1928, 1);
      e.cond = [] { return G.laws["agri"] == "private" || G.laws["agri"] == "coop"; };
      e.text = TEXT("The state's grain collections have fallen short by a quarter. The peasants say the prices are too low; the cities will be "
                    "hungry by spring. Some in the Politburo want to take the grain by force, as in the Civil War.");
      e.ch = CH({{"Emergency measures: requisition the grain", {{"food",-4},{"rub",8},{"morale",-5},{"fear",4},{"fac.hard",5},{"nat.UKR",5}}},
                 {"Raise the procurement price", {{"rub",-8},{"agri",2},{"fac.reform",4}}},
                 {"Buy grain abroad", {{"hard",-0.5},{"food",6}}, nullptr, REQ { return G.hard >= 0.5; }, "0.5 bn $"}}); }
    { auto& e = ev("greatbreak", "The Year of the Great Break", "factory", 1929, 2);
      e.cond = [] { return G.laws["econ"] == "nep"; };
      e.text = TEXT("The New Economic Policy has rebuilt the country, slowly. The capitalist world is arming. Planners in Gosplan have a draft: "
                    "a Five-Year Plan that would double industry, paid for by the villages. It needs collective farms to squeeze the grain out.");
      e.ch = CH({{"The Plan and collectivisation, both at once", {{"fac.hard",8},{"fac.reform",-6}}, RUN { G.laws["econ"] = "plan"; G.laws["agri"] = "collect"; G.lawT["econ"] = G.lawT["agri"] = G.t; F("collectivised") = 1; }},
                 {"The Plan, but leave the peasants alone", {{"fac.hard",3}}, RUN { G.laws["econ"] = "plan"; G.lawT["econ"] = G.t; }},
                 {"Keep the New Economic Policy", {{"fac.hard",-8},{"fac.reform",6}}}}); }
    { auto& e = ev("crash", "Crash on Wall Street", "chart", 1929, 4);
      e.text = TEXT("The New York stock exchange has collapsed. Banks are failing across America and Europe; millions are out of work. "
                    "Capitalism is in crisis, as Marx foretold, and American engineers are suddenly glad of Soviet contracts.");
      e.ch = CH({{"Hire American engineers and buy whole factories", {{"hard",-0.6},{"industry",4},{"tech",2}}, nullptr, REQ { return G.hard >= 0.6; }, "0.6 bn $"},
                 {"Tell the world's workers their hour has come", {{"prestige",3},{"inf",2},{"red.west",4}}},
                 {"Sell them our grain, cheap", {{"food",-4},{"hard",0.5}}}}); }

    // ======================================================================== the 1930s
    { auto& e = ev("famine32", "Famine in the Villages", "famine", 1932, 2);
      e.cond = [] { return G.laws["agri"] == "collect" && st("food") < 40; };
      e.text = TEXT("Collectivisation has wrecked the harvest. In Ukraine and Kazakhstan the villages are starving; peasants eat bark and "
                    "worse, and try to flee to the cities. Grain is still being exported to pay for factories.");
      e.ch = CH({{"Keep the quotas and the exports", {{"hard",0.5},{"pop",-3},{"nat.UKR",15},{"nat.KAZ",10},{"griev.UKR",30},{"griev.KAZ",25},{"morale",-4},{"fear",5},{"fac.hard",3}}},
                 {"Stop exports and send relief", {{"rub",-8},{"food",12},{"fac.hard",-4},{"fac.reform",4}}, RUN { (void)ctx; G.exp["grain"] = 0; }},
                 {"Seal the villages; it is sabotage", {{"pop",-4},{"fear",8},{"prestige",-3},{"nat.UKR",20},{"nat.KAZ",12},{"griev.UKR",45},{"griev.KAZ",30}}}}); }
    { auto& e = ev("germany32", "Germany Votes", "crowd", 1932, 3);
      e.text = TEXT("Germany is in chaos: six million unemployed, street battles every night. Hitler's National Socialists are the biggest party; "
                    "the German Communists are the third. The Comintern's line is that the Social Democrats are 'social fascists' as bad as Hitler. "
                    "What line do you give the German Communists?");
      e.ch = CH({{"Social fascism: no deals with the Social Democrats", {}, RUN { if (chance(0.9)) F("nazi") = 1; else F("weimar") = 1; }},
                 {"A popular front with the Social Democrats", {{"fac.hard",-3}}, RUN { if (chance(0.45)) F("nazi") = 1; else F("weimar") = 1; }},
                 {"Arm the Red Front for revolution", {{"rub",-6},{"inf",-3},{"tension",5}}, RUN { double r = rnd(); if (r < 0.22) F("redGermany") = 1; else if (r < 0.8) F("nazi") = 1; else F("weimar") = 1; }}}); }
    { auto& e = ev("hitler", "Hitler Becomes Chancellor", "war", 1933, 1); e.big = true;
      e.cond = [] { return has("nazi"); };
      e.text = TEXT("Adolf Hitler is Chancellor of Germany. Within weeks the Reichstag has burned, the Communists are in camps, and the new regime "
                    "speaks openly of living space in the East. For ten years our officers have trained in secret in Germany, and theirs here.");
      e.ch = CH({{"End the secret military cooperation", {{"fac.mil",-3}}, RUN { fascist("GER"); }},
                 {"Keep it going while it lasts", {{"tech",1},{"prestige",-2}}, RUN { fascist("GER"); C("GER")->r = -5; }},
                 {"Call for collective security against fascism", {{"inf",2},{"rel.UK",10},{"rel.FRA",10}}, RUN { fascist("GER"); F("collective") = 1; }}}); }
    { auto& e = ev("redgermany", "The German Soviet Republic", "crowd", 1933, 1); e.big = true;
      e.cond = [] { return has("redGermany"); };
      e.text = TEXT("In Berlin and Hamburg the workers have risen. The Red Front has taken the ministries, the army has split, and Ernst Thalmann "
                    "has proclaimed a German Soviet Republic. The revolution Lenin waited for has come, in the heart of Europe.");
      e.ch = CH({{"A fraternal alliance", {{"inf",3},{"tension",15},{"prestige",10}}, RUN { revolution("GER", false); C("GER")->r = 75; }},
                 {"Recognise them, but keep our distance", {{"tension",8},{"prestige",5}}, RUN { revolution("GER", false); C("GER")->r = 45; setBloc("GER", "neutral"); }}}); }
    { auto& e = ev("weimar", "The Republic Holds", "crowd", 1933, 1);
      e.cond = [] { return has("weimar"); };
      e.text = TEXT("Against every prediction, the German Republic survives the winter. Hitler's movement splits and falls back; a coalition of the centre governs, weakly.");
      e.ch = CH({{"Good. Keep trading with them.", {{"rel.GER",10}}}}); }
    { auto& e = ev("stakhanov", "A Hero of Labour", "factory", 1935, 3);
      e.cond = [] { return G.laws["econ"] == "plan"; };
      e.text = TEXT("A miner in the Donbass, Alexei Stakhanov, has cut 102 tons of coal in one shift, fourteen times his quota. Pravda wants him on the front page.");
      e.ch = CH({{"A movement: every worker a Stakhanovite", {{"industry",2},{"prestige",2},{"morale",-1}}},
                 {"Give him a medal and leave it there", {{"morale",1}}}}); }
    { auto& e = ev("kirov", "The Murder of Kirov", "spy", 1934, 4); e.big = true;
      e.text = TEXT("Sergei Kirov, the Party boss of Leningrad and the most popular man in the Politburo, has been shot dead in the Smolny corridor "
                    "by a disgruntled Party member. The Organs say it is a conspiracy, and that it goes very high.");
      e.ch = CH({{"Unmask the conspiracy, wherever it leads", {{"fear",15},{"pc",4},{"fac.sec",10},{"fac.reform",-10}}, RUN { G.laws["sec"] = "terror"; G.lawT["sec"] = G.t; F("terror") = 1; }},
                 {"A proper investigation by the procurators", {{"fac.reform",4},{"fac.sec",-4}}},
                 {"Use it quietly to remove a few rivals", {{"pc",3},{"fear",5},{"fac.hard",-5}}}}); }
    { auto& e = ev("spain", "War in Spain", "war", 1936, 3);
      e.text = TEXT("General Franco has risen against the Spanish Republic, and Hitler and Mussolini are sending him aircraft. The Republic begs "
                    "for arms. Britain and France have declared non-intervention.");
      e.ch = CH({{"Tanks, aircraft and advisers", {{"rub",-8},{"prestige",3},{"tension",4},{"rel.ESP",20},{"flag.spainAid",1}}},
                 {"International Brigades through the Comintern", {{"inf",-3},{"red.ESP",15},{"flag.spainAid",0.5}}},
                 {"Non-intervention", {{"rel.UK",5},{"prestige",-2}}}}); }
    { auto& e = ev("spainend", "The End in Spain", "war", 1939, 1);
      e.text = [](const Str&) { return Str("The Spanish war is decided."); };
      e.cond = [] { return C("ESP")->g != "communist"; };
      e.ch = [](const Str&) {
          return std::vector<Choice>{{"So be it", {}, RUN {
              double p = 0.12 + F("spainAid") * 0.35 + (has("nazi") ? 0 : 0.3);
              if (chance(p)) { revolution("ESP", false); log("The Republic wins in Spain. A communist-led government rules in Madrid.", "good"); }
              else { fascist("ESP"); log("Madrid falls. Franco rules Spain.", "bad"); } }}}; }; }
    { auto& e = ev("tukh", "The Case of the Marshals", "spy", 1937, 2);
      e.cond = [] { return G.laws["sec"] == "terror"; };
      e.text = TEXT("The Organs have a dossier, some of it from German intelligence, showing that Marshal Tukhachevsky and half the high command "
                    "are plotting a coup. It may be forged. It may not be.");
      e.ch = CH({{"Arrest them all", {{"army",-15},{"fac.sec",6},{"pow.mil",-12},{"fear",5}}, RUN { F("purgedArmy") = G.t + 1; }},
                 {"Burn the dossier", {{"fac.sec",-8},{"fac.mil",8},{"pc",-2}}}}); }
    { auto& e = ev("khasan", "Clash on the Manchurian Border", "war", 1938, 3);
      e.cond = [] { return !has("japDefeated") && C("JPN")->b != "ally"; };
      e.text = TEXT("The Japanese Kwantung Army is probing our Far Eastern frontier at Lake Khasan, testing how hard we will hit back.");
      e.ch = CH({{"Hit them hard", {{"army",-3},{"prestige",5},{"rel.JPN",-20},{"fac.mil",4}}, RUN { F("japDeterred") = 1; }},
                 {"Negotiate a line", {{"prestige",-3},{"rel.JPN",10}}, RUN { F("japanAgg") = 1; }}}); }
    { auto& e = ev("munich", "Munich", "map", 1938, 3);
      e.cond = [] { return has("nazi") && !has("gerDefeated"); };
      e.text = TEXT("Hitler demands the Sudetenland from Czechoslovakia. Britain and France are meeting him at Munich; we were not invited. "
                    "We have a treaty with Prague, valid only if France acts too.");
      e.ch = CH({{"Offer to defend Czechoslovakia whatever France does", {{"tension",5},{"rel.CZE",20},{"rel.UK",5},{"prestige",3}}, RUN { if (chance(0.35)) { F("westAllies") = 1; log("Emboldened, London and Paris stand firm with us.", "good"); } }},
                 {"Stay out of it", {{"rel.CZE",-10}}}}); }
    { auto& e = ev("pact", "An Offer from Berlin", "war", 1939, 3); e.big = true;
      e.cond = [] { return has("nazi") && !has("gerDefeated") && !war("gpw"); };
      e.text = TEXT("Ribbentrop proposes a non-aggression pact, with a secret protocol: Poland divided, the Baltic states and Bessarabia to us. "
                    "The British and French military mission in Moscow has no authority to promise anything. War in Europe is days away.");
      e.ch = CH({{"Sign the pact", {{"rel.GER",30},{"prestige",-5},{"rel.UK",-15},{"rel.FRA",-15}}, RUN { F("pact") = 1; schedule("poland39", 1); }},
                 {"Ally with Britain and France", {{"rel.UK",20},{"rel.FRA",20},{"tension",5}}, RUN { F("westAllies") = 1; schedule("gpwwest", 1); }},
                 {"Neutrality, and rearm", {{"army",3},{"rub",-5}}}}); }
    { auto& e = ev("poland39", "The Partition of Poland", "map"); e.manual = true;
      e.text = TEXT("Germany has crushed Poland in three weeks. Under the secret protocol, the Red Army may now cross into eastern Poland: "
                    "western Ukraine and western Byelorussia.");
      e.ch = CH({{"March in and annex the eastern lands", {{"prestige",-2},{"tension",5},{"nat.UKR",5},{"fear",2}}, RUN { C("UKR")->pop += 8; C("BLR")->pop += 4; C("UKR")->e += 2; C("BLR")->e += 1; Country* p = C("POL"); p->b = "axis"; p->g = "fascist"; p->pop -= 12; }},
                 {"Leave it: let Hitler have all of it", {{"prestige",2}}, RUN { Country* p = C("POL"); p->b = "axis"; p->g = "fascist"; }}}); }
    { auto& e = ev("winter", "Demands on Finland", "war", 1939, 4);
      e.cond = [] { return bloc("FIN", "neutral") && (has("pact") || G.st["army"] > 45); };
      e.text = TEXT("Leningrad is thirty kilometres from the Finnish border. We have asked Helsinki for the Karelian Isthmus in exchange for forests in the north. They refuse.");
      e.ch = CH({{"Invade", {{"tension",5}}, RUN { startWar("winter"); }},
                 {"Keep negotiating", {{"rel.FIN",5},{"prestige",-2}}}}); }
    { auto& e = ev("winterWin", "Finland Sues for Peace", "map"); e.manual = true;
      e.text = TEXT("The Mannerheim Line is broken. Helsinki asks for terms.");
      e.ch = CH({{"Take Karelia and the isthmus", {{"rel.FIN",-30},{"prestige",3}}, RUN { C("RUS")->pop += 0.4; }},
                 {"Install a Finnish Democratic Republic", {{"tension",6},{"prestige",-2}}, RUN { revolution("FIN", true); setBloc("FIN", "sat"); C("FIN")->stab = 25; }},
                 {"A generous peace", {{"rel.FIN",25},{"prestige",1}}}}); }
    { auto& e = ev("baltic", "The Baltic States", "map", 1940, 2);
      e.cond = [] { return has("pact") && bloc("EST", "neutral") && bloc("LAT", "neutral") && bloc("LIT", "neutral"); };
      e.text = TEXT("France has fallen. Under the protocol, the Baltic states are ours to take. Their governments will not resist; their peoples may.");
      e.ch = CH({{"Annex them as Soviet republics", {{"tension",5},{"fear",2},{"prestige",-2}}, RUN { for (const char* id : {"EST","LAT","LIT"}) { setBloc(id, "ussr"); C(id)->nat = 70; C(id)->stab = 40; } }},
                 {"Bases and friendly governments", {{"tension",3}}, RUN { for (const char* id : {"EST","LAT","LIT"}) { revolution(id, true); setBloc(id, "sat"); C(id)->nat = 50; C(id)->stab = 35; } }},
                 {"Leave them alone", {{"rel.EST",15},{"rel.LAT",15},{"rel.LIT",15}}}}); }
    { auto& e = ev("trotskyEnd", "The Old Enemy in Mexico", "spy", 1940, 3);
      e.cond = [] { return has("trotsky"); };
      e.text = TEXT("Trotsky writes from a fortified villa in Coyoacan, predicting your fall. The Organs have a man inside his household.");
      e.ch = CH({{"Give the order", {{"rel.MEX",-20},{"fear",2},{"fac.sec",3},{"prestige",-2},{"fac.hard",2}}},
                 {"Let him write", {{"fac.hard",-3}}}}); }
    { auto& e = ev("gpwwest", "Germany Attacks", "war"); e.manual = true; e.big = true;
      e.text = TEXT("Honouring our alliance with Britain and France, we are at war with Germany. Hitler has turned east first.");
      e.ch = CH({{"To arms", {{"fac.mil",5}}, RUN { startWar("gpw"); C("GER")->p = std::max(5.0, C("GER")->p - 12); }}}); }
    { auto& e = ev("barbarossa", "Operation Barbarossa", "war", 1941, 2); e.big = true;
      e.cond = [] { return has("nazi") && !has("gerDefeated") && !war("gpw") && !has("brest") && !has("gpwStarted"); };
      e.text = TEXT("At dawn on the 22nd of June three million German soldiers crossed the border from the Baltic to the Black Sea. Airfields are "
                    "burning with their aircraft still on the ground. For weeks our agents had warned that this was coming.");
      e.ch = CH({{"We believed the warnings: the army was ready", {{"fac.mil",4}}, RUN { startWar("gpw"); F("gpwStarted") = 1; if (War* w = war("gpw")) { w->surprise = 0; w->front += 5; } },
                  REQ { return G.st["intel"] >= 40 || C("GER")->net >= 25; }, "Intelligence 40, or a network in Germany of 25"},
                 {"Brothers and sisters! Defend the Motherland", {{"morale",5}}, RUN { startWar("gpw"); F("gpwStarted") = 1; }}}); }
    { auto& e = ev("lendlease", "Lend-Lease", "factory", 1941, 4);
      e.cond = [] { return war("gpw") && !has("westAllies"); };
      e.text = TEXT("Roosevelt offers trucks, aircraft, food and boots on credit. Britain sends convoys round the North Cape to Murmansk.");
      e.ch = CH({{"Accept, with thanks", {{"rel.USA",20},{"rel.UK",20}}, RUN { F("westAllies") = 1; if (War* w = war("gpw")) w->help += 0.12; }},
                 {"We need nothing from capitalists", {{"fac.hard",3}}}}); }
    { auto& e = ev("moscow", "The Enemy at the Gates", "war"); e.manual = true;
      e.text = TEXT("German tanks are forty kilometres from the Kremlin. The ministries and the embassies are leaving for Kuibyshev on the Volga. "
                    "Your train is waiting.");
      e.ch = CH({{"Stay in Moscow. Hold the parade on Red Square.", {{"morale",8},{"health",-3},{"prestige",4}}, RUN { if (War* w = war("gpw")) w->front += 4; }},
                 {"Evacuate the government", {{"morale",-5},{"fac.mil",-3}}}}); }
    { auto& e = ev("stalingrad", "Not One Step Back", "war", 1942, 3);
      e.cond = [] { return war("gpw") != nullptr; };
      e.text = TEXT("The Germans have reached the Volga at Stalingrad. The generals want permission to fall back; the commissars want an order "
                    "that no one may retreat without orders, on pain of death.");
      e.ch = CH({{"Order 227: not one step back", {{"fear",8},{"pop",-0.3}}, RUN { if (War* w = war("gpw")) w->front += 6; }},
                 {"Trust the generals: elastic defence", {{"fac.mil",5}}, RUN { if (War* w = war("gpw")) w->front += 2; }}}); }
    { auto& e = ev("tehran", "The Tehran Conference", "map", 1943, 4);
      e.cond = [] { return war("gpw") && has("westAllies"); };
      e.text = TEXT("Roosevelt and Churchill meet you in Tehran. They promise a second front in France next spring. The shape of post-war Europe is on the table.");
      e.ch = CH({{"Insist on a free hand in Eastern Europe", {{"rel.west",-5},{"flag.sphere",1}}},
                 {"Promise free elections after the war", {{"rel.west",10},{"prestige",2}}}}); }
    { auto& e = ev("dday", "The Second Front", "war", 1944, 2);
      e.cond = [] { return war("gpw") && has("westAllies"); };
      e.text = TEXT("British, American and Canadian armies have landed in Normandy. Germany is fighting on two fronts at last.");
      e.ch = CH({{"Launch our summer offensive", {}, RUN { C("GER")->p = std::max(5.0, C("GER")->p - 20); if (War* w = war("gpw")) w->front += 4; }}}); }
    { auto& e = ev("victory", "Victory", "victory"); e.manual = true; e.big = true;
      e.text = TEXT("The Red Banner flies over the Reichstag. Germany has surrendered unconditionally. Our armies stand from the Baltic to the Danube. "
                    "Twenty-seven million of our people are dead. What will become of the lands we liberated?");
      e.ch = CH({{"People's democracies: governments loyal to Moscow", {{"tension",20},{"prestige",5}}, RUN {
                     F("gerDefeated") = 1; partition("GER", "GDR", "GDR", 0.28, "West Germany"); C("GER")->b = "west"; C("GER")->g = "democracy"; C("GER")->r = -20;
                     Country* p = C("POL"); if (p->b == "axis") { p->b = "neutral"; p->g = "democracy"; }
                     for (const char* id : {"POL","CZE","HUN","ROM","BUL","GDR"}) { Country* c = C(id); c->hidden = 0; revolution(id, true); setBloc(id, "sat"); c->stab = 40; c->nat = 35; }
                     for (const char* id : {"YUG","ALB"}) { revolution(id, false); C(id)->r = 70; }
                     schedule("japan45", 1); }},
                 {"Friendly governments chosen in free elections", {{"tension",5},{"prestige",3},{"rel.west",10}}, RUN {
                     F("gerDefeated") = 1; partition("GER", "GDR", "GDR", 0.28, "West Germany"); C("GER")->b = "west"; C("GER")->g = "democracy";
                     Country* p = C("POL"); if (p->b == "axis") { p->b = "neutral"; p->g = "democracy"; }
                     revolution("GDR", true); setBloc("GDR", "sat"); C("GDR")->stab = 40;
                     for (const char* id : {"POL","CZE","HUN","ROM","BUL"}) { Country* c = C(id); c->red += 30; c->r += 30; }
                     revolution("YUG", false);
                     schedule("japan45", 1); }}}); }
    { auto& e = ev("japan45", "The War with Japan", "war"); e.manual = true;
      e.text = TEXT("At Yalta we promised to enter the war against Japan three months after Germany's defeat. The Kwantung Army in Manchuria is a shadow of itself.");
      e.ch = CH({{"Declare war", {{"rel.USA",5}}, RUN { C("JPN")->p = 15; startWar("manchuria"); }},
                 {"Stay out of it", {{"rel.USA",-5},{"prestige",-2}}, RUN { schedule("koreasplit", 1); }}}); }
    { auto& e = ev("japanWin", "Japan Surrenders", "victory"); e.manual = true;
      e.text = TEXT("The Kwantung Army has laid down its arms. Our troops hold Manchuria, the northern half of Korea, southern Sakhalin and the Kuril Islands.");
      e.ch = CH({{"Keep the Kurils; a people's republic in North Korea", {{"prestige",4},{"red.CHN",20}}, RUN {
                     F("japDefeated") = 1; partition("KOR", "PRK", "PRK", 0.36, "South Korea"); C("KOR")->b = "west"; C("KOR")->g = "military"; C("PRK")->b = "ally"; C("PRK")->g = "communist"; C("RUS")->pop += 0.4; }}}); }
    { auto& e = ev("koreasplit", "Korea Divided", "map"); e.manual = true;
      e.text = TEXT("With Japan defeated, Korea is divided along the 38th parallel. Kim Il Sung, a former Red Army captain, leads the North.");
      e.ch = CH({{"Recognise Kim's government", {}, RUN { F("japDefeated") = 1; partition("KOR", "PRK", "PRK", 0.36, "South Korea"); C("KOR")->b = "west"; C("KOR")->g = "military"; }}}); }
    { auto& e = ev("hiroshima", "Hiroshima", "atom", 1945, 3); e.big = true;
      e.cond = [] { return has("nazi") || has("gerDefeated"); };
      e.text = TEXT("An American bomber has destroyed the Japanese city of Hiroshima with a single bomb. The balance of power in the world has changed in an instant.");
      e.ch = CH({{"Task Number One: our own bomb, at any cost", {{"tension",5},{"fac.mil",3},{"flag.usBomb",1},{"flag.japDefeated",1}}, RUN { if (!G.built.count("abomb") && !G.proj.count("abomb")) G.proj["abomb"] = 2; }},
                 {"Demand international control of the atom", {{"rel.USA",10},{"prestige",2},{"flag.usBomb",1},{"flag.japDefeated",1}}}}); }
    { auto& e = ev("usbomb", "The American Bomb", "atom", 1947, 1);
      e.cond = [] { return !has("usBomb"); };
      e.text = TEXT("Our agents report that the Americans have tested an atomic bomb in the New Mexico desert. They have told the world nothing.");
      e.ch = CH({{"Then we need one too", {{"tension",5},{"flag.usBomb",1}}}}); }

    // ======================================================================== the Cold War
    { auto& e = ev("ironcurtain", "An Iron Curtain", "map", 1946, 1);
      e.cond = [] { return has("gerDefeated"); };
      e.text = TEXT("At Fulton, Missouri, Churchill has declared that an iron curtain has descended across Europe, from Stettin to Trieste. The wartime alliance is over.");
      e.ch = CH({{"Answer him in Pravda", {{"tension",6},{"fac.hard",3}}},
                 {"Ignore it", {{"tension",3}}}}); }
    { auto& e = ev("decol", "The Empires Retreat", "map", 1946, 3);
      e.text = TEXT("The war has bankrupted the colonial powers. Syria and Iraq are independent; India is next.");
      e.ch = CH({{"Every colony freed is a defeat for imperialism", {{"inf",2}}, RUN { for (const char* id : {"SYR","IRQ"}) { C(id)->b = "neutral"; C(id)->g = "monarchy"; C(id)->a = ""; } }}}); }
    { auto& e = ev("india", "Indian Independence", "crowd", 1947, 3);
      e.text = TEXT("India is free, and partitioned in blood. Nehru wants to keep out of both blocs.");
      e.ch = CH({{"Friendship with India", {{"inf",-2},{"rel.IND",20}}, RUN { indiaFree(); C("IND")->r += 10; }},
                 {"A bourgeois state: wait", {}, RUN { indiaFree(); }}}); }
    { auto& e = ev("marshall", "The Marshall Plan", "factory", 1947, 3);
      e.cond = [] { return sats().size() >= 1; };
      e.text = TEXT("America offers billions of dollars to rebuild Europe, the East included. Prague and Warsaw want to accept.");
      e.ch = CH({{"Forbid it; a Molotov Plan instead", {{"stab.sat",-5},{"tension",5},{"rel.west",-10},{"fac.hard",4},{"rub",-6}}},
                 {"Let them take the dollars", {{"stab.sat",8},{"nat.sat",10},{"tension",-3},{"fac.hard",-5}}}}); }
    { auto& e = ev("tito", "Tito's Defiance", "crowd", 1948, 2);
      e.cond = [] { return isComm("YUG"); };
      e.text = TEXT("Marshal Tito runs Yugoslavia as if Moscow did not exist: his own five-year plan, his own Balkan federation, his own secret police.");
      e.ch = CH({{"Expel Yugoslavia from the movement", {{"fac.hard",4},{"rel.YUG",-40}}, RUN { setBloc("YUG", "neutral"); }},
                 {"Swallow our pride", {{"rel.YUG",10},{"prestige",-2},{"fac.hard",-4}}}}); }
    { auto& e = ev("berlin", "Berlin", "map", 1948, 3);
      e.cond = [] { return bloc("GDR", "sat"); };
      e.text = TEXT("The Western powers are introducing a new currency in their zones of Germany, and in West Berlin, deep inside our zone.");
      e.ch = CH({{"Blockade West Berlin", {{"tension",12}}, RUN { if (chance(0.3)) { G.st["prestige"] += 6; log("The airlift fails: the West gives up Berlin.", "good"); } else { G.st["prestige"] -= 6; log("For a year the Americans fly in everything. We lift the blockade.", "bad"); } }},
                 {"Protest, and do nothing", {{"tension",-3}}}}); }
    { auto& e = ev("lysenko", "Lysenko", "science", 1948, 3);
      e.text = TEXT("The agronomist Trofim Lysenko says genetics is bourgeois idealism and that he can make wheat grow in the Arctic. The geneticists say he is a fraud.");
      e.ch = CH({{"Back Lysenko", {{"agri",-4},{"tech",-3},{"fac.hard",4}}},
                 {"Back the geneticists", {{"tech",2},{"fac.reform",3}}}}); }
    { auto& e = ev("china49", "Revolution in China", "crowd", 1949, 3); e.big = true;
      e.cond = [] { return C("CHN")->g != "communist" && C("CHN")->red >= 30; };
      e.text = TEXT("Mao Zedong's armies have crossed the Yangtze. Chiang Kai-shek has fled to Taiwan. In Beijing, Mao proclaims the People's Republic of China.");
      e.ch = CH({{"A treaty of friendship, and aid", {{"rub",-10},{"inf",3}}, RUN { revolution("CHN", false); C("CHN")->r = 80; }},
                 {"Keep Mao at arm's length", {}, RUN { revolution("CHN", false); setBloc("CHN", "neutral"); C("CHN")->r = 30; }}}); }
    { auto& e = ev("korea", "Kim Il Sung's Request", "war", 1950, 2);
      e.cond = [] { return bloc("PRK", "ally") || bloc("PRK", "sat"); };
      e.text = TEXT("Kim Il Sung says he can take the whole peninsula in three weeks; the South will rise to meet him. He wants our tanks and our blessing.");
      e.ch = CH({{"Give him both", {{"tension",12},{"rub",-6},{"rel.USA",-15}}, RUN { if (chance(0.25)) { setBloc("KOR", "ally"); revolution("KOR", false); log("Seoul falls; Korea is reunited under Kim.", "good"); } else { schedule("koreaend", 10); log("The Americans land at Inchon. The war drags on.", "bad"); } }},
                 {"Refuse", {{"rel.PRK",-15}}}}); }
    { auto& e = ev("koreaend", "Armistice in Korea", "map"); e.manual = true;
      e.text = TEXT("After three years and two million dead, the armies stand roughly where they began.");
      e.ch = CH({{"Sign the armistice", {{"tension",-5}}}}); }
    { auto& e = ev("nasser", "The Free Officers", "crowd", 1952, 3);
      e.text = TEXT("Young Egyptian officers have deposed King Farouk. Their leader, Colonel Nasser, wants weapons and a dam on the Nile; the Americans have said no.");
      e.ch = CH({{"Arms, and the Aswan Dam", {{"rub",-8},{"rel.EGY",35},{"inf",2}}, RUN { C("EGY")->b = "neutral"; C("EGY")->g = "military"; }},
                 {"Wait and see", {}, RUN { C("EGY")->b = "neutral"; C("EGY")->g = "military"; }}}); }
    { auto& e = ev("berlin53", "Workers' Rising in East Berlin", "crowd", 1953, 2);
      e.cond = [] { return bloc("GDR", "sat") && C("GDR")->stab < 50; };
      e.text = TEXT("Building workers on the Stalinallee have downed tools over higher quotas. By noon there are a million on the streets across East Germany.");
      e.ch = CH({{"Send in the tanks", {{"stab.GDR",20},{"prestige",-3},{"rel.GDR",-10}}},
                 {"Cancel the quotas, send food", {{"stab.GDR",10},{"rel.GDR",10},{"rub",-4}}}}); }
    { auto& e = ev("dienbienphu", "Dien Bien Phu", "war", 1954, 2);
      e.cond = [] { return C("VNM")->b == "west" && !C("VNM")->hidden; };
      e.text = TEXT("The French garrison at Dien Bien Phu has surrendered to Ho Chi Minh's Viet Minh. At Geneva, Vietnam is to be divided at the 17th parallel.");
      e.ch = CH({{"Accept the division", {{"inf",2}}, RUN { partition("VNM", "NVN", "NVN", 0.45, "South Vietnam"); transfer("VNM", "LAO", "LAO", 0.08); transfer("VNM", "KHM", "KHM", 0.12); C("VNM")->g = "military"; C("VNM")->b = "west"; }}}); }
    { auto& e = ev("secretspeech", "The Crimes of the Past", "kremlin", 1956, 1); e.big = true;
      e.cond = [] { return has("terror") && !G.past.empty() && G.laws["sec"] != "terror"; };
      e.text = TEXT("Millions were shot or died in the camps under the Terror. The rehabilitation commissions have the files. Should the Party Congress be told the truth?");
      e.ch = CH({{"A secret speech: tell them everything", {{"fear",-10},{"morale",5},{"fac.reform",8},{"fac.hard",-8},{"fac.sec",-6},{"stab.sat",-8},{"flag.thaw",1},{"culture",3}}},
                 {"Let the dead lie", {{"fac.hard",4}}}}); }
    { auto& e = ev("hungary", "Revolution in Budapest", "crowd", 1956, 4); e.big = true;
      e.cond = [] { return bloc("HUN", "sat") && (C("HUN")->stab < 50 || has("thaw")); };
      e.text = TEXT("Students toppled the great statue in Budapest; then the army changed sides. Imre Nagy's new government announces it will leave the bloc and become neutral.");
      e.ch = CH({{"Crush it", {{"stab.HUN",25},{"prestige",-8},{"tension",6},{"fac.hard",4},{"rel.west",-10}}},
                 {"Let Hungary go", {{"stab.sat",-8},{"fac.hard",-10},{"prestige",-4},{"fac.reform",5}}, RUN { setBloc("HUN", "neutral"); C("HUN")->g = "democracy"; }}}); }
    { auto& e = ev("sputnik", "Sputnik!", "space"); e.manual = true; e.big = true;
      e.text = TEXT("Bip... bip... bip. A Soviet satellite is circling the Earth every ninety-six minutes. In America they say the Russians can now drop bombs from space.");
      e.ch = CH({{"Boast of it everywhere", {{"prestige",5},{"tension",4},{"morale",3}}},
                 {"Science for all mankind", {{"rel.USA",5},{"inf",3}}}}); }
    { auto& e = ev("explorer", "The Americans in Space", "space", 1958, 1);
      e.cond = [] { return !G.built.count("sputnik"); };
      e.text = TEXT("The Americans have put a satellite into orbit. They are ahead of us in space.");
      e.ch = CH({{"We will catch up", {{"prestige",-3},{"fac.mil",-2}}}}); }
    { auto& e = ev("cuba59", "The Cuban Revolution", "crowd", 1959, 1);
      e.cond = [] { return C("CUB")->g != "communist"; };
      e.text = TEXT("Fidel Castro's bearded guerrillas have entered Havana. Washington is furious, and Castro is looking for friends.");
      e.ch = CH({{"Embrace Castro: sugar, oil and guns", {{"rub",-6},{"tension",6}}, RUN { revolution("CUB", false); }},
                 {"Wait: he may be no communist", {{"red.CUB",15}}}}); }
    { auto& e = ev("u2", "A Spy Plane Over the Urals", "spy", 1960, 2);
      e.cond = [] { return G.st["counter"] >= 35; };
      e.text = TEXT("A missile has brought down an American U-2 reconnaissance plane near Sverdlovsk. The pilot is alive. Washington claims it was a weather plane.");
      e.ch = CH({{"Put the pilot on trial before the world", {{"prestige",5},{"tension",5},{"rel.USA",-10}}},
                 {"A quiet exchange of prisoners", {{"rel.USA",5},{"fac.sec",-3}}}}); }
    { auto& e = ev("gagarin", "Poyekhali!", "space"); e.manual = true; e.big = true;
      e.text = TEXT("A Soviet cosmonaut has orbited the Earth and landed in a field near Saratov, waving to a startled farmer. The whole world knows his name.");
      e.ch = CH({{"A world tour for the hero", {{"prestige",5},{"inf",3}}},
                 {"A parade on Red Square", {{"morale",5}}}}); }
    { auto& e = ev("usman", "An American in Orbit", "space", 1962, 1);
      e.cond = [] { return !G.built.count("vostok"); };
      e.text = TEXT("An American astronaut has orbited the Earth. The space race is being lost.");
      e.ch = CH({{"Double the space budget", {{"rub",-5},{"prestige",-2}}},
                 {"Rockets are for war, not circuses", {{"prestige",-4}}}}); }
    { auto& e = ev("sinosplit", "Mao Denounces Revisionism", "crowd", 1960, 3);
      e.cond = [] { return isComm("CHN") && (G.C.size() > 0) && (bloc("CHN", "ally") || bloc("CHN", "sat")); };
      e.pf = [] { return (has("thaw") || G.laws["culture"] == "thaw" || G.laws["foreign"] == "coexist") ? 0.8 : 0.3; };
      e.text = TEXT("Mao calls our policies revisionist and wants the secret of the atomic bomb. The Chinese delegation has walked out of the Bucharest conference.");
      e.ch = CH({{"Give him what he wants", {{"rub",-10},{"rel.CHN",15},{"fac.mil",-4},{"flag.chinaBomb",1}}},
                 {"Recall our advisers. Let him go his own way.", {{"prestige",-5},{"rel.CHN",-40},{"flag.sinoSplit",1}}, RUN { setBloc("CHN", "neutral"); }}}); }
    { auto& e = ev("wall", "The Flight to the West", "map", 1961, 3);
      e.cond = [] { return bloc("GDR", "sat") && C("GDR")->stab < 65; };
      e.text = TEXT("Two thousand East Germans a day walk into West Berlin and never come back: doctors, engineers, the young. Ulbricht wants to close the border with a wall.");
      e.ch = CH({{"Build the wall", {{"stab.GDR",15},{"prestige",-5},{"tension",5}}},
                 {"Keep the border open", {{"stab.GDR",-15},{"rel.west",10}}}}); }
    { auto& e = ev("cubamissiles", "Missiles for Cuba?", "atom", 1962, 2);
      e.cond = [] { return (bloc("CUB", "ally") || bloc("CUB", "sat")) && G.st["nuclear"] >= 1; };
      e.text = TEXT("The Americans have missiles in Turkey aimed at our cities. Castro fears an invasion. We could put missiles in Cuba, ninety miles from Florida, before they notice.");
      e.ch = CH({{"Do it, in secret", {{"tension",15}}, RUN { schedule("missilecrisis", 1); }},
                 {"Too dangerous", {{"rel.CUB",-5}}}}); }
    { auto& e = ev("missilecrisis", "Thirteen Days", "atom"); e.manual = true; e.big = true;
      e.text = TEXT("American aircraft have photographed the launch sites. The US Navy has thrown a blockade around Cuba; our ships are approaching it. "
                    "Kennedy demands the missiles go. Bombers circle on airborne alert.");
      e.ch = CH({{"Withdraw them, for a promise not to invade Cuba", {{"prestige",-6},{"tension",-15},{"fac.mil",-6},{"rel.USA",5}}},
                 {"Hold firm", {}, RUN { if (chance(0.08)) { gameOver("nuclear"); return; } G.st["prestige"] += 12; G.st["tension"] += 10; G.fac["mil"].mem += 8; log("Kennedy blinks: the Turkish missiles go, ours stay.", "good"); }}}); }
    { auto& e = ev("vietnam", "Rolling Thunder", "war", 1965, 1);
      e.cond = [] { return !C("NVN")->hidden && isComm("NVN"); };
      e.text = TEXT("American bombers are pounding North Vietnam and half a million American soldiers are on their way. Hanoi asks for missiles, MiGs and rice.");
      e.ch = CH({{"Everything they need", {{"rub",-10},{"prestige",4},{"inf",2},{"tension",5},{"rel.USA",-10},{"flag.vietAid",1}}},
                 {"Sympathy, not weapons", {{"rel.NVN",-20},{"prestige",-2}}}}); }
    { auto& e = ev("sixday", "Six Days in June", "war", 1967, 2);
      e.cond = [] { return C("EGY")->r > 25; };
      e.text = TEXT("Israel has destroyed the Egyptian air force on the ground and taken Sinai in six days. Cairo wants a new air force.");
      e.ch = CH({{"Rearm Egypt", {{"rub",-6},{"rel.EGY",15},{"tension",3}}},
                 {"They lost it; let them pay for it", {{"rel.EGY",-15}}}}); }
    { auto& e = ev("prague", "The Prague Spring", "crowd", 1968, 3); e.big = true;
      e.cond = [] { return bloc("CZE", "sat"); };
      e.text = TEXT("Alexander Dubcek promises 'socialism with a human face': no censorship, free travel, other parties perhaps. The other bloc leaders are terrified it will spread.");
      e.ch = CH({{"Send in the Warsaw Pact", {{"stab.CZE",25},{"prestige",-8},{"tension",4},{"rel.CZE",-20},{"fac.hard",5},{"culture",-2}}},
                 {"Let the experiment run", {{"stab.CZE",5},{"nat.sat",10},{"fac.hard",-8},{"fac.reform",6},{"rel.west",8}}}}); }
    { auto& e = ev("damansky", "Clash on the Ussuri", "war", 1969, 1);
      e.cond = [] { return isComm("CHN") && has("sinoSplit"); };
      e.text = TEXT("Chinese troops have ambushed a border patrol on Damansky Island in the frozen Ussuri. Thirty-one of our men are dead.");
      e.ch = CH({{"War: teach them a lesson", {}, RUN { startWar("china"); }},
                 {"Threaten a nuclear strike", {{"tension",10},{"rel.CHN",-20}}, nullptr, REQ { return G.st["nuclear"] >= 1; }, "Nuclear weapons"},
                 {"Negotiate the border", {{"prestige",-3},{"rel.CHN",10}}}}); }
    { auto& e = ev("usmoon", "Americans on the Moon", "space", 1969, 3);
      e.cond = [] { return !G.built.count("moon"); };
      e.text = TEXT("Two Americans have walked on the Moon. Half the world watched it live on television.");
      e.ch = CH({{"Our robots will go further", {{"prestige",-8},{"morale",-2},{"fac.mil",-3}}}}); }
    { auto& e = ev("moon", "A Soviet Boot on the Moon", "space"); e.manual = true; e.big = true;
      e.text = TEXT("The N1 has flown. A Soviet cosmonaut has planted the red banner in the dust of the Sea of Tranquillity.");
      e.ch = CH({{"Glory to the Soviet people!", {{"prestige",8},{"morale",6}}}}); }
    { auto& e = ev("salt", "Arms Control", "atom", 1972, 2);
      e.cond = [] { return G.st["nuclear"] >= 2; };
      e.text = TEXT("Washington proposes a treaty to freeze the number of missiles on both sides, and limit missile defences.");
      e.ch = CH({{"Sign it", {{"tension",-15},{"fac.mil",-6},{"rub",8},{"rel.USA",15}}},
                 {"We will not freeze our inferiority", {{"tension",5},{"fac.mil",4}}}}); }
    { auto& e = ev("oil73", "The Oil Shock", "chart", 1973, 4);
      e.text = TEXT("The Arab states have cut off oil to the West after the October war. The price of crude has quadrupled.");
      e.ch = CH({{"Sell Siberian oil to anyone who pays", {{"rel.west",5}}, RUN { G.oilPrice = 2.5; }},
                 {"Stand with the Arabs", {{"inf",3},{"rel.EGY",10},{"rel.SYR",10}}, RUN { G.oilPrice = 2.5; }}}); }
    { auto& e = ev("helsinki", "Helsinki", "map", 1975, 3);
      e.text = TEXT("Thirty-five states are to sign a final act at Helsinki, recognising Europe's post-war borders, with clauses on human rights.");
      e.ch = CH({{"Sign: the borders are what matter", {{"tension",-8},{"rel.west",10},{"prestige",3},{"flag.helsinki",1}}},
                 {"Refuse the human rights clauses", {{"tension",3}}}}); }
    { auto& e = ev("saigon", "The Fall of Saigon", "war", 1975, 2);
      e.cond = [] { return has("vietAid") && !C("NVN")->hidden && !C("VNM")->hidden; };
      e.text = TEXT("North Vietnamese tanks have crashed through the gates of the presidential palace in Saigon. The last Americans left by helicopter from the embassy roof.");
      e.ch = CH({{"Victory for the people of Vietnam", {{"prestige",6}}, RUN { transfer("VNM", "VNM", "NVN", 1.0); C("NVN")->n = "Vietnam"; }}}); }
    { auto& e = ev("angola", "The Portuguese Empire Falls", "crowd", 1975, 4);
      e.text = TEXT("After the revolution in Lisbon, Angola and Mozambique are free. In Luanda, the Marxist MPLA fights rivals armed by America and South Africa. Castro offers troops if we send the weapons.");
      e.ch = CH({{"Weapons, with Cuban soldiers", {{"rub",-8},{"tension",5},{"prestige",3}}, RUN { for (const char* id : {"ANG","MOZ"}) { C(id)->a = ""; C(id)->b = "neutral"; } revolution("ANG", false); revolution("MOZ", false); }},
                 {"Stay out", {}, RUN { for (const char* id : {"ANG","MOZ"}) { C(id)->a = ""; C(id)->b = "neutral"; C(id)->g = "military"; C(id)->red += 15; } }}}); }
    { auto& e = ev("ethiopia", "The Derg", "crowd", 1977, 3);
      e.cond = [] { return C("ETH")->g != "communist"; };
      e.text = TEXT("Ethiopia's military junta has declared itself Marxist-Leninist and is at war with Somalia over the Ogaden. It asks for an airlift of arms.");
      e.ch = CH({{"Airlift the arms", {{"rub",-6},{"tension",3}}, RUN { revolution("ETH", false); }},
                 {"Refuse", {}}}); }
    { auto& e = ev("dissidents", "The Helsinki Group", "spy", 1977, 1);
      e.cond = [] { return has("helsinki") && G.st["fear"] < 45; };
      e.text = TEXT("Physicists, writers and priests have formed groups to monitor our compliance with the Helsinki human rights clauses. The Western press quotes them daily.");
      e.ch = CH({{"Exile the leaders to Gorky", {{"fear",3},{"rel.west",-8},{"fac.sec",3}}},
                 {"Tolerate them", {{"culture",3},{"fac.sec",-3},{"nat.ssr",2}}}}); }
    { auto& e = ev("saur", "The April Revolution", "crowd", 1978, 2);
      e.cond = [] { return C("AFG")->g != "communist"; };
      e.text = TEXT("Afghan army officers loyal to the People's Democratic Party have stormed the palace in Kabul. The new government is communist, and hated in the countryside.");
      e.ch = CH({{"Recognise them, carefully", {}, RUN { revolution("AFG", false); C("AFG")->stab = 25; }}}); }
    { auto& e = ev("afghan", "Kabul Calls", "war", 1979, 4); e.big = true;
      e.cond = [] { return isComm("AFG") && !war("afghan"); };
      e.text = TEXT("The Afghan communists are murdering each other and the countryside is in revolt. Kabul has asked for Soviet troops eighteen times. The army says it would take a few months.");
      e.ch = CH({{"Send the 40th Army", {{"prestige",-5},{"tension",10},{"rel.west",-15},{"flag.usAidsRebels",1}}, RUN { startWar("afghan"); }},
                 {"No Soviet soldier will die there", {{"prestige",-3}}, RUN { setBloc("AFG", "neutral"); C("AFG")->g = "military"; C("AFG")->r = -30; }}}); }
    { auto& e = ev("solidarity", "Solidarity", "crowd", 1980, 3);
      e.cond = [] { return bloc("POL", "sat") && C("POL")->stab < 60; };
      e.text = TEXT("Shipyard workers in Gdansk, led by an electrician named Lech Walesa, have formed a free trade union. Ten million Poles have joined it.");
      e.ch = CH({{"Have the Polish army impose martial law", {{"stab.POL",15},{"prestige",-3},{"rel.west",-8}}},
                 {"Negotiate with Solidarity", {{"stab.POL",5},{"nat.sat",8},{"fac.hard",-5}}},
                 {"Invade", {{"stab.POL",25},{"prestige",-10},{"tension",10}}, nullptr, REQ { return G.st["army"] >= 40; }, "Army 40"}}); }
    { auto& e = ev("ablearcher", "Able Archer", "atom", 1983, 4); e.big = true;
      e.cond = [] { return G.st["tension"] > 55 && G.st["nuclear"] >= 2; };
      e.text = TEXT("NATO is holding an exercise that simulates the release of nuclear weapons. Our agents report unusual message traffic. Some in the General Staff believe it is cover for a real first strike.");
      e.ch = CH({{"Put our forces on alert", {{"tension",8},{"fac.mil",5}}, RUN { if (chance(0.04)) gameOver("nuclear"); }},
                 {"Stand down", {{"tension",-5},{"fac.mil",-4}}},
                 {"Ask our agent in Washington", {{"tension",-8},{"prestige",2}}, nullptr, REQ { return C("USA")->net >= 30 || C("UK")->net >= 30; }, "A network of 30 in America or Britain"}}); }
    { auto& e = ev("oil86", "Oil Collapses", "chart", 1986, 1);
      e.cond = [] { return bonus("oil") > 0; };
      e.text = TEXT("Saudi Arabia has opened the taps. The price of oil has fallen by two-thirds; so have our hard currency earnings.");
      e.ch = CH({{"Cut imports", {{"consumer",-3}}, RUN { G.oilPrice = 0.8; }},
                 {"Borrow from Western banks", {{"hard",1.5},{"tension",-2}}, RUN { G.oilPrice = 0.8; }}}); }
    { auto& e = ev("armenia88", "Earthquake in Armenia", "famine", 1988, 4);
      e.cond = [] { return bloc("ARM", "ussr"); };
      e.text = TEXT("An earthquake has flattened Spitak and Leninakan. Twenty-five thousand are dead; the prefabricated schools collapsed first.");
      e.ch = CH({{"Rebuild everything, and accept foreign help", {{"rub",-8},{"nat.ARM",-6},{"rel.west",5}}},
                 {"We manage alone", {{"nat.ARM",10}}}}); }
    { auto& e = ev("autumn89", "Autumn of the Nations", "crowd", 1989, 4); e.big = true;
      e.cond = [] { auto s = sats(); if (s.size() < 2) return false; double a = 0; for (auto c : s) a += c->stab; return a / s.size() < 45 && G.laws["foreign"] != "doctrine"; };
      e.text = TEXT("In Leipzig, Prague, Sofia and Bucharest the crowds are in the streets, chanting for free elections. Their governments look to Moscow. Will the tanks come?");
      e.ch = CH({{"Send the tanks", {{"stab.sat",20},{"prestige",-12},{"tension",15},{"fac.hard",6},{"rel.west",-20}}},
                 {"Let them choose", {{"prestige",-8},{"fac.hard",-15},{"tension",-15},{"fac.reform",8}}, RUN { for (auto c : sats()) { c->b = "neutral"; c->g = "democracy"; c->r = 10; } }}}); }

    // ======================================================================== what your choices bring
    { auto& e = ev("harvest", "The Harvest Fails", "famine"); e.rep = true; e.cdq = 16; e.p = 0.03;
      e.text = TEXT("Drought on the Volga and frost in Ukraine. The harvest will be a third short.");
      e.ch = CH({{"Buy grain abroad", {{"hard",-0.8},{"food",6}}, nullptr, REQ { return G.hard >= 0.8; }, "0.8 bn $"},
                 {"Requisition what there is", {{"food",3},{"morale",-6},{"fear",4}}},
                 {"Tighten belts", {{"food",-8},{"morale",-3}}}}); }
    { auto& e = ev("strike", "A Strike in Novocherkassk", "crowd"); e.rep = true; e.cdq = 6;
      e.cond = [] { return G.st["morale"] < 30; }; e.p = 0.15;
      e.text = TEXT("Prices up, wages cut: the workers of the locomotive works have stopped the trains and marched on the Party building with portraits of Lenin.");
      e.ch = CH({{"Troops: fire if necessary", {{"fear",8},{"morale",-3},{"prestige",-2},{"pop",-0.001}}},
                 {"Concessions: more food in the shops", {{"consumer",3},{"rub",-4},{"morale",3}}},
                 {"Ignore it", {{"morale",-3},{"industry",-1}}}}); }
    { auto& e = ev("defector", "A Defector", "spy"); e.rep = true; e.cdq = 16;
      e.cond = [] { return G.st["counter"] < 55 && year() > 1925; }; e.p = 0.05;
      e.text = TEXT("A cipher clerk from our embassy has walked into a Western police station with a suitcase of telegrams.");
      e.ch = CH({{"Have him dealt with abroad", {{"intel",-4},{"rel.west",-10},{"fear",2},{"fac.sec",4}}},
                 {"Change the codes and move on", {{"intel",-6},{"prestige",-3}}}}); }
    { auto& e = ev("moleFound", "A Mole", "spy"); e.manual = true;
      e.text = TEXT("Counter-intelligence has caught a colonel of military intelligence passing secrets to the Americans for years.");
      e.ch = CH({{"Shoot him", {{"fac.sec",5},{"prestige",2}}},
                 {"Turn him against his masters", {{"intel",8},{"net.USA",10}}}}); }
    { auto& e = ev("breakthrough", "A Breakthrough", "science"); e.rep = true; e.cdq = 20;
      e.cond = [] { return G.budget["sci"] >= 10; }; e.p = 0.05;
      e.text = TEXT("A laboratory in the Academy of Sciences reports a discovery that could change its whole field.");
      e.ch = CH({{"Publish it to the world", {{"tech",3},{"prestige",4}}},
                 {"Keep it for the military", {{"tech",3},{"army",3}}}}); }
    { auto& e = ev("plot", "Whispers in the Kremlin", "kremlin"); e.manual = true;
      e.titleF = [](const Str& f) { return G.riv.on && G.riv.fac == f ? G.riv.name + " Moves Against You" : "A Plot of the " + FACTIONS[f].first; };
      e.text = [](const Str& f) { Str who = G.riv.on && G.riv.fac == f ? G.riv.name + " and the " + FACTIONS[f].first : "the " + FACTIONS[f].first;
                                  return "Your secretary has seen " + who + " meeting at night at a dacha outside Moscow. A Central Committee plenum has been called "
                                         "without you. They mean to remove you, and the vote may already be counted."; };
      e.ch = [](const Str& f) {
          double p = clamp(0.35 + G.fac["sec"].sup * 0.004 + mod("coupDef") / 100 + G.st["fear"] * 0.002 - G.fac[f].pow * 0.005, 0.1, 0.9);
          return std::vector<Choice>{
              {fmt("Strike first: arrest them (%d%% chance)", (int)(p * 100)), {}, [p](const Str& f) {
                  if (chance(p)) { shiftPow(f, -12); G.fac[f].mem += 10; G.st["fear"] += 8; for (auto& x : G.fac) x.second.mem += 3; log("The plotters are arrested before dawn.", "good");
                                   if (G.riv.on && G.riv.fac == f) { G.riv.on = 0; G.riv.since = G.t + 8; } }
                  else endLeader("deposed", G.L.name + " is arrested by the plotters and shot as an enemy of the people."); }},
              {"Give them what they want", {{"pc",-15}}, [](const Str& f) { G.fac[f].mem += 22; G.fac[f].sup += 15; log("You survive, on their terms.", "bad"); }},
              {"Retire with dignity", {}, [](const Str&) { endLeader("retired", G.L.name + " retires 'for reasons of health' to a dacha and a pension."); }}}; }; }
    { auto& e = ev("congress", "The Party Congress", "kremlin"); e.manual = true; e.big = true;
      e.titleF = [](const Str&) { return "The " + congressName(G.cong.held); };
      e.text = [](const Str&) { return congressText(); };
      e.ch = [](const Str&) { return congressChoices(); }; }
    { auto& e = ev("rivalSpeech", "A Speech at the Plenum", "kremlin"); e.manual = true;
      e.titleF = [](const Str&) { return G.riv.name + " Speaks Out"; };
      e.text = [](const Str&) { Rival& R = G.riv; return "At the plenum, " + R.name + " of the " + FACTIONS[R.fac].first + " rises to speak about 'mistakes in the leadership'. "
                               "Nobody names you; everybody understands. Some of the hall applauds, and makes sure it is seen applauding."; };
      e.ch = [](const Str&) { return std::vector<Choice>{
          {"Answer from the platform, point by point", {{"pc",-2}}, [](const Str&) { G.riv.stand = clamp(G.riv.stand - 12); },
           [](const Str&) { return G.pc >= 2; }, "2 political capital", "Your rival's standing -12."},
          {"Let it pass; smile", {{"fac.hard",-2},{"fac.reform",-2},{"fac.mil",-2},{"fac.sec",-2}}, [](const Str&) { G.riv.stand = clamp(G.riv.stand + 5); }, nullptr, "", "Your rival's standing +5."},
          {"Have the Organs watch who applauded", {{"fear",3},{"fac.sec",3},{"fac.reform",-4}}, [](const Str&) { G.riv.stand = clamp(G.riv.stand - 6); G.riv.dossier = 1; }, nullptr, "", "Your rival's standing -6, and a dossier on them."}}; }; }
    { auto& e = ev("paranoia", "Enemies Everywhere", "spy"); e.manual = true;
      e.text = TEXT("You cannot sleep. The doctors are poisoning you, the guards are watching you, your oldest comrades smile too much.");
      e.ch = CH({{"Order arrests among your own staff", {{"fear",6},{"fac.sec",4},{"fac.hard",-4},{"fac.mil",-3},{"pc",1}}},
                 {"Master yourself", {{"health",-2}}}}); }
    { auto& e = ev("drunk", "An Evening at the Embassy", "kremlin"); e.manual = true;
      e.text = TEXT("At a reception for the diplomatic corps you drank toast after toast, called a foreign minister a jackal and danced on a table.");
      e.ch = CH({{"Apologise", {{"inf",-1},{"prestige",-2}}},
                 {"It never happened", {{"prestige",-3},{"rel.west",-5}}}}); }
    { auto& e = ev("illness", "The Doctors Are Worried", "kremlin"); e.manual = true;
      e.text = TEXT("Your heart, your blood pressure, your kidneys. The Kremlin doctors want you to rest for months.");
      e.ch = CH({{"Rest", {{"pc",-3},{"health",8}}},
                 {"There is too much to do", {{"health",-2},{"pc",1}}},
                 {"Groom a successor", {{"fac.hard",3},{"fac.reform",3},{"fac.mil",3},{"fac.sec",3}}}}); }
    { auto& e = ev("secession", "A Republic Demands Independence", "crowd"); e.manual = true;
      e.titleF = [](const Str& c) { return C(c)->n + " Declares Independence"; };
      e.text = [](const Str& c) { Country* r = C(c);
          return "Half a million people link hands across " + r->n + ". " + frontName(c) + " has won the republic's elections, and its Supreme Soviet "
                 "has voted to restore independence. The local Party has split; the police take no orders from Moscow. Under the constitution, a "
                 "republic may leave the Union." + Str(r->griev > 25 ? " Nobody here has forgotten what was done to them." : ""); };
      e.ch = [](const Str& c) { (void)c; return std::vector<Choice>{
          {"Send in the troops", {{"nat.ctx",-30},{"stab.ctx",10},{"griev.ctx",25},{"nat.ssr",4},{"fear",5},{"morale",-3},{"prestige",-5},{"rel.west",-6}}, nullptr,
           REQ { (void)ctx; return G.st["army"] >= 30; }, "Army 30", "Tanks at the television tower. It will hold, for now, and nobody there will forgive it."},
          {"Offer a new Union treaty", {{"nat.ctx",-18},{"rub",-6},{"fac.hard",-5}}, RUN { Country* r = C(ctx); r->lift["self"] = std::min(45.0, r->lift["self"] + 35); },
           nullptr, "", "Far more powers for the republic, inside a looser Union."},
          {"Let it go", {}, RUN { setBloc(ctx, "ally"); C(ctx)->r = 40; G.fac["hard"].mem -= 8; for (auto s : ssrs()) if (s->hasNat) s->nat = clamp(s->nat + 3);
                                   log(C(ctx)->n + " leaves the Union.", "big"); }}}; }; }
    // a republic asks for what it most lacks (ctx "UKR:lang")
    { auto& e = ev("demand", "A Petition from the Republic", "crowd"); e.manual = true;
      auto split = [](const Str& ctx) { size_t k = ctx.find(':'); return std::make_pair(ctx.substr(0, k), k == Str::npos ? Str("") : ctx.substr(k + 1)); };
      e.titleF = [split](const Str& ctx) { auto p = split(ctx); const NeedDef* n = needDef(p.second);
          return (C(p.first) ? C(p.first)->n : p.first) + ": " + Str(n ? n->n : "Demands"); };
      e.text = [split](const Str& ctx) {
          auto p = split(ctx); Str R = C(p.first) ? C(p.first)->n : p.first, A = adjOf(p.first), K = capitalOf(p.first), w = p.second;
          if (w == "bread") return "Queues for bread in " + K + " from four in the morning. Women bang empty pots outside the Party committee: the grain of " + R + " goes north while its children go hungry.";
          if (w == "goods") return A + " workers have written to Pravda: twelve years on the waiting list for a flat, a family of five in one room, no shoes in the shops. The letter is signed by three hundred names.";
          if (w == "work") return "The young people of " + R + " are leaving the villages and finding nothing in the towns. The republic's Gosplan asks for a share of the new factories.";
          if (w == "lang") return A + " writers and students have petitioned the Central Committee: their children are taught in Russian, the papers are in Russian, the theatre plays in Russian. They want their language back.";
          if (w == "faith") return "Believers in " + R + " have gathered outside a closed " + Str(p.first == "LIT" || p.first == "UKR" || p.first == "GEO" || p.first == "ARM" ? "church" : "mosque")
                                   + ", asking for it to be reopened for the holy days. The local KGB asks what to do.";
          if (w == "land") return "Scientists and mothers in " + R + " have gone public: poisoned water, salt in the fields, children born sick. They want the damage stopped and the truth told.";
          if (w == "self") return "The leaders of " + R + " ask, politely, to be trusted: to decide their own budget, appoint their own ministers and stop waiting for Moscow's signature on every bridge.";
          if (w == "safety") return A + " delegates beg Moscow to protect them from their neighbours. Old massacres are remembered here, and they want soldiers on the border.";
          return R + " has a demand."; };
      e.ch = [split](const Str& ctx) {
          auto p = split(ctx); Str rid = p.first, w = p.second;
          const NeedDef* nd = needDef(w);
          double pcC = (w == "lang" || w == "faith") ? 1 : w == "self" ? 2 : 0, rubC = pcC > 0 ? 0 : (w == "safety" ? 3 : 5);
          Fx grant = {{"nat." + rid, -6}}; if (pcC > 0) grant.push_back({"pc", -pcC}); else grant.push_back({"rub", -rubC});
          if (w == "lang" || w == "self") grant.push_back({"fac.hard", -2});
          return std::vector<Choice>{
              {nd ? "Yes: " + Str(nd->act) : "Grant it", grant, [](const Str& c) { size_t k = c.find(':'); Country* r = C(c.substr(0, k)); Str w = c.substr(k + 1);
                   if (!r) return; if (w == "work") r->dev = clamp(r->dev + 25); else r->lift[w] = std::min(45.0, r->lift[w] + 35); r->need[w] = clamp(r->need[w] + 12); },
               [pcC, rubC](const Str&) { return G.pc >= pcC && G.rub >= rubC; }, pcC > 0 ? fmt("%.0f political capital", pcC) : fmt("%.0f bn rubles", rubC)},
              {"Promise to look into it", {{"nat." + rid, 2}}, [](const Str& c) { size_t k = c.find(':'); Country* r = C(c.substr(0, k)); if (r) r->lift[c.substr(k + 1)] += 8; },
               nullptr, "", "Something small now. They will remember whether the promise was kept."},
              {"Arrest the organisers", {{"nat." + rid, -5}, {"griev." + rid, 8}, {"fear", 1}}}}; }; }
    { auto& e = ev("satRevolt", "Revolt in the Bloc", "crowd"); e.manual = true;
      e.titleF = [](const Str& c) { return "Revolt in " + C(c)->n; };
      e.text = [](const Str& c) { return "The government of " + C(c)->n + " is losing control. Strikes, crowds tearing down red stars, ministers resigning."; };
      e.ch = [](const Str&) { return std::vector<Choice>{
          {"Tanks", {{"stab.ctx",30},{"prestige",-6},{"tension",5},{"rel.ctx",-20}}, nullptr, REQ { (void)ctx; return G.st["army"] >= 30; }, "Army 30"},
          {"Let it go", {{"prestige",-5},{"stab.sat",-5}}, RUN { setBloc(ctx, "neutral"); C(ctx)->g = "democracy"; C(ctx)->r = 0; }}}; }; }
    { auto& e = ev("revolution", "Revolution", "crowd"); e.manual = true;
      e.titleF = [](const Str& c) { return "Revolution in " + C(c)->n; };
      e.text = [](const Str& c) { return "The communists of " + C(c)->n + " have taken power. They ask for our recognition and our help."; };
      e.ch = [](const Str&) { return std::vector<Choice>{
          {"Welcome them", {{"rel.ctx",15},{"inf",2}}},
          {"Aid, advisers and arms", {{"rub",-6},{"stab.ctx",15},{"rel.ctx",20}}}}; }; }
    { auto& e = ev("conquest", "Victory", "victory"); e.manual = true;
      e.titleF = [](const Str& c) { return C(c)->n + " Surrenders"; };
      e.text = [](const Str& c) { return "The army of " + C(c)->n + " has surrendered. Our troops are in the capital."; };
      e.ch = [](const Str&) { return std::vector<Choice>{
          {"Annex it to the Union", {{"tension",8},{"prestige",-2}}, RUN { setBloc(ctx, "ussr"); C(ctx)->nat = 70; C(ctx)->stab = 30; }, REQ { return bordersUnion(ctx); }, "Must border the Union"},
          {"A people's government, in our bloc", {{"tension",5}}, RUN { revolution(ctx, true); setBloc(ctx, "sat"); C(ctx)->stab = 25; }},
          {"Take reparations and go home", {{"rub",10},{"rel.ctx",10}}}}; }; }
    { auto& e = ev("collapse", "The Union Is Breaking", "crowd"); e.manual = true; e.big = true;
      e.text = TEXT("For a year and a half the country has been ungovernable: miners on strike, soldiers deserting, the republics passing their own laws. "
                    "The generals say there is one chance left.");
      e.ch = CH({{"Martial law", {{"fear",25},{"morale",-5},{"prestige",-5},{"fac.mil",5}}, RUN { if (chance(0.6)) { G.crisis = 0; log("Tanks on the streets. Order, of a kind, returns.", "bad"); } else gameOver("collapse"); }, REQ { return G.st["army"] >= 35; }, "Army 35"},
                 {"Resign, and hope a successor can save it", {}, RUN { G.crisis = 3; endLeader("resigned", G.L.name + " resigns as the Union shakes."); }},
                 {"Let the republics go", {}, RUN { gameOver("collapse"); }}}); }
    { auto& e = ev("brink", "The Brink", "atom"); e.rep = true; e.cdq = 8;
      e.cond = [] { return G.st["tension"] >= 95 && G.st["nuclear"] >= 1 && has("usBomb"); }; e.p = 0.15;
      e.text = TEXT("A radar station reports American missiles in flight. It may be a fault. The duty officer has minutes to decide, and so do you.");
      e.ch = CH({{"Do nothing, and call Washington", {{"tension",-25},{"prestige",-8}}},
                 {"Launch on warning", {}, RUN { if (chance(0.5)) gameOver("nuclear"); else { G.st["tension"] = 80; log("It was a fault. The missiles were stopped with seconds to spare.", "bad"); } }}}); }
    { auto& e = ev("shortages", "Nothing in the Shops", "famine"); e.rep = true; e.cdq = 16;
      e.cond = [] { return G.st["consumer"] < 32 && year() > 1950; }; e.p = 0.08;
      e.text = TEXT("No soap, no toilet paper, no shoes in children's sizes. The jokes about the government are getting bitter.");
      e.ch = CH({{"Import consumer goods", {{"hard",-0.8},{"consumer",6},{"morale",2}}, nullptr, REQ { return G.hard >= 0.8; }, "0.8 bn $"},
                 {"Ration cards", {{"morale",-3},{"fear",2}}},
                 {"Blame speculators", {{"fear",3},{"corrupt",-2}}}}); }
    { auto& e = ev("dustbowl", "Dust Storms on the Steppe", "famine"); e.manual = true;
      e.text = TEXT("The ploughed steppes of Kazakhstan are blowing away. Millions of hectares of topsoil gone in a season.");
      e.ch = CH({{"Plant shelter belts and rotate crops", {{"rub",-8},{"agri",-2}}},
                 {"Plough more land elsewhere", {{"agri",-6},{"nat.KAZ",5}}}}); }
    { auto& e = ev("aral", "The Sea Is Dying", "famine"); e.manual = true;
      e.text = TEXT("The Aral Sea has shrunk by half. Fishing towns are stranded in the desert; salt storms blow poison over the cotton fields.");
      e.ch = CH({{"Divert Siberian rivers south to save it", {{"rub",-15},{"fac.hard",3}}},
                 {"Cotton matters more", {{"nat.UZB",8},{"nat.KAZ",5},{"prestige",-2}}}}); }
    { auto& e = ev("japaninv", "Japan Attacks", "war"); e.p = 0.08;
      e.cond = [] { return year() >= 1938 && year() <= 1944 && has("japanAgg") && !has("japDefeated") && G.st["army"] < 45 && !war("japanDef") && !war("gpw"); };
      e.text = TEXT("Encouraged by our weakness, the Kwantung Army has crossed into Mongolia and the Soviet Far East.");
      e.ch = CH({{"Fight", {}, RUN { startWar("japanDef"); }}}); }
    { auto& e = ev("chernobyl", "Reactor Number Four", "atom"); e.p = 0.03;
      e.cond = [] { return bonus("rbmk") > 0 && bonus("rbmkSafe") <= 0 && year() >= 1975 && bloc("UKR", "ussr"); };
      e.text = TEXT("A night-time safety test at a nuclear power station north of Kiev has gone wrong. The reactor has exploded and is burning. "
                    "Radiation is drifting over Byelorussia and towards Scandinavia, where it will be detected within days.");
      e.ch = CH({{"Say nothing until we must", {{"industry",-3},{"morale",-3},{"prestige",-8},{"nat.UKR",12},{"nat.BLR",10},{"griev.UKR",15},{"griev.BLR",15},{"rel.west",-8}}},
                 {"Evacuate, and tell the truth", {{"industry",-3},{"rub",-15},{"morale",-2},{"prestige",-2},{"culture",3},{"nat.UKR",5},{"fac.reform",5}}}}); }
    { auto& e = ev("assassin", "Shots on Red Square", "kremlin"); e.rep = true; e.cdq = 40; e.p = 0.008;
      e.text = TEXT("A lieutenant with two pistols opened fire on your motorcade at the Borovitsky Gate. Your driver was hit. You were not.");
      e.ch = CH({{"Tighten security everywhere", {{"fac.sec",4},{"fear",4}}},
                 {"Walk on Red Square the next day", {{"prestige",3},{"morale",2}}}}); }
    { auto& e = ev("almaata", "Riots in Alma-Ata", "crowd"); e.rep = true; e.cdq = 20; e.p = 0.06;
      e.cond = [] { Country* k = C("KAZ"); return k && k->b == "ussr" && k->nat > 55 && year() > 1960; };
      e.text = TEXT("Moscow replaced the Kazakh Party leader with a Russian. Students are fighting the police in the centre of Alma-Ata.");
      e.ch = CH({{"Restore a Kazakh leader", {{"nat.KAZ",-10},{"fac.hard",-3}}},
                 {"Disperse them", {{"nat.KAZ",5},{"fear",3}}}}); }
    { auto& e = ev("emigration", "Let My People Go", "crowd"); e.rep = true; e.cdq = 24; e.p = 0.05;
      e.cond = [] { return year() > 1965 && G.st["fear"] < 50; };
      e.text = TEXT("Thousands of Soviet Jews have applied to emigrate to Israel. America ties a trade deal to their freedom to leave.");
      e.ch = CH({{"Let them go", {{"rel.USA",12},{"tech",-1},{"fac.sec",-3}}},
                 {"Refuse: they know state secrets", {{"rel.USA",-8},{"culture",-2}}}}); }

    for (size_t i = 0; i < EV.size(); i++) IDX[EV[i].id] = i;
}

}  // namespace gs
