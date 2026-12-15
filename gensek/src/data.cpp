// data.cpp - what does not change: traits, laws, great projects, the countries of the world, names.
#include "game.h"

namespace gs {

std::vector<Trait> TRAITS;
std::vector<std::pair<Str,Str>> TRAIT_CLASH;
std::vector<LawCat> LAWS;
std::map<Str,Str> START_LAWS;
std::vector<Proj> PROJECTS;
std::vector<Campaign> CAMPAIGNS;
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

    // m: per-quarter modifiers. Multipliers: ind agr con tech rev trade army foodX popG. Targets: moraleT fearT culT tensionT
    // counterT. Drifts: natD corruptD redD prestigeD infraD inflD satStab. f: how the factions feel about the law.
    // Each option is a real Soviet policy; y is the earliest year it can be enacted in the game (sometimes before history did).
    LAWS = {
        {"econ", "Economic system", {
            {"war_comm", "War Communism", "Requisitions, rationing, the money abolished in all but name. It won the Civil War and starved the cities. (1918-21)", 0, false, {{"rev",1.1},{"agr",0.6},{"ind",1.15},{"con",0.7},{"moraleT",-12}}, {{"hard",6},{"reform",-12}}},
            {"nep", "New Economic Policy", "Peasants pay a tax in kind and sell the rest; small traders and workshops are private; the state keeps the 'commanding heights'. Lenin's 'retreat'. (1921)", 0, false, {{"agr",1.25},{"con",1.3},{"ind",0.85},{"moraleT",4},{"corruptD",0.12}}, {{"hard",-8},{"reform",10}}},
            {"plan", "Five-Year Plans", "Gosplan sets every target from steel to buttons; forced industrialisation, steel before bread. Lets you set a Five-Year Plan. (1928)", 1926, false, {{"ind",1.9},{"infraD",0.15},{"con",0.75},{"moraleT",-4}}, {{"hard",10},{"mil",4},{"reform",-3}}},
            {"sovnarkhoz", "Sovnarkhoz Reform", "The Moscow ministries abolished; 105 regional economic councils run industry instead. Local initiative, and local empire-building. Keeps the Five-Year Plans. (Khrushchev, 1957)", 1953, true, {{"ind",1.55},{"con",0.9},{"natD",0.08},{"corruptD",0.15}}, {{"reform",5},{"hard",-6}}},
            {"kosygin", "Kosygin Reform", "Factories judged by sales and profit, not tonnes; managers keep part of the profit for bonuses and housing. Keeps the Five-Year Plans. (1965)", 1955, true, {{"ind",1.4},{"rev",1.08},{"con",1.1},{"tech",1.15}}, {{"reform",8},{"hard",-4}}},
            {"market", "Perestroika", "The Law on State Enterprise and the Law on Cooperatives: self-financing, freed prices, private cafes and joint ventures with the West. (Gorbachev, 1987-88)", 1970, true, {{"rev",1.18},{"con",1.5},{"tech",1.2},{"corruptD",0.3},{"moraleT",5},{"natD",0.15},{"trade",1.2}}, {{"reform",15},{"hard",-18},{"sec",-5}}},
        }, "The economy"},
        {"agri", "Agriculture", {
            {"private", "Tax in Kind", "Prodnalog: the peasant hands over a fixed share and sells the surplus at the market. Twenty-five million family farms. (1921)", 0, false, {{"agr",1.1},{"rev",0.95}}, {{"hard",-5},{"reform",4}}},
            {"coop", "Voluntary Cooperatives", "Credit and marketing cooperatives, tractor columns for those who join. Bukharin's road: 'Enrich yourselves!' (1925)", 0, false, {{"agr",1.15}}, {{"reform",5}}},
            {"collect", "Forced Collectivisation", "All land into kolkhozes, grain taken by quota, resisters deported. Pays for the factories, at the risk of famine. (The 'Great Break', 1929)", 1926, false, {{"agr",0.7},{"foodX",0.85},{"rev",1.12},{"ind",1.15},{"fearT",10},{"moraleT",-8},{"natD",0.25}}, {{"hard",10},{"sec",5},{"reform",-10}}},
            {"kolkhoz", "Kolkhozes and Private Plots", "The collective farm stays, but every family keeps half a hectare and a cow, and sells what it grows. A third of the country's food on 3% of the land. (1935, 1953)", 1935, false, {{"agr",1.05},{"foodX",1.05},{"moraleT",2}}, {}},
            {"agro", "Agro-industrial Complexes", "Collective farms merged into mechanised farm-factories with their own fertiliser plants, food processing and institutes. (1970s)", 1965, true, {{"agr",1.35},{"foodX",1.05},{"tech",1.05}}, {{"reform",6}}},
            {"contract", "Collective Contract", "Brigades and families lease the land and keep what they grow above the quota. The kolkhoz in all but name is gone. (1983-88)", 1975, true, {{"agr",1.3},{"rev",1.02},{"moraleT",2}}, {{"reform",8},{"hard",-6}}},
        }, "The economy"},
        {"work", "Labour and wages", {
            {"unions", "Trade Unions and Labour Exchanges", "Workers change jobs freely, strikes happen, the unions bargain over wages. The 1922 Labour Code. (1922)", 0, false, {{"ind",0.92},{"moraleT",3}}, {{"reform",3},{"hard",-3}}},
            {"stakhanov", "Piece-rates and Shock Work", "Wages by output, norms raised every year, bonuses and medals for the shock workers who beat them. The end of 'wage-levelling'. (1931-35)", 1929, false, {{"ind",1.12},{"moraleT",-1},{"corruptD",0.05}}, {{"hard",5},{"reform",-2}}},
            {"discipline", "Labour Discipline Decree", "Twenty minutes late is a crime; quitting your job is a crime; the seven-day, eight-hour week. Two million convicted a year. (June 1940)", 1938, false, {{"ind",1.15},{"fearT",6},{"moraleT",-6},{"counterT",2}}, {{"hard",4},{"sec",5},{"reform",-8}}},
            {"code56", "The 1956 Labour Reform", "The 1940 decree repealed: workers may leave with two weeks' notice, a 41-hour week, minimum wages and pensions raised. (1956)", 1953, true, {{"ind",0.98},{"moraleT",4},{"fearT",-2}}, {{"reform",6},{"hard",-3}}},
        }, "The economy"},
        {"alcohol", "Vodka", {
            {"prohib", "Prohibition", "The Tsar's wartime ban on vodka, kept by the Bolsheviks. The villages distil their own samogon. (1914-25)", 0, false, {{"rev",0.9},{"popG",1.02},{"corruptD",0.15},{"moraleT",-2}}, {{"hard",2}}},
            {"monopoly", "State Vodka Monopoly", "Forty-proof vodka back in the state shops. A tenth of all budget revenue, eventually, and a nation of drinkers. (1925)", 1924, false, {{"rev",1.12},{"popG",0.97},{"moraleT",1}}, {{"reform",1}}},
            {"antialc", "Anti-Alcohol Campaign", "Prices doubled, shops cut, vineyards in Crimea and Georgia ploughed up, 'dry' weddings. Men live longer; the budget bleeds and the people seethe. (1985)", 1975, false, {{"rev",0.88},{"popG",1.05},{"moraleT",-5},{"corruptD",0.1}}, {{"hard",3},{"reform",2}}},
        }, "The economy"},
        {"sec", "State security", {
            {"legal", "Revolutionary Legality", "The GPU is folded into the commissariat of the interior and must answer to the procurator, mostly. (1922)", 0, false, {{"fearT",-4},{"corruptD",0.05}}, {{"sec",-6},{"reform",4}}},
            {"vigilant", "Article 58", "'Counter-revolutionary activity' covers anything; OGPU troikas try cases without courts. Informers, files, arrests of the openly hostile. (1926)", 0, false, {{"fearT",8},{"counterT",8},{"moraleT",-2}}, {{"sec",8}}},
            {"terror", "Order No. 00447", "Quotas by region of 'anti-Soviet elements' to be shot or sent to the camps. Nobody is safe, so nobody plots. Nobody thinks, either. (The Great Terror, 1937)", 1930, false, {{"fearT",35},{"counterT",20},{"moraleT",-10},{"tech",0.8},{"army",0.85},{"corruptD",-0.3}}, {{"sec",20},{"hard",5},{"reform",-20},{"mil",-10}}},
            {"rule", "Socialist Legality", "The troikas abolished, the procurators restored, millions rehabilitated. The KGB under the Party's thumb. (1953-56)", 1950, true, {{"fearT",-12},{"moraleT",5},{"corruptD",0.1},{"tech",1.05}}, {{"reform",10},{"sec",-12}}},
            {"prophyl", "Prophylaxis", "The KGB's Fifth Directorate: dissidents are warned, fired, exiled or committed to psychiatric hospitals rather than shot. Quiet and thorough. (Andropov, 1967)", 1960, false, {{"fearT",10},{"counterT",14},{"culT",-4},{"moraleT",-1}}, {{"sec",10},{"reform",-4}}},
        }, "Power"},
        {"labour", "The camps", {
            {"colonies", "Corrective Labour Colonies", "Prisons with workshops, run by the republics. Small and local. (1920s)", 0, false, {}, {}},
            {"gulag", "The Gulag", "The Chief Administration of Camps: millions of prisoners dig canals, fell timber and mine gold at Kolyma. (1930)", 1929, false, {{"infraD",0.3},{"fearT",8},{"moraleT",-3},{"prestigeD",-0.08}}, {{"sec",8},{"reform",-8}}},
            {"amnesty", "Amnesty and Abolition", "Beria's amnesty frees a million; the camp system is wound down and the prisoners go home. (1953-60)", 1950, true, {{"fearT",-6},{"moraleT",3},{"culT",3}}, {{"reform",8},{"sec",-8}}},
        }, "Power"},
        {"nation", "Nationalities", {
            {"koren", "Korenizatsiya", "'Putting down roots': local languages in schools and offices, local cadres in charge. National in form, socialist in content. (1923)", 0, false, {{"natD",-0.15},{"culT",3},{"rev",0.98}}, {{"hard",-3}}},
            {"russify", "Russification", "Russian compulsory in every school; local leaders purged as 'bourgeois nationalists'; Russians settled in the republics. (1938)", 1930, false, {{"natD",0.22},{"rev",1.03}}, {{"hard",6},{"reform",-3}}},
            {"sovereign", "A New Union Treaty", "The republics get their own budgets, their own laws and a real say in Moscow. A Union of sovereign states. (1991, never signed)", 1955, true, {{"natD",-0.4},{"rev",0.95}}, {{"reform",6},{"hard",-10},{"sec",-5}}},
        }, "Power"},
        {"move", "Movement", {
            {"free", "Free Movement", "No internal passports: peasants can leave the village for the city whenever they like. (1922)", 0, false, {{"agr",0.96},{"counterT",-3},{"moraleT",1}}, {{"sec",-3}}},
            {"propiska", "Internal Passports", "Every town-dweller registered to an address; collective farmers get no passport and cannot leave. (December 1932)", 1931, false, {{"agr",1.06},{"counterT",5},{"moraleT",-3},{"fearT",2}}, {{"sec",5},{"reform",-3}}},
            {"passports", "Passports for All", "Collective farmers get passports at last and may move to the towns, with a residence permit. (1974)", 1965, true, {{"moraleT",3},{"agr",0.97},{"culT",1}}, {{"reform",4},{"sec",-3}}},
        }, "Society"},
        {"family", "Family", {
            {"code26", "The Liberal Family Code", "Civil marriage, divorce by postcard, legal abortion, equal rights for women. The most radical family law in the world. (1918-26)", 0, false, {{"popG",0.92},{"culT",3},{"moraleT",1}}, {{"reform",3},{"hard",-2}}},
            {"mother36", "Defence of Mother and Child", "Abortion banned, divorce made costly, medals for mothers of ten. Births up, and back-street deaths with them. (1936, 1944)", 1934, false, {{"popG",1.2},{"moraleT",-3},{"fearT",1}}, {{"hard",4},{"reform",-4}}},
            {"family55", "Abortion Restored, Maternity Leave", "Abortion legal again, paid maternity leave, creches at every factory. (1955-68)", 1953, true, {{"popG",1.03},{"moraleT",2},{"culT",2}}, {{"reform",4}}},
        }, "Society"},
        {"science", "Science", {
            {"academy", "Academic Freedom", "The Academy of Sciences elects its own members and argues with whomever it likes. Pavlov is untouchable. (1920s)", 0, false, {{"tech",1.08}}, {{"hard",-3},{"reform",3}}},
            {"lysenko", "Lysenkoism", "Genetics is a 'bourgeois pseudo-science'. Lysenko's vernalised wheat on every farm; Vavilov dies in prison. (1935, 1948)", 1935, false, {{"tech",0.85},{"agr",0.88},{"prestigeD",-0.03}}, {{"hard",7},{"reform",-6}}},
            {"nauka", "Science-Production Associations", "Research institutes merged with the factories that use their work, with bonuses for innovation. (1968)", 1960, true, {{"tech",1.2},{"rev",1.02}}, {{"reform",6},{"mil",2}}},
        }, "Society"},
        {"culture", "Arts and the press", {
            {"avant", "Proletkult and the Avant-garde", "Constructivists, Futurists, Eisenstein and Mayakovsky; a cinema that stuns the world. (1920s)", 0, false, {{"culT",15},{"moraleT",1}}, {{"hard",-4},{"reform",3}}},
            {"socreal", "Socialist Realism", "One Union of Writers, one method: life as it should be, heroic tractor drivers. (First Congress of Soviet Writers, 1934)", 1930, false, {{"culT",-6},{"moraleT",3},{"prestigeD",0.03}}, {{"hard",6},{"reform",-4}}},
            {"zhdanov", "The Zhdanov Doctrine", "Akhmatova and Zoshchenko expelled, Shostakovich and Prokofiev denounced for 'formalism', Western influence rooted out. (1946)", 1940, false, {{"culT",-12},{"fearT",4},{"moraleT",-1},{"prestigeD",-0.02}}, {{"hard",8},{"reform",-8},{"sec",2}}},
            {"thaw", "The Thaw", "One Day in the Life of Ivan Denisovich printed, jazz tolerated, foreign films and festivals. (1956-64)", 1950, true, {{"culT",12},{"moraleT",4},{"fearT",-5},{"natD",0.05}}, {{"reform",8},{"hard",-6}}},
            {"glasnost", "Glasnost", "An open press, the truth about the past and about Chernobyl, banned books and films released. (1986)", 1970, true, {{"culT",20},{"moraleT",2},{"fearT",-10},{"natD",0.45},{"corruptD",-0.25}}, {{"reform",12},{"hard",-12},{"sec",-10}}},
        }, "Society"},
        {"religion", "Religion", {
            {"tolerate", "Toleration", "Churches, mosques and synagogues left largely alone; the 'Living Church' of renovationist priests encouraged. (1920s)", 0, false, {{"moraleT",2}}, {{"hard",-4}}},
            {"godless", "Militant Atheism", "The League of the Militant Godless: churches closed or blown up, bells melted down, priests arrested. (1925-41, 1958-64)", 0, false, {{"moraleT",-3},{"fearT",3},{"natD",0.1}}, {{"hard",4}}},
            {"managed", "The Concordat", "The Patriarchate restored and seminaries reopened, under the eye of a state council for church affairs. (1943)", 1940, false, {{"moraleT",4},{"natD",-0.05}}, {{"hard",-2}}},
        }, "Society"},
        {"emig", "Emigration", {
            {"open", "Open Frontier", "Anyone with a visa may leave, and two million already have. The Philosophers' Ships carry off those we do not want. (1922)", 0, false, {{"culT",-2},{"tech",0.97},{"moraleT",1},{"counterT",-4}}, {{"sec",-4}}},
            {"closed", "Closed Frontier", "Leaving without permission is treason. The border guards face inwards. (1925, 1934)", 1925, false, {{"counterT",5},{"culT",-1},{"moraleT",-1}}, {{"sec",4}}},
            {"exitvisa", "Exit Visas", "Jews, Germans and Armenians may apply to leave; the 'refuseniks' wait years. The West rewards it with trade. (1971; Jackson-Vanik, 1974)", 1965, true, {{"trade",1.15},{"tensionT",-4},{"tech",0.98},{"culT",-2}}, {{"sec",-5},{"reform",4}}},
        }, "Society"},
        {"foreign", "Foreign doctrine", {
            {"worldrev", "World Revolution", "The Comintern funds communist parties and uprisings everywhere, from Hamburg to Canton. (1919)", 0, false, {{"inflD",1},{"redD",0.35},{"tensionT",15},{"trade",0.6}}, {{"hard",6},{"reform",-4}}},
            {"sioc", "Socialism in One Country", "Build at home first; deal with the capitalists when it pays. (1924)", 0, false, {}, {{"hard",1}}},
            {"popfront", "The Popular Front", "Communists join socialists and liberals against fascism; collective security with Britain and France. (Comintern VII Congress, 1935)", 1932, false, {{"redD",0.15},{"tensionT",-6},{"inflD",0.4},{"trade",1.1}}, {{"reform",4},{"hard",-2}}},
            {"coexist", "Peaceful Coexistence", "Competition, not war: trade, summits, cultural exchange, a race to the stars. (XX Congress, 1956)", 1950, false, {{"tensionT",-10},{"trade",1.3},{"inflD",0.3}}, {{"reform",6},{"mil",-4}}},
            {"doctrine", "The Brezhnev Doctrine", "No country that has turned socialist may ever turn back; the bloc's tanks guarantee it. (1968)", 1950, false, {{"satStab",0.6},{"tensionT",8},{"inflD",0.5}}, {{"hard",6},{"mil",4},{"reform",-6}}},
            {"detente", "Detente", "SALT, the Helsinki Accords, American grain, Pepsi in Moscow. (1972-75)", 1965, false, {{"tensionT",-20},{"trade",1.6},{"army",0.95}}, {{"mil",-10},{"reform",10}}},
            {"newthink", "New Thinking", "'Common human values' over the class struggle; the satellites may go their own way. The 'Sinatra Doctrine'. (Gorbachev, 1987)", 1975, true, {{"tensionT",-30},{"satStab",-0.6},{"trade",1.4},{"inflD",0.2},{"army",0.9}}, {{"reform",12},{"mil",-12},{"hard",-12}}},
        }, "The world"},
        {"mil", "Military doctrine", {
            {"militia", "Frunze's Mixed System", "A small regular army and territorial militia divisions trained near home. Cheap. (1924)", 0, false, {{"army",0.85},{"rev",1.02}}, {{"mil",-6}}},
            {"mass", "Mass Conscript Army", "Two to three years of service for every young man; reserves of millions. (1939 law on universal service)", 0, false, {{"army",1.0},{"moraleT",-1}}, {{"mil",4}}},
            {"deep", "Deep Battle", "Tukhachevsky's doctrine: tanks, aircraft and paratroops strike deep behind the front. (Field Regulations, 1936)", 1930, false, {{"army",1.2}}, {{"mil",8}}, [] { return G.st["tech"] >= 20; }, "Technology 20"},
            {"deter", "Nuclear Deterrence", "The Strategic Rocket Forces; fewer divisions, more warheads. (Sokolovsky, 1962)", 1950, false, {{"army",1.1},{"tensionT",5},{"rev",1.02}}, {{"mil",4}}, [] { return G.st["nuclear"] >= 1; }, "The atomic bomb"},
            {"suffic", "Reasonable Sufficiency", "Cut the forces to what defence needs; half a million men demobilised. (1987-88)", 1975, true, {{"army",0.85},{"rev",1.05},{"tensionT",-8}}, {{"mil",-12},{"reform",6}}},
        }, "The world"},
    };
    START_LAWS = {{"econ","nep"},{"agri","private"},{"work","unions"},{"alcohol","prohib"},{"sec","vigilant"},{"labour","colonies"},{"nation","koren"},
                  {"move","free"},{"family","code26"},{"science","academy"},{"culture","avant"},{"religion","godless"},{"emig","open"},{"foreign","worldrev"},{"mil","mass"}};

