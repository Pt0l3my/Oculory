// World chat's merged turns (src/ThreadCore.h, 2.7.0): an answer taken apart, and who answers whom in it.
// g++ -std=c++20 -Isrc tests/live/threads.cpp -o /tmp/live_threads && /tmp/live_threads
#include "ThreadCore.h"

#include <cstdio>

using namespace ThreadCore;
static int g_bad = 0, g_ok = 0;
#define CHECK(c) do { if (c) ++g_ok; else ++g_bad, std::printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

int main()
{
    const std::vector<std::string> writers{ "Nazeem", "Ysolda", "Hulda" };
    const std::vector<Want> wants{ { true, "" }, { false, "Belethor" } };
    {
        const auto p = Take("[Chat] Nazeem: the smell again\n[Chat] Ysolda: re #21 then stay home\nA| [News] Whiterun raises the toll.\nB| [Trade] Belethor: WTB a cart horse\n", wants, writers);
        CHECK(p.talk == "[Chat] Nazeem: the smell again\n[Chat] Ysolda: re #21 then stay home\n");
        CHECK(p.extra[0] == "[News] Whiterun raises the toll." && p.extra[1] == "[Trade] Belethor: WTB a cart horse");
    }
    {   // the ways models write the letter
        const auto p = Take("**A** | [News] The bridge is out.\n- B) [Trade] Belethor: lamps\nB| [Trade] Belethor: a second one\n[Chat] Hulda: a quiet night\n", wants, writers);
        CHECK(p.extra[0] == "[News] The bridge is out." && p.extra[1] == "[Trade] Belethor: lamps");
        CHECK(p.talk == "[Chat] Hulda: a quiet night\n");
        const auto q = Take("A: [News] One.\nB. Belethor: two\n", wants, writers);
        CHECK(q.extra[0] == "[News] One." && q.extra[1] == "Belethor: two" && q.talk.empty());
    }
    {   // the letter left out
        const auto p = Take("[Chat] Nazeem: hm\n[News] Riften guards seize a cart.\n[Trade] Belethor: WTS lamps\n", wants, writers);
        CHECK(p.extra[0] == "[News] Riften guards seize a cart." && p.extra[1] == "[Trade] Belethor: WTS lamps" && p.talk == "[Chat] Nazeem: hm\n");
        const auto q = Take("[Trade] Hulda: rooms\n", { { false, "Hulda" } }, writers);   // she writes in the talk too: whose it is can't be told
        CHECK(q.extra[0].empty() && q.talk == "[Trade] Hulda: rooms\n");
    }
    {   // nothing rides along: names of one letter, or a sentence that starts with "A", stay
        const auto p = Take("[Chat] Nazeem: A) fine B) not fine\nA quiet line\n", {}, writers);
        CHECK(p.talk == "[Chat] Nazeem: A) fine B) not fine\nA quiet line\n");
        const auto q = Take("A| \nB|\n", wants, writers);
        CHECK(q.extra[0].empty() && q.extra[1].empty() && q.talk.empty());
        CHECK(Take("", wants, writers).extra.size() == 2);
    }
    CHECK(Means(4, 20, 1).line == 4 && Means(4, 20, 1).own == 0);
    CHECK(Means(21, 20, 2).own == 1 && Means(21, 20, 2).line == 0);
    CHECK(Means(22, 20, 2).own == 0 && Means(25, 20, 2).own == 0 && Means(0, 20, 2).line == 0 && Means(1, 0, 2).own == 1);   // itself, later ones, none; an empty channel
    {
        const auto k = Stand({ 1, 3, 4, 5 }, { 0, 2, 3, 1 });   // 2 is gone: 3 answered it, 4 answered 3
        CHECK(k[0] && !k[1] && !k[2] && k[3]);
        CHECK(Stand({}, {}).empty());
    }
    CHECK(Writers(1) == 1 && Writers(3) == 3 && Writers(4) == 3 && Writers(5) == 4 && Writers(6) == 4);
    std::printf("%d ok, %d bad\n", g_ok, g_bad);
    return g_bad ? 1 : 0;
}
