// LedgerCore.h and the real catalogue: counting, steps, bonuses and their caps, the daily limit, saving.
// g++ -std=c++20 -Isrc -I<nlohmann include> tests/live/ledger.cpp -o ledger && ./ledger dist/SKSE/Plugins/Oculory/achievements.json
#include "LedgerCore.h"

#include <fstream>
#include <iostream>

using namespace LedgerCore;
static int bad = 0;
static void Check(bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; }

int main(int, char** argv)
{
    Book b;
    std::ifstream in(argv[1]);
    Check(b.Read(json::parse(in)).empty(), "the catalogue");
    Check(b.Ladders().size() >= 55 && b.Secrets().size() >= 38, "enough of them");
    int npc = 0;
    for (const auto& l : b.Ladders()) npc += l.who != Who::Player;
    Check(npc * 3 >= static_cast<int>(b.Ladders().size()) * 2, "two thirds of the ladders are for NPCs");
    // steps, one at a time and several at once
    Check(b.Add("lydia", "friends", 4).empty(), "four friends are not five");
    auto u = b.Reach("lydia", "friends", 5);
    Check(u.size() == 1 && u[0].tier == 0 && u[0].what == "5 friends" && u[0].first, "five friends: Bronze, the first");
    u = b.Reach("farkas", "friends", 26);
    Check(u.size() == 3 && !u[0].first && u[2].first && u[2].tier == 2, "three steps at once, Lydia was first at the first");
    Check(b.Reach("farkas", "friends", 9).empty() && b.Get("farkas", "friends") == 26, "a total never goes back");
    // who a ladder is for
    Check(b.Add("lydia", "guests", 500).empty(), "guests are an innkeeper's");
    b.SetTrade("hulda", "innkeeper");
    Check(b.Add("hulda", "guests", 60).size() == 2, "Hulda's guests count");
    Check(b.Add("", "dragons", 1).size() == 1 && b.Add("lydia", "dragons", 1).size() == 1, "a dragon for you and the follower who was there");
    // secrets, once
    Check(b.Add("", "sixseven", 1).size() == 1 && b.Add("", "sixseven", 1).empty(), "a secret is found once");
    Check(b.Add("lydia", "cluck", 1).empty(), "the player's secrets are the player's");
    // bonuses: the odd parts add up, the cap holds
    Book c;
    { std::ifstream again(argv[1]); c.Read(json::parse(again)); }
    c.Reach("ysolda", "friends", 50);   // renown: 0.1 + 0.25 + 0.5 + 1 = 1.85 %
    Check(std::abs(c.Bonus("ysolda", true, 25) - 1.85) < 1e-6, "four tiers: 1.85 %");
    int all = 0;
    for (int i = 0; i < 1000; ++i) all += c.WithBonus("ysolda", true, 25, 1);
    Check(all == 1018, "a thousand single points of renown become 1018: " + std::to_string(all));
    Check(c.Bonus("ysolda", true, 1.0) == 1.0, "the cap");
    Check(c.WithBonus("nobody", true, 25, 7) == 7 && c.WithBonus("ysolda", true, 25, -3) == -3, "no bonus on nothing, nor on a loss");
    // the daily limit
    Check(c.Allow("ysolda", 5, 10, 15) == 10 && c.Allow("ysolda", 5, 10, 15) == 5 && c.Allow("ysolda", 5, 3, 15) == 0 && c.Allow("ysolda", 6, 3, 15) == 3, "fifteen a day");
    // everything reached: what the caps are there for
    for (const auto& l : c.Ladders()) c.Reach("", l.stat, l.steps.back(), true);
    for (const auto& s : c.Secrets()) c.Add("", s.stat, s.need, true);
    std::cout << "everything: +" << c.Bonus("", false, 1e9) << " % points, +" << c.Bonus("", true, 1e9) << " % renown\n";
    Check(c.Goals("", 5).empty(), "nothing left to do");
    // goals: the nearest first, and only what they can do
    Book d;
    { std::ifstream again(argv[1]); d.Read(json::parse(again)); }
    d.Reach("lydia", "friends", 9);
    d.Add("lydia", "posts", 6);
    const auto g = d.Goals("lydia", 3);
    Check(g.size() == 3 && g[0].ladder->id == "friends" && g[0].need == 10 && g[0].have == 9, "Lydia is one friend short");
    for (const auto& x : d.Goals("lydia", 200)) Check(x.ladder->trade.empty(), "no innkeeper's goal for Lydia: " + x.ladder->id);
    // saved and read back the same
    const auto saved = c.Save();
    Book e;
    { std::ifstream again(argv[1]); e.Read(json::parse(again)); }
    e.Load(json::parse(saved.dump()));
    Check(e.Save() == saved && std::abs(e.Bonus("", true, 1e9) - c.Bonus("", true, 1e9)) < 1e-6 && e.Add("", "sixseven", 1).empty(), "saved and read back");
    e.Load(json::parse(R"({"people":{"x":7,"y":{"s":[1]}},"firsts":3})"));
    Check(e.Get("x", "posts") == 0, "a broken save is no crash");
    std::cout << (bad ? "" : "all right\n");
    return bad ? 1 : 0;
}
