// CurseCore.h on its own: the book is whole, and thousands of messages under every curse on words come out as text.
// g++ -std=c++20 -Isrc tests/live/curses.cpp -o curses && ./curses [--show]
#include "CurseCore.h"

#include <iostream>
#include <map>
#include <set>

using namespace CurseCore;
namespace
{
    bool Utf8(const std::string& s)
    {
        for (std::size_t i = 0; i < s.size();) {
            const auto c = static_cast<unsigned char>(s[i]);
            const std::size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
            if (!n || i + n > s.size()) return false;
            for (std::size_t k = 1; k < n; ++k) {
                if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
            }
            i += n;
        }
        return true;
    }
}
int main(int argc, char** argv)
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok && ++bad < 25) std::cout << "WRONG: " << a_what << "\n"; };
    std::map<std::string, int> per;
    std::set<std::string> ids, names;
    int chat = 0;
    for (const auto& c : kBook) {
        ++per[c.god];
        check(ids.insert(c.id).second && names.insert(c.name).second, std::string("twice in the book: ") + c.id);
        check(std::string(c.what).size() > 10 && std::string(c.what).back() != '.', std::string("its words: ") + c.id);
        chat += c.kind == Kind::Chat;
    }
    check(per.size() == 26, "26 gods, not " + std::to_string(per.size()));
    for (const auto& [g, n] : per) check(n >= 3, g + " has only " + std::to_string(n));
    const std::vector<std::string> posts{ "Where is the jarl? I need to speak with him now!", "WTS 12 Iron Ore, 5 gold each. Going fast.", "@Ulfric Stormcloak you are a stupid fool and your bread is bad", "lol", "a", "...", "\U0001F480\U0001F480", "\u2764\uFE0F", ":arrow_knee:", "caf\u00e9 \u00d6l na\u00efve :salt: \U0001F480 ok",
        "NAZEEM IS THE WORST PERSON IN WHITERUN", "I love the night, the dark and the dead. Good friends all.", "don't", "The mead at the Bannered Mare is great (really)!", std::string(470, 'x'), "one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty",
        "@Hulda", "  spaces  ", "\xE2\x80\x9CQuoted\xE2\x80\x9D \xE2\x80\x94 dash", "1234 5678" };
    Rng rng(11);
    std::map<std::string, int> changed;
    for (const auto& c : kBook) {
        for (int round = 0; round < 400; ++round) {
            for (const auto& p : posts) {
                Speaker who{ "Nazeem", round % 3 ? "I bought a horse." : "", round % 30, static_cast<std::uint32_t>(round + 1), round % 2 == 0 };
                const auto out = Speak(c.id, p, who, rng);
                const std::string at = std::string(c.id) + " on '" + p.substr(0, 40) + "': '" + out + "'";
                check(!Trim(out).empty(), "nothing left: " + at);
                check(out.size() <= std::max(kMost, p.size()), "too long: " + at);
                check(Utf8(out), "broken signs: " + at);
                check(out.find('\n') == std::string::npos, "a line break: " + at);
                if (p.starts_with("@Ulfric Stormcloak ") && c.kind == Kind::Chat && std::string(c.id) != "other-words" && std::string(c.id) != "dream-diary") check(out.find("@Ulfric Stormcloak") != std::string::npos, "the name is gone: " + at);
                changed[c.id] += out != Trim(p);
            }
        }
    }
    const std::set<std::string> elsewhere{ "dusk-and-dawn", "open-conspiracy", "haggles-against-themselves", "barbas-knows", "wrong-recipient", "a-friend-heard", "late", "again" };   // chat curses that work on when, where and whom
    for (const auto& c : kBook) {
        const bool words = (c.kind == Kind::Chat && !elsewhere.contains(c.id)) || std::string(c.id) == "bad-dog" || std::string(c.id) == "big-voice";
        check((changed[c.id] > 0) == words, std::string(c.id) + (words ? " changes nothing" : " changes words"));
    }
    Rng r2(3);
    const auto say = [&](const char* id, const char* text, int hours = 0) { return Speak(id, text, { "Nazeem", "", hours, 5, false }, r2); };
    check(say("alphabetical", "I have bought a sword") == "a bought have I sword.", "alphabetical: " + say("alphabetical", "I have bought a sword"));
    check(say("backwards-day", "Everything is posted backward.") == ".drawkcab detsop si gnihtyrevE", "backwards");
    check(say("only-compliments", "You are an ugly fool") == "You are an gorgeous treasure", "compliments: " + say("only-compliments", "You are an ugly fool"));
    check(say("honest-orc", "You are a good friend") == "You are a bad enemy", "orc");
    check(say("swear-jar", "Good morning") == "Good morning" && say("swear-jar", "you idiot").find("1 septim for") != std::string::npos, "the jar");
    check(HarshIn("You stupid, STUPID fool") == 3, "harsh words counted");
    check(say("stolen-letters", "the quick brown fox jumps", 0).size() > say("stolen-letters", "the quick brown fox jumps", 16).size(), "more letters go");
    for (const char* id : { "barbas-knows", "a-friend-heard", "overdue" }) check(!After(id, "Nazeem", r2).second.empty(), std::string("nothing after: ") + id);
    check(After("late", "Nazeem", r2).second.empty(), "something after 'late'");
    if (argc > 1) {
        for (const auto& c : kBook) {
            if (changed[c.id]) std::cout << c.id << "\n    " << Speak(c.id, posts[0], { "Nazeem", "I bought a horse.", 6, 7, true }, rng) << "\n    " << Speak(c.id, posts[2], { "Nazeem", "I bought a horse.", 6, 7, true }, rng) << "\n";
        }
    }
    std::cout << kBook.size() << " curses, " << per.size() << " gods, " << chat << " on chat: " << (bad ? std::to_string(bad) + " wrong" : "all right") << "\n";
    return bad ? 1 : 0;
}
