#pragma once

// A dragon's portrait, painted from the dragon's own model and pictures (2.7.2): the head close up, seen a little from above,
// cold light along its edges, mist behind it, its eyes lit, laid on in strokes. All of it by the processor from two kinds of files
// (NifCore.h, DdsCore.h): no graphics card, no scene of the game's, no dragon anywhere. tests/live/dragons.cpp paints one.
#include "DdsCore.h"
#include "NifCore.h"

#include <functional>
#include <numbers>

namespace DragonArt
{
    using NifCore::V3;
    struct Look
    {
        V3 eye{ 1.0f, 0.62f, 0.15f };      // what their eyes burn with
        V3 rim{ 0.62f, 0.80f, 1.0f };      // the light along the edges
        V3 mist{ 0.24f, 0.31f, 0.40f };    // what they come out of
        V3 fleck{ 0.80f, 0.90f, 1.0f };    // snow, ash or sparks in it
        V3 hide{ 0.30f, 0.29f, 0.28f };    // where a model has no picture to wear
        float turn = 13.0f, pitch = 33.0f, roll = 4.0f;   // degrees: from its front, from above, leaning
        std::uint32_t seed = 7;
        bool autoLook = false;             // 2.8.2: derive matching mist/rim/fleck/eye palette from sampled hide + theme
        std::string theme;                 // optional elemental/archetype hint ("frost", "fire", "undead", "blood", "serpentine", ...)
    };
    // The four everybody knows; the others keep the same painterly model style, with background/rim/eyes matched to their own hide & theme.
    inline Look For(const std::string& a_low, const std::string& a_theme = {})
    {
        Look l;
        std::uint32_t h = 2166136261u;
        for (const char c : a_low) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        l.seed = h;
        if (a_low == "alduin") l.eye = { 1.0f, 0.10f, 0.04f }, l.mist = { 0.16f, 0.17f, 0.21f }, l.rim = { 0.60f, 0.74f, 0.95f }, l.fleck = { 1.0f, 0.45f, 0.18f }, l.turn = 11, l.pitch = 36;
        else if (a_low == "paarthurnax") l.eye = { 0.95f, 0.90f, 0.62f }, l.mist = { 0.38f, 0.46f, 0.56f }, l.rim = { 0.80f, 0.90f, 1.0f }, l.turn = -15, l.pitch = 30, l.roll = -3;
        else if (a_low == "odahviing") l.eye = { 1.0f, 0.55f, 0.10f }, l.mist = { 0.30f, 0.28f, 0.33f }, l.rim = { 0.72f, 0.80f, 1.0f }, l.turn = 16, l.pitch = 31;
        else if (a_low == "durnehviir") l.eye = { 0.55f, 0.95f, 0.75f }, l.mist = { 0.25f, 0.18f, 0.36f }, l.rim = { 0.66f, 0.62f, 1.0f }, l.fleck = { 0.72f, 0.55f, 1.0f }, l.turn = -12, l.pitch = 34, l.roll = -5;
        else {
            l.autoLook = true;
            l.theme = a_theme;
            const float sign = (h & 1u) ? 1.0f : -1.0f;
            l.turn = sign * (10.0f + static_cast<float>((h >> 1) % 8u));
            l.pitch = 29.0f + static_cast<float>((h >> 4) % 7u);
            l.roll = sign * (2.0f + static_cast<float>((h >> 7) % 4u));
            if (l.theme.empty()) {
                if (a_low == "sahloknir" || a_low == "vulthuryol" || a_low == "nahagliiv" || a_low == "vuljotnaak") l.theme = "fire";
                else if (a_low == "naaslaarum" || a_low == "voslaarum" || a_low == "relonikiv") l.theme = "frost";
                else if (a_low == "sahrotaar") l.theme = "serpentine";
                else if (a_low == "krosulhah") l.theme = "blood";
                else if (a_low == "viinturuth" || a_low == "kruziikrel" || a_low == "mirmulnir") l.theme = "elder";
            }
        }
        return l;
    }
    struct Image
    {
        int side = 0;
        std::vector<std::uint8_t> px;   // RGB
        std::string why;                // none: in words
        int eyes = 0;                   // how much of it shines (points), for the log
    };
    using Pictures = std::function<const DdsCore::Picture*(const std::string& path)>;

