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
    // The words of a_text in small letters, a plural as its singular ("ingots" ingot, "torches" torch).
    inline std::vector<std::string> Words(std::string_view a_text)
    {
        std::vector<std::string> out;
        std::string w;
        const auto end = [&] {
            if (w.size() > 4 && (w.ends_with("ches") || w.ends_with("shes") || w.ends_with("xes"))) w.resize(w.size() - 2);
            else if (w.size() > 3 && w.back() == 's' && !w.ends_with("ss")) w.pop_back();
            if (!w.empty()) out.push_back(w);
            w.clear();
        };
        for (const char c : a_text) {
            const auto u = static_cast<unsigned char>(c);
            if (std::isalpha(u) || u >= 0x80) w += static_cast<char>(u < 0x80 ? std::tolower(u) : u);
            else if (c != '\'') end();
        }
        end();
        return out;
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

    // Whether a_item is what was asked for: the kind of thing it is (its last word, or the one before "of": a Potion of
    // Minor Healing is a potion, a Horse Hide no horse) was named, and nearly all that was asked is in its name.
    inline bool Fits(const std::vector<std::string>& a_wanted, const std::string& a_item)
    {
        const auto words = Words(a_item);
        if (a_wanted.empty() || words.empty()) return false;
        auto head = words.back();
        if (const auto of = std::find(words.begin(), words.end(), "of"); of != words.end() && of != words.begin()) head = *(of - 1);
        if (std::find(a_wanted.begin(), a_wanted.end(), head) == a_wanted.end()) return false;
        const auto in = std::count_if(a_wanted.begin(), a_wanted.end(), [&](const std::string& w) { return std::find(words.begin(), words.end(), w) != words.end(); });
        return static_cast<std::size_t>(in) * 3 >= a_wanted.size() * 2;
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
