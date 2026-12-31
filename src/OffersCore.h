#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

// Haggling over an offer card (2.3.0) by rules alone, no model: a price asked, the lowest its owner would take, and
// somebody who bids. It always ends: every bid costs patience, and nobody goes back on a price they have named.
// tests/live/offers.cpp runs it.
namespace OffersCore
{
    enum class Say { Agree, Counter, LastWord, Insulted, NoMore };
    struct Talk   // between the owner of a card and one other
    {
        int stands = 0;      // the price the owner stands at now, each (0: as asked)
        int bid = 0;         // the last bid
        int patience = 0;    // bids left before the last word; set at the first
        bool closed = false; // the last word has been said: that price or nothing
    };
    struct Reply
    {
        Say say = Say::Counter;
        int price = 0;
    };

    // How far down somebody goes: 0.62 (soft) to 0.95 (a rock) of what they ask, theirs for good; less when goods are
    // plenty, more when they are dear; a friend gets a little.
    inline int Floor(int a_price, const std::string& a_owner, double a_dear, bool a_friend)
    {
        std::uint32_t h = 2166136261u;
        for (const char c : a_owner) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        double f = 0.62 + 0.33 * static_cast<double>(h % 1000) / 999.0;
        f += std::clamp((a_dear - 1.0) * 0.15, -0.08, 0.10);
        if (a_friend) f -= 0.06;
        return std::clamp(static_cast<int>(std::ceil(a_price * std::clamp(f, 0.5, 0.97))), 1, std::max(1, a_price));
    }

    // Somebody bids a_bid; the owner asked a_asked and takes a_floor at least.
    inline Reply Bid(Talk& a_t, int a_asked, int a_floor, int a_bid, std::mt19937& a_rng)
    {
        const auto chance = [&](double p) { return std::uniform_real_distribution<double>(0, 1)(a_rng) < p; };
        const int stands = a_t.stands > 0 ? a_t.stands : a_asked;
        if (!a_t.patience) a_t.patience = 2 + static_cast<int>(a_rng() % 3);
        if (a_bid >= stands) return { Say::Agree, stands };
        if (a_t.closed) return { Say::NoMore, stands };
        const bool better = a_bid > a_t.bid;
        a_t.bid = std::max(a_t.bid, a_bid);
        if (a_bid >= a_floor) {   // they could live with it: the nearer to what they want, the sooner
            const double way = static_cast<double>(a_bid - a_floor + 1) / static_cast<double>(stands - a_floor + 1);
            if (stands - a_bid <= std::max(1, stands / 40) || a_t.patience <= 1 || chance(way * 0.75)) return { Say::Agree, a_bid };
        }
        const bool insult = a_bid * 2 < a_floor;
        a_t.patience -= insult || !better ? 2 : 1;
        int next = stands;
        if (!insult && better) next = std::clamp(static_cast<int>(std::lround(stands - (stands - a_bid) * std::uniform_real_distribution<double>(0.25, 0.5)(a_rng))), a_floor, stands);
        a_t.stands = next;
        if (a_t.patience <= 0 || (next == stands && !insult && better)) {
            a_t.closed = true;
            return { Say::LastWord, next };
        }
        return { insult ? Say::Insulted : Say::Counter, next };
    }

    // The other way round: a buyer who bids, and the owner (you) who names a price. a_most: what it is worth to them.
    inline Reply Ask(Talk& a_t, int a_most, int a_ask, std::mt19937& a_rng)
    {
        const auto chance = [&](double p) { return std::uniform_real_distribution<double>(0, 1)(a_rng) < p; };
        if (!a_t.patience) a_t.patience = 2 + static_cast<int>(a_rng() % 2);
        if (a_ask <= a_t.bid) return { Say::Agree, a_t.bid };
        if (a_t.closed) return { Say::NoMore, a_t.bid };
        const bool better = !a_t.stands || a_ask < a_t.stands;
        a_t.stands = a_t.stands ? std::min(a_t.stands, a_ask) : a_ask;
        if (a_ask <= a_most && (a_t.patience <= 1 || chance(0.35 + 0.4 * static_cast<double>(a_most - a_ask) / std::max(1, a_most)))) return { Say::Agree, a_ask };
        a_t.patience -= !better || a_ask > a_most * 2 ? 2 : 1;
        const int next = std::clamp(static_cast<int>(std::lround(a_t.bid + (std::min(a_ask, a_most) - a_t.bid) * std::uniform_real_distribution<double>(0.3, 0.6)(a_rng))), a_t.bid, std::max(a_t.bid, a_most));
        const bool stuck = next == a_t.bid;
        a_t.bid = next;
        if (a_t.patience <= 0 || stuck) {
            a_t.closed = true;
            return { Say::LastWord, next };
        }
        return { Say::Counter, next };
    }

    // 2.7.2: somebody gets an offer of what they asked for: at or below the price they named themselves, or well under what it
    // is worth to them, or for a few coins, they take it and don't haggle. "Too rich for me" was the answer to meat at 2 gold
    // from somebody who had offered 15. a_named: their own price each, 0 none; a_most: what they could give.
    inline bool TakesIt(int a_price, int a_named, double a_worth, int a_most, bool a_asked)
    {
        if (a_price > a_most && a_price > a_named) return false;
        if (a_named > 0 && a_price <= a_named) return true;
        return a_price <= a_worth * (a_asked ? 0.9 : 0.6) || (a_asked && a_price <= 4);
    }

