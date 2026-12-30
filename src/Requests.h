#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

// What someone in World chat asks to buy, and whether a thing in a shop is it (2.2.1): a merchant whispers an offer only
// to a person who asked for something they have. Plain text only, so tests/live/requests.cpp runs it on its own.
namespace Requests
{
    // The words of a_text in small letters, a plural as its singular ("ingots" ingot, "torches" torch), and where each is.
    struct Word
    {
        std::string word;
        std::size_t at = 0, end = 0;
    };
    inline std::vector<Word> WordsAt(std::string_view a_text)
    {
        std::vector<Word> out;
        Word w;
        const auto end = [&] {
            auto& s = w.word;
            if (s.size() > 4 && (s.ends_with("ches") || s.ends_with("shes") || s.ends_with("xes"))) s.resize(s.size() - 2);
            else if (s.size() > 5 && s.ends_with("toes")) s.resize(s.size() - 2);   // 2.7.1: potatoes, tomatoes
            else if (s.size() > 3 && s.back() == 's' && !s.ends_with("ss")) s.pop_back();
            if (!s.empty()) out.push_back(w);
            w = {};
        };
        for (std::size_t i = 0; i < a_text.size(); ++i) {
            const auto u = static_cast<unsigned char>(a_text[i]);
            if (std::isalpha(u) || u >= 0x80) {
                if (w.word.empty()) w.at = i;
                w.word += static_cast<char>(u < 0x80 ? std::tolower(u) : u), w.end = i + 1;
            } else if (a_text[i] != '\'') end();
        }
        end();
        return out;
    }
    inline std::vector<std::string> Words(std::string_view a_text)
    {
        std::vector<std::string> out;
        for (auto& w : WordsAt(a_text)) out.push_back(std::move(w.word));
        return out;
    }

    inline bool Any(const std::string& a_word, std::initializer_list<std::string_view> a_of) { return std::find(a_of.begin(), a_of.end(), a_word) != a_of.end(); }
    // 2.7.1: something written: only what names it as such asks for it ("a recipe for...", "spell tomes").
    inline bool Written(const std::string& a_word)
    {
        return Any(a_word, { "book", "tome", "recipe", "scroll", "note", "letter", "map", "journal", "diary", "schematic", "blueprint", "page", "contract", "deed", "manual", "volume", "spell", "manuscript", "novel", "formula", "instruction", "pattern", "poster", "guide" });
    }
    // 2.7.1: what kinds of thing a name says it is. "Potion of Minor Healing" a potion, "Soap - Lavender" soap, "Cooking
    // Recipe: Vegetable Soup" a recipe, "Sorcery Tome II: Firebolt" a tome, "Horse Hide" a hide, "Goat Cheese Wheel" a
    // wheel and cheese, "Sack of Flour" flour, "Iron Ingot" an ingot, and iron when nobody says more.
    inline std::vector<std::string> Kinds(std::string_view a_name)
    {
        auto lead = a_name;
        for (const std::string_view cut : { " - ", ":", " \xE2\x80\x93 ", " \xE2\x80\x94 ", " (", " [", ", " }) {
            if (const auto i = lead.find(cut); i != std::string_view::npos && i > 1 && !Words(lead.substr(0, i)).empty()) lead = lead.substr(0, i);
        }
        auto words = Words(lead);
        while (words.size() > 1 && Any(words.back(), { "i", "ii", "iii", "iv", "v", "vi", "vii", "viii", "ix", "x" })) words.pop_back();
        if (words.empty()) return {};
        const auto of = std::find(words.begin(), words.end(), "of");
        if (of != words.end() && of != words.begin() && of + 1 != words.end()) {
            const auto what = *(of - 1);
            if (Any(what, { "sack", "bag", "bottle", "bowl", "jug", "pile", "loaf", "wheel", "wedge", "slice", "barrel", "crate", "jar", "vial", "cup", "mug", "tankard", "piece", "bundle", "basket", "pouch", "keg", "flask", "plate", "bunch", "handful", "stack", "cask", "glass", "pint", "strip", "roll", "set", "pair" })) return { words.back(), what };
            return { what };
        }
        const auto last = words.back();
        if (words.size() > 1 && Any(last, { "wheel", "wedge", "slice", "pile", "loaf", "bottle", "chop", "leg", "cutlet", "meat", "steak", "ingot", "ore", "treat", "bunch", "sack", "jar", "bundle", "bulb", "petal", "flower" }) && words[words.size() - 2] != "gold") return { last, words[words.size() - 2] };
        return { last };
    }
    // 2.7.1: not something a mod keeps for itself in an item ("Test Crafting Points", "xx_marker").
    inline bool Sellable(std::string_view a_name)
    {
        if (a_name.find('_') != std::string_view::npos || a_name.find("**") != std::string_view::npos) return false;
        const auto words = Words(a_name);
        if (words.empty()) return false;
        if (std::any_of(words.begin(), words.end(), [](const std::string& w) { return Any(w, { "test", "testing", "debug", "dummy", "placeholder", "unused", "deprecated", "obsolete", "mcm", "config", "configuration", "xmarker", "dnt", "donotuse", "tempitem", "fni", "skse", "skyui", "nemesi", "papyru", "racemenu" }); })) return false;
        return !(words.size() > 1 && Any(words.back(), { "point", "xp", "counter", "controller", "trigger" }) &&
                 (words.back() != "point" || std::any_of(words.begin(), words.end(), [](const std::string& w) { return Any(w, { "research", "skill", "perk", "experience", "quest", "faction", "loyalty", "reputation", "favour", "favor", "crafting", "training", "mastery" }); })));
    }

