// The resonance slate's mesh (Oculory 1.14.0), made from scratch: a rounded bronze slab with chamfered edges and a
// glowing glass screen inset in its face. Built with nifly (github.com/ousnius/nifly, GPL-3.0), which is a build tool
// here: nothing of it is shipped, only the .nif this writes.
//
// 2.1.3: a phone's proportions (8 x 16.6; it was 12 x 17, wider than the phones it stands in for, so it went through the
// fingers round it). The screen fills the face to a thin, even border and follows the body's corners. The front camera
// and its light sit in a dark island at the top of the screen; the rear camera's two lenses, its light and a sensor in
// a raised island on the back. The bronze is polished metal (an environment map: reflections). The lights' lit faces
// ("...Lit") are hidden until Oculory lights one.
//
// Axes: width along X, height along Y, the screen faces +Z, the centre at the origin. Oculory scales and turns the
// slate when it puts it in a hand, so only the proportions matter.
//
// Build: g++ -std=c++20 -I nifly/include -I nifly/external make_slate.cpp nifly/build/src/libnifly.a -o make_slate
// Run:   ./make_slate dist/meshes/Oculory/resonanceslate.nif

#include "NifFile.hpp"

#include <cmath>
#include <iostream>

using namespace nifly;

namespace
{
    constexpr float kW = 8.0f, kH = 16.6f, kT = 0.9f, kR = 1.3f, kChamfer = 0.22f;
    constexpr float kBezel = 0.36f;   // the screen's border, the same all round
    // the front camera's island in the screen, the rear camera's on the back (Slate.cpp puts its light and lamp there)
    constexpr float kPillY = kH / 2 - kBezel - 0.62f, kPillHalfW = 1.05f, kPillHalfH = 0.31f;
    constexpr float kFrontLensX = -0.42f, kFrontFlashX = 0.45f;
    constexpr float kIslX = kW / 2 - 0.35f - 1.45f, kIslY = kH / 2 - 0.35f - 1.85f, kIslHalfW = 1.45f, kIslHalfH = 1.85f, kIslR = 0.85f;
    constexpr float kLensX = kIslX - 0.5f, kLensY1 = kIslY + 0.85f, kLensY2 = kIslY - 0.85f, kRearFlashX = kIslX + 0.8f;
    constexpr int kCornerSteps = 6;

    // A rounded rectangle's outline, counter-clockwise seen from +Z, with each point's outward direction.
    struct Ring
    {
        std::vector<Vector2> p, out;
        std::vector<float> along;   // 0..1 around the outline
    };
    Ring Outline(float a_halfW, float a_halfH, float a_r, float a_bottomExtra = 0.0f)
    {
        Ring ring;
        const float cx[4] = { a_halfW - a_r, -a_halfW + a_r, -a_halfW + a_r, a_halfW - a_r };
        const float cy[4] = { a_halfH - a_r, a_halfH - a_r, -a_halfH + a_r + a_bottomExtra, -a_halfH + a_r + a_bottomExtra };
        for (int c = 0; c < 4; ++c) {
            for (int s = 0; s <= kCornerSteps; ++s) {
                const float a = (static_cast<float>(c) + static_cast<float>(s) / kCornerSteps) * 3.14159265f / 2.0f;
                ring.out.push_back({ std::cos(a), std::sin(a) });
                ring.p.push_back({ cx[c] + std::cos(a) * a_r, cy[c] + std::sin(a) * a_r });
            }
        }
        float total = 0.0f;
        ring.along.push_back(0.0f);
        for (std::size_t i = 1; i < ring.p.size(); ++i) {
            const float dx = ring.p[i].u - ring.p[i - 1].u, dy = ring.p[i].v - ring.p[i - 1].v;
            total += std::sqrt(dx * dx + dy * dy);
            ring.along.push_back(total);
        }
        const float dx = ring.p.front().u - ring.p.back().u, dy = ring.p.front().v - ring.p.back().v;
        total += std::sqrt(dx * dx + dy * dy);
        for (auto& a : ring.along) a /= total;
        return ring;
    }

    Ring OutlineAt(float a_cx, float a_cy, float a_halfW, float a_halfH, float a_r)
    {
        Ring ring = Outline(a_halfW, a_halfH, a_r);
        for (auto& p : ring.p) p.u += a_cx, p.v += a_cy;
        return ring;
    }

