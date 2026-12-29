#pragma once

#include "Requests.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <unordered_map>
#include <utility>

// What an ad in plain words offers or asks for (2.6.0): the things in it with how many and for how much, or the service,
// and which of the game's things those are, so that the post gets its trade card whoever wrote it. Plain text only:
// tests/live/adtext.cpp runs it.
namespace AdText
{
    struct Thing
    {
        std::vector<std::string> words;   // small letters, singular, without what only praises it
        int qty = 0;     // 0: not said
        int price = 0;   // each; 0: not said
        bool first = false;   // right after WTS or WTB
    };
    struct Ad
    {
        int mode = 0;          // 1 sells, 2 buys
        std::string service;   // room, training, ride, hire
        int price = 0;         // the service's
        std::vector<Thing> things;
        int total = 0;         // a price for all of them together
    };

    inline bool In(const std::string& a_word, std::initializer_list<std::string_view> a_of) { return std::find(a_of.begin(), a_of.end(), a_word) != a_of.end(); }
    inline std::string Low(std::string_view a_text)
    {
        std::string out;
        for (const char c : a_text) out += static_cast<char>(static_cast<unsigned char>(c) < 0x80 ? std::tolower(static_cast<unsigned char>(c)) : c);
        return out;
    }
    // Where a_word stands on its own in a_low, or npos.
    inline std::size_t Find(const std::string& a_low, std::string_view a_word, std::size_t a_from = 0)
    {
        const auto letter = [&](std::size_t i) { return i < a_low.size() && std::isalnum(static_cast<unsigned char>(a_low[i])); };
        for (auto i = a_low.find(a_word, a_from); i != std::string::npos; i = a_low.find(a_word, i + 1)) {
            if (!(i > 0 && letter(i - 1)) && !letter(i + a_word.size())) return i;
        }
        return std::string::npos;
    }

    struct Price
    {
        int gold = 0;
        std::size_t at = 0, end = 0;
        bool all = false;   // for the lot of it
    };
    // "10g each", "for 40 septims per set", "1,200 gold", "8/piece", "1.5k", "50-200g" (the lower).
    inline std::vector<Price> Prices(const std::string& a_low)
    {
        std::vector<Price> out;
        const auto digit = [&](std::size_t i) { return i < a_low.size() && a_low[i] >= '0' && a_low[i] <= '9'; };
        for (std::size_t i = 0; i < a_low.size();) {
            if (!digit(i) || (i > 0 && (std::isalpha(static_cast<unsigned char>(a_low[i - 1])) || a_low[i - 1] == '#'))) {
                ++i;
                continue;
            }
            const auto at = i;
            double n = 0;
            const auto number = [&] {
                double v = 0;
                while (digit(i) || (i < a_low.size() && a_low[i] == ',' && digit(i + 1) && digit(i + 2) && digit(i + 3) && !digit(i + 4))) {
                    if (a_low[i] != ',') v = v * 10 + (a_low[i] - '0');
                    ++i;
                }
                if (i + 1 < a_low.size() && a_low[i] == '.' && digit(i + 1)) {
                    double f = 0.1;
                    for (++i; digit(i); ++i, f /= 10) v += (a_low[i] - '0') * f;
                }
                if (i < a_low.size() && a_low[i] == 'k' && !(i + 1 < a_low.size() && std::isalpha(static_cast<unsigned char>(a_low[i + 1])))) v *= 1000, ++i;
                return v;
            };
            n = number();
            auto j = i;
            while (j < a_low.size() && a_low[j] == ' ') ++j;
            if (j < a_low.size() && (a_low[j] == '-' || a_low.compare(j, 3, "\xE2\x80\x93") == 0)) {   // a range
                auto k = j + (a_low[j] == '-' ? 1 : 3);
                while (k < a_low.size() && a_low[k] == ' ') ++k;
                if (digit(k)) i = k, number(), j = i;
                while (j < a_low.size() && a_low[j] == ' ') ++j;
            }
            std::string unit;
            for (auto k = j; k < a_low.size() && std::isalpha(static_cast<unsigned char>(a_low[k])); ++k) unit += a_low[k];
            const bool money = In(unit, { "g", "gp", "gold", "septim", "septims", "coin", "coins", "drake", "drakes" });
            const bool slash = j < a_low.size() && a_low[j] == '/';
            const auto before = a_low.substr(at >= 12 ? at - 12 : 0, std::min<std::size_t>(at, 12));
            const bool paying = !money && unit != "x" && (before.ends_with("for ") || before.ends_with("paying ") || before.ends_with("pay ") || before.ends_with("price: ") || before.ends_with("only ") || before.ends_with("@ ")) &&
                                (unit.empty() || In(unit, { "each", "a", "per", "or", "and", "firm", "obo", "apiece" }));
            if (!money && !slash && !paying) continue;
            Price p{ std::clamp(static_cast<int>(std::lround(n)), 0, 1000000), at, money ? j + unit.size() : i };
            const auto tail = a_low.substr(p.end, 24);
            for (const char* w : { "per set", "a set", "/set", "per lot", "a lot", "/lot", "for all", "for the lot", "for the set", "for both", "all together", "per bundle", "a bundle", "/bundle", "takes all", "takes the lot" }) {
                if (const auto k = tail.find(w); k != std::string::npos && k <= 2) p.all = true;
            }
            i = std::max(i, p.end);
            if (p.gold > 0) out.push_back(p);
        }
        return out;
    }

