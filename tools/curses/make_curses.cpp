// The plain shapes of the gods' curses (Oculory 2.4.0): glows, smoke, a cloud with rain, flies, a halo, a heart, a paper hat.
// Whatever is a thing (cheese, daggers, a book, a nest, eggs, a note) is the game's own, found by src/CurseShow.cpp. Built
// with nifly (github.com/ousnius/nifly, GPL-3.0) like tools/slate; only the .nif files this
// writes are shipped. Parts that move or go away have nodes of their own (src/CurseShow.cpp knows their names).
//
// Axes: X right, Y ahead, Z up. The origin is the bone it hangs on (the head's joint, the upper spine) or the ground.
//
// Build: g++ -std=c++20 -I nifly/include -I nifly/external make_curses.cpp nifly/build/src/libnifly.a -o make_curses
// Run:   ./make_curses dist/meshes/Oculory/curses [preview.json]

#include "NifFile.hpp"

#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>

using namespace nifly;

namespace
{
    constexpr float kPi = 3.14159265f;
    // The palette (make_textures.py paints it): 8 x 4 swatches.
    enum Swatch { Yellow, Wax, Pale, Steel, Leather, Gold, Bone, Black, Red, Green, Purple, Page, Fur, Cloud, Rain, Twig, Egg, Cream, Navy, Card, Shell, ShellDark, Belly, Eye, Iron, Hole, Pink, Dark };
    enum class Look { Lit, Glow, Soft };

