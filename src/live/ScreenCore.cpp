// Live device screens (2.1.4, phase 1): the game-free part. See ScreenCore.h.
#include "ScreenCore.h"
#include "OwnEmoji.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__) || defined(__clang__)
#    pragma GCC diagnostic push
#    pragma GCC diagnostic ignored "-Wunused-function"
#elif defined(_MSC_VER)
#    pragma warning(push, 0)
#endif
#include "stb/stb_truetype.h"
#if defined(__GNUC__) || defined(__clang__)
#    pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#    pragma warning(pop)
#endif

namespace Live
{
    namespace
    {
        float Clamp01(float a_v) { return a_v < 0.0f ? 0.0f : a_v > 1.0f ? 1.0f : a_v; }
        float Smooth(float a_u) { a_u = Clamp01(a_u); return a_u * a_u * (3.0f - 2.0f * a_u); }
        float Lerp(float a, float b, float t) { return a + (b - a) * t; }

        // signed distance from p to a rounded rectangle centred at the origin (half sizes hx, hy, corner r)
        float RoundRectDist(float a_px, float a_py, float a_hx, float a_hy, float a_r)
        {
            const float qx = std::fabs(a_px) - (a_hx - a_r), qy = std::fabs(a_py) - (a_hy - a_r);
            const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
            return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - a_r;
        }

        std::uint32_t NextCp(const std::string& a_s, std::size_t& a_i)
        {
            const auto c = static_cast<unsigned char>(a_s[a_i]);
            int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
            if (n < 0 || a_i + n >= a_s.size() + (n == 0 ? 1 : 0)) {
                ++a_i;
                return 0xFFFD;
            }
            std::uint32_t cp = n == 0 ? c : n == 1 ? (c & 0x1F) : n == 2 ? (c & 0x0F) : (c & 0x07);
            for (int k = 1; k <= n; ++k) {
                if (a_i + k >= a_s.size()) {
                    a_i = a_s.size();
                    return 0xFFFD;
                }
                cp = (cp << 6) | (static_cast<unsigned char>(a_s[a_i + k]) & 0x3F);
            }
            a_i += n + 1;
            return cp;
        }

        bool Invisible(std::uint32_t a_cp)   // joiners, variation selectors, skin tones: dropped (each emoji drawn alone)
        {
            return a_cp == 0xFE0F || a_cp == 0xFE0E || a_cp == 0x200D || a_cp == 0x200B || (a_cp >= 0x1F3FB && a_cp <= 0x1F3FF);
        }

        bool EmojiRange(std::uint32_t a_cp)
        {
            return a_cp >= 0x1F000 || (a_cp >= 0x2600 && a_cp <= 0x27BF) || (a_cp >= 0x2300 && a_cp <= 0x23FF) || (a_cp >= 0x2B00 && a_cp <= 0x2BFF) ||
                   a_cp == 0x3030 || a_cp == 0x303D || a_cp == 0x2764 || a_cp == 0x25C6 || (a_cp >= 0xE110 && a_cp < 0xE180);
        }

        std::uint16_t U16(const std::uint8_t* a_p) { return static_cast<std::uint16_t>((a_p[0] << 8) | a_p[1]); }
        std::uint32_t U32(const std::uint8_t* a_p) { return (std::uint32_t(a_p[0]) << 24) | (std::uint32_t(a_p[1]) << 16) | (std::uint32_t(a_p[2]) << 8) | a_p[3]; }
    }

    Rgba Hex(std::uint32_t a_rgb, std::uint8_t a_a)
    {
        return { static_cast<std::uint8_t>(a_rgb >> 16), static_cast<std::uint8_t>(a_rgb >> 8), static_cast<std::uint8_t>(a_rgb), a_a };
    }

