// HostCore.h on its own: which messages ask about the hosts and what they have set, who answers, how it is told.
// g++ -std=c++20 -Isrc tests/live/hosts.cpp -o hosts && ./hosts
#include "HostCore.h"

#include <iostream>
#include <set>

using namespace HostCore;

int main()
{
    int bad = 0;
    const auto is = [&](bool a_ok, const std::string& a_what) {
        if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n";
    };
    const auto asks = [&](const char* a_text, About a_about, const char* a_slot = "", bool a_dragon = false) {
        const auto a = Question(a_text);
        if (a.about == a_about && (a_about == About::None || (a.slot == a_slot && a.dragon == a_dragon))) return;
        ++bad;
        std::cout << "WRONG: \"" << a_text << "\": " << static_cast<int>(a.about) << " [" << a.slot << "]" << (a.dragon ? " dragon" : "") << "\n";
    };
    asks("who is the chat host today?", About::Who);
    asks("Who's the host of today", About::Who);
    asks("which god is hosting today?", About::Who);
    asks("is Azura hosting something?", About::Who);
    asks("who are the hosts", About::Who);
    asks("who hosts the daily quest?", About::Who, "quest of the day");
    asks("who is hosting the contest?", About::Who, "challenge of the day");
    asks("what's today's quest?", About::What, "quest of the day");
    asks("any quests worth doing?", About::What);
    asks("how do I enter the challenge?", About::What, "challenge of the day");
    asks("what is the weekly challenge about", About::What, "challenge of the week");
    asks("what do I have to do for the weekly quest?", About::What, "quest of the week");
    asks("until when does the contest run?", About::What, "challenge of the day");
    asks("what needs doing?", About::What);
    asks("how do i get flare points?", About::What);
    asks("what does the dragon want for his quest?", About::What, "", true);
    asks("Hey Paarthurnax, what is your daily quest?", About::What, "quest of the day", true);
    asks("anyone know the answer to the riddle?", About::What, "special event");
    asks("who hosts the feast at Jorrvaskr?", About::None);
    asks("who won the contest?", About::None);
    asks("how did your quest go?", About::None);
    asks("I finished the daily quest!", About::None);
    asks("can you lend me 10 gold for the quest?", About::None);
    asks("anyone selling fire salts?", About::None);
    asks("what a day", About::None);
    asks("Dragons are overrated, who is with me?", About::None);
    asks("The host was rude to me again.", About::None);
    asks("wo ist der Wirt?", About::None);

    const std::vector<Host> hosts{ { "Mara", "divine", { { "quest of the day", "Kind Words", "write three kind answers", "until tomorrow", "80 Flare points and 4 renown for everyone who does it", "it is counted by itself", "done by Hulda", "", "", "q1" } } },
        { "Sheogorath", "prince", { { "challenge of the day", "Meme of the Day", "post a meme", "until tomorrow", "200 Flare points for the winner", "answer the host's post with a picture", "", "", "", "c1" } } },
        { "Paarthurnax", "dragon", { { "quest of the week", "The Long Climb", "clear two dungeons", "for 4 days", "", "", "", "", "", "q2" } } } };
    std::mt19937 rng{ 5 };
    const auto who = [&](const char* a_text) { const int i = Answers(a_text, Question(a_text), hosts, rng); return i < 0 ? std::string("-") : hosts[static_cast<std::size_t>(i)].name; };
    is(who("Sheogorath, who is the chat host today?") == "Sheogorath", "the host who is named answers");
    is(who("what's today's quest?") == "Mara", "the daily's host answers for the daily");
    is(who("how do I enter the challenge?") == "Sheogorath", "the challenge's host answers for the challenge");
    is(who("what is the weekly challenge about?") == "Sheogorath", "no weekly challenge: the host of the other one");
    is(who("what do I have to do for the weekly quest?") == "Paarthurnax", "the weekly's host, a dragon");
    is(who("which dragon has set a quest?") == "Paarthurnax", "the dragon");
    std::set<std::string> any;
    for (int i = 0; i < 60; ++i) any.insert(who("who is the chat host today?"));
    is(any.size() == 3, "nobody named: any of them");
    is(Answers("who is the host?", Question("who is the host?"), {}, rng) == -1, "no hosts");

    const auto all = TellAll(hosts);
    is(all.starts_with("Today's hosts on the network: Mara (one of the Divines) has set the quest of the day, \"Kind Words\": write three kind answers, until tomorrow; 80 Flare points") && all.find("Paarthurnax (a dragon)") != std::string::npos, "told: " + all);
    is(TellAll({}).empty(), "nothing set: nothing told");

    // what a host's own post is about
    is(Occasion(hosts[0].things[0], 0.2, 0, 0).find("what is to be done") != std::string::npos, "first: what to do");
    is(Occasion(hosts[0].things[0], 0.5, 0, 1).find("nobody has done it") != std::string::npos, "nobody yet");
    is(Occasion(hosts[0].things[0], 0.9, 3, 1).find("last nudge") != std::string::npos, "before the end");
    is(Occasion(hosts[1].things[0], 0.5, 1, 1).find("too few") != std::string::npos && Occasion(hosts[1].things[0], 0.5, 5, 1).find("come in so far") != std::string::npos, "a contest, thin and full");
    is(May(0, 2, 0.3) && !May(2, 2, 0.9) && !May(0, 0, 1) && !May(1, 2, 0.05), "how often");
    std::cout << (bad ? "hosts: " + std::to_string(bad) + " wrong\n" : "hosts: all right\n");
    return bad ? 1 : 0;
}
