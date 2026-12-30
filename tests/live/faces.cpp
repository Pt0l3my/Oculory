// Portraits (src/FaceCore.h): a head or none, and a picture of any shape made into one.
// g++ -std=c++20 -Isrc -I<nlohmann json> tests/live/faces.cpp -o /tmp/faces && /tmp/faces
#include "FaceCore.h"

#include <iostream>

using namespace FaceCore;
namespace
{
    std::vector<std::uint8_t> Figure(int a_side, double a_scale, bool a_head, double a_top)   // shoulders, a neck, a head
    {
        std::vector<std::uint8_t> px(static_cast<std::size_t>(a_side) * a_side * 4, 0);
        const auto put = [&](double cx, double cy, double rx, double ry) {
            for (int y = 0; y < a_side; ++y) for (int x = 0; x < a_side; ++x) {
                const double u = (static_cast<double>(x) / a_side - cx) / rx, v = (static_cast<double>(y) / a_side - cy) / ry;
                if (u * u + v * v < 1) for (int k = 0; k < 4; ++k) px[(static_cast<std::size_t>(y) * a_side + x) * 4 + k] = 200;
            }
        };
        if (a_head) put(0.5, a_top + 0.17 * a_scale, 0.12 * a_scale, 0.17 * a_scale);
        put(0.5, a_top + 0.75 * a_scale, 0.42 * a_scale, 0.42 * a_scale);
        return px;
    }
}
int main()
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    for (const int side : { 96, 192, 320 }) {
        const auto at = " at " + std::to_string(side);
        check(Head(Figure(side, 1.0, true, 0.10).data(), side, side), "head and shoulders" + at);
        check(!Head(Figure(side, 1.0, false, 0.10).data(), side, side) || Figure(side, 1.0, false, 0.10).empty(), "shoulders alone" + at);
        check(Head(Figure(side, 0.6, true, 0.24).data(), side, side), "somebody small in it" + at);
        check(Head(Figure(side, 1.15, true, 0.02).data(), side, side), "somebody tall" + at);
        auto speck = Figure(side, 1.0, false, 0.15);
        for (int x = 0; x < side; ++x) speck[(static_cast<std::size_t>(side / 10) * side + x) * 4 + 3] = 255;   // one line of dust
        check(!Head(speck.data(), side, side), "dust is no head" + at);
    }
    check(!Head(nullptr, 0, 0), "nothing");
    const auto whole = [](int w, int h) { std::vector<std::uint8_t> p(static_cast<std::size_t>(w) * h * 4, 255); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) p[(static_cast<std::size_t>(y) * w + x) * 4] = static_cast<std::uint8_t>(255 * y / h); return p; };
    auto s = Square(whole(1920, 1080), 1920, 1080);
    check(s.w == kSide && s.h == kSide && s.px.size() == static_cast<std::size_t>(kSide) * kSide * 4 && s.px[3] == 255, "a wide one");
    s = Square(whole(600, 1500), 600, 1500);
    check(s.w == kSide && s.h == kSide && s.px[0] > 20 && s.px[0] < 32, "a tall one, from above: " + std::to_string(s.px[0]));
    s = Square(whole(100, 90), 100, 90);
    check(s.w == 90 && s.h == 90, "a small one is not blown up");
    s = Square(Figure(300, 0.7, true, 0.2), 300, 300);
    check(s.w == s.h && Head(s.px.data(), s.w, s.h) && !s.px[3], "one with a clear ground keeps it, and its head");
    check(Square({}, 10, 10).px.empty(), "nothing in it");
    const std::vector<std::string> gods{ "azura", "boethiah", "clavicus vile", "hermaeus mora", "hircine", "mehrunes dagon", "sanguine", "sheogorath", "stendarr", "talos", "mara", "namira" };
    for (const auto& [name, god] : std::vector<std::pair<std::string, std::string>>{ { "sheogorath", "sheogorath" }, { "sam guevenne", "sanguine" }, { "avatar of boethiah", "boethiah" }, { "the aspect of hircine", "hircine" }, { "boethiah's conduit", "boethiah" },
             { "azura\xE2\x80\x99s vessel", "azura" }, { "lady azura", "azura" }, { "sheogorath, the mad god", "sheogorath" }, { "sanguine in disguise", "sanguine" }, { "clavicus vile", "clavicus vile" }, { "mehrunes dagon the destroyer", "mehrunes dagon" } })
        check(GodOf(name, gods) == god, name + " is " + god + ", not " + GodOf(name, gods));
    for (const char* name : { "vigilant of stendarr", "champion of boethiah", "priestess of mara", "boethiah cultist", "acolyte of namira", "tamara", "marcurio", "mara's sister", "azura's star", "talos worshipper", "lydia", "namira's champion", "statue of azura", "sybil of dibella" })
        check(GodOf(name, gods).empty(), std::string(name) + " is nobody but themselves");
    std::cout << (bad ? std::to_string(bad) + " wrong" : "all right") << "\n";
    return bad ? 1 : 0;
}
