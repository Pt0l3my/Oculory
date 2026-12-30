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
    const auto tells = [](const char* a_text, std::vector<std::string> a_names, const char* a_place, const char* a_town, const char* a_homePlace, const char* a_homeTown, bool a_there = false) {
        return GivesAway(a_text, a_names, a_place, a_town, a_homePlace, a_homeTown, a_there);
    };
    const auto lydia = [&](const char* a_text, bool a_there = false) { return tells(a_text, { "lydia" }, "the bee and barb", "riften", "dragonsreach", "whiterun", a_there); };
    // said of them: plain
    for (const char* s : { "lydia is in riften, go and see", "saw lydia at the bee and barb", "saw lydia in the bee and barb!", "lydia's in riften again", "lydia is hiding in riften", "found lydia asleep at the bee and barb lol", "lydia sits in the old bee and barb",
             "psst. lydia is still at the bee and barb, drinking", "you can find lydia at the bee and barb", "lydia's whereabouts: riften", "riften is where lydia hides", "looking for lydia? she's at the bee and barb", "ran into lydia in riften, she looked tired", "lydia @ the bee and barb",
             "i saw lydia in riften", "saw lydia buying bread in riften", "lydia is in riften #riften", "Lydia\xE2\x80\x99s in riften" }) {
        std::string low = s;
        for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        check(lydia(low.c_str()) == kPlain, std::string("plain: ") + s);
    }
    check(lydia("lydia is in riften", true) == kPlain, "plain from somebody who is there as well");
    // the writer's own whereabouts, talk, tags: nothing
    for (const char* s : { "lydia made me do it lol #riften", "lydia made me do it in riften", "#riften #lydia", "selfie in riften, thanks lydia", "thanks lydia, i'm in riften now", "lydia owes me gold", "is lydia in riften?", "lydia was in riften last week", "lydia is not in riften",
             "lydia is from riften", "riften stinks. lydia would agree", "i love riften! lydia told me to come", "lydia, i am at the bee and barb. where are you?", "if lydia were in riften i would know", "lydia said the mead in riften is watered" })
        check(lydia(s) == kNo, std::string("nothing: ") + s);
    for (const char* s : { "with lydia in riften", "lydia and i are in riften", "in riften with lydia", "me and lydia at the bee and barb", "we are in riften, lydia and i" }) {
        check(lydia(s, true) == kNo, std::string("their own whereabouts: ") + s);
        check(lydia(s, false) != kPlain, std::string("not plain either: ") + s);
    }
    // in doubt: a god reads it
    for (const char* s : { "lydia is on her way to riften", "with lydia in riften", "lydia won gold in riften" }) check(lydia(s) == kPerhaps, std::string("perhaps: ") + s);
    check(tells("hulda is at the bannered mare", { "hulda" }, "the bannered mare", "whiterun", "the bannered mare", "whiterun") == kNo, "where she works is no secret");
    check(tells("nazeem is in whiterun", { "nazeem" }, "dragonsreach", "whiterun", "chillfurrow farm", "whiterun") == kNo, "his own town is no secret");
    check(tells("nazeem is in dragonsreach again", { "nazeem" }, "dragonsreach", "whiterun", "chillfurrow farm", "whiterun") == kPlain, "but the hall is");
    check(tells("elisif is in riften", { "elisif the fair", "elisif" }, "mistveil keep", "riften", "blue palace", "solitude") == kPlain, "by the first name");
    check(tells("lydia is in driftenwood", { "lydia" }, "", "riften", "", "") == kNo, "inside another word");
    check(tells("lydia is anywhere", { "lydia" }, "", "", "", "") == kNo, "no place known");
    check(FromName(NameOf(kFriends), -1) == kFriends && FromName("nonsense", kPublic) == kPublic, "names");
    std::cout << (bad ? std::to_string(bad) + " wrong" : "all right") << "\n";
    return bad ? 1 : 0;
}