    struct Mesh
    {
        std::vector<Vector3> v, n;
        std::vector<Vector2> uv;
        std::vector<Triangle> t;
        uint16_t Add(Vector3 a_p, Vector3 a_n, Vector2 a_uv)
        {
            v.push_back(a_p);
            n.push_back(a_n);
            uv.push_back(a_uv);
            return static_cast<uint16_t>(v.size() - 1);
        }
    };

    Vector3 Norm(Vector3 a)
    {
        const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
        return l > 0 ? Vector3(a.x / l, a.y / l, a.z / l) : Vector3(0, 0, 1);
    }

    // A flat cap over a ring (a fan from its middle); a_up: facing +Z (front) or -Z (back).
    void Cap(Mesh& m, const Ring& a_ring, float a_z, bool a_up)
    {
        const Vector3 nrm(0, 0, a_up ? 1.0f : -1.0f);
        const auto uvOf = [&](float x, float y) { return Vector2(x / kW + 0.5f, 0.5f - y / kH); };
        const uint16_t c = m.Add({ 0, 0, a_z }, nrm, uvOf(0, 0));
        const uint16_t first = static_cast<uint16_t>(m.v.size());
        for (const auto& p : a_ring.p) m.Add({ p.u, p.v, a_z }, nrm, uvOf(p.u, a_up ? p.v : -p.v));
        const auto n = static_cast<uint16_t>(a_ring.p.size());
        for (uint16_t i = 0; i < n; ++i) {
            const uint16_t a = first + i, b = first + static_cast<uint16_t>((i + 1) % n);
            if (a_up) m.t.push_back(Triangle(c, a, b));
            else m.t.push_back(Triangle(c, b, a));
        }
    }

    // A band between two rings (same point count): the side wall or a chamfer.
    void Band(Mesh& m, const Ring& a_lo, float a_zLo, const Ring& a_hi, float a_zHi, float a_tilt)
    {
        const auto n = a_lo.p.size();
        const uint16_t first = static_cast<uint16_t>(m.v.size());
        for (std::size_t i = 0; i <= n; ++i) {   // the seam repeated for its own texture coordinates
            const auto k = i % n;
            const float u = (i == n ? 1.0f : a_lo.along[k]) * 6.0f;
            const Vector3 nrm = Norm({ a_lo.out[k].u, a_lo.out[k].v, a_tilt });
            m.Add({ a_lo.p[k].u, a_lo.p[k].v, a_zLo }, nrm, { u, 0.045f });
            m.Add({ a_hi.p[k].u, a_hi.p[k].v, a_zHi }, nrm, { u, 0.008f });
        }
        for (std::size_t i = 0; i < n; ++i) {
            const auto a = static_cast<uint16_t>(first + i * 2), b = static_cast<uint16_t>(a + 1), c = static_cast<uint16_t>(a + 2), d = static_cast<uint16_t>(a + 3);
            m.t.push_back(Triangle(a, c, b));
            m.t.push_back(Triangle(b, c, d));
        }
    }

    // A flat disc (a fan), its texture's circle on it; a_front: facing +Z, else -Z (seen from behind, not mirrored).
    void Disc(Mesh& m, float a_cx, float a_cy, float a_r, float a_z, bool a_front, int a_steps = 24)
    {
        const Vector3 nrm(0, 0, a_front ? 1.0f : -1.0f);
        const uint16_t c = m.Add({ a_cx, a_cy, a_z }, nrm, { 0.5f, 0.5f });
        const uint16_t first = static_cast<uint16_t>(m.v.size());
        for (int i = 0; i < a_steps; ++i) {
            const float a = static_cast<float>(i) / a_steps * 6.2831853f;
            const float x = std::cos(a), y = std::sin(a);
            m.Add({ a_cx + x * a_r, a_cy + y * a_r, a_z }, nrm, { 0.5f + (a_front ? x : -x) * 0.5f, 0.5f - y * 0.5f });
        }
        for (int i = 0; i < a_steps; ++i) {
            const uint16_t a = first + static_cast<uint16_t>(i), b = first + static_cast<uint16_t>((i + 1) % a_steps);
            if (a_front) m.t.push_back(Triangle(c, a, b));
            else m.t.push_back(Triangle(c, b, a));
        }
    }

