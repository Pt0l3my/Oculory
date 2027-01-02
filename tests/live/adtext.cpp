// AdText.h on its own: ads in plain words, the things in them, and which of the game's things those are.
// g++ -std=c++20 -Isrc tests/live/adtext.cpp -o adtext && ./adtext
#include "AdText.h"

#include <iostream>

int main()
{
    int bad = 0;
    std::vector<AdText::Good> goods;
    AdText::Names all;
    std::uint32_t form = 0x100;
    for (const auto& [name, worth] : std::initializer_list<std::pair<const char*, int>>{ { "Iron Dagger", 10 }, { "Steel Dagger", 18 }, { "Iron Arrow", 1 }, { "Steel Arrow", 2 }, { "Iron Sword", 25 }, { "Steel Sword", 45 }, { "Sweetroll", 4 }, { "Apple Pie", 5 }, { "Baked Potato", 2 }, { "Red Apple", 3 },
             { "Lavender", 1 }, { "Deathbell", 4 }, { "Iron Ore", 2 }, { "Ebony Ore", 60 }, { "Corundum Ore", 20 }, { "Ebony Ingot", 150 }, { "Steel Ingot", 20 }, { "Firewood", 5 }, { "Honey Nut Treat", 2 }, { "Goat Cheese Wheel", 8 }, { "Potion of Minor Healing", 17 }, { "Potion of Ultimate Healing", 251 },
             { "Paralysis Poison", 160 }, { "Horse Hide", 15 }, { "Wolf Pelt", 10 }, { "Black-Briar Mead", 25 }, { "Nord Mead", 5 }, { "Hunting Bow", 50 }, { "Leather Strips", 3 }, { "Fine Clothes", 50 }, { "Wheat", 5 }, { "Cabbage", 2 }, { "Silver Necklace", 60 }, { "Gold Necklace", 120 }, { "Salt Pile", 2 }, { "Skooma", 50 },
             { "Steel Armor", 275 }, { "Venison Chop", 5 }, { "Ale", 5 }, { "Spell Tome: Fireball", 332 }, { "Copper and Ruby Circlet", 85 }, { "Raw Beef", 4 },
             { "Soap - Lavender", 6 }, { "Soap - Honey", 6 }, { "Garlic", 1 }, { "Garlic Bread", 3 }, { "Potato Bread", 3 }, { "Potato", 1 }, { "Leather", 10 }, { "Paralysis Poison Recipe", 30 }, { "Cooking Recipe: Vegetable Soup", 12 }, { "Vegetable Soup", 6 }, { "Sorcery Tome II: Firebolt", 90 },
             { "Bread and Butter Pudding", 5 }, { "Potion of Invisibility", 200 }, { "Iron Ingot", 7 }, { "Silver Ingot", 50 }, { "Sack of Flour", 5 }, { "Mammoth Tusk", 150 }, { "Fire Salts", 50 }, { "Iron Sword Stand", 40 }, { "Horker Meat", 3 }, { "Chamber Pot", 2 }, { "Mercenary Boots", 40 }, { "Winter's End", 13 }, { "Dwemer Gear", 10 }, { "Broken Piece", 5 } }) {
        goods.push_back(AdText::GoodOf(name, form++, worth));
        all.Add(name, goods.back().form);
    }
    std::unordered_map<std::uint32_t, std::string> names;
    const auto find = [&](const AdText::Thing& t) -> const AdText::Good* {
        if (t.form) for (const auto& g : goods) if (g.form == t.form) return &g;
        return AdText::Match(t, [&](const std::string&, auto f) { for (const auto& g : goods) f(g); }, [&](const std::string& w) { return all.words.contains(w); }).good;
    };
    const auto say = [&](const AdText::Good* g) {
        std::string s;
        if (g) for (const auto& w : g->words) s += (s.empty() ? "" : " ") + w;
        return s;
    };
    // what comes out, as "2 iron dagger@10, ..."
    const auto ad = [&](const char* a_text, int a_mode, const std::string& a_want) {
        const auto a = AdText::Read(a_text, { &all });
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
    ad("WTS iron daggers and arrows. 10g and 1g. Alvor made them, blame Alvor.", 1, "iron dagger@10, iron arrow@1");
    ad("WTS 3x Lavender + 2x Deathbell. Picked by Hod. 14 septims per set, final.", 1, "3 lavender@0, 2 deathbell@0 =14");
    ad("WTB ore for Adrianne. Today if possible. Paying 21 gold per piece. She is waiting.", 2, "corundum ore@21");
    ad("WTB grain and veg for Hulda. paying 6/piece.", 2, "wheat@6, cabbage@6");
    ad("WTS fresh pies and sweetrolls at the market. 6g each. Nazeem may not have any!", 1, "apple pie@6, sweetroll@6");
    ad("WTS five bundles of seasoned firewood. 15 septims each. Ask Gerdur.", 1, "5 firewood@15");
    ad("WTS custom steel blades, honed on a real stone unlike some. prices in person", 1, "steel sword@0");
    ad("WTS genuine ebony ore from the hills, don't ask me which hills", 1, "ebony ore@0");
    ad("WTS Honey-Nut Treats and fine goat cheese. 3-8 septims. lunch is solved", 1, "honey nut treat@3, goat cheese wheel@3");
    ad("WTS healing potions, 1,200 gold for the strong stuff!", 1, "potion ultimate healing@1200");
    ad("WTS paralysis poisons. 150g per vial. For skeevers, obviously.", 1, "paralysi poison@150");
    ad("WTS Steel Ingot x4, 22 gold each. Fresh in today.", 1, "4 steel ingot@22");
    ad("WTS steel sword 45g, steel dagger 18g, hunting bow 50g", 1, "steel sword@45, steel dagger@18, hunting bow@50");
    ad("WTB leather strips, 4 gold each, need 12", 2, "leather strip@4");
    ad("WTB 5 ebony ingots, paying well", 2, "5 ebony ingot@0");
    ad("Fresh from the forge! WTS steel ingots", 1, "steel ingot@0");
    ad("WTS rooms @ The Bannered Mare, 10 gold/night, breakfast + one story from Hulda.", 1, "room@10");
    ad("WTS warm beds at the Frozen Hearth! 10 gold includes stew. Mind the step!", 1, "room@10");
    ad("Rooms for rent at the Sleeping Giant Inn, 10 gold a night! Food, mead and rumours.", 1, "room@10");
    ad("WTS Adept Archery training. 1000g. Faendal swears by it.", 1, "training@1000");
    ad("Carriage rides from Whiterun to every hold! Fair fares.", 1, "ride@0");
    ad("Sword for hire, 500 gold. Find me at the Drunken Huntsman.", 1, "hire@500");
    ad("that sword was ugly and cost me 200 gold", 0, "");
    ad("200 gold for a sweetroll? you gotta lower that price", 0, "");
    ad("WTS a horse, 1000 gold, strong and stubborn", 1, "");   // no horse in anybody's pack, and no horse hide either
    ad("WTS my cousin. 5 gold. he snores", 1, "");
    ad("WTS cabbages, no slugs in them unlike some farms in Rorikstead, ask nicely", 1, "cabbage@0");
    ad("caught him selling fake ebony. WTS healing potions 17g", 1, "potion minor healing@17");
    ad("WTS ale \xF0\x9F\x8D\xBA 6g!", 1, "ale@6");
    ad("WTS 10 iron arrows for 2k", 1, "10 iron arrow@2000");
    // 2.7.1: the thing named, not one that only has the word in it
    ad("WTS Lavender, 2 gold a bunch", 1, "lavender@2");
    ad("WTS lavender soap, 6g. Smells of summer.", 1, "soap lavender@6");
    ad("WTS Soap - Lavender, 6 gold", 1, "soap lavender@6");
    ad("WTS garlic, 1g each. keeps vampires away", 1, "garlic@1");
    ad("WTS potatoes, 1 gold each", 1, "potato@1");
    ad("WTS leather, 10g", 1, "leather@10");
    ad("WTS Paralysis Poison, 160g", 1, "paralysi poison@160");
    ad("WTS a recipe for paralysis poison, 30 gold", 1, "paralysi poison recipe@30");
    ad("WTS Cooking Recipe: Vegetable Soup, 12g", 1, "cooking recipe vegetable soup@12");
    ad("WTS vegetable soup, 6g a bowl", 1, "vegetable soup@6");
    ad("WTS bread and butter pudding, 5g", 1, "bread and butter pudding@5");
    ad("WTS 2 Potion of Invisibility, 200g each. No refunds, I can't find you either.", 1, "2 potion invisibility@200");
    ad("WTS iron ingots, 7 gold each. carrying them home is free training", 1, "iron ingot@7");
    ad("WTS quiet chambers above the smithy, 12 gold a night", 1, "room@12");
    ad("WTS mining expertise, 80 gold a day", 1, "training@80");
    ad("WTS chamber pots, 2g", 1, "chamber pot@2");
    ad("WTS mercenary boots, 40 gold", 1, "mercenary boot@40");
    ad("WTS fireproof cloaks, 90g", 1, "");                      // nothing of the kind: no card
    ad("WTS garlic rolls and mammoth cheese, 5g each", 1, "");   // a garlic is no garlic roll
    ad("WTS flour and silver, 5g and 50g", 1, "sack flour@5, silver ingot@50");
    ad("WTS Horker Meat, 2 gold each, smoked this morning", 1, "horker meat@2");   // not the beef on the same shelf
    ad("WTS Elixir of Invisibility, 200g", 1, "potion invisibility@200");   // 2.9.7: called by another name
    ad("WTS Deathbell potions, 4g each", 1, "deathbell@4");                 // 2.9.7: by what it is made of
    ad("WTS horse hides, 15g each", 1, "horse hide@15");
    ad("WTS an iron sword stand, 40g", 1, "iron sword stand@40");
    ad("WTS honed steel swords, 45 gold", 1, "steel sword@45");
    ad("WTS odds and ends, a box of corks, bits and pieces", 1, "");   // words for anything name nothing
    ad("WTB old draugr gear, or any other stuff you have", 2, "");
    ad("WTB fire salts, 50 gold each", 2, "fire salt@50");
    for (const auto& [text, vague] : std::initializer_list<std::pair<const char*, bool>>{ { "WTS good stuff, ask for a list", true }, { "WTS everything on the shelf, 20% off", true }, { "WTS odds and ends, bits and pieces", true }, { "WTS my cousin, he snores", false }, { "WTS lavender candles", false } }) {
        if (AdText::Vague(AdText::Read(text, { &all })) != vague) ++bad, std::cout << "WRONG vague: " << text << "\n";
    }
    for (const auto& [name, ok] : std::initializer_list<std::pair<const char*, bool>>{ { "Test Crafting Points", false }, { "Smithing Research Points", false }, { "xx_marker", false }, { "Dummy Coin", false }, { "Iron Dagger", true }, { "Bone Arrow Point", true }, { "Attestation of Honor", true } }) {
        if (Requests::Sellable(name) != ok) ++bad, std::cout << "WRONG for the market: " << name << "\n";
    }
    const auto shares = AdText::Shares(14, { { 1, 3 }, { 4, 2 } });
    if (shares != std::vector<int>{ 1, 5 }) ++bad, std::cout << "WRONG shares " << shares[0] << " " << shares[1] << "\n";
    std::cout << (bad ? "ads: " + std::to_string(bad) + " wrong\n" : "ads: all right\n");
    return bad ? 1 : 0;
}