    // Campaigns: real Soviet drives, each run for a set number of quarters. per: every quarter; done: when it ends.
    CAMPAIGNS = {
        {"likbez", "Likbez: the War on Illiteracy", 1922, 1940, "Evening schools in every village, teachers sent to the steppe and the taiga: every citizen from 8 to 50 must learn to read. (1919-39)",
         2, 6, 12, {{"tech",0.35},{"culture",0.4}}, {{"tech",3},{"morale",2},{"prestige",2}}, {{"reform",4}}},
        {"shakhty", "The Shakhty Trial", 1926, 1934, "A show trial of 'bourgeois specialists' accused of wrecking the Donbass mines. The engineers learn fear; the workers learn whom to blame. (1928)",
         1, 0, 1, {}, {{"fear",6},{"tech",-3},{"morale",2}}, {{"hard",5},{"sec",5},{"reform",-6}}},
        {"culturalrev", "The Cultural Revolution", 1926, 1934, "Young proletarian militants storm the universities, theatres and academies; the old specialists are driven out. (1928-31)",
         1, 0, 6, {{"culture",-0.5},{"tech",-0.3},{"morale",0.3}}, {}, {{"hard",5},{"reform",-5}}},
        {"dekulak", "Liquidation of the Kulaks", 1929, 1935, "Two million 'kulaks' deported to Siberia and Kazakhstan; their land, cattle and houses go to the collective farms. (1930-31)",
         2, 0, 6, {{"agri",-1.2},{"fear",2},{"pop",-0.25},{"rub",2}}, {{"corrupt",-3}}, {{"hard",6},{"sec",6},{"reform",-8}}, [] { return G.laws["agri"] == "collect"; }, "Forced Collectivisation"},
        {"hermitage", "Sell the Hermitage Treasures", 1928, 1936, "Rembrandts, Titians and Raphaels quietly sold to Andrew Mellon and Calouste Gulbenkian, for tractors. (1929-34)",
         1, 0, 1, {}, {{"hard",4},{"culture",-5},{"prestige",-3}}, {{"hard",-2}}},
        {"torgsin", "Torgsin: Gold for Bread", 1930, 1937, "Special shops where citizens trade their grandmothers' gold and silver for flour, sugar and boots. Hard currency for the Plan. (1931-36)",
         1, 0, 8, {{"hard",0.35},{"morale",-0.3}}, {}, {{"reform",2}}},
        {"stakh", "The Stakhanovite Movement", 1935, 1956, "Aleksei Stakhanov cuts 102 tonnes of coal in a shift, fourteen times the norm. Every factory must find its own heroes, and raise everyone else's norms. (1935)",
         1, 3, 8, {{"industry",0.5},{"morale",-0.2},{"prestige",0.2}}, {{"industry",2}}, {{"hard",4}}},
        {"deport", "Deportation of the Peoples", 1937, 1953, "Whole nations accused of treason - Chechens, Crimean Tatars, Volga Germans, Kalmyks - loaded into cattle wagons for Kazakhstan. (1941-44)",
         2, 0, 4, {{"pop",-0.15},{"fear",2}}, {{"nat.ssr",-10},{"griev.ssr",12},{"griev.KAZ",8},{"griev.LIT",15},{"griev.LAT",15},{"griev.EST",15},{"prestige",-3}}, {{"sec",8},{"reform",-10}}},
        {"cosmo", "Against Rootless Cosmopolitans", 1946, 1954, "Jewish writers, doctors and scientists purged as agents of the West; the Jewish Anti-Fascist Committee shot. (1948-53)",
         1, 0, 6, {{"culture",-0.6},{"tech",-0.25},{"fear",1}}, {}, {{"hard",5},{"sec",5},{"reform",-6}}},
        {"peace", "The Stockholm Peace Appeal", 1949, 1962, "Three hundred million signatures to ban the atomic bomb, gathered by the World Peace Council. (1950)",
         1, 2, 6, {{"tension",-0.8},{"inf",0.4}}, {{"prestige",3}}, {{"reform",3},{"mil",-2}}},
        {"corn", "The Corn Campaign", 1953, 1966, "Maize from the Black Sea to the Arctic Circle; the First Secretary has seen it grow in Iowa. It does well in the south. (1955-62)",
         1, 4, 8, {{"agri",0.45}}, {{"agri",-2},{"prestige",-1}}, {{"reform",2}}},
        {"komsomol", "Komsomol Shock Construction", 1956, 1991, "Young volunteers to the great sites of the North and the East: dams, railways, oil towns in the taiga.",
         1, 6, 8, {{"infra",0.4},{"morale",0.15}}, {}, {{"hard",2}}},
        {"chemistry", "Big Chemistry", 1958, 1976, "Fertilisers, plastics, synthetic fibres: 'Communism is Soviet power, plus electrification, plus the chemicalisation of the whole country.' (1958)",
         1, 10, 10, {{"agri",0.3},{"industry",0.3},{"consumer",0.3}}, {}, {{"reform",3}}},
        {"parasite", "The Anti-Parasite Law", 1960, 1991, "Anyone without a job is a 'social parasite' who can be exiled to the north; the poet Brodsky gets five years. (1961)",
         1, 0, 4, {{"industry",0.25},{"fear",1},{"culture",-0.5}}, {}, {{"hard",3},{"sec",3},{"reform",-3}}},
        {"foodprog", "The Food Programme", 1978, 1991, "Billions for the farms, roads and storehouses, so that the Union stops buying American grain. (1982)",
         1, 25, 12, {{"agri",0.5},{"food",0.3}}, {}, {{"hard",2}}},
        {"cotton", "The Cotton Affair", 1975, 1991, "Investigate the Uzbek party's billions of rubles for cotton that was never grown. Thousands arrested; the republics bristle. (1983-89)",
         2, 0, 4, {{"corrupt",-1.5}}, {{"nat.UZB",15},{"nat.ssr",3}}, {{"sec",6},{"reform",3},{"hard",-4}}},
        {"discipline", "Andropov's Discipline Drive", 1975, 1991, "Police raid cinemas, bathhouses and shops in working hours to catch truants; ministers sacked for theft. (1983)",
         1, 0, 4, {{"industry",0.3},{"corrupt",-0.8},{"morale",-0.4},{"fear",1}}, {}, {{"sec",4},{"hard",2},{"reform",-2}}},
        {"uskor", "Uskoreniye: Acceleration", 1975, 1991, "Rebuild the machine-tool industry and grow four per cent a year, by investment and exhortation. (1985)",
         2, 20, 8, {{"industry",0.5},{"tech",0.3},{"corrupt",0.2}}, {}, {{"reform",6},{"hard",2}}},
    };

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

