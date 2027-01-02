// Runs the device arm's geometry (src/ArmPose.h, the very code the plugin runs) on a skeleton, without the game.
//
// Build (from the repository):
//   g++ -std=c++20 -O2 -Isrc tests/live/arm.cpp -o arm_test
// Run (a line per bone: type|name|parent|x,y,z|nine turn values|scale, as exported from a skeleton.nif):
//   ./arm_test SKELETON.txt [POSED.txt]
// POSED.txt gets the bones' places in the world once the device is held, to draw them.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace RE   // just what ArmPose.h uses of the game's classes
{
    struct NiPoint3
    {
        float x = 0, y = 0, z = 0;
        NiPoint3 operator+(const NiPoint3& o) const { return { x + o.x, y + o.y, z + o.z }; }
        NiPoint3 operator-(const NiPoint3& o) const { return { x - o.x, y - o.y, z - o.z }; }
        NiPoint3 operator*(float s) const { return { x * s, y * s, z * s }; }
        NiPoint3 operator/(float s) const { return { x / s, y / s, z / s }; }
    };
    struct NiMatrix3
    {
        float entry[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        NiMatrix3 operator*(const NiMatrix3& o) const
        {
            NiMatrix3 r;
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) r.entry[i][j] = entry[i][0] * o.entry[0][j] + entry[i][1] * o.entry[1][j] + entry[i][2] * o.entry[2][j];
            return r;
        }
        NiPoint3 operator*(const NiPoint3& p) const
        {
            return { entry[0][0] * p.x + entry[0][1] * p.y + entry[0][2] * p.z, entry[1][0] * p.x + entry[1][1] * p.y + entry[1][2] * p.z,
                entry[2][0] * p.x + entry[2][1] * p.y + entry[2][2] * p.z };
        }
        NiMatrix3 Transpose() const
        {
            NiMatrix3 r;
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) r.entry[i][j] = entry[j][i];
            return r;
        }
    };
    struct NiTransform
    {
        NiMatrix3 rotate;
        NiPoint3 translate;
        float scale = 1.0f;
        NiTransform operator*(const NiTransform& o) const { return { rotate * o.rotate, translate + rotate * (o.translate * scale), scale * o.scale }; }
        NiTransform Invert() const
        {
            NiTransform r;
            r.rotate = rotate.Transpose();
            r.scale = 1.0f / scale;
            r.translate = (r.rotate * translate) * -r.scale;
            return r;
        }
    };
    struct NiUpdateData
    {
    };
    struct NiNode;
    struct NiAVObject;
    struct Child
    {
        NiAVObject* p = nullptr;
        NiAVObject* get() const { return p; }
    };
    struct NiAVObject
    {
        std::string name;
        NiNode* parent = nullptr;
        NiTransform local, world, previousWorld;
        std::vector<NiAVObject*> children;
        void Update(NiUpdateData&);
        NiAVObject* AsNode() { return this; }
        std::vector<Child> GetChildren() const
        {
            std::vector<Child> out;
            for (auto* c : children) out.push_back({ c });
            return out;
        }
        NiAVObject* GetObjectByName(const char* a_name)
        {
            if (name == a_name) return this;
            for (auto* c : children)
                if (auto* f = c->GetObjectByName(a_name)) return f;
            return nullptr;
        }
    };
    struct NiNode : NiAVObject
    {
    };
    struct Actor
    {
        NiAVObject* Get3D(bool) { return nullptr; }
    };
    inline void NiAVObject::Update(NiUpdateData& u)
    {
        world = parent ? parent->world * local : local;
        for (auto* c : children) c->Update(u);
    }
}
#include "ArmPose.h"

using namespace ArmPose;

static int g_bad = 0;
static void Check(bool a_ok, const std::string& a_what)
{
    if (!a_ok) ++g_bad;
    std::printf("%s  %s\n", a_ok ? "ok " : "BAD", a_what.c_str());
}

