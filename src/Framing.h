// Framing (2.1.1): where the figure is in a Phantasm Figure still, so the picture can be cut down to it.
// A Figure still is the NPC on the view's backdrop and floor, both smooth; the figure is edges and texture. The still
// is looked at about 320 px wide: blurred a little, its edges (Sobel) kept where they are strong for this picture,
// and the box of the columns and rows with enough of them is the figure (a shadow's soft edge and a stray speck do
// not reach the count). The cut is a square around that box with some room, never under half the picture.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Framing
{
    struct Box
    {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // the figure, in the still's pixels (inclusive)
        bool found = false;
    };
    struct Cut
    {
        int x = 0, y = 0, side = 0;   // a square in the still's pixels
        bool cut = false;             // false: keep the still as it is
    };

    inline Box FindFigure(const std::uint8_t* a_rgba, int a_w, int a_h)
    {
        Box box;
        if (!a_rgba || a_w < 64 || a_h < 64) return box;
        const int f = std::max(1, std::min(a_w, a_h) / 320);
        const int w = a_w / f, h = a_h / f;
        std::vector<float> g(static_cast<std::size_t>(w) * h), t(g.size());
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                unsigned sum = 0;
                for (int dy = 0; dy < f; ++dy) {
                    const std::uint8_t* p = a_rgba + (static_cast<std::size_t>(y * f + dy) * a_w + static_cast<std::size_t>(x) * f) * 4;
                    for (int dx = 0; dx < f; ++dx, p += 4) sum += (77u * p[0] + 150u * p[1] + 29u * p[2]) >> 8;
                }
                g[static_cast<std::size_t>(y) * w + x] = static_cast<float>(sum) / static_cast<float>(f * f);
            }
        }
        // two passes of a 3x3 box: about a Gaussian of 1.2 px
        for (int pass = 0; pass < 2; ++pass) {
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const int a = std::max(0, x - 1), b = std::min(w - 1, x + 1);
                    const std::size_t r = static_cast<std::size_t>(y) * w;
                    t[r + x] = (g[r + a] + g[r + x] + g[r + b]) / 3.0f;
                }
            }
            for (int y = 0; y < h; ++y) {
                const int a = std::max(0, y - 1), b = std::min(h - 1, y + 1);
                for (int x = 0; x < w; ++x) g[static_cast<std::size_t>(y) * w + x] = (t[static_cast<std::size_t>(a) * w + x] + t[static_cast<std::size_t>(y) * w + x] + t[static_cast<std::size_t>(b) * w + x]) / 3.0f;
            }
        }
        std::vector<float> mag(g.size(), 0.0f);
        const auto at = [&](int x, int y) { return g[static_cast<std::size_t>(y) * w + x]; };
        for (int y = 2; y < h - 2; ++y) {
            for (int x = 2; x < w - 2; ++x) {
                const float gx = (at(x + 1, y - 1) + 2 * at(x + 1, y) + at(x + 1, y + 1)) - (at(x - 1, y - 1) + 2 * at(x - 1, y) + at(x - 1, y + 1));
                const float gy = (at(x - 1, y + 1) + 2 * at(x, y + 1) + at(x + 1, y + 1)) - (at(x - 1, y - 1) + 2 * at(x, y - 1) + at(x + 1, y - 1));
                mag[static_cast<std::size_t>(y) * w + x] = std::sqrt(gx * gx + gy * gy);
            }
        }
        std::vector<float> sorted(mag);
        const auto k = static_cast<std::size_t>(static_cast<double>(sorted.size()) * 0.995);
        std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(k), sorted.end());
        const float thr = std::max(8.0f, 0.18f * sorted[k]);
        std::vector<int> cols(w, 0), rows(h, 0);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (mag[static_cast<std::size_t>(y) * w + x] > thr) ++cols[x], ++rows[y];
            }
        }
        const int ck = std::max(2, h / 80), rk = std::max(2, w / 80);
        int x0 = -1, x1 = -1, y0 = -1, y1 = -1;
        for (int x = 0; x < w; ++x) if (cols[x] >= ck) { if (x0 < 0) x0 = x; x1 = x; }
        for (int y = 0; y < h; ++y) if (rows[y] >= rk) { if (y0 < 0) y0 = y; y1 = y; }
        if (x0 < 0 || y0 < 0 || x1 - x0 < w / 20 || y1 - y0 < h / 20) return box;   // nothing like a figure
        box.x0 = x0 * f;
        box.y0 = y0 * f;
        box.x1 = std::min(a_w - 1, (x1 + 1) * f - 1);
        box.y1 = std::min(a_h - 1, (y1 + 1) * f - 1);
        box.found = true;
        return box;
    }

    // The square to keep: the box with room around it (more over the head, for a raised hand or hair the edges
    // missed), at least half the still's side, moved inside the still. Not cut when it would keep nearly all of it.
    inline Cut CutAround(const Box& a_box, int a_w, int a_h)
    {
        Cut c;
        if (!a_box.found) return c;
        const int bw = a_box.x1 - a_box.x0 + 1, bh = a_box.y1 - a_box.y0 + 1;
        const int big = std::max(bw, bh);
        const int full = std::min(a_w, a_h);
        int side = static_cast<int>(std::lround(big * 1.16));
        side = std::clamp(side, full / 2, full);
        if (side >= full * 92 / 100) return c;
        const int cx = (a_box.x0 + a_box.x1) / 2;
        // vertically: the box's middle, raised a little (room over the head is kept before room under the feet)
        const int cy = (a_box.y0 + a_box.y1) / 2 - static_cast<int>(std::lround(big * 0.02));
        c.x = std::clamp(cx - side / 2, 0, a_w - side);
        c.y = std::clamp(cy - side / 2, 0, a_h - side);
        c.side = side;
        c.cut = true;
        return c;
    }

    inline std::vector<std::uint8_t> Crop(const std::vector<std::uint8_t>& a_rgba, int a_w, const Cut& a_c)
    {
        std::vector<std::uint8_t> out(static_cast<std::size_t>(a_c.side) * a_c.side * 4);
        for (int y = 0; y < a_c.side; ++y) {
            const auto* src = a_rgba.data() + (static_cast<std::size_t>(a_c.y + y) * a_w + a_c.x) * 4;
            std::copy(src, src + static_cast<std::size_t>(a_c.side) * 4, out.data() + static_cast<std::size_t>(y) * a_c.side * 4);
        }
        return out;
    }

    // Anatomical region crop on a full-figure Phantasm still ("bust", "groin", "butt"), using the detected figure box.
    inline Cut CutTarget(const Box& a_box, int a_w, int a_h, std::string_view a_target, float a_yawDeg = 0.0f, float a_pitchDeg = 0.0f)
    {
        Cut c;
        const int full = std::min(a_w, a_h);
        if (full < 64) return c;
        int x0 = a_box.found ? a_box.x0 : a_w / 4;
        int x1 = a_box.found ? a_box.x1 : (a_w * 3) / 4;
        int y0 = a_box.found ? a_box.y0 : a_h / 12;
        int y1 = a_box.found ? a_box.y1 : (a_h * 11) / 12;
        const int bh = std::max(full / 3, y1 - y0 + 1);
        float fracY = 0.27f, fracSide = 0.40f;
        if (a_target == "bust") {
            fracY = 0.27f;
            fracSide = 0.40f;
        } else if (a_target == "groin") {
            fracY = 0.50f;
            fracSide = 0.38f;
        } else if (a_target == "butt") {
            fracY = 0.49f;
            fracSide = 0.40f;
        } else {
            return c;
        }
        const int side = std::clamp(static_cast<int>(std::lround(bh * fracSide)), std::min(full, 160), full);
        const int cx = (x0 + x1) / 2 - static_cast<int>(std::lround(std::clamp(a_yawDeg, -35.0f, 35.0f) / 60.0f * static_cast<float>(side)));
        const int cy = y0 + static_cast<int>(std::lround(bh * fracY)) + static_cast<int>(std::lround(std::clamp(a_pitchDeg, -35.0f, 35.0f) / 70.0f * static_cast<float>(side)));
        c.side = side;
        c.x = std::clamp(cx - side / 2, 0, a_w - side);
        c.y = std::clamp(cy - side / 2, 0, a_h - side);
        c.cut = true;
        return c;
    }

    inline std::vector<std::uint8_t> ScaleSquare(const std::vector<std::uint8_t>& a_rgba, int a_srcSide, int a_dstSide)
    {
        if (a_srcSide <= 0 || a_dstSide <= 0 || a_srcSide == a_dstSide) return a_rgba;
        std::vector<std::uint8_t> out(static_cast<std::size_t>(a_dstSide) * a_dstSide * 4);
        const float scale = static_cast<float>(a_srcSide) / static_cast<float>(a_dstSide);
        for (int y = 0; y < a_dstSide; ++y) {
            const float sy = std::clamp((static_cast<float>(y) + 0.5f) * scale - 0.5f, 0.0f, static_cast<float>(a_srcSide - 1));
            const int y0 = static_cast<int>(sy), y1 = std::min(y0 + 1, a_srcSide - 1);
            const float ay = sy - static_cast<float>(y0);
            for (int x = 0; x < a_dstSide; ++x) {
                const float sx = std::clamp((static_cast<float>(x) + 0.5f) * scale - 0.5f, 0.0f, static_cast<float>(a_srcSide - 1));
                const int x0 = static_cast<int>(sx), x1 = std::min(x0 + 1, a_srcSide - 1);
                const float ax = sx - static_cast<float>(x0);
                const auto at = [&](int px, int py, int ch) {
                    return static_cast<float>(a_rgba[(static_cast<std::size_t>(py) * a_srcSide + px) * 4 + ch]);
                };
                auto* dst = &out[(static_cast<std::size_t>(y) * a_dstSide + x) * 4];
                for (int ch = 0; ch < 4; ++ch) {
                    const float v = (at(x0, y0, ch) * (1.0f - ax) + at(x1, y0, ch) * ax) * (1.0f - ay) +
                                    (at(x0, y1, ch) * (1.0f - ax) + at(x1, y1, ch) * ax) * ay;
                    dst[ch] = static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
                }
            }
        }
        return out;
    }

    // Rotates a square RGBA image by a_rollDeg, zooming slightly so no black corners appear.
    inline std::vector<std::uint8_t> RotateZoom(const std::vector<std::uint8_t>& a_rgba, int a_side, float a_rollDeg)
    {
        const float deg = std::clamp(a_rollDeg, -45.0f, 45.0f);
        if (a_side < 8 || std::abs(deg) < 0.5f) return a_rgba;
        const float rad = deg * 0.0174532925f;
        const float cs = std::cos(rad), sn = std::sin(rad);
        const float invZoom = 1.0f / (std::abs(cs) + std::abs(sn));
        const float mid = (static_cast<float>(a_side) - 1.0f) * 0.5f;
        std::vector<std::uint8_t> out(a_rgba.size());
        for (int y = 0; y < a_side; ++y) {
            const float dy = (static_cast<float>(y) - mid) * invZoom;
            for (int x = 0; x < a_side; ++x) {
                const float dx = (static_cast<float>(x) - mid) * invZoom;
                const float sx = std::clamp(mid + dx * cs + dy * sn, 0.0f, static_cast<float>(a_side - 1));
                const float sy = std::clamp(mid - dx * sn + dy * cs, 0.0f, static_cast<float>(a_side - 1));
                const int x0 = static_cast<int>(sx), x1 = std::min(x0 + 1, a_side - 1);
                const int y0 = static_cast<int>(sy), y1 = std::min(y0 + 1, a_side - 1);
                const float ax = sx - static_cast<float>(x0), ay = sy - static_cast<float>(y0);
                const auto at = [&](int px, int py, int ch) {
                    return static_cast<float>(a_rgba[(static_cast<std::size_t>(py) * a_side + px) * 4 + ch]);
                };
                auto* dst = &out[(static_cast<std::size_t>(y) * a_side + x) * 4];
                for (int ch = 0; ch < 4; ++ch) {
                    const float v = (at(x0, y0, ch) * (1.0f - ax) + at(x1, y0, ch) * ax) * (1.0f - ay) +
                                    (at(x0, y1, ch) * (1.0f - ax) + at(x1, y1, ch) * ax) * ay;
                    dst[ch] = static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
                }
            }
        }
        return out;
    }
}