    struct Mesh
    {
        std::vector<Vector3> v, n;
        std::vector<Vector2> uv;
        std::vector<Triangle> t;
        void Tri(Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc, Vector2 u)
        {
            const auto i = static_cast<uint16_t>(v.size());
            v.insert(v.end(), { a, b, c }), n.insert(n.end(), { na, nb, nc }), uv.insert(uv.end(), { u, u, u });
            t.push_back(Triangle(i, static_cast<uint16_t>(i + 1), static_cast<uint16_t>(i + 2)));
        }
        void Flat(Vector3 a, Vector3 b, Vector3 c, int s)
        {
            Vector3 k = (b - a).cross(c - a);
            const float l = std::sqrt(k.x * k.x + k.y * k.y + k.z * k.z);
            if (l < 1e-6f) return;
            k = k * (1.0f / l);
            Tri(a, b, c, k, k, k, At(s));
        }
        void Quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, int s) { Flat(a, b, c, s), Flat(a, c, d, s); }
        static Vector2 At(int s) { return { (static_cast<float>(s % 8) + 0.5f) / 8.0f, (static_cast<float>(s / 8) + 0.5f) / 4.0f }; }
    };
    Vector3 Norm(Vector3 a)
    {
        const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
        return l > 1e-6f ? a * (1.0f / l) : Vector3{ 0, 0, 1 };
    }
    void Ball(Mesh& m, Vector3 c, Vector3 r, int s, int rings = 8, int segs = 12)
    {
        const auto at = [&](int i, int j) {
            const float a = kPi * i / rings, b = 2 * kPi * j / segs;
            return Vector3{ std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a) };
        };
        const auto p = [&](Vector3 d) { return Vector3{ c.x + d.x * r.x, c.y + d.y * r.y, c.z + d.z * r.z }; };
        const auto k = [&](Vector3 d) { return Norm({ d.x / r.x, d.y / r.y, d.z / r.z }); };
        for (int i = 0; i < rings; ++i) {
            for (int j = 0; j < segs; ++j) {
                const auto a = at(i, j), b = at(i + 1, j), d = at(i + 1, j + 1), e = at(i, j + 1);
                if (i + 1 < rings || true) m.Tri(p(a), p(b), p(d), k(a), k(b), k(d), Mesh::At(s));
                if (i) m.Tri(p(a), p(d), p(e), k(a), k(d), k(e), Mesh::At(s));
            }
        }
    }
    // A tube along points with a radius at each; closed at both ends.
    void Tube(Mesh& m, const std::vector<Vector3>& p, const std::vector<float>& r, int s, int segs = 8)
    {
        std::vector<std::vector<Vector3>> ring(p.size()), nrm(p.size());
        Vector3 u{ 0, 0, 0 };
        for (std::size_t i = 0; i < p.size(); ++i) {
            const auto dir = Norm(i + 1 < p.size() ? p[i + 1] - p[i] : p[i] - p[i - 1]);
            // 2.7.2: the frame is carried along the tube. It was worked out anew at each point from one fixed direction, and
            // turned over where the tube ran along that: the halo and the dunce cap's brim were pinched to a neck there.
            if (i) u = Norm(u - dir * (u.x * dir.x + u.y * dir.y + u.z * dir.z));
            else u = Norm((std::fabs(dir.x) > 0.9f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 }).cross(dir));
            const auto w = dir.cross(u);
            for (int j = 0; j < segs; ++j) {
                const float a = 2 * kPi * j / segs;
                const auto d = u * std::cos(a) + w * std::sin(a);
                ring[i].push_back(p[i] + d * r[i]), nrm[i].push_back(d);
            }
        }
        for (std::size_t i = 0; i + 1 < p.size(); ++i) {
            for (int j = 0; j < segs; ++j) {
                const int k = (j + 1) % segs;
                m.Tri(ring[i][j], ring[i][k], ring[i + 1][k], nrm[i][j], nrm[i][k], nrm[i + 1][k], Mesh::At(s));
                m.Tri(ring[i][j], ring[i + 1][k], ring[i + 1][j], nrm[i][j], nrm[i + 1][k], nrm[i + 1][j], Mesh::At(s));
            }
        }
        for (int j = 1; j + 1 < segs; ++j) m.Flat(ring[0][0], ring[0][j + 1], ring[0][j], s), m.Flat(ring.back()[0], ring.back()[j], ring.back()[j + 1], s);
    }
    void Ring(Mesh& m, Vector3 c, float R, float r, int s, int segs = 28, int sides = 8, bool upright = false)   // flat, or facing ahead
    {
        const auto at = [&](int i, int j, Vector3& a_n) {   // 2.7.2: closed on itself, as thick everywhere
            const float a = 2 * kPi * (i % segs) / segs, b = 2 * kPi * (j % sides) / sides;
            const Vector3 out = upright ? Vector3{ std::cos(a), 0, std::sin(a) } : Vector3{ std::cos(a), std::sin(a), 0 };
            const Vector3 side = upright ? Vector3{ 0, 1, 0 } : Vector3{ 0, 0, -1 };
            a_n = out * std::cos(b) + side * std::sin(b);
            return c + out * R + a_n * r;
        };
        for (int i = 0; i < segs; ++i) {
            for (int j = 0; j < sides; ++j) {
                Vector3 na, nb, nc, nd;
                const auto a_ = at(i, j, na), b_ = at(i, j + 1, nb), c_ = at(i + 1, j + 1, nc), d_ = at(i + 1, j, nd);
                m.Tri(a_, b_, c_, na, nb, nc, Mesh::At(s));
                m.Tri(a_, c_, d_, na, nc, nd, Mesh::At(s));
            }
        }
    }
    // A picture on a quad (the soft and glowing ones: the whole texture spread over it).
    void Sheet(Mesh& m, Vector3 c, Vector3 right, Vector3 up)
    {
        const auto i = static_cast<uint16_t>(m.v.size());
        const auto n = Norm(right.cross(up));
        m.v.insert(m.v.end(), { c - right - up, c + right - up, c + right + up, c - right + up });
        m.n.insert(m.n.end(), { n, n, n, n });
        m.uv.insert(m.uv.end(), { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } });
        m.t.push_back(Triangle(i, static_cast<uint16_t>(i + 1), static_cast<uint16_t>(i + 2))), m.t.push_back(Triangle(i, static_cast<uint16_t>(i + 2), static_cast<uint16_t>(i + 3)));
    }

    std::ofstream g_preview;
    bool g_firstPart = true;
    class File
    {
    public:
        explicit File(std::string a_name) : _name(std::move(a_name))
        {
            nif.Create(NiVersion::getSSE());
            nif.GetRootNode()->name.get() = "OculoryCurse";
        }
        // A part with a node of its own at a_at (code moves, turns, scales or hides that node).
        void Part(const std::string& a_part, Vector3 a_at, const Mesh& m, Look a_look = Look::Lit, Vector3 a_glow = { 1, 1, 1 }, float a_strength = 1.0f)
        {
            NiNode* node = nullptr;
            if (const auto it = _nodes.find(a_part); it != _nodes.end()) {
                node = it->second;
            } else {
                MatTransform t;
                t.translation = a_at;
                node = nif.AddNode(a_part, t, nif.GetRootNode());
                _nodes[a_part] = node;
            }
            auto* shape = nif.CreateShapeFromData(a_part + "Mesh" + std::to_string(_count++), &m.v, &m.t, &m.uv, &m.n);
            nif.SetParentNode(shape, node);
            const std::string dir = "textures\\Oculory\\curses\\";
            std::string d = dir + (a_look == Look::Lit ? "palette_d.dds" : a_look == Look::Soft ? "puff_d.dds" : "glow_d.dds"), n = "textures\\Oculory\\slate\\slate_screen_n.dds", g = dir + "glow_g.dds";
            nif.SetTextureSlot(shape, d, 0);
            nif.SetTextureSlot(shape, n, 1);
            if (auto* sh = dynamic_cast<BSLightingShaderProperty*>(nif.GetShader(shape))) {
                sh->shaderFlags1 = SLSF1_ZBUFFER_TEST;
                sh->specularStrength = a_look == Look::Lit ? 0.35f : 0.0f;
                sh->glossiness = 30.0f;
                if (a_look == Look::Glow) {
                    nif.SetTextureSlot(shape, g, 2);
                    sh->SetShaderType(BSLSP_GLOWMAP);
                    sh->shaderFlags1 = SLSF1_OWN_EMIT | SLSF1_ZBUFFER_TEST;
                    sh->shaderFlags2 = SLSF2_DOUBLE_SIDED | SLSF2_GLOW_MAP;
                    sh->emissiveColor = a_glow;
                    sh->emissiveMultiple = a_strength;
                } else {
                    sh->SetShaderType(BSLSP_DEFAULT);
                    sh->shaderFlags2 = a_look == Look::Soft ? SLSF2_DOUBLE_SIDED : SLSF2_ZBUFFER_WRITE | SLSF2_DOUBLE_SIDED;
                    if (a_look == Look::Lit && a_strength != 1.0f) sh->shaderFlags1 = sh->shaderFlags1 | SLSF1_OWN_EMIT, sh->emissiveColor = a_glow, sh->emissiveMultiple = a_strength;
                }
            }
            if (a_look != Look::Lit) {
                auto alpha = std::make_unique<NiAlphaProperty>();
                alpha->flags = a_look == Look::Glow ? 0x000D : 0x12ED;   // added, or laid over
                alpha->threshold = 0;
                nif.AssignAlphaProperty(shape, std::move(alpha));
            }
            nif.CalcTangentsForShape(shape);
            if (g_preview.is_open()) {
                g_preview << (g_firstPart ? "" : ",\n") << "{\"file\":\"" << _name << "\",\"part\":\"" << a_part << "\",\"look\":" << static_cast<int>(a_look) << ",\"glow\":[" << a_glow.x * a_strength << "," << a_glow.y * a_strength << "," << a_glow.z * a_strength << "],\"at\":[" << a_at.x << "," << a_at.y << "," << a_at.z << "],\"v\":[";
                for (std::size_t i = 0; i < m.v.size(); ++i) g_preview << (i ? "," : "") << m.v[i].x << "," << m.v[i].y << "," << m.v[i].z;
                g_preview << "],\"uv\":[";
                for (std::size_t i = 0; i < m.uv.size(); ++i) g_preview << (i ? "," : "") << m.uv[i].u << "," << m.uv[i].v;
                g_preview << "],\"t\":[";
                for (std::size_t i = 0; i < m.t.size(); ++i) g_preview << (i ? "," : "") << m.t[i].p1 << "," << m.t[i].p2 << "," << m.t[i].p3;
                g_preview << "]}";
                g_firstPart = false;
            }
            _tris += m.t.size();
        }
        int Save(const std::string& a_dir)
        {
            const auto path = a_dir + "/" + _name + ".nif";
            if (nif.Save(path) != 0) {
                std::cerr << "could not write " << path << "\n";
                return 1;
            }
            std::cout << _name << ".nif: " << _nodes.size() << " parts, " << _tris << " triangles\n";
            return 0;
        }

    private:
        NifFile nif;
        std::string _name;
        std::map<std::string, NiNode*> _nodes;
        std::size_t _count = 0, _tris = 0;
    };
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: make_curses OUTDIR [preview.json]\n";
        return 2;
    }
    const std::string out = argv[1];
    if (argc > 2) g_preview.open(argv[2]), g_preview << "[\n";
    int bad = 0;

    {
        File f("smoke");
        for (int k = 0; k < 8; ++k) {
            Mesh m;
            Sheet(m, {}, { 7, 0, 0 }, { 0, 0, 7 }), Sheet(m, {}, { 0, 7, 0 }, { 0, 0, 7 });
            f.Part("Puff" + std::to_string(k), { 0, 0, static_cast<float>(k) * 7 }, m, Look::Soft);
        }
        bad += f.Save(out);
    }
    {   // the beam: a cone of light from far above, soft at its edge
        File f("beam");
        for (int k = 0; k < 3; ++k) {
            Mesh m;
            const float a = kPi * k / 3;
            Sheet(m, { 0, 0, 150 }, { std::cos(a) * 62, std::sin(a) * 62, 0 }, { 0, 0, 170 });
            f.Part("Beam", {}, m, Look::Glow, { 1.0f, 0.93f, 0.7f }, 0.55f);
        }
        bad += f.Save(out);
    }
    {
        File f("flies");
        for (int k = 0; k < 12; ++k) {
            Mesh m;
            Ball(m, {}, { 0.42f, 0.65f, 0.4f }, Black, 4, 6);
            m.Quad({ 0.1f, -0.1f, 0.2f }, { 1.0f, -0.5f, 0.5f }, { 0.9f, 0.1f, 0.5f }, { 0.1f, 0.2f, 0.2f }, Cloud), m.Quad({ -0.1f, 0.2f, 0.2f }, { -0.9f, 0.1f, 0.5f }, { -1.0f, -0.5f, 0.5f }, { -0.1f, -0.1f, 0.2f }, Cloud);
            f.Part("Fly" + std::to_string(k), { 0, 0, 8 }, m);
        }
        bad += f.Save(out);
    }
    {
        File f("halo");
        Mesh m, g;
        Ring(m, {}, 6.6f, 0.65f, Gold, 72, 14);
        f.Part("Halo", { 0, -0.5f, 17.0f }, m, Look::Lit, { 1.0f, 0.82f, 0.35f }, 0.9f);
        Sheet(g, {}, { 13, 0, 0 }, { 0, 13, 0 });
        f.Part("Halo", {}, g, Look::Glow, { 1.0f, 0.85f, 0.45f }, 0.5f);
        bad += f.Save(out);
    }
    {
        File f("heart");
        Mesh m;
        std::vector<Vector3> p;
        for (int i = 0; i < 40; ++i) {
            const float a = 2 * kPi * i / 40, x = 16 * std::pow(std::sin(a), 3.0f), z = 13 * std::cos(a) - 5 * std::cos(2 * a) - 2 * std::cos(3 * a) - std::cos(4 * a);
            p.push_back({ x * 0.36f, 0, z * 0.36f });
        }
        for (std::size_t i = 0; i < p.size(); ++i) {
            const auto a = p[i], b = p[(i + 1) % p.size()];
            const Vector3 fa = a * 0.72f, fb = b * 0.72f;
            for (const float s : { 1.0f, -1.0f }) {
                const Vector3 y1{ 0, s * 1.3f, 0 }, y2{ 0, s * 2.4f, 0 }, mid{ 0, s * 2.9f, 0.6f };
                if (s > 0) m.Quad(a, a + y1, b + y1, b, Red), m.Quad(a + y1, fa + y2, fb + y2, b + y1, Red), m.Flat(fa + y2, mid, fb + y2, Red);
                else m.Quad(a, b, b + y1, a + y1, Red), m.Quad(a + y1, b + y1, fb + y2, fa + y2, Red), m.Flat(fa + y2, fb + y2, mid, Red);
            }
        }
        f.Part("Heart", { 0, 0, 27.0f }, m, Look::Lit, { 0.9f, 0.12f, 0.2f }, 0.35f);
        bad += f.Save(out);
    }
    {
        File f("cloud");
        Mesh m;   // soft puffs, as the smoke's
        for (const auto& b : { std::array<float, 4>{ 0, 0, 0, 15 }, { 9, 1, -1, 12 }, { -10, -1, -1.5f, 12 }, { 17, 0, -3, 8 }, { -18, 1, -3, 9 }, { 3, 6, -1, 12 }, { -4, -6, -1, 12 } }) {
            for (int k = 0; k < 2; ++k) {
                const float a = kPi * k / 2 + b[0] * 0.13f;
                Sheet(m, { b[0], b[1], b[2] }, { std::cos(a) * b[3], std::sin(a) * b[3], 0 }, { 0, 0, b[3] * 0.72f });
            }
            Sheet(m, { b[0], b[1], b[2] }, { b[3], 0, 0 }, { 0, b[3] * 0.8f, 0 });
        }
        f.Part("Cloud", { 0, 0, 42 }, m, Look::Soft);
        for (int k = 0; k < 24; ++k) {
            Mesh d;
            Tube(d, { { 0, 0, 0 }, { 0, 0, 4.2f } }, { 0.16f, 0.05f }, Rain, 4);
            f.Part("Drop" + std::to_string(k), { std::sin(k * 2.4f) * 13, std::cos(k * 1.7f) * 8, 34 }, d, Look::Lit, { 0.45f, 0.6f, 0.8f }, 0.5f);
        }
        Mesh z;
        const std::array<Vector3, 6> bolt{ { { 1, 0, 0 }, { -2.5f, 0, -9 }, { 1.0f, 0, -10 }, { -2.0f, 1, -20 }, { 0.8f, 0, -21 }, { -0.5f, 0, -31 } } };
        for (std::size_t i = 0; i + 1 < bolt.size(); ++i) Tube(z, { bolt[i], bolt[i + 1] }, { 0.8f - i * 0.12f, 0.7f - i * 0.12f }, Card, 5);
        f.Part("Bolt", { 0, 0, 38 }, z, Look::Lit, { 0.8f, 0.9f, 1.0f }, 3.0f);
        bad += f.Save(out);
    }
    {
        File f("dunce");
        Mesh m;
        const int segs = 24;
        const Vector3 tip{ 0.5f, -3.0f, 27 };
        for (int j = 0; j < segs; ++j) {
            const float a = 2 * kPi * j / segs, b = 2 * kPi * (j + 1) / segs;
            const Vector3 p{ std::cos(a) * 8, std::sin(a) * 8.6f, 0 }, q{ std::cos(b) * 8, std::sin(b) * 8.6f, 0 };
            m.Tri(p, q, tip, Norm({ p.x, p.y, 2.5f }), Norm({ q.x, q.y, 2.5f }), Norm({ p.x + q.x, p.y + q.y, 5 }), Mesh::At(Cream));
        }
        Ring(m, { 0, 0, 0 }, 8.1f, 0.55f, Navy, 48, 10);
        // the D, on the slope in front
        const auto on = [&](float x, float z) { const float k = 1 - z / 27; return Vector3{ x + 0.5f * z / 27, std::sqrt(std::max(0.0f, 1 - (x / (8 * k)) * (x / (8 * k)))) * 8.6f * k - 3.0f * z / 27 + 0.25f, z }; };
        Tube(m, { on(1.7f, 5), on(1.7f, 8), on(1.7f, 11.5f) }, { 0.55f, 0.55f, 0.55f }, Navy, 6);
        Tube(m, { on(1.7f, 5), on(-0.6f, 5.6f), on(-1.9f, 8.2f), on(-0.6f, 10.9f), on(1.7f, 11.5f) }, { 0.55f, 0.55f, 0.55f, 0.55f, 0.55f }, Navy, 6);
        f.Part("Dunce", { 0, 0.4f, 8.2f }, m);
        bad += f.Save(out);
    }
    for (const auto& [name, c, petals] : { std::tuple<const char*, Vector3, bool>{ "aura_purple", { 0.55f, 0.25f, 1.0f }, false }, { "aura_pink", { 1.0f, 0.42f, 0.66f }, true }, { "aura_green", { 0.45f, 0.95f, 0.25f }, false } }) {
        File f(name);
        for (int k = 0; k < 3; ++k) {
            Mesh m;
            const float a = kPi * k / 3;
            Sheet(m, { 0, 0, 66 }, { std::cos(a) * 58, std::sin(a) * 58, 0 }, { 0, 0, 86 });
            f.Part("Aura", {}, m, Look::Glow, c, 0.42f);
        }
        for (int k = 0; petals && k < 12; ++k) {
            Mesh m;
            m.Quad({ -1.1f, 0, 0 }, { 0, -1.5f, 0.3f }, { 1.1f, 0, 0 }, { 0, 1.5f, 0.3f }, Pink);
            f.Part("Petal" + std::to_string(k), { std::sin(k * 2.1f) * 30, std::cos(k * 1.3f) * 30, 60 }, m, Look::Lit, { 1.0f, 0.5f, 0.7f }, 0.4f);
        }
        bad += f.Save(out);
    }
    if (g_preview.is_open()) g_preview << "\n]\n";
    return bad ? 1 : 0;
}
