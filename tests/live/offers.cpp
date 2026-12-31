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
    // 2.8.0: what of a stack can be sold
    {
        const Piece worn{ 1, true }, fine{ 1, false, true }, liked{ 1, false, false, true }, taken{ 3, false, false, false, true }, counted{ 4 };
        auto s = SpareOf(10, {}, false, false);
        check(s.plain == 10 && s.all == 10, "a plain stack");
        s = SpareOf(10, { counted }, false, false);
        check(s.plain == 6 && s.all == 10, "a mere count holds nothing back");
        s = SpareOf(6, { worn, fine, liked }, false, false);
        check(s.all == 3 && s.worn == 1 && s.improved == 1 && s.favourite == 1, "three of six are held back");
        s = SpareOf(6, { worn, liked, taken }, true, true);
        check(s.all == 5 && s.plain == 1 && s.worn == 1, "favourites and stolen ones when you say so");
        s = SpareOf(5, { taken }, false, false);
        check(s.all == 2 && s.stolen == 3, "stolen ones");
        s = SpareOf(1, { Piece{ 5, true } }, false, false);
        check(s.all == 0 && s.worn == 1, "never more than there are");
    }
    // ... and what you write in the trade window
    {
        struct { const char* text; int near_; Word kind; int price; } const kSaid[] = {
            { "240 and it's yours", 186, Word::Price, 240 }, { "240", 186, Word::Price, 240 }, { "make it 40", 31, Word::Price, 40 }, { "1,200 gold", 900, Word::Price, 1200 }, { "how about 35?", 31, Word::Price, 35 },
            { "I'd do 200, not less", 186, Word::Price, 200 }, { "for 50 gold each I might", 10, Word::Price, 50 }, { "no less than 220.", 186, Word::Price, 220 }, { "25g", 31, Word::Price, 25 },
            { "I have 3 left", 186, Word::Talk, 0 }, { "give me 2 days", 186, Word::Talk, 0 }, { "that's 20% off already", 30, Word::Talk, 0 }, { "where did you get it?", 30, Word::Talk, 0 }, { "I sold 2 of them yesterday", 3, Word::Talk, 0 },
            { "Deal!", 5, Word::Yes, 0 }, { "ok, deal", 5, Word::Yes, 0 }, { "It's yours.", 5, Word::Yes, 0 }, { "yes, where are you?", 5, Word::Talk, 0 }, { "No.", 5, Word::No, 0 }, { "no thanks", 5, Word::No, 0 }, { "no idea what it's worth", 5, Word::Talk, 0 },
            { "", 5, Word::Talk, 0 }, { "see you at 8:30", 9, Word::Talk, 0 } };
        for (const auto& k : kSaid) {
            const auto a = Read(k.text, k.near_);
            check(a.kind == k.kind && a.price == k.price, std::string("\"") + k.text + "\" is read as " + std::to_string(static_cast<int>(a.kind)) + ", " + std::to_string(a.price));
        }
    }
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