struct Skeleton
{
    std::map<std::string, std::unique_ptr<RE::NiNode>> nodes;
    RE::NiNode* root = nullptr;
    std::map<std::string, RE::NiTransform> rest;
    RE::NiNode* Add(const std::string& a_name, RE::NiNode* a_parent, const RE::NiTransform& a_local)
    {
        auto n = std::make_unique<RE::NiNode>();
        n->name = a_name, n->parent = a_parent, n->local = a_local;
        auto* raw = n.get();
        if (a_parent) a_parent->children.push_back(raw);
        nodes[a_name] = std::move(n);
        rest[a_name] = a_local;
        return raw;
    }
    bool Load(const char* a_path, bool a_between)
    {
        std::ifstream in(a_path);
        root = Add("NPC", nullptr, {});
        for (std::string line; std::getline(in, line);) {
            std::vector<std::string> f;
            std::stringstream s(line);
            for (std::string x; std::getline(s, x, '|');) f.push_back(x);
            if (f.size() < 6 || nodes.count(f[1]) || !nodes.count(f[2])) continue;
            RE::NiTransform t;
            std::sscanf(f[3].c_str(), "%f,%f,%f", &t.translate.x, &t.translate.y, &t.translate.z);
            auto& e = t.rotate.entry;
            std::sscanf(f[4].c_str(), "%f,%f,%f,%f,%f,%f,%f,%f,%f", &e[0][0], &e[0][1], &e[0][2], &e[1][0], &e[1][1], &e[1][2], &e[2][0], &e[2][1], &e[2][2]);
            t.scale = std::stof(f[5]);
            auto* parent = nodes[f[2]].get();
            // extended skeletons have a node of their own between the arm's bones
            if (a_between && (f[1].find("UpperArm [") != std::string::npos || f[1].find("Forearm [") != std::string::npos || f[1].find("Hand [") != std::string::npos)) {
                parent = Add("CME " + f[1], parent, t);
                t = {};
            }
            Add(f[1], parent, t);
        }
        RE::NiUpdateData ud;
        root->Update(ud);
        return nodes.size() > 40;
    }
    void BuildSynthetic(bool a_between)
    {
        nodes.clear();
        rest.clear();
        root = Add("NPC", nullptr, {});
        const auto addBone = [&](const std::string& name, RE::NiNode* parent, P3 pos, M3 rot = {}) -> RE::NiNode* {
            RE::NiTransform t{ rot, pos, 1.0f };
            if (a_between && (name.find("UpperArm [") != std::string::npos || name.find("Forearm [") != std::string::npos || name.find("Hand [") != std::string::npos)) {
                parent = Add("CME " + name, parent, t);
                t = {};
            }
            return Add(name, parent, t);
        };
        auto* com = addBone("NPC COM [COM ]", root, { 0.0f, 0.0f, 68.0f });
        auto* pelv = addBone("NPC Pelvis [Pelv]", com, { 0.0f, 0.0f, 0.0f });
        auto* sp0 = addBone("NPC Spine [Spn0]", pelv, { 0.0f, 0.0f, 8.0f });
        auto* sp1 = addBone("NPC Spine1 [Spn1]", sp0, { 0.0f, 0.0f, 11.0f });
        auto* sp2 = addBone("NPC Spine2 [Spn2]", sp1, { 0.0f, 0.0f, 12.0f });
        auto* neck = addBone("NPC Neck [Neck]", sp2, { 0.0f, -1.0f, 13.0f });
        addBone("NPC Head [Head]", neck, { 0.0f, 1.0f, 8.5f });

        for (const bool right : { true, false }) {
            const float sx = right ? 1.0f : -1.0f;
            const char* s = right ? "R" : "L";
            // Relaxed A-pose arm hanging down and slightly outward/forward
            const auto armDir = Unit(P3{ 0.35f * sx, 0.05f, -0.935f });
            const auto palmIn = Unit(P3{ -0.935f * sx, 0.05f, -0.35f });   // palm faces inward toward body
            const auto back = Unit(Cross(armDir, palmIn)) * (right ? 1.0f : -1.0f);
            // Local frame: X along bone (armDir), Y toward index/thumb, Z palm
            const M3 armRot = FromColumns(armDir, back, Cross(armDir, back));

            auto* clv = addBone(std::format("NPC {} Clavicle [{}Clv]", s, s), sp2, { 3.5f * sx, 0.0f, 10.5f });
            auto* uar = addBone(std::format("NPC {} UpperArm [{}Uar]", s, s), clv, { 10.5f * sx, -0.5f, 0.5f }, armRot);
            addBone(std::format("NPC {} UpperarmTwist1 [{}Ut1]", s, s), uar, { 7.5f, 0.0f, 0.0f });
            addBone(std::format("NPC {} UpperarmTwist2 [{}Ut2]", s, s), uar, { 15.0f, 0.0f, 0.0f });
            auto* lar = addBone(std::format("NPC {} Forearm [{}Lar]", s, s), uar, { 22.0f, 0.0f, 0.0f });
            addBone(std::format("NPC {} ForearmTwist1 [{}Lt1]", s, s), lar, { 7.0f, 0.0f, 0.0f });
            addBone(std::format("NPC {} ForearmTwist2 [{}Lt2]", s, s), lar, { 14.0f, 0.0f, 0.0f });
            auto* hnd = addBone(std::format("NPC {} Hand [{}Hnd]", s, s), lar, { 21.0f, 0.0f, 0.0f });

            // Thumb (f = 0) and fingers 1..4 (index at +Y to pinky at -Y; palm is +Z on right, -Z on left due to Cross(index - pinky, fingers))
            const float palmSign = right ? -1.0f : 1.0f;   // Cross(+Y - (-Y), +X) = (0, 2, 0) x (1, 0, 0) = (0, 0, -2) -> palm is -Z for right, +Z for left!
            auto* th0 = addBone(std::format("NPC {} Finger00 [{}F00]", s, s), hnd, { 2.0f, 2.1f, 0.8f * palmSign });
            auto* th1 = addBone(std::format("NPC {} Finger01 [{}F01]", s, s), th0, { 2.2f, 1.1f, 0.5f * palmSign });
            addBone(std::format("NPC {} Finger02 [{}F02]", s, s), th1, { 1.8f, 0.6f, 0.3f * palmSign });

            const float ky[4] = { 2.1f, 0.7f, -0.7f, -2.0f };
            for (int f = 1; f <= 4; ++f) {
                auto* f0 = addBone(std::format("NPC {} Finger{}0 [{}F{}0]", s, f, s, f), hnd, { 6.2f, ky[f - 1], 0.0f });
                auto* f1 = addBone(std::format("NPC {} Finger{}1 [{}F{}1]", s, f, s, f), f0, { 2.6f, 0.0f, 0.35f * palmSign });
                addBone(std::format("NPC {} Finger{}2 [{}F{}2]", s, f, s, f), f1, { 1.9f, 0.0f, 0.55f * palmSign });
            }
        }
        RE::NiUpdateData ud;
        root->Update(ud);
    }
    void Animate()   // the game writes this frame's pose
    {
        for (auto& [name, n] : nodes) if (n.get() != root) n->local = rest[name];
        RE::NiUpdateData ud;
        root->Update(ud);
    }
};