    namespace detail
    {
        inline std::string Low(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
        inline bool Has(const std::string& s, std::initializer_list<const char*> of) { return std::any_of(of.begin(), of.end(), [&](const char* w) { return s.find(w) != std::string::npos; }); }
        inline bool HeadBone(const std::string& l) { return Has(l, { "head", "jaw", "tongue", "eye", "brow", "lip", "nose", "horn", "cheek", "snout", "mouth" }) && !Has(l, { "magic", "headtrack", "camera" }); }
        inline float Srgb(float l) { return l <= 0.0031308f ? 12.92f * l : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f; }
        inline float Linear(float s) { return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f); }
        inline float Mix(float a, float b, float t) { return a + (b - a) * t; }
        inline V3 Mix(const V3& a, const V3& b, float t) { return a + (b - a) * t; }
        inline V3 Times(const V3& a, const V3& b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
        inline float Soft(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
        inline float Chance(std::uint32_t a, std::uint32_t b, std::uint32_t s)
        {
            std::uint32_t h = a * 374761393u + b * 668265263u + s * 2246822519u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return static_cast<float>((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
        }
        inline float Cloud(float x, float y, std::uint32_t s)   // layered noise, 0 to 1
        {
            float sum = 0, amp = 0.5f;
            for (int o = 0; o < 5; ++o, x *= 2.03f, y *= 2.03f, amp *= 0.5f) {
                const float fx = std::floor(x), fy = std::floor(y), u = Soft(0, 1, x - fx), v = Soft(0, 1, y - fy);
                const auto ix = static_cast<std::uint32_t>(static_cast<int>(fx) + 4096), iy = static_cast<std::uint32_t>(static_cast<int>(fy) + 4096);
                const auto at = [&](std::uint32_t a, std::uint32_t b) { return Chance(ix + a, iy + b, s + static_cast<std::uint32_t>(o)); };
                sum += amp * Mix(Mix(at(0, 0), at(1, 0), u), Mix(at(0, 1), at(1, 1), u), v);
            }
            return sum / 0.96875f;
        }
        inline V3 Sample(const DdsCore::Picture& p, float u, float v, float* a_alpha = nullptr)
        {
            u -= std::floor(u), v -= std::floor(v);
            const float x = u * p.w - 0.5f, y = v * p.h - 0.5f;
            const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
            const float fx = x - x0, fy = y - y0;
            float c[4] = { 0, 0, 0, 0 };
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                const auto* q = &p.px[(static_cast<std::size_t>((y0 + j + p.h) % p.h) * p.w + static_cast<std::size_t>((x0 + i + p.w) % p.w)) * 4];
                const float w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy) / 255.0f;
                for (int k = 0; k < 4; ++k) c[k] += q[k] * w;
            }
            if (a_alpha) *a_alpha = c[3];
            return { c[0], c[1], c[2] };
        }
        using Plane = std::vector<float>;
        inline Plane Blur(const Plane& a, int w, int h, int r)   // three boxes, near enough a soft one
        {
            Plane x = a, y(a.size());
            for (int pass = 0; pass < 3; ++pass) {
                for (int j = 0; j < h; ++j) {
                    float s = 0;
                    const auto at = [&](int i) { return x[static_cast<std::size_t>(j) * w + static_cast<std::size_t>(std::clamp(i, 0, w - 1))]; };
                    for (int i = -r; i <= r; ++i) s += at(i);
                    for (int i = 0; i < w; ++i) y[static_cast<std::size_t>(j) * w + i] = s / (2 * r + 1), s += at(i + r + 1) - at(i - r);
                }
                for (int i = 0; i < w; ++i) {
                    float s = 0;
                    const auto at = [&](int j) { return y[static_cast<std::size_t>(std::clamp(j, 0, h - 1)) * w + i]; };
                    for (int j = -r; j <= r; ++j) s += at(j);
                    for (int j = 0; j < h; ++j) x[static_cast<std::size_t>(j) * w + i] = s / (2 * r + 1), s += at(j + r + 1) - at(j - r);
                }
            }
            return x;
        }
        // Strokes: every point takes the mean of the calmest of the eight fans about it (Kuwahara's way), so that edges stay and
        // what lies between them becomes flat colour.
        inline std::vector<V3> Strokes(const std::vector<V3>& a, int w, int h, int r)
        {
            std::vector<V3> out(a.size());
            struct Spot { int x, y; int fan; float w; };
            std::vector<Spot> spots;
            for (int y = -r; y <= r; ++y) for (int x = -r; x <= r; ++x) {
                const float d = std::sqrt(static_cast<float>(x * x + y * y));
                if (d > r + 0.3f) continue;
                const float g = std::exp(-d * d / (r * r * 0.7f));
                if (!x && !y) { for (int f = 0; f < 8; ++f) spots.push_back({ 0, 0, f, g }); continue; }
                const float ang = (std::atan2(static_cast<float>(y), static_cast<float>(x)) / (2 * std::numbers::pi_v<float>) + 1.0f) * 8.0f;
                const int f = static_cast<int>(std::floor(ang)) % 8;
                const float t = ang - std::floor(ang);
                spots.push_back({ x, y, f, g * (1 - t) }), spots.push_back({ x, y, (f + 1) % 8, g * t });
            }
            for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
                V3 m[8]; float s2[8]{}, n[8]{};
                for (const auto& s : spots) {
                    const auto& c = a[static_cast<std::size_t>(std::clamp(j + s.y, 0, h - 1)) * w + static_cast<std::size_t>(std::clamp(i + s.x, 0, w - 1))];
                    m[s.fan] = m[s.fan] + c * s.w, s2[s.fan] += s.w * NifCore::Dot(c, c), n[s.fan] += s.w;
                }
                V3 sum; float all = 0;
                for (int f = 0; f < 8; ++f) {
                    const auto c = m[f] * (1 / n[f]);
                    const float var = std::max(0.0f, s2[f] / n[f] - NifCore::Dot(c, c));
                    const float k = 1 / (1 + std::pow(var * 900.0f, 4.0f));
                    sum = sum + c * k, all += k;
                }
                out[static_cast<std::size_t>(j) * w + i] = all > 1e-6f ? sum * (1 / all) : a[static_cast<std::size_t>(j) * w + i];
            }
            return out;
        }
    }

