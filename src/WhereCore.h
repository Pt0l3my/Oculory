#pragma once
// Whereabouts (2.3.0), the part without the game: how openly somebody shows where they are, and when words give away a
// place that was kept back. Tested on its own (tests/live/where.cpp).
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <string>

namespace WhereCore
{
    enum Share : int { kPrivate = 0, kFriends = 1, kPublic = 2 };
    inline const char* NameOf(int a_s) { return a_s <= kPrivate ? "private" : a_s == kFriends ? "friends" : "public"; }
    inline int FromName(const std::string& a_s, int a_else) { return a_s == "private" ? kPrivate : a_s == "friends" ? kFriends : a_s == "public" ? kPublic : a_else; }

    inline std::uint32_t Hash(const std::string& a_s)   // the same in every session
    {
        std::uint32_t h = 2166136261u;
        for (const char c : a_s) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        return h ^ (h >> 15);
    }
    inline bool Has(const std::string& a_low, std::initializer_list<const char*> a_words)
    {
        return std::any_of(a_words.begin(), a_words.end(), [&](const char* w) { return a_low.find(w) != std::string::npos; });
    }
    // What somebody of this role would have chosen: a shop wants to be found, a thief does not. a_roll 0 to 99.
    inline int Choice(const std::string& a_lowRole, const std::string& a_group, std::uint32_t a_roll)
    {
        int open = 45, friends = 40;
        if (Has(a_lowRole, { "thief", "thieves", "assassin", "brotherhood", "nightingale", "fence", "smuggler", "vampire", "agent", "spy", "bandit", "skooma", "fugitive" })) open = 4, friends = 16;
        else if (Has(a_lowRole, { "innkeep", "merchant", "smith", "apothecary", "trader", "shop", "bard", "general goods", "tailor", "fletcher", "court", "steward" }) || a_group == "trader" || a_group == "questgiver") open = 76, friends = 19;
        else if (a_group == "court") open = 60, friends = 25;
        const int roll = static_cast<int>(a_roll % 100);
        return roll < open ? kPublic : roll < open + friends ? kFriends : kPrivate;
    }

    inline bool Word(const std::string& a_low, const std::string& a_word)   // as words of its own; both in small letters
    {
        if (a_word.size() < 4) return false;
        const auto letter = [&](std::size_t i) { return i < a_low.size() && (std::isalnum(static_cast<unsigned char>(a_low[i])) || static_cast<unsigned char>(a_low[i]) >= 0x80); };
        for (auto at = a_low.find(a_word); at != std::string::npos; at = a_low.find(a_word, at + 1)) {
            if ((!at || !letter(at - 1)) && !letter(at + a_word.size())) return true;
        }
        return false;
    }
    // Whether words (small letters) give away where somebody is: they name the place, or the town, and it is not where
    // everybody knows them to live and work ("Hulda is at the Bannered Mare" tells nobody anything).
    inline bool GivesAway(const std::string& a_low, const std::string& a_place, const std::string& a_town, const std::string& a_homePlace, const std::string& a_homeTown)
    {
        const auto bare = [](std::string s) { return s.rfind("the ", 0) == 0 ? s.substr(4) : s; };
        const auto place = bare(a_place), town = bare(a_town);
        if (place != bare(a_homePlace) && place != bare(a_homeTown) && Word(a_low, place)) return true;
        return town != bare(a_homeTown) && town != bare(a_homePlace) && Word(a_low, town);
    }
}
