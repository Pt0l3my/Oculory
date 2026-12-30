#pragma once

// The game's pictures (.dds) read by the processor alone (2.7.2), for the dragons' portraits (DragonArt.h): plain ones and the
// packed kinds Skyrim uses (BC1 to BC5 and BC7). Bytes in, RGBA8 out, at the size nearest above the one asked for. No Windows and
// no game in it: tests/live/dds.cpp.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace DdsCore
{
    struct Picture
    {
        int w = 0, h = 0;
        std::vector<std::uint8_t> px;   // RGBA8
        bool two = false;               // red and green alone (a BC5 normal map): blue is to be worked out
    };
    using Block = std::array<std::uint8_t, 64>;   // 4 x 4 RGBA

    inline void Colours(const std::uint8_t* p, Block& o, bool a_punch)   // BC1's half
    {
        const std::uint32_t c0 = p[0] | p[1] << 8, c1 = p[2] | p[3] << 8;
        std::array<std::array<int, 4>, 4> c{};
        const auto open = [](std::uint32_t v) { const int r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31; return std::array<int, 4>{ r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 255 }; };
        c[0] = open(c0), c[1] = open(c1);
        for (int k = 0; k < 3; ++k) {
            if (c0 > c1 || !a_punch) c[2][k] = (2 * c[0][k] + c[1][k] + 1) / 3, c[3][k] = (c[0][k] + 2 * c[1][k] + 1) / 3;
            else c[2][k] = (c[0][k] + c[1][k]) / 2, c[3][k] = 0;
        }
        c[2][3] = 255, c[3][3] = c0 > c1 || !a_punch ? 255 : 0;
        std::uint32_t bits;
        std::memcpy(&bits, p + 4, 4);
        for (int i = 0; i < 16; ++i, bits >>= 2) for (int k = 0; k < 4; ++k) o[static_cast<std::size_t>(i * 4 + k)] = static_cast<std::uint8_t>(c[bits & 3][static_cast<std::size_t>(k)]);
    }
    inline void Single(const std::uint8_t* p, Block& o, int a_to)   // BC4: one channel
    {
        std::array<int, 8> a{ p[0], p[1] };
        for (int i = 2; i < 8; ++i) a[static_cast<std::size_t>(i)] = p[0] > p[1] ? ((8 - i) * p[0] + (i - 1) * p[1] + 3) / 7 : i < 6 ? ((6 - i) * p[0] + (i - 1) * p[1] + 2) / 5 : i == 6 ? 0 : 255;
        std::uint64_t bits = 0;
        std::memcpy(&bits, p + 2, 6);
        for (int i = 0; i < 16; ++i, bits >>= 3) o[static_cast<std::size_t>(i * 4 + a_to)] = static_cast<std::uint8_t>(a[bits & 7]);
    }

    // ---- BC7 ------------------------------------------------------------------------------------------------------------
    inline constexpr std::uint16_t kTwo[64]{ 0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000, 0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
        0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22 };
    inline constexpr std::uint32_t kThree[64]{ 0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500, 0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200,
        0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600, 0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254 };
    inline constexpr std::uint8_t kFix2[64]{ 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2, 15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15 };
    inline constexpr std::uint8_t kFix3a[64]{ 3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15, 8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3 };
    inline constexpr std::uint8_t kFix3b[64]{ 15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8, 15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8 };
    inline constexpr std::uint8_t kSteps2[4]{ 0, 21, 43, 64 }, kSteps3[8]{ 0, 9, 18, 27, 37, 46, 55, 64 }, kSteps4[16]{ 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };
    struct Mode { int parts, partBits, turn, pick, colour, alpha, own, shared, index, index2; };
    inline constexpr Mode kModes[8]{ { 3, 4, 0, 0, 4, 0, 1, 0, 3, 0 }, { 2, 6, 0, 0, 6, 0, 0, 1, 3, 0 }, { 3, 6, 0, 0, 5, 0, 0, 0, 2, 0 }, { 2, 6, 0, 0, 7, 0, 1, 0, 2, 0 }, { 1, 0, 2, 1, 5, 6, 0, 0, 2, 3 }, { 1, 0, 2, 0, 7, 8, 0, 0, 2, 2 }, { 1, 0, 0, 0, 7, 7, 1, 0, 4, 0 }, { 2, 6, 0, 0, 5, 5, 1, 0, 2, 0 } };

    inline void Seven(const std::uint8_t* p, Block& o)
    {
        int at = 0;
        const auto bits = [&](int n) {
            int v = 0;
            for (int i = 0; i < n; ++i, ++at) v |= (p[at >> 3] >> (at & 7) & 1) << i;
            return v;
        };
        int mode = 0;
        while (mode < 8 && !bits(1)) ++mode;
        if (mode > 7) { o.fill(0); return; }
        const auto& m = kModes[mode];
        const int part = bits(m.partBits), turn = bits(m.turn), pick = bits(m.pick), ends = m.parts * 2;
        std::array<std::array<int, 4>, 6> e{};
        for (int c = 0; c < 3; ++c) for (int i = 0; i < ends; ++i) e[i][c] = bits(m.colour);
        for (int i = 0; i < ends; ++i) e[i][3] = m.alpha ? bits(m.alpha) : 255;
        int cb = m.colour, ab = m.alpha;
        if (m.own || m.shared) {
            std::array<int, 6> low{};
            if (m.own) for (int i = 0; i < ends; ++i) low[i] = bits(1);
            else for (int i = 0; i < m.parts; ++i) low[i * 2] = low[i * 2 + 1] = bits(1);
            for (int i = 0; i < ends; ++i) {
                for (int c = 0; c < 3; ++c) e[i][c] = e[i][c] << 1 | low[i];
                if (m.alpha) e[i][3] = e[i][3] << 1 | low[i];
            }
            ++cb;
            if (m.alpha) ++ab;
        }
        for (int i = 0; i < ends; ++i) {
            for (int c = 0; c < 3; ++c) e[i][c] = e[i][c] << (8 - cb), e[i][c] |= e[i][c] >> cb;
            if (m.alpha) e[i][3] = e[i][3] << (8 - ab), e[i][3] |= e[i][3] >> ab;
        }
        const auto of = [&](int i) { return m.parts == 1 ? 0 : m.parts == 2 ? kTwo[part] >> i & 1 : static_cast<int>(kThree[part] >> (2 * i) & 3); };
        const auto fixed = [&](int i) { return i == 0 || (m.parts == 2 && i == kFix2[part]) || (m.parts == 3 && (i == kFix3a[part] || i == kFix3b[part])); };
        std::array<int, 16> a{}, b{};
        for (int i = 0; i < 16; ++i) a[i] = bits(m.index - (fixed(i) ? 1 : 0));
        if (m.index2) for (int i = 0; i < 16; ++i) b[i] = bits(m.index2 - (i == 0 ? 1 : 0));
        const auto step = [](int n, int i) { return n == 2 ? kSteps2[i] : n == 3 ? kSteps3[i] : kSteps4[i]; };
        for (int i = 0; i < 16; ++i) {
            const int s = of(i) * 2;
            int wc = step(m.index, a[i]), wa = wc;
            if (m.index2) { wa = step(m.index2, b[i]); if (pick) std::swap(wc, wa); }
            std::array<int, 4> px{};
            for (int c = 0; c < 4; ++c) { const int w = c == 3 ? wa : wc; px[c] = ((64 - w) * e[s][c] + w * e[s + 1][c] + 32) >> 6; }
            if (turn) std::swap(px[3], px[turn - 1]);
            for (int c = 0; c < 4; ++c) o[static_cast<std::size_t>(i * 4 + c)] = static_cast<std::uint8_t>(px[c]);
        }
    }

    // a_least: the size wanted: the smallest stored one that is not smaller (0 the largest).
    inline Picture Read(const std::uint8_t* p, std::size_t n, int a_least = 0)
    {
        Picture out;
        if (n < 128 || std::memcmp(p, "DDS ", 4) != 0) return out;
        const auto u32 = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, p + at, 4); return v; };
        int h = static_cast<int>(u32(12)), w = static_cast<int>(u32(16)), mips = std::max(1, static_cast<int>(u32(28)));
        const auto flags = u32(80), four = u32(84), depth = u32(88);
        std::size_t at = 128;
        if (w < 1 || h < 1 || w > 16384 || h > 16384) return out;
        const auto cc = [](const char* s) { return static_cast<std::uint32_t>(s[0]) | static_cast<std::uint32_t>(s[1]) << 8 | static_cast<std::uint32_t>(s[2]) << 16 | static_cast<std::uint32_t>(s[3]) << 24; };
        int kind = 0;   // 1 to 5 and 7: BC; 32: four bytes; 24
        std::array<std::uint32_t, 4> mask{ u32(92), u32(96), u32(100), u32(104) };
        if (flags & 4) {
            if (four == cc("DXT1")) kind = 1;
            else if (four == cc("DXT3") || four == cc("DXT2")) kind = 2;
            else if (four == cc("DXT5") || four == cc("DXT4")) kind = 3;
            else if (four == cc("ATI1") || four == cc("BC4U")) kind = 4;
            else if (four == cc("ATI2") || four == cc("BC5U")) kind = 5;
            else if (four == cc("DX10") && n >= 148) {
                const auto f = u32(128);
                at = 148;
                if (f >= 70 && f <= 72) kind = 1;
                else if (f >= 73 && f <= 75) kind = 2;
                else if (f >= 76 && f <= 78) kind = 3;
                else if (f == 79 || f == 80) kind = 4;
                else if (f == 82 || f == 83) kind = 5;
                else if (f >= 97 && f <= 99) kind = 7;
                else if (f == 28 || f == 29) kind = 32, mask = { 0xff, 0xff00, 0xff0000, 0xff000000 };
                else if (f == 87 || f == 91 || f == 88 || f == 93) kind = 32, mask = { 0xff0000, 0xff00, 0xff, f == 87 || f == 91 ? 0xff000000u : 0u };
            }
        } else if (depth == 32 || depth == 24 || depth == 16 || depth == 8) kind = static_cast<int>(depth);
        if (!kind) return out;
        const std::size_t cell = kind == 1 || kind == 4 ? 8 : 16;
        const auto bytes = [&](int x, int y) { return kind < 8 ? static_cast<std::size_t>((x + 3) / 4) * ((y + 3) / 4) * cell : static_cast<std::size_t>(x) * y * (kind / 8); };
        while (a_least > 0 && mips > 1 && std::max(w, h) / 2 >= a_least && at + bytes(w, h) < n) at += bytes(w, h), w = std::max(1, w / 2), h = std::max(1, h / 2), --mips;
        if (at + bytes(w, h) > n) return out;
        out.w = w, out.h = h, out.two = kind == 5;
        out.px.assign(static_cast<std::size_t>(w) * h * 4, 255);
        if (kind < 8) {
            Block o;
            for (int by = 0; by * 4 < h; ++by) {
                for (int bx = 0; bx * 4 < w; ++bx, at += cell) {
                    o.fill(255);
                    if (kind == 1) Colours(p + at, o, true);
                    else if (kind == 2) { Colours(p + at + 8, o, false); for (int i = 0; i < 16; ++i) o[static_cast<std::size_t>(i * 4 + 3)] = static_cast<std::uint8_t>((p[at + static_cast<std::size_t>(i / 2)] >> (i % 2 * 4) & 15) * 17); }
                    else if (kind == 3) Colours(p + at + 8, o, false), Single(p + at, o, 3);
                    else if (kind == 4) { Single(p + at, o, 0); for (int i = 0; i < 16; ++i) o[static_cast<std::size_t>(i * 4 + 1)] = o[static_cast<std::size_t>(i * 4 + 2)] = o[static_cast<std::size_t>(i * 4)]; }
                    else if (kind == 5) Single(p + at, o, 0), Single(p + at + 8, o, 1);
                    else Seven(p + at, o);
                    for (int y = 0; y < 4 && by * 4 + y < h; ++y) for (int x = 0; x < 4 && bx * 4 + x < w; ++x) std::memcpy(&out.px[(static_cast<std::size_t>(by * 4 + y) * w + (bx * 4 + x)) * 4], &o[static_cast<std::size_t>((y * 4 + x) * 4)], 4);
                }
            }
            return out;
        }
        const int step = kind / 8;
        const auto part = [](std::uint32_t v, std::uint32_t m) {
            if (!m) return 255;
            int s = 0;
            while (!(m >> s & 1)) ++s;
            const auto top = m >> s;
            return static_cast<int>((static_cast<std::uint64_t>((v & m) >> s) * 255 + top / 2) / top);
        };
        if (kind == 8 && !mask[0]) mask = { 0xff, 0xff, 0xff, 0 };
        for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h; ++i) {
            std::uint32_t v = 0;
            std::memcpy(&v, p + at + i * static_cast<std::size_t>(step), static_cast<std::size_t>(step));
            for (std::size_t k = 0; k < 4; ++k) out.px[i * 4 + k] = static_cast<std::uint8_t>(k == 3 && !mask[3] ? 255 : part(v, mask[k]));
        }
        return out;
    }
}
