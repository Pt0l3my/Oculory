#pragma once

// A model file of Skyrim SE read by itself (2.7.2): the shapes in it with their places, normals, picture coordinates and bones,
// and the pictures they wear. Oculory paints the dragons' portraits from their own models with it (DragonArt.h): the file alone
// is read, so no dragon, no copy of one and nothing of the game's is touched. Plain bytes in, no game in it: tests/live/nif.cpp.
// Format: NetImmerse 20.2.0.7, user version 12, Bethesda's 100 (SSE; an older 83 has its shapes in other blocks and is refused).
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace NifCore
{
    struct V3
    {
        float x = 0, y = 0, z = 0;
        V3 operator+(const V3& b) const { return { x + b.x, y + b.y, z + b.z }; }
        V3 operator-(const V3& b) const { return { x - b.x, y - b.y, z - b.z }; }
        V3 operator*(float f) const { return { x * f, y * f, z * f }; }
    };
    inline float Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline V3 Cross(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    inline V3 Unit(const V3& a)
    {
        const float l = std::sqrt(Dot(a, a));
        return l > 1e-9f ? a * (1.0f / l) : V3{ 0, 0, 1 };
    }
    struct Place   // a rotation (rows), a move and a scale
    {
        std::array<float, 9> r{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        V3 t;
        float s = 1;
        V3 Turn(const V3& v) const { return { r[0] * v.x + r[1] * v.y + r[2] * v.z, r[3] * v.x + r[4] * v.y + r[5] * v.z, r[6] * v.x + r[7] * v.y + r[8] * v.z }; }
        V3 At(const V3& v) const { return Turn(v) * s + t; }
        Place Then(const Place& a) const   // a after this
        {
            Place o;
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) o.r[i * 3 + j] = a.r[i * 3] * r[j] + a.r[i * 3 + 1] * r[3 + j] + a.r[i * 3 + 2] * r[6 + j];
            o.s = a.s * s;
            o.t = a.At(t);
            return o;
        }
        Place Back() const
        {
            Place o;
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) o.r[i * 3 + j] = r[j * 3 + i];
            o.s = s != 0 ? 1 / s : 1;
            o.t = o.Turn(t) * -o.s;
            return o;
        }
    };
    struct Vert
    {
        V3 p, n, t;                          // place, normal, tangent (0 where the file has none)
        float side = 1;                      // of the bitangent
        float u = 0, v = 0;
        std::array<float, 4> w{ 0, 0, 0, 0 };
        std::array<std::uint8_t, 4> b{ 0, 0, 0, 0 };   // of Shape::bones
    };
    struct Bone
    {
        std::string name;
        Place to;                            // from the shape's own space into the bone's
    };
    struct Shape
    {
        std::string name;
        Place place;                         // in the file's own space (every node above it)
        std::vector<Vert> v;
        std::vector<std::array<std::uint16_t, 3>> f;
        std::vector<Bone> bones;
        std::vector<std::string> pictures;   // the shader's: 0 colours, 1 normals, 2 glow, 5 mask, 7 shine
        std::uint32_t shader = 0, flags1 = 0, flags2 = 0;
        V3 glow;                             // the shader's own light, times its strength
        bool hidden = false;
    };
    struct Model
    {
        std::vector<Shape> shapes;
        std::map<std::string, Place> nodes;  // by name, in the file's own space
        std::string why;                     // not read: in words
    };

    // A picture's path as the game looks for it: small letters, from "textures\\" on, whatever folder the file names it from.
    inline std::string PicturePath(std::string a_file)
    {
        for (auto& c : a_file) c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const auto from = a_file.find("textures\\");
        return a_file.empty() ? a_file : from == std::string::npos ? "textures\\" + a_file : a_file.substr(from);
    }

    class Reader
    {
    public:
        Reader(const std::uint8_t* a_p, std::size_t a_n) : _p(a_p), _n(a_n) {}
        bool ok = true;
        std::size_t at = 0;
        template <class T>
        T Get()
        {
            T v{};
            if (at + sizeof(T) > _n) { ok = false; return v; }
            std::memcpy(&v, _p + at, sizeof(T));
            at += sizeof(T);
            return v;
        }
        void Skip(std::size_t a_n) { if (a_n > _n || at + a_n > _n) ok = false; else at += a_n; }
        std::string Text(std::size_t a_len)
        {
            if (a_len > 4096 || at + a_len > _n) { ok = false; return {}; }
            std::string s(reinterpret_cast<const char*>(_p + at), a_len);
            at += a_len;
            while (!s.empty() && !s.back()) s.pop_back();
            return s;
        }
        V3 Vec() { const float x = Get<float>(), y = Get<float>(), z = Get<float>(); return { x, y, z }; }
        std::array<float, 9> Turn() { std::array<float, 9> r{}; for (auto& x : r) x = Get<float>(); return r; }
        const std::uint8_t* Here() const { return _p + at; }
        std::size_t Left() const { return at < _n ? _n - at : 0; }

    private:
        const std::uint8_t* _p;
        std::size_t _n;
    };
    inline float Half(std::uint16_t h)
    {
        const int e = (h >> 10) & 31, m = h & 1023;
        const float f = e == 0 ? std::ldexp(static_cast<float>(m), -24) : e == 31 ? 0.0f : std::ldexp(static_cast<float>(m + 1024), e - 25);
        return h & 0x8000 ? -f : f;
    }

    // One vertex by the file's own description of it (which part begins where, in fours of bytes).
    inline Vert ReadVert(const std::uint8_t* p, std::uint64_t d)
    {
        const auto off = [&](int k) { return static_cast<std::size_t>((d >> (4 * k)) & 15) * 4; };
        const auto flags = static_cast<std::uint32_t>(d >> 44);
        const auto f32 = [&](std::size_t o) { float x; std::memcpy(&x, p + o, 4); return x; };
        const auto f16 = [&](std::size_t o) { std::uint16_t x; std::memcpy(&x, p + o, 2); return Half(x); };
        const auto sn = [&](std::size_t o) { return static_cast<float>(p[o]) / 255.0f * 2.0f - 1.0f; };
        Vert v;
        if (flags & 1) v.p = { f32(0), f32(4), f32(8) };
        if (flags & 2) v.u = f16(off(2)), v.v = f16(off(2) + 2);
        if (flags & 8) v.n = { sn(off(4)), sn(off(4) + 1), sn(off(4) + 2) };
        if ((flags & 0x18) == 0x18) {
            v.t = { sn(off(5)), sn(off(5) + 1), sn(off(5) + 2) };
            const V3 bi{ f32(12), sn(off(4) + 3), sn(off(5) + 3) };
            v.side = Dot(Cross(v.n, v.t), bi) < 0 ? -1.0f : 1.0f;
        }
        if (flags & 0x40) for (std::size_t k = 0; k < 4; ++k) v.w[k] = f16(off(7) + k * 2), v.b[k] = p[off(7) + 8 + k];
        return v;
    }

    inline Model Read(const std::uint8_t* a_p, std::size_t a_n)
    {
        Model out;
        const auto fail = [&](const char* w) { out.shapes.clear(), out.why = w; return out; };
        Reader r(a_p, a_n);
        std::size_t nl = 0;
        while (nl < a_n && nl < 128 && a_p[nl] != '\n') ++nl;
        if (nl >= a_n || nl >= 128 || std::string(reinterpret_cast<const char*>(a_p), nl).find("Gamebryo File Format") == std::string::npos) return fail("not a model file");
        r.at = nl + 1;
        const auto version = r.Get<std::uint32_t>();
        r.Get<std::uint8_t>();   // byte order
        const auto user = r.Get<std::uint32_t>(), count = r.Get<std::uint32_t>(), stream = r.Get<std::uint32_t>();
        if (version != 0x14020007 || user != 12 || stream != 100) return fail(stream == 83 ? "a model of the old Skyrim" : "a kind of model file that is not Skyrim SE's");
        if (count > 20000) return fail("damaged");
        for (int i = 0; i < 3; ++i) r.Text(r.Get<std::uint8_t>());   // who made it, and with what
        std::vector<std::string> kinds(r.Get<std::uint16_t>());
        for (auto& k : kinds) k = r.Text(r.Get<std::uint32_t>());
        std::vector<std::uint16_t> kind(count);
        for (auto& k : kind) k = r.Get<std::uint16_t>() & 0x7FFF;
        std::vector<std::uint32_t> size(count);
        for (auto& s : size) s = r.Get<std::uint32_t>();
        const auto names = r.Get<std::uint32_t>();
        r.Get<std::uint32_t>();   // the longest
        if (!r.ok || names > 200000) return fail("damaged");
        std::vector<std::string> name(names);
        for (auto& s : name) s = r.Text(r.Get<std::uint32_t>());
        r.Skip(static_cast<std::size_t>(r.Get<std::uint32_t>()) * 4);   // groups
        if (!r.ok) return fail("damaged");
        std::vector<std::size_t> start(count);
        for (std::uint32_t i = 0; i < count; ++i) start[i] = r.at, r.Skip(size[i]);
        if (!r.ok) return fail("damaged");

        const auto is = [&](std::int32_t i, std::initializer_list<const char*> of) {
            return i >= 0 && static_cast<std::uint32_t>(i) < count && kind[static_cast<std::size_t>(i)] < kinds.size() &&
                   std::any_of(of.begin(), of.end(), [&](const char* k) { return kinds[kind[static_cast<std::size_t>(i)]] == k; });
        };
        const auto block = [&](std::int32_t i) { return Reader(a_p + start[static_cast<std::size_t>(i)], size[static_cast<std::size_t>(i)]); };
        const auto named = [&](std::int32_t i) { return i >= 0 && static_cast<std::size_t>(i) < name.size() ? name[static_cast<std::size_t>(i)] : std::string{}; };
        struct Thing { std::string name; std::uint32_t flags = 0; Place at; };
        const auto thing = [&](Reader& b) {
            Thing t;
            t.name = named(b.Get<std::int32_t>());
            b.Skip(static_cast<std::size_t>(b.Get<std::uint32_t>()) * 4);   // extra data
            b.Get<std::int32_t>();                                           // a controller
            t.flags = b.Get<std::uint32_t>();
            t.at.t = b.Vec(), t.at.r = b.Turn(), t.at.s = b.Get<float>();
            b.Get<std::int32_t>();                                           // collision
            return t;
        };
        const std::initializer_list<const char*> kNodes{ "NiNode", "BSFadeNode", "BSLeafAnimNode", "BSTreeNode", "BSOrderedNode", "BSMultiBoundNode", "BSValueNode", "NiSwitchNode", "NiBillboardNode", "BSBlastNode", "BSDamageStage", "BSDebrisNode", "BSRangeNode" };
        const std::initializer_list<const char*> kShapes{ "BSTriShape", "BSDynamicTriShape", "BSSubIndexTriShape", "BSMeshLODTriShape", "BSLODTriShape" };
        std::vector<Place> world(count);
        std::vector<std::int8_t> seen(count, 0);
        std::vector<bool> hide(count, false);
        std::vector<std::int32_t> order;
        // from the top down (the first block; whatever hangs nowhere stands in the file's own space)
        const auto walk = [&](auto&& self, std::int32_t i, const Place& above, bool hidden, int deep) -> void {
            if (i < 0 || static_cast<std::uint32_t>(i) >= count || seen[static_cast<std::size_t>(i)] || deep > 200) return;
            if (is(i, kNodes)) {
                seen[static_cast<std::size_t>(i)] = 1;
                auto b = block(i);
                const auto t = thing(b);
                const auto at = t.at.Then(above);
                world[static_cast<std::size_t>(i)] = at;
                if (!t.name.empty()) out.nodes.emplace(t.name, at);
                const auto n = b.Get<std::uint32_t>();
                for (std::uint32_t k = 0; k < n && b.ok && k < 10000; ++k) self(self, b.Get<std::int32_t>(), at, hidden || (t.flags & 1), deep + 1);
            } else if (is(i, kShapes)) {
                seen[static_cast<std::size_t>(i)] = 1;
                world[static_cast<std::size_t>(i)] = above, hide[static_cast<std::size_t>(i)] = hidden;
                order.push_back(i);
            }
        };
        for (std::uint32_t i = 0; i < count; ++i) walk(walk, static_cast<std::int32_t>(i), Place{}, false, 0);

        for (const auto i : order) {
            auto b = block(i);
            const auto t = thing(b);
            Shape s;
            s.name = t.name, s.place = t.at.Then(world[static_cast<std::size_t>(i)]), s.hidden = hide[static_cast<std::size_t>(i)] || (t.flags & 1);
            b.Skip(16);   // its ball
            const auto skin = b.Get<std::int32_t>(), shader = b.Get<std::int32_t>();
            b.Get<std::int32_t>();   // see-through
            auto desc = b.Get<std::uint64_t>();
            const auto tris = b.Get<std::uint16_t>(), verts = b.Get<std::uint16_t>();
            const auto bytes = b.Get<std::uint32_t>();
            if (!b.ok) continue;
            const auto take = [&](Reader& from, std::uint64_t d, std::uint32_t n) {
                const auto one = static_cast<std::size_t>(d & 15) * 4;
                if (one < 12 || from.Left() < one * n) return false;
                s.v.reserve(n);
                for (std::uint32_t k = 0; k < n; ++k) s.v.push_back(ReadVert(from.Here() + k * one, d));
                from.Skip(one * n);
                return true;
            };
            if (bytes && verts && take(b, desc, verts)) {
                for (std::uint32_t k = 0; k < tris; ++k) { std::array<std::uint16_t, 3> f{ b.Get<std::uint16_t>(), b.Get<std::uint16_t>(), b.Get<std::uint16_t>() }; if (b.ok) s.f.push_back(f); }
            }
            std::vector<V3> moved;   // a face's points, which the game may move: kept apart
            if (is(i, { "BSDynamicTriShape" })) {
                if (const auto loose = b.Get<std::uint32_t>(); loose) b.Skip(static_cast<std::size_t>(verts) * 6 * 2 + static_cast<std::size_t>(tris) * 6);
                const auto n = b.Get<std::uint32_t>() / 16;
                for (std::uint32_t k = 0; k < n && b.ok && k < 70000; ++k) moved.push_back(b.Vec()), b.Get<float>();
            }
            if (is(skin, { "NiSkinInstance", "BSDismemberSkinInstance" })) {
                auto k = block(skin);
                const auto data = k.Get<std::int32_t>(), part = k.Get<std::int32_t>();
                k.Get<std::int32_t>();   // the root
                const auto n = k.Get<std::uint32_t>();
                std::vector<std::int32_t> bones;
                for (std::uint32_t x = 0; x < n && k.ok && x < 1000; ++x) bones.push_back(k.Get<std::int32_t>());
                for (const auto x : bones) {
                    Bone bone;
                    if (is(x, kNodes)) { auto nb = block(x); bone.name = thing(nb).name; }
                    s.bones.push_back(std::move(bone));
                }
                if (is(data, { "NiSkinData" })) {
                    auto d = block(data);
                    d.Turn(), d.Vec(), d.Get<float>();   // the whole's
                    const auto m = d.Get<std::uint32_t>();
                    const bool weights = d.Get<std::uint8_t>() != 0;
                    for (std::uint32_t x = 0; x < m && d.ok; ++x) {
                        Place p;
                        p.r = d.Turn(), p.t = d.Vec(), p.s = d.Get<float>();
                        d.Skip(16);
                        const auto w = d.Get<std::uint16_t>();
                        if (weights) d.Skip(static_cast<std::size_t>(w) * 6);
                        if (d.ok && x < s.bones.size()) s.bones[x].to = p;
                    }
                }
                if (s.v.empty() && is(part, { "NiSkinPartition" })) {   // SSE keeps a skinned shape's points there
                    auto d = block(part);
                    const auto parts = d.Get<std::uint32_t>(), all = d.Get<std::uint32_t>(), one = d.Get<std::uint32_t>();
                    desc = d.Get<std::uint64_t>();
                    if (!d.ok || !one || one != (desc & 15) * 4 || !take(d, desc, all / one)) continue;
                    for (std::uint32_t x = 0; x < parts && d.ok; ++x) {
                        const auto nv = d.Get<std::uint16_t>(), nt = d.Get<std::uint16_t>(), nb = d.Get<std::uint16_t>(), ns = d.Get<std::uint16_t>(), nw = d.Get<std::uint16_t>();
                        d.Skip(static_cast<std::size_t>(nb) * 2);
                        if (d.Get<std::uint8_t>()) d.Skip(static_cast<std::size_t>(nv) * 2);
                        if (d.Get<std::uint8_t>()) d.Skip(static_cast<std::size_t>(nv) * nw * 4);
                        std::size_t strip = 0;
                        for (std::uint32_t y = 0; y < ns; ++y) strip += d.Get<std::uint16_t>();
                        if (d.Get<std::uint8_t>()) d.Skip(ns ? strip * 2 : static_cast<std::size_t>(nt) * 6);
                        if (d.Get<std::uint8_t>()) d.Skip(static_cast<std::size_t>(nv) * nw);
                        d.Skip(2);   // detail, whose points
                        d.Get<std::uint64_t>();
                        for (std::uint32_t y = 0; y < nt && d.ok; ++y) { std::array<std::uint16_t, 3> f{ d.Get<std::uint16_t>(), d.Get<std::uint16_t>(), d.Get<std::uint16_t>() }; if (d.ok) s.f.push_back(f); }
                    }
                }
            }
            if (moved.size() == s.v.size()) for (std::size_t k = 0; k < moved.size(); ++k) s.v[k].p = moved[k];
            if (is(shader, { "BSLightingShaderProperty" })) {
                auto p = block(shader);
                s.shader = p.Get<std::uint32_t>();
                p.Get<std::int32_t>();
                p.Skip(static_cast<std::size_t>(p.Get<std::uint32_t>()) * 4);
                p.Get<std::int32_t>();
                s.flags1 = p.Get<std::uint32_t>(), s.flags2 = p.Get<std::uint32_t>();
                p.Skip(16);
                const auto set = p.Get<std::int32_t>();
                s.glow = p.Vec();
                s.glow = s.glow * p.Get<float>();
                if (is(set, { "BSShaderTextureSet" })) {
                    auto q = block(set);
                    const auto n = q.Get<std::uint32_t>();
                    for (std::uint32_t x = 0; x < n && x < 16 && q.ok; ++x) s.pictures.push_back(PicturePath(q.Text(q.Get<std::uint32_t>())));
                }
            }
            std::erase_if(s.f, [&](const auto& f) { return f[0] >= s.v.size() || f[1] >= s.v.size() || f[2] >= s.v.size(); });
            if (!s.v.empty() && !s.f.empty()) out.shapes.push_back(std::move(s));
        }
        if (out.shapes.empty()) return fail("no shapes in it");
        return out;
    }
}
