// ModCore.h on its own: what is let be, what is taken up, how a verdict is read and who is on duty.
// g++ -std=c++20 -Isrc tests/live/moderators.cpp -o moderators && ./moderators
#include "ModCore.h"

#include <iostream>
#include <set>

using namespace ModCore;
int main()
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    {   // talk that nobody should touch
        Watch w;
        double t = 0;
        const char* talk[] = { "You are a stupid milk-drinker and your mead is bad", "And you are an ugly liar, old man", "lol", "WTS 12 Iron Ore, 5 gold each", "lol", "lol", "good morning", "lol", "Damn, it is cold today", "WTS 12 Iron Ore, 5 gold each" };
        int n = 0;
        for (int round = 0; round < 6; ++round) {
            for (const char* x : talk) ++n, check(!w.Read({ n % 2 ? "farkas" : "belethor", std::string(x) + (n % 5 == 0 ? " indeed so my friend " + std::to_string(n) : ""), n % 2 ? "belethor" : "farkas", t += 95 }, true), std::string("let be: ") + x);
        }
    }
    {   // the same again and again
        Watch w;
        std::optional<Found> f;
        int at = 0;
        for (int i = 0; i < 6 && !f; ++i) f = w.Read({ "nazeem", i % 2 ? "Do you get to the Cloud District very often?" : "Do you get to the Cloud District very often, friend?", "", i * 100.0 }, false), at = i + 1;
        check(f && f->kind == "spam" && at == 4 && f->lines.size() == 4, "spam at the fourth, not " + std::to_string(at));
        check(!w.Read({ "nazeem", "Do you get to the Cloud District very often?", "", 700 }, false), "and then the slate is clean");
    }
    {   // hounding, and a quarrel both enjoy
        Watch w, q;
        std::optional<Found> f, g;
        const char* mean[] = { "What a stupid hat", "Even your axe is ashamed of you, coward", "Nobody buys that rubbish planks of yours", "Go home, fool", "Your house smells and so do you", "Is that a beard or something pathetic that died there", "You could not hit a tree, useless as you are", "Ugly weather for an ugly man", "The mill turns better without an idiot in it" };
        for (int i = 0; i < 9; ++i) {
            if (!f) f = w.Read({ "nazeem", mean[i], "hod", i * 60.0 }, false);
            if (!g) g = q.Read({ "farkas", mean[i], "hod", i * 60.0 }, false);
            if (!g) g = q.Read({ "hod", std::string("Says who? ") + mean[8 - i], "farkas", i * 60.0 + 20 }, false);
        }
        check(f && f->kind == "cruelty" && f->about == "hod", "hounding is taken up");
        check(!g, "a quarrel is let be");
    }
    const std::vector<std::string> can{ "cheese-speech", "cheese-head" };
    const auto read = [&](std::string s) { const auto v = Read(s, can); return v.what + "/" + v.curse + "/" + s; };
    check(read("[Chat] Sheogorath: Enough!\nVERDICT: curse cheese-speech") == "curse/cheese-speech/[Chat] Sheogorath: Enough!", read("[Chat] Sheogorath: Enough!\nVERDICT: curse cheese-speech"));
    check(read("[Chat] S: Enough!\n**VERDICT:** Curse: Cheese Head") == "curse/cheese-head/[Chat] S: Enough!", read("[Chat] S: Enough!\n**VERDICT:** Curse: Cheese Head"));
    check(read("[Chat] S: Stop. VERDICT: warning") == "warning//[Chat] S: Stop.", read("[Chat] S: Stop. VERDICT: warning"));
    check(read("[Chat] S: Fine.\nVerdict: nothing\n") == "nothing//[Chat] S: Fine.", "nothing");
    check(read("[Chat] S: Fine.") == "//[Chat] S: Fine.", "no verdict");
    check(read("[Chat] S: x\nVERDICT: curse butterfeet").starts_with("curse//"), "a curse that is not theirs");
    check(Ladder("curse", 0, false, true) == "warning" && Ladder("curse", 1, false, true) == "curse" && Ladder("", 0, true, true) == "curse" && Ladder("silence", 0, false, true) == "warning" && Ladder("silence", 2, false, true) == "silence" && Ladder("nothing", 5, true, true) == "nothing" && Ladder("curse", 1, false, false) == "warning" && Ladder("", 3, false, false) == "silence", "the ladder");
    // 2.7.2: objections, and the second look
    for (const char* s : { "what do you mean, she just said we are here", "But it's her own location, not somebody else's. It\xE2\x80\x99s not doxxing", "Unfair!", "Stendarr you are wrong about this", "come on, lift it" }) check(Objects(s) && Minds(s), std::string("objects: ") + s);
    for (const char* s : { "I don't mind, leave her", "it's fine by me", "I told her to" }) check(Objects(s) && !Minds(s), std::string("does not mind: ") + s);
    for (const char* s : { "thank you, lord of mercy", "praise be", "good morning Stendarr", "sitting Cow I apologize for what I did. Boethiah has made the point clear - I was wrong.", "I was wrong, my fault, I am sorry." }) check(!Objects(s), std::string("no objection: ") + s);
    const auto again = [&](std::string s) { const auto v = ReadAgain(s); return v + "/" + s; };
    check(again("[Chat] Stendarr: I was too quick.\nVERDICT: lifted") == "lifted/[Chat] Stendarr: I was too quick.", again("[Chat] Stendarr: I was too quick.\nVERDICT: lifted"));
    check(again("[Chat] S: No.\n**VERDICT:** stands") == "stands/[Chat] S: No.", again("[Chat] S: No.\n**VERDICT:** stands"));
    check(again("[Chat] S: No.\nVERDICT: not lifted") == "stands/[Chat] S: No.", "not lifted");
    check(again("[Chat] S: Hm.") == "/[Chat] S: Hm.", "neither");
    for (int round = 0; round < 20; ++round) {
        std::set<std::string> d, p;
        for (int i = 0; i < 9; ++i) d.insert(Duty(round * 9 + i).first);
        for (int i = 0; i < 17; ++i) p.insert(Duty(round * 17 + i).second);
        check(d.size() == 9 && p.size() == 17, "everyone in turn");
    }
    check(Duty(5) == Duty(5), "the same all day");
    for (const char* g : kPrinces) check(std::any_of(CurseCore::kBook.begin(), CurseCore::kBook.end(), [&](const auto& c) { return std::string(c.god) == g; }), std::string("no curse from ") + g);
    for (const char* g : kDivines) check(std::any_of(CurseCore::kBook.begin(), CurseCore::kBook.end(), [&](const auto& c) { return std::string(c.god) == g; }), std::string("no curse from ") + g);
    std::cout << (bad ? std::to_string(bad) + " wrong" : "all right") << "\n";
    return bad ? 1 : 0;
}
