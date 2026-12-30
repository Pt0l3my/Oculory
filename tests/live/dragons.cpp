// A dragon's portrait (src/DragonArt.h) of a model made up here: a body, a long neck, a head with a snout and two eyes.
// g++ -std=c++20 -O2 -Isrc tests/live/dragons.cpp -o /tmp/dragons && /tmp/dragons [a folder to put the pictures in]
#include "DragonArt.h"

#include <fstream>
#include <iostream>

namespace
{
    using namespace NifCore;
    constexpr float kPi = 3.14159265f;
    void Ball(Shape& s, V3 at, V3 r, std::uint8_t bone)
    {
        const int rows = 24, turns = 32;
        const auto base = s.v.size();
        for (int a = 0; a <= rows; ++a) for (int b = 0; b <= turns; ++b) {
            const float t = a * kPi / rows, u = b * 2 * kPi / turns;
            const V3 n{ std::sin(t) * std::cos(u), std::sin(t) * std::sin(u), std::cos(t) };
            Vert w;
            w.p = at + V3{ n.x * r.x, n.y * r.y, n.z * r.z }, w.n = Unit({ n.x / r.x, n.y / r.y, n.z / r.z });
            w.u = static_cast<float>(b) / turns, w.v = static_cast<float>(a) / rows, w.w[0] = 1, w.b[0] = bone;
            s.v.push_back(w);
        }
        for (int a = 0; a < rows; ++a) for (int b = 0; b < turns; ++b) {
            const auto q = static_cast<std::uint16_t>(base + a * (turns + 1) + b), d = static_cast<std::uint16_t>(q + turns + 1);
            s.f.push_back({ q, d, static_cast<std::uint16_t>(q + 1) }), s.f.push_back({ static_cast<std::uint16_t>(q + 1), d, static_cast<std::uint16_t>(d + 1) });
        }
    }
    Model Dragon(bool a_head = true, bool a_rest = true, bool a_eyes = true)
    {
        Model m;
        Shape s;
        s.name = "Body", s.pictures = { "textures\\hide.dds" };
        s.bones = { { "NPC Pelvis", {} }, { "NPC Neck3", {} }, { a_head ? "NPC Head" : "NPC Tail1", {} } };
        if (a_rest) {
            Ball(s, { 0, -160, 0 }, { 60, 90, 50 }, 0);
            for (int i = 0; i < 6; ++i) Ball(s, { 0, -80.0f + i * 16, 20.0f + i * 9 }, { 16, 16, 16 }, 1);
        }
        Ball(s, { 0, 22, 78 }, { 17, 24, 14 }, 2), Ball(s, { 0, 48, 72 }, { 9, 24, 7 }, 2);
        for (const float x : { -12.0f, 12.0f }) Ball(s, { x, 2, 94 }, { 3, 14, 5 }, 2);   // horns
        m.shapes.push_back(s);
        if (a_eyes) {
            Shape e;
            e.name = "DragonEyes", e.bones = { { a_head ? "NPC Head" : "NPC Tail1", {} } };
            for (const float x : { -11.0f, 11.0f }) Ball(e, { x, 38, 84 }, { 3.5f, 3.5f, 3.5f }, 0);
            m.shapes.push_back(e);
        }
        return m;
    }
}
int main(int c, char** v)
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    DdsCore::Picture red;
    red.w = red.h = 8;
    for (int i = 0; i < 64; ++i) red.px.insert(red.px.end(), { 150, static_cast<std::uint8_t>(30 + i % 8 * 3), 24, 255 });
    int asked = 0;
    const DragonArt::Pictures pictures = [&](const std::string& p) -> const DdsCore::Picture* { ++asked; return p == "textures\\hide.dds" ? &red : nullptr; };
    const auto mean = [](const DragonArt::Image& i, float x0, float y0, float x1, float y1) {
        std::array<double, 3> s{};
        int n = 0;
        for (int y = static_cast<int>(y0 * i.side); y < static_cast<int>(y1 * i.side); ++y) for (int x = static_cast<int>(x0 * i.side); x < static_cast<int>(x1 * i.side); ++x, ++n)
            for (std::size_t k = 0; k < 3; ++k) s[k] += i.px[(static_cast<std::size_t>(y) * i.side + x) * 3 + k];
        for (auto& k : s) k /= std::max(1, n);
        return s;
    };
    const auto full = Dragon();
    for (const char* name : { "alduin", "paarthurnax", "odahviing", "durnehviir", "a dragon" }) {
        const auto i = DragonArt::Paint(full, DragonArt::For(name), pictures, 160);
        check(i.why.empty() && i.side == 160 && i.px.size() == 160u * 160 * 3, std::string(name) + ": painted, three channels: " + i.why);
        if (!i.why.empty()) continue;
        check(i.eyes > 4, std::string(name) + ": eyes");
        const auto mid = mean(i, 0.35f, 0.35f, 0.65f, 0.65f), edge = mean(i, 0.0f, 0.0f, 0.12f, 0.12f);
        check(mid[0] > mid[2] * 1.15, std::string(name) + ": the hide's own colour in the middle");
        check(mid[0] / (mid[2] + 1) > edge[0] / (edge[2] + 1) * 1.1, std::string(name) + ": mist, not hide, in the corner");
        if (c > 1) std::ofstream(std::string(v[1]) + "/" + name + ".ppm", std::ios::binary) << "P6\n160 160\n255\n" << std::string(i.px.begin(), i.px.end());
        check(DragonArt::Paint(full, DragonArt::For(name), pictures, 160).px == i.px, std::string(name) + ": the same each time");
    }
    check(asked > 0, "it wears its pictures");
    check(DragonArt::Paint(full, DragonArt::For("alduin"), pictures, 96).px != DragonArt::Paint(full, DragonArt::For("odahviing"), pictures, 96).px, "each their own");
    check(DragonArt::Paint(Dragon(true, true, false), DragonArt::For("a dragon"), pictures, 96).why.empty(), "without eyes of its own: painted all the same");
    check(DragonArt::Paint(full, DragonArt::For("a dragon"), nullptr, 96).why.empty(), "without pictures: painted in the look's own colour");
    check(!DragonArt::Paint(Dragon(false), DragonArt::For("alduin"), pictures, 96).why.empty(), "no head: said so");
    check(!DragonArt::Paint(Dragon(true, false, false), DragonArt::For("alduin"), pictures, 96).why.empty(), "nothing but a head: said so");
    check(!DragonArt::Paint({}, DragonArt::For("alduin"), pictures, 96).why.empty(), "nothing: said so");
    auto hidden = full;
    for (auto& s : hidden.shapes) s.hidden = true;
    check(!DragonArt::Paint(hidden, DragonArt::For("alduin"), pictures, 96).why.empty(), "all of it hidden: said so");
    std::cout << (bad ? std::to_string(bad) + " wrong\n" : "all right\n");
    return bad != 0;
}
