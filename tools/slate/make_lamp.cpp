// The device's lamp (Oculory 2.0.5): a small glowing dot with a soft halo, shown on the slate (or on the back of
// EnaPoser's phone) while the device's light is on, so the light has a source you can see. Built with nifly
// (github.com/ousnius/nifly, GPL-3.0) like make_slate.cpp; nothing of it is shipped, only the .nif this writes.
//
// Axes: the lamp faces +Z, centred at the origin, in the slate's units (the slate is 12 wide): Oculory puts it on the
// slate's top edge and turns it round for the back.
//
// Build: g++ -std=c++20 -I nifly/include -I nifly/external make_lamp.cpp nifly/build/src/libnifly.a -o make_lamp
// Run:   ./make_lamp dist/meshes/Oculory/devicelamp.nif

#include "NifFile.hpp"

#include <cmath>
#include <iostream>

using namespace nifly;

namespace
{
    struct Mesh
    {
        std::vector<Vector3> v, n;
        std::vector<Vector2> uv;
        std::vector<Triangle> t;
    };

    // A flat disc facing +Z at height a_z: a fan from its middle, the texture spread over it.
    Mesh Disc(float a_r, float a_z, int a_steps)
    {
        Mesh m;
        m.v.push_back({ 0, 0, a_z });
        m.n.push_back({ 0, 0, 1 });
        m.uv.push_back({ 0.5f, 0.5f });
        for (int i = 0; i < a_steps; ++i) {
            const float a = static_cast<float>(i) / a_steps * 6.2831853f;
            m.v.push_back({ std::cos(a) * a_r, std::sin(a) * a_r, a_z });
            m.n.push_back({ 0, 0, 1 });
            m.uv.push_back({ 0.5f + std::cos(a) * 0.5f, 0.5f - std::sin(a) * 0.5f });
        }
        for (int i = 0; i < a_steps; ++i) {
            m.t.push_back(Triangle(0, static_cast<uint16_t>(1 + i), static_cast<uint16_t>(1 + (i + 1) % a_steps)));
        }
        return m;
    }

    BSLightingShaderProperty* Lighting(NifFile& a_nif, NiShape* a_shape)
    {
        return dynamic_cast<BSLightingShaderProperty*>(a_nif.GetShader(a_shape));
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: make_lamp OUT.nif\n";
        return 2;
    }
    NifFile nif;
    nif.Create(NiVersion::getSSE());
    nif.GetRootNode()->name.get() = "OculoryLamp";

    // ---- the dot: a warm white that glows by itself (the scene's light does not reach it: black underneath)
    Mesh dot = Disc(0.38f, 0.0f, 16);
    auto* dotShape = nif.CreateShapeFromData("LampDot", &dot.v, &dot.t, &dot.uv, &dot.n);
    std::string off = "textures\\Oculory\\slate\\slate_screen_off.dds", nrm = "textures\\Oculory\\slate\\slate_screen_n.dds",
                dotGlow = "textures\\Oculory\\slate\\lamp_dot_g.dds";
    nif.SetTextureSlot(dotShape, off, 0);
    nif.SetTextureSlot(dotShape, nrm, 1);
    nif.SetTextureSlot(dotShape, dotGlow, 2);
    if (auto* sh = Lighting(nif, dotShape)) {
        sh->SetShaderType(BSLSP_GLOWMAP);
        sh->shaderFlags1 = SLSF1_OWN_EMIT | SLSF1_ZBUFFER_TEST;
        sh->shaderFlags2 = SLSF2_ZBUFFER_WRITE | SLSF2_DOUBLE_SIDED | SLSF2_GLOW_MAP;
        sh->emissiveColor = Vector3(1.0f, 0.93f, 0.8f);
        sh->emissiveMultiple = 3.0f;
        sh->specularStrength = 0.0f;
    }

    // ---- the halo: a soft round glow round the dot, added to what is behind it, never hiding anything
    Mesh halo = Disc(1.9f, 0.03f, 24);
    auto* haloShape = nif.CreateShapeFromData("LampHalo", &halo.v, &halo.t, &halo.uv, &halo.n);
    std::string haloD = "textures\\Oculory\\slate\\lamp_halo_d.dds", haloG = "textures\\Oculory\\slate\\lamp_halo_g.dds";
    nif.SetTextureSlot(haloShape, haloD, 0);
    nif.SetTextureSlot(haloShape, nrm, 1);
    nif.SetTextureSlot(haloShape, haloG, 2);
    if (auto* sh = Lighting(nif, haloShape)) {
        sh->SetShaderType(BSLSP_GLOWMAP);
        sh->shaderFlags1 = SLSF1_OWN_EMIT | SLSF1_ZBUFFER_TEST;
        sh->shaderFlags2 = SLSF2_DOUBLE_SIDED | SLSF2_GLOW_MAP;   // no depth write: it never hides what is behind it
        sh->emissiveColor = Vector3(1.0f, 0.9f, 0.72f);
        sh->emissiveMultiple = 1.2f;
        sh->specularStrength = 0.0f;
    }
    auto alpha = std::make_unique<NiAlphaProperty>();
    alpha->flags = 0x000D;   // blending on: source alpha onto the screen as it is (added, a glow)
    alpha->threshold = 0;
    nif.AssignAlphaProperty(haloShape, std::move(alpha));

    nif.CalcTangentsForShape(dotShape);
    nif.CalcTangentsForShape(haloShape);
    if (nif.Save(argv[1]) != 0) {
        std::cerr << "could not write " << argv[1] << "\n";
        return 1;
    }
    std::cout << "wrote " << argv[1] << "\n";
    return 0;
}