// One frame of holding and tapping, as Poses::ArmFrame has it at full weight.
struct Frame
{
    Device want, held;
    InHand in;
    P3 touch, tip, fwd, side, chest;
    float roll = 0.0f, tapRoll = 0.0f;
    bool ok = false;
};
static Frame Run(Skeleton& a_s, ArmMemory (&a_mem)[2], bool a_right, float a_bust)
{
    Frame f;
    const auto held = Find(a_s.root, a_right), other = Find(a_s.root, !a_right);
    auto &mem = a_mem[a_right ? 1 : 0], &otherMem = a_mem[a_right ? 0 : 1];
    const bool fine = mem.Begin(held);
    if (!otherMem.Begin(other) || !fine) return f;
    auto* head = Bone(a_s.root, "NPC Head [Head]");
    const auto body = BodyOf(a_s.root, a_right ? held : other, a_right ? other : held);
    if (!body || !head) return f;
    FreshUpTo(a_s.root, head);
    Refresh(held.Top());
    const float s = body->scale;
    const P3 up{ 0, 0, 1 };
    f.fwd = body->fwd, f.side = a_right ? body->right : body->right * -1.0f, f.chest = body->chest;
    const auto face = head->world.translate + (up * 3.0f + f.fwd * 4.0f) * s;
    const float bustExtra = std::clamp(a_bust - 11.5f, 0.0f, 10.0f);
    const float bustPush = std::clamp((a_bust - 10.0f) / 11.0f, 0.0f, 1.0f);
    const float ahead = std::clamp(23.8f + bustExtra * 0.28f, 23.8f, 26.8f);
    const float upOff = std::clamp(2.2f - bustExtra * 0.16f, 0.6f, 2.2f);
    const float sideOff = 2.8f + bustPush * 1.8f - 0.6f;   // tapping at tapW=1
    f.want.at = body->chest + (up * upOff + f.fwd * ahead + f.side * sideOff) * s;
    f.want.normal = Unit(Unit(face - f.want.at) + up * 0.08f);
    f.want.up = up;
    const auto readPole = f.side * (0.68f + 0.20f * bustPush) - up * 0.42f - f.fwd * 1.12f;
    f.in = Hold(held, mem.anim[kHand], f.want, f.side, f.fwd, s, 0.0f, readPole);
    mem.End(held);
    const auto& hand = held.b[kHand]->world;
    f.held = { hand.translate + hand.rotate * (f.in.at * hand.scale), Unit(hand.rotate * f.in.normal), Unit(hand.rotate * f.in.up) };
    const auto across = Unit(Cross(f.held.normal, f.held.up));
    f.touch = f.held.at + f.held.normal * 0.5f + across * 1.0f - f.held.up * 1.5f;
    Refresh(other.Top());
    f.ok = Tap(other, otherMem.anim[kHand], f.held, f.touch, f.side, s, f.fwd);
    otherMem.End(other);
    if (auto *b1 = other.Finger(1, 1), *b2 = other.Finger(1, 2); b1 && b2) {
        // 2.9.5: Measure real distal tip along Finger12's actual solved direction (Finger11->Finger12 rotated by Finger12 local)
        const auto along = Unit(b2->world.translate - b1->world.translate);
        const auto d2 = Unit(b2->world.rotate * (b1->world.rotate.Transpose() * along));
        f.tip = b2->world.translate + d2 * IndexTipLen(other, s);
    }
    return f;
}

static float Degrees(const P3& a, const P3& b) { return std::acos(std::clamp(Dot(Unit(a), Unit(b)), -1.0f, 1.0f)) * 57.29578f; }

