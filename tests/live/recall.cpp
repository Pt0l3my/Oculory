// RecallCore.h: what somebody recalls of the network, chosen by what the talk is about.
#include "PageCore.h"
#include "RecallCore.h"

#include <cstdio>
using namespace RecallCore;
static int g_bad = 0;
static void Check(bool a_ok, const char* a_what) { if (!a_ok) ++g_bad, std::printf("FAIL %s\n", a_what); }
static bool Has(const Pick& a_p, std::size_t a_i) { return std::find(a_p.kept.begin(), a_p.kept.end(), a_i) != a_p.kept.end(); }
int main()
{
    std::vector<Line> l;
    const char* own[] = { "[2 days ago, Trade] WTS iron dagger, 20 gold", "[yesterday, Chat] the ale in this hall is thin", "[yesterday, Chat] saw a mammoth near the tundra camp", "[today, Chat] cold morning", "[today, Chat] who took my whetstone", "[today, Chat] found it" };
    for (int i = 0; i < 6; ++i) l.push_back({ Part::Own, "", own[i], i == 0 });
    l.push_back({ Part::About, "Farkas", "Farkas: Lydia hits harder than me", false });
    for (int i = 0; i < 60; ++i) l.push_back({ Part::Channel, i == 5 ? "Belethor" : "Hulda", i == 5 ? "[Trade] Belethor: a silver candlestick, barely cursed" : "[Chat] Hulda: number " + std::to_string(i), false });
    const std::size_t candle = 7 + 5;
    Ask a{ For::Talk, "Nazeem: Do you get to the Cloud District very often?\n", { "Lydia", "Dragonborn" }, 20, 15 };
    auto p = Choose(l, a);
    Check(!p.network && p.kept.size() <= 9, "a quiet talk gets a few lines");
    Check(Has(p, 5) && Has(p, 4) && Has(p, 3) && !Has(p, 1), "their newest three");
    Check(Has(p, 0), "an offer of theirs that still stands");
    Check(Has(p, l.size() - 1) && !Has(p, candle), "the channel's newest, not an old line");
    a.heard += "Dragonborn: What was that about a candlestick?\n";
    Check(Has(Choose(l, a), candle), "an older line the talk touches");
    a.heard = "Dragonborn: Where are the mammoths?\n";
    Check(Has(Choose(l, a), 2), "their own older post, plural to singular");
    a.heard = "Dragonborn: Heard anything of Belethor?\n";
    Check(Has(Choose(l, a), candle), "a writer named");
    a.heard = "Dragonborn: Lydia, let's go.\n";
    Check(!Has(Choose(l, a), 1), "a name in the talk alone brings nothing up");
    a.heard = "Dragonborn: What's new on the world chat?\n";
    p = Choose(l, a);
    Check(p.network && p.kept.size() >= 18 && p.all > 400, "asked about the chat: much more of it");
    a.channelMax = 4, a.ownMax = 0;
    p = Choose(l, a);
    Check(std::count_if(p.kept.begin(), p.kept.end(), [](std::size_t i) { return i >= 7; }) <= 4 + 8 && !Has(p, 5) && !Has(p, 0), "never more of the latest than the settings, none of their own at 0");
    a = Ask{ For::Memory, "", {}, 20, 15 };
    p = Choose(l, a);
    Check(p.kept.size() == 4 && !Has(p, l.size() - 1), "a memory: their own and what was written to them, not the channel");
    a.use = For::Thought;
    Check(Choose(l, a).kept.size() <= 8, "a thought: a little");
    std::vector<Line> notes;
    for (int i = 0; i < 5; ++i) notes.push_back({ Part::About, "The Network", "The Network: Lydia accepted " + std::string(i == 0 ? "Belethor" : "somebody") + "'s friend request.", false, "", 0, 0, false, true });
    notes.insert(notes.begin(), { Part::About, "Farkas", "Farkas: Lydia hits harder than me", false });
    p = Choose(notes, { For::Talk, "Nazeem: Hm.\n", { "Lydia" }, 20, 15 });
    Check(p.kept.size() == 2 && Has(p, 0), "notices don't crowd out what people wrote");
    Check(Has(Choose(notes, { For::Talk, "Dragonborn: Is Belethor your friend?\n", { "Lydia" }, 20, 15 }), 1), "a notice the talk is about");
    std::vector<Line> kinds{ { Part::Channel, "Hod", "[Trade] Hod: iron dagger, a few left", true }, { Part::Channel, "Elisif the Fair", "[Chat] Elisif the Fair: it will be handled", false, "Jarl of Solitude" } };
    for (int i = 0; i < 20; ++i) kinds.push_back({ Part::Channel, "Hulda", "[Chat] Hulda: line " + std::to_string(i), false });
    Check(Has(Choose(kinds, { For::Talk, "Dragonborn: Where do I get a weapon?\n", {}, 20, 15 }), 0), "a kind of thing");
    Check(Has(Choose(kinds, { For::Talk, "Dragonborn: What does the jarl of Solitude say?\n", {}, 20, 15 }), 1), "a writer by their role");
    // no post twice: neither what stands in SkyrimNet's history, nor an offer posted again
    std::vector<Line> twice{ { Part::Own, "", "[today, Trade] WTS iron dagger, twenty gold each", true, "", 1 }, { Part::Own, "", "[today, Trade] WTS iron dagger, twenty gold each!", true, "", 2 }, { Part::Own, "", "[today, Chat] cold on the wall", false, "", 3, 0, true },
        { Part::Channel, "Hod", "[Chat] Hod: the mill wheel is stuck again", false, "", 4, 0, true }, { Part::Channel, "Gerdur", "[Chat] Gerdur: come and help then", false, "", 5 } };
    p = Choose(twice, { For::Talk, "Dragonborn: What about the mill wheel and the iron dagger?\n", {}, 20, 15 });
    Check(p.kept == std::vector<std::size_t>{ 1, 4 }, "each post once, and none that the history has");
    Check(Stamp(10.5868, { 10.9, 1, 8, 8 }) == "today 2:04 PM" && Stamp(9.9028, { 10.9, 1, 8, 8 }) == "yesterday 9:40 PM" && Stamp(0.0, { 10.9, 1, 8, 8 }) == "Fredas, 29th of Last Seed, 12:00 AM", "when it was written");
    Check(Stamp(7.5, { 9.2, 0, 2, 0 }) == "Fredas, 31st of Evening Star, 12:00 PM" && Stamp(-1, { 9.2, 0, 1, 0 }).empty(), "over the new year; unknown");
    Check(Unquote("[Chat] Gerdur: (replying to Hod: the wheel (again) is stuck) come") == "[Chat] Gerdur: (replying to Hod) come" && Unquote("nothing") == "nothing", "a quote shortened");
    Check(Has(Choose({ { Part::Channel, "Gerdur", "[Chat] Gerdur: (replying to Hod: the wheel) come" }, { Part::Channel, "Hulda", "[Chat] Hulda: a" }, { Part::Channel, "Hulda", "[Chat] Hulda: b" }, { Part::Channel, "Hulda", "[Chat] Hulda: c" } },
              { For::Talk, "Dragonborn: Did Gerdur answer Hod?\n", {}, 20, 15 }), 0), "whom a post answers");
    Check(Quoted("Lydia posted in World chat on their resonator: [Chat] \"cold \"night\" here\", with a picture (a \"wall\")") == "cold \"night\" here" && Quoted("Lydia wrote in the party chat on their resonator: \"come\"") == "come" && Quoted("none").empty(), "the words out of an event");
    Check(KeyOf("Lydia", "come") == KeyOf("lydia", "come") && KeyOf("Lydia", "come") != KeyOf("Hod", "come"), "a post's key");
    Check(Choose({}, a).kept.empty(), "nothing kept, nothing given");
    Check(Tight("[Chat] Hulda: [picture: a long look at the hall with its fire, its benches, its lutes and its cat, captioned \"home\"] come in", 30, 400) ==
              "[Chat] Hulda: [picture: a long look at the hall with..., captioned \"home\"] come in" ||
              Tight("[Chat] Hulda: [picture: a long look at the hall with its fire, its benches, its lutes and its cat, captioned \"home\"] come in", 30, 400).ends_with("captioned \"home\"] come in"), "a picture short, its words whole");
    Check(Short("\xC3\xA4\xC3\xA4\xC3\xA4", 3) == "\xC3\xA4...", "whole letters");
    Check(Words("The Mammoths' tusk, Ysolda's").size() == 3, "words");
    nlohmann::json page = { { "friends", { { "list", { "Farkas", "Ysolda" } } } }, { "tier", 3 }, { "tierName", "Resonant" }, { "deeds", { { "count", 4 } } } };
    Check(PageCore::Brief(page) == "- 2 friends, Flare 3 (Resonant), 4 achievements\n", "the page in a line");
    Check(PageCore::Talked("Lydia, how many friends do you have on SkyBook?") && !PageCore::Talked("I like how you work"), "when a talk is about the page");
    Check(PageCore::FrontPage("Lydia, who is hosting the contest?") && PageCore::FrontPage("host?") && !PageCore::FrontPage("I saw a ghost in the barrow, a hostile one. Hardly a challenge"), "when a talk is about the front page");
    nlohmann::json front = { { "games", { { "quests", { { { "name", "Kind Words" }, { "host", "Mara" }, { "what", "give 5 likes" }, { "week", false }, { "until", "until five tomorrow morning" }, { "first", { "Farkas" } } } } },
                                 { "contests", { { { "name", "Meme of the day" }, { "host", "Sheogorath" }, { "what", "the best meme" }, { "theme", "cheese" }, { "until", "until midnight" }, { "in", { "Lydia", "Hulda" } } } } }, { "event", nullptr },
                                 { "mine", { { { "who", "Lydia" }, { "text", "3 of 5 for Kind Words" } } } } } },
        { "hall", { { { "code", "H27" }, { "name", "Worst pickup line" }, { "who", "Nazeem" } } } }, { "today", { { "divine", "Mara" }, { "divineSays", "Be kind." }, { "prince", "Sheogorath" }, { "princeSays", "" } } } };
    const auto told = PageCore::Front(front);
    Check(told == "- Mara's quest of the day, Kind Words: give 5 likes, until five tomorrow morning. Done by Farkas\n- Sheogorath's contest, Meme of the day: the best meme, on \"cheese\", until midnight. In it so far: Lydia, Hulda\n"
                  "- Lydia has 3 of 5 for Kind Words\n- Latest winners in the Hall of Echoes: Worst pickup line: Nazeem (H27)\n- Message of the day by Mara: \"Be kind.\"\n", "the front page in words");
    if (g_bad) std::puts(told.c_str());
    Check(PageCore::Front({ { "games", nullptr }, { "today", nullptr } }).empty(), "nothing on the front page");
    std::puts(g_bad ? "recall: failed" : "recall: all well");
    return g_bad != 0;
}
