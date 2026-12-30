#pragma once

// Pictures from outside the game (2.6.6): the parts of Share.cpp with no Windows and no game in them, tested by
// tests/live/share.cpp. Pixels are RGBA8 with the colours multiplied by their alpha, as Windows hands them over.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace ShareCore
{
    inline constexpr const char* kKinds[] = { ".jpg", ".jpeg", ".jfif", ".png", ".bmp", ".gif", ".tif", ".tiff", ".webp" };

    inline bool IsPicture(std::string a_name)
    {
        std::transform(a_name.begin(), a_name.end(), a_name.begin(), [](unsigned char c) { return c < 128 ? static_cast<char>(std::tolower(c)) : static_cast<char>(c); });
        return std::any_of(std::begin(kKinds), std::end(kKinds), [&](std::string_view k) { return a_name.size() > k.size() && a_name.ends_with(k); });
    }

    // A photo's own word on which way is up (EXIF 274, 1 to 8): the pixels turned as it is meant to be seen.
    inline void Upright(std::vector<std::uint8_t>& a_px, int& a_w, int& a_h, int a_turn)
    {
        if (a_turn < 2 || a_turn > 8 || a_w < 1 || a_h < 1 || a_px.size() < static_cast<std::size_t>(a_w) * a_h * 4) return;
        const int w = a_w, h = a_h, ow = a_turn >= 5 ? h : w, oh = a_turn >= 5 ? w : h;
        std::vector<std::uint8_t> out(static_cast<std::size_t>(ow) * oh * 4);
        for (int y = 0; y < oh; ++y) {
            for (int x = 0; x < ow; ++x) {
                int sx = x, sy = y;
                switch (a_turn) {
                case 2: sx = w - 1 - x; break;
                case 3: sx = w - 1 - x, sy = h - 1 - y; break;
                case 4: sy = h - 1 - y; break;
                case 5: sx = y, sy = x; break;
                case 6: sx = y, sy = h - 1 - x; break;
                case 7: sx = w - 1 - y, sy = h - 1 - x; break;
                default: sx = w - 1 - y, sy = x; break;   // 8
                }
                std::memcpy(&out[(static_cast<std::size_t>(y) * ow + x) * 4], &a_px[(static_cast<std::size_t>(sy) * w + sx) * 4], 4);
            }
        }
        a_px = std::move(out);
        a_w = ow, a_h = oh;
    }

    // What is see-through gets a ground: a dark one under a light drawing, a white one under a dark one. (A JPEG has no
    // see-through, and black words on nothing would be black on black.)
    inline void Ground(std::vector<std::uint8_t>& a_px)
    {
        double light = 0.0, solid = 0.0;
        bool clear = false;
        for (std::size_t i = 0; i + 3 < a_px.size(); i += 4) {
            if (a_px[i + 3] == 255) { if (!clear || i % 64 == 0) light += a_px[i] * 0.299 + a_px[i + 1] * 0.587 + a_px[i + 2] * 0.114, solid += 255.0; continue; }
            clear = true;
            light += a_px[i] * 0.299 + a_px[i + 1] * 0.587 + a_px[i + 2] * 0.114, solid += a_px[i + 3];
        }
        if (!clear) return;
        const int g = solid > 0.0 && light / solid > 0.6 ? 28 : 255;
        for (std::size_t i = 0; i + 3 < a_px.size(); i += 4) {
            const int rest = 255 - a_px[i + 3];
            if (!rest) continue;
            for (int c = 0; c < 3; ++c) a_px[i + c] = static_cast<std::uint8_t>(std::min(255, a_px[i + c] + (g * rest + 127) / 255));
            a_px[i + 3] = 255;
        }
    }

    // A picture as the clipboard keeps it (CF_DIB: a bitmap without its file header), as a .bmp file. Empty: not one.
    inline std::vector<std::uint8_t> BmpOf(const std::uint8_t* a_dib, std::size_t a_size)
    {
        const auto u32 = [&](std::size_t at) { std::uint32_t v = 0; std::memcpy(&v, a_dib + at, 4); return v; };
        const auto u16 = [&](std::size_t at) { std::uint16_t v = 0; std::memcpy(&v, a_dib + at, 2); return v; };
        if (!a_dib || a_size < 40) return {};
        const std::uint32_t head = u32(0), packed = u32(16), used = u32(32);
        const int bits = u16(14);
        if (head < 40 || head > a_size || a_size > 0x7FFFFFFF) return {};
        std::uint64_t at = 14ull + head;
        if (head == 40 && packed == 3) at += 12;                                                // the colours' masks behind it
        if (bits <= 8) at += 4ull * (used ? std::min<std::uint32_t>(used, 256) : 1u << bits);   // its table of colours
        else at += 4ull * std::min<std::uint32_t>(used, 256);
        if (at >= 14 + a_size) return {};
        std::vector<std::uint8_t> out(14 + a_size);
        const auto put = [&](std::size_t p, std::uint32_t v) { std::memcpy(&out[p], &v, 4); };
        out[0] = 'B', out[1] = 'M';
        put(2, static_cast<std::uint32_t>(out.size()));
        put(10, static_cast<std::uint32_t>(at));
        std::memcpy(&out[14], a_dib, a_size);
        return out;
    }
}