    // A short round wall from z0 to z1 (a lens's housing standing out of the back), on the bronze's plain edge rows.
    void Tube(Mesh& m, float a_cx, float a_cy, float a_r, float a_z0, float a_z1, int a_steps = 24)
    {
        const uint16_t first = static_cast<uint16_t>(m.v.size());
        for (int i = 0; i <= a_steps; ++i) {
            const float a = static_cast<float>(i) / a_steps * 6.2831853f;
            const Vector3 nrm(std::cos(a), std::sin(a), 0.0f);
            const float u = static_cast<float>(i) / a_steps;
            m.Add({ a_cx + nrm.x * a_r, a_cy + nrm.y * a_r, a_z0 }, nrm, { u, 0.045f });
            m.Add({ a_cx + nrm.x * a_r, a_cy + nrm.y * a_r, a_z1 }, nrm, { u, 0.008f });
        }
        for (int i = 0; i < a_steps; ++i) {
            const auto a = static_cast<uint16_t>(first + i * 2), b = static_cast<uint16_t>(a + 1), c = static_cast<uint16_t>(a + 2), d = static_cast<uint16_t>(a + 3);
            if (a_z1 < a_z0) {   // standing out of the back: the outside faces away from the axis
                m.t.push_back(Triangle(a, b, c));
                m.t.push_back(Triangle(b, d, c));
            } else {
                m.t.push_back(Triangle(a, c, b));
                m.t.push_back(Triangle(b, c, d));
            }
        }
    }

    // A flat face over a ring round (cx, cy), its texture over the ring's box; a_front: facing +Z, else -Z (not mirrored).
    void Fan(Mesh& m, const Ring& a_ring, float a_cx, float a_cy, float a_halfW, float a_halfH, float a_z, bool a_front)
    {
        const Vector3 nrm(0, 0, a_front ? 1.0f : -1.0f);
        const auto uvOf = [&](float x, float y) {
            const float u = (x - a_cx) / (2 * a_halfW);
            return Vector2(0.5f + (a_front ? u : -u), 0.5f - (y - a_cy) / (2 * a_halfH));
        };
        const uint16_t c = m.Add({ a_cx, a_cy, a_z }, nrm, uvOf(a_cx, a_cy));
        const uint16_t first = static_cast<uint16_t>(m.v.size());
        for (const auto& p : a_ring.p) m.Add({ p.u, p.v, a_z }, nrm, uvOf(p.u, p.v));
        const auto n = static_cast<uint16_t>(a_ring.p.size());
        for (uint16_t i = 0; i < n; ++i) {
            const uint16_t a = first + i, b = first + static_cast<uint16_t>((i + 1) % n);
            if (a_front) m.t.push_back(Triangle(c, a, b));
            else m.t.push_back(Triangle(c, b, a));
        }
    }

    // Polished metal (2.1.3): an environment map's reflections over the bronze, strongest on what is raised and worn
    // smooth (the mask), a warm specular on top.
    void Metal(NifFile& a_nif, NiShape* a_shape)
    {
        std::string d = "textures\\Oculory\\slate\\slate_d.dds", n = "textures\\Oculory\\slate\\slate_n.dds",
                    e = "textures\\Oculory\\slate\\slate_env_e.dds", m = "textures\\Oculory\\slate\\slate_m.dds";
        a_nif.SetTextureSlot(a_shape, d, 0);
        a_nif.SetTextureSlot(a_shape, n, 1);
        a_nif.SetTextureSlot(a_shape, e, 4);
        a_nif.SetTextureSlot(a_shape, m, 5);
        if (auto* sh = dynamic_cast<BSLightingShaderProperty*>(a_nif.GetShader(a_shape))) {
            sh->SetShaderType(BSLSP_ENVMAP);
            sh->shaderFlags1 = SLSF1_SPECULAR | SLSF1_RECEIVE_SHADOWS | SLSF1_CAST_SHADOWS | SLSF1_ZBUFFER_TEST | SLSF1_ENVIRONMENT_MAPPING;
            sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE | SLSF2_DOUBLE_SIDED;
            sh->environmentMapScale = 1.4f;
            sh->glossiness = 110.0f;
            sh->specularStrength = 3.0f;
            sh->specularColor = Vector3(1.0f, 0.8f, 0.55f);
        }
    }

