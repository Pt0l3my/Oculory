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
}