    // 2.8.0: what of a stack can be sold. A piece of it may carry something of its own: worn, improved, enchanted, renamed or
    // poisoned by you, a favourite, taken from somebody. Up to 2.7.2 one such piece hid the whole stack, and a mere count or
    // an owner's mark did, too, so half a pack was missing from the list.
    struct Piece
    {
        int count = 1;
        bool worn = false, improved = false, favourite = false, stolen = false;
    };
    struct Spare
    {
        int plain = 0, all = 0;                               // without anything of their own; those and the others that may go
        int worn = 0, improved = 0, favourite = 0, stolen = 0;   // held back, and why
    };
    inline bool Free(const Piece& a_p, bool a_favourites, bool a_stolen) { return !a_p.worn && !a_p.improved && (a_favourites || !a_p.favourite) && (a_stolen || !a_p.stolen); }
    inline Spare SpareOf(int a_total, const std::vector<Piece>& a_pieces, bool a_favourites, bool a_stolen)
    {
        Spare s;
        int marked = 0;
        for (const auto& p : a_pieces) {
            const int n = std::min(std::max(1, p.count), std::max(0, a_total - marked));
            marked += n;
            if (Free(p, a_favourites, a_stolen)) s.all += n;
            else (p.worn ? s.worn : p.improved ? s.improved : p.favourite ? s.favourite : s.stolen) += n;
        }
        s.plain = std::max(0, a_total - marked);
        s.all += s.plain;
        return s;
    }

    // 2.8.0: what you write in the trade window: a price ("240 and it's yours", "make it 40"), yes, no, or words for them.
    // a_near: the price on the table; a number far from it with no word of money by it is no price ("I have 3 left").
    enum class Word { Talk, Price, Yes, No };
    struct Answer
    {
        Word kind = Word::Talk;
        int price = 0;
    };
    inline Answer Read(const std::string& a_text, int a_near)
    {
        std::vector<std::string> w;   // small words and numbers; a stop is a word of its own
        for (std::size_t i = 0; i < a_text.size();) {
            const auto c = static_cast<unsigned char>(a_text[i]);
            if (std::isdigit(c)) {
                std::string n;
                while (i < a_text.size() && (std::isdigit(static_cast<unsigned char>(a_text[i])) || (a_text[i] == ',' && i + 1 < a_text.size() && std::isdigit(static_cast<unsigned char>(a_text[i + 1]))))) {
                    if (a_text[i] != ',') n += a_text[i];
                    ++i;
                }
                if (i < a_text.size() && (a_text[i] == '%' || a_text[i] == ':')) n = "n" + n;   // a share, a time of day
                w.push_back(n);
            } else if (std::isalpha(c) || c == '\'' || c >= 0x80) {
                std::string s;
                while (i < a_text.size() && (std::isalpha(static_cast<unsigned char>(a_text[i])) || a_text[i] == '\'' || static_cast<unsigned char>(a_text[i]) >= 0x80)) s += static_cast<char>(std::tolower(static_cast<unsigned char>(a_text[i++])));
                w.push_back(s);
            } else {
                if (c == '.' || c == ',' || c == '!' || c == '?' || c == ';') w.push_back(std::string(1, static_cast<char>(c)));
                ++i;
            }
        }
        const auto in = [](const std::string& a_w, const auto&... a_of) { return ((a_w == a_of) || ...); };
        const auto number = [](const std::string& a_w) { return !a_w.empty() && a_w.size() < 8 && std::isdigit(static_cast<unsigned char>(a_w[0])); };
        for (std::size_t i = 0; i < w.size(); ++i) {
            if (!number(w[i])) continue;
            const int n = std::atoi(w[i].c_str());
            const std::string before = i ? w[i - 1] : "", after = i + 1 < w.size() ? w[i + 1] : "", then = i + 2 < w.size() ? w[i + 2] : "";
            if (n < 1 || in(after, "x", "of", "left", "more", "pieces", "piece", "days", "hours", "times", "people", "others")) continue;
            const bool money = in(after, "g", "gp", "gold", "septim", "septims", "coin", "coins", "each", "apiece");
            const bool said = in(before, "for", "at", "it", "about", "say", "do", "give", "you", "take", "pay", "than", "is", "want", "price", "offer", "bid", "to");
            const bool ends = after.empty() || in(after, ".", ",", "!", "?", ";", "and", "or", "then", "it's", "its", "is", "it", "if", "not", "no", "take", "final", "last", "tops", "max", "please", "but", "because", "since", "deal", "firm");
            const bool near_ = a_near <= 0 || (n * 5 >= a_near && n <= a_near * 6 + 10);
            if (money || (ends && near_ && (said || i == 0 || w.size() <= 4))) return { Word::Price, n };
        }
        std::string all;
        for (const auto& x : w) if (!in(x, ".", ",", "!", "?", ";")) all += (all.empty() ? "" : " ") + x;
        if (in(all, "deal", "done", "sold", "yes", "yep", "yeah", "ok", "okay", "agreed", "fine", "ok deal", "okay deal", "yes deal", "it's a deal", "its a deal", "you have a deal", "we have a deal", "it's yours", "its yours", "i'll take it", "i take it", "take it", "i accept", "accepted")) return { Word::Yes, 0 };
        if (in(all, "no", "nope", "no thanks", "no thank you", "no deal", "not interested", "forget it", "pass", "no way", "never", "refused", "i refuse")) return { Word::No, 0 };
        return {};
    }

    // The chance that somebody passing by wants something at this price: half at its worth, hardly any at double.
    inline double Wants(double a_price, double a_worth)
    {
        if (a_worth <= 0) return 0;
        return std::clamp(1.35 - 0.85 * a_price / a_worth, 0.0, 0.85);
    }
}
