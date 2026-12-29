// AdText.h on its own: ads in plain words, the things in them, and which of the game's things those are.
// g++ -std=c++20 -Isrc tests/live/adtext.cpp -o adtext && ./adtext
#include "AdText.h"

#include <iostream>

int main()
{
    int bad = 0;
    std::vector<AdText::Good> goods;
    std::uint32_t form = 0x100;
    for (const auto& [name, worth] : std::initializer_list<std::pair<const char*, int>>{ { "Iron Dagger", 10 }, { "Steel Dagger", 18 }, { "Iron Arrow", 1 }, { "Steel Arrow", 2 }, { "Iron Sword", 25 }, { "Steel Sword", 45 }, { "Sweetroll", 4 }, { "Apple Pie", 5 }, { "Baked Potato", 2 }, { "Red Apple", 3 },
             { "Lavender", 1 }, { "Deathbell", 4 }, { "Iron Ore", 2 }, { "Ebony Ore", 60 }, { "Corundum Ore", 20 }, { "Ebony Ingot", 150 }, { "Steel Ingot", 20 }, { "Firewood", 5 }, { "Honey Nut Treat", 2 }, { "Goat Cheese Wheel", 8 }, { "Potion of Minor Healing", 17 }, { "Potion of Ultimate Healing", 251 },
             { "Paralysis Poison", 160 }, { "Horse Hide", 15 }, { "Wolf Pelt", 10 }, { "Black-Briar Mead", 25 }, { "Nord Mead", 5 }, { "Hunting Bow", 50 }, { "Leather Strips", 3 }, { "Fine Clothes", 50 }, { "Wheat", 5 }, { "Cabbage", 2 }, { "Silver Necklace", 60 }, { "Gold Necklace", 120 }, { "Salt Pile", 2 }, { "Skooma", 50 },
             { "Steel Armor", 275 }, { "Venison Chop", 5 }, { "Ale", 5 }, { "Spell Tome: Fireball", 332 }, { "Copper and Ruby Circlet", 85 }, { "Raw Beef", 4 } }) goods.push_back(AdText::GoodOf(name, form++, worth));
    std::unordered_map<std::uint32_t, std::string> names;
    const auto find = [&](const AdText::Thing& t) {
        return AdText::Match(t, [&](const std::string&, auto f) { for (const auto& g : goods) f(g); });
    };
    const auto say = [&](const AdText::Good* g) {
        std::string s;
        if (g) for (const auto& w : g->words) s += (s.empty() ? "" : " ") + w;
        return s;
    };
    // what comes out, as "2 iron dagger@10, ..."
    const auto ad = [&](const char* a_text, int a_mode, const std::string& a_want) {
        const auto a = AdText::Read(a_text);
        std::string got = a.service.empty() ? "" : a.service + "@" + std::to_string(a.price);
        for (const auto& t : a.things) {
            const auto* g = find(t);
            if (!g) continue;
            got += (got.empty() ? "" : ", ") + (t.qty ? std::to_string(t.qty) + " " : std::string{}) + say(g) + "@" + std::to_string(t.price);
        }
        if (a.total) got += " =" + std::to_string(a.total);
        if (got == a_want && a.mode == a_mode) return;
        ++bad;
        std::cout << "WRONG: \"" << a_text << "\"\n   got  " << a.mode << " " << got << "\n   want " << a_mode << " " << a_want << "\n";
    };
    ad("WTS iron daggers and arrows. 10g and 1g. good enough for any novice.", 1, "iron dagger@10, iron arrow@1");
    ad("WTS 3x Lavender + 2x Deathbell. Still in Whiterun. 14 septims per set, no lowballing.", 1, "3 lavender@0, 2 deathbell@0 =14");
    ad("WTB ore for forge work. Need it ASAP. Paying 21 gold per piece. My anvil is ready.", 2, "corundum ore@21");
    ad("WTB grain and veg ASAP for the Bannered Mare. paying 6/piece.", 2, "wheat@6, cabbage@6");
    ad("WTS fresh baked pies and sweetrolls at the market. 6g each. Better than any city filth!", 1, "apple pie@6, sweetroll@6");
    ad("WTS five bundles of seasoned firewood. 15 septims each. Dry pine.", 1, "5 firewood@15");
    ad("WTS custom steel blades, forged here and not that slag you get elsewhere. DM for prices", 1, "steel sword@0");
    ad("WTS genuine ebony ore from the Reach, don't let some hack sell u charcoal", 1, "ebony ore@0");
    ad("WTS Honey-Nut Treats and fine goat cheese. 3-8 septims. perfect for a long road", 1, "honey nut treat@3, goat cheese wheel@3");
    ad("WTS healing potions, 1,200 gold for the strong stuff!", 1, "potion of ultimate healing@1200");
    ad("WTS paralysis poisons. 150g per vial. Professional grade, no residue.", 1, "paralysi poison@150");
    ad("WTS Steel Ingot x4, 22 gold each. Fresh in today.", 1, "4 steel ingot@22");
    ad("WTS steel sword 45g, steel dagger 18g, hunting bow 50g", 1, "steel sword@45, steel dagger@18, hunting bow@50");
    ad("WTB leather strips, 4 gold each, need 12", 2, "leather strip@4");
    ad("WTB 5 ebony ingots, paying well", 2, "5 ebony ingot@0");
    ad("Fresh from the forge! WTS steel ingots", 1, "steel ingot@0");
    ad("WTS rooms @ The Bannered Mare, 10 gold/night, includes food, mead + latest rumours.", 1, "room@10");
    ad("WTS warm beds at the Frozen Hearth! 10 gold includes food. Don't freeze out there!", 1, "room@10");
    ad("Rooms for rent at the Sleeping Giant Inn, 10 gold a night! Food, mead and rumours.", 1, "room@10");
    ad("WTS Master One-handed training. 1000g. Learn to hit something for once.", 1, "training@1000");
    ad("Carriage rides from Whiterun to every hold! Fair fares.", 1, "ride@0");
    ad("Sword for hire, 500 gold. Find me at the Drunken Huntsman.", 1, "hire@500");
    ad("that sword was ugly and cost me 200 gold", 0, "");
    ad("200 gold for a sweetroll? you gotta lower that price", 0, "");
    ad("WTS a horse, 1000 gold, strong and stubborn", 1, "");   // no horse in anybody's pack, and no horse hide either
    ad("WTS my cousin. 5 gold. he snores", 1, "");
    ad("WTS cabbages, no wilted leaves here unlike some merchants in Riften, DM for prices", 1, "cabbage@0");
    ad("caught him selling fake ebony. WTS healing potions 17g", 1, "potion of minor healing@17");
    ad("WTS ale \xF0\x9F\x8D\xBA 6g!", 1, "ale@6");
    ad("WTS 10 iron arrows for 2k", 1, "10 iron arrow@2000");
    const auto shares = AdText::Shares(14, { { 1, 3 }, { 4, 2 } });
    if (shares != std::vector<int>{ 1, 5 }) ++bad, std::cout << "WRONG shares " << shares[0] << " " << shares[1] << "\n";
    std::cout << (bad ? "ads: " + std::to_string(bad) + " wrong\n" : "ads: all right\n");
    return bad ? 1 : 0;
}
