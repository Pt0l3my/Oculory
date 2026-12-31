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
        NiTransform local, world;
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
    f.want.at = body->chest + (up * 8.0f + f.fwd * std::clamp(a_bust + 14.0f, 23.0f, 31.0f) + f.side * 2.0f) * s;
    f.want.normal = Unit(Unit(face - f.want.at) - f.fwd * 0.5f);
    f.want.up = up;
    f.in = Hold(held, mem.anim[kHand], f.want, f.side, f.fwd, s);
    mem.End(held);
    const auto& hand = held.b[kHand]->world;
    f.held = { hand.translate + hand.rotate * (f.in.at * hand.scale), Unit(hand.rotate * f.in.normal), Unit(hand.rotate * f.in.up) };
    const auto across = Unit(Cross(f.held.normal, f.held.up));
    f.touch = f.held.at + f.held.normal * 0.5f + across * 1.0f - f.held.up * 1.5f;
    Refresh(other.Top());
    f.ok = Tap(other, otherMem.anim[kHand], f.held, f.touch, f.side, s);
    otherMem.End(other);
    if (auto *b1 = other.Finger(1, 1), *b2 = other.Finger(1, 2); b1 && b2) {
        // the last joint's own way: its bend past the one before it (Fingers turns it by that much)
        const auto along = Unit(b2->world.translate - b1->world.translate);
        const auto frame = ArmPose::FrameOf(other);
        const auto axis = Unit(Cross(frame->fingers, frame->palm));
        f.tip = b2->world.translate + (AxisAngle(axis, 0.35f) * along) * (kTip * s);
    }
    return f;
}

static float Degrees(const P3& a, const P3& b) { return std::acos(std::clamp(Dot(Unit(a), Unit(b)), -1.0f, 1.0f)) * 57.29578f; }

int main(int argc, char** argv)
{
    if (argc < 2) return std::fprintf(stderr, "usage: arm_test SKELETON.txt [POSED.txt]\n"), 2;
    for (const bool between : { false, true }) {
        std::printf("---- %s\n", between ? "a node between the arm's bones" : "the plain skeleton");
        Skeleton s;
        if (!s.Load(argv[1], between)) return std::fprintf(stderr, "no skeleton in %s\n", argv[1]), 2;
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
                Check(Len(f.tip - f.touch) < 0.8f, label + std::format("the finger's tip is {:.2f} from its touch", Len(f.tip - f.touch)));
                const auto hold = Find(s.root, right), tap = Find(s.root, !right);
                for (const auto* a : { &hold, &tap }) {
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
                Check(Look(s.root, m, ahead, device, dead, most, 1.0f), "the head can be turned");
                Check(off(device) < 0.25f * 57.3f + 3.0f || before * 0.99f < 0.25f * 57.3f, std::format("looking {:.0f} degrees aside: {:.0f} from the device, then {:.0f}", yaw * 57.3f, before, off(device)));
                const auto is = head->world.Invert() * hair->world;
                Check(Len(is.translate - was.translate) < 0.01f, "the hair goes with the head as it hung");
                const auto up = head->world.rotate * (head->world.rotate.Transpose() * P3{ 0, 0, 1 });
                Check(up.z > 0.5f, "upright");
                const float once = off(device);
                for (int i = 0; i < 3000; ++i) Look(s.root, m, ahead, device, dead, most, 1.0f);   // no animation meanwhile
                Check(std::fabs(off(device) - once) < 0.05f && Len((head->world.Invert() * hair->world).translate - was.translate) < 0.2f, std::format("3000 frames without animation: {:.2f} degrees on", std::fabs(off(device) - once)));
                Look(s.root, m, ahead, device, dead, most, 0.0f);
                Check(std::fabs(off(device) - before) < 0.1f, "let go: it looks where the game has it look");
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