    inline Image Paint(const NifCore::Model& a_m, const Look& a_l, const Pictures& a_pictures, int a_side = 320)
    {
        using namespace detail;
        using namespace NifCore;
        Image out;
        // ---- whose head: the shape with the most of it, the others brought into its space by a bone they share
        const NifCore::Shape* main = nullptr;
        double most = 0;
        const auto headish = [](const NifCore::Shape& s) { std::vector<char> h(s.bones.size(), 0); for (std::size_t i = 0; i < h.size(); ++i) h[i] = HeadBone(Low(s.bones[i].name)); return h; };
        const auto weight = [](const Vert& v, const std::vector<char>& of) { float w = 0; for (std::size_t k = 0; k < 4; ++k) if (v.b[k] < of.size() && of[v.b[k]]) w += v.w[k]; return w; };
        for (const auto& s : a_m.shapes) {
            if (s.hidden) continue;
            const auto h = headish(s);
            double sum = 0;
            for (const auto& v : s.v) sum += weight(v, h);
            if (sum > most) most = sum, main = &s;
        }
        if (!main || most < 30) { out.why = "no head in the model"; return out; }
        struct Point { V3 p, n, t; float side, u, v; bool head; float shine; };
        std::vector<Point> pts;
        struct Tri { std::uint32_t a, b, c; const NifCore::Shape* s; };
        std::vector<Tri> tris;
        V3 head, neck;
        double hn = 0, nn = 0;
        for (const auto& s : a_m.shapes) {
            if (s.hidden) continue;
            Place to;
            bool found = &s == main;
            for (std::size_t i = 0; i < s.bones.size() && !found; ++i) for (const auto& b : main->bones) if (!b.name.empty() && b.name == s.bones[i].name) { to = s.bones[i].to.Then(b.to.Back()), found = true; break; }
            if (!found && s.bones.empty()) to = s.place.Then(main->place.Back());
            const auto h = headish(s);
            std::vector<char> nk(s.bones.size(), 0), eye(s.bones.size(), 0);
            for (std::size_t i = 0; i < nk.size(); ++i) {
                const auto l = Low(s.bones[i].name);
                nk[i] = Has(l, { "neck", "spine" });
                eye[i] = Has(l, { "eye" }) && !Has(l, { "lid", "brow", "lash" });
            }
            const auto wears = s.pictures.empty() ? std::string{} : Low(s.pictures[0]);
            const bool eyes = Has(Low(s.name), { "eye" }) || Has(wears.substr(wears.find_last_of('\\') == std::string::npos ? 0 : wears.find_last_of('\\')), { "eye" });
            const auto base = static_cast<std::uint32_t>(pts.size());
            for (const auto& v : s.v) {
                Point p{ to.At(v.p), Unit(to.Turn(v.n)), to.Turn(v.t), v.side, v.u, v.v, weight(v, h) > 0.5f, eyes ? 1.0f : weight(v, eye) };
                if (p.head) head = head + p.p, ++hn;
                else if (weight(v, nk) > 0.5f) neck = neck + p.p, ++nn;
                pts.push_back(p);
            }
            for (const auto& f : s.f) tris.push_back({ base + f[0], base + f[1], base + f[2], &s });
        }
        if (hn < 30) { out.why = "no head in the model"; return out; }
        head = head * static_cast<float>(1 / hn);
        if (nn < 3) {   // no bone called a neck: the rest of them is behind the head
            neck = {}, nn = 0;
            for (const auto& p : pts) if (!p.head) neck = neck + p.p, ++nn;
            if (nn < 3) { out.why = "nothing but a head: no telling which way it looks"; return out; }
        }
        neck = neck * static_cast<float>(1 / nn);
        // ---- which way it looks: along the head, away from the neck; up is up
        V3 ahead = Unit(head - neck);
        {
            double xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
            for (const auto& p : pts) if (p.head) { const auto d = p.p - head; xx += d.x * d.x, yy += d.y * d.y, zz += d.z * d.z, xy += d.x * d.y, xz += d.x * d.z, yz += d.y * d.z; }
            V3 a = ahead;
            for (int i = 0; i < 24; ++i) a = Unit({ static_cast<float>(xx * a.x + xy * a.y + xz * a.z), static_cast<float>(xy * a.x + yy * a.y + yz * a.z), static_cast<float>(xz * a.x + yz * a.y + zz * a.z) });
            if (Dot(a, ahead) < 0) a = a * -1.0f;
            if (Dot(a, ahead) > 0.55f) ahead = Unit(a + ahead * 0.5f);
        }
        V3 up{ 0, 0, 1 };
        if (std::fabs(Dot(up, ahead)) > 0.95f) up = { 0, 1, 0 };
        const V3 right = Unit(Cross(ahead, up));
        up = Cross(right, ahead);
        const float rad = std::numbers::pi_v<float> / 180.0f, ct = std::cos(a_l.turn * rad), st = std::sin(a_l.turn * rad), cp = std::cos(a_l.pitch * rad), sp = std::sin(a_l.pitch * rad);
        const V3 to = Unit((ahead * ct + right * st) * cp + up * sp);   // from the head to whoever looks
        V3 cx = Unit(Cross(up, to)), cy = Cross(to, cx);
        {
            const float c = std::cos(a_l.roll * rad), s = std::sin(a_l.roll * rad);
            const V3 x = cx * c + cy * s;
            cy = cy * c - cx * s, cx = x;
        }
        // ---- as near as the whole head still fits
        float far_ = 0;
        for (const auto& p : pts) if (p.head) far_ = std::max(far_, std::sqrt(Dot(p.p - head, p.p - head)));
        const float lens = 2.6f;   // the picture is this many times less wide than far
        V3 mid = head;
        float dist = far_ * lens * 1.6f;
        for (int i = 0; i < 12; ++i) {
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            for (const auto& p : pts) {
                if (!p.head) continue;
                const auto d = p.p - mid;
                const float z = std::max(dist * 0.2f, dist - Dot(d, to)), x = Dot(d, cx) * lens * 2 / z, y = Dot(d, cy) * lens * 2 / z;
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
            const float over = std::max(x1 - x0, y1 - y0) / 2.02f;   // (the tips of the horns may leave it)
            mid = mid + cx * ((x0 + x1) * 0.5f * dist / (lens * 2)) + cy * ((y0 + y1) * 0.5f * dist / (lens * 2));
            dist *= std::clamp(over, 0.6f, 1.7f);
        }
        // ---- drawn: twice as fine as it is painted
        const int w = a_side * 2, fine = w * 2;
        const auto cells = static_cast<std::size_t>(fine) * fine;
        std::vector<float> deep(cells, 1e30f);
        std::vector<V3> colour(cells), normal(cells);
        std::vector<float> gloss(cells, 0), eyeAt(cells, 0);
        std::map<std::string, const DdsCore::Picture*> known;
        const auto picture = [&](const NifCore::Shape* s, std::size_t k) -> const DdsCore::Picture* {
            if (k >= s->pictures.size() || s->pictures[k].empty() || !a_pictures) return nullptr;
            const auto it = known.find(s->pictures[k]);
            if (it != known.end()) return it->second;
            const auto* p = a_pictures(s->pictures[k]);
            return known[s->pictures[k]] = p && p->w > 0 ? p : nullptr;
        };
        struct Seen { float x, y, z; };
        std::vector<Seen> at(pts.size());
        for (std::size_t i = 0; i < pts.size(); ++i) {
            const auto d = pts[i].p - mid;
            const float z = dist - Dot(d, to), s = z > dist * 0.05f ? lens * 2 / z : 0;
            at[i] = { (Dot(d, cx) * s * 0.5f + 0.5f) * fine, (0.5f - Dot(d, cy) * s * 0.5f) * fine, z };
        }
        const NifCore::Shape* now = nullptr;
        const DdsCore::Picture *hide = nullptr, *bumps = nullptr, *glows = nullptr;
        for (const auto& t : tris) {
            const auto &a = at[t.a], &b = at[t.b], &c = at[t.c];
            if (a.z < dist * 0.06f || b.z < dist * 0.06f || c.z < dist * 0.06f) continue;
            const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
            if (std::fabs(area) < 1e-6f) continue;
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ a.x, b.x, c.x })))), x1 = std::min(fine - 1, static_cast<int>(std::ceil(std::max({ a.x, b.x, c.x }))));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min({ a.y, b.y, c.y })))), y1 = std::min(fine - 1, static_cast<int>(std::ceil(std::max({ a.y, b.y, c.y }))));
            if (x0 > x1 || y0 > y1) continue;
            if (t.s != now) now = t.s, hide = picture(now, 0), bumps = picture(now, 1), glows = now->shader == 2 || (now->flags2 & (1u << 6)) ? picture(now, 2) : nullptr;   // (what shines on the hide itself: eyes, most of all)
            const bool space = now->flags1 & (1u << 12);   // its normal map speaks of the model's own space
            const auto &pa = pts[t.a], &pb = pts[t.b], &pc = pts[t.c];
            const V3 flat = Unit(Cross(pb.p - pa.p, pc.p - pa.p));
            for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                float wa = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area, wb = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, wc = 1 - wa - wb;
                if (wa < 0 || wb < 0 || wc < 0) continue;
                const float iz = wa / a.z + wb / b.z + wc / c.z, z = 1 / iz;
                const auto i = static_cast<std::size_t>(y) * fine + static_cast<std::size_t>(x);
                if (z >= deep[i]) continue;
                wa = wa / a.z * z, wb = wb / b.z * z, wc = wc / c.z * z;
                const float u = pa.u * wa + pb.u * wb + pc.u * wc, v = pa.v * wa + pb.v * wb + pc.v * wc;
                V3 col = hide ? Sample(*hide, u, v) : V3{ Srgb(a_l.hide.x), Srgb(a_l.hide.y), Srgb(a_l.hide.z) };
                V3 n = pa.n * wa + pb.n * wb + pc.n * wc;
                n = Dot(n, n) > 0.01f ? Unit(n) : flat;
                if (Dot(n, to) < 0 && Dot(flat, to) > 0 && Dot(n, flat) < 0) n = flat;
                float shine = 0.35f;
                if (bumps) {
                    float sa = 1;
                    auto m = Sample(*bumps, u, v, &sa) * 2.0f - V3{ 1, 1, 1 };
                    if (bumps->two) m.z = std::sqrt(std::max(0.0f, 1 - m.x * m.x - m.y * m.y)), sa = 0.5f;
                    if (space) n = Unit({ m.x, m.y, m.z });
                    else {
                        V3 tg = pa.t * wa + pb.t * wb + pc.t * wc;
                        tg = tg - n * Dot(tg, n);
                        if (Dot(tg, tg) > 1e-4f) {
                            tg = Unit(tg);
                            const V3 bi = Cross(n, tg) * pa.side;
                            n = Unit(tg * (m.x * 1.35f) + bi * (m.y * 1.35f) + n * std::max(0.15f, m.z));
                        }
                    }
                    shine = 0.15f + 0.6f * sa;
                }
                deep[i] = z, colour[i] = { Linear(col.x), Linear(col.y), Linear(col.z) }, normal[i] = { Dot(n, cx), Dot(n, cy), Dot(n, to) }, gloss[i] = shine;
                eyeAt[i] = pa.shine * wa + pb.shine * wb + pc.shine * wc > 0.5f ? 1.0f : 0.0f;
                if (glows && eyeAt[i] <= 0) {
                    const auto g = Sample(*glows, u, v);
                    eyeAt[i] = std::max({ g.x, g.y, g.z }) > 0.35f ? 1.0f : 0.0f;
                }
            }
        }
        // ---- what the shape itself says about light: ridges catch it, folds keep it out
        const float near_ = dist - far_, span = far_ * 2;
        Plane ridge(cells, 0), fold(cells, 1);
        for (int y = 3; y < fine - 3; ++y) for (int x = 3; x < fine - 3; ++x) {
            const auto i = static_cast<std::size_t>(y) * fine + static_cast<std::size_t>(x);
            if (deep[i] > 1e29f) continue;
            float curve = 0;
            for (const int r : { 1, 3 }) {
                const auto l = i - r, e = i + r, u = i - static_cast<std::size_t>(r) * fine, d = i + static_cast<std::size_t>(r) * fine;
                const auto same = [&](std::size_t j) { return std::fabs(deep[j] - deep[i]) < span * 0.03f; };
                if (same(l) && same(e)) curve += (normal[e].x - normal[l].x) / (r == 1 ? 1.6f : 1.2f);
                if (same(u) && same(d)) curve += (normal[u].y - normal[d].y) / (r == 1 ? 1.6f : 1.2f);
            }
            ridge[i] = curve;
        }
        const Plane broad = Blur(ridge, fine, fine, 2), wide = Blur(ridge, fine, fine, 12);   // a ridge is what stands out of its surroundings, not all that is round
        {
            const int n = 14;
            for (int y = 0; y < fine; ++y) for (int x = 0; x < fine; ++x) {
                const auto i = static_cast<std::size_t>(y) * fine + static_cast<std::size_t>(x);
                if (deep[i] > 1e29f) continue;
                float shut = 0;
                const float spin = Chance(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 5) * 6.2832f;
                for (int k = 0; k < n; ++k) {
                    const float r = (0.15f + 0.85f * (k + 0.5f) / n) * fine * 0.045f, ang = spin + k * 2.39996f;
                    const int sx = std::clamp(x + static_cast<int>(std::cos(ang) * r), 0, fine - 1), sy = std::clamp(y + static_cast<int>(std::sin(ang) * r), 0, fine - 1);
                    const float d = deep[i] - deep[static_cast<std::size_t>(sy) * fine + static_cast<std::size_t>(sx)];   // nearer than here
                    if (d > span * 0.006f) shut += 1 - Soft(span * 0.10f, span * 0.35f, d);
                }
                fold[i] = 1 - 0.85f * shut / n;
            }
        }
        // ---- 2.8.2: for lesser & mod dragons, harmonize mist, rim, flecks, and eye glow with the dragon's actual hide colors & element
        Look look = a_l;
        if (look.autoLook) {
            double sr = 0, sg = 0, sb = 0;
            std::size_t cnt = 0;
            for (std::size_t i = 0; i < cells; ++i) {
                if (deep[i] < 1e29f) { sr += colour[i].x, sg += colour[i].y, sb += colour[i].z; ++cnt; }
            }
            if (cnt > 0) {
                V3 avg{ static_cast<float>(sr / cnt), static_cast<float>(sg / cnt), static_cast<float>(sb / cnt) };
                const float mx = std::max({ avg.x, avg.y, avg.z, 0.01f });
                const V3 chroma{ avg.x / mx, avg.y / mx, avg.z / mx };
                const float warm = chroma.x - chroma.z;
                const float green = chroma.y - 0.5f * (chroma.x + chroma.z);
                const auto th = Low(look.theme);
                if (th == "frost" || th == "ice" || th == "snow" || (th.empty() && warm < -0.10f)) {
                    look.mist = Mix({ 0.20f, 0.30f, 0.44f }, chroma * 0.42f, 0.35f);
                    look.rim = { 0.72f, 0.90f, 1.0f };
                    look.fleck = { 0.85f, 0.95f, 1.0f };
                    look.eye = { 0.58f, 0.90f, 1.0f };
                } else if (th == "undead" || th == "skeletal" || th == "shadow") {
                    look.mist = Mix({ 0.22f, 0.17f, 0.32f }, chroma * 0.35f, 0.30f);
                    look.rim = { 0.68f, 0.66f, 0.96f };
                    look.fleck = { 0.72f, 0.62f, 0.98f };
                    look.eye = { 0.50f, 0.95f, 0.82f };
                } else if (th == "serpentine" || th == "blood" || th == "forest" || th == "poison" || (th.empty() && green > 0.07f)) {
                    look.mist = Mix({ 0.18f, 0.29f, 0.24f }, chroma * 0.38f, 0.45f);
                    look.rim = { 0.66f, 0.90f, 0.76f };
                    look.fleck = { 0.74f, 0.95f, 0.66f };
                    look.eye = { 0.96f, 0.84f, 0.22f };
                } else if (th == "fire" || th == "revered" || th == "ancient" || (th.empty() && warm > 0.14f)) {
                    look.mist = Mix({ 0.34f, 0.21f, 0.15f }, chroma * 0.40f, 0.45f);
                    look.rim = { 0.98f, 0.76f, 0.48f };
                    look.fleck = { 1.0f, 0.62f, 0.24f };
                    look.eye = { 1.0f, 0.52f, 0.10f };
                } else if (th == "elder" || th == "legendary") {
                    look.mist = Mix({ 0.32f, 0.27f, 0.20f }, chroma * 0.42f, 0.45f);
                    look.rim = { 0.96f, 0.88f, 0.66f };
                    look.fleck = { 1.0f, 0.86f, 0.55f };
                    look.eye = { 1.0f, 0.72f, 0.18f };
                } else {
                    // Purely hide-derived atmospheric harmony
                    look.mist = { std::clamp(0.14f + chroma.x * 0.26f, 0.14f, 0.44f), std::clamp(0.14f + chroma.y * 0.26f, 0.14f, 0.44f), std::clamp(0.16f + chroma.z * 0.28f, 0.16f, 0.48f) };
                    look.rim = { std::clamp(0.55f + chroma.x * 0.42f, 0.55f, 1.0f), std::clamp(0.55f + chroma.y * 0.42f, 0.55f, 1.0f), std::clamp(0.58f + chroma.z * 0.40f, 0.58f, 1.0f) };
                    look.fleck = Mix(look.rim, V3{ 1.0f, 0.92f, 0.78f }, 0.35f);
                    look.eye = warm >= 0 ? V3{ 1.0f, 0.66f, 0.16f } : V3{ 0.70f, 0.92f, 1.0f };
                }
            }
        }
        // ---- light
        const auto W = static_cast<std::size_t>(w);
        std::vector<V3> paint(W * W);
        Plane lit(W * W, 0), cover(W * W, 0), edge(W * W, 0);
        const V3 key = Unit({ -0.55f, 0.72f, 0.42f }), back = Unit({ 0.72f, 0.45f, -0.30f }), cold{ 0.86f, 0.94f, 1.0f };
        for (int y = 0; y < w; ++y) for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x) / w, fy = static_cast<float>(y) / w;
            const float puff = Cloud(fx * 3.2f, fy * 3.2f + 3, look.seed), wisp = Cloud(fx * 7 + 9, fy * 4, look.seed + 40);
            const float glowUp = Soft(1.05f, 0.0f, fy) * 0.75f + 0.25f;
            const V3 behind = Mix(look.mist * 0.16f, look.mist * 0.95f, std::pow(std::clamp((puff * 0.9f + wisp * 0.35f - 0.22f) * glowUp * 1.25f, 0.0f, 1.0f), 1.3f));
            V3 sum;
            float light = 0, whole = 0, line = 0;
            for (int s = 0; s < 4; ++s) {
                const auto i = (static_cast<std::size_t>(y) * 2 + s / 2) * fine + static_cast<std::size_t>(x) * 2 + s % 2;
                if (deep[i] > 1e29f) { sum = sum + behind; continue; }
                const auto& n = normal[i];
                const float open = fold[i], curve = std::clamp(ridge[i] * 0.35f + (broad[i] - wide[i] * 0.9f) * 1.9f, -1.0f, 1.0f);
                const float face = std::max(0.0f, n.z), kd = std::max(0.0f, Dot(n, key)), sky = 0.5f + 0.5f * n.y;
                V3 c = colour[i];
                const float grey = c.x * 0.3f + c.y * 0.55f + c.z * 0.15f;
                c = Mix({ grey, grey, grey }, c, 1.06f);   // its own colour, a little more of it
                c = { std::max(0.004f, c.x), std::max(0.004f, c.y), std::max(0.004f, c.z) };
                V3 lum = cold * (0.05f + 0.30f * sky * sky * open) + Mix(V3{ 1, 1, 1 }, look.rim, 0.55f) * (1.75f * kd * kd * (0.15f + 0.85f * open * open)) + look.mist * (0.40f * open * open);
                V3 o = Times(c, lum);
                const V3 half = Unit(key + V3{ 0, 0, 1 });
                o = o + cold * (gloss[i] * 0.07f * std::pow(std::max(0.0f, Dot(n, half)), 40.0f) * open * open);
                const float rim = std::pow(1 - std::min(1.0f, face), 3.0f) * (0.25f + 0.75f * std::max(0.0f, Dot(Unit({ n.x, n.y, 0 }), back) * 0.6f + n.y * 0.5f + 0.25f));
                o = o + look.rim * (rim * 0.95f * (0.25f + 0.75f * open));
                const float ridgeLine = std::pow(Soft(0.12f, 0.80f, curve), 1.3f) * (0.22f + 0.78f * std::max(kd, 0.6f * sky)) * (0.35f + 0.65f * open);
                o = o + look.rim * (ridgeLine * 0.34f);
                o = o * (1 - 0.82f * Soft(0.04f, 0.6f, -curve));
                const float fog = 1 - std::exp(-std::max(0.0f, deep[i] - near_ - span * 0.80f) / (span * 0.38f));   // the body goes back into the mist, a shade in it
                o = Mix(o, behind * 0.72f, std::clamp(fog, 0.0f, 0.95f));
                if (eyeAt[i] > 0) o = Mix(o * 0.35f, look.eye * (0.55f + 1.6f * grey * 3.0f), 0.8f), light += 0.25f;
                sum = sum + o, whole += 0.25f, line += 0.25f * ridgeLine;
            }
            const auto i = static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x);
            paint[i] = sum * 0.25f, lit[i] = light, cover[i] = whole, edge[i] = line;
        }
        // ---- laid on in strokes, by eye: in the shades one sees
        for (auto& c : paint) {
            const auto tone = [](float v) { v *= 1.35f; return Srgb(std::clamp(v * (1 + v * 0.16f) / (1 + v * 0.75f), 0.0f, 1.0f)); };
            c = { tone(c.x), tone(c.y), tone(c.z) };
        }
        const auto plain = paint;
        paint = Strokes(paint, w, w, std::max(3, a_side / 64));
        const auto glow = Blur(lit, w, w, std::max(2, a_side / 26)), halo = Blur(lit, w, w, std::max(4, a_side / 9));
        float shining = 0;
        for (const float v : lit) shining += v;
        out.eyes = static_cast<int>(shining);
        for (int y = 0; y < w; ++y) for (int x = 0; x < w; ++x) {
            const auto i = static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x);
            const float fx = static_cast<float>(x) / w - 0.5f, fy = static_cast<float>(y) / w - 0.5f;
            V3 c = Mix(paint[i], plain[i], 0.16f + 0.45f * lit[i]);
            c = c + look.rim * (edge[i] * 0.24f);
            const float g = std::min(1.0f, glow[i] * 1.5f + halo[i] * 2.2f);
            c = { 1 - (1 - c.x) * (1 - look.eye.x * g * 0.85f), 1 - (1 - c.y) * (1 - look.eye.y * g * 0.85f), 1 - (1 - c.z) * (1 - look.eye.z * g * 0.85f) };
            const float dim = 1 - 0.62f * Soft(0.34f, 0.76f, std::sqrt(fx * fx + fy * fy));
            c = c * dim;
            for (auto* v : { &c.x, &c.y, &c.z }) *v = std::clamp(*v, 0.0f, 1.0f), *v = Mix(*v, *v * *v * (3 - 2 * *v), 0.6f);   // darks darker, lights lighter
            paint[i] = c;
        }
        // ---- what flies in the mist
        for (std::uint32_t k = 0; k < 34; ++k) {
            const float x = Chance(k, 1, look.seed) * w, y = Chance(k, 2, look.seed) * w, big = (0.6f + 2.2f * Chance(k, 3, look.seed) * Chance(k, 4, look.seed)) * a_side / 200.0f, dx = 0.55f, dy = 0.84f, longer = 1.5f + 2.5f * Chance(k, 5, look.seed);
            const float much = 0.25f + 0.5f * Chance(k, 6, look.seed);
            for (int j = static_cast<int>(y - big * 6); j <= static_cast<int>(y + big * 6); ++j) for (int i = static_cast<int>(x - big * 6); i <= static_cast<int>(x + big * 6); ++i) {
                if (i < 0 || j < 0 || i >= w || j >= w) continue;
                const float u = ((i - x) * dx + (j - y) * dy) / (big * longer), v = ((i - x) * dy - (j - y) * dx) / big, q = static_cast<std::size_t>(j) * W + static_cast<std::size_t>(i) < cover.size() ? cover[static_cast<std::size_t>(j) * W + static_cast<std::size_t>(i)] : 0;
                const float m = std::exp(-(u * u + v * v)) * much * (k % 3 ? 1 - 0.75f * q : 0.8f);
                auto& c = paint[static_cast<std::size_t>(j) * W + static_cast<std::size_t>(i)];
                c = { 1 - (1 - c.x) * (1 - look.fleck.x * m), 1 - (1 - c.y) * (1 - look.fleck.y * m), 1 - (1 - c.z) * (1 - look.fleck.z * m) };
            }
        }
        // ---- half as large, and done; a picture with next to nothing in it is none
        float in = 0;
        for (const float v : cover) in += v;
        if (in < 0.12f * static_cast<float>(cover.size())) { out.why = "the head does not fill the picture"; return out; }
        out.side = a_side;
        out.px.resize(static_cast<std::size_t>(a_side) * a_side * 3);
        for (int y = 0; y < a_side; ++y) for (int x = 0; x < a_side; ++x) {
            V3 s;
            for (int k = 0; k < 4; ++k) s = s + paint[(static_cast<std::size_t>(y) * 2 + k / 2) * W + static_cast<std::size_t>(x) * 2 + k % 2];
            const float c[3] = { s.x / 4, s.y / 4, s.z / 4 };
            for (std::size_t k = 0; k < 3; ++k) out.px[(static_cast<std::size_t>(y) * a_side + x) * 3 + k] = static_cast<std::uint8_t>(std::lround(std::clamp(c[k], 0.0f, 1.0f) * 255));
        }
        return out;
    }
}