    // Dark glass (the camera islands): black, glossy, a faint reflection.
    void SmokedGlass(NifFile& a_nif, NiShape* a_shape)
    {
        std::string d = "textures\\Oculory\\slate\\slate_island_d.dds", n = "textures\\Oculory\\slate\\slate_screen_n.dds",
                    e = "textures\\Oculory\\slate\\slate_env_e.dds", m = "textures\\Oculory\\slate\\slate_island_m.dds";
        a_nif.SetTextureSlot(a_shape, d, 0);
        a_nif.SetTextureSlot(a_shape, n, 1);
        a_nif.SetTextureSlot(a_shape, e, 4);
        a_nif.SetTextureSlot(a_shape, m, 5);
        if (auto* sh = dynamic_cast<BSLightingShaderProperty*>(a_nif.GetShader(a_shape))) {
            sh->SetShaderType(BSLSP_ENVMAP);
            sh->shaderFlags1 = SLSF1_SPECULAR | SLSF1_RECEIVE_SHADOWS | SLSF1_ZBUFFER_TEST | SLSF1_ENVIRONMENT_MAPPING;
            sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE;
            sh->environmentMapScale = 1.0f;
            sh->glossiness = 300.0f;
            sh->specularStrength = 2.0f;
        }
    }

    BSLightingShaderProperty* Lighting(NifFile& a_nif, NiShape* a_shape)
    {
        return dynamic_cast<BSLightingShaderProperty*>(a_nif.GetShader(a_shape));
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: make_slate OUT.nif\n";
        return 2;
    }
    NifFile nif;
    nif.Create(NiVersion::getSSE());
    auto* root = nif.GetRootNode();
    root->name.get() = "OculorySlate";

    // ---- the bronze body
    const Ring outer = Outline(kW / 2, kH / 2, kR);
    const Ring inner = Outline(kW / 2 - kChamfer, kH / 2 - kChamfer, kR - kChamfer);
    Mesh body;
    Cap(body, inner, kT / 2, true);
    Band(body, outer, kT / 2 - kChamfer, inner, kT / 2, 1.0f);              // front chamfer
    Band(body, outer, -kT / 2 + kChamfer, outer, kT / 2 - kChamfer, 0.0f);   // side wall
    Band(body, inner, -kT / 2, outer, -kT / 2 + kChamfer, -1.0f);           // back chamfer
    Cap(body, inner, -kT / 2, false);
    auto* bodyShape = nif.CreateShapeFromData("SlateBody", &body.v, &body.t, &body.uv, &body.n);
    Metal(nif, bodyShape);

    // ---- the screen: glass over the face to an even border, its corners round the body's (the same centres)
    const float gw = kW / 2 - kBezel, gh = kH / 2 - kBezel;
    const Ring glassRing = Outline(gw, gh, kR - kBezel);
    Mesh glass;
    const float zGlass = kT / 2 + 0.02f;
    Fan(glass, glassRing, 0.0f, 0.0f, gw, gh, zGlass, true);
    auto* glassShape = nif.CreateShapeFromData("SlateScreen", &glass.v, &glass.t, &glass.uv, &glass.n);
    std::string sd = "textures\\Oculory\\slate\\slate_screen_d.dds", sn = "textures\\Oculory\\slate\\slate_screen_n.dds",
                sg = "textures\\Oculory\\slate\\slate_screen_g.dds";
    nif.SetTextureSlot(glassShape, sd, 0);
    nif.SetTextureSlot(glassShape, sn, 1);
    nif.SetTextureSlot(glassShape, sg, 2);
    if (auto* sh = Lighting(nif, glassShape)) {
        sh->SetShaderType(BSLSP_GLOWMAP);
        sh->shaderFlags1 = SLSF1_SPECULAR | SLSF1_OWN_EMIT | SLSF1_ZBUFFER_TEST;
        sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE | SLSF2_DOUBLE_SIDED | SLSF2_GLOW_MAP;
        sh->emissiveColor = Vector3(0.55f, 0.9f, 1.0f);
        sh->emissiveMultiple = 1.8f;
        sh->glossiness = 200.0f;
        sh->specularStrength = 2.0f;
    }

    // ---- the camera islands: a dark pill in the top of the screen (front), a raised plate on the back (rear)
    const float zPill = zGlass + 0.006f, zBack = -kT / 2, zIsl = zBack - 0.2f, zRing = zIsl - 0.07f;
    Mesh islands, islandSides;
    Fan(islands, OutlineAt(0.0f, kPillY, kPillHalfW, kPillHalfH, kPillHalfH), 0.0f, kPillY, kPillHalfW, kPillHalfH, zPill, true);
    const Ring isl = OutlineAt(kIslX, kIslY, kIslHalfW, kIslHalfH, kIslR);
    Fan(islands, isl, kIslX, kIslY, kIslHalfW, kIslHalfH, zIsl, false);
    Band(islandSides, isl, zIsl, isl, zBack, 0.0f);
    Tube(islandSides, kLensX, kLensY1, 0.68f, zIsl, zRing);   // the lenses' metal rings
    Tube(islandSides, kLensX, kLensY2, 0.68f, zIsl, zRing);