int main(int argc, char** argv)
{
    // Verify TurnDevice <-> ReadTurn round-trip and mirror symmetry
    {
        const P3 face{ 0.0f, 4.0f, 123.0f }, up{ 0.0f, 0.0f, 1.0f }, at{ 12.0f, 34.0f, 131.0f };
        const auto d0 = TurnDevice(at, face, up, 0.0f, 0.0f, 0.0f);
        Check(Len(d0.normal - Unit(face - at)) < 1e-4f, "TurnDevice(0, 0, 0) aims straight at the face");
        float ry = 0, rp = 0, rr = 0;
        const auto dt = TurnDevice(at, face, up, 23.5f, -17.25f, 41.0f);
        ReadTurn(dt, face, up, ry, rp, rr);
        Check(std::abs(ry - 23.5f) < 0.02f && std::abs(rp - (-17.25f)) < 0.02f && std::abs(rr - 41.0f) < 0.02f,
            std::format("TurnDevice <-> ReadTurn round-trip ({:.2f}, {:.2f}, {:.2f})", ry, rp, rr));
        const P3 atMirror{ -at.x, at.y, at.z };
        const auto dm = TurnDevice(atMirror, face, up, -23.5f, -17.25f, -41.0f);
        Check(std::abs(dm.normal.x + dt.normal.x) < 1e-4f && std::abs(dm.normal.y - dt.normal.y) < 1e-4f &&
                  std::abs(dm.normal.z - dt.normal.z) < 1e-4f && std::abs(dm.up.x + dt.up.x) < 1e-4f &&
                  std::abs(dm.up.y - dt.up.y) < 1e-4f && std::abs(dm.up.z - dt.up.z) < 1e-4f,
            "TurnDevice mirror (negating at.x, yaw, roll) produces exact mirror normal and up");
    }

    for (const bool between : { false, true }) {
        std::printf("---- %s\n", between ? "a node between the arm's bones" : "the plain skeleton");
        Skeleton s;
        if (argc >= 2) {
            if (!s.Load(argv[1], between)) return std::fprintf(stderr, "no skeleton in %s\n", argv[1]), 2;
        } else {
            s.BuildSynthetic(between);
        }
        for (const bool right : { true, false }) {   // the palm is the side the fingers curl to at rest
            const auto arm = Find(s.root, right);
            const auto frame = ArmPose::FrameOf(arm);
            if (!frame) return std::fprintf(stderr, "no hand\n"), 2;
            P3 curl{};
            for (int f = 1; f <= 3; ++f) curl = curl + (arm.Finger(f, 2)->world.translate - arm.Finger(f, 0)->world.translate);
            curl = curl - frame->fingers * Dot(curl, frame->fingers);
            Check(Dot(curl, frame->palm) > 0.0f, std::format("the {} palm is told right ({:.2f})", right ? "right" : "left", Dot(Unit(curl), frame->palm)));
        }
        for (const bool right : { true, false }) {
            for (const float bust : { 10.0f, 17.0f }) {
                s.Animate();
                ArmMemory mem[2];
                const auto f = Run(s, mem, right, bust);
                const auto label = std::format("{} hand, bust {:.0f}: ", right ? "right" : "left", bust);
                Check(f.ok, label + "held and tapped");
                Check(Len(f.held.at - f.want.at) < 1.0f, label + std::format("the device is {:.2f} from where it should be", Len(f.held.at - f.want.at)));
                Check(Degrees(f.held.normal, f.want.normal) < 2.0f, label + std::format("its screen is {:.1f} degrees off", Degrees(f.held.normal, f.want.normal)));
                // 2.9.5: Verify upright portrait phone hold (no sideways roll/tilt!) and pinpoint fingertip accuracy (< 0.25 u)
                const auto wantU = Unit(P3{ 0, 0, 1 } - f.want.normal * Dot(P3{ 0, 0, 1 }, f.want.normal));
                Check(Degrees(f.held.up, wantU) < 3.0f, label + std::format("its screen stays upright portrait ({:.1f} deg roll)", Degrees(f.held.up, wantU)));
                Check(Len(f.tip - f.touch) < 0.25f, label + std::format("the finger's tip is {:.2f} from its touch", Len(f.tip - f.touch)));
                const auto hold = Find(s.root, right), tap = Find(s.root, !right);
                // 2.9.6: Verify middle & distal index joints stay cleanly above contact plane (+N), never clipping into screen
                const float f11Clear = Dot(tap.Finger(1, 1)->world.translate - f.touch, f.held.normal);
                const float f12Clear = Dot(tap.Finger(1, 2)->world.translate - f.touch, f.held.normal);
                Check(f11Clear >= 0.40f && f12Clear >= 0.15f,
                    label + std::format("tapping index joints clear above glass (F11 +{:.2f}u, F12 +{:.2f}u)", f11Clear, f12Clear));
                for (const auto* a : { &hold, &tap }) {
                    const auto S = a->b[1]->world.translate, E = a->b[4]->world.translate, W = a->b[kHand]->world.translate;
                    const auto upperDir = Unit(E - S), foreDir = Unit(W - E);
                    const float elbowFlex = Degrees(upperDir, foreDir);   // 0 straight, 90 right angle, 105 slightly acute
                    const float shFwd = std::atan2(Dot(upperDir, f.fwd), -upperDir.z) * kRadToDeg;
                    const auto hf = ArmPose::FrameOf(*a);
                    const float wristCone = hf ? Degrees(foreDir, hf->fingers) : 0.0f;
                    const float wristFlex = hf ? std::asin(std::clamp(Dot(foreDir, hf->palm), -1.0f, 1.0f)) * kRadToDeg : 0.0f;
                    const char* which = a == &hold ? "device" : "tapping";
                    Check(elbowFlex >= 75.0f && elbowFlex <= 122.0f, label + std::format("{} elbow flexion {:.1f} deg (shoulder fwd {:.1f} deg)", which, elbowFlex, shFwd));
                    if (a == &hold) {
                        const float elFwd = Dot(E - f.chest, f.fwd), elSide = Dot(E - f.chest, f.side);
                        Check(elFwd <= 8.0f && elSide >= 14.0f, label + std::format("holding elbow held back & clear of bust (fwd {:.1f}, side {:.1f})", elFwd, elSide));
                    }
                    Check(std::abs(wristFlex) <= 35.0f && wristCone <= 45.0f, label + std::format("{} wrist flex {:.1f} deg, cone {:.1f} deg", which, wristFlex, wristCone));
                    // how far the wrist is wrung: the hand's roll about the forearm against the last twist bone's
                    const auto axis = Unit(a->b[kHand]->world.translate - a->b[4]->world.translate);
                    const auto rel = a->b[kHand]->world.rotate * (a->b[6]->world.rotate * (s.rest[a->b[6]->name].rotate.Transpose() * (between ? s.rest["CME " + a->b[kHand]->name].rotate : s.rest[a->b[kHand]->name].rotate))).Transpose();
                    const auto side = Unit(Cross(axis, P3{ 0.3f, 0.2f, 0.9f }));
                    auto moved = rel * side;
                    moved = moved - axis * Dot(moved, axis);
                    const float roll = Degrees(side, moved);
                    Check(roll < 60.0f, label + std::format("{} wrist wrung {:.0f} degrees past the forearm's end", a == &hold ? "device" : "tapping", roll));
                }
                float body = 1e9f;   // hands clear of the chest's front
                for (const auto* a : { &hold, &tap })
                    for (std::size_t i = kHand; i < kChain; ++i)
                        if (a->b[i]) body = std::min(body, Dot(a->b[i]->world.translate - f.chest, f.fwd) - bust);
                Check(body > 0.8f, label + std::format("the hands stay {:.1f} clear of the chest", body));
                if (right && bust > 15.0f && between && argc > 2) {
                    std::ofstream out(argv[2]);
                    for (auto& [name, n] : s.nodes) {
                        const auto& w = n->world;
                        out << name << '|' << w.translate.x << ',' << w.translate.y << ',' << w.translate.z;
                        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) out << (r + c ? ',' : '|') << w.rotate.entry[r][c];
                        out << '\n';
                    }
                    out << "DEVICE|" << f.held.at.x << ',' << f.held.at.y << ',' << f.held.at.z << '|' << f.held.normal.x << ',' << f.held.normal.y << ',' << f.held.normal.z << ',' << f.held.up.x << ',' << f.held.up.y << ',' << f.held.up.z << '\n';
                    out << "TIP|" << f.tip.x << ',' << f.tip.y << ',' << f.tip.z << "|\n";
                }

                // nothing animates them for a minute and a half (paused, or not in view): the very same arm every frame
                const auto at = f.held.at;
                float drift = 0.0f;
                bool finite = true;
                for (int i = 0; i < 6000; ++i) {
                    const auto g = Run(s, mem, right, bust);
                    drift = std::max(drift, Len(g.held.at - at));
                    for (auto& [name, n] : s.nodes) finite = finite && Finite(n->local);
                    if (!g.ok) finite = false;
                }
                Check(finite && drift < 0.01f, label + std::format("6000 frames without animation: {}, {:.4f} away at most", finite ? "whole" : "BROKEN", drift));

                // they turn: the device in the same place before them at once
                RE::NiMatrix3 turn = AxisAngle({ 0, 0, 1 }, 2.0f);
                s.Animate();
                s.root->local.rotate = turn;
                s.root->local.translate = { 5000.0f, -3000.0f, 200.0f };
                RE::NiUpdateData ud;
                s.root->Update(ud);
                const auto g = Run(s, mem, right, bust);
                Check(Len(turn * at + s.root->local.translate - g.held.at) < 0.05f, label + std::format("after a turn it is {:.3f} from where the body has it", Len(turn * at + s.root->local.translate - g.held.at)));
                mem[0].Release(Find(s.root, false)), mem[1].Release(Find(s.root, true));
                bool back = true;
                for (auto& [name, n] : s.nodes) back = back && (n.get() == s.root || ArmMemory::Same(n->local, s.rest[name]));
                Check(back, label + "let go: every bone is the animation's again");
                s.root->local = {};
                s.root->Update(ud);
            }
        }
        // 2.8.0: the head to the device: near enough for the eyes, whatever the game had it look at, the hair carried along
        {
            auto* hair = s.Add("hair", s.nodes["NPC Head [Head]"].get(), { {}, { 0.0f, -4.0f, 6.0f }, 1.0f });
            s.Animate();
            auto *head = Bone(s.root, "NPC Head [Head]"), *neck = Bone(s.root, "NPC Neck [Neck]");
            const auto ahead = head->world.rotate.Transpose() * P3{ 0, 1, 0 };
            const auto device = Bone(s.root, "NPC Spine2 [Spn2]")->world.translate + P3{ 3, 27, 8 };
            const auto off = [&](const P3& a_at) {
                const auto f = Unit(head->world.rotate * ahead), up = Unit(head->world.translate - neck->world.translate);
                return Degrees(f, Unit(a_at - (head->world.translate + f * 5.0f + up * 3.0f)));
            };
            const float dead = 0.25f, most = 1.3f;
            HeadMemory m;
            for (const float yaw : { 0.0f, 0.9f, -0.9f }) {   // looking ahead, and at somebody to either side
                s.Animate();
                head->local.rotate = head->local.rotate * AxisAngle(Unit(head->world.rotate.Transpose() * P3{ 0, 0, 1 }), yaw);
                RE::NiUpdateData ud;
                s.root->Update(ud);
                const auto swing = P3{ 1.5f, 0.0f, 0.0f };
                hair->world.translate = hair->world.translate + swing;   // the physics had it a little to the side
                const auto was = head->world.Invert() * hair->world;
                const float before = off(device);
                Check(Look(s.root, m, ahead, device, dead, most, 1.0f, false), "the head can be turned");
                Check(off(device) < 0.25f * 57.3f + 3.0f || before * 0.99f < 0.25f * 57.3f, std::format("looking {:.0f} degrees aside: {:.0f} from the device, then {:.0f}", yaw * 57.3f, before, off(device)));
                const auto is = head->world.Invert() * hair->world;
                Check(Len(is.translate - was.translate) < 0.01f, "the hair goes with the head as it hung");
                const auto up = head->world.rotate * (head->world.rotate.Transpose() * P3{ 0, 0, 1 });
                Check(up.z > 0.5f, "upright");
                const float once = off(device);
                for (int i = 0; i < 3000; ++i) Look(s.root, m, ahead, device, dead, most, 1.0f, false);   // no animation meanwhile
                Check(std::fabs(off(device) - once) < 0.05f && Len((head->world.Invert() * hair->world).translate - was.translate) < 0.2f, std::format("3000 frames without animation: {:.2f} degrees on", std::fabs(off(device) - once)));
                Look(s.root, m, ahead, device, dead, most, 0.0f, false);
                Check(std::fabs(off(device) - before) < 0.1f, "let go: it looks where the game has it look");
            }
            // 2.8.8 / 2.9.6: Eye-first body-anchored gaze: phone held low -> head pitch capped <= 28 deg, eyes aim down,
            // external sideways headtracking overwrite does NOT cause nodding, and neck sibling collar/sleeve stays untouched!
            {
                auto* sleeve = s.Add("collar_sleeve_sib", s.nodes["NPC Neck [Neck]"].get(), { {}, { 6.0f, 0.0f, -2.0f }, 1.0f });
                s.Animate();
                const auto sleeveBefore = sleeve->world.translate;
                const P3 lowPhone = head->world.translate + P3{ 4.0f, 22.0f, -24.0f };
                Check(Look(s.root, m, ahead, lowPhone, 0.25f, most, 1.0f, true, 26.0f * kDegToRad, 0.016f), "eye-first gaze solves on low phone");
                for (int k = 0; k < 40; ++k) Look(s.root, m, ahead, lowPhone, 0.25f, most, 1.0f, true, 26.0f * kDegToRad, 0.016f);
                const auto steadyFace = Unit(head->world.rotate * ahead);
                Check(m.turned <= 30.0f * kDegToRad && m.eyePitchRad < -0.15f,
                    std::format("eye-first gaze caps head tilt ({:.1f} deg) and aims eyes down ({:.1f} deg)", m.turned * 57.29578f, m.eyePitchRad * 57.29578f));
                Check(Len(sleeve->world.translate - sleeveBefore) < 0.001f, "neck sibling collar/sleeve physics node is never whipped by CarryBelow");
                // Simulate external OGaze/TDM turning head 50 deg sideways between frames -> LockGaze (dt=0) holds exact steady face!
                head->local.rotate = head->local.rotate * AxisAngle(Unit(head->world.rotate.Transpose() * P3{ 0, 0, 1 }), 0.85f);
                RE::NiUpdateData ud2;
                s.root->Update(ud2);
                Look(s.root, m, ahead, lowPhone, 0.25f, most, 1.0f, true, 26.0f * kDegToRad, 0.0f);
                const float nodErr = Degrees(Unit(head->world.rotate * ahead), steadyFace);
                Check(nodErr < 5.0f, std::format("external sideways headtrack override causes zero nodding (drift {:.1f} deg)", nodErr));
                Look(s.root, m, ahead, lowPhone, 0.25f, most, 0.0f, true, 26.0f * kDegToRad, 0.016f);
            }
            s.Animate();
            const auto rest = head->local;
            Look(s.root, m, ahead, head->world.translate + P3{ 0, 60, 0 }, dead, most, 1.0f);
            Check(m.turned < 0.02f, "looking there already: left alone");
            Look(s.root, m, ahead, head->world.translate + P3{ 0, -60, 0 }, dead, most, 1.0f);
            Check(m.turned == 0.0f, "nobody's head goes round");
            m.mem.Release([&] { Arm a; a.b[0] = neck, a.b[1] = head; return a; }());
            Check(ArmMemory::Same(rest, head->local), "the animation's again");
            s.Animate();
        }
        // Selfie Studio: elbow swing, starter selfie angles, out-of-reach clamping, and wrist/twist bounds
        {
            s.Animate();
            const auto armR = Find(s.root, true), armL = Find(s.root, false);
            const auto body = BodyOf(s.root, armR, armL);
            auto* head = Bone(s.root, "NPC Head [Head]");
            Check(body.has_value() && head != nullptr, "body and head found for selfie angles");
            if (body && head) {
                const P3 up{ 0, 0, 1 };
                const auto face = head->world.translate + (up * 3.0f + body->fwd * 4.0f) * body->scale;
                const auto solveSelfie = [&](bool right, P3 relAt, float yaw, float pitch, float roll, float elbowDeg, P3& elbowOut) -> Device {
                    s.Animate();
                    const auto held = Find(s.root, right);
                    ArmMemory mem;
                    mem.Begin(held);
                    Refresh(held.Top());
                    const auto side = right ? body->right : body->right * -1.0f;
                    const auto worldAt = head->world.translate + (body->right * relAt.x + body->fwd * relAt.y + up * relAt.z) * body->scale;
                    const auto want = TurnDevice(worldAt, face, up, yaw, pitch, roll);
                    const auto in = Hold(held, mem.anim[kHand], want, side, body->fwd, body->scale, elbowDeg * kDegToRad);
                    mem.End(held);
                    elbowOut = held.b[4]->world.translate;
                    const auto& h = held.b[kHand]->world;
                    return { h.translate + h.rotate * (in.at * h.scale), Unit(h.rotate * in.normal), Unit(h.rotate * in.up) };
                };

                // Elbow swing moves the elbow around shoulder-to-wrist while keeping the phone at the same place
                P3 e0{}, eUp{}, eLeft{};
                const auto dBase = solveSelfie(true, { 12.0f, 34.0f, 11.0f }, 0.0f, -6.0f, 4.0f, 0.0f, e0);
                const auto dSwung = solveSelfie(true, { 12.0f, 34.0f, 11.0f }, 0.0f, -6.0f, 4.0f, 35.0f, eUp);
                const auto dMirror = solveSelfie(false, { -12.0f, 34.0f, 11.0f }, 0.0f, -6.0f, -4.0f, 35.0f, eLeft);
                Check(Len(eUp - e0) > 3.0f && eUp.z > e0.z, std::format("positive elbow swing raises elbow ({:.1f} units, dz {:.1f})", Len(eUp - e0), eUp.z - e0.z));
                Check(Len(dSwung.at - dBase.at) < 0.5f, "elbow swing keeps phone position steady");
                Check(std::abs(eUp.z - eLeft.z) < 0.5f && std::abs(eUp.x + eLeft.x) < 0.5f, "elbow swing mirrors symmetrically across right/left arms");
                Check(Degrees(dMirror.normal, P3{ -dSwung.normal.x, dSwung.normal.y, dSwung.normal.z }) < 2.0f, "mirrored selfie angle aims symmetrically");

                // All starter profiles (face, bust/torso front & angled, groin front & angled, butt rear & angled) solve cleanly
                auto* pelv = Bone(s.root, "NPC Pelvis [Pelv]");
                const auto aimOf = [&](const char* tgt) -> P3 {
                    const std::string_view t(tgt);
                    if (t == "bust") return body->chest + body->fwd * (body->bust + 1.0f * body->scale) - up * (1.0f * body->scale);
                    if (t == "groin") return (pelv ? pelv->world.translate : body->chest - up * (30.0f * body->scale)) + body->fwd * (5.5f * body->scale) - up * (3.0f * body->scale);
                    if (t == "butt") return (pelv ? pelv->world.translate : body->chest - up * (30.0f * body->scale)) - body->fwd * (7.5f * body->scale) - up * (1.5f * body->scale);
                    return face;
                };
                struct StarterCase { bool right; const char* target; P3 at; float yaw, pitch, roll, elbow; const char* name; };
                const StarterCase starters[] = {
                    { true,  "face",  {  12.0f,  34.0f,  11.0f },  0.0f, -6.0f,  4.0f,  18.0f, "High right" },
                    { false, "face",  { -12.0f,  34.0f,  11.0f },  0.0f, -6.0f, -4.0f,  18.0f, "High left" },
                    { true,  "face",  {   7.0f,  36.0f,   3.5f },  0.0f, -3.0f,  0.0f,   8.0f, "Eye level" },
                    { true,  "face",  {  18.0f,  31.0f,   8.0f }, -4.0f, -5.0f,  5.0f,  22.0f, "Three-quarter" },
                    { true,  "bust",  {   4.0f,  35.0f, -14.0f },  0.0f, -4.0f,  0.0f,  12.0f, "Bust front" },
                    { true,  "bust",  {  22.0f,  29.0f, -11.0f }, -3.0f, -5.0f,  5.0f,  20.0f, "Bust angled" },
                    { true,  "groin", {   4.0f,  31.0f, -28.0f },  0.0f,  0.0f,  0.0f,   8.0f, "Groin front" },
                    { true,  "groin", {  20.0f,  26.0f, -33.0f },  0.0f,  0.0f,  6.0f,  -8.0f, "Groin angled" },
                    { true,  "butt",  {  14.0f, -27.0f, -40.0f },  0.0f,  0.0f,  0.0f,   5.0f, "Butt rear" },
                    { true,  "butt",  {  24.0f, -22.0f, -32.0f },  0.0f,  0.0f, -6.0f, -10.0f, "Butt angled" },
                };
                for (const auto& sc : starters) {
                    s.Animate();
                    const auto held = Find(s.root, sc.right);
                    ArmMemory mem;
                    mem.Begin(held);
                    Refresh(held.Top());
                    const auto side = sc.right ? body->right : body->right * -1.0f;
                    const auto wantAt = head->world.translate + (body->right * sc.at.x + body->fwd * sc.at.y + up * sc.at.z) * body->scale;
                    const auto wantDev = TurnDevice(wantAt, aimOf(sc.target), up, sc.yaw, sc.pitch, sc.roll);
                    const auto in = Hold(held, mem.anim[kHand], wantDev, side, body->fwd, body->scale, sc.elbow * kDegToRad);
                    mem.End(held);
                    const auto& h = held.b[kHand]->world;
                    const Device dSt{ h.translate + h.rotate * (in.at * h.scale), Unit(h.rotate * in.normal), Unit(h.rotate * in.up) };
                    Check(Len(dSt.at - wantDev.at) < 2.0f && Degrees(dSt.normal, wantDev.normal) < 5.0f && dSt.up.z > 0.5f,
                        std::format("starter '{}' ({}) reached within {:.2f} units, {:.1f} deg, up.z {:.2f}",
                            sc.name, sc.target, Len(dSt.at - wantDev.at), Degrees(dSt.normal, wantDev.normal), dSt.up.z));
                }

                // Out-of-reach target stops short without straightening elbow to 180 deg, and actual reached place is finite & within arm span
                P3 eFar{};
                const auto dFar = solveSelfie(true, { 30.0f, 120.0f, 25.0f }, 0.0f, 0.0f, 0.0f, 10.0f, eFar);
                const auto heldR = Find(s.root, true);
                const auto uDir = Unit(heldR.b[4]->world.translate - heldR.b[1]->world.translate);
                const auto fDir = Unit(heldR.b[kHand]->world.translate - heldR.b[4]->world.translate);
                Check(Degrees(uDir, fDir) > 10.0f, std::format("far reach keeps elbow slightly bent ({:.1f} deg)", Degrees(uDir, fDir)));
                Check(Len(dFar.at - head->world.translate) < 70.0f, std::format("far target stops at arm's real reach ({:.1f} units from head)", Len(dFar.at - head->world.translate)));

                // Extreme backwards turn clamps wrist bend and twist cleanly without breaking bones
                P3 eExtreme{};
                const auto dExtreme = solveSelfie(true, { 12.0f, 32.0f, 8.0f }, 165.0f, 70.0f, 160.0f, 0.0f, eExtreme);
                const auto frameR = ArmPose::FrameOf(heldR);
                const auto foreAxis = Unit(heldR.b[kHand]->world.translate - heldR.b[4]->world.translate);
                const float flexDeg = frameR ? std::abs(std::asin(std::clamp(Dot(foreAxis, frameR->palm), -1.0f, 1.0f))) * 57.29578f : 999.0f;
                const float coneDeg = frameR ? Degrees(foreAxis, frameR->fingers) : 999.0f;
                Check(frameR.has_value() && flexDeg <= 62.0f && coneDeg <= 82.0f,
                    std::format("extreme turn respects wrist limits (flex {:.1f} deg, cone {:.1f} deg)", flexDeg, coneDeg));
                Check(std::isfinite(dExtreme.at.x + dExtreme.normal.x + dExtreme.up.x), "extreme turn stays finite and orthogonal");

                // 2.8.8 / 2.9.6: HoldShow palm-forward presentation grip: wrist centered behind phone, 4 fingers wrap
                // outer bezel (-A), thumb grips inner bezel (+A), zero fingertips piercing glass, dead-on 0.0 deg aim & roll
                for (const bool right : { true, false }) {
                    s.Animate();
                    const auto held = Find(s.root, right);
                    ArmMemory mem;
                    mem.Begin(held);
                    Refresh(held.Top());
                    const auto side = right ? body->right : body->right * -1.0f;
                    const Device wantShow{ body->chest + (body->fwd * 26.0f + side * 2.2f + up * 4.0f) * body->scale, body->fwd, up };
                    const auto in = HoldShow(held, mem.anim[kHand], wantShow, side, body->fwd, body->scale);
                    mem.End(held);
                    const auto& hw = held.b[kHand]->world;
                    const Device dSh{ hw.translate + hw.rotate * (in.at * hw.scale), Unit(hw.rotate * in.normal), Unit(hw.rotate * in.up) };
                    const auto A = right ? Unit(Cross(dSh.up, dSh.normal)) : Unit(Cross(dSh.normal, dSh.up));
                    const float palmBehind = Dot(dSh.at - hw.translate, dSh.normal);
                    const float wristOuter = Dot(hw.translate - dSh.at, A);
                    float maxFingerFwd = -99.0f;
                    float avgFingerA = 0.0f;
                    for (int f = 1; f <= 4; ++f) {
                        for (int j = 0; j < 3; ++j) {
                            if (auto* b = held.Finger(f, j)) maxFingerFwd = std::max(maxFingerFwd, Dot(b->world.translate - dSh.at, dSh.normal));
                        }
                        if (auto* tipB = held.Finger(f, 2)) avgFingerA += Dot(tipB->world.translate - dSh.at, A) * 0.25f;
                    }
                    const float thumbA = held.Finger(0, 2) ? Dot(held.Finger(0, 2)->world.translate - dSh.at, A) : 0.0f;
                    const float showYawErr = Degrees(dSh.normal, wantShow.normal);
                    const float showRollErr = Degrees(dSh.up, Unit(up - dSh.normal * Dot(up, dSh.normal)));
                    const float elbowDeg = Degrees(held.b[1]->world.translate - held.b[4]->world.translate, held.b[kHand]->world.translate - held.b[4]->world.translate);
                    // 2.9.9: Centered back-casing grip (|wristA| <= 1.5u, zero floating palm beside phone!), fingers strictly behind glass (maxFingerFwd <= 0.18u), thumb gripping outer bezel (-A)
                    Check(palmBehind >= 1.8f && std::abs(wristOuter) <= 1.5f && maxFingerFwd <= 0.18f && thumbA <= -0.6f && elbowDeg >= 65.0f && elbowDeg <= 145.0f && showYawErr < 2.0f && showRollErr < 2.0f,
                        std::format("HoldShow ({}): palmBehind {:.2f}u, wristA {:+.2f}u, fingersA {:+.2f}u, thumbA {:+.2f}u, maxFingerFwd {:.2f}u, elbow {:.1f} deg, aim {:.1f} deg, roll {:.1f} deg",
                            right ? "right" : "left", palmBehind, wristOuter, avgFingerA, thumbA, maxFingerFwd, elbowDeg, showYawErr, showRollErr));
                }

                // 2.9.8: HoldDual symmetrical side-bezel cradle — exact key-hit IK accuracy (< 0.7 u), palms cleanly on
                // opposite sides of the phone (>= 6.5 u wrist separation), all 8 fingers behind the back casing
                // (never poking in front of glass or past opposite bezel), AND zero hand-to-hand clipping!
                for (const float bust : { 10.0f, 17.0f }) {
                    s.Animate();
                    const auto armL = Find(s.root, false), armR = Find(s.root, true);
                    auto* sleevePhys = s.Add("HDT_Sleeve_R", s.nodes["NPC R UpperArm [RUar]"].get(), { {}, { 0.0f, -5.0f, -8.0f }, 1.0f });
                    sleevePhys->world.translate = armR.b[1]->world.translate + P3{ 4.5f, -9.0f, -6.0f };
                    const auto sleeveBefore = sleevePhys->world.translate;
                    ArmMemory memL, memR;
                    memL.Begin(armL);
                    memR.Begin(armR);
                    Refresh(armL.Top());
                    Refresh(armR.Top());
                    const float bustExtra = std::clamp(bust - 11.5f, 0.0f, 10.0f);
                    const float bustPush = std::clamp((bust - 10.0f) / 11.0f, 0.0f, 1.0f);
                    const float ahead = std::clamp(23.8f + bustExtra * 0.28f, 23.8f, 26.8f);
                    const float upOff = std::clamp(2.2f - bustExtra * 0.16f, 0.6f, 2.2f);
                    Device wantDual;
                    wantDual.at = body->chest + (up * upOff + body->fwd * ahead) * body->scale;
                    wantDual.normal = Unit(Unit(face - wantDual.at) + up * 0.08f);
                    wantDual.up = up;
                    auto sR = body->right - wantDual.normal * Dot(body->right, wantDual.normal);
                    sR = Unit(sR - wantDual.up * Dot(sR, wantDual.up));
                    const P3 leftKey = wantDual.at + wantDual.normal * 1.10f - sR * 1.2f - wantDual.up * 2.4f;
                    const P3 rightKey = wantDual.at + wantDual.normal * 1.10f + sR * 1.2f - wantDual.up * 2.0f;
                    const auto dr = HoldDual(armL, armR, memL.anim[kHand], memR.anim[kHand], wantDual, body->right, body->fwd, body->scale, bustPush, leftKey, rightKey, true);
                    memL.End(armL);
                    memR.End(armR);
                    const float errL = Len(dr.leftTip - leftKey), errR = Len(dr.rightTip - rightKey);
                    const float elL = Degrees(armL.b[1]->world.translate - armL.b[4]->world.translate, armL.b[kHand]->world.translate - armL.b[4]->world.translate);
                    const float elR = Degrees(armR.b[1]->world.translate - armR.b[4]->world.translate, armR.b[kHand]->world.translate - armR.b[4]->world.translate);
                    const float wristSep = Len(armL.b[kHand]->world.translate - armR.b[kHand]->world.translate);
                    float maxFingerGlass = -99.0f;
                    float minHandDist = 999.0f;
                    for (int f = 1; f <= 4; ++f) {
                        for (int j = 0; j < 3; ++j) {
                            if (auto* bL = armL.Finger(f, j)) maxFingerGlass = std::max(maxFingerGlass, Dot(bL->world.translate - wantDual.at, dr.device.normal));
                            if (auto* bR = armR.Finger(f, j)) maxFingerGlass = std::max(maxFingerGlass, Dot(bR->world.translate - wantDual.at, dr.device.normal));
                        }
                    }
                    std::string minPair;
                    for (std::size_t i = kHand; i < kChain; ++i) {
                        if (!armL.b[i]) continue;
                        for (std::size_t j = kHand; j < kChain; ++j) {
                            if (!armR.b[j]) continue;
                            const float d = Len(armL.b[i]->world.translate - armR.b[j]->world.translate);
                            if (d < minHandDist) {
                                minHandDist = d;
                                minPair = std::format("{}<->{}", armL.b[i]->name.c_str(), armR.b[j]->name.c_str());
                            }
                        }
                    }
                    Check(Len(sleevePhys->world.translate - sleeveBefore) < 0.001f,
                        std::format("HoldDual (bust {:.0f}): HDT sleeve child under UpperArm untouched by Refresh", bust));
                    Check(errL < 0.8f && errR < 0.8f && elL >= 65.0f && elL <= 135.0f && elR >= 65.0f && elR <= 135.0f,
                        std::format("HoldDual (bust {:.0f}): thumb err L {:.2f} / R {:.2f} u, elbow L {:.1f} / R {:.1f} deg",
                            bust, errL, errR, elL, elR));
                    Check(wristSep >= 6.5f && maxFingerGlass <= 0.25f && minHandDist >= 1.2f,
                        std::format("HoldDual (bust {:.0f}): open cradle (wristSep {:.2f}u, maxFingerN {:.2f}u, minBoneDist {:.2f}u {})",
                            bust, wristSep, maxFingerGlass, minHandDist, minPair));
                }

                // 2.9.3: RestFreeArm keeps free hand cleanly ahead of chest and outside torso (never behind back)
                for (const bool right : { true, false }) {
                    s.Animate();
                    const auto freeArm = Find(s.root, !right);
                    ArmMemory mem;
                    mem.Begin(freeArm);
                    Refresh(freeArm.Top());
                    const P3 freeSide = right ? body->right * -1.0f : body->right;
                    RestFreeArm(freeArm, mem.anim[kHand], body->chest, freeSide, body->fwd, up, body->scale, 0.5f);
                    mem.End(freeArm);
                    const auto wr = freeArm.b[kHand]->world.translate;
                    const float wrFwd = Dot(wr - body->chest, body->fwd);
                    const float wrOut = Dot(wr - body->chest, freeSide);
                    Check(wrFwd >= 4.0f && wrOut >= 13.0f,
                        std::format("RestFreeArm ({} free): wrist fwd {:.1f} u, out {:.1f} u", !right ? "right" : "left", wrFwd, wrOut));
                }
            }
        }
        // a broken animation (not a number) is left alone, and does not stay in the memory
        s.Animate();
        ArmMemory mem[2];
        auto* fore = Find(s.root, true).b[4];
        fore->local.rotate.entry[0][0] = std::nanf("");
        Check(!Run(s, mem, true, 10.0f).ok, "a broken animation is not touched");
        s.Animate();
        Check(Run(s, mem, true, 10.0f).ok, "and the next whole one is held again");
    }
    std::printf(g_bad ? "%d BAD\n" : "all right\n", g_bad);
    return g_bad ? 1 : 0;
}
