// ContestCore.h on its own: the catalogue is whole, hosts and choices are fair, answers of a model are read, codes are found.
// g++ -std=c++20 -Isrc -I<nlohmann include> tests/live/contests.cpp -o contests && ./contests dist/SKSE/Plugins/Oculory/games.json
#include "ContestCore.h"

#include <fstream>
#include <iostream>

using namespace ContestCore;
static int bad = 0;
static void Check(bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; }

int main(int argc, char** argv)
{
    std::ifstream in(argc > 1 ? argv[1] : "dist/SKSE/Plugins/Oculory/games.json");
    std::string wrong;
    const auto c = Read(json::parse(in), wrong);
    Check(wrong.empty(), "the catalogue: " + wrong);
    const auto week = [](const std::vector<Task>& l) { return std::count_if(l.begin(), l.end(), [](const Task& t) { return t.week; }); };
    Check(c.quests.size() >= 100 && week(c.quests) >= 40 && c.events.size() == 10 && c.challenges.size() >= 100 && week(c.challenges) >= 30 && c.riddles.size() >= 20, "how many there are");
    for (const auto& t : c.quests) Check(t.only.empty(), t.id + ": zero player-only quests");
    for (const auto& t : c.events) Check(t.only.empty(), t.id + ": zero player-only events");
    const std::vector<std::string> princes{ "Azura", "Boethiah", "Clavicus Vile", "Hermaeus Mora", "Hircine", "Jyggalag", "Malacath", "Mehrunes Dagon", "Mephala", "Meridia", "Molag Bal", "Namira", "Nocturnal", "Peryite", "Sanguine", "Sheogorath", "Vaermina" },
        divines{ "Akatosh", "Arkay", "Dibella", "Julianos", "Kynareth", "Mara", "Stendarr", "Talos", "Zenithar" };
    std::vector<Patron> hosts;
    for (const auto& n : princes) hosts.push_back({ n, "prince" });
    for (const auto& n : divines) hosts.push_back({ n, "divine" });
    for (const auto* l : { &c.quests, &c.events, &c.challenges }) {
        for (const auto& t : *l) {
            Check(t.gods.size() >= 2 && t.what.back() != '.', t.id + ": its gods and words");
            for (const auto& g : t.gods) Check(std::any_of(hosts.begin(), hosts.end(), [&](const Patron& h) { return h.name == g; }), t.id + ": who is " + g + "?");
            Check(t.kind != Kind::Quest || t.type == "rivals" || t.what.find("{n}") != std::string::npos || t.n == 1, t.id + " does not say how many");
            Check(t.kind != Kind::Challenge || (!t.judge.empty() && t.points >= 300), t.id + ": what is judged");
        }
    }
    for (const auto& h : hosts) {   // everyone has something of their own to set
        long mine = 0;
        for (const auto* l : { &c.quests, &c.challenges }) mine += std::count_if(l->begin(), l->end(), [&](const Task& t) { return Likes(t, h.name); });
        Check(mine >= 2, h.name + " has only " + std::to_string(mine));
    }
    Rng rng(5);
    // 2.8.0: two things, all together, two sides
    for (const auto& t : c.quests) {
        const auto what = What(t);
        Check(what.find("{n}") == std::string::npos && what.find("{m}") == std::string::npos, t.id + ": " + what);
        Check((t.type == "rivals") == (what.find("{a}") != std::string::npos && what.find("{b}") != std::string::npos), t.id + ": its sides");
        Check(t.type != "two" || (t.stat != t.stat2 && t.n2 > 0 && (t.what.find("{m}") != std::string::npos || t.n2 == 1)), t.id + ": both halves");
        Check(t.type.empty() || t.type == "two" || t.only.empty(), t.id + ": everybody's");
    }
    Check(std::count_if(c.quests.begin(), c.quests.end(), [](const Task& t) { return t.type == "all"; }) >= 5 && std::count_if(c.quests.begin(), c.quests.end(), [](const Task& t) { return t.type == "rivals"; }) >= 5, "some of each kind");
    // how many a day, and by whom
    {
        std::map<std::string, double> mood;
        std::map<int, int> count;
        std::map<std::string, int> shirks, sets;
        double total = 0, points = 0;
        std::vector<std::string> drawn;
        const int days = 4000;
        for (int d = 0; d < days; ++d) {
            const double now = d + kMorning + 0.01;
            std::vector<Shirk> shirk;
            const auto p = Plan(Kind::Quest, false, now, DayEnd(now), 1, 3, true, hosts, drawn, mood, shirk, rng);
            while (drawn.size() > 24) drawn.erase(drawn.begin());
            Check(!p.empty() && p.size() <= 3 && std::abs(p.front().at - now) < 1e-9, "one at least, three at most, the first in the morning");
            std::set<std::string> who;
            for (const auto& x : p) {
                Check(x.at >= now && x.at <= DayEnd(now) - 0.4 && who.insert(x.host.name).second, "in time, and each somebody else's");
                ++sets[x.host.name], points += 150 * x.pay;
            }
            for (const auto& x : shirk) ++shirks[x.host];
            ++count[static_cast<int>(p.size())], total += static_cast<double>(p.size());
        }
        Check(total / days > 1.6 && total / days < 2.4 && count[1] > days / 10 && count[3] > days / 10, "about two a day: " + std::to_string(total / days));
        Check(points / days < 150 * 1.5 && points / days > 150 * 0.9, "a day's points stay near what they were: " + std::to_string(points / days));
        Check(shirks["Sanguine"] > shirks["Peryite"] * 3, "Sanguine shirks more than Peryite: " + std::to_string(shirks["Sanguine"]) + ", " + std::to_string(shirks["Peryite"]));
        std::vector<Shirk> none;
        Check(Plan(Kind::Quest, false, 5.3, DayEnd(5.3), 3, 3, false, hosts, drawn, mood, none, rng).size() == 3 && none.empty(), "without moods: as many as the most");
        Check(Plan(Kind::Quest, false, 5.3, DayEnd(5.3), 0, 0, true, hosts, drawn, mood, none, rng).empty(), "none when none are wanted");
        const auto late = Plan(Kind::Quest, false, 5.95, DayEnd(5.95), 1, 3, true, hosts, drawn, mood, none, rng);
        Check(late.size() == 1 && late[0].at == 5.95, "late in the evening only the one there must be");
        for (int i = 0; i < 300; ++i) {
            const auto w = Plan(Kind::Challenge, true, 7.3, WeekEnd(7.3), 1, 3, true, hosts, drawn, mood, none, rng);
            for (const auto& x : w) Check(x.at <= WeekEnd(7.3) - 2.2 + 1e-9, "a week's things leave days to do them");
            while (drawn.size() > 24) drawn.erase(drawn.begin());
        }
        for (int i = 0; i < 300; ++i) {   // one challenge each, however few they are
            const std::vector<Patron> few{ { "Alduin", "dragon" }, { "Paarthurnax", "dragon" }, { "Odahviing", "dragon" } };
            std::set<std::string> who;
            for (const auto& x : Plan(Kind::Challenge, false, 5.3, DayEnd(5.3), 3, 5, false, few, drawn, mood, none, rng)) Check(who.insert(x.host.name).second, "a dragon with two challenges");
            Check(who.size() == 3, "three dragons, three challenges");
            Check(Plan(Kind::Challenge, false, 5.3, DayEnd(5.3), 2, 3, false, { few[0] }, drawn, mood, none, rng).size() == 1, "one dragon, one challenge");
        }
        Check(After(0, 0, false) < 0 && After(0, 6, false) > 0 && After(-0.45, 0, true) >= -0.45 && Fade(0.01) == 0 && Will("Sanguine", -0.4) >= 0.05, "moods");
        Check(Paid(c.quests[0], Pay(3, Zeal::Lazy)).points >= 10 && Paid(c.quests[0], 1).points == c.quests[0].points, "what it pays");
    }
    // hosts: everyone comes, nobody twice in a row, dragons now and then
    auto all = hosts;
    all.push_back({ "Paarthurnax", "dragon" }), all.push_back({ "Odahviing", "dragon" });
    std::map<std::string, int> times;
    std::vector<std::string> lately;
    int dragons = 0, twice = 0;
    for (int i = 0; i < 4000; ++i) {
        const auto h = PickHost(all, lately, rng);
        ++times[h.name], dragons += h.kind == "dragon", twice += !lately.empty() && lately.back() == h.name;
        lately.push_back(h.name);
        if (lately.size() > 14) lately.erase(lately.begin());
    }
    Check(times.size() == all.size() && dragons > 100 && dragons < 700 && twice < 25, "hosts: " + std::to_string(times.size()) + ", dragons " + std::to_string(dragons) + ", twice " + std::to_string(twice));
    Check(PickHost({ { "Alduin", "dragon" } }, {}, rng).name == "Alduin" && PickHost({}, {}, rng).name.empty(), "few or no hosts");
    // choices: their own first, nothing that ran lately, a dragon's only what a dragon may
    const auto daily = [](const Task& t) { return !t.week; };
    for (int i = 0; i < 200; ++i) {
        const auto o = Choices(c.quests, { "Zenithar", "divine" }, { "sales", "earnings" }, daily, 6, rng);
        Check(o.size() == 6 && Likes(*o[0], "Zenithar") && std::none_of(o.begin(), o.end(), [](const Task* t) { return t->id == "sales" || t->week; }), "choices for Zenithar");
        for (const auto* t : Choices(c.challenges, { "Alduin", "dragon" }, {}, daily, 6, rng)) Check(t->dragons, "a dragon asks for " + t->id);
    }
    std::vector<std::string> every;
    for (const auto& t : c.quests) every.push_back(t.id);
    Check(Choices(c.quests, { "Mara", "divine" }, every, daily, 6, rng).size() == 1 && Choices(c.quests, { "Mara", "divine" }, {}, [](const Task&) { return false; }, 6, rng).empty(), "nothing new, nothing at all");
    // when
    Check(!DayDue(12.2, 11) && DayDue(12.26, 11) && !DayDue(12.9, 12) && DayDue(0.5, -1) && std::fabs(DayEnd(12.3) - (13 + 5.0 / 24)) < 1e-9 && WeekOf(13.9) == 1 && WeekEnd(13.9) > 14, "days and weeks");
    for (int i = 0; i < 500; ++i) {
        const double e = NextEvent(20.4, 21, 3, 10, rng);
        Check(e >= 23.2 && e < 31, "the next event at " + std::to_string(e));
        const auto t = EntryTimes(5.25, 6.2, 6, rng);
        Check(t.size() == 6 && t.front() > 5.25 && t.back() < 6.05 && std::is_sorted(t.begin(), t.end()), "when entries come");
    }
    // what a model may write
    const auto offered = Choices(c.quests, { "Mara", "divine" }, {}, daily, 40, rng);
    const auto id = [&](const std::string& a, bool theme = false) { const auto x = ReadChoice(a, offered, theme); return x.task ? x.task->id + "/" + x.theme + "/" + x.post : std::string("none"); };
    Check(id("likes | Collect three likes, my dears.") == "likes//Collect three likes, my dears.", "a choice: " + id("likes | Collect three likes, my dears."));
    Check(id("Well Liked | Go on.") == "likes//Go on." && id("[friend] | \"Be kind.\"") == "friend//Be kind." && id("kindness") == "kindness//" && id("something else | x") == "none", "choices by name, in brackets, bare, wrong");
    std::vector<const Task*> ch;
    for (const auto& t : c.challenges) ch.push_back(&t);
    const auto x = ReadChoice("meme | mothers-in-law | Show me | the worst of them.", ch, true);
    Check(x.task && x.task->id == "meme" && x.theme == "mothers-in-law" && x.post == "Show me the worst of them.", "a challenge with a theme");
    // 2.7.1: no title over the announcement
    Check(id("likes | Well Liked | We all want to be liked.") == "likes//We all want to be liked." && id("likes | **Well Liked**: We all want it.") == "likes//We all want it." && id("likes | Well Liked | none | Be liked.") == "likes//Be liked.",
        "the title is not part of the announcement: " + id("likes | Well Liked | We all want to be liked.") + " " + id("likes | **Well Liked**: We all want it.") + " " + id("likes | Well Liked | none | Be liked."));
    Check(id("likes | The Golden Smile | Be liked, three times.") == "likes//Be liked, three times." && id("likes | Well liked people go far. Be one.") == "likes//Well liked people go far. Be one.", "a title of its own goes, a sentence that begins like the title stays");
    const auto y = ReadChoice("meme | Meme of the Day | mothers-in-law | Show me the worst.", ch, true);
    Check(y.task && y.post == "Show me the worst." && (y.theme == "mothers-in-law" || y.theme == "Meme of the Day"), "a challenge with title and theme: " + y.theme + "/" + y.post);
    const auto l = Labelled("Sure!\n**QUEST:** likes | One.\nTwo.\nChallenge : meme | none | Go.\n", { "QUEST", "CHALLENGE", "WEEKLY QUEST" });
    Check(l.at("QUEST") == "likes | One. Two." && l.at("CHALLENGE") == "meme | none | Go." && l.size() == 2, "labelled lines");
    Check(Labelled("WEEKLY QUEST: a\nQUEST: b", { "QUEST", "WEEKLY QUEST" }).at("WEEKLY QUEST") == "a", "the longer label");
    const auto v = ReadVerdict("WINNER: 2 (Hulda)\nWHY: It made me laugh.\nON 1: Dull.\nON 2: \"Ha!\"\nON 3: Who let this one in?\nPOST: Hulda wins. The rest of you, try harder.", 3);
    Check(v.winner == 2 && v.why == "It made me laugh." && v.on.size() == 3 && v.on[1] == "Ha!" && v.post.starts_with("Hulda wins"), "a verdict");
    Check(ReadVerdict("I cannot decide.", 3).winner == 0 && ReadVerdict("WINNER: 7", 3).winner == 0, "no verdict");
    // scores
    const std::vector<Entry> e{ { "Hod", 1, "", "", "", "", "", 1.0, 3, 1, 0 }, { "Hulda", 2, "", "", "", "", "", 1.2, 2, 0, 1 }, { "", 3, "", "", "", "", "", 1.1, 4, 0, 0 }, { "Nazeem", 4, "", "", "", "", "", 0.9, 0, 5, 0 } };
    const auto r = Ranked(e);
    Check(r[0] == 2 && r[1] == 1 && r[2] == 0 && r[3] == 3, "the order of scores");
    // riddles
    for (const auto& q : c.riddles) {
        for (const auto& a : q.a) Check(Solves("I say it is " + a + "!", { q.a }), "solves '" + q.q + "': " + a);
        Check(!Solves(q.q, q.a), "the riddle gives itself away: " + q.q);
    }
    Check(Solves("A SHADOW, obviously", { "shadow" }) && !Solves("Overshadowed again", { "shadow" }), "whole words");
    // codes and plain words
    Check(Codes("still better than H12, and h7 too") == std::vector<int>{ 12, 7 } && Codes("Hall H H12b xH3 HH4 H0 H123456").empty() && Codes("(H27)!") == std::vector<int>{ 27 }, "codes");
    const std::vector<Known> hall{ { 9, "Nazeem", "selfie", false, 40 }, { 8, "Hulda", "meme", false, 40 }, { 7, "Hod", "meme", true, 38 }, { 2, "Nazeem", "meme", false, 10 } };
    Check(Meant("yesterday's meme was awful", hall, 41) == 8 && Meant("the meme of the week?", hall, 41) == 7 && Meant("Nazeem's winning selfie, really", hall, 41) == 9 && Meant("I like this selfie", hall, 41) == 0 && Meant("yesterday was awful", hall, 41) == 0 && Meant("yesterday's meme", hall, 60) == 0, "plain words");
    std::cout << (bad ? "" : "all right\n");
    return bad ? 1 : 0;
}
