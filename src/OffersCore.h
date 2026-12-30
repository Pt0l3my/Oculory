#pragma once

#include <algorithm>
#include <cmath>
#include <random>
#include <string>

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

    // The chance that somebody passing by wants something at this price: half at its worth, hardly any at double.
    inline double Wants(double a_price, double a_worth)
    {
        if (a_worth <= 0) return 0;
        return std::clamp(1.35 - 0.85 * a_price / a_worth, 0.0, 0.85);
    }
}
