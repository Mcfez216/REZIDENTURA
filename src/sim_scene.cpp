// sim_scene.cpp - meetings played as scenes. When you meet one of your agents for a long meeting, or make a
// recruitment approach, the evening stops at the table and you choose how to play it. The choice is kept in
// g.sceneForce and the day is replayed from the morning with it (see endDay), exactly like a decision in the street.
// The scene shows only what an officer at the table could see or already knows.
#include "sim.h"

static const char* const CONFW[] = {"none", "poor", "fair", "good", "high"};
enum { PB_NONE, PB_OUT, PB_LIE, PB_MONEY, PB_SCARED };

/** The one live thing at tonight's table, if any. Decided by what he is (hidden) and the date, so a replayed evening is the same evening. */
int Sim::meetProblem(const Person& p, int b) const {
    if (p.stage != AGENT || p.meetings < 2) return PB_NONE;
    uint32_t h = (uint32_t)p.id * 2654435761u ^ (uint32_t)g.day * 40503u ^ (uint32_t)(b + 1) * 977u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    int roll = (int)(h % 100), roll2 = (int)((h >> 8) % 100);
    bool liar = p.fabricator || controlled(p);
    if ((p.stress > 60 || p.commitment < 30) && roll < 70) return PB_OUT;
    if (liar ? roll2 < 45 : roll2 < 7) return PB_LIE;
    if (p.tru[A_MONEY] >= 55 && roll < 40) return PB_MONEY;
    if (p.suspicion > 40 ? roll < 45 : roll < 12) return PB_SCARED;
    return PB_NONE;
}

std::string Sim::sceneText(Order& o, Person& p, int b) {
    int keep = g.sceneForce[b];
    g.sceneForce[b] = -1;
    std::string t;
    try { scene(o, p, b); } catch (StreetHalt& h) { t = h.text; }
    g.sceneForce[b] = keep;
    return t;
}

