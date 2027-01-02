#pragma once

#include "Requests.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <utility>

// What an ad in plain words offers or asks for (2.6.0): the things in it with how many and for how much, or the service,
// and which of the game's things those are, so that the post gets its trade card whoever wrote it. Plain text only:
// tests/live/adtext.cpp runs it.
namespace AdText
{
    struct Thing
    {
        std::vector<std::string> words;   // small letters, singular, without what only praises it
        std::string head;                 // 2.7.1: what it is, of them ("Potion of Invisibility": potion)
        std::uint32_t form = 0;           // 2.7.1: a thing of the game named in full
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

    // 2.7.1: the names of things, to find one written in full in a post ("Bread and Butter Pudding", "Soap - Lavender").
    struct Names
    {
        struct Name { std::vector<std::string> words; std::uint32_t form = 0; };
        std::unordered_map<std::string, std::vector<Name>> by;   // by the first word, those of two and more
        std::unordered_set<std::string> words, kinds;            // every word of theirs, what they say they are
        void Add(const std::string& a_name, std::uint32_t a_form)
        {
            auto w = Requests::Words(a_name);
            words.insert(w.begin(), w.end());
            for (auto& k : Requests::Kinds(a_name)) kinds.insert(std::move(k));
            if (w.size() > 1) by[w.front()].push_back({ w, a_form });
        }
        // the longest one that starts at a_i, and how many words it has
        std::pair<const Name*, std::size_t> At(const std::string& a_low, const std::vector<Requests::Word>& a_words, std::size_t a_i) const
        {
            const auto it = by.find(a_words[a_i].word);
            const Name* best = nullptr;
            if (it == by.end()) return { nullptr, 0 };
            for (const auto& n : it->second) {
                if (a_i + n.words.size() > a_words.size() || (best && best->words.size() >= n.words.size())) continue;
                bool same = true;
                for (std::size_t k = 0; k < n.words.size() && same; ++k) {
                    same = a_words[a_i + k].word == n.words[k];
                    if (same && k) {   // one name, not two things or two sentences
                        const auto gap = std::string_view(a_low).substr(a_words[a_i + k - 1].end, a_words[a_i + k].at - a_words[a_i + k - 1].end);
                        same = gap.size() < 4 && gap.find_first_of(".,;!?\n0123456789") == std::string_view::npos;
                    }
                }
                if (same) best = &n;
            }
            return { best, best ? best->words.size() : 0 };
        }
    };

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
        // "honey-nut" is two words, "Horker's" one
        auto words = Requests::Words(a_part);
        while (!words.empty() && !t.qty && kNumbers.contains(words.front())) {
            const auto n = kNumbers.at(words.front());
            if (n > 1) t.qty = n;
            words.erase(words.begin());
        }
        for (std::size_t i = 0; i < words.size(); ++i) {   // "bundles of firewood", "a selection of salts"
            if (words[i] == "of" && i > 0 && In(words[i - 1], { "bundle", "set", "pair", "bottle", "vial", "crate", "barrel", "sack", "bag", "stack", "piece", "slab", "loaf", "wheel", "jar", "pile", "load", "selection", "variety", "assortment", "collection", "supply", "batch", "couple", "handful", "lot", "bunch", "basket", "box", "case", "keg", "round", "cart", "cartload", "plenty", "stock", "dozen", "bit", "kind", "sort", "pound", "hunk", "chunk", "slice", "strip", "bowl", "jug", "mug", "cup", "plate", "pouch", "flask", "cask", "tankard", "roll", "wedge", "leg" })) {
                words.erase(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(i) + 1);
                i = 0;
            }
        }
        for (auto& w : words) {
            if (w == "golden") w = "gold";
            if (w == "wooden") w = "wood";
            if (w == "of" && !t.words.empty() && t.head.empty()) t.head = t.words.back();
            if (std::none_of(w.begin(), w.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || (static_cast<unsigned char>(c) >= 0xC3 && static_cast<unsigned char>(c) <= 0xDF); })) continue;   // an emoji
            if (In(w, { "a", "an", "the", "some", "my", "our", "your", "any", "few", "fine", "fresh", "freshly", "good", "quality", "high", "grade", "genuine", "authentic", "rare", "premium", "nice", "best", "warm", "hot", "cheap", "new", "used", "spare", "extra", "assorted", "mixed", "various", "curated", "special", "basic", "simple", "sturdy", "proper", "finest", "real",
                      "very", "well", "made", "baked", "homemade", "handmade", "custom", "local", "lovely", "decent", "sharp", "strong", "old", "vintage", "just", "only", "still", "also", "more", "x", "no", "cap", "really", "couple", "one", "of", "or", "and", "plus", "got", "have", "selling", "sale", "for", "need", "asap", "please", "pls", "seasoned", "refined", "proper", "ancient" })) continue;
            t.words.push_back(w);
        }
        if (t.words.size() > 6) t.words.resize(6);
        for (const auto& w : t.words) {   // "a recipe for...": that is what it is
            if (Requests::Written(w) && w != "spell") t.head = w;
        }
        if (t.head.empty() && !t.words.empty()) t.head = t.words.back();
        return t;
    }

    // a_names: the seller's own shelf, the game: a thing named in full is that thing (2.7.1).
    inline Ad Read(const std::string& a_text, std::initializer_list<const Names*> a_names = {})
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
        if (const auto i = Find(low, "wts"); i != std::string::npos && ad.mode == 1) at = i + 3;   // what comes before WTS is talk
        const auto prices = Prices(low);
        const auto any = [&](std::initializer_list<std::string_view> a_of) { return std::any_of(a_of.begin(), a_of.end(), [&](std::string_view w) { return Find(low, w) != std::string::npos; }); };
        const auto serve = [&](const char* a_what) {
            ad.service = a_what, ad.price = prices.empty() ? 0 : prices.front().gold;
            if (!ad.mode) ad.mode = 1;
        };
        // 2.7.1: the thing itself offered, not a word of the talk: "iron ingots, and carrying them is free training" are ingots
        const auto offered = [&](std::initializer_list<std::string_view> a_of) {
            return std::any_of(a_of.begin(), a_of.end(), [&](std::string_view w) {
                for (auto i = Find(low, w); i != std::string::npos; i = Find(low, w, i + 1)) {
                    auto before = Requests::Words(low.substr(i > 24 ? i - 24 : 0, std::min<std::size_t>(i, 24)));
                    if (before.empty() || !In(before.back(), { "for", "weight", "from", "after", "during", "in", "of", "while", "without", "need", "no", "your", "my", "his", "her", "their" })) return true;
                }
                return false;
            });
        };
        if (ad.mode != 2) {
            if (any({ "train you", "teach you", "i train", "i teach" })) serve("training");
            else if (any({ "sword for hire", "blade for hire", "for hire", "sellsword for", "bodyguard for" })) serve("hire");
            else if (at == std::string::npos) {   // no WTS
                if (offered({ "training", "lessons" })) serve("training");
                else if (any({ "carriage ride", "carriage rides", "cart rides", "rides to", "carriage to", "ferry to", "boat to", "passage to" })) serve("ride");
                else if (any({ "room", "rooms", "warm beds", "a bed", "beds for", "warm bed", "chamber", "chambers", "lodging", "lodgings" }) && any({ "night", "rent", "inn", "bed", "beds", "rooms", "sleep", "stay" })) serve("room");
                else if (any({ "sellsword", "bodyguard", "mercenary" }) && any({ "hire", "coin", "protection" }) && !prices.empty()) serve("hire");
            }
            if (!ad.service.empty()) return ad;
        }
        if (at == std::string::npos) return ad = {};
        // 2.7.1: the things named in full: each one's place is taken by a mark as long as its name, which nothing cuts
        std::vector<std::pair<const Names::Name*, std::size_t>> full;
        if (a_names.size()) {
            const auto words = Requests::WordsAt(low);
            for (std::size_t i = 0; i < words.size(); ++i) {
                if (words[i].at < at) continue;
                const Names::Name* found = nullptr;
                std::size_t n = 0;
                for (const auto* names : a_names) {
                    if (const auto [name, count] = names->At(low, words, i); count > n) found = name, n = count;
                }
                if (!found) continue;
                const auto last = i + n - 1;
                const auto kind = [&](const std::string& w) { return std::any_of(a_names.begin(), a_names.end(), [&](const Names* x) { return x->kinds.contains(w); }); };
                // "Iron Sword recipe", "a recipe for..." are something else
                if (last + 1 < words.size() && words[last + 1].at - words[last].end == 1 && low[words[last].end] == ' ' && kind(words[last + 1].word)) continue;
                if (i > 1 && In(words[i - 1].word, { "for", "of" }) && Requests::Written(words[i - 2].word)) continue;
                full.push_back({ found, words[i].at });
                for (auto k = words[i].at; k < words[last].end; ++k) low[k] = '\x02';
                i = last;
            }
        }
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
            for (const char* w : { " for ", " at ", " from ", " in ", " with ", " that ", " to ", " @", " - ", " \xE2\x80\x94", " \xE2\x80\x93", " paying ", " before ", " by ", " on ", " who ", " so ", " only ", " because ", " near ", " above ", " behind ", " beside ", " next to ", " opposite ", " asap", " (", "\"" }) {
                const auto i = text.find(w, 1);
                if (i == std::string::npos || (std::string_view(w) == "\"" && i < 8)) continue;
                if (std::string_view(w) == " for ") {   // "a recipe for vegetable soup"
                    const auto before = Requests::Words(text.substr(0, i));
                    if (!before.empty() && Requests::Written(before.back())) continue;
                }
                text.resize(i);
            }
            for (const auto& p : prices) {   // the price is not part of its name
                if (p.at >= span.first && p.at < span.first + text.size()) text.resize(p.at - span.first);
            }
            std::erase(text, '"');
            const bool lead = std::exchange(first, false);
            Thing t;
            if (const auto mark = part.find('\x02'); mark != std::string::npos && mark < text.size() + 1) {
                const auto at0 = span.first + mark;
                const auto it = std::find_if(full.begin(), full.end(), [&](const auto& f) { return f.second == at0; });
                std::erase(text, '\x02');
                t.qty = ThingOf(text).qty;
                if (it != full.end()) t.words = it->first->words, t.form = it->first->form, t.head = t.words.back();
            } else {
                t = ThingOf(text);
            }
            if (t.words.empty() || (!t.form && !lead && t.words.size() > 4)) continue;
            t.first = lead;
            for (const auto& p : prices) {
                if (!p.all && p.at >= span.first && p.at < span.second) t.price = p.gold;
            }
            ad.things.push_back(std::move(t));
            if (ad.things.size() >= 6) break;
        }
        if (ad.mode == 1 && !ad.things.empty() && !ad.things.front().form) {   // 2.7.1: what is sold is no thing at all
            const auto& head = ad.things.front().head;
            const auto& w = ad.things.front().words;
            if (In(head, { "training", "lesson", "coaching", "tutoring", "expertise", "mastery" }) && !In(w.front(), { "weight" })) return serve("training"), ad.things.clear(), ad;
            if (In(head, { "ride", "carriage", "passage", "ferry", "trip" })) return serve("ride"), ad.things.clear(), ad;
            if (In(head, { "room", "chamber", "bed", "lodging", "suite", "bunk", "accommodation" })) return serve("room"), ad.things.clear(), ad;
            if (In(head, { "protection", "mercenary", "bodyguard", "sellsword", "escort" })) return serve("hire"), ad.things.clear(), ad;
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
        std::vector<std::string> words, kinds;
        std::uint32_t form = 0;
        int worth = 0;
        int have = 0;   // from somebody's own stock
        bool written = false;   // 2.7.1: a book, a tome, a recipe
    };
    inline Good GoodOf(const std::string& a_name, std::uint32_t a_form, int a_worth, bool a_book = false)
    {
        Good g{ Requests::Words(a_name), Requests::Kinds(a_name), a_form, a_worth };
        g.written = a_book || std::any_of(g.kinds.begin(), g.kinds.end(), Requests::Written);
        std::erase(g.words, "of");
        return g;
    }
    // What people call a thing the game knows by another name.
    inline std::string Called(const std::string& a_word)
    {
        static const std::unordered_map<std::string, std::string> kCalled = {
            { "blade", "sword" }, { "meat", "beef" }, { "jewelry", "necklace" }, { "jewellery", "necklace" }, { "trinket", "ring" },
            { "pie", "pie" }, { "cake", "sweetroll" }, { "pastry", "sweetroll" }, { "tart", "crostata" }, { "treat", "treat" },
            { "vegetable", "cabbage" }, { "veg", "cabbage" }, { "veggie", "cabbage" }, { "grain", "wheat" }, { "flour", "flour" },
            { "fur", "pelt" }, { "hide", "hide" }, { "booze", "mead" }, { "brew", "ale" }, { "liquor", "mead" },
            { "salve", "potion" }, { "remedy", "potion" }, { "medicine", "potion" }, { "cure", "potion" }, { "elixir", "potion" },
            { "draught", "potion" }, { "philter", "potion" }, { "tonic", "potion" }, { "solution", "potion" }, { "vial", "potion" },
            { "salts", "salt" }, { "spice", "salt" }, { "seasoning", "salt" },
            { "log", "firewood" }, { "wood", "firewood" }, { "lumber", "firewood" }, { "helm", "helmet" }, { "glove", "gauntlet" },
            { "tome", "tome" }, { "lamp", "lantern" }, { "roll", "sweetroll" }, { "bun", "sweetroll" }, { "chop", "chop" },
            { "veil", "robe" }, { "gown", "clothe" }, { "dress", "clothe" }, { "garment", "clothe" }, { "silk", "clothe" },
            { "attire", "clothe" }, { "apparel", "clothe" }, { "outfit", "clothe" },
            { "resistance", "resist" }, { "resisting", "resist" }, { "resistant", "resist" }, { "magicka", "magic" },
            { "healing", "health" }, { "heal", "health" }, { "vitality", "health" }, { "mana", "magicka" }
        };
        const auto it = kCalled.find(a_word);
        return it == kCalled.end() ? std::string{} : it->second;
    }
    // 2.9.7: Normalize common Skyrim item/effect phrasing ("Magic Resistance" -> "magic resist", "Elixir" -> "potion")
    inline std::string NormToken(const std::string& a_w)
    {
        if (a_w == "resistance" || a_w == "resisting" || a_w == "resistant") return "resist";
        if (a_w == "healing" || a_w == "heal" || a_w == "vitality") return "health";
        if (a_w == "elixir" || a_w == "draught" || a_w == "philter" || a_w == "tonic" || a_w == "solution" || a_w == "salve" || a_w == "remedy") return "potion";
        if (a_w == "garment" || a_w == "gown" || a_w == "dress" || a_w == "attire" || a_w == "apparel" || a_w == "outfit") return "clothe";
        if (a_w == "spice" || a_w == "seasoning") return "salt";
        if (a_w == "blade") return "sword";
        return a_w;
    }
    // "odds and ends", "bits and pieces", "stuff from the marshes": words for anything, which name nothing.
    inline bool Vague(const Thing& a_t)
    {
        return !a_t.form && std::all_of(a_t.words.begin(), a_t.words.end(), [](const std::string& w) {
            return In(w, { "stuff", "ware", "thing", "item", "stock", "everything", "anything", "supply", "supplie", "gear", "inventory", "merchandise", "bargain", "deal", "discount", "shelf", "list", "shop", "store", "odd", "end", "bit", "piece", "whole", "all", "whatever", "junk", "treasure", "oddity", "oddment", "curiosity", "curio", "knick", "knack", "trash", "loot", "general", "sundry", "other", "goody" });
        });
    }
    constexpr double kVery = 100;   // the very thing
    // How well a thing answers to the words; 0: not at all. a_known(word): some thing of the game has it in its name, so
    // it sets this one apart ("lavender soap" is not just any soap); a word no name has is talk ("honed steel swords").
    template <class Known>
    inline double Score(const Thing& a_t, const std::string& a_head, const Good& a_g, Known a_known)
    {
        if (a_g.words.empty()) return 0;
        const auto in = [&](const std::string& w) { return std::find(a_g.words.begin(), a_g.words.end(), w) != a_g.words.end(); };
        auto asked = a_t.words, has = a_g.words;
        std::sort(asked.begin(), asked.end()), std::sort(has.begin(), has.end());
        const bool book = std::any_of(asked.begin(), asked.end(), Requests::Written);
        if (asked == has && (!a_g.written || book || has.size() > 1)) return kVery + (a_g.have ? 2.0 : 0.0);
        if (a_g.written && !book) return 0;
        if (std::find(a_g.kinds.begin(), a_g.kinds.end(), a_head) == a_g.kinds.end()) return 0;
        int hit = 0, miss = 0;
        for (const auto& w : a_t.words) {
            if (w == a_t.head) continue;
            const auto nw = NormToken(w);
            if (in(w) || (nw != w && in(nw))) ++hit;
            else if (a_known(w)) return 0;
            else ++miss;
        }
        if (miss && Vague(Thing{ { a_t.head } })) return 0;                    // "draugr gear" is not any gear
        if (!a_t.first && miss > hit + 1) return 0;                            // later in the list the talk begins
        const int extra = std::max(0, static_cast<int>(a_g.words.size()) - 1 - hit);
        double s = (a_g.kinds.front() == a_head ? 10.0 : 8.5) + 3.0 * hit - 0.8 * miss - 0.7 * extra + (a_g.have ? 2.0 : 0.0);
        if (a_t.price > 0 && a_g.worth > 0) s -= std::max(0.0, std::abs(std::log(static_cast<double>(a_g.worth) / a_t.price)) - 1.6);   // for quite another price: something else
        return std::max(s, 0.1);
    }
    // The best of a_goods for it, or nullptr: the name first, then the one whose worth is nearest to the price.
    struct Found
    {
        const Good* good = nullptr;
        double score = 0;
    };
    template <class Each, class Known>   // Each(word, f): calls f(const Good&) for every one with that word
    inline Found Match(const Thing& a_t, Each a_each, Known a_known)
    {
        Found best;
        if (Vague(a_t)) return best;
        double off = 0;
        const auto away = [&](const Good& g) { return a_t.price > 0 && g.worth > 0 ? std::abs(std::log(static_cast<double>(g.worth) / a_t.price)) : 0.0; };
        for (const auto& head : { a_t.head, Called(a_t.head) }) {
            if (head.empty()) continue;
            a_each(head, [&](const Good& g) {
                const double s = Score(a_t, head, g, a_known);
                if (s <= 0) return;
                const double o = away(g);
                if (!best.good || s > best.score + 0.01 || (s > best.score - 0.01 && (o < off - 0.001 || (o < off + 0.001 && g.form < best.good->form)))) best = { &g, s }, off = o;
            });
            if (best.good) break;
        }
        // 2.9.7: Normalized synonym & partial-overlap fallback (e.g. "Potion of Magic Resistance" -> "Potion of Resist Magic",
        // "Deathbell potions" -> Deathbell / poison) so real Skyrim items aren't dropped by wording order or synonyms!
        if (!best.good && !a_t.words.empty()) {
            std::vector<std::string> normAsked;
            for (const auto& w : a_t.words) {
                const auto nw = NormToken(w);
                if (!nw.empty() && std::find(normAsked.begin(), normAsked.end(), nw) == normAsked.end()) normAsked.push_back(nw);
            }
            const bool book = std::any_of(normAsked.begin(), normAsked.end(), Requests::Written);
            const auto head = NormToken(a_t.head);
            const bool brewed = head == "potion" || head == "poison";
            std::unordered_set<std::uint32_t> seen;
            for (const auto& tok : normAsked) {
                for (const auto& q : { tok, Called(tok) }) {
                    if (q.empty()) continue;
                    a_each(q, [&](const Good& g) {
                        if ((g.written && !book) || !seen.insert(g.form).second) return;
                        int hits = 0;
                        for (const auto& aw : normAsked) {
                            const bool match = std::any_of(g.words.begin(), g.words.end(), [&](const std::string& gw) {
                                return gw == aw || NormToken(gw) == aw;
                            });
                            if (match) ++hits;
                        }
                        if (hits == 0) return;
                        // One word in common is enough only when that word is what the thing is ("horse" is no horse hide, a garlic no
                        // garlic roll), or when it names what a potion or poison is made of ("deathbell potions": Deathbell).
                        if (hits < 2 && !(brewed && g.words.size() == 1) && std::none_of(g.kinds.begin(), g.kinds.end(), [&](const std::string& k) { return k == head || NormToken(k) == head; })) return;
                        if (normAsked.size() >= 2 && hits < 2 && g.words.size() > 1) return;
                        const int extra = std::max(0, static_cast<int>(g.words.size()) - hits);
                        double s = 12.0 * hits - 1.2 * extra + (g.have ? 2.0 : 0.0);
                        const double o = away(g);
                        s -= std::max(0.0, o - 1.2) * 2.0;
                        if (s > 0.1 && (!best.good || s > best.score + 0.01 || (s > best.score - 0.01 && o < off))) {
                            best = { &g, s }, off = o;
                        }
                    });
                }
            }
        }
        return best;
    }
    // "Good stuff, ask for a list": nothing named, so anything of theirs will do.
    inline bool Vague(const Ad& a_ad)
    {
        return a_ad.things.empty() || Vague(a_ad.things.front());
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
