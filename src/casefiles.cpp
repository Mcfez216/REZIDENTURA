// casefiles.cpp - the training files' content. Everything in them is invented; the methods are those the game uses.
#include "casefiles.h"

const std::vector<CaseFile>& caseFiles() {
    static const std::vector<CaseFile> F = {
        // ------------------------------------------------------------------------------------------------ 1
        {"No. 1", "The grey Cortina", "Surveillance and detection routes",
         "Captain Belov walked a detection route on Tuesday evening before a meeting with agent FORD. His notes are below, with the "
         "route as planned. Decide whether he was followed, and what he should have done.",
         {{"Belov's notes",
           "TUESDAY, 18.05\n\n"
           "18.05  Left the Embassy on foot. Bus 52 to Notting Hill Gate.\n"
           "18.20  Bookshop, Pembridge Road. Twelve minutes inside. A woman in a green coat looks at the same shelf, leaves before me.\n"
           "18.40  Walked north. Grey Ford Cortina parked at the corner of Ledbury Road, driver reading a paper.\n"
           "18.55  Cafe, Westbourne Grove. Tea. A man with a briefcase at the next table, leaves at 19.05.\n"
           "19.15  Turned back on myself into Chepstow Villas (a dead end for cars). Nobody behind on foot.\n"
           "19.30  Porchester Road: the grey Cortina again, moving, same driver, now with a passenger.\n"
           "19.40  Underground at Royal Oak. Changed twice.\n"
           "20.05  Arrived at the meeting site (the pub, Kilburn). FORD there. Meeting held, 40 minutes."},
          {"The route as planned",
           "PREPARED ROUTE 'GARDENS'  (cased three times; last walked 11 days ago)\n\n"
           "  1. Bookshop, Pembridge Road: a stop, to see who waits outside\n"
           "  2. Ledbury Road, on foot\n"
           "  3. Westbourne Grove, the cafe: a stop\n"
           "  4. Chepstow Villas: the turn-back, where a follower on foot must show himself\n"
           "  5. Porchester Road, then the Underground at Royal Oak\n\n"
           "Points 1 to 3 are where a natural walker might be. A car seen at two points that are a mile apart and that make no sense "
           "as one journey is the sign to look for."}},
         {{"Was Belov followed?",
           {"No: nobody followed him on foot after the turn-back",
            "Probably not: the woman and the man in the cafe were coincidences",
            "Yes: the same car turned up at two points no ordinary journey links, and had picked up a passenger"},
           2,
           "The woman and the man in the cafe prove nothing: people buy books and drink tea. But a car parked at one corner at 18.40 and moving "
           "a mile away at 19.30, with a second person aboard, is the classic sign of a team working in relays: the passenger is a foot "
           "man being collected after the turn-back showed nobody could follow on foot."},
          {"What should he have done at 19.30?",
           {"Gone to the meeting anyway: he changed trains twice afterwards",
            "Aborted: gone home by an ordinary route, and let FORD go to the fall-back meeting",
            "Turned round and confronted the driver"},
           1,
           "Changing trains loses a careless team, not a good one, and taking surveillance to an agent is the worst thing an officer can do. "
           "The fall-back exists for this. Never let them see that you have seen them: a confrontation tells them you are trained, and the next team will be better."},
          {"The route was walked 11 days ago. What does that mean for next time?",
           {"Nothing: a route that works should be used again",
            "It is wearing out: walked often, the watchers learn where you turn, and a turn-back that is expected proves nothing",
            "It should be walked every day so that it looks natural"},
           1,
           "A prepared route wears with use. In the game each route has an exposure: when it is high they know where you will turn. Rotate routes, case new ones, retire the worn."}},
         "Seeing surveillance is a matter of patterns, not faces. One coincidence is nothing; the same car twice at points that make no sense together is everything.",
         "At the desk: the Surveillance screen (your pattern, the plates you know), and an SDR in the block before every act. Station management can retire worn routes for you."},

        // ------------------------------------------------------------------------------------------------ 2
        {"No. 2", "A letter through the door", "Walk-ins and dangles",
         "A letter was pushed through the Embassy's letterbox on Saturday night. Read it with the trace Centre sent back on Thursday, and decide what it is.",
         {{"The letter",
           "Sirs,\n\nI work in the Ministry of Defence, Procurement Executive, Room 412. I can bring you the monthly summaries of "
           "the Chieftain tank programme, and the names of the officers who sit on its board.\n\n"
           "I need £2,000 now. I will come to the Embassy's consular entrance on Monday at 11.00 with the first summary. "
           "Have someone meet me. Ask for Mr Harris.\n\n- A friend"},
          {"Centre's trace",
           "TRACE: 'HARRIS', MoD PROCUREMENT EXECUTIVE\n\n"
           "  Room 412 exists and houses a typing pool, not the armour directorate.\n"
           "  The Chieftain summaries he offers were published in part in a parliamentary answer in March.\n"
           "  No officer named Harris appears in the Civil Service list for the Executive.\n"
           "  A similar letter, offering naval summaries, came to the Polish Embassy in February. The man who came was\n"
           "  photographed entering it; two Polish diplomats were expelled in April."},
          {"The Rezident's note",
           "I want an answer by Monday morning. If he is real he is worth a great deal. If he is not, the consular entrance is the most "
           "watched door in London. - R."}},
         {{"What is the letter most likely to be?",
           {"A genuine volunteer who is nervous and exaggerates",
            "A dangle: a man sent by the other side to see who comes to meet him, and to catch him in the act",
            "A fabricator who wants money for nothing"},
           1,
           "Everything points one way: a room that does not do what he says, material already half public, a name that does not exist, "
           "and the same approach tried on the Poles, which ended in expulsions. A fabricator would not choose the most watched door in London."},
          {"What should the station do on Monday?",
           {"Send the youngest officer to meet him at the consular entrance",
            "Pay the £2,000 and ask for the summary by post",
            "Nobody meets him. If he is real he will find another way; meanwhile nothing has been given away"},
           2,
           "Not meeting a dangle costs nothing. Meeting one costs an officer. A real volunteer who is turned away at the door almost always tries again, more carefully."},
          {"In the game, which of these is the best first step with any walk-in?",
           {"Ask Centre for a trace before anything else", "Pitch him at once, before he changes his mind", "Pay him for his first delivery"},
           0,
           "A trace (Contacts, the contact's file) costs a few days and shows most dangles. Verification of a recruited agent (control questions) is the second net."}},
         "The more a volunteer offers and the more he insists on a place and a time, the more likely he is to be bait.",
         "At the desk: Contacts (Request trace; Ask Centre to verify him) and the walk-in letters in the Centre cables."},

        // ------------------------------------------------------------------------------------------------ 3
        {"No. 3", "The agent who got better", "Controlled agents and verification",
         "Two agents, SOKOL and TENOR, have been run for two years. Centre has put its control questions to both. Read the files and decide which, if either, is controlled.",
         {{"SOKOL",
           "Clerk, a defence electronics firm. Run for 26 months.\n\n"
           "Meetings: punctual. Nervous at first; still nervous. Asks every time whether his family is safe.\n"
           "Production: steady, uneven quality. Sometimes nothing for a month (no access).\n"
           "Money: complains about it. Asked twice for more.\n"
           "Control questions (3): two answered correctly; one: 'I do not know, it is not my department.' (Centre: plausible.)"},
          {"TENOR",
           "Engineer, the same firm, another site. Run for 24 months.\n\n"
           "Meetings: punctual. Very nervous in the first year. Since March, calm, even cheerful.\n"
           "Production: since March, twice as much, all of it clean, typed, complete. Never a month without.\n"
           "Money: has stopped asking.\n"
           "Control questions (3): all three answered, fluently. Centre: one of the three answers is wrong in a detail Centre knows and he should know."}},
         {{"Which agent is the more likely to be controlled?",
           {"SOKOL: he is nervous and complains", "TENOR: he changed in March, and his production became better and smoother", "Neither: both answered most questions"},
           1,
           "A controlled agent is often calmer: he no longer carries the risk alone. His material improves because someone is preparing it. He stops asking for money because he has another paymaster. And a fluent wrong answer is worse than an honest 'I do not know'."},
          {"What is the most useful next step?",
           {"Terminate both at once", "Terminate TENOR, or propose to Centre to play him back; keep running SOKOL", "Give TENOR a bonus to test his loyalty"},
           1,
           "Playing a controlled agent back (feeding him chicken feed) can tell you what the other side knows, but it takes time and Centre's agreement. Cutting him off is the safe choice. SOKOL shows the marks of an honest, frightened man."},
          {"What did TENOR's change in March most likely mark?",
           {"A promotion", "The month he was caught, and agreed to work for the other side", "A new girlfriend"},
           1,
           "Look for the date when an agent changes. In the game the agent's file notes changes in manner and production; the instructor's exercise 9 on the course is this case."}},
         "The agent to worry about is the one who suddenly stops being a problem.",
         "At the desk: Contacts, More actions ('Ask Centre to verify him', 'Propose to play him back', 'Terminate contact')."},

        // ------------------------------------------------------------------------------------------------ 4
        {"No. 4", "The gardener", "Dead drops and site exposure",
         "Dead drop DUB (a loose brick in a cemetery wall) has been used eight times in five months. The last two services are logged below.",
         {{"The drop log",
           "DUB - cemetery wall, north side\n\n"
           "  12 Mar  loaded by the agent (signal: chalk mark seen 11 Mar). Unloaded by you 13 Mar. Container as left.\n"
           "  02 Apr  loaded. Unloaded 03 Apr. A gardener working by the gate. Container as left.\n"
           "  19 Apr  loaded. Unloaded 20 Apr. The same gardener, closer, on a Sunday.\n"
           "          Container in the hole, but turned the other way round.\n"
           "  Next service planned: 08 May."},
          {"The Surveillance screen",
           "SITE DUB:  used 8 times.  Exposure: high (estimated 55).\n"
           "Last walked past at a distance: 2 May. Nothing seen.\n"
           "Line KR weekly assessment: surveillance on you rising since mid-April."}},
         {{"What does the container turned the other way round mean?",
           {"The agent was careless", "Most likely someone lifted it, looked, photographed and put it back: the drop is known", "The brick shifted in the rain"},
           1,
           "Agents are taught to place a container one way. A container turned round, the same 'gardener' on a Sunday, and rising surveillance: three signs together. Assume the drop is staked out."},
          {"What should be done about the service on 8 May?",
           {"Service it, but with a long detection route first", "Do not go near it. Signal the agent to stop using DUB and move him to another drop", "Send a colleague instead"},
           1,
           "A staked-out drop is a trap whoever services it. Retire the site, warn the agent by his signal, and set up a new drop by casing a new site."},
          {"Why did eight uses in five months matter?",
           {"It did not", "Every use raises a site's exposure: a drop used too often is learned by the watchers", "Drops wear out physically"},
           1,
           "In the game each site has an exposure that rises with use and falls slowly with rest. Rotate drops; keep a reserve site cased."}},
         "A site is a habit, and the other side studies habits.",
         "At the desk: Sites (exposure, retire), the Surveillance screen, and the agent's comms plan in his file."},

        // ------------------------------------------------------------------------------------------------ 5
        {"No. 5", "The ledger", "Station management: the grant, the lines, the projects",
         "It is 1 November 1976. You are the Rezident. The month's development grant has arrived. Read the station's position and decide how to split it.",
         {{"The position",
           "DEVELOPMENT GRANT for November: 900 roubles.\n\n"
           "  Surveillance on the station: high, and rising for six weeks (two officers have aborted meetings).\n"
           "  Technical project in hand: intercept of the watchers' car radios. 85% paid for.\n"
           "  Operational funds in the safe: 1,400 roubles (agents' pay for three months).\n"
           "  Cover: good. Paperwork: up to date.\n"
           "  Last month's split: Technical 30%, Representation 30%, Counter-surveillance 10%, Training 10%, Reserve 20%."},
          {"How the lines work",
           "Each line builds up with money and wears down by a quarter each month it is starved; the first money in a line buys the "
           "most. A technical project gives nothing until it is finished, and then gives it for the rest of the posting.\n\n"
           "  Technical: pays for the project in hand.\n"
           "  Representation: functions, contacts, cover.\n"
           "  Counter-surveillance: seeing the teams, and losing them.\n"
           "  Training: officers' tradecraft, month by month.\n"
           "  Reserve: money into the safe."}},
         {{"With surveillance rising, which line should grow this month?",
           {"Representation: more functions", "Counter-surveillance", "Reserve"},
           1,
           "With teams out more and meetings aborted, the line that pays now is counter-surveillance: it lets your officers see the teams and sometimes lose them before an act."},
          {"The radio intercept project is 85% paid for. What should the technical line get?",
           {"Nothing: switch everything to counter-surveillance", "Enough to finish it this month: it gives +8 points of seeing watchers for good",
            "Everything: 100% technical"},
           1,
           "A project that is almost finished is the best buy in the ledger: a little money and its effect is permanent, and it is exactly the effect the station needs. Starving it wastes what was paid."},
          {"There is three months' pay in the safe. Should the reserve keep 20%?",
           {"Yes, always", "No: the safe is full enough; that money does more in the other lines this month", "Raise it to 50% in case"},
           1,
           "Money in the safe does nothing until it is spent. The reserve is for a station short of funds; this one is not."}},
         "Spend where the station hurts now, finish what is nearly finished, and do not hoard.",
         "At the desk: Station > Station management. Untick 'Your deputy splits the grant' to set the lines yourself."},

        // ------------------------------------------------------------------------------------------------ 6
        {"No. 6", "Thursday's queue", "The cipher room and the pouch",
         "It is Wednesday evening. The cipher room's allotment is 400 groups a day. These cables are waiting. Thursday is pouch day.",
         {{"The queue",
           "OUTGOING, in the order written:\n\n"
           "  1. Monthly accounts                                   380 groups\n"
           "  2. Report of a meeting with FORD (routine)            150 groups\n"
           "  3. FLASH: agent TENOR reports his arrest is imminent  60 groups\n"
           "  4. Request for film and two containers                 40 groups\n\n"
           "Anything not sent tonight is held over to tomorrow. Material (film, documents) goes by the diplomatic pouch on Thursday night\n"
           "and is in Moscow on Monday."}},
         {{"Which cable must go tonight whatever happens?",
           {"The monthly accounts: they were written first", "The flash about TENOR", "The request for stores"},
           1,
           "A flash is urgent by definition: an agent in danger needs Centre's decision tonight (exfiltration, or orders to lie low)."},
          {"If the cables go in the order written, what happens?",
           {"All four go tonight", "The accounts take 380 of the 400 groups and the flash is held over to tomorrow", "Only the flash goes"},
           1,
           "380 groups of accounts and the 150-group report will not fit together; in written order the flash waits a day. Order the queue by urgency, not by when it was written. Long routine reports can wait."},
          {"Where should the report of the FORD meeting go if the groups are short?",
           {"In the pouch on Thursday", "Nowhere: delete it", "Split it into four cables"},
           0,
           "Long routine reporting goes by pouch: slower, but it costs no cipher groups."}},
         "Groups are the station's voice to Moscow; spend them on what cannot wait.",
         "At the desk: Centre (the cipher queue, and 'Encipher a cable yourself'), and the Accounts."},

        // ------------------------------------------------------------------------------------------------ 7
        {"No. 7", "Two reports", "Writing up material: rating the source and the information",
         "Two items arrived this week. Centre grades your judgement as well as the material. Rate them as you would in the write-up.",
         {{"Item 1",
           "Source: FORD, defence correspondent, run three years. His material has been accurate every time it could be checked.\n\n"
           "Content: he heard at a lunch, from a junior minister's private secretary, that the government will cut the order for a new "
           "frigate class from eight to six. He did not see any paper. Nobody else has reported it."},
          {"Item 2",
           "Source: a new contact, met twice, not yet traced.\n\n"
           "Content: a photocopy of a Ministry circular on the frigate order, eight ships, dated last month, with the right registry "
           "markings. The same circular reached Centre last month from another station."},
          {"The scale",
           "SOURCE:  A reliable . B usually reliable . C fairly reliable . D not usually reliable . F cannot be judged\n"
           "INFORMATION:  1 confirmed . 2 probably true . 3 possibly true . 4 doubtful . 6 cannot be judged"}},
         {{"How should FORD's frigate report be rated?",
           {"A1", "B3: a reliable source passing on hearsay that nothing confirms", "F6"},
           1,
           "The source is good (A or B) but he saw nothing; the information is second-hand and unconfirmed. Rating it A1 says more than you know, and Centre marks that down."},
          {"How should the circular from the new contact be rated?",
           {"F1: the source cannot be judged yet, but the document is confirmed by another station", "A1", "D4"},
           0,
           "Source and information are rated separately. An untraced contact cannot be judged; a document confirmed independently is 1. Note also: a contact who brings what Centre already has may be testing you."},
          {"Item 1 and item 2 disagree (six ships or eight). What should the write-up say?",
           {"Leave item 1 out", "Send both, each rated as it is, and point out that the circular is a month older than the lunch",
            "Rate item 1 down to make them agree"},
           1,
           "Disagreement is information: the order may have been cut since the circular. Honest ratings let Centre see that; doctored ones hide it."}},
         "Rate what you know, not what you hope. Centre trusts an officer whose B3s turn out to be B3s.",
         "At the desk: Material (write up each item: the source's reliability and the information's credibility)."},

        // ------------------------------------------------------------------------------------------------ 8
        {"No. 8", "The colleague", "A traitor in the station, and the marked card",
         "Three operations have gone wrong in four months. The Rezident has asked you, quietly, to look at who knew what.",
         {{"What went wrong",
           "  February:  agent LIRA arrested two days after her first meeting with a new handler.\n"
           "  March:     dead drop DUB found staked out (see file No. 4).\n"
           "  May:       a recruitment approach to an engineer: the engineer had been warned off the day before."},
          {"Who knew",
           "                     LIRA (Feb)   DUB (Mar)   engineer (May)\n"
           "  Major Orlov          yes          no          yes\n"
           "  Captain Belov        yes          yes         yes\n"
           "  Captain Kuzin        no           yes         yes\n"
           "  the Rezident         yes          yes         yes"},
          {"Notes",
           "Belov drinks more than he did. Orlov has a new car he says his father-in-law paid for. Kuzin has asked twice for a posting home.\n"
           "The Rezident signs off every operation and so knows everything."}},
         {{"On the access table alone, who knew of all three?",
           {"Orlov", "Belov (and the Rezident, who signs everything off)", "Kuzin"},
           1,
           "Orlov did not know of DUB and Kuzin did not know of LIRA. Belov knew all three; so did the Rezident, but everyone in the station does by his office."},
          {"How should the suspicion be tested?",
           {"Accuse Belov in front of the station", "A marked card: tell Belov alone of a false operation, and watch whether the other side reacts",
            "Report Orlov's car to Centre"},
           1,
           "The marked card is the classic test: a piece of bait only one man has seen. If the other side moves on it, you have your answer; if not, you have accused nobody."},
          {"What do the notes (drink, a car, a request to go home) prove?",
           {"That Orlov is the traitor", "Nothing on their own: they are reasons to look, not evidence", "That Belov is the traitor"},
           1,
           "Spending, drinking and homesickness are common in any station. The access table is evidence; the notes are only where to look next."}},
         "A molehunt is arithmetic first and suspicion last. Test before you accuse.",
         "At the desk: Station (officers, and 'Control operation (marked card)' in the Planner), and Directorate K reports."},
    };
    return F;
}