    Mesh lenses, flash, flashLitFront, flashLitRear;
    Disc(lenses, kFrontLensX, kPillY, 0.19f, zPill + 0.003f, true);
    Disc(lenses, kLensX, kLensY1, 0.68f, zRing, false);
    Disc(lenses, kLensX, kLensY2, 0.68f, zRing, false);
    Disc(lenses, kRearFlashX, kLensY2, 0.13f, zIsl - 0.004f, false, 16);   // a sensor beside them
    Disc(flash, kFrontFlashX, kPillY, 0.12f, zPill + 0.003f, true, 16);
    Disc(flash, kRearFlashX, kLensY1, 0.27f, zIsl - 0.004f, false, 16);
    Disc(flashLitFront, kFrontFlashX, kPillY, 0.12f, zPill + 0.006f, true, 16);
    Disc(flashLitRear, kRearFlashX, kLensY1, 0.27f, zIsl - 0.008f, false, 16);

    auto* islandShape = nif.CreateShapeFromData("SlateCameraIsland", &islands.v, &islands.t, &islands.uv, &islands.n);
    SmokedGlass(nif, islandShape);
    auto* sidesShape = nif.CreateShapeFromData("SlateCameraHousing", &islandSides.v, &islandSides.t, &islandSides.uv, &islandSides.n);
    Metal(nif, sidesShape);

    auto* lensShape = nif.CreateShapeFromData("SlateLens", &lenses.v, &lenses.t, &lenses.uv, &lenses.n);
    std::string ld = "textures\\Oculory\\slate\\slate_lens_d.dds";
    nif.SetTextureSlot(lensShape, ld, 0);
    nif.SetTextureSlot(lensShape, sn, 1);
    if (auto* sh = Lighting(nif, lensShape)) {
        sh->shaderFlags1 = SLSF1_SPECULAR | SLSF1_ZBUFFER_TEST;
        sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE;
        sh->glossiness = 300.0f;
        sh->specularStrength = 3.0f;
    }
    auto* flashShape = nif.CreateShapeFromData("SlateFlash", &flash.v, &flash.t, &flash.uv, &flash.n);
    std::string fd = "textures\\Oculory\\slate\\slate_flash_d.dds", fg = "textures\\Oculory\\slate\\slate_flash_g.dds";
    nif.SetTextureSlot(flashShape, fd, 0);
    nif.SetTextureSlot(flashShape, sn, 1);
    if (auto* sh = Lighting(nif, flashShape)) {
        sh->shaderFlags1 = SLSF1_SPECULAR | SLSF1_ZBUFFER_TEST;
        sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE;
        sh->glossiness = 120.0f;
        sh->specularStrength = 1.5f;
    }
    std::vector<NiShape*> lit;
    for (auto* m : { &flashLitFront, &flashLitRear }) {
        auto* shape = nif.CreateShapeFromData(m == &flashLitFront ? "SlateFlashFrontLit" : "SlateFlashRearLit", &m->v, &m->t, &m->uv, &m->n);
        nif.SetTextureSlot(shape, fd, 0);
        nif.SetTextureSlot(shape, sn, 1);
        nif.SetTextureSlot(shape, fg, 2);
        if (auto* sh = Lighting(nif, shape)) {
            sh->SetShaderType(BSLSP_GLOWMAP);
            sh->shaderFlags1 = SLSF1_OWN_EMIT | SLSF1_ZBUFFER_TEST;
            sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE | SLSF2_GLOW_MAP;
            sh->emissiveColor = Vector3(1.0f, 0.93f, 0.8f);
            sh->emissiveMultiple = 6.0f;
        }
        shape->flags |= 1;   // hidden until Oculory lights it
        lit.push_back(shape);
    }

    for (auto* shape : { bodyShape, glassShape, islandShape, sidesShape, lensShape, flashShape }) nif.CalcTangentsForShape(shape);
    for (auto* shape : lit) nif.CalcTangentsForShape(shape);

    if (nif.Save(argv[1]) != 0) {
        std::cerr << "could not write " << argv[1] << "\n";
        return 1;
    }
    std::cout << "wrote " << argv[1] << ": body " << body.v.size() << " verts / " << body.t.size() << " tris, screen " << glass.v.size() << " verts\n";
    return 0;
}