    // ---- canvas ---------------------------------------------------------------------------------------------------------
    void Canvas::Resize(int a_w, int a_h)
    {
        m_img.w = std::max(a_w, 1);
        m_img.h = std::max(a_h, 1);
        m_img.px.assign(static_cast<std::size_t>(m_img.w) * m_img.h * 4, 0);
        NoClip();
    }
    void Canvas::NoClip() { m_cx0 = 0, m_cy0 = 0, m_cx1 = m_img.w, m_cy1 = m_img.h; }
    void Canvas::Clip(const Rect& a_r)
    {
        m_cx0 = std::clamp(static_cast<int>(std::floor(a_r.x)), 0, m_img.w);
        m_cy0 = std::clamp(static_cast<int>(std::floor(a_r.y)), 0, m_img.h);
        m_cx1 = std::clamp(static_cast<int>(std::ceil(a_r.x + a_r.w)), 0, m_img.w);
        m_cy1 = std::clamp(static_cast<int>(std::ceil(a_r.y + a_r.h)), 0, m_img.h);
    }
    void Canvas::Clear(Rgba a_c)
    {
        for (int y = m_cy0; y < m_cy1; ++y) {
            auto* d = &m_img.px[(static_cast<std::size_t>(y) * m_img.w + m_cx0) * 4];
            for (int x = m_cx0; x < m_cx1; ++x, d += 4) d[0] = a_c.r, d[1] = a_c.g, d[2] = a_c.b, d[3] = a_c.a;
        }
    }
    void Canvas::Blend(int a_x, int a_y, Rgba a_c, float a_cover)
    {
        if (a_x < m_cx0 || a_y < m_cy0 || a_x >= m_cx1 || a_y >= m_cy1 || a_cover <= 0.0f) return;
        auto* d = &m_img.px[(static_cast<std::size_t>(a_y) * m_img.w + a_x) * 4];
        const float a = Clamp01(a_cover) * a_c.a / 255.0f;
        if (a >= 0.999f) {
            d[0] = a_c.r, d[1] = a_c.g, d[2] = a_c.b, d[3] = 255;
            return;
        }
        const float da = d[3] / 255.0f, oa = a + da * (1.0f - a);
        if (oa <= 0.0f) return;
        for (int k = 0; k < 3; ++k) {
            const float sc = (&a_c.r)[k], dc = d[k];
            d[k] = static_cast<std::uint8_t>(std::lround((sc * a + dc * da * (1.0f - a)) / oa));
        }
        d[3] = static_cast<std::uint8_t>(std::lround(oa * 255.0f));
    }
    void Canvas::Fill(const Rect& a_r, Rgba a_c, float a_radius)
    {
        const float hx = a_r.w / 2, hy = a_r.h / 2, cx = a_r.x + hx, cy = a_r.y + hy, r = std::min({ a_radius, hx, hy });
        const int x0 = std::max(m_cx0, static_cast<int>(std::floor(a_r.x))), x1 = std::min(m_cx1, static_cast<int>(std::ceil(a_r.x + a_r.w)));
        const int y0 = std::max(m_cy0, static_cast<int>(std::floor(a_r.y))), y1 = std::min(m_cy1, static_cast<int>(std::ceil(a_r.y + a_r.h)));
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) Blend(x, y, a_c, 0.5f - RoundRectDist(x + 0.5f - cx, y + 0.5f - cy, hx, hy, r));
        }
    }
    void Canvas::Frame(const Rect& a_r, Rgba a_c, float a_radius, float a_width)
    {
        const float hx = a_r.w / 2, hy = a_r.h / 2, cx = a_r.x + hx, cy = a_r.y + hy, r = std::min({ a_radius, hx, hy });
        const int x0 = std::max(m_cx0, static_cast<int>(std::floor(a_r.x))), x1 = std::min(m_cx1, static_cast<int>(std::ceil(a_r.x + a_r.w)));
        const int y0 = std::max(m_cy0, static_cast<int>(std::floor(a_r.y))), y1 = std::min(m_cy1, static_cast<int>(std::ceil(a_r.y + a_r.h)));
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const float d = RoundRectDist(x + 0.5f - cx, y + 0.5f - cy, hx, hy, r);
                Blend(x, y, a_c, Clamp01(0.5f - d) - Clamp01(0.5f - (d + a_width)));
            }
        }
    }
    void Canvas::Disc(float a_cx, float a_cy, float a_r, Rgba a_c)
    {
        const int x0 = std::max(m_cx0, static_cast<int>(a_cx - a_r - 1)), x1 = std::min(m_cx1, static_cast<int>(a_cx + a_r + 2));
        const int y0 = std::max(m_cy0, static_cast<int>(a_cy - a_r - 1)), y1 = std::min(m_cy1, static_cast<int>(a_cy + a_r + 2));
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) Blend(x, y, a_c, a_r + 0.5f - std::hypot(x + 0.5f - a_cx, y + 0.5f - a_cy));
        }
    }
    void Canvas::Ring(float a_cx, float a_cy, float a_r, float a_width, Rgba a_c)
    {
        const int x0 = std::max(m_cx0, static_cast<int>(a_cx - a_r - 1)), x1 = std::min(m_cx1, static_cast<int>(a_cx + a_r + 2));
        const int y0 = std::max(m_cy0, static_cast<int>(a_cy - a_r - 1)), y1 = std::min(m_cy1, static_cast<int>(a_cy + a_r + 2));
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const float d = std::hypot(x + 0.5f - a_cx, y + 0.5f - a_cy);
                Blend(x, y, a_c, Clamp01(a_r + 0.5f - d) - Clamp01(a_r - a_width + 0.5f - d));
            }
        }
    }
    void Canvas::Draw(const Image& a_src, const Rect& a_dst, float a_alpha, float a_radius, const Rect* a_from)
    {
        if (a_src.Empty() || a_dst.w <= 0 || a_dst.h <= 0) return;
        const Rect from = a_from ? *a_from : Rect{ 0, 0, static_cast<float>(a_src.w), static_cast<float>(a_src.h) };
        const float hx = a_dst.w / 2, hy = a_dst.h / 2, cx = a_dst.x + hx, cy = a_dst.y + hy, r = std::min({ a_radius, hx, hy });
        const int x0 = std::max(m_cx0, static_cast<int>(std::floor(a_dst.x))), x1 = std::min(m_cx1, static_cast<int>(std::ceil(a_dst.x + a_dst.w)));
        const int y0 = std::max(m_cy0, static_cast<int>(std::floor(a_dst.y))), y1 = std::min(m_cy1, static_cast<int>(std::ceil(a_dst.y + a_dst.h)));
        const float sx = from.w / a_dst.w, sy = from.h / a_dst.h;
        for (int y = y0; y < y1; ++y) {
            const float fy = std::clamp(from.y + (y + 0.5f - a_dst.y) * sy - 0.5f, 0.0f, a_src.h - 1.0f);
            const int iy = static_cast<int>(fy), iy1 = std::min(iy + 1, a_src.h - 1);
            const float ty = fy - iy;
            for (int x = x0; x < x1; ++x) {
                const float cover = r > 0.0f ? 0.5f - RoundRectDist(x + 0.5f - cx, y + 0.5f - cy, hx, hy, r) : 1.0f;
                if (cover <= 0.0f) continue;
                const float fx = std::clamp(from.x + (x + 0.5f - a_dst.x) * sx - 0.5f, 0.0f, a_src.w - 1.0f);
                const int ix = static_cast<int>(fx), ix1 = std::min(ix + 1, a_src.w - 1);
                const float tx = fx - ix;
                float c[4];
                for (int k = 0; k < 4; ++k) {
                    const auto at = [&](int a_x, int a_y) { return static_cast<float>(a_src.px[(static_cast<std::size_t>(a_y) * a_src.w + a_x) * 4 + k]); };
                    c[k] = Lerp(Lerp(at(ix, iy), at(ix1, iy), tx), Lerp(at(ix, iy1), at(ix1, iy1), tx), ty);
                }
                Blend(x, y, { static_cast<std::uint8_t>(c[0]), static_cast<std::uint8_t>(c[1]), static_cast<std::uint8_t>(c[2]), static_cast<std::uint8_t>(c[3]) },
                    std::min(cover, 1.0f) * a_alpha);
            }
        }
    }
    void Canvas::Paste(const Image& a_src, int a_x, int a_y)
    {
        if (a_src.Empty()) return;
        const int y0 = std::max(m_cy0, a_y), y1 = std::min(m_cy1, a_y + a_src.h);
        const int x0 = std::max(m_cx0, a_x), x1 = std::min(m_cx1, a_x + a_src.w);
        for (int y = y0; y < y1; ++y) {
            const auto* s = &a_src.px[(static_cast<std::size_t>(y - a_y) * a_src.w + (x0 - a_x)) * 4];
            auto* d = &m_img.px[(static_cast<std::size_t>(y) * m_img.w + x0) * 4];
            for (int x = x0; x < x1; ++x, s += 4, d += 4) {
                if (s[3] == 255) {
                    std::memcpy(d, s, 4);
                } else if (s[3]) {
                    Blend(x, y, { s[0], s[1], s[2], 255 }, s[3] / 255.0f);
                }
            }
        }
    }
    void Canvas::Mask(const std::uint8_t* a_alpha, int a_w, int a_h, int a_x, int a_y, Rgba a_c)
    {
        for (int y = 0; y < a_h; ++y) {
            for (int x = 0; x < a_w; ++x) {
                const auto v = a_alpha[static_cast<std::size_t>(y) * a_w + x];
                if (v) Blend(a_x + x, a_y + y, a_c, v / 255.0f);
            }
        }
    }

    // ---- fonts ----------------------------------------------------------------------------------------------------------
    struct Fonts::Face
    {
        std::vector<std::uint8_t> data;
        stbtt_fontinfo info{};
        // COLR v0 / CPAL (colour emoji)
        const std::uint8_t* colr = nullptr;
        std::vector<std::uint32_t> palette;   // 0xAARRGGBB, palette 0
        bool Load(const std::string& a_path)
        {
            std::ifstream in(a_path, std::ios::binary);
            if (!in) return false;
            data.assign(std::istreambuf_iterator<char>(in), {});
            return Read();
        }
        bool Read()   // data: the file
        {
            if (data.size() < 64) return false;
            const int offset = stbtt_GetFontOffsetForIndex(data.data(), 0);
            if (offset < 0 || !stbtt_InitFont(&info, data.data(), offset)) return false;
            // the colour tables, if any
            const std::uint8_t* base = data.data() + offset;
            const int tables = U16(base + 4);
            const std::uint8_t* cpal = nullptr;
            for (int i = 0; i < tables; ++i) {
                const auto* rec = base + 12 + i * 16;
                const std::uint32_t at = U32(rec + 8), len = U32(rec + 12);
                if (at + len > data.size()) continue;
                if (std::memcmp(rec, "COLR", 4) == 0) colr = data.data() + at;
                if (std::memcmp(rec, "CPAL", 4) == 0) cpal = data.data() + at;
            }
            if (colr && U16(colr) != 0 && U16(colr) != 1) colr = nullptr;
            if (cpal) {
                const int entries = U16(cpal + 2), records = U16(cpal + 6);
                const std::uint32_t arr = U32(cpal + 8);
                const int first = U16(cpal + 12);
                for (int e = 0; e < entries && first + e < records; ++e) {
                    const auto* c = cpal + arr + (first + e) * 4;   // B, G, R, A
                    palette.push_back((std::uint32_t(c[3]) << 24) | (std::uint32_t(c[2]) << 16) | (std::uint32_t(c[1]) << 8) | c[0]);
                }
            }
            if (palette.empty()) colr = nullptr;
            return true;
        }
        // the colour layers of a glyph: (layer glyph, palette index); none when it has none
        std::vector<std::pair<int, int>> Layers(int a_glyph) const
        {
            std::vector<std::pair<int, int>> out;
            if (!colr) return out;
            const int n = U16(colr + 2);
            const std::uint32_t baseOff = U32(colr + 4), layerOff = U32(colr + 8);
            int lo = 0, hi = n - 1;
            while (lo <= hi) {
                const int mid = (lo + hi) / 2;
                const auto* rec = colr + baseOff + mid * 6;
                const int g = U16(rec);
                if (g == a_glyph) {
                    const int first = U16(rec + 2), count = U16(rec + 4);
                    for (int k = 0; k < count; ++k) {
                        const auto* l = colr + layerOff + (first + k) * 4;
                        out.emplace_back(U16(l), U16(l + 2));
                    }
                    break;
                }
                if (g < a_glyph) lo = mid + 1;
                else hi = mid - 1;
            }
            return out;
        }
    };

    Fonts::Fonts() = default;
    Fonts::~Fonts() = default;

    bool Fonts::Load(const std::string& a_regular, const std::string& a_bold, const std::string& a_emoji)
    {
        m_cache.clear();
        m_reg = std::make_unique<Face>();
        if (!m_reg->Load(a_regular)) m_reg.reset();
        m_bold = std::make_unique<Face>();
        if (!m_bold->Load(a_bold)) m_bold.reset();
        m_emoji = std::make_unique<Face>();
        if (!m_emoji->Load(a_emoji)) m_emoji.reset();
        m_own = std::make_unique<Face>();
        m_own->data.assign(std::begin(OwnEmoji::kFont), std::end(OwnEmoji::kFont));
        if (!m_own->Read()) m_own.reset();
        return Ready();
    }
    bool Fonts::Ready() const { return m_reg != nullptr; }
    void Fonts::Reading(const std::string& a_file)
    {
        if (a_file == m_reading) return;
        m_reading = a_file;
        m_cache.clear();
        m_read = std::make_unique<Face>();
        if (a_file.empty() || !m_read->Load(a_file)) m_read.reset();
    }

    Fonts::Glyph Fonts::MakeEmoji(const Face& a_face, int a_glyph, float a_px, Rgba a_fg)
    {
        Glyph g;
        const auto& info = a_face.info;
        const float scale = stbtt_ScaleForMappingEmToPixels(&info, a_px);
        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&info, a_glyph, &adv, &lsb);
        g.advance = adv * scale;
        auto layers = a_face.Layers(a_glyph);
        if (layers.empty()) layers.emplace_back(a_glyph, 0xFFFF);
        int bx0 = 1 << 20, by0 = 1 << 20, bx1 = -(1 << 20), by1 = -(1 << 20);
        for (const auto& [lg, pi] : layers) {
            int x0, y0, x1, y1;
            stbtt_GetGlyphBitmapBox(&info, lg, scale, scale, &x0, &y0, &x1, &y1);
            if (x1 <= x0 || y1 <= y0) continue;
            bx0 = std::min(bx0, x0), by0 = std::min(by0, y0), bx1 = std::max(bx1, x1), by1 = std::max(by1, y1);
        }
        if (bx1 <= bx0) return g;
        g.w = bx1 - bx0, g.h = by1 - by0, g.x0 = bx0, g.y0 = by0;
        g.color.w = g.w, g.color.h = g.h;
        g.color.px.assign(static_cast<std::size_t>(g.w) * g.h * 4, 0);
        std::vector<std::uint8_t> a(static_cast<std::size_t>(g.w) * g.h);
        for (const auto& [lg, pi] : layers) {
            int x0, y0, x1, y1;
            stbtt_GetGlyphBitmapBox(&info, lg, scale, scale, &x0, &y0, &x1, &y1);
            if (x1 <= x0 || y1 <= y0) continue;
            std::fill(a.begin(), a.end(), 0);
            stbtt_MakeGlyphBitmap(&info, a.data() + (y0 - by0) * g.w + (x0 - bx0), x1 - x0, y1 - y0, g.w, scale, scale, lg);
            Rgba c = a_fg;
            if (pi != 0xFFFF && pi < static_cast<int>(a_face.palette.size())) {
                const auto v = a_face.palette[pi];
                c = { static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 24) };
            }
            for (std::size_t i = 0; i < a.size(); ++i) {   // "over" in straight alpha
                if (!a[i]) continue;
                auto* d = &g.color.px[i * 4];
                const float sa = a[i] / 255.0f * c.a / 255.0f, da = d[3] / 255.0f, oa = sa + da * (1 - sa);
                for (int k = 0; k < 3; ++k) d[k] = static_cast<std::uint8_t>(std::lround(((&c.r)[k] * sa + d[k] * da * (1 - sa)) / std::max(oa, 1e-6f)));
                d[3] = static_cast<std::uint8_t>(std::lround(oa * 255));
            }
        }
        return g;
    }

    void Fonts::Picture(std::uint32_t a_cp, Image a_img) { m_pictures[a_cp] = std::move(a_img); }

    // A picture as a sign in a line: as high as the line's emojis, no wider than half as much again, its foot a little below
    // the baseline.
    Fonts::Glyph Fonts::MakePicture(const Image& a_img, float a_px)
    {
        Glyph g;
        const float side = a_px * 1.12f, f = std::min(side / a_img.h, side * 1.5f / a_img.w);
        g.w = std::max(1, static_cast<int>(std::lround(a_img.w * f))), g.h = std::max(1, static_cast<int>(std::lround(a_img.h * f)));
        g.x0 = std::max(1, static_cast<int>(std::lround(a_px * 0.05f)));
        g.y0 = -static_cast<int>(std::lround(a_px * 0.36f + g.h / 2.0f));
        g.advance = g.w + 2.0f * g.x0;
        g.color.w = g.w, g.color.h = g.h;
        g.color.px.assign(static_cast<std::size_t>(g.w) * g.h * 4, 0);
        for (int y = 0; y < g.h; ++y) {   // each pixel the average of what it covers, the see-through ones without a say in its colour
            const int sy0 = y * a_img.h / g.h, sy1 = std::max(sy0 + 1, (y + 1) * a_img.h / g.h);
            for (int x = 0; x < g.w; ++x) {
                const int sx0 = x * a_img.w / g.w, sx1 = std::max(sx0 + 1, (x + 1) * a_img.w / g.w);
                std::uint32_t sum[4]{}, n = 0;
                for (int sy = sy0; sy < sy1; ++sy) {
                    for (int sx = sx0; sx < sx1; ++sx, ++n) {
                        const auto* p = &a_img.px[(static_cast<std::size_t>(sy) * a_img.w + sx) * 4];
                        for (int c = 0; c < 3; ++c) sum[c] += p[c] * p[3];
                        sum[3] += p[3];
                    }
                }
                auto* d = &g.color.px[(static_cast<std::size_t>(y) * g.w + x) * 4];
                if (!sum[3]) continue;
                for (int c = 0; c < 3; ++c) d[c] = static_cast<std::uint8_t>(sum[c] / sum[3]);
                d[3] = static_cast<std::uint8_t>(sum[3] / n);
            }
        }
        return g;
    }

    const Fonts::Glyph* Fonts::Get(std::uint32_t a_cp, float a_px, int a_face)
    {
        if (!m_reg) return nullptr;
        const auto q = static_cast<std::uint64_t>(std::lround(a_px * 4));
        const std::uint64_t key = (std::uint64_t(a_cp) << 24) | (q << 2) | static_cast<std::uint64_t>(a_face);
        if (const auto it = m_cache.find(key); it != m_cache.end()) return &it->second;
        if (a_cp >= 0xF0000 && a_cp < 0x100000) {   // 2.7.1
            const auto pic = m_pictures.find(a_cp);
            return &m_cache.emplace(key, pic != m_pictures.end() && !pic->second.Empty() ? MakePicture(pic->second, a_px) : Glyph{}).first->second;
        }
        Face* text = a_face == kBold && m_bold ? m_bold.get() : a_face == kRead && m_read ? m_read.get() : m_reg.get();
        if (a_face == kRead && !stbtt_FindGlyphIndex(&text->info, static_cast<int>(a_cp))) text = m_reg.get();   // a sign that face has not
        const int tg = stbtt_FindGlyphIndex(&text->info, static_cast<int>(a_cp));
        const int eg = m_emoji ? stbtt_FindGlyphIndex(&m_emoji->info, static_cast<int>(a_cp)) : 0;
        const int own = m_own ? stbtt_FindGlyphIndex(&m_own->info, static_cast<int>(a_cp)) : 0;
        Glyph g;
        if (own) {
            g = MakeEmoji(*m_own, own, a_px * 1.05f, { 216, 230, 238, 255 });
        } else if (eg && (EmojiRange(a_cp) || !tg)) {
            g = MakeEmoji(*m_emoji, eg, a_px * 1.05f, { 216, 230, 238, 255 });
        } else {
            const auto& info = text->info;
            const float scale = stbtt_ScaleForPixelHeight(&info, a_px);
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&info, static_cast<int>(a_cp), &adv, &lsb);
            g.advance = adv * scale;
            int x0, y0, x1, y1;
            stbtt_GetCodepointBitmapBox(&info, static_cast<int>(a_cp), scale, scale, &x0, &y0, &x1, &y1);
            if (x1 > x0 && y1 > y0) {
                g.w = x1 - x0, g.h = y1 - y0, g.x0 = x0, g.y0 = y0;
                g.alpha.assign(static_cast<std::size_t>(g.w) * g.h, 0);
                stbtt_MakeCodepointBitmap(&info, g.alpha.data(), g.w, g.h, g.w, scale, scale, static_cast<int>(a_cp));
            }
        }
        return &m_cache.emplace(key, std::move(g)).first->second;
    }

    float Fonts::Width(const std::string& a_utf8, float a_px, int a_face)
    {
        float w = 0;
        for (std::size_t i = 0; i < a_utf8.size();) {
            const auto cp = NextCp(a_utf8, i);
            if (Invisible(cp)) continue;
            if (const auto* g = Get(cp, a_px, a_face)) w += g->advance;
        }
        return w;
    }

    float Fonts::Draw(Canvas& a_c, float a_x, float a_baseline, const std::string& a_utf8, float a_px, Rgba a_color, int a_face)
    {
        float x = a_x;
        for (std::size_t i = 0; i < a_utf8.size();) {
            const auto cp = NextCp(a_utf8, i);
            if (Invisible(cp)) continue;
            const auto* g = Get(cp, a_px, a_face);
            if (!g) continue;
            const int gx = static_cast<int>(std::lround(x)) + g->x0, gy = static_cast<int>(std::lround(a_baseline)) + g->y0;
            if (!g->color.Empty()) {
                Image tinted = g->color;   // the colour glyph at the text's own opacity
                if (a_color.a < 255) {
                    for (std::size_t k = 3; k < tinted.px.size(); k += 4) tinted.px[k] = static_cast<std::uint8_t>(tinted.px[k] * a_color.a / 255);
                }
                a_c.Paste(tinted, gx, gy);
            } else if (!g->alpha.empty()) {
                a_c.Mask(g->alpha.data(), g->w, g->h, gx, gy, a_color);
            }
            x += g->advance;
        }
        return x - a_x;
    }

    std::vector<std::string> Fonts::Wrap(const std::string& a_utf8, float a_px, int a_face, float a_width, int a_maxLines)
    {
        std::vector<std::string> words, lines;
        {
            std::string cur;
            for (char ch : a_utf8) {
                if (ch == ' ' || ch == '\n' || ch == '\t') {
                    if (!cur.empty()) words.push_back(cur);
                    cur.clear();
                    if (ch == '\n') words.push_back("\n");
                } else {
                    cur += ch;
                }
            }
            if (!cur.empty()) words.push_back(cur);
        }
        const float space = Width(" ", a_px, a_face);
        std::string line;
        float lw = 0;
        const auto flush = [&]() {
            lines.push_back(line);
            line.clear();
            lw = 0;
        };
        for (const auto& w : words) {
            if (w == "\n") {
                flush();
                continue;
            }
            float ww = Width(w, a_px, a_face);
            if (ww > a_width) {   // a word wider than the line: broken where it must
                if (!line.empty()) flush();
                std::string part;
                float pw = 0;
                for (std::size_t i = 0; i < w.size();) {
                    const std::size_t at = i;
                    const auto cp = NextCp(w, i);
                    const auto* g = Invisible(cp) ? nullptr : Get(cp, a_px, a_face);
                    const float cw = g ? g->advance : 0;
                    if (pw + cw > a_width && !part.empty()) {
                        lines.push_back(part);
                        part.clear();
                        pw = 0;
                    }
                    part += w.substr(at, i - at);
                    pw += cw;
                }
                line = part, lw = pw;
                continue;
            }
            if (!line.empty() && lw + space + ww > a_width) flush();
            if (!line.empty()) line += ' ', lw += space;
            line += w, lw += ww;
        }
        if (!line.empty()) flush();
        if (static_cast<int>(lines.size()) > a_maxLines) {
            lines.resize(a_maxLines);
            auto& last = lines.back();
            while (!last.empty() && Width(last + "\u2026", a_px, a_face) > a_width) {
                std::size_t cut = last.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(last[cut]) & 0xC0) == 0x80) --cut;
                last.erase(cut);
            }
            last += "\u2026";
        }
        return lines;
    }

    // ---- the feed -------------------------------------------------------------------------------------------------------
    namespace
    {
        Rgba TypeColor(const std::string& a_type)
        {
            if (a_type == "trade") return Hex(0xF0A848);
            if (a_type == "news") return Hex(0xF5D76E);
            if (a_type == "whisper") return Hex(0xC58CFF);
            if (a_type == "lfg" || a_type == "lfm") return Hex(0x7BE07B);
            if (a_type == "defense") return Hex(0xFF6B6B);
            if (a_type == "guild") return Hex(0x66CCAA);
            return Hex(0x5AD8FF);
        }
        std::string TypeLabel(const std::string& a_type)
        {
            if (a_type.empty()) return "Chat";
            if (a_type == "lfg" || a_type == "lfm") return a_type == "lfg" ? "LFG" : "LFM";
            std::string s = a_type;
            s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
            return s;
        }
        // ":cog:"-style Flare glyph codes the chatbox draws as icons: a small diamond here
        std::string Glyphs(const std::string& a_text)
        {
            std::string out;
            for (std::size_t i = 0; i < a_text.size(); ++i) {
                if (a_text[i] == ':') {
                    std::size_t j = i + 1;
                    while (j < a_text.size() && (std::islower(static_cast<unsigned char>(a_text[j])) || a_text[j] == '_')) ++j;
                    if (j < a_text.size() && a_text[j] == ':' && j - i >= 3 && j - i <= 16) {
                        std::string glyph = "\u25C6";
                        std::string code = a_text.substr(i + 1, j - i - 1);
                        std::erase(code, '_');
                        for (const auto& c : OwnEmoji::kCodes) {   // 2.2.1: the mudcrabs, in Oculory's own emoji font
                            if (code != c.code) continue;
                            glyph = { static_cast<char>(0xE0 | (c.cp >> 12)), static_cast<char>(0x80 | ((c.cp >> 6) & 0x3F)), static_cast<char>(0x80 | (c.cp & 0x3F)) };
                        }
                        out += glyph;
                        i = j;
                        continue;
                    }
                }
                out += a_text[i];
            }
            return out;
        }
    }

    namespace
    {
        bool OnlyEmojis(const std::string& a_text)   // 2.2.1: such a post is drawn big, as in the chat
        {
            int n = 0;
            for (std::size_t i = 0; i < a_text.size();) {
                const auto cp = NextCp(a_text, i);
                if (cp == ' ' || Invisible(cp)) continue;
                if (!EmojiRange(cp) || ++n > 6) return false;
            }
            return n > 0;
        }
    }

    void Feed::Set(std::vector<Post> a_posts) { m_posts = std::move(a_posts); }
    std::pair<float, float> Feed::Follow(const Feed& a_was, float a_scroll, float a_viewH) const
    {
        Rect r0, r1;
        for (const auto& p : a_was.m_posts) {   // the newest of them that is still here
            if (!a_was.CardOf(p.id, r0) || !CardOf(p.id, r1)) continue;
            const float keep = std::max(0.0f, ScrollFor(r1.y, a_was.YAt(r0.y, a_scroll, a_viewH), a_viewH));
            return m_chat && a_scroll < 40 * m_s ? std::pair{ 0.0f, keep } : std::pair{ keep, 0.0f };
        }
        return { 0.0f, 0.0f };
    }
    void Feed::From(const Feed& a_other)
    {
        if (a_other.m_chat != m_chat) return;
        m_cards = a_other.m_cards, m_width = a_other.m_width, m_s = a_other.m_s;
    }

    namespace
    {
        // the colours of the chat types, as in the page: the tag's letters, its ground, the words
        struct TypeLook { Rgba tag, ground, words; };
        TypeLook LookOf(const std::string& a_type)
        {
            if (a_type == "trade") return { Hex(0xFF9A52), Hex(0xD6682C, 61), Hex(0xE8915A) };
            if (a_type == "lfm") return { Hex(0x66E6D2), Hex(0x3CC8B4, 46), Hex(0x7FE8D6) };
            if (a_type == "lfg") return { Hex(0x8CC8FF), Hex(0x6EAAFF, 46), Hex(0x9FD0FF) };
            if (a_type == "defense") return { Hex(0xFF7A66), Hex(0xFF5A46, 51), Hex(0xFF8F7A) };
            if (a_type == "guild") return { Hex(0x7FE38A), Hex(0x6EE378, 46), Hex(0x92E89B) };
            if (a_type == "news") return { Hex(0xFFD36E), Hex(0xE6B446, 56), Hex(0xF6D98A) };
            if (a_type == "hardcore") return { Hex(0xFF7A6A), Hex(0xFF4040, 38), Hex(0xFFB0A6) };
            if (a_type == "whisper") return { Hex(0xFF9FE0), Hex(0xFF80DF, 33), Hex(0xFF9CE6) };
            return { Hex(0xE8DCC4), Hex(0xFFF0D2, 23), Chat().text };
        }
        void Square(Canvas& a_c, const Image& a_img, const Rect& a_r, float a_radius)   // cut from the middle, a little above it for a face
        {
            const float side = static_cast<float>(std::min(a_img.w, a_img.h)), k = a_r.h / a_r.w;
            Rect from{ (a_img.w - side) / 2, 0, side, std::min(side * k, static_cast<float>(a_img.h)) };
            from.y = (a_img.h - from.h) * 0.35f;
            a_c.Draw(a_img, a_r, 1.0f, a_radius, &from);
        }
    }

    // A post as the chatbox has it (its Oculory style, a reply on one line): everything in ems of the words' size.
    Image Feed::DrawPost(Fonts& a_fonts, const Post& a_p, int a_width, float a_s, const Theme& a_theme)
    {
        const auto& look = Chat();
        const float em = 21 * a_s, A = std::min(2.1f * a_theme.avatar * em, 76 * a_s), left = 0.5f * em, tx = left + A + 0.6f * em, tw = a_width - tx - 0.6f * em;
        const auto text = Glyphs(a_p.text);
        const bool big = OnlyEmojis(text), re = !a_p.reWho.empty();
        const float px = big ? 2.3f * em : em, lh = px * (big ? 1.2f : 1.38f);
        const auto lines = a_p.text.empty() ? std::vector<std::string>{} : a_fonts.Wrap(text, px, Fonts::kRead, tw, 12);
        const float quote = re ? 1.35f * em : 0.0f, head = 1.42f * em, pad = 0.36f * em;
        const float pic = a_p.picture && !a_p.picture->Empty() ? std::min(tw, 12.6f * em) : 0.0f;
        // the reactions, as many rows of them as they need
        std::vector<std::pair<std::string, int>> chips = a_p.reactions;
        if (a_p.dislikes > 0) chips.insert(chips.begin(), { "\U0001F44E", a_p.dislikes });
        if (a_p.likes > 0) chips.insert(chips.begin(), { "\U0001F44D", a_p.likes });
        const float cp = 0.85f * em, ch = 1.6f * cp;
        std::vector<Rect> spots;
        float cx = 0, cy = 0;
        for (const auto& [e, n] : chips) {
            const float w = a_fonts.Width(e + " " + std::to_string(n), cp, Fonts::kBold) + 0.95f * cp;
            if (cx > 0 && cx + w > tw) cx = 0, cy += ch + 0.3f * em;
            spots.push_back({ cx, cy, w, ch });
            cx += w + 0.3f * em;
        }
        float h = pad + quote + head + lines.size() * lh + (pic > 0 ? pic + 0.25f * em : 0.0f) + (chips.empty() ? 0.0f : cy + ch + 0.3f * em) + pad;
        h = std::max(h, quote + A + 0.8f * em);
        Canvas c(a_width, static_cast<int>(std::ceil(h)));
        c.Clear(look.bg);
        // what it answers, over it, with a hook from the face
        if (re) {
            const float mid = pad + quote * 0.45f, ax = left + A / 2, thick = std::max(1.0f, 2 * a_s), qp = 0.8f * em;
            const Rgba hook = { look.accent.r, look.accent.g, look.accent.b, 128 };
            c.Fill({ ax, mid + thick, thick, quote + 0.2f * em - mid }, hook);
            c.Fill({ ax, mid, tx - 0.35f * em - ax, thick }, hook);
            float x = tx;
            const float d = 1.35f * qp;
            if (a_p.reAvatar && !a_p.reAvatar->Empty()) Square(c, *a_p.reAvatar, { x, mid - d / 2, d, d }, d / 2);
            else c.Disc(x + d / 2, mid, d / 2, Hex(0x2A2318));
            x += d + 0.35f * qp;
            const auto who = a_fonts.Wrap(a_p.reWho, qp, Fonts::kBold, tw * 0.45f, 1);
            if (!who.empty()) x += a_fonts.Draw(c, x, mid + qp * 0.32f, who[0], qp, Hex(a_p.reColor), Fonts::kBold) + 0.4f * qp;
            const auto said = a_fonts.Wrap(Glyphs(a_p.reText), qp, Fonts::kText, std::max(10.0f, tx + tw - x), 1);
            if (!said.empty()) a_fonts.Draw(c, x, mid + qp * 0.32f, said[0], qp, look.said, Fonts::kText);
        }
        // the face, in its writer's ring
        const float ay = quote + 0.4f * em;
        const bool network = a_p.who.empty();
        if (a_p.avatar && !a_p.avatar->Empty()) Square(c, *a_p.avatar, { left, ay, A, A }, A / 2);
        else c.Disc(left + A / 2, ay + A / 2, A / 2, Hex(0x2A2318));
        if (!network) c.Ring(left + A / 2, ay + A / 2, A / 2, std::max(1.5f, 0.055f * A), Hex(a_p.nameColor));
        // the tag, the name, the time
        const auto type = LookOf(a_p.type);
        const auto label = TypeLabel(a_p.type);
        const float base = pad + quote + em * 1.02f, tag = 0.7f * em, lw = a_fonts.Width(label, tag, Fonts::kBold) + 0.92f * tag;
        c.Fill({ tx, base - tag * 1.08f, lw, tag * 1.5f }, type.ground, 4 * a_s);
        a_fonts.Draw(c, tx + 0.46f * tag, base - tag * 0.04f, label, tag, type.tag, Fonts::kBold);
        float x = tx + lw + 0.42f * em;
        const float tiny = 0.72f * em, timeW = a_fonts.Width(a_p.time, tiny, Fonts::kText);
        if (!network) {
            const auto name = a_fonts.Wrap(a_p.who, em, Fonts::kBold, std::max(40 * a_s, tx + tw - x - timeW - 0.5f * em), 1);
            if (!name.empty()) x += a_fonts.Draw(c, x, base, name[0], em, Hex(a_p.nameColor), Fonts::kBold) + 0.42f * em;
        }
        a_fonts.Draw(c, x, base, a_p.time, tiny, look.quiet, Fonts::kText);
        // the words, the picture, the reactions
        float y = pad + quote + head;
        for (const auto& l : lines) {
            y += lh;
            a_fonts.Draw(c, tx, y - lh * 0.3f, l, px, type.words, Fonts::kRead);
        }
        if (pic > 0) {
            y += 0.25f * em;
            Square(c, *a_p.picture, { tx, y, pic, pic }, 5 * a_s);
            c.Frame({ tx, y, pic, pic }, { look.accent.r, look.accent.g, look.accent.b, 89 }, 5 * a_s, std::max(1.0f, a_s));
            y += pic;
        }
        if (!chips.empty()) y += 0.3f * em;
        for (std::size_t i = 0; i < chips.size(); ++i) {
            const Rect r{ tx + spots[i].x, y + spots[i].y, spots[i].w, spots[i].h };
            c.Fill(r, Hex(0xFFFFFF, 15), 0.55f * cp);
            c.Frame(r, Hex(0xFFFFFF, 26), 0.55f * cp, std::max(1.0f, a_s));
            a_fonts.Draw(c, r.x + 0.45f * cp, r.y + ch * 0.68f, chips[i].first + " " + std::to_string(chips[i].second), cp, Hex(0xD8CFB8), Fonts::kBold);
        }
        return std::move(c.Img());
    }

    Image Feed::DrawCard(Fonts& a_fonts, const Post& a_p, int a_width, float a_s, const Theme& a_theme)
    {
        const float pad = 14 * a_s, av = 54 * a_s, nameSize = 24 * a_s, textSize = (OnlyEmojis(Glyphs(a_p.text)) ? 56 : 25) * a_s, smallPx = 17 * a_s;
        const float tx = pad + av + 12 * a_s, textW = a_width - tx - pad;
        const auto text = Glyphs(a_p.text);
        const auto lines = a_fonts.Wrap(text, textSize, false, textW, 9);
        const float lh = a_fonts.LineHeight(textSize);
        float h = pad + nameSize * 1.25f + lines.size() * lh;
        float picH = 0;
        if (a_p.picture && !a_p.picture->Empty()) {
            picH = std::min((a_width - 2 * pad) * a_p.picture->h / static_cast<float>(a_p.picture->w), 360 * a_s);
            h += 10 * a_s + picH;
        }
        std::vector<std::pair<std::string, int>> chips = a_p.reactions;
        if (a_p.likes > 0) chips.insert(chips.begin(), { "\U0001F44D", a_p.likes });
        if (a_p.dislikes > 0) chips.insert(chips.begin() + (a_p.likes > 0 ? 1 : 0), { "\U0001F44E", a_p.dislikes });
        const float chipH = 30 * a_s;
        if (!chips.empty()) h += 10 * a_s + chipH;
        h = std::max(h + pad, pad * 2 + av);
        Canvas c(a_width, static_cast<int>(std::ceil(h)));
        const Rgba bg = a_p.whisper ? Hex(0x1A1426) : a_theme.card;
        c.Fill({ 0, 0, static_cast<float>(a_width), h }, bg, 16 * a_s);
        c.Frame({ 0, 0, static_cast<float>(a_width), h }, a_p.whisper ? Hex(0x3C2A5A) : a_theme.cardEdge, 16 * a_s, 1.5f * a_s);
        // the avatar, round, with a thin ring
        if (a_p.avatar && !a_p.avatar->Empty()) c.Draw(*a_p.avatar, { pad, pad, av, av }, 1.0f, av / 2);
        else c.Disc(pad + av / 2, pad + av / 2, av / 2, a_theme.cardEdge);
        c.Ring(pad + av / 2, pad + av / 2, av / 2 + 1.0f * a_s, 2.0f * a_s, Hex(a_p.nameColor, 170));
        // the name in its colour, the type, the time
        const float nameBase = pad + nameSize;
        const float nw = a_fonts.Draw(c, tx, nameBase, a_p.who.empty() ? "the Network" : a_p.who, nameSize, Hex(a_p.nameColor), true);
        const auto label = TypeLabel(a_p.type);
        const float lw = a_fonts.Width(label, smallPx, true) + 14 * a_s;
        const float timeW = a_fonts.Width(a_p.time, smallPx, false);
        float chipX = tx + nw + 10 * a_s;
        if (chipX + lw < a_width - pad - timeW - 8 * a_s) {
            const auto tc = TypeColor(a_p.type);
            c.Fill({ chipX, nameBase - smallPx - 2 * a_s, lw, smallPx + 8 * a_s }, { tc.r, tc.g, tc.b, 46 }, 6 * a_s);
            a_fonts.Draw(c, chipX + 7 * a_s, nameBase, label, smallPx, tc, true);
        }
        a_fonts.Draw(c, a_width - pad - timeW, nameBase, a_p.time, smallPx, a_theme.quiet, false);
        // the words
        float y = nameBase + nameSize * 0.25f;
        for (const auto& l : lines) {
            y += lh;
            a_fonts.Draw(c, tx, y - lh * 0.22f, l, textSize, a_theme.text, false);
        }
        // the picture
        if (picH > 0) {
            y += 10 * a_s;
            // cut from the middle to the space, never stretched
            const float pw = a_width - 2 * pad;
            const float srcH = std::min(static_cast<float>(a_p.picture->h), a_p.picture->w * picH / pw);
            const Rect from{ 0, (a_p.picture->h - srcH) / 2, static_cast<float>(a_p.picture->w), srcH };
            c.Draw(*a_p.picture, { pad, y, pw, picH }, 1.0f, 12 * a_s, &from);
            y += picH;
        }
        // the reactions
        if (!chips.empty()) {
            y += 10 * a_s;
            float x = tx;
            for (const auto& [e, n] : chips) {
                const auto label2 = e + " " + std::to_string(n);
                const float w = a_fonts.Width(label2, smallPx, false) + 18 * a_s;
                if (x + w > a_width - pad) break;
                c.Fill({ x, y, w, chipH }, Hex(0x1A2A35), chipH / 2);
                a_fonts.Draw(c, x + 9 * a_s, y + chipH * 0.72f, label2, smallPx, a_theme.text, false);
                x += w + 8 * a_s;
            }
        }
        return std::move(c.Img());
    }

    void Feed::Layout(Fonts& a_fonts, int a_width, float a_s, const Theme& a_theme)
    {
        if (a_width != m_width || std::fabs(a_s - m_s) > 1e-4f) {
            m_cards.clear();
            m_width = a_width, m_s = a_s;
        }
        m_gap = m_chat ? 4 * a_s : 10 * a_s;
        std::vector<Card> next;
        next.reserve(m_posts.size());
        float top = m_gap;
        for (std::size_t i = 0; i < m_posts.size(); ++i) {
            const auto& p = m_posts[m_chat ? m_posts.size() - 1 - i : i];
            std::string key = p.who + '\x1f' + p.type + '\x1f' + p.text + '\x1f' + p.time + '\x1f' + std::to_string(p.likes) + '/' + std::to_string(p.dislikes) + '\x1f' +
                              std::to_string(p.nameColor) + '\x1f' + std::to_string(reinterpret_cast<std::uintptr_t>(p.avatar.get())) + '\x1f' +
                              std::to_string(reinterpret_cast<std::uintptr_t>(p.picture.get())) + '\x1f' + p.reWho + '\x1f' + p.reText + '\x1f' +
                              std::to_string(reinterpret_cast<std::uintptr_t>(p.reAvatar.get())) + '\x1f' + std::to_string(a_theme.avatar) + a_fonts.ReadingFile();
            for (const auto& [e, n] : p.reactions) key += '\x1f' + e + std::to_string(n);
            Card card;
            const auto old = std::find_if(m_cards.begin(), m_cards.end(), [&](const Card& c) { return c.id == p.id && c.key == key; });
            if (old != m_cards.end()) {
                card = std::move(*old);
            } else {
                card.id = p.id, card.key = std::move(key);
                card.img = std::make_shared<const Image>(m_chat ? DrawPost(a_fonts, p, a_width, a_s, a_theme) : DrawCard(a_fonts, p, a_width, a_s, a_theme));
            }
            card.top = top;
            top += card.img->h + m_gap;
            next.push_back(std::move(card));
        }
        m_cards = std::move(next);
        m_height = top;
    }

    void Feed::Draw(Canvas& a_c, const Rect& a_view, float a_scroll, std::uint32_t a_pressed) const
    {
        a_c.Clip(a_view);
        const float x = a_view.x + (a_view.w - m_width) / 2;
        for (const auto& card : m_cards) {
            const float y = a_view.y + YAt(card.top, a_scroll, a_view.h), h = static_cast<float>(card.img->h);
            if (y + h < a_view.y || y > a_view.y + a_view.h) continue;
            a_c.Paste(*card.img, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
            if (card.id == a_pressed) a_c.Fill({ std::round(x), std::round(y), static_cast<float>(card.img->w), h }, m_chat ? Hex(0xFFEBC8, 28) : Hex(0x5AD8FF, 40), m_chat ? 6 * m_s : 16 * m_s);
        }
        a_c.NoClip();
    }

    std::uint32_t Feed::At(float a_x, float a_y, float a_scroll, float a_viewH, Rect* a_card) const
    {
        for (const auto& card : m_cards) {
            const Rect r{ 0, YAt(card.top, a_scroll, a_viewH), static_cast<float>(card.img->w), static_cast<float>(card.img->h) };
            if (a_y >= r.y && a_y < r.y + r.h) {
                if (a_card) *a_card = r;
                return card.id;
            }
        }
        (void)a_x;
        return 0;
    }

    bool Feed::CardOf(std::uint32_t a_id, Rect& a_out) const
    {
        for (const auto& card : m_cards) {
            if (card.id == a_id) {
                a_out = { 0, card.top, static_cast<float>(card.img->w), static_cast<float>(card.img->h) };
                return true;
            }
        }
        return false;
    }

    // ---- a device -------------------------------------------------------------------------------------------------------
    void Device::Size(int a_width, int a_height)
    {
        m_canvas.Resize(a_width, a_height);
        m_s = a_width / 472.0f;
        const float top = 118 * m_s, bottom = 92 * m_s;   // under the tabs, above the line one types in
        m_view = { 0, top, static_cast<float>(a_width), a_height - top - bottom };
    }

    void Device::Lay(Fonts& a_fonts, Feed& a_feed) const
    {
        a_feed.Layout(a_fonts, static_cast<int>(a_feed.IsChat() ? m_view.w : m_view.w - 24 * m_s), m_s, m_theme);
    }
}