    // pieces: of the real map (mapdata.h). b bloc, g government, pop millions (1922), e economic weight, p military power,
    // r relations with us, red strength of the communists, nat nationalism (-1: none), hidden (appears later), core, ca (Central Asia)
    COUNTRIES = {
        {"RUS","Russia","RSFSR","RUS","ussr","communist",92,60,0,0,0,-1,0,1,0},
        {"UKR","Ukraine","","UKR","ussr","communist",26,18,0,0,0,35,0,0,0},
        {"BLR","Byelorussia","","BLR","ussr","communist",4.5,3,0,0,0,20,0,0,0},
        {"GEO","Georgia","","GEO","ussr","communist",2.5,2,0,0,0,45,0,0,0},
        {"ARM","Armenia","","ARM","ussr","communist",1,1,0,0,0,30,0,0,0},
        {"AZE","Azerbaijan","","AZE","ussr","communist",2.2,3,0,0,0,35,0,0,0},
        {"KAZ","Kazakhstan","","KAZ","ussr","communist",6,3,0,0,0,30,0,0,1},
        {"UZB","Uzbekistan","","UZB","ussr","communist",4.5,2,0,0,0,35,0,0,1},
        {"TKM","Turkmenistan","","TKM","ussr","communist",1,0.5,0,0,0,30,0,0,1},
        {"KGZ","Kirghizia","","KGZ","ussr","communist",1,0.5,0,0,0,25,0,0,1},
        {"TJK","Tajikistan","","TJK","ussr","communist",1,0.5,0,0,0,30,0,0,1},
        // Europe
        {"EST","Estonia","","EST","neutral","democracy",1.1,0.8,3,0,15,-1,0,0,0},
        {"LAT","Latvia","","LAT","neutral","democracy",1.8,1.2,3,0,15,-1,0,0,0},
        {"LIT","Lithuania","","LIT","neutral","democracy",2.2,1,3,5,10,-1,0,0,0},
        {"FIN","Finland","","FIN","neutral","democracy",3.4,1.5,7,-15,12,-1,0,0,0},
        {"POL","Poland","","POL","neutral","democracy",27,5,20,-35,10,-1,0,0,0},
        {"ROM","Romania","with Bessarabia","ROM MDA","neutral","monarchy",17,3,12,-30,6,-1,0,0,0},
        {"GER","Germany","Weimar Republic","GER GDR","neutral","democracy",62,18,15,15,25,-1,0,0,0},
        {"GDR","East Germany","","","neutral","communist",17,6,5,40,50,-1,1,0,0},
        {"UK","Britain","","UK CYP","west","democracy",44,20,45,-20,5,-1,0,0,0},
        {"IRL","Ireland","Free State","IRL","neutral","democracy",3,0.8,1,0,3,-1,0,0,0},
        {"FRA","France","","FRA","west","democracy",39,15,45,-30,12,-1,0,0,0},
        {"BEL","Belgium","","BEL","neutral","monarchy",8,4,5,-15,6,-1,0,0,0},
        {"NLD","Netherlands","","NLD","neutral","monarchy",7,4,4,-10,5,-1,0,0,0},
        {"CHE","Switzerland","","CHE","neutral","democracy",4,3,3,0,4,-1,0,0,0},
        {"ESP","Spain","","ESP WSH","neutral","monarchy",22,4,10,-10,10,-1,0,0,0},
        {"POR","Portugal","","POR","neutral","democracy",6,1,3,-10,6,-1,0,0,0},
        {"ITA","Italy","","ITA","neutral","monarchy",38,8,20,0,15,-1,0,0,0},
        {"NOR","Norway","","NOR","neutral","democracy",2.7,1.5,3,10,8,-1,0,0,0},
        {"SWE","Sweden","","SWE","neutral","democracy",6,3,6,5,6,-1,0,0,0},
        {"DEN","Denmark","with Iceland and Greenland","DEN GRL ISL","neutral","democracy",3.4,1.5,2,5,4,-1,0,0,0},
        {"AUT","Austria","","AUT","neutral","democracy",6.5,2,3,5,10,-1,0,0,0},
        {"CZE","Czechoslovakia","","CZE","neutral","democracy",14,5,12,5,15,-1,0,0,0},
        {"HUN","Hungary","","HUN","neutral","monarchy",8,2,6,-25,8,-1,0,0,0},
        {"YUG","Yugoslavia","","YUG","neutral","monarchy",12,2,10,0,10,-1,0,0,0},
        {"BUL","Bulgaria","","BUL","neutral","monarchy",5,1,6,5,20,-1,0,0,0},
        {"ALB","Albania","","ALB","neutral","monarchy",1,0.2,2,0,4,-1,0,0,0},
        {"GRC","Greece","","GRC","neutral","monarchy",6,1,6,0,10,-1,0,0,0},
        // Asia
        {"MNG","Mongolia","","MNG","ally","communist",0.7,0.2,2,60,70,-1,0,0,0},
        {"TUR","Turkey","","TUR","neutral","democracy",13,2,14,25,6,-1,0,0,0},
        {"IRN","Persia","","IRN","neutral","monarchy",11,2,6,5,8,-1,0,0,0},
        {"AFG","Afghanistan","","AFG","neutral","monarchy",7,0.5,5,25,2,-1,0,0,0},
        {"CHN","China","","CHN","neutral","military",450,9,15,10,15,-1,0,0,0},
        {"JPN","Japan","with Formosa","JPN TWN","neutral","monarchy",57,10,35,-30,4,-1,0,0,0},
        {"KOR","Korea","under Japan","KOR PRK","neutral","colony",17,1.5,0,0,10,-1,0,0,0},
        {"PRK","North Korea","","","ally","communist",9,1,15,60,80,-1,1,0,0},
        {"IND","India","British Raj","IND PAK BGD MMR LKA","west","colony",300,8,10,-10,4,-1,0,0,0},
        {"PAK","Pakistan","","","neutral","military",0,1,6,0,3,-1,1,0,0},
        {"BUR","Burma","","","neutral","democracy",0,0.5,2,0,15,-1,1,0,0},
        {"VNM","Indochina","French","VNM NVN LAO KHM","west","colony",18,1,3,-10,8,-1,0,0,0},
        {"NVN","North Vietnam","","","ally","communist",16,0.8,15,60,85,-1,1,0,0},
        {"LAO","Laos","","","neutral","monarchy",0,0.1,1,0,20,-1,1,0,0},
        {"KHM","Cambodia","","","neutral","monarchy",0,0.2,1,0,15,-1,1,0,0},
        {"THA","Siam","","THA","neutral","monarchy",10,1,4,0,3,-1,0,0,0},
        {"MYS","Malaya","British","MYS","west","colony",4,1,1,-10,6,-1,0,0,0},
        {"IDN","Indonesia","Dutch","IDN","west","colony",50,3,3,-10,10,-1,0,0,0},
        {"PHL","Philippines","American","PHL","west","colony",11,1,1,-10,5,-1,0,0,0},
        // the Middle East and Africa
        {"EGY","Egypt","","EGY","west","monarchy",14,2,6,-5,4,-1,0,0,0},
        {"SYR","Syria","French","SYR","west","colony",2,0.4,1,-5,4,-1,0,0,0},
        {"IRQ","Iraq","British","IRQ","west","colony",3,0.6,2,-5,4,-1,0,0,0},
        {"PAL","Palestine","British mandate","PAL","west","colony",1.5,0.3,1,-5,4,-1,0,0,0},
        {"ARB","Arabia","","ARB","neutral","monarchy",6,0.4,3,0,1,-1,0,0,0},
        {"ETH","Ethiopia","","ETH","neutral","monarchy",10,0.5,4,5,2,-1,0,0,0},
        {"MAR","Morocco","French","MAR","west","colony",5,0.6,1,-10,3,-1,0,0,0},
        {"ALG","Algeria","French","ALG","west","colony",6,1,1,-10,5,-1,0,0,0},
        {"TUN","Tunisia","French","TUN","west","colony",2,0.3,1,-10,4,-1,0,0,0},
        {"LBY","Libya","Italian","LBY","neutral","colony",0.8,0.1,1,-5,1,-1,0,0,0},
        {"SDN","Sudan","Anglo-Egyptian","SDN","west","colony",6,0.4,1,-5,2,-1,0,0,0},
        {"BWA","British West Africa","Nigeria and the Gold Coast","NGA GHA","west","colony",24,1.4,1,-5,3,-1,0,0,0},
        {"FWA","French West Africa","","FWA","west","colony",13,0.8,1,-5,3,-1,0,0,0},
        {"FEA","French Equatorial Africa","","FEA","west","colony",6,0.3,1,-5,2,-1,0,0,0},
        {"COD","Congo","Belgian","COD","neutral","colony",11,0.8,1,-5,2,-1,0,0,0},
        {"KEN","British East Africa","Kenya, Uganda, Tanganyika","KEN","west","colony",12,0.6,1,-5,3,-1,0,0,0},
        {"ANG","Angola","Portuguese","ANG","neutral","colony",3,0.4,1,-10,3,-1,0,0,0},
        {"MOZ","Mozambique","Portuguese","MOZ","neutral","colony",4,0.4,1,-10,3,-1,0,0,0},
        {"RHO","Rhodesia","British","RHO","west","colony",4,0.6,1,-10,3,-1,0,0,0},
        {"ZAF","South Africa","","ZAF","west","democracy",8,3,3,-15,5,-1,0,0,0},
        {"MDG","Madagascar","French","MDG","west","colony",3.5,0.3,1,-5,4,-1,0,0,0},
        // the Americas and Oceania
        {"USA","United States","","USA","west","democracy",110,45,30,-40,2,-1,0,0,0},
        {"CAN","Canada","","CAN","west","democracy",9,6,5,-15,3,-1,0,0,0},
        {"MEX","Mexico","","MEX","neutral","democracy",15,3,5,15,10,-1,0,0,0},
        {"CUB","Cuba","","CUB","west","democracy",3.3,0.8,2,-10,6,-1,0,0,0},
        {"GTM","Guatemala","","GTM","neutral","military",1.5,0.2,1,-5,6,-1,0,0,0},
        {"NIC","Nicaragua","","NIC","west","military",0.6,0.2,1,-10,5,-1,0,0,0},
        {"COL","Colombia","","COL","neutral","democracy",6.5,1,2,0,5,-1,0,0,0},
        {"VEN","Venezuela","","VEN","neutral","military",2.8,1,2,0,4,-1,0,0,0},
        {"PER","Peru","","PER","neutral","democracy",5.5,1,2,0,6,-1,0,0,0},
        {"BRA","Brazil","","BRA","neutral","democracy",30,4,6,-5,5,-1,0,0,0},
        {"ARG","Argentina","","ARG","neutral","democracy",9,5,5,0,6,-1,0,0,0},
        {"CHL","Chile","","CHL","neutral","democracy",3.8,1.2,3,0,12,-1,0,0,0},
        {"AUS","Australia","with New Guinea","AUS PNG","west","democracy",5.5,5,4,-15,4,-1,0,0,0},
        {"NZL","New Zealand","","NZL","west","democracy",1.3,1.5,1,-10,3,-1,0,0,0},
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
