// Requests.h on its own: what a post asks to buy, whether a shop's item is it, what counts as an ad.
// g++ -std=c++20 -Isrc tests/live/requests.cpp -o requests && ./requests
#include "Requests.h"
#include "DealsCore.h"

#include <iostream>

int main()
{
    int bad = 0;
    const auto fits = [&](const char* a_post, const char* a_item, bool a_want) {
        if (Requests::Fits(Requests::Wanted(a_post), a_item) == a_want) return;
        ++bad;
        std::cout << "WRONG: \"" << a_post << "\" and " << a_item << "\n";
    };
    fits("WTB 5 ebony ingots, paying well", "Ebony Ingot", true);
    fits("WTB ebony sword", "Iron Sword", false);
    fits("anyone selling a healing potion near Riften?", "Potion of Minor Healing", true);
    fits("anyone selling a healing potion?", "Potion of Magicka", false);
    fits("where can i buy a decent sword", "Steel Sword", true);
    fits("i need some torches for the barrow", "Torch", true);
    fits("who has a horse I can borrow", "Horse Hide", false);
    fits("looking for a healer for Labyrinthian", "Potion of Healing", false);
    fits("looking for trouble", "Iron Dagger", false);
    fits("anyone got news from Solitude?", "Black-Briar Mead", false);
    fits("selling an iron sword", "Iron Sword", false);
    fits("i need gold", "Gold Ingot", false);
    fits("that sword was ugly", "Iron Sword", false);
    fits("anyone got a gold ingot to spare", "Gold Ingot", true);
    fits("LF leather strips pls", "Leather Strips", true);
    fits("WTB lavender, any amount", "Soap - Lavender", false);   // 2.7.1: what it is, not a word in its name
    fits("WTB lavender soap", "Soap - Lavender", true);
    fits("WTB paralysis poison", "Paralysis Poison Recipe", false);
    fits("WTB a recipe for vegetable soup", "Cooking Recipe: Vegetable Soup", true);
    fits("WTB garlic", "Garlic Bread", false);
    fits("WTB some flour", "Sack of Flour", true);
    if (Requests::Best({ "sword" }, { "Test Sword", "Iron Sword", "Sword" }) != 2 || Requests::Best({ "sword" }, { "Test Sword", "Iron Dagger", "Iron Sword" }) != 2 || Requests::Best({ "sword" }, { "Test Sword" }) != std::string::npos) ++bad, std::cout << "WRONG: the best of them\n";
    const auto ad = [&](const char* a_text, bool a_want) {
        if (Requests::Offers(a_text) == a_want) return;
        ++bad;
        std::cout << "WRONG: ad? \"" << a_text << "\"\n";
    };
    ad("Psst, I have a steel dagger for sale, 40 gold, just for you.", true);
    ad("Come by my shop, big discount today", true);
    ad("I owe you 50 gold, do not think I forgot", false);
    ad("They would sell you out for a bottle of mead", false);
    ad("Do not trust him, he is lying about the toll", false);
    const auto deal = [&](const char* a_text, bool a_agreed, int a_gold, const char* a_rest) {   // 2.3.0: DealsCore.h
        const auto o = DealsCore::Read(a_text);
        if (o.agreed == a_agreed && o.gold == a_gold && o.rest == a_rest) return;
        ++bad;
        std::cout << "WRONG: \"" << a_text << "\": " << o.agreed << " " << o.gold << " [" << o.rest << "]\n";
    };
    deal("Ysolda: 80?\nHod: 95.\nDEAL: 90", true, 90, "Ysolda: 80?\nHod: 95.\n");
    deal("Ysolda: Deal: we should talk\nNO DEAL", false, 0, "Ysolda: Deal: we should talk\n");
    deal("a: x\n**DEAL: 1,200 gold**", true, 1200, "a: x\n");
    deal("a: x\nNo deal.", false, 0, "a: x\n");
    deal("a: no deal with you, ever", false, 0, "a: no deal with you, ever\n");
    if (DealsCore::Price(0, 40, 60) != 50 || DealsCore::Price(9000, 40, 60) != 120 || DealsCore::Price(1, 40, 60) != 20 || DealsCore::Price(55, 60, 40) != 55) ++bad, std::cout << "WRONG: prices\n";
    std::cout << (bad ? "" : "all right\n");
    return bad ? 1 : 0;
}
