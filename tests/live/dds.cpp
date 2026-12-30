// The game's pictures read by the processor (src/DdsCore.h): known blocks of every kind, sizes, and files that lie.
// g++ -std=c++20 -Isrc tests/live/dds.cpp -o /tmp/dds && /tmp/dds
#include "DdsCore.h"

#include <iostream>
#include <random>
#include <string>

namespace
{
    using Bytes = std::vector<std::uint8_t>;
    void Put(Bytes& b, std::size_t at, std::uint32_t v) { std::memcpy(&b[at], &v, 4); }
    Bytes File(int w, int h, int mips, const char* four, std::uint32_t dxgi, const Bytes& body)
    {
        Bytes b(128 + (dxgi ? 20 : 0), 0);
        std::memcpy(b.data(), "DDS ", 4);
        Put(b, 4, 124), Put(b, 12, static_cast<std::uint32_t>(h)), Put(b, 16, static_cast<std::uint32_t>(w)), Put(b, 28, static_cast<std::uint32_t>(mips)), Put(b, 80, 4);
        std::memcpy(&b[84], four, 4);
        if (dxgi) Put(b, 128, dxgi);
        b.insert(b.end(), body.begin(), body.end());
        return b;
    }
    Bytes Plain(int w, int h, int bits, std::array<std::uint32_t, 4> mask, const Bytes& body)
    {
        auto b = File(w, h, 1, "\0\0\0\0", 0, body);
        Put(b, 80, 0x41), Put(b, 88, static_cast<std::uint32_t>(bits));
        for (std::size_t k = 0; k < 4; ++k) Put(b, 92 + k * 4, mask[k]);
        return b;
    }
}
int main()
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    const auto at = [](const DdsCore::Picture& p, int x, int y) { const auto* q = &p.px[static_cast<std::size_t>(y * p.w + x) * 4]; return std::array<int, 4>{ q[0], q[1], q[2], q[3] }; };
    const auto read = [](const Bytes& b, int least = 0) { return DdsCore::Read(b.data(), b.size(), least); };
    using C = std::array<int, 4>;

    // red and blue, and the two between them, a row each
    const Bytes one{ 0x00, 0xF8, 0x1F, 0x00, 0x00, 0x55, 0xAA, 0xFF };
    auto p = read(File(4, 4, 1, "DXT1", 0, one));
    check(p.w == 4 && p.h == 4, "BC1: size");
    if (p.w) check(at(p, 0, 0) == C{ 255, 0, 0, 255 } && at(p, 3, 1) == C{ 0, 0, 255, 255 } && at(p, 1, 2) == C{ 170, 0, 85, 255 } && at(p, 2, 3) == C{ 85, 0, 170, 255 }, "BC1: colours");
    p = read(File(4, 4, 1, "DX10", 71, one));
    check(p.w == 4 && at(p, 0, 0) == C{ 255, 0, 0, 255 }, "BC1 under the newer header");
    p = read(File(4, 4, 1, "DXT1", 0, { 0x1F, 0x00, 0x00, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF }));
    check(p.w == 4 && at(p, 0, 0)[3] == 0, "BC1: a hole");
    Bytes three{ 200, 100, 0, 0, 0, 0, 0, 0 };
    three.insert(three.end(), one.begin(), one.end());
    p = read(File(4, 4, 1, "DXT5", 0, three));
    check(p.w == 4 && at(p, 0, 0) == C{ 255, 0, 0, 200 }, "BC3: colour and see-through");
    Bytes two(8, 0xF0);
    two.insert(two.end(), one.begin(), one.end());
    p = read(File(4, 4, 1, "DXT3", 0, two));
    check(p.w == 4 && at(p, 0, 0)[3] == 0 && at(p, 1, 0)[3] == 255, "BC2: see-through by four bits");
    p = read(File(4, 4, 1, "ATI2", 0, { 128, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0 }));
    check(p.w == 4 && p.two && at(p, 2, 2)[0] == 128 && at(p, 2, 2)[1] == 255, "BC5: two channels, and it says so");
    // BC7, its sixth way: both ends white (every end bit set)
    Bytes seven(16, 0);
    seven[0] = 0x40;
    for (int i = 7; i < 7 + 56 + 2; ++i) seven[static_cast<std::size_t>(i / 8)] |= static_cast<std::uint8_t>(1 << (i % 8));
    p = read(File(4, 4, 1, "DX10", 98, seven));
    check(p.w == 4 && at(p, 0, 0) == C{ 255, 255, 255, 255 } && at(p, 3, 3) == C{ 255, 255, 255, 255 }, "BC7: white");
    p = read(Plain(2, 1, 32, { 0xff0000, 0xff00, 0xff, 0xff000000 }, { 1, 2, 3, 4, 5, 6, 7, 8 }));
    check(p.w == 2 && at(p, 0, 0) == C{ 3, 2, 1, 4 } && at(p, 1, 0) == C{ 7, 6, 5, 8 }, "plain, four bytes");
    p = read(Plain(1, 1, 24, { 0xff0000, 0xff00, 0xff, 0 }, { 9, 8, 7 }));
    check(p.w == 1 && at(p, 0, 0) == C{ 7, 8, 9, 255 }, "plain, three bytes");

    // the smaller sizes in the file: the smallest that is not under what was asked
    Bytes all;
    for (int s = 64; s >= 1; s /= 2) for (int k = 0; k < ((s + 3) / 4) * ((s + 3) / 4); ++k) all.insert(all.end(), one.begin(), one.end());
    const auto mips = File(64, 64, 7, "DXT1", 0, all);
    check(read(mips).w == 64 && read(mips, 32).w == 32 && read(mips, 20).w == 32 && read(mips, 33).w == 64 && read(mips, 500).w == 64, "sizes");

    // files that lie
    check(!read({}).w && !read(Bytes(200, 0)).w, "nothing, and something else");
    check(!read(File(4096, 4096, 1, "DXT1", 0, one)).w, "shorter than it says");
    check(!read(File(4, 4, 1, "WHAT", 0, one)).w, "a kind nobody knows");
    std::mt19937 rng(11);
    for (int i = 0; i < 20000; ++i) {
        auto b = i % 3 == 0 ? mips : i % 3 == 1 ? File(4, 4, 1, "DX10", 98, seven) : File(4, 4, 1, "DXT5", 0, three);
        for (int k = 0; k < 5; ++k) b[4 + rng() % (b.size() - 4)] = static_cast<std::uint8_t>(rng());
        b.resize(b.size() - rng() % 60);
        const auto q = read(b, i % 2 ? 16 : 0);
        if (q.w) check(q.px.size() == static_cast<std::size_t>(q.w) * q.h * 4, "a damaged one: its size");
    }
    std::cout << (bad ? std::to_string(bad) + " wrong\n" : "all right\n");
    return bad != 0;
}