/** Plays tonight's problem as you chose. Returns false if the choice was not about the problem (nothing done). */
bool Sim::meetProblemPlay(Order& o, Person& p, int prob, int f) {
    bool ctl = controlled(p);
    auto adj = [](float& v, float d) { v = clampf(v + d, 0, 100); };
    std::string res;
    if (prob == PB_OUT) {
        bool tired = p.stress > 60;                     // worn out, not disloyal; or he has stopped believing in it
        if (f == 0) {
            meetPause = 30;
            if (tired || ctl) { adj(p.stress, -30); adj(p.commitment, 6); res = "You told him to stop everything for a month: no meetings, no documents, a holiday with his family. He cried, a little, from relief. He will be back."; }
            else { adj(p.commitment, -6); res = "You gave him a month off. He took it, politely. It was not rest he needed; a month of thinking it over may not help you."; }
        } else if (f == 1) {
            adj(p.rapport, -12);
            if (p.tru[A_VULN] >= 50 || ctl) { adj(p.stress, 12); adj(p.commitment, -4); res = "You reminded him, quietly, of what is in his file and of who else would like to read it. He went pale and stayed. He will not forgive you, and he will not leave."; }
            else { adj(p.stress, 25); adj(p.commitment, -15); adj(p.suspicion, 8); res = "You reminded him of what we hold. He laughed at you: there is nothing in it he cannot live with. He walked out. A frightened man with nothing to lose is the most dangerous kind."; file(p, "Threatened at a meeting; was not afraid."); }
        } else if (f == 2) {
            int amt = std::min(g.funds, P(25));
            if (amt > 0) { money(-amt, "Retaining payment to agent " + p.codename); p.paidTotal += amt; p.paid90 += amt; }
            if (p.tru[A_MONEY] >= 50 && !tired) { adj(p.commitment, 12); res = fstr("You put %d %s on the table. He looked at it for a long time, and put it in his pocket. Money was the answer, this time.", amt, T().currency); }
            else { adj(p.rapport, -4); adj(p.stress, 6); res = fstr("You offered %d %s. He took it, and looked insulted. It is not money he is short of.", amt, T().currency); }
        } else {
            terminate(p);
            for (auto& x : g.persons) if (x.stage == AGENT && x.handler == 0) adj(x.commitment, 1);
            res = "You let him go: a handshake, a last envelope, and the promise that nobody will ever come knocking. Agents hear of these things; it makes the others braver.";
        }
    } else if (prob == PB_LIE) {
        bool liar = p.fabricator || ctl;
        if (f == 0) {
            if (p.fabricator && !ctl) { learn(p, A_HONEST, 100); adj(p.rapport, -10); res = "You put it to him straight. He held out for ten minutes, and then admitted it: half of last month's pages he wrote himself, at home. Better to know."; file(p, "Confronted: admitted he invents part of his material."); }
            else if (ctl) { learn(p, A_HONEST, 30); g.you.heat = clampf(g.you.heat + 4, 0, 100); res = "You put it to him straight. He was hurt, eloquent, and very well prepared, as if somebody had told him what to say if you ever asked. Somebody now knows you are asking."; file(p, "Confronted: denied it, too well."); }
            else { adj(p.rapport, -15); adj(p.commitment, -10); adj(p.stress, 10); learn(p, A_HONEST, 60); res = "You accused him. He was telling the truth, and he can prove it. He has risked his neck for us for months, and tonight we called him a liar."; file(p, "Accused of lying at a meeting; he was not."); }
        } else if (f == 1) {
            g.paperwork += 1;
            learn(p, A_HONEST, 45);
            if (liar) { res = "You said nothing and took the pages. Back at the station you set them against what Centre already holds: the dates do not agree. Now you know, and he does not know you know."; file(p, "His material checked quietly against Centre's: it does not agree."); }
            else res = "You said nothing, and checked his pages against what Centre already holds. They agree in every detail. He is what he says he is.";
        } else {
            if (liar) { res = "You let it pass. Whatever was wrong with his story goes to Moscow with your name on the covering note."; }
            else { adj(p.rapport, 2); res = "You let it pass. Tired men tell untidy stories."; }
        }
    } else if (prob == PB_MONEY) {
        bool greedy = p.tru[A_MONEY] >= 70;
        if (f == 0) {
            int amt = std::min(g.funds, P(15));
            if (amt > 0) { money(-amt, "Extra payment to agent " + p.codename); p.paidTotal += amt; p.paid90 += amt; }
            p.salary += P(3);
            adj(p.commitment, greedy ? 5 : 8);
            res = greedy ? "You paid, and raised his monthly money. He smiled the smile of a man who has learned that asking works. He will ask again."
                         : "You paid, and raised his monthly money. He thanked you, and meant it.";
        } else if (f == 1) {
            adj(p.commitment, greedy ? -12 : -4); adj(p.rapport, greedy ? -8 : -3);
            res = greedy ? "You said no. He said he would think about whether he can go on at these rates. He meant it." : "You said no. He shrugged. He had to ask.";
        } else {
            learn(p, A_MONEY, 40); learn(p, A_VULN, 30); adj(p.rapport, 3);
            res = greedy ? "You asked what it is for. A car, he said, then a flat, then he changed the subject. It is not a need; it is an appetite."
                         : "You asked what it is for. His mother's operation, at a private clinic, next month. He showed you the letter. It is a need, not an appetite.";
            file(p, "Asked for more money; asked why.");
        }
    } else if (prob == PB_SCARED) {
        bool real = p.suspicion > 40;                   // they really are closing in, or it is nerves
        if (f == 0) {
            meetPause = 30;
            if (real) { adj(p.suspicion, -20); res = "You stopped all contact for a month. Whatever was moving around him had nothing to watch, and stopped moving."; }
            else { adj(p.commitment, -3); res = "You stopped all contact for a month. It was nerves; a month of work lost to them."; }
        } else if (f == 1) {
            if (real && !ctl) { adj(p.suspicion, 12); adj(p.stress, -5); res = "You told him it was nothing. He believed you, and went back to the office. It was not nothing."; file(p, "Reported being watched; was told it was nothing."); }
            else { adj(p.stress, -15); adj(p.rapport, 3); res = "You told him it was nerves, and why: the car was the wrong kind, the man had no partner. He went home steadier."; }
        } else {
            if (Site* s = site(o.site)) s->casing = std::max(0, s->casing - 1);
            adj(p.stress, -6);
            if (real) adj(p.suspicion, -8);
            res = "You gave him new places and new times, and a new way of asking for a meeting. Cheap, and it would have helped either way.";
        }
    } else return false;
    say(gx(&p, "    " + res));
    return true;
}

