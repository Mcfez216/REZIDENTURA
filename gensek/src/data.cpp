// data.cpp - what does not change: traits, laws, great projects, the countries of the world, names.
#include "game.h"

namespace gs {

std::vector<Trait> TRAITS;
std::vector<std::pair<Str,Str>> TRAIT_CLASH;
std::vector<LawCat> LAWS;
std::map<Str,Str> START_LAWS;
std::vector<Proj> PROJECTS;
std::vector<CountryDef> COUNTRIES;
std::vector<Budget> BUDGET;
std::vector<Background> BACKGROUNDS;
std::vector<std::pair<Str,Str>> ORIGINS;
std::map<Str,std::pair<Str,Str>> FACTIONS;
std::vector<Str> FIRST_M, FIRST_F, LAST;

Str secName(int y) { return y < 1934 ? "OGPU" : y < 1946 ? "NKVD" : y < 1954 ? "MGB" : "KGB"; }

void initData() {
    if (!TRAITS.empty()) return;
    // A leader's traits add up to exactly 0: every strength is paid for by a weakness of the same weight.
    TRAITS = {
        {"ironwill", "Iron Will", 2, "Plots against you rarely succeed. Purges cost 1 less political capital.", {{"coupDef", 15}, {"purgeCost", -1}}},
        {"charisma", "Charismatic", 2, "+1 political capital each quarter, and the people warm to you (morale +3).", {{"pc", 1}, {"moraleT", 3}}},
        {"economist", "Economist", 2, "State revenue +10%.", {{"rev", 0.10}}},
        {"diplomat", "Diplomat", 2, "+1 influence each quarter. Overtures improve relations 50% more.", {{"inf", 1}, {"relGain", 0.5}}},
        {"spymaster", "Spymaster", 2, "Intelligence operations succeed more often and are exposed less.", {{"spy", 15}}},
        {"hero", "War Hero", 2, "The army fights 12% better. The Marshals start on your side.", {{"army", 0.12}, {"fac_mil", 15}}},
        {"robust", "Robust Health", 1, "Your health declines at half the usual rate.", {{"healthDecay", -0.5}}},
        {"honest", "Incorruptible", 1, "Corruption falls a little every quarter.", {{"corruptD", -0.25}}},
        {"theorist", "Theorist", 1, "A respected Marxist thinker. The Old Guard trusts you; prestige grows.", {{"fac_hard", 12}, {"prestigeD", 0.05}}},
        {"orator", "Orator", 1, "Your speeches move crowds. Morale +4.", {{"moraleT", 4}}},
        {"pragmatist", "Pragmatist", 1, "Changing a law costs 1 less political capital.", {{"lawCost", -1}}},
        {"builder", "Builder", 1, "Great projects cost 15% less.", {{"projCost", -0.15}}},
        {"paranoid", "Paranoid", -2, "You see plots everywhere. Fear rises, and now and then you order a purge on your own.", {{"fearT", 6}, {"paranoid", 1}}},
        {"drunkard", "Drunkard", -2, "Health declines 50% faster, and there are embarrassing scenes.", {{"healthDecay", 0.5}, {"drunk", 1}}},
        {"sickly", "Sickly", -2, "Your health declines twice as fast.", {{"healthDecay", 1}}},
        {"indecisive", "Indecisive", -2, "-1 political capital each quarter.", {{"pc", -1}}},
        {"corrupt", "Corrupt", -1, "Corruption creeps up and revenue is 5% lower.", {{"corruptD", 0.25}, {"rev", -0.05}}},
        {"dogmatic", "Dogmatic", -1, "The Reformers distrust you. Reformist laws cost 1 more political capital.", {{"fac_reform", -15}, {"reformCost", 1}}},
        {"vain", "Vain", -1, "Everyone in the Politburo resents your self-regard a little.", {{"fac_all", -5}}},
        {"tactless", "Tactless", -1, "Overtures improve relations 40% less.", {{"relGain", -0.4}}},
        {"brutal", "Brutal", -1, "Morale is lower and fear higher.", {{"moraleT", -3}, {"fearT", 4}}},
        {"isolationist", "Isolationist", -1, "-1 influence each quarter.", {{"inf", -1}}},
        {"wasteful", "Wasteful", -1, "Great projects cost 15% more.", {{"projCost", 0.15}}},
    };
    TRAIT_CLASH = {{"robust","sickly"},{"honest","corrupt"},{"diplomat","tactless"},{"diplomat","isolationist"},
                   {"charisma","indecisive"},{"builder","wasteful"},{"orator","brutal"},{"theorist","dogmatic"}};

    FACTIONS = {
        {"hard", {"Old Guard", "Party ideologues and planners. Want heavy industry, orthodoxy and control."}},
        {"reform", {"Reformers", "Technocrats and moderates. Want consumer goods, science and a lighter hand."}},
        {"mil", {"Marshals", "The army. Want a big military budget and no humiliations."}},
        {"sec", {"The Organs", "The secret police. Want a big security budget and a free hand."}},
    };

    BUDGET = {
        {"mil", "Military", "Army size and readiness"},
        {"ind", "Heavy industry", "Factories, steel, machines. Raises revenue over the years"},
        {"agr", "Agriculture", "Farms, tractors, fertiliser. Feeds the people"},
        {"con", "Consumer goods & housing", "What the people can buy and where they live"},
        {"inf", "Infrastructure", "Railways, roads, power. Helps everything"},
        {"sci", "Science & education", "Technology, universities, research"},
        {"sec", "State security", "Secret police, foreign intelligence, counter-intelligence"},
        {"soc", "Health, welfare & culture", "Hospitals, pensions, theatres, sport"},
        {"res", "Reserve (treasury)", "Saved for great projects, aid and emergencies"},
    };

    // m: per-quarter modifiers. Multipliers: ind agr con tech rev trade army foodX. Targets: moraleT fearT culT tensionT
    // counterT. Drifts: natD corruptD redD prestigeD infraD inflD satStab. f: how the factions feel about the law.
    LAWS = {
        {"econ", "Economic system", {
            {"war_comm", "War Communism", "Requisitions, rationing, no markets. Squeezes the country hard.", 0, false, {{"rev",1.1},{"agr",0.6},{"ind",1.15},{"con",0.7},{"moraleT",-12}}, {{"hard",6},{"reform",-12}}},
            {"nep", "New Economic Policy", "Markets for peasants and small traders; the state keeps heavy industry.", 0, false, {{"agr",1.25},{"con",1.3},{"ind",0.85},{"moraleT",4},{"corruptD",0.12}}, {{"hard",-8},{"reform",10}}},
            {"plan", "Five-Year Plans", "Central planning and forced industrialisation. Steel before bread.", 1926, false, {{"ind",1.9},{"infraD",0.15},{"con",0.75},{"moraleT",-4}}, {{"hard",10},{"mil",4},{"reform",-3}}},
            {"kosygin", "Economic Reform", "Profit and bonuses for factory managers, inside the plan.", 1955, true, {{"ind",1.4},{"rev",1.08},{"con",1.1},{"tech",1.15}}, {{"reform",8},{"hard",-4}}},
            {"market", "Market Socialism", "Cooperatives, freed prices, foreign joint ventures.", 1970, true, {{"rev",1.18},{"con",1.5},{"tech",1.2},{"corruptD",0.3},{"moraleT",5},{"natD",0.15},{"trade",1.2}}, {{"reform",15},{"hard",-18},{"sec",-5}}},
        }},
        {"agri", "Agriculture", {
            {"private", "Peasant Smallholdings", "Peasants own their harvest and sell the surplus.", 0, false, {{"agr",1.1},{"rev",0.95}}, {{"hard",-5},{"reform",4}}},
            {"coop", "Voluntary Cooperatives", "The state encourages, but does not force, collective farms.", 0, false, {{"agr",1.15}}, {{"reform",5}}},
            {"collect", "Forced Collectivisation", "All land into collective farms, grain quotas taken by force. Pays for industry, at a terrible risk.", 1926, false, {{"agr",0.7},{"foodX",0.85},{"rev",1.12},{"ind",1.15},{"fearT",10},{"moraleT",-8},{"natD",0.25}}, {{"hard",10},{"sec",5},{"reform",-10}}},
            {"kolkhoz", "Kolkhozes with Private Plots", "Collective farms, but every family keeps a plot and a cow.", 1945, false, {{"agr",1.05},{"foodX",1.05},{"moraleT",2}}, {}},
            {"agro", "Agro-industrial Complexes", "Mechanised farm-factories with their own fertiliser plants and science.", 1965, true, {{"agr",1.35},{"foodX",1.05},{"tech",1.05}}, {{"reform",6}}},
        }},
        {"sec", "State security", {
            {"legal", "Revolutionary Legality", "The secret police answer to the courts, mostly.", 0, false, {{"fearT",-4},{"corruptD",0.05}}, {{"sec",-6},{"reform",4}}},
            {"vigilant", "Vigilant State", "Informers, files, arrests of the openly hostile.", 0, false, {{"fearT",8},{"counterT",8},{"moraleT",-2}}, {{"sec",8}}},
            {"terror", "Mass Terror", "Quotas of enemies to arrest and shoot. Nobody is safe, so nobody plots. Nobody thinks, either.", 1930, false, {{"fearT",35},{"counterT",20},{"moraleT",-10},{"tech",0.8},{"army",0.85},{"corruptD",-0.3}}, {{"sec",20},{"hard",5},{"reform",-20},{"mil",-10}}},
            {"rule", "Socialist Rule of Law", "Rehabilitations, procurators, an end to quotas.", 1950, true, {{"fearT",-12},{"moraleT",5},{"corruptD",0.1},{"tech",1.05}}, {{"reform",10},{"sec",-12}}},
        }},
        {"labour", "Penal labour", {
            {"colonies", "Corrective Labour Colonies", "Prisons with workshops. Small and local.", 0, false, {}, {}},
            {"gulag", "The Gulag", "Millions of prisoners dig canals, fell timber and mine gold in the far north.", 1929, false, {{"infraD",0.3},{"fearT",8},{"moraleT",-3},{"prestigeD",-0.08}}, {{"sec",8},{"reform",-8}}},
            {"amnesty", "Amnesty and Abolition", "The camps are emptied and closed.", 1950, true, {{"fearT",-6},{"moraleT",3},{"culT",3}}, {{"reform",8},{"sec",-8}}},
        }},
        {"culture", "Arts & press", {
            {"avant", "Revolutionary Avant-garde", "Constructivists, futurists, a cinema that stuns the world.", 0, false, {{"culT",15},{"moraleT",1}}, {{"hard",-4},{"reform",3}}},
            {"socreal", "Socialist Realism", "Art shows life as it should be. Heroic tractor drivers.", 1930, false, {{"culT",-6},{"moraleT",3},{"prestigeD",0.03}}, {{"hard",6},{"reform",-4}}},
            {"thaw", "The Thaw", "Banned books printed, jazz tolerated, foreign films shown.", 1950, true, {{"culT",12},{"moraleT",4},{"fearT",-5},{"natD",0.05}}, {{"reform",8},{"hard",-6}}},
            {"glasnost", "Glasnost", "An open press. The truth about the past, and about the present.", 1970, true, {{"culT",20},{"moraleT",2},{"fearT",-10},{"natD",0.45},{"corruptD",-0.25}}, {{"reform",12},{"hard",-12},{"sec",-10}}},
        }},
        {"religion", "Religion", {
            {"tolerate", "Tolerance", "Churches, mosques and synagogues left largely alone.", 0, false, {{"moraleT",2}}, {{"hard",-4}}},
            {"godless", "Militant Atheism", "Churches closed, bells melted, priests arrested.", 0, false, {{"moraleT",-3},{"fearT",3},{"natD",0.1}}, {{"hard",4}}},
            {"managed", "Managed Church", "The Patriarchate restored, under state supervision.", 1940, false, {{"moraleT",4},{"natD",-0.05}}, {{"hard",-2}}},
        }},
        {"nation", "Nationalities", {
            {"koren", "Korenizatsiya", "Local languages, local cadres. The republics run themselves, in Soviet form.", 0, false, {{"natD",-0.15},{"culT",3},{"rev",0.98}}, {{"hard",-3}}},
            {"russify", "Russification", "Russian in schools and offices; local leaders replaced by Moscow men.", 1930, false, {{"natD",0.22},{"rev",1.03}}, {{"hard",6},{"reform",-3}}},
            {"sovereign", "Republican Sovereignty", "The republics get real budgets and a veto.", 1955, true, {{"natD",-0.4},{"rev",0.95}}, {{"reform",6},{"hard",-10},{"sec",-5}}},
        }},
        {"foreign", "Foreign doctrine", {
            {"worldrev", "World Revolution", "The Comintern funds communist parties and uprisings everywhere.", 0, false, {{"inflD",1},{"redD",0.35},{"tensionT",15},{"trade",0.6}}, {{"hard",6},{"reform",-4}}},
            {"sioc", "Socialism in One Country", "Build at home first; deal with capitalists when it pays.", 0, false, {}, {{"hard",1}}},
            {"coexist", "Peaceful Coexistence", "Competition, not war. Trade, summits, cultural exchange.", 1950, false, {{"tensionT",-10},{"trade",1.3},{"inflD",0.3}}, {{"reform",6},{"mil",-4}}},
            {"detente", "Detente", "Arms control treaties and grain deals with the West.", 1965, false, {{"tensionT",-20},{"trade",1.6},{"army",0.95}}, {{"mil",-10},{"reform",10}}},
            {"doctrine", "Bloc Doctrine", "No country that turns socialist may ever turn back. Tanks guarantee it.", 1950, false, {{"satStab",0.6},{"tensionT",8},{"inflD",0.5}}, {{"hard",6},{"mil",4},{"reform",-6}}},
        }},
        {"mil", "Military doctrine", {
            {"militia", "Territorial Militia", "A small regular army; reservists trained near home. Cheap.", 0, false, {{"army",0.85},{"rev",1.02}}, {{"mil",-6}}},
            {"mass", "Mass Conscript Army", "Two years of service for every young man.", 0, false, {{"army",1.0},{"moraleT",-1}}, {{"mil",4}}},
            {"deep", "Deep Battle", "Tanks, aircraft and paratroops strike far behind the front.", 1930, false, {{"army",1.2}}, {{"mil",8}}, [] { return G.st["tech"] >= 20; }, "Technology 20"},
            {"deter", "Nuclear Deterrence", "Rockets and warheads, fewer divisions.", 1950, false, {{"army",1.1},{"tensionT",5},{"rev",1.02}}, {{"mil",4}}, [] { return G.st["nuclear"] >= 1; }, "The atomic bomb"},
        }},
    };
    START_LAWS = {{"econ","nep"},{"agri","private"},{"sec","vigilant"},{"labour","colonies"},{"culture","avant"},{"religion","godless"},{"nation","koren"},{"foreign","worldrev"},{"mil","mass"}};

    // c = total cost in bn rubles, t = quarters. Paid out of the treasury quarter by quarter.
    PROJECTS = {
        {"goelro","GOELRO electrification",1922,30,12,"Thirty power stations in ten years. \"Communism is Soviet power plus electrification.\"",{{"infra",8},{"industry",4},{"prestige",2}}},
        {"turksib","Turkestan-Siberian Railway",1926,25,12,"1,400 km of track joining Central Asian cotton to Siberian grain.",{{"infra",5}},{{"natCA",-0.1}}},
        {"dnepro","Dnieper Hydroelectric Dam",1927,35,14,"The largest dam in Europe. Power for the factories of Ukraine.",{{"industry",5},{"infra",4},{"prestige",4}}},
        {"magnit","Magnitogorsk Steel City",1929,45,14,"A steel city at the foot of a mountain of iron ore.",{{"industry",9}}},
        {"tractor","Tractor Factories",1928,25,10,"Stalingrad, Kharkov, Chelyabinsk. Tractors for the farms; tanks, if needed.",{{"agri",6},{"industry",2}},{{"army",0.03}}},
        {"canal","White Sea Canal",1930,15,8,"Dug by prisoners with picks and wheelbarrows.",{{"infra",4},{"fear",3},{"prestige",1}},{},[]{ return G.laws["labour"]=="gulag"; },"Needs the Gulag"},
        {"metro","Moscow Metro",1931,30,12,"Palaces for the people, underground.",{{"morale",5},{"infra",3},{"prestige",6},{"culture",3}}},
        {"stalinline","Fortified Border Line",1929,30,12,"Bunkers and anti-tank ditches along the western border.",{{"army",3}},{{"defence",0.15}}},
        {"evac","Industry in the Urals",1933,40,14,"Duplicate factories beyond the reach of any invader.",{{"industry",4}},{{"evac",1}}},
        {"tank","Modern Tank Programme",1936,30,10,"A tank with sloped armour, a wide track and a diesel engine.",{{"army",8},{"tech",2}},{{"armyQ",0.1}},[]{ return G.st["tech"]>=25; },"Technology 25"},
        {"abomb","Atomic Bomb Project",1942,60,16,"Uranium, reactors, a secret city. Task Number One.",{{"nuclear",1},{"prestige",10},{"tension",10}},{},[]{ return G.st["tech"]>=35 || has("usBomb"); },"Technology 35, or an American bomb"},
        {"hbomb","Thermonuclear Weapons",1948,45,12,"A thousand times the Hiroshima bomb.",{{"nuclear",1},{"prestige",6},{"tension",6}},{},[]{ return G.st["nuclear"]>=1; },"The atomic bomb"},
        {"icbm","Intercontinental Missile",1950,50,12,"A rocket that can reach America in thirty minutes. And orbit.",{{"nuclear",1},{"tech",3},{"tension",8}},{},[]{ return G.st["nuclear"]>=1 && G.st["tech"]>=45; },"The bomb and technology 45"},
        {"sputnik","Artificial Satellite",1950,15,4,"A beeping metal ball that will frighten the whole Western world.",{{"space",1},{"prestige",15},{"tech",2}},{},[]{ return G.built.count("icbm")>0; },"The intercontinental missile","sputnik"},
        {"vostok","Man in Space",1955,30,8,"A Soviet cosmonaut, first above the Earth.",{{"space",1},{"prestige",18},{"morale",5}},{},[]{ return G.built.count("sputnik")>0; },"A satellite in orbit","gagarin"},
        {"moon","Lunar Landing Programme",1960,90,20,"The N1 rocket, and a Soviet boot on the Moon.",{{"space",1},{"prestige",25},{"tech",5}},{},[]{ return G.built.count("vostok")>0; },"A man in space","moon"},
        {"station","Orbital Station",1965,40,12,"A permanent home in orbit.",{{"space",1},{"prestige",8},{"tech",3}},{},[]{ return G.built.count("vostok")>0; },"A man in space"},
        {"virgin","Virgin Lands Campaign",1950,30,8,"Plough the steppes of Kazakhstan. A huge harvest, while the soil holds.",{{"agri",10}},{},nullptr,"","","dustbowl"},
        {"housing","Mass Housing Programme",1950,45,12,"Five-storey prefabricated flats. A family flat for everyone in the cities.",{{"consumer",8},{"morale",8}}},
        {"oil","West Siberian Oil",1955,45,14,"Drill the swamps of Samotlor. Oil for hard currency.",{{"industry",3}},{{"oil",1}},[]{ return G.st["tech"]>=35; },"Technology 35"},
        {"pipeline","Friendship Pipeline",1958,25,8,"Oil to the fraternal countries, and their loyalty.",{},{{"satStab",0.4}},[]{ return G.built.count("oil")>0; },"Siberian oil"},
        {"gas","Gas Export Pipeline",1968,40,12,"Siberian gas to Western Europe, for marks and lire.",{},{{"gas",1}},[]{ return G.built.count("oil")>0; },"Siberian oil"},
        {"rbmk","Nuclear Power Programme",1954,40,12,"Graphite reactors in every region. Cheap power, if run carefully.",{{"industry",5},{"infra",4}},{{"rbmk",1}},[]{ return G.st["nuclear"]>=1; },"The atomic bomb"},
        {"safety","Reactor Safety Overhaul",1960,20,6,"Containment buildings, new control rods, honest operating rules.",{},{{"rbmkSafe",1}},[]{ return G.built.count("rbmk")>0; },"Nuclear power"},
        {"ogas","National Computer Network",1962,50,16,"Computers linking every factory to the planners. The plan, calculated.",{{"tech",8}},{{"rev",0.06}},[]{ return G.st["tech"]>=45; },"Technology 45"},
        {"bam","Baikal-Amur Mainline",1970,60,20,"A second Trans-Siberian railway, through permafrost and mountains.",{{"infra",7},{"prestige",3}}},
        {"aral","Central Asian Cotton Irrigation",1955,25,8,"Divert the Amu Darya and the Syr Darya to the cotton fields.",{{"agri",4}},{{"rev",0.02}},nullptr,"","","aral"},
        {"univ","Academic Cities",1950,35,10,"Akademgorodok and its sisters: whole towns of scientists in the birch woods.",{{"tech",8},{"culture",3}}},
        {"olymp","Host the Olympic Games",1970,30,8,"The world comes to Moscow.",{{"prestige",12},{"morale",4},{"culture",3}}},
        {"consumer","Consumer Goods Drive",1960,35,10,"Fridges, televisions, a small car for the people.",{{"consumer",10},{"morale",4}}},
    };

    // cells: "col,row ..." on the 25 x 12 map. b bloc, g government, pop millions, e economic weight, p military power,
    // r relations, red communist strength, nat nationalism (-1 for none).
    COUNTRIES = {
        {"RUS","Russia","RSFSR","11,0 12,0 13,0 14,0 15,0 16,0 17,0 18,0 19,0 20,0 21,0 22,0 23,0 11,1 12,1 13,1 14,1 15,1 16,1 17,1 18,1 19,1 20,1 21,1 22,1 23,1 11,2 12,2 13,2 14,2 15,2 16,2 17,2 18,2 19,2 20,2 21,2 22,2 23,2 12,3 13,3 14,3 15,3 16,3 17,3 18,3 19,3 20,3 21,3 22,3 23,3 13,4 20,4 21,4 22,4 23,4","ussr","communist",92,60,0,0,0,-1,0,1,0},
        {"UKR","Ukraine","","11,4 12,4","ussr","communist",26,18,0,0,0,35,0,0,0},
        {"BLR","Byelorussia","","11,3","ussr","communist",4.5,3,0,0,0,20,0,0,0},
        {"GEO","Georgia","","12,5","ussr","communist",2.5,2,0,0,0,45,0,0,0},
        {"ARM","Armenia","","12,6","ussr","communist",1,1,0,0,0,30,0,0,0},
        {"AZE","Azerbaijan","","13,5","ussr","communist",2.2,3,0,0,0,35,0,0,0},
        {"KAZ","Kazakhstan","","14,4 15,4 16,4 17,4","ussr","communist",6,3,0,0,0,30,0,0,1},
        {"UZB","Uzbekistan","","15,5 16,5","ussr","communist",4.5,2,0,0,0,35,0,0,1},
        {"TKM","Turkmenistan","","14,5","ussr","communist",1,0.5,0,0,0,30,0,0,1},
        {"KGZ","Kirghizia","","17,5","ussr","communist",1,0.5,0,0,0,25,0,0,1},
        {"TJK","Tajikistan","","16,6","ussr","communist",1,0.5,0,0,0,30,0,0,1},
        {"EST","Estonia","","10,1","neutral","democracy",1.1,0.8,3,0,15,-1,0,0,0},
        {"LAT","Latvia","","10,2","neutral","democracy",1.8,1.2,3,0,15,-1,0,0,0},
        {"LIT","Lithuania","","10,3","neutral","democracy",2.2,1,3,5,10,-1,0,0,0},
        {"FIN","Finland","","9,0 10,0","neutral","democracy",3.4,1.5,7,-15,12,-1,0,0,0},
        {"POL","Poland","","8,2 9,2 9,3","neutral","democracy",27,5,20,-35,10,-1,0,0,0},
        {"ROM","Romania","","9,4 10,4","neutral","monarchy",17,3,12,-30,6,-1,0,0,0},
        {"MNG","Mongolia","","18,4 19,4","ally","communist",0.7,0.2,2,60,70,-1,0,0,0},
        {"TUR","Turkey","","9,6 10,6 11,6","neutral","democracy",13,2,14,25,6,-1,0,0,0},
        {"IRN","Persia","","13,6 13,7","neutral","monarchy",11,2,6,5,8,-1,0,0,0},
        {"AFG","Afghanistan","","14,6 15,6","neutral","monarchy",7,0.5,5,25,2,-1,0,0,0},
        {"CHN","China","","18,5 19,5 20,5 17,6 18,6 19,6 20,6","neutral","military",450,9,15,10,15,-1,0,0,0},
        {"GER","Germany","","6,2 7,2","neutral","democracy",62,18,15,15,25,-1,0,0,0},
        {"GDR","East Germany","","","neutral","communist",17,6,5,40,50,-1,1,0,0},
        {"UK","Britain","","5,1 5,2","west","democracy",44,20,45,-20,5,-1,0,0,0},
        {"FRA","France","","5,3 6,3","west","democracy",39,15,45,-30,12,-1,0,0,0},
        {"ESP","Spain","","4,4 5,4","neutral","monarchy",22,4,10,-10,10,-1,0,0,0},
        {"ITA","Italy","","6,4 6,5","neutral","monarchy",38,8,20,0,15,-1,0,0,0},
        {"NOR","Norway","","7,0","neutral","democracy",2.7,1.5,3,10,8,-1,0,0,0},
        {"SWE","Sweden","","8,0 8,1","neutral","democracy",6,3,6,5,6,-1,0,0,0},
        {"DEN","Denmark","","7,1","neutral","democracy",3.3,1.5,2,5,4,-1,0,0,0},
        {"AUT","Austria","","7,3","neutral","democracy",6.5,2,3,5,10,-1,0,0,0},
        {"CZE","Czechoslovakia","","8,3","neutral","democracy",14,5,12,5,15,-1,0,0,0},
        {"HUN","Hungary","","8,4","neutral","monarchy",8,2,6,-25,8,-1,0,0,0},
        {"YUG","Yugoslavia","","7,4 7,5","neutral","monarchy",12,2,10,0,10,-1,0,0,0},
        {"BUL","Bulgaria","","8,5 9,5","neutral","monarchy",5,1,6,5,20,-1,0,0,0},
        {"ALB","Albania","","7,6","neutral","monarchy",1,0.2,2,0,4,-1,0,0,0},
        {"GRC","Greece","","8,6","neutral","monarchy",6,1,6,0,10,-1,0,0,0},
        {"JPN","Japan","","23,5 23,6","neutral","monarchy",57,10,35,-30,4,-1,0,0,0},
        {"KOR","Korea","under Japan","21,5 21,6","neutral","colony",17,1.5,0,0,10,-1,0,0,0},
        {"PRK","North Korea","","","ally","communist",9,1,15,60,80,-1,1,0,0},
        {"IND","India","British Raj","15,7 16,7 17,7 16,8","west","colony",300,8,10,-10,4,-1,0,0,0},
        {"VNM","Indochina","French","19,7 19,8","west","colony",18,1,3,-10,8,-1,0,0,0},
        {"NVN","North Vietnam","","","ally","communist",16,0.8,15,60,85,-1,1,0,0},
        {"IDN","Indonesia","Dutch","20,9 21,9","west","colony",50,3,3,-10,10,-1,0,0,0},
        {"EGY","Egypt","","9,7 9,8","west","monarchy",14,2,6,-5,4,-1,0,0,0},
        {"SYR","Syria","French","10,7","west","colony",2,0.4,1,-5,4,-1,0,0,0},
        {"IRQ","Iraq","British","11,7 12,7","west","colony",3,0.6,2,-5,4,-1,0,0,0},
        {"ETH","Ethiopia","","10,9","neutral","monarchy",10,0.5,4,5,2,-1,0,0,0},
        {"ANG","Angola","Portuguese","7,10","west","colony",3,0.4,1,-10,3,-1,0,0,0},
        {"MOZ","Mozambique","Portuguese","10,11","west","colony",4,0.4,1,-10,3,-1,0,0,0},
        {"USA","United States","","1,2 2,2 3,2 1,3 2,3 3,3","west","democracy",110,45,30,-40,2,-1,0,0,0},
        {"CAN","Canada","","1,1 2,1 3,1","west","democracy",9,6,5,-15,3,-1,0,0,0},
        {"MEX","Mexico","","1,4 2,4","neutral","democracy",15,3,5,15,10,-1,0,0,0},
        {"CUB","Cuba","","3,4","west","democracy",3.3,0.8,2,-10,6,-1,0,0,0},
        {"NIC","Nicaragua","","2,5","west","military",0.6,0.2,1,-10,5,-1,0,0,0},
        {"BRA","Brazil","","3,6 4,6 3,7","neutral","democracy",30,4,6,-5,5,-1,0,0,0},
        {"CHL","Chile","","2,7 2,8","neutral","democracy",3.8,1.2,3,0,12,-1,0,0,0},
    };

    BACKGROUNDS = {
        {"hard", "Old Bolshevik", "In the Party since before 1917: exile, prison, the underground. The Old Guard trusts you."},
        {"reform", "Economist", "A planner from the State Planning Commission who knows how factories work. The Reformers trust you."},
        {"mil", "Red Army commissar", "You fought the Civil War from Tsaritsyn to the Crimea. The Marshals trust you."},
        {"sec", "Chekist", "Twelve years in the secret police. You know where the files are. The Organs trust you."},
    };
    ORIGINS = {{"RUS","Russian"},{"UKR","Ukrainian"},{"GEO","Georgian"},{"BLR","Byelorussian"},{"ARM","Armenian"},{"AZE","Azeri"},{"KAZ","Kazakh"},{"UZB","Uzbek"}};
    FIRST_M = {"Aleksandr","Andrei","Anatoly","Boris","Dmitry","Fyodor","Georgy","Grigory","Ivan","Konstantin","Lavrenty","Leonid","Mikhail","Nikita",
               "Nikolai","Oleg","Pavel","Pyotr","Semyon","Sergei","Valentin","Vasily","Viktor","Vladimir","Vyacheslav","Yakov","Yegor","Yuri","Zurab",
               "Avtandil","Bogdan","Taras","Nurlan","Rustam","Arkady"};
    FIRST_F = {"Aleksandra","Anna","Galina","Lyudmila","Nadezhda","Olga","Valentina","Yekaterina","Zoya","Raisa","Tamara","Larisa"};
    LAST = {"Abramov","Andreyev","Arkhipov","Belov","Bogdanov","Chernov","Danilov","Durov","Fedotov","Glebov","Gorshkov","Ignatov","Kalinin",
            "Kirillov","Kovalenko","Kozlov","Kuznetsov","Lebedev","Lukin","Makarov","Morozov","Nikitin","Orlov","Panin","Petrenko","Polyakov",
            "Rybakov","Savin","Sokolov","Tarasov","Tikhonov","Ustinov","Vasiliev","Volkov","Yegorov","Zaitsev","Zhukovsky","Gvishiani","Kunayev",
            "Rashidov","Shevchuk","Melnyk","Aliyev","Petrosyan"};
}

const Trait* trait(const Str& id) { for (auto& t : TRAITS) if (t.id == id) return &t; return nullptr; }
const LawCat* lawCat(const Str& id) { for (auto& l : LAWS) if (l.id == id) return &l; return nullptr; }
const LawOpt* lawOpt(const Str& cat, const Str& id) {
    auto c = lawCat(cat); if (!c) return nullptr;
    for (auto& o : c->o) if (o.id == id) return &o;
    return nullptr;
}
const Proj* proj(const Str& id) { for (auto& p : PROJECTS) if (p.id == id) return &p; return nullptr; }

}  // namespace gs