    // What is asked for, as words ("WTB 5 ebony ingots, paying well" -> ebony ingot); empty when nothing is.
    inline std::vector<std::string> Wanted(const std::string& a_text)
    {
        std::string low;
        for (const char c : a_text) low += static_cast<char>(static_cast<unsigned char>(c) < 0x80 ? std::tolower(static_cast<unsigned char>(c)) : c);
        static constexpr std::string_view kAsks[] = { "wtb", "looking to buy", "want to buy", "wanna buy", "like to buy", "trying to buy", "can i buy", "can i get", "can i find",
            "to buy", "who sells", "who is selling", "who has", "anyone selling", "anyone sell", "anybody selling", "anybody sell", "anyone got", "anyone have", "anybody got",
            "anybody have", "looking for", "in need of", "i need", "we need", "need a", "need some", "lf" };
        std::size_t at = std::string::npos;
        for (const auto ask : kAsks) {
            for (auto i = low.find(ask); i != std::string::npos; i = low.find(ask, i + 1)) {
                const auto letter = [&](std::size_t a_i) { return a_i < low.size() && std::isalnum(static_cast<unsigned char>(low[a_i])); };
                if ((i > 0 && letter(i - 1)) || letter(i + ask.size())) continue;
                at = i + ask.size();
                break;
            }
            if (at != std::string::npos) break;
        }
        if (at == std::string::npos) return {};
        auto rest = low.substr(at);
        if (const auto stop = rest.find_first_of(".,;:!?(\n"); stop != std::string::npos) rest.resize(stop);
        static constexpr std::string_view kSkip[] = { "a", "an", "the", "some", "any", "my", "me", "good", "decent", "cheap", "cheaper", "new", "spare", "few", "couple", "of", "one",
            "please", "pls", "really", "just", "more", "lot", "fine", "quality", "nice", "proper", "extra", "still", "to", "buy", "get" };
        static constexpr std::string_view kStop[] = { "for", "in", "at", "near", "around", "from", "that", "who", "whom", "with", "before", "and", "or", "but", "so", "because", "by", "on",
            "right", "now", "asap", "here", "today", "tonight", "will", "can", "is", "are" };
        std::vector<std::string> out;
        for (const auto& w : Words(rest)) {
            if (out.empty() ? false : std::find(std::begin(kStop), std::end(kStop), w) != std::end(kStop)) break;
            if (std::find(std::begin(kSkip), std::end(kSkip), w) != std::end(kSkip)) continue;
            if (out.empty() && std::find(std::begin(kStop), std::end(kStop), w) != std::end(kStop)) return {};
            out.push_back(w);
            if (out.size() >= 5) break;
        }
        return out;
    }

    // Whether a_item is what was asked for: the kind of thing it is (Kinds: a Potion of Minor Healing is a potion, a Horse
    // Hide no horse, a Soap - Lavender no lavender) was named, and nearly all that was asked is in its name.
    inline bool Fits(const std::vector<std::string>& a_wanted, const std::string& a_item)
    {
        const auto words = Words(a_item);
        if (a_wanted.empty() || words.empty()) return false;
        const auto named = [&](const std::string& w) { return std::find(a_wanted.begin(), a_wanted.end(), w) != a_wanted.end(); };
        const auto kinds = Kinds(a_item);
        if (std::none_of(kinds.begin(), kinds.end(), named)) return false;
        if (Written(kinds.front()) && std::none_of(a_wanted.begin(), a_wanted.end(), Written)) return false;
        const auto in = std::count_if(a_wanted.begin(), a_wanted.end(), [&](const std::string& w) { return std::find(words.begin(), words.end(), w) != words.end(); });
        return static_cast<std::size_t>(in) * 3 >= a_wanted.size() * 2;
    }

    // The best of a_names for it: the very thing first (2.7.1), then one that fits; npos: none.
    inline std::size_t Best(const std::vector<std::string>& a_wanted, const std::vector<std::string>& a_names)
    {
        auto want = a_wanted;
        std::sort(want.begin(), want.end());
        std::size_t fits = std::string::npos;
        for (std::size_t i = 0; i < a_names.size(); ++i) {
            if (!Sellable(a_names[i])) continue;
            auto words = Words(a_names[i]);
            std::erase(words, "of");
            std::sort(words.begin(), words.end());
            if (words == want) return i;
            if (fits == std::string::npos && Fits(a_wanted, a_names[i])) fits = i;
        }
        return fits;
    }

    // Whether a message offers wares: a price in it with words of selling.
    inline bool Offers(const std::string& a_text)
    {
        const auto words = Words(a_text);
        const auto has = [&](std::initializer_list<std::string_view> a_any) {
            return std::any_of(words.begin(), words.end(), [&](const std::string& w) { return std::find(a_any.begin(), a_any.end(), w) != a_any.end(); });
        };
        const bool digits = std::any_of(a_text.begin(), a_text.end(), [](char c) { return c >= '0' && c <= '9'; });
        return has({ "wts" }) || (has({ "selling", "sell", "sale", "stock", "discount", "bargain", "ware", "shop" }) && (has({ "gold", "septim", "discount", "bargain", "ware", "stock" }) || digits));
    }
}