void Sim::scene(Order& o, Person& p, int b) {
    bool agent = p.stage == AGENT;
    bool pitching = !agent && o.pitch >= 0;
    if (!agent && !pitching) return;
    int f = g.sceneForce[b];
    Site* st = site(o.site);
    if (f < 0) {
        StreetHalt h;
        h.block = b; h.kind = DK_SCENE;
        auto est = [&](int i) { return p.estC[i] < 5 ? std::string("not assessed") : fstr("%d, %s confidence", (int)std::lround(p.estV[i]), CONFW[(int)(clampf(p.estC[i], 0, 99.9f) / 20)]); };
        std::string where = st ? shortSite(st) : std::string("the meeting place");
        if (agent) {
            h.title = gx(&p, p.codename + ", " + where);
            std::string sb = gx(&p, p.codename + " is at the table. Relations " + word(p.rapport, W_RAPPORT, 5) + "; commitment " + word(p.commitment, W_COMMIT, 5)
                                  + fstr("; he has been meeting you for %d months. ", std::max(1, (g.day - p.firstDay) / 30)));
            if (!p.warn.empty()) {
                sb += gx(&p, "Before you can begin, he tells you:\n");
                for (auto& w : p.warn) sb += gx(&p, "    He " + w + "\n");
            } else sb += gx(&p, "He has nothing to report beyond his work.\n");
            Requirement* q = req(p.reqId);
            sb += std::string("\nTempo: ") + TEMPO[std::max(0, std::min(3, p.tempo))] + ".  Tasked: " + (q && !q->closed ? q->title : std::string("general collection")) + ".";
            int prob = meetProblem(p, b);
            auto est = [&](int i, const char* lo, const char* hi) { return p.estC[i] < 20 ? std::string("your file cannot tell you") : p.estV[i] >= 55 ? std::string(hi) : std::string(lo); };
            // the same evening in Russian, for a meeting with a problem (what he tells you before you begin stays in his own words)
            bool fm = p.female;
            auto ruw = [](float v, const char* const* w) { return std::string(w[(int)(clampf(v, 0, 99.9f) / 100.f * 5)]); };
            static const char* const RAP_RU[5] = {"холодные", "вежливые", "дружеские", "тёплые", "близкие"};
            static const char* const COM_M[5] = {"никакой", "слабая", "оказывал услуги", "скомпрометирован", "предан полностью"};
            static const char* const COM_F[5] = {"никакой", "слабая", "оказывала услуги", "скомпрометирована", "предана полностью"};
            static const char* const TEMPO_RU[4] = {"заморожен (без сбора)", "низкий", "обычный", "высокий"};
            std::string ru = p.codename + " за столом. Отношения: " + ruw(p.rapport, RAP_RU) + "; преданность: " + ruw(p.commitment, fm ? COM_F : COM_M)
                + "; " + (fm ? "она" : "он") + " встречается с вами уже " + std::to_string(std::max(1, (g.day - p.firstDay) / 30)) + " мес. ";
            if (!p.warn.empty()) {
                ru += fm ? "Прежде чем начать, она сообщает:\n" : "Прежде чем начать, он сообщает:\n";
                for (auto& w : p.warn) ru += gx(&p, "    He " + w + "\n");
            } else ru += fm ? "Ей нечего сообщить, кроме работы.\n" : "Ему нечего сообщить, кроме работы.\n";
            ru += std::string("\nТемп: ") + TEMPO_RU[std::max(0, std::min(3, p.tempo))] + ".  Задание: " + (q && !q->closed ? q->title : std::string("общий сбор сведений")) + ".";
            auto estR = [&](int i, const char* lo, const char* hi) { return p.estC[i] < 20 ? std::string("досье не знает") : p.estV[i] >= 55 ? std::string(hi) : std::string(lo); };
            bool tellTrue = pct(55 + noseNow() * 0.35f);       // how well you read him tonight
            if (prob == PB_OUT) {
                bool tired = p.stress > 60;
                bool shows = tellTrue ? tired : !tired;
                sb += gx(&p, "\n\nTHE PROBLEM: he wants out. He says it before the coffee comes: he cannot go on.\n"
                             + std::string(shows ? "He has not slept, his hands shake when he lights a cigarette, and he talks about his children."
                                                 : "He is calm, and he has thought about it. He talks about the news, and about whether any of it is worth it.")
                             + "\nYour file: money motive " + est(A_MONEY, "weak", "strong") + "; something to hold over him " + est(A_VULN, "nothing much", "yes") + ".");
                sb += gx(&p, "\n\nWhat do you do?");
                ru += fm ? "\n\nПРОБЛЕМА: она хочет выйти из игры. Она говорит это ещё до того, как принесли кофе: она больше не может.\n"
                         : "\n\nПРОБЛЕМА: он хочет выйти из игры. Он говорит это ещё до того, как принесли кофе: он больше не может.\n";
                ru += shows ? (fm ? "Она не спала, руки дрожат, когда она прикуривает, и она говорит о детях." : "Он не спал, руки дрожат, когда он прикуривает, и он говорит о детях.")
                            : (fm ? "Она спокойна и всё обдумала. Она говорит о новостях и о том, стоит ли всё это чего-нибудь." : "Он спокоен и всё обдумал. Он говорит о новостях и о том, стоит ли всё это чего-нибудь.");
                ru += "\nВаше досье: денежный мотив: " + estR(A_MONEY, "слабый", "сильный") + "; есть чем " + (fm ? "её" : "его") + " держать: " + estR(A_VULN, "почти нечем", "да") + ".";
                ru += "\n\nЧто вы делаете?";
                h.text = bil(sb, ru);
                h.opts = {gx(&p, "Give him a month off. No contact, a holiday, no questions"), gx(&p, "Remind him of what we know about him"),
                          gx(&p, fstr("Put money on the table (%d %s)", P(25), T().currency)), gx(&p, "Let him go, with a handshake")};
                h.whys = {"Right if he is worn out. If it is his belief that has gone, a month alone with his doubts will not bring it back.",
                          "Works only if there really is something to hold, and he knows it. If not, you have made an enemy who knows your face.",
                          "Right if money is what keeps him. If it is not, you have insulted him.",
                          "You lose the agent, cleanly. The others hear that we keep our word."};
                throw h;
            }
            if (prob == PB_LIE) {
                bool liar = p.fabricator || controlled(p);
                bool shows = tellTrue ? liar : !liar;
                sb += gx(&p, "\n\nTHE PROBLEM: something in his story does not fit. Last time he said the report came from his chief's safe; tonight he says it came from the registry.\n"
                             + std::string(shows ? "He answers before you finish asking, and the pages he hands over are very clean."
                                                 : "He looks tired and confused, and corrects himself without being asked.")
                             + "\nYour file: honesty " + est(A_HONEST, "doubtful", "sound") + ".");
                sb += gx(&p, "\n\nWhat do you do?");
                ru += fm ? "\n\nПРОБЛЕМА: что-то в её рассказе не сходится. В прошлый раз она говорила, что донесение из сейфа начальника; сегодня говорит, что из регистратуры.\n"
                         : "\n\nПРОБЛЕМА: что-то в его рассказе не сходится. В прошлый раз он говорил, что донесение из сейфа начальника; сегодня говорит, что из регистратуры.\n";
                ru += shows ? (fm ? "Она отвечает, не дослушав вопроса, а листы, которые она передаёт, очень уж чистые." : "Он отвечает, не дослушав вопроса, а листы, которые он передаёт, очень уж чистые.")
                            : (fm ? "Она выглядит усталой и растерянной и поправляет себя без подсказки." : "Он выглядит усталым и растерянным и поправляет себя без подсказки.");
                ru += "\nВаше досье: честность: " + estR(A_HONEST, "сомнительна", "надёжна") + ".";
                ru += "\n\nЧто вы делаете?";
                h.text = bil(sb, ru);
                h.opts = {gx(&p, "Confront him: tell him you know he is lying"), gx(&p, "Say nothing; check his pages against Centre's files"), gx(&p, "Let it pass")};
                h.whys = {"If he is lying, you may get the truth tonight. If he is not, you have called a loyal man a liar to his face.",
                          "Slower, and an evening at the desk. You learn without showing your hand.",
                          "Costs nothing tonight. If he is lying, Moscow will find out before you do."};
                throw h;
            }
            if (prob == PB_MONEY) {
                sb += gx(&p, fstr("\n\nTHE PROBLEM: he wants more money. %d %s now, and more each month. He says he has earned it.", P(15), T().currency)
                             + "\nYour file: money motive " + est(A_MONEY, "modest", "strong") + ".");
                sb += gx(&p, "\n\nWhat do you do?");
                ru += fm ? fstr("\n\nПРОБЛЕМА: она хочет больше денег. %d %s сейчас и прибавку каждый месяц. Она говорит, что заслужила.", P(15), ruCurrency(T().currency).c_str())
                         : fstr("\n\nПРОБЛЕМА: он хочет больше денег. %d %s сейчас и прибавку каждый месяц. Он говорит, что заслужил.", P(15), ruCurrency(T().currency).c_str());
                ru += "\nВаше досье: денежный мотив: " + estR(A_MONEY, "умеренный", "сильный") + ".";
                ru += "\n\nЧто вы делаете?";
                h.text = bil(sb, ru);
                h.opts = {gx(&p, "Pay, and raise his monthly money"), gx(&p, "Refuse"), gx(&p, "Ask him what it is for")};
                h.whys = {"Keeps him happy. If he is greedy rather than needy, he learns that asking works.",
                          "Saves money. A man who is in it for the money may take his work elsewhere.",
                          "Tells you whether it is need or greed, at the price of an answer tonight."};
                throw h;
            }
            if (prob == PB_SCARED) {
                bool real = p.suspicion > 40;
                bool shows = tellTrue ? real : !real;
                sb += gx(&p, "\n\nTHE PROBLEM: he is frightened. He thinks he is being watched.\n"
                             + std::string(shows ? "He describes the same grey car three mornings running, two men in it, and a new face in the office asking about his travel."
                                                 : "It is a feeling, he says. A man on the tram looked at him. He has been reading spy novels again.")
                             + "\nYour file: nerve " + est(A_NERVE, "a worrier", "steady") + ".");
                sb += gx(&p, "\n\nWhat do you do?");
                ru += fm ? "\n\nПРОБЛЕМА: она напугана. Ей кажется, что за ней следят.\n" : "\n\nПРОБЛЕМА: он напуган. Ему кажется, что за ним следят.\n";
                ru += shows ? (fm ? "Она описывает одну и ту же серую машину три утра подряд, в ней двое, и новое лицо в конторе, которое расспрашивает о её поездках."
                                  : "Он описывает одну и ту же серую машину три утра подряд, в ней двое, и новое лицо в конторе, которое расспрашивает о его поездках.")
                            : (fm ? "Это просто ощущение, говорит она. Какой-то человек в трамвае посмотрел на неё. Она опять начиталась шпионских романов."
                                  : "Это просто ощущение, говорит он. Какой-то человек в трамвае посмотрел на него. Он опять начитался шпионских романов.");
                ru += "\nВаше досье: выдержка: " + estR(A_NERVE, "тревожный человек", "спокойный человек") + ".";
                ru += "\n\nЧто вы делаете?";
                h.text = bil(sb, ru);
                h.opts = {gx(&p, "Stop all contact for a month"), gx(&p, "Reassure him: it is nerves"), gx(&p, "Change the places and the times")};
                h.whys = {"Safest if it is real: there is nothing for them to see. If it is nerves, a month of work is lost.",
                          "Right if it is nerves. If it is real, he goes on as before, straight into their hands.",
                          "A middle course: cheap, and helps a little either way."};
                throw h;
            }
            sb += gx(&p, std::string("\n\nHow do you handle him tonight?"));
            h.text = sb;
            h.opts = {gx(&p, "Reassure him. Talk about his family, take the pressure off, tell him the service looks after its own"),
                      gx(&p, "Press him for more. The requirement is urgent, and he can do better"),
                      gx(&p, fstr("Praise his work, and give him a bonus from your own funds (%d %s)", P(10), T().currency)),
                      gx(&p, "Test him. Go back over the details of his last report, as if casually")};
        } else {
            h.title = gx(&p, "The approach: " + p.name);
            std::string sb = gx(&p, "Two hours, and the moment has come. " + p.name + ", " + p.job + ", " + p.employer + ". Relations " + word(p.rapport, W_RAPPORT, 5)
                                  + "; commitment " + word(p.commitment, W_COMMIT, 5) + ". Centre's sanction: " + (p.sanction == 2 ? "GRANTED." : "NOT GIVEN: you would be acting on your own authority."));
            sb += "\n\nWhat your file says of him:\n";
            sb += "  Money motive ......... " + est(A_MONEY) + "\n  Ideological sympathy . " + est(A_IDEO) + "\n  Ego / resentment ..... " + est(A_EGO) + "\n  Vulnerability ........ " + est(A_VULN) + "\n  Nerve ................ " + est(A_NERVE) + "\n";
            sb += gx(&p, "\nA refusal may be reported to his security officer. On what do you make the approach, or not tonight at all?");
            h.text = sb;
            h.opts = {"Money: he is worth more than they pay him", "Ideology: the cause of peace, and what his own side is doing", "Ego: he is undervalued, and we know his worth",
                      "Coercion: what we know about him", gx(&p, "Not tonight. Keep developing him")};
        }
        throw h;
    }
    // ---- the scene, as you chose to play it
    if (!agent) {
        if (f >= 0 && f <= 3) {
            o.pitch = f;
            say(std::string("    You made the approach on: ") + PITCH[f] + ".");
            // the second exchange: how he takes the first words, and what you do about it
            int f2 = g.scene2Force[b];
            std::string tell = pitchTell(p, f);
            if (f2 < 0) {
                StreetHalt h;
                h.block = b; h.kind = DK_SCENE2;
                h.title = gx(&p, "The approach: " + p.name);
                h.text = gx(&p, std::string("You have said it: ") + PITCH[f] + ".\n\n" + tell + "\n\nWhat now?");
                h.opts = {"Press on: make it concrete, now", "Soften it: leave it as an idea, and see him again", "Withdraw: laugh it off as a joke"};
                h.whys = {"If you have read him right, this is the moment. If not, a refusal now is a refusal he may report.",
                          "No answer tonight. He goes home with the idea; next time, on the same footing, he is readier.",
                          "No approach tonight after all. He will wonder what that was, and so will you."};
                throw h;
            }
            say("    " + gx(&p, tell));
            static const int attr[] = {A_MONEY, A_IDEO, A_EGO, A_VULN};
            bool right = p.tru[attr[f]] >= 52 || controlled(p);
            if (f2 == 0) { pitchMod = right ? 12.f : -12.f; say("    You pressed on, and made it concrete."); }
            else if (f2 == 1) {
                o.pitch = -1;
                p.commitment = clampf(p.commitment + (right ? 8 : 2), 0, 100);
                p.rapport = clampf(p.rapport + 2, 0, 100);
                say(gx(&p, "    You let it rest as an idea between friends. He went home with it."));
                file(p, std::string("An approach was opened (") + PITCH[f] + ") and left open. He has the idea.");
            } else {
                o.pitch = -1;
                p.rapport = clampf(p.rapport - 3, 0, 100);
                say(gx(&p, "    You laughed it off. He laughed too, a little late."));
            }
        }
        else { o.pitch = -1; say("    You judged the moment was not right, and talked of other things."); file(p, "An approach was considered at a meeting, and put off."); }
        return;
    }
    if (int prob = meetProblem(p, b)) { if (meetProblemPlay(o, p, prob, f)) return; }
    switch (f) {
        case 0:                                   // reassure
            p.stress = clampf(p.stress - 10 - p.rapport / 20, 0, 100);
            p.rapport = clampf(p.rapport + 3, 0, 100);
            say(gx(&p, "    You let him talk about his family, and told him the service does not forget those who serve it. He went home calmer than he came."));
            break;
        case 1: {                                 // press for more
            bool balk = p.stress > 55 || p.tru[A_NERVE] < 35;
            if (balk && !controlled(p)) {
                p.rapport = clampf(p.rapport - 5, 0, 100); p.stress = clampf(p.stress + 8, 0, 100);
                say(gx(&p, "    You pressed him. He went white and said he was doing all he could, and more than was safe. He left angry."));
                file(p, "Pressed for more at a meeting; resisted, frightened.");
            } else {
                if (p.tempo < 3) { o.tempo = p.tempo + 1; }
                p.rapport = clampf(p.rapport - 2, 0, 100); p.stress = clampf(p.stress + 6, 0, 100);
                say(gx(&p, "    You pressed him. He took it, and promised more."));
            }
            break;
        }
        case 2: {                                 // praise and a bonus
            int amt = std::min(g.funds, P(10));
            if (amt > 0) { money(-amt, "Bonus to agent " + p.codename + " (receipt held)"); p.paidTotal += amt; p.paid90 += amt; }
            p.rapport = clampf(p.rapport + 6, 0, 100); p.commitment = clampf(p.commitment + 4, 0, 100); p.stress = clampf(p.stress - 4, 0, 100);
            say(gx(&p, fstr("    You told him his work is read in Moscow, and gave him %d %s on top of his money. He was pleased, and showed it.", amt, T().currency)));
            break;
        }
        case 3: {                                 // test his story
            learn(p, A_HONEST, 40); learn(p, A_DISC, 25);
            p.rapport = clampf(p.rapport - 3, 0, 100);
            bool slip = controlled(p) ? pct(35 + noseNow() * 0.3f) : (p.fabricator && pct(30 + noseNow() * 0.2f));
            if (slip) {
                std::string t = controlled(p) ? "Note: asked again, his account of how he came by the documents was smoother than the first time, as if rehearsed since."
                                              : "Note: asked again, he could not say which file two of the pages came from.";
                say("    " + t);
                file(p, t);
            } else say(gx(&p, "    You went back over his last report, as if casually. His answers were the same as before. He noticed what you were doing, and did not like it."));
            break;
        }
        default: break;
    }
}
