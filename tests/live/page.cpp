// PageCore.h: a SkyBook page in words, as an NPC knows their own.
#include "PageCore.h"

#include <cstdio>
#include <cstdlib>
using json = nlohmann::json;
static int g_bad = 0;
static void Has(const std::string& a_out, const char* a_what, bool a_want = true)
{
    if ((a_out.find(a_what) != std::string::npos) != a_want) ++g_bad, std::printf("%s: %s\n---\n%s---\n", a_want ? "missing" : "there", a_what, a_out.c_str());
}
int main()
{
    json names = json::array();
    for (int i = 0; i < 40; ++i) names.push_back("Friend " + std::to_string(i));
    names.push_back("Dragonborn");
    json p = { { "player", "Dragonborn" }, { "tier", 5 }, { "tierName", "Crowned" }, { "score", 212 }, { "badge", "the Companions" }, { "champion", "Mara" },
        { "received", { { "likes", 1 }, { "dislikes", 0 }, { "hype", 120 }, { "likesToday", 1 } } }, { "friends", { { "list", names }, { "count", 41 }, { "you", "friends" } } },
        { "work", { { "role", "Smith" }, { "place", "Warmaiden's" }, { "town", "Whiterun" }, { "time", "6 years" }, { "fortune", "doing well" } } },
        { "deeds", { { "count", 9 }, { "place", 2 }, { "of", 61 }, { "streak", 4 }, { "firsts", json::array({ "x#1" }) }, { "secrets", json::array({ { { "hint", "?" } }, { { "name", "Night Owl" } } }) },
            { "ladders", json::array({ { { "name", "Coin by Coin" }, { "what", "{n} gold earned" }, { "have", 5200 }, { "done", 3 }, { "steps", { 1, 2, 3 } } }, { { "name", "Vanity" }, { "what", "{n} selfies posted" }, { "have", 24 }, { "done", 1 }, { "steps", { 5, 25 } } },
                { { "name", "Nothing" }, { "what", "{n} curses" }, { "have", 0 }, { "done", 0 }, { "steps", { 1 } } } }) } } },
        { "pictures", { { "portraits", 6 }, { "selfies", 24 }, { "photos", 1 } } }, { "shorts", json::array({ { { "title", "Steel" }, { "views", 40 }, { "likes", 3 } } }) },
        { "at", { { "share", "friends" }, { "place", "" } } }, { "wall", json::array({ { { "who", "Ysolda" }, { "text", "Good steel." }, { "ago", 1 } } }) }, { "curse", nullptr } };
    const auto out = PageCore::Tell(p);
    Has(out, "- Friends on SkyBook: 41 (Dragonborn, Friend 0, ");
    Has(out, " and 17 others)");
    Has(out, "- Standing: Flare 5 (Crowned), 212 renown and standing, the badge of the Companions, champion of Mara\n");
    Has(out, "1 like, 0 dislikes, 120 hype (today 1, 0 and 0)");
    Has(out, "- Work: Smith, Warmaiden's, Whiterun, 6 years; business: doing well\n");
    Has(out, "- Counted on the page: 24 selfies posted, 5200 gold earned\n");
    Has(out, "- Achievements: 9, place 2 of 61 in Skyrim; the best: Coin by Coin, Vanity, Night Owl (a secret); the first in Skyrim to 1 step\n");
    Has(out, "4 days in a row");
    Has(out, "6 portraits, 24 selfies, 1 photo\n");
    Has(out, "- Shorts on SkyTube: 1 (\"Steel\" with 40 views and 3 likes)\n");
    Has(out, "friends only");
    Has(out, "(1 post), the latest: Ysolda yesterday: \"Good steel.\"\n");
    Has(out, "curse", false);
    Has(PageCore::Tell({ { "player", "Dragonborn" }, { "friends", { { "list", json::array() }, { "you", "sent" } } } }), "- Friends on SkyBook: none yet. Dragonborn has asked to be friends; not answered yet\n");
    if (!PageCore::Asks("Lydia, how many Friends have you got?") || PageCore::Asks("nice weather")) ++g_bad, std::puts("Asks");
    std::puts(g_bad ? "page: wrong" : "page: a SkyBook page in words");
    return g_bad ? 1 : 0;
}