    // The words of one thing of a list, with how many. Words that only praise are gone.
    inline Thing ThingOf(std::string a_part)
    {
        Thing t;
        static const std::unordered_map<std::string, int> kNumbers = { { "a", 1 }, { "an", 1 }, { "one", 1 }, { "two", 2 }, { "three", 3 }, { "four", 4 }, { "five", 5 }, { "six", 6 }, { "seven", 7 }, { "eight", 8 }, { "nine", 9 }, { "ten", 10 }, { "dozen", 12 }, { "twenty", 20 } };
        // "3x", "x3", "3 of"
        for (std::size_t i = 0; i < a_part.size() && !t.qty; ++i) {
            if (!std::isdigit(static_cast<unsigned char>(a_part[i]))) continue;
            std::size_t e = i;
            while (e < a_part.size() && std::isdigit(static_cast<unsigned char>(a_part[e]))) ++e;
            if (e - i <= 3) t.qty = std::atoi(a_part.substr(i, e - i).c_str());
            a_part.erase(i > 0 && a_part[i - 1] == 'x' ? i - 1 : i, e - i + (i > 0 && a_part[i - 1] == 'x' ? 1 : 0) + (e < a_part.size() && a_part[e] == 'x' ? 1 : 0));
        }
        // "half-repaired" is two words, "Horker's" one
        auto words = Requests::Words(a_part);
        while (!words.empty() && !t.qty && kNumbers.contains(words.front())) {
            const auto n = kNumbers.at(words.front());
            if (n > 1) t.qty = n;
            words.erase(words.begin());
        }
        for (std::size_t i = 0; i < words.size(); ++i) {   // "bundles of firewood", "a selection of salts"
            if (words[i] == "of" && i > 0 && In(words[i - 1], { "bundle", "set", "pair", "bottle", "vial", "crate", "barrel", "sack", "bag", "stack", "piece", "slab", "loaf", "wheel", "jar", "pile", "load", "selection", "variety", "assortment", "collection", "supply", "batch", "couple", "handful", "lot", "bunch", "basket", "box", "case", "keg", "round", "cart", "cartload", "plenty", "stock", "dozen" })) {
                words.erase(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(i) + 1);
                i = 0;
            }
        }
        for (const auto& w : words) {
            if (std::none_of(w.begin(), w.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || (static_cast<unsigned char>(c) >= 0xC3 && static_cast<unsigned char>(c) <= 0xDF); })) continue;   // an emoji
            if (In(w, { "a", "an", "the", "some", "my", "our", "your", "any", "few", "fine", "fresh", "freshly", "good", "quality", "high", "grade", "genuine", "authentic", "rare", "premium", "nice", "best", "warm", "hot", "cheap", "new", "used", "spare", "extra", "assorted", "mixed", "various", "curated", "special", "basic", "simple", "sturdy", "proper", "finest", "real",
                      "very", "well", "made", "baked", "homemade", "handmade", "custom", "local", "lovely", "decent", "sharp", "strong", "old", "vintage", "just", "only", "still", "also", "more", "x", "no", "cap", "really", "couple", "one", "of", "or", "and", "plus", "got", "have", "selling", "sale", "for", "need", "asap", "please", "pls", "seasoned", "refined", "proper", "ancient" })) continue;
            t.words.push_back(w);
        }
        if (t.words.size() > 6) t.words.resize(6);
        return t;
    }

    inline Ad Read(const std::string& a_text)
    {
        Ad ad;
        auto low = Low(a_text);
        for (const char* d : { "\xE2\x80\x99", "\xE2\x80\x98" }) {   // the curly apostrophes
            for (std::size_t i; (i = low.find(d)) != std::string::npos;) low.replace(i, 3, "'");
        }
        std::size_t at = std::string::npos;
        const auto spot = [&](std::initializer_list<std::string_view> a_of, int a_mode) {
            for (const auto w : a_of) {
                if (const auto i = Find(low, w); i != std::string::npos && (at == std::string::npos || i + w.size() < at)) at = i + w.size(), ad.mode = a_mode;
            }
        };
        spot({ "wts", "for sale:", "selling", "i sell", "we sell", "now in stock:", "in stock:" }, 1);
        if (!ad.mode || Find(low, "wtb") != std::string::npos) {
            const auto was = ad.mode;
            const auto had = at;
            at = std::string::npos;
            spot({ "wtb", "looking to buy", "want to buy", "buying", "will buy", "in need of" }, 2);
            if (at == std::string::npos) at = had, ad.mode = was;
        }
        if (const auto i = Find(low, "wts"); i != std::string::npos && ad.mode == 1) at = i + 3;   // "caught selling fake ebony. WTS potions"
        const auto prices = Prices(low);
        const auto any = [&](std::initializer_list<std::string_view> a_of) { return std::any_of(a_of.begin(), a_of.end(), [&](std::string_view w) { return Find(low, w) != std::string::npos; }); };
        if (ad.mode != 2) {   // a service, with or without WTS
            if (any({ "training", "lessons", "train you", "teach you", "i train", "i teach" })) ad.service = "training";
            else if (any({ "carriage", "carriage ride", "carriage rides", "cart rides", "rides to", "ferry", "boat to", "passage to" })) ad.service = "ride";
            else if (any({ "room", "rooms", "warm beds", "a bed", "beds for", "warm bed" }) && any({ "night", "rent", "inn", "bed", "beds", "rooms", "sleep", "stay" })) ad.service = "room";
            else if (any({ "sword for hire", "blade for hire", "for hire", "sellsword", "bodyguard", "mercenary" }) && any({ "hire", "gold", "g", "coin", "septims", "protection" })) ad.service = "hire";
            if (!ad.service.empty()) {
                ad.price = prices.empty() ? 0 : prices.front().gold;
                if (!ad.mode) ad.mode = 1;
                return ad;
            }
        }
        if (at == std::string::npos) return ad = {};
        // The list: from there to the end of the sentence, without the prices, cut where the thing ends and the talk begins.
        const auto stop = [&] {
            for (auto i = at; i < low.size(); ++i) {
                const char c = low[i];
                if ((c == '.' && !(i + 1 < low.size() && std::isdigit(static_cast<unsigned char>(low[i + 1])))) || c == '\n' || c == '#' || c == '(' || ((c == '!' || c == '?') && i > at + 6)) return i;
            }
            return low.size();
        }();
        std::vector<std::pair<std::string, std::pair<std::size_t, std::size_t>>> parts;
        std::size_t from = at;
        const auto cut = [&](std::size_t a_end, std::size_t a_next) {
            if (a_end > from) parts.push_back({ low.substr(from, a_end - from), { from, a_end } });
            from = a_next;
        };
        for (auto i = at; i < stop; ++i) {
            const char c = low[i];
            if (c == ',' && i + 1 < stop && std::isdigit(static_cast<unsigned char>(low[i + 1])) && i > at && std::isdigit(static_cast<unsigned char>(low[i - 1]))) continue;
            if (c == ',' || c == '+' || c == ';' || c == '&' || c == '|') cut(i, i + 1);
            else if (low.compare(i, 5, " and ") == 0) cut(i, i + 5), i += 3;
            else if (low.compare(i, 6, " plus ") == 0) cut(i, i + 6), i += 4;
        }
        cut(stop, stop);
        bool first = true;
        for (auto& [part, span] : parts) {
            auto text = part;
            for (const char* w : { " for ", " at ", " from ", " in ", " with ", " that ", " to ", " @", " - ", " \xE2\x80\x94", " \xE2\x80\x93", " paying ", " before ", " by ", " on ", " who ", " so ", " only ", " because ", " near ", " asap", " (", "\"" }) {
                if (const auto i = text.find(w, 1); i != std::string::npos && !(std::string_view(w) == "\"" && i < 8)) text.resize(i);
            }
            for (const auto& p : prices) {   // the price is not part of its name
                if (p.at >= span.first && p.at < span.first + text.size()) text.resize(p.at - span.first);
            }
            std::erase(text, '"');
            auto t = ThingOf(text);
            const bool lead = std::exchange(first, false);
            if (t.words.empty() || (!lead && t.words.size() > 4)) continue;
            t.first = lead;
            for (const auto& p : prices) {
                if (!p.all && p.at >= span.first && p.at < span.second) t.price = p.gold;
            }
            ad.things.push_back(std::move(t));
            if (ad.things.size() >= 6) break;
        }
        const bool none = std::none_of(ad.things.begin(), ad.things.end(), [](const Thing& t) { return t.price > 0; });
        std::vector<int> loose;   // prices told apart from the things
        for (const auto& p : prices) {
            if (!p.all) loose.push_back(p.gold);
        }
        if (none && loose.size() >= ad.things.size()) {
            for (std::size_t i = 0; i < ad.things.size(); ++i) ad.things[i].price = loose[i];
        } else if (!loose.empty()) {
            for (auto& t : ad.things) {
                if (!t.price) t.price = loose.back();
            }
        } else if (!prices.empty()) {
            if (ad.things.size() > 1) ad.total = prices.front().gold;
            else if (!ad.things.empty()) ad.things.front().price = prices.front().gold;
        }
        return ad;
    }

    // ---- which of the game's things ---------------------------------------------------------------------------------------
    struct Good
    {
        std::vector<std::string> words;
        std::string head;
        std::uint32_t form = 0;
        int worth = 0;
        int have = 0;   // from somebody's own stock
    };
    inline std::string Head(const std::vector<std::string>& a_words)
    {
        if (a_words.empty()) return {};
        if (const auto of = std::find(a_words.begin(), a_words.end(), "of"); of != a_words.end() && of != a_words.begin()) return *(of - 1);
        return a_words.back();
    }
    inline Good GoodOf(const std::string& a_name, std::uint32_t a_form, int a_worth)
    {
        Good g{ Requests::Words(a_name), {}, a_form, a_worth };
        g.head = Head(g.words);
        return g;
    }
    // What people call a thing the game knows by another name.
    inline std::string Called(const std::string& a_word)
    {
        static const std::unordered_map<std::string, std::string> kCalled = { { "blade", "sword" }, { "meat", "beef" }, { "jewelry", "necklace" }, { "jewellery", "necklace" }, { "trinket", "ring" }, { "pie", "pie" }, { "cake", "sweetroll" }, { "pastry", "sweetroll" }, { "tart", "crostata" }, { "treat", "treat" },
            { "vegetable", "cabbage" }, { "veg", "cabbage" }, { "veggie", "cabbage" }, { "grain", "wheat" }, { "flour", "flour" }, { "fur", "pelt" }, { "hide", "hide" }, { "booze", "mead" }, { "brew", "ale" }, { "liquor", "mead" }, { "salve", "potion" }, { "remedy", "potion" }, { "medicine", "potion" }, { "cure", "potion" },
            { "salts", "salt" }, { "silver", "ingot" }, { "log", "firewood" }, { "wood", "firewood" }, { "lumber", "firewood" }, { "helm", "helmet" }, { "glove", "gauntlet" }, { "tome", "tome" }, { "lamp", "lantern" }, { "roll", "sweetroll" }, { "bun", "sweetroll" }, { "chop", "chop" }, { "veil", "robe" }, { "gown", "clothe" }, { "dress", "clothe" }, { "garment", "clothe" }, { "silk", "clothe" } };
        const auto it = kCalled.find(a_word);
        return it == kCalled.end() ? std::string{} : it->second;
    }
    // How well a thing answers to the words; 0: not at all.
    inline double Score(const Thing& a_t, const std::string& a_head, const Good& a_g)
    {
        if (a_g.words.empty()) return 0;
        const auto in = [&](const std::string& w) { return std::find(a_g.words.begin(), a_g.words.end(), w) != a_g.words.end(); };
        const bool head = a_g.head == a_head;
        if (!head && !in(a_head)) return 0;
        const auto asked = Head(a_t.words);
        int hit = 0, miss = 0;
        for (const auto& w : a_t.words) {
            if (w == asked || w == "of") continue;
            in(w) ? ++hit : ++miss;
        }
        const int extra = std::max(0, static_cast<int>(a_g.words.size()) - 1 - hit);
        // "horse" is no horse hide; "goat cheese" is a goat cheese wheel, "salt" a salt pile
        if (!head && (miss > 0 || (!hit && (a_g.words.size() > 2 || !In(a_g.head, { "wheel", "wedge", "slice", "pile", "loaf", "bottle", "chop", "strip", "bread", "leg", "cutlet" }))))) return 0;
        if (!a_t.first && miss > hit + 1) return 0;                            // later in the list the talk begins
        return (head ? 10.0 : 6.0) + 3.0 * hit - 0.8 * miss - 0.7 * extra + (a_g.have ? 2.0 : 0.0);
    }
    // The best of a_goods for it, or nullptr: the name first, then the one whose worth is nearest to the price.
    template <class Each>   // Each(f): calls f(const Good&) for every one with that word
    inline const Good* Match(const Thing& a_t, Each a_each)
    {
        const auto asked = Head(a_t.words);
        const Good* best = nullptr;
        double top = 0, off = 0;
        const auto away = [&](const Good& g) { return a_t.price > 0 && g.worth > 0 ? std::abs(std::log(static_cast<double>(g.worth) / a_t.price)) : 0.0; };
        for (const auto& head : { asked, Called(asked) }) {
            if (head.empty()) continue;
            a_each(head, [&](const Good& g) {
                const double s = Score(a_t, head, g);
                if (s <= 0) return;
                const double o = away(g);
                if (!best || s > top + 0.01 || (s > top - 0.01 && (o < off - 0.001 || (o < off + 0.001 && g.form < best->form)))) best = &g, top = std::max(s, 0.0), off = o;
            });
            if (best) return best;
        }
        return nullptr;
    }
    // A price for all of them, shared out by what each is worth.
    inline std::vector<int> Shares(int a_total, const std::vector<std::pair<int, int>>& a_worthAndCount)
    {
        double sum = 0;
        for (const auto& [w, n] : a_worthAndCount) sum += static_cast<double>(std::max(1, w)) * std::max(1, n);
        std::vector<int> out;
        for (const auto& [w, n] : a_worthAndCount) out.push_back(std::max(1, static_cast<int>(std::lround(a_total * std::max(1, w) / sum))));
        return out;
    }
}
