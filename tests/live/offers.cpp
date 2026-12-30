// OffersCore.h on its own: thousands of haggles; each ends, inside its limits, and pays.
// g++ -std=c++20 -Isrc tests/live/offers.cpp -o offers && ./offers
#include "OffersCore.h"

#include <iostream>

using namespace OffersCore;
int main()
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok && ++bad < 20) std::cout << "WRONG: " << a_what << "\n"; };
    std::mt19937 rng(5);
    check(TakesIt(2, 15, 4, 16, true), "meat at 2 for somebody who offered 15");
    check(TakesIt(15, 15, 4, 16, true) && !TakesIt(16, 15, 4, 16, true), "their own price, and not above it");
    check(TakesIt(3, 0, 2, 3, true) && !TakesIt(3, 0, 2, 3, false), "a few coins, when they asked");
    check(TakesIt(50, 0, 100, 110, false) && !TakesIt(90, 0, 100, 110, false), "a bargain in passing");
    check(!TakesIt(50, 0, 100, 20, true), "not without the gold");
    long agreed = 0, saved = 0, asked = 0, longest = 0;
    for (int i = 0; i < 20000; ++i) {
        const int price = 1 + static_cast<int>(rng() % 900), floor = Floor(price, "n" + std::to_string(rng() % 50), 1.0, i % 7 == 0);
        check(floor >= 1 && floor <= price, "floor " + std::to_string(floor) + " of " + std::to_string(price));
        Talk t;
        int stands = price, bid = std::max(1, static_cast<int>(price * (0.3 + 0.6 * (rng() % 100) / 100.0)));
        for (int k = 1;; ++k) {
            const auto r = Bid(t, price, floor, bid, rng);
            check(r.price <= stands, "went up again");
            check(r.say != Say::Agree || r.price >= std::min(floor, price), "sold under the floor");
            stands = r.price, longest = std::max<long>(longest, k);
            if (r.say == Say::Agree) { ++agreed, saved += price - r.price, asked += price; break; }
            if (r.say == Say::NoMore || r.say == Say::LastWord) {
                check(Bid(t, price, floor, r.price, rng).say == Say::Agree, "the last word is a price they keep to");
                break;
            }
            check(k < 12, "never ends");
            if (k >= 12) break;
            bid = std::min(stands, bid + std::max(1, (stands - bid) / 3));
        }
        // selling: a buyer to whom it is worth `most`
        const int most = 2 + static_cast<int>(rng() % 500);
        Talk b;
        b.bid = std::max(1, most * 6 / 10);
        int last = b.bid, ask = most * 3 / 2;
        for (int k = 1; k < 14; ++k) {
            const auto r = Ask(b, most, ask, rng);
            check(r.price <= std::max(most, last) && r.price >= last, "a buyer's bid: " + std::to_string(r.price) + " of " + std::to_string(most));
            last = r.price;
            if (r.say == Say::Agree || r.say == Say::NoMore || r.say == Say::LastWord) break;
            check(k < 13, "a buyer never ends");
            ask = std::max(last, ask - std::max(1, (ask - last) / 3));
        }
    }
    check(Wants(100, 100) > 0.45 && Wants(100, 100) < 0.55 && Wants(200, 100) == 0 && Wants(10, 100) > 0.8, "who wants it");
    std::cout << 100.0 * agreed / 20000 << " % agreed, " << 100.0 * saved / asked << " % off on average, " << longest << " bids at most\n" << (bad ? "" : "all right\n");
    return bad ? 1 : 0;
}
