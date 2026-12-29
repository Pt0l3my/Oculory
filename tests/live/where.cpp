// WhereCore.h on its own: who shows where they are, and which words give a hidden place away.
// g++ -std=c++20 -Isrc tests/live/where.cpp -o where && ./where
#include "WhereCore.h"

#include <iostream>

using namespace WhereCore;
int main()
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    const auto share = [](const char* a_role, const char* a_group, int a_which) {
        int n = 0;
        for (int i = 0; i < 4000; ++i) n += Choice(a_role, a_group, Hash("n" + std::to_string(i))) == a_which;
        return n / 40;
    };
    check(share("innkeeper of the bannered mare", "local", kPublic) > 65, "innkeepers want to be found");
    check(share("thieves guild", "faction", kPrivate) > 65, "thieves do not");
    check(share("farmer", "local", kPublic) > 35 && share("farmer", "local", kPrivate) > 5, "a farmer may be either");
    check(Hash("lydia") == Hash("lydia") && Hash("lydia") != Hash("ysolda"), "the same choice every time");
    const auto tells = [](const char* a_text, const char* a_place, const char* a_town, const char* a_homePlace, const char* a_homeTown) { return GivesAway(a_text, a_place, a_town, a_homePlace, a_homeTown); };
    check(tells("lydia is in riften, go and see", "the bee and barb", "riften", "dragonsreach", "whiterun"), "the town");
    check(tells("saw lydia at the bee and barb", "the bee and barb", "riften", "dragonsreach", "whiterun"), "the place");
    check(tells("saw lydia in the bee and barb!", "the bee and barb", "", "dragonsreach", "whiterun"), "the place alone");
    check(!tells("hulda pours badly at the bannered mare", "the bannered mare", "whiterun", "the bannered mare", "whiterun"), "where she works is no secret");
    check(!tells("nazeem is a bore, all of whiterun says so", "dragonsreach", "whiterun", "chillfurrow farm", "whiterun"), "his own town is no secret");
    check(tells("nazeem is in dragonsreach again", "dragonsreach", "whiterun", "chillfurrow farm", "whiterun"), "but the hall is");
    check(!tells("lydia owes me gold", "the bee and barb", "riften", "dragonsreach", "whiterun"), "no place named");
    check(!tells("driftenwood", "", "riften", "", ""), "inside another word");
    check(!tells("anywhere", "", "", "", ""), "no place known");
    check(FromName(NameOf(kFriends), -1) == kFriends && FromName("nonsense", kPublic) == kPublic, "names");
    std::cout << (bad ? std::to_string(bad) + " wrong" : "all right") << "\n";
    return bad ? 1 : 0;
}
