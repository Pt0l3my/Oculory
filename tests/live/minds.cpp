// What people decide for themselves (src/MindCore.h, 2.7.0): how the model's answer is read, and who has a turn.
// g++ -std=c++20 -Isrc tests/live/minds.cpp -o /tmp/live_minds && /tmp/live_minds
#include "MindCore.h"

#include <cstdio>
#include <map>

using namespace MindCore;
static int g_bad = 0, g_ok = 0;
#define CHECK(c) do { if (c) ++g_ok; else ++g_bad, std::printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

int main()
{
    const std::vector<std::string> names{ "Nazeem", "Hulda", "Ulfric Stormcloak", "Farkas" };
    {
        const auto a = Read("1 | friend | Ysolda | he wants a word in with the merchants\n"
                            "2 | answer | Mikael | no | she has heard that song\n"
                            "3 | status | \"Skyrim belongs to the Nords.\"\n"
                            "4 | whisper | Vilkas | where the good mead went | and who had it\n", names);
        CHECK(a.size() == 4);
        CHECK(a[0].who == 1 && a[0].what == Do::Friend && a[0].name == "Ysolda" && a[0].text == "he wants a word in with the merchants");
        CHECK(a[1].who == 2 && a[1].what == Do::Answer && a[1].pick == "decline" && a[1].name == "Mikael");
        CHECK(a[2].what == Do::Status && a[2].text == "Skyrim belongs to the Nords.");
        CHECK(a[3].what == Do::Whisper && a[3].text == "where the good mead went | and who had it");
    }
    {   // the ways models write it
        const auto a = Read("Here is what they do:\n\n- 1. | Save | b) |\n| 2 | BUY | A |\n**3** | about | *A king, whatever they say in Solitude.*\nNazeem | aim | to be envied\n#4 | quest | c: Say Cheese\n5 | buy | a\n0 | buy | a\n1 | dance | a\n2 | friend | \n", names);
        CHECK(a.size() == 5);
        CHECK(a[0].who == 1 && a[0].what == Do::Save && a[0].pick == "b");
        CHECK(a[1].who == 2 && a[1].what == Do::Buy && a[1].pick == "a");
        CHECK(a[2].who == 3 && a[2].what == Do::About && a[2].text == "A king, whatever they say in Solitude.");
        CHECK(a[3].who == 1 && a[3].what == Do::Aim && a[3].text == "to be envied");
        CHECK(a[4].who == 4 && a[4].what == Do::Quest && a[4].pick == "c");
    }
    {   // one of a kind each, but every answer; four at most, an aim beside them
        const auto a = Read("1 | friend | Ysolda | a\n1 | friend | Belethor | b\n1 | answer | Mikael | yes\n1 | answer | Sven | block | he sings\n1 | answer | Hulda | perhaps\n"
                            "1 | save | a\n1 | status | x\n1 | about | y\n1 | whisper | Lydia | z\n1 | aim | peace\n", names);
        CHECK(std::count_if(a.begin(), a.end(), [](const Act& x) { return x.what == Do::Friend; }) == 1);
        CHECK(std::count_if(a.begin(), a.end(), [](const Act& x) { return x.what == Do::Answer; }) == 2);
        CHECK(std::none_of(a.begin(), a.end(), [](const Act& x) { return x.what == Do::Whisper; }));
        CHECK(std::any_of(a.begin(), a.end(), [](const Act& x) { return x.what == Do::Aim; }));
        CHECK(a[2].pick == "block");
    }
    {
        const auto a = Read("1 | invite | Ysolda | Lute Crew | drinks at the Bannered Mare\n2 | invite | Sven | - | company\n3 | invite | Farkas | to hunt a bear\n4 | whisper | Vilkas |\n", names);
        CHECK(a.size() == 3);
        CHECK(a[0].pick == "Lute Crew" && a[0].text == "drinks at the Bannered Mare");
        CHECK(a[1].pick.empty() && a[1].text == "company");
        CHECK(a[2].pick.empty() && a[2].text == "to hunt a bear");
    }
    {
        const auto a = Read("2 | page | Ysolda | The stew was leek, for the last time.\n1 | page | Hulda |\n", names);
        CHECK(a.size() == 1 && a[0].what == Do::Page && a[0].name == "Ysolda" && a[0].text == "The stew was leek, for the last time.");
    }
    CHECK(Read("", names).empty() && Read("NONE", names).empty() && Read("|||||\n| | |\n", names).empty());
    CHECK(Cut("one two three four", 9) == "one two");
    CHECK(Cut("\xC3\xA4\xC3\xA4\xC3\xA4", 3) == "\xC3\xA4");
    CHECK(Letter("b") == "b" && Letter("B) Gilded Laurel") == "b" && Letter("buy") == "" && Letter("") == "" && Letter("1") == "");
    CHECK(Verdict("Yes, gladly") == "accept" && Verdict("no") == "decline" && Verdict("block!") == "block" && Verdict("hm") == "");
    CHECK(Whom("ulfric", names) == "Ulfric Stormcloak" && Whom("@Hulda", names) == "Hulda" && Whom("Ulf", names).empty() && Whom("", names).empty());
    CHECK(Whom("Sven", { "Sven the Bard", "Sven Black-Briar" }).empty());

    // ---- who has a turn: 250 people over a hundred turns, a few of them busy all the time
    std::mt19937 rng{ 7 };
    std::vector<Due> all(250);
    std::vector<int> turns(250, 0);
    int late = 0;
    for (int t = 0; t < 100; ++t) {
        for (int i = 0; i < 6; ++i) all[static_cast<std::size_t>(i)].news += 4;                       // talked about without end
        for (int k = 0; k < 12; ++k) all[rng() % 250].news += 1;
        const auto asked = rng() % 250;
        all[asked].waits = 1;
        const auto c = Choose(all, 16, rng);
        CHECK(c.size() == 16);
        CHECK(std::set<std::size_t>(c.begin(), c.end()).size() == 16);
        late += std::find(c.begin(), c.end(), asked) == c.end();
        for (auto& d : all) if (d.hours >= 0) d.hours += 2.4;   // six minutes of play, about
        for (const auto i : c) ++turns[i], all[i] = Due{ 0, 0, 0 };
    }
    CHECK(late == 0);   // whoever is asked something always has the next turn
    const int never = static_cast<int>(std::count(turns.begin(), turns.end(), 0)), most = *std::max_element(turns.begin(), turns.end());
    std::printf("250 people, 100 turns of 16: %d never had one, the busiest %d\n", never, most);
    CHECK(never <= 5 && most <= 60);
    {   // more waiting than seats: they go first, no more than there are seats
        std::vector<Due> many(40);
        for (int i = 0; i < 30; ++i) many[static_cast<std::size_t>(i)].waits = 1;
        const auto c = Choose(many, 16, rng);
        CHECK(c.size() == 16 && std::all_of(c.begin(), c.end(), [](std::size_t i) { return i < 30; }));
        CHECK(Choose(std::vector<Due>(3), 16, rng).size() == 3);
        CHECK(Choose(std::vector<Due>{}, 16, rng).empty());
    }
    CHECK(Most(Do::Friend, 16, 1) == 4 && Most(Do::Invite, 16, 1) == 2 && Most(Do::Block, 16, 0) == 1 && Most(Do::Friend, 4, 0) == 1 && Most(Do::Aim, 16, 0) > 16);
    std::printf("%d ok, %d bad\n", g_ok, g_bad);
    return g_bad ? 1 : 0;
}
