#pragma once
// 2.2.0: the arm over the body's animation: the geometry alone (Poses.cpp has when and for whom; tests/live/arm.cpp runs
// this very code on a skeleton). Bones are turned in the world and written back as their locals.
//
// The hold is worked out from the device: where it is, which way its screen looks and its long side points. The palm goes
// behind it, the fingers across its back and round the far edge, the thumb up the near edge. The other hand comes in from
// its side, palm to the glass, and its index finger's real tip, measured on this skeleton, goes where it should touch.
//
// Two rules that until 2.1.9 were not kept, and what came of it:
//  - Each frame starts from the arm as the animation has it (ArmMemory), never from Oculory's own of the frame before.
//    An NPC whose animation the game leaves alone (paused behind a menu, not in view) had it worked out from its own
//    result again and again, each turn multiplying the last one's rounding: past any number in a second or so, the arm
//    and fingers torn into lines, and hair and capes (which the physics keeps off the arms) with them, for good.
//  - Only the arm is brought up to date, never the whole body: the hair and cloth physics puts its bones in the world
//    and leaves their locals, so refreshing them put them back to where they hang at rest.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace ArmPose
{
    using P3 = RE::NiPoint3;
    using M3 = RE::NiMatrix3;

    inline float Len(const P3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
    inline P3 Unit(const P3& a, const P3& a_else = { 0.0f, 0.0f, 1.0f })
    {
        const float l = Len(a);
        return l > 1e-5f && std::isfinite(l) ? P3{ a.x / l, a.y / l, a.z / l } : a_else;
    }
    inline float Dot(const P3& a, const P3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline P3 Cross(const P3& a, const P3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    inline P3 Column(const M3& m, int c) { return { m.entry[0][c], m.entry[1][c], m.entry[2][c] }; }
    inline M3 FromColumns(const P3& a, const P3& b, const P3& c)
    {
        M3 m;
        m.entry[0][0] = a.x, m.entry[1][0] = a.y, m.entry[2][0] = a.z;
        m.entry[0][1] = b.x, m.entry[1][1] = b.y, m.entry[2][1] = b.z;
        m.entry[0][2] = c.x, m.entry[1][2] = c.y, m.entry[2][2] = c.z;
        return m;
    }
    // A turn made square again (its rounding taken out).
    inline M3 Square(const M3& m)
    {
        const auto x = Unit(Column(m, 0), { 1.0f, 0.0f, 0.0f });
        auto y = Column(m, 1);
        y = Unit(y - x * Dot(x, y), Cross({ 0.0f, 0.0f, 1.0f }, x));
        auto z = Cross(x, y);
        if (Dot(z, Column(m, 2)) < 0.0f) z = z * -1.0f;   // (a mirrored bone stays mirrored)
        return FromColumns(x, y, z);
    }
    inline M3 AxisAngle(const P3& a_axis, float a_angle)
    {
        const auto k = Unit(a_axis);
        M3 m;
        const float c = std::cos(a_angle), s = std::sin(a_angle), t = 1.0f - c;
        m.entry[0][0] = c + k.x * k.x * t, m.entry[0][1] = k.x * k.y * t - k.z * s, m.entry[0][2] = k.x * k.z * t + k.y * s;
        m.entry[1][0] = k.y * k.x * t + k.z * s, m.entry[1][1] = c + k.y * k.y * t, m.entry[1][2] = k.y * k.z * t - k.x * s;
        m.entry[2][0] = k.z * k.x * t - k.y * s, m.entry[2][1] = k.z * k.y * t + k.x * s, m.entry[2][2] = c + k.z * k.z * t;
        return m;
    }
    // The rotation turning direction a onto direction b (both unit), the shortest way.
    inline M3 Between(const P3& a, const P3& b)
    {
        const auto v = Cross(a, b);
        const float c = std::clamp(Dot(a, b), -1.0f, 1.0f), s = Len(v);
        if (s < 1e-6f) return c > 0.0f ? M3{} : AxisAngle(Cross(a, std::abs(a.x) < 0.9f ? P3{ 1.0f, 0.0f, 0.0f } : P3{ 0.0f, 1.0f, 0.0f }), 3.14159265f);
        return AxisAngle(v, std::atan2(s, c));
    }

    inline RE::NiAVObject* Bone(RE::NiAVObject* a_root, const char* a_name) { return a_root ? a_root->GetObjectByName(a_name) : nullptr; }
    inline bool Below(const RE::NiAVObject* a_node, const RE::NiAVObject* a_above)
    {
        for (const RE::NiNode* n = a_node ? a_node->parent : nullptr; n; n = n->parent) {
            if (n == a_above) return true;
        }
        return false;
    }
    // 2.9.8: Selective skeleton-only refresh — updates a_node plus ONLY children that are skeleton/Oculory nodes
    // ("NPC ...", "CME ...", Oculory/Slate/Phone/Weapon/AnimObject) OR contain an "NPC " bone in their subtree.
    // Every HDT-SMP cloth/sleeve/cape/dress/hair physics bone (regardless of author naming like "Bone001", "S_L_01",
    // "Cloak01", "HDT_Sleeve") contains no "NPC " descendants and is NEVER overwritten back to rest local!
    inline bool IsDirectSkeletonNode(const RE::NiAVObject* a_node)
    {
        if (!a_node || a_node->name.empty()) return false;
        const std::string_view n(a_node->name);
        return n.starts_with("NPC ") || n.starts_with("CME ") || n.find("Oculory") != std::string_view::npos ||
               n.find("Slate") != std::string_view::npos || n.find("Phone") != std::string_view::npos;
    }
    inline bool HasSkeletonDescendant(const RE::NiAVObject* a_node)
    {
        if (!a_node) return false;
        if (IsDirectSkeletonNode(a_node)) return true;
        if (const auto* node = const_cast<RE::NiAVObject*>(a_node)->AsNode()) {
            for (const auto& c : node->GetChildren()) {
                if (HasSkeletonDescendant(c.get())) return true;
            }
        }
        return false;
    }
    inline void Refresh(RE::NiAVObject* a_node)   // 2.9.8: skeleton & Oculory subtree only (HDT-SMP cloth untouched!)
    {
        if (!a_node) return;
        if (a_node->parent) a_node->world = a_node->parent->world * a_node->local;
        if (auto* node = a_node->AsNode()) {
            for (auto& c : node->GetChildren()) {
                auto* o = c.get();
                if (o && HasSkeletonDescendant(o)) Refresh(o);
            }
        }
    }
    // This frame's animation in a bone's world place: it and the bones it hangs from, nothing else of the body.
    inline void FreshUpTo(RE::NiAVObject* a_root, RE::NiAVObject* a_node)
    {
        if (!a_root || !a_node) return;
        std::vector<RE::NiAVObject*> chain;
        for (RE::NiAVObject* n = a_node; n && n != a_root; n = n->parent) chain.push_back(n);
        if (a_root->parent) a_root->world = a_root->parent->world * a_root->local;
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            if ((*it)->parent) (*it)->world = (*it)->parent->world * (*it)->local;
        }
    }
    // Turns a node in the world by a_rot (about its own origin) and brings its subtree's world places up to date.
    inline void TurnWorld(RE::NiAVObject* a_node, const M3& a_rot)
    {
        if (!a_node || !a_node->parent) return;
        a_node->local.rotate = Square(a_node->parent->world.rotate.Transpose() * (a_rot * a_node->world.rotate));
        Refresh(a_node);
    }
    // A bone that does not hang below the one that carries it (a flattened tree) is carried by hand: its place in the
    // world after its carrier turned by a_rot about a_pivot.
    inline void Carry(RE::NiAVObject* a_node, const P3& a_pivot, const M3& a_rot)
    {
        if (!a_node || !a_node->parent) return;
        const float keepScale = a_node->local.scale;
        auto world = a_node->world;
        world.translate = a_pivot + a_rot * (world.translate - a_pivot);
        world.rotate = a_rot * world.rotate;
        a_node->local = a_node->parent->world.Invert() * world;
        a_node->local.rotate = Square(a_node->local.rotate);
        a_node->local.scale = keepScale;
        Refresh(a_node);
    }

    inline const char* Side(bool a_right) { return a_right ? "R" : "L"; }
    // The arm's bones, shoulder to finger tips, in order (a bone a skeleton lacks is skipped).
    constexpr std::size_t kHand = 7, kFingerFrom = 8, kChain = 23;
    inline const std::vector<std::string>& Chain(bool a_right)
    {
        static const auto make = [](const char* s) {
            std::vector<std::string> v = { std::format("NPC {} Clavicle [{}Clv]", s, s), std::format("NPC {} UpperArm [{}Uar]", s, s),
                std::format("NPC {} UpperarmTwist1 [{}Ut1]", s, s), std::format("NPC {} UpperarmTwist2 [{}Ut2]", s, s),
                std::format("NPC {} Forearm [{}Lar]", s, s), std::format("NPC {} ForearmTwist1 [{}Lt1]", s, s),
                std::format("NPC {} ForearmTwist2 [{}Lt2]", s, s), std::format("NPC {} Hand [{}Hnd]", s, s) };
            for (int f = 0; f <= 4; ++f) {
                for (int j = 0; j <= 2; ++j) v.push_back(std::format("NPC {} Finger{}{} [{}F{}{}]", s, f, j, s, f, j));
            }
            return v;
        };
        static const std::vector<std::string> r = make("R"), l = make("L");
        return a_right ? r : l;
    }
    struct Arm
    {
        std::array<RE::NiAVObject*, kChain> b{};
        bool right = true;
        RE::NiAVObject* Top() const { return b[0] ? b[0] : b[1]; }
        RE::NiAVObject* Finger(int a_f, int a_j) const { return b[kFingerFrom + static_cast<std::size_t>(a_f * 3 + a_j)]; }
        bool Whole() const { return b[1] && b[4] && b[kHand] && b[1]->parent; }
    };
    inline Arm Find(RE::NiAVObject* a_root, bool a_right)
    {
        Arm a;
        a.right = a_right;
        const auto& names = Chain(a_right);
        for (std::size_t i = 0; i < kChain; ++i) a.b[i] = Bone(a_root, names[i].c_str());
        return a;
    }

    inline bool Finite(const RE::NiTransform& a_t)
    {
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                if (!(std::abs(a_t.rotate.entry[r][c]) < 1.5f)) return false;
            }
        }
        return std::abs(a_t.translate.x) < 1.0e6f && std::abs(a_t.translate.y) < 1.0e6f && std::abs(a_t.translate.z) < 1.0e6f;
    }

    // The arm as the animation has it, told from the arm as Oculory left it: a bone still exactly as it was left has not
    // been animated since, so the animation's own place for it is put back before anything is worked out again.
    struct ArmMemory
    {
        std::array<RE::NiTransform, kChain> anim{}, ours{};
        std::array<bool, kChain> set{};
        static bool Same(const RE::NiTransform& a, const RE::NiTransform& b)
        {
            return std::memcmp(&a.rotate, &b.rotate, sizeof a.rotate) == 0 && std::memcmp(&a.translate, &b.translate, sizeof a.translate) == 0;
        }
        // True: this frame's animation is in hand (nothing broken in it).
        // 2.9.5: Strictly preserve each bone's live local.scale (e.g. XPMSSE 0.8517 hand scale) — never overwrite scale!
        bool Begin(const Arm& a_arm)
        {
            bool fine = true;
            for (std::size_t i = 0; i < kChain; ++i) {
                auto* n = a_arm.b[i];
                if (!n) continue;
                const float liveScale = n->local.scale;
                if (set[i] && Same(n->local, ours[i])) {
                    n->local.rotate = anim[i].rotate;
                    n->local.translate = anim[i].translate;
                    n->local.scale = liveScale;
                } else {
                    anim[i] = n->local;
                }
                fine = fine && Finite(n->local);
            }
            return fine;
        }
        void End(const Arm& a_arm)
        {
            bool fine = true;
            for (auto* n : a_arm.b) fine = fine && (!n || Finite(n->local));
            for (std::size_t i = 0; i < kChain; ++i) {
                auto* n = a_arm.b[i];
                if (!n) continue;
                if (!fine) {   // never a broken arm: the animation's (preserving live scale)
                    n->local.rotate = anim[i].rotate;
                    n->local.translate = anim[i].translate;
                }
                ours[i] = n->local;
                set[i] = true;
            }
        }
        // Let go: the bones back to the animation's, where nothing has moved them since (preserving live scale).
        void Release(const Arm& a_arm)
        {
            for (std::size_t i = 0; i < kChain; ++i) {
                if (auto* n = a_arm.b[i]; n && set[i] && Same(n->local, ours[i])) {
                    n->local.rotate = anim[i].rotate;
                    n->local.translate = anim[i].translate;
                }
                set[i] = false;
            }
        }
    };

    // Two-bone IK: the upper arm and forearm turned so the wrist reaches a_target, the elbow toward a_pole.
    inline bool Reach(const Arm& a_arm, const P3& a_target, const P3& a_pole)
    {
        auto *upper = a_arm.b[1], *fore = a_arm.b[4], *hand = a_arm.b[kHand];
        if (!upper || !fore || !hand) return false;
        const bool foreHangs = Below(fore, upper), handHangs = Below(hand, fore);   // (extended skeletons have nodes in between)
        const auto S = upper->world.translate, E0 = fore->world.translate, W0 = hand->world.translate;
        const float l1 = Len(E0 - S), l2 = Len(W0 - E0);
        if (!(l1 >= 1.0f) || !(l2 >= 1.0f)) return false;
        const auto toT = a_target - S;
        const float d = std::clamp(Len(toT), std::abs(l1 - l2) + 0.5f, (l1 + l2) * 0.985f);   // (never quite straight)
        const auto n = Unit(toT);
        const auto T = S + n * d;
        const float a = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d), h = std::sqrt(std::max(l1 * l1 - a * a, 0.0f));
        const auto p = Unit(a_pole - n * Dot(a_pole, n), P3{ 0.0f, 0.0f, -1.0f });
        const auto E = S + n * a + p * h;
        const auto turnUpper = Between(Unit(E0 - S), Unit(E - S));
        TurnWorld(upper, turnUpper);
        if (!foreHangs) Carry(fore, S, turnUpper);
        if (!handHangs && !Below(hand, upper)) Carry(hand, S, turnUpper);
        const auto E1 = fore->world.translate, W1 = hand->world.translate;
        const auto turnFore = Between(Unit(W1 - E1), Unit(T - E1));
        TurnWorld(fore, turnFore);
        if (!handHangs) Carry(hand, E1, turnFore);
        return true;
    }

    // The hand's frame: where the fingers point (to the middle knuckle) and which way the palm faces.
    struct HandFrame
    {
        P3 fingers, palm;
    };
    inline std::optional<HandFrame> FrameOf(const Arm& a_arm)
    {
        auto *hand = a_arm.b[kHand], *index = a_arm.Finger(1, 0), *middle = a_arm.Finger(2, 0), *pinky = a_arm.Finger(4, 0);
        if (!hand || !index || !middle || !pinky) return std::nullopt;
        const auto fingers = Unit(middle->world.translate - hand->world.translate);
        // The way a hand is made: from the pinky to the index, fingers ahead, the palm is to one side on a right hand and
        // to the other on a left one (tests/live/arm.cpp checks it against the way a resting hand's fingers curl).
        auto palm = Unit(Cross(index->world.translate - pinky->world.translate, fingers));
        if (!a_arm.right) palm = palm * -1.0f;
        return HandFrame{ fingers, palm };
    }
    // Turns the hand so its fingers point along a_fingers and its palm faces a_palm.
    inline void Orient(const Arm& a_arm, const P3& a_fingers, const P3& a_palm)
    {
        const auto now = FrameOf(a_arm);
        if (!now) return;
        const auto f0 = now->fingers, p0 = Unit(now->palm - f0 * Dot(now->palm, f0));
        const auto f1 = Unit(a_fingers), p1 = Unit(a_palm - f1 * Dot(a_palm, f1), Cross(f1, P3{ 0.0f, 0.0f, 1.0f }));
        TurnWorld(a_arm.b[kHand], FromColumns(f1, p1, Cross(f1, p1)) * FromColumns(f0, p0, Cross(f0, p0)).Transpose());
    }
    // How far the hand is rolled about the forearm, past what the animation had: shared out along the forearm, as a real
    // one turns, instead of all of it wrung at the wrist. Forearm twist is capped around 80 degrees and residual wrist
    // twist stays well within 60 degrees; any excess on extreme turns is clamped cleanly and reported in a_clampRot.
    inline float Unwring(const Arm& a_arm, const RE::NiTransform& a_animHand, float a_maxForeTwist = 0.0f, float a_maxTotalTwist = 0.0f, M3* a_clampRot = nullptr)
    {
        if (a_clampRot) *a_clampRot = M3{};
        auto *fore = a_arm.b[4], *hand = a_arm.b[kHand];
        if (!fore || !hand || !hand->parent) return 0.0f;
        auto keep = hand->world.rotate;
        const auto axis = Unit(hand->world.translate - fore->world.translate);
        const auto q = keep * (hand->parent->world.rotate * a_animHand.rotate).Transpose();
        // the turn's part about the axis: where it takes a direction square to it
        const auto side = Unit(Cross(axis, std::abs(axis.z) < 0.9f ? P3{ 0.0f, 0.0f, 1.0f } : P3{ 1.0f, 0.0f, 0.0f }));
        const auto moved = q * side;
        const auto flat = moved - axis * Dot(moved, axis);
        if (Len(flat) < 0.05f) return 0.0f;
        const float rawRoll = std::atan2(Dot(Cross(side, flat), axis), Dot(side, flat));
        const float totalRoll = a_maxTotalTwist > 0.0f ? std::clamp(rawRoll, -a_maxTotalTwist, a_maxTotalTwist) : rawRoll;
        if (std::abs(totalRoll - rawRoll) > 1e-4f) {
            const auto fix = AxisAngle(axis, totalRoll - rawRoll);
            keep = Square(fix * keep);
            if (a_clampRot) *a_clampRot = fix;
        }
        const float foreRoll = a_maxForeTwist > 0.0f ? std::clamp(totalRoll, -a_maxForeTwist, a_maxForeTwist) : totalRoll;
        const bool hangs = Below(hand, fore);
        TurnWorld(fore, AxisAngle(axis, foreRoll * 0.45f));
        if (auto* t = a_arm.b[5]) TurnWorld(t, AxisAngle(axis, foreRoll * 0.18f));
        if (auto* t = a_arm.b[6]) TurnWorld(t, AxisAngle(axis, foreRoll * 0.36f));
        if (!hangs && std::abs(totalRoll - rawRoll) <= 1e-4f) return foreRoll;
        hand->local.rotate = Square(hand->parent->world.rotate.Transpose() * keep);
        Refresh(hand);
        return foreRoll;
    }

    // A finger's three joints bent toward the palm (radians, each on top of the last) and spread toward the index side.
    struct Bend
    {
        float a = 0.0f, b = 0.0f, c = 0.0f, spread = 0.0f;
    };
    constexpr float kTip = 1.9f;   // fallback distal length at scale 1 when Finger11/12 is absent
    // 2.9.5: Measure real index-finger distal phalanx length directly from this skeleton's Finger11->Finger12 segment
    // so XPMSSE's 0.8517 female hand scale (real distal ~1.17 u vs hardcoded 1.90 u) lands dead-on the glass!
    inline float IndexTipLen(const Arm& a_arm, float a_scale)
    {
        auto *b1 = a_arm.Finger(1, 1), *b2 = a_arm.Finger(1, 2);
        if (b1 && b2) {
            const float seg = Len(b2->world.translate - b1->world.translate);
            if (seg > 0.4f && seg < 6.0f && std::isfinite(seg)) return seg * 0.85f;
        }
        const float hs = a_arm.b[kHand] && a_arm.b[kHand]->world.scale > 0.1f ? a_arm.b[kHand]->world.scale : a_scale;
        return 1.55f * hs;
    }
    // Fingers 1 to 4 (index to pinky); gives where the index finger's real tip is.
    inline P3 Fingers(const Arm& a_arm, const std::array<Bend, 4>& a_bends, float a_scale)
    {
        P3 tip = a_arm.b[kHand] ? a_arm.b[kHand]->world.translate : P3{};
        const auto frame = FrameOf(a_arm);
        if (!frame) return tip;
        const float hand = a_arm.right ? 1.0f : -1.0f;
        const float tipLen = IndexTipLen(a_arm, a_scale);
        for (int f = 1; f <= 4; ++f) {
            const auto& bend = a_bends[static_cast<std::size_t>(f - 1)];
            const auto base = AxisAngle(frame->palm, bend.spread * hand) * frame->fingers;
            const auto axis = Cross(base, frame->palm);
            const float to[3] = { bend.a, bend.a + bend.b, bend.a + bend.b + bend.c };
            P3 before{};
            for (int j = 0; j < 3; ++j) {
                auto* bone = a_arm.Finger(f, j);
                if (!bone) break;
                auto* next = j < 2 ? a_arm.Finger(f, j + 1) : nullptr;
                const auto want = Unit(AxisAngle(axis, to[j]) * base);
                if (next) TurnWorld(bone, Between(Unit(next->world.translate - bone->world.translate), want));
                else if (j == 2) TurnWorld(bone, Between(before, want));   // (it carries on from the joint before)
                if (f == 1) tip = bone->world.translate + want * tipLen;
                before = want;
            }
        }
        return tip;
    }
    // 2.9.5: 3-joint analytical index-finger IK (post-Unwring micro-convergence) — locks the real index fingertip
    // dead-on a_target on SlateScreen (< 0.15 u error) while arching naturally along +a_normal above the glass.
    inline P3 IndexTo(const Arm& a_arm, const P3& a_target, const P3& a_normal, float a_scale)
    {
        auto *b0 = a_arm.Finger(1, 0), *b1 = a_arm.Finger(1, 1), *b2 = a_arm.Finger(1, 2);
        if (!b0 || !b1 || !b2) return a_target;
        const auto N = Unit(a_normal);
        const P3 p0 = b0->world.translate;
        const float l0 = std::max(0.5f * a_scale, Len(b1->world.translate - p0));
        const float l1 = std::max(0.4f * a_scale, Len(b2->world.translate - b1->world.translate));
        const float l2 = IndexTipLen(a_arm, a_scale);
        const float lDist = l1 + l2;
        const auto toT = a_target - p0;
        const float rawD = Len(toT);
        if (!(rawD > 1e-4f)) return b2->world.translate;
        const float maxReach = (l0 + lDist) * 0.995f;
        const float minReach = std::abs(l0 - lDist) + 0.18f * a_scale;
        const float d = std::clamp(rawD, minReach, maxReach);
        const auto dir = toT * (1.0f / rawD);
        // Arch knuckle gently outward along +N (away from glass) so the finger curves downward onto the key pad
        auto pole = N - dir * Dot(N, dir);
        if (Len(pole) < 1e-4f) {
            const auto frame = FrameOf(a_arm);
            pole = frame ? (frame->palm * -1.0f) : P3{ 0.0f, 0.0f, 1.0f };
            pole = pole - dir * Dot(pole, dir);
        }
        pole = Unit(pole, N);
        const float a = (l0 * l0 - lDist * lDist + d * d) / (2.0f * d);
        const float h = std::sqrt(std::max(l0 * l0 - a * a, 0.0f));
        P3 j1Want = p0 + dir * a + pole * h;
        // 2.9.8: Keep middle & distal knuckles cleanly above the contact plane (+N) so 3D fingertip skin never dips through glass
        const float j1N = Dot(j1Want - a_target, N);
        if (j1N < 0.78f * a_scale) j1Want = j1Want + N * (0.78f * a_scale - j1N);
        const auto d0 = Unit(j1Want - p0);
        TurnWorld(b0, Between(Unit(b1->world.translate - b0->world.translate), d0));
        // Second two segments (l1, l2) solve cleanly from actual j1 to a_target with slight arch along +N
        const P3 j1 = b1->world.translate;
        const auto toT1 = a_target - j1;
        const float d1Raw = Len(toT1);
        if (!(d1Raw > 1e-4f)) return b2->world.translate;
        const float d1Clamped = std::clamp(d1Raw, std::abs(l1 - l2) + 0.1f * a_scale, (l1 + l2) * 0.998f);
        const auto dir1 = toT1 * (1.0f / d1Raw);
        auto pole1 = N - dir1 * Dot(N, dir1);
        pole1 = Len(pole1) > 1e-4f ? Unit(pole1) : pole;
        const float a1 = (l1 * l1 - l2 * l2 + d1Clamped * d1Clamped) / (2.0f * d1Clamped);
        const float h1 = std::sqrt(std::max(l1 * l1 - a1 * a1, 0.0f));
        P3 j2Want = j1 + dir1 * a1 + pole1 * h1;
        const float j2N = Dot(j2Want - a_target, N);
        if (j2N < 0.42f * a_scale) j2Want = j2Want + N * (0.42f * a_scale - j2N);
        const auto d1 = Unit(j2Want - j1);
        TurnWorld(b1, Between(Unit(b2->world.translate - j1), d1));
        const P3 j2 = b2->world.translate;
        const auto d2 = Unit(a_target - j2, d1);
        if (Below(b2, b1)) {
            b2->local.rotate = M3{};
            Refresh(b2);
        }
        TurnWorld(b2, Between(d1, d2));
        return j2 + d2 * l2;
    }
    // The last joint of a finger lies along the one before it when the animation leaves the finger straight; its own axis
    // is measured once from the animation's hand, so a finger the animation had curled starts from the truth.
    inline void Straighten(const Arm& a_arm)
    {
        for (int f = 0; f <= 4; ++f) {
            auto *b1 = a_arm.Finger(f, 1), *b2 = a_arm.Finger(f, 2);
            if (!b1 || !b2 || !Below(b2, b1)) continue;
            b2->local.rotate = M3{};
            Refresh(b2);
        }
    }
    inline void Thumb(const Arm& a_arm, const std::array<P3, 3>& a_dirs)
    {
        P3 before{};
        for (int j = 0; j < 3; ++j) {
            auto* bone = a_arm.Finger(0, j);
            if (!bone) return;
            auto* next = j < 2 ? a_arm.Finger(0, j + 1) : nullptr;
            const auto want = Unit(a_dirs[static_cast<std::size_t>(j)]);
            TurnWorld(bone, Between(next ? Unit(next->world.translate - bone->world.translate) : before, want));
            before = want;
        }
    }

    // A device: its middle, the way its screen looks, its top.
    struct Device
    {
        P3 at, normal, up;
    };
    constexpr float kDegToRad = 0.0174532925f, kRadToDeg = 57.2957795f;
    constexpr float kMaxWristFlex = 60.0f * kDegToRad;    // wrist palm/back bend limit (~60 degrees)
    constexpr float kMaxWristCone = 80.0f * kDegToRad;    // combined wrist bend + radial/ulnar cone
    constexpr float kMaxTwist = 80.0f * kDegToRad;        // forearm twist limit (~80 degrees)
    constexpr float kMaxTotalTwist = 120.0f * kDegToRad;  // forearm (80) + wrist assist (40) limit

    // Builds a Device at a_at turned by (yaw, pitch, roll) in degrees away from looking straight at a_face.
    inline Device TurnDevice(const P3& a_at, const P3& a_face, const P3& a_up, float a_yawDeg, float a_pitchDeg, float a_rollDeg)
    {
        const auto N0 = Unit(a_face - a_at, P3{ 0.0f, -1.0f, 0.0f });
        const auto altUp = std::abs(N0.y) < 0.9f ? P3{ 0.0f, 1.0f, 0.0f } : P3{ 1.0f, 0.0f, 0.0f };
        const auto U0 = Unit(a_up - N0 * Dot(a_up, N0), Unit(altUp - N0 * Dot(altUp, N0)));
        const auto R0 = Unit(Cross(N0, U0));
        const auto qYaw = AxisAngle(U0, a_yawDeg * kDegToRad);
        const auto N1 = Unit(qYaw * N0), R1 = Unit(qYaw * R0);
        const auto qPitch = AxisAngle(R1, a_pitchDeg * kDegToRad);
        const auto N2 = Unit(qPitch * N1), U2 = Unit(qPitch * U0);
        const auto U3 = Unit(AxisAngle(N2, a_rollDeg * kDegToRad) * U2);
        return { a_at, N2, U3 };
    }
    // Inverse of TurnDevice: reads (yaw, pitch, roll) in degrees of an actual held Device relative to looking at a_face.
    inline void ReadTurn(const Device& a_dev, const P3& a_face, const P3& a_up, float& a_yawDeg, float& a_pitchDeg, float& a_rollDeg)
    {
        const auto N0 = Unit(a_face - a_dev.at, P3{ 0.0f, -1.0f, 0.0f });
        const auto altUp = std::abs(N0.y) < 0.9f ? P3{ 0.0f, 1.0f, 0.0f } : P3{ 1.0f, 0.0f, 0.0f };
        const auto U0 = Unit(a_up - N0 * Dot(a_up, N0), Unit(altUp - N0 * Dot(altUp, N0)));
        const auto R0 = Unit(Cross(N0, U0));
        const auto N = Unit(a_dev.normal, N0);
        const auto U = Unit(a_dev.up - N * Dot(a_dev.up, N), U0);
        const float sinP = std::clamp(Dot(N, U0), -1.0f, 1.0f);
        const float pitch = std::asin(sinP);
        const float yaw = std::cos(pitch) > 1e-4f ? std::atan2(-Dot(N, R0), Dot(N, N0)) : 0.0f;
        const auto R1 = Unit(AxisAngle(U0, yaw) * R0);
        const auto U2 = Unit(AxisAngle(R1, pitch) * U0);
        const float roll = std::atan2(Dot(U, R1), Dot(U, U2));
        a_yawDeg = yaw * kRadToDeg;
        a_pitchDeg = pitch * kRadToDeg;
        a_rollDeg = roll * kRadToDeg;
    }

    // Turns a_basePole round the shoulder-to-wrist axis by a_elbowRad (positive swings the elbow outward/up symmetrically).
    inline P3 SwingPole(const Arm& a_arm, const P3& a_wrist, const P3& a_basePole, const P3& a_side, float a_elbowRad)
    {
        auto* upper = a_arm.b[1];
        if (!upper || std::abs(a_elbowRad) < 1e-5f) return a_basePole;
        const auto sw = Unit(a_wrist - upper->world.translate, P3{ 0.0f, 1.0f, 0.0f });
        auto perp = a_basePole - sw * Dot(a_basePole, sw);
        if (Len(perp) < 1e-3f) perp = a_side - sw * Dot(a_side, sw);
        if (Len(perp) < 1e-3f) perp = P3{ 0.0f, 0.0f, -1.0f } - sw * sw.z;
        const float signedAngle = a_elbowRad * (a_arm.right ? -1.0f : 1.0f);
        return AxisAngle(sw, signedAngle) * Unit(perp, a_basePole);
    }

    // 2.10.0: Per-NPC, per-hand live skeleton measurement so every phone grip self-calibrates across
    // different hand scales (0.81..1.04+), OBody/RaceMenu morphs, and worn gloves/gauntlets!
    struct HandProfile
    {
        float handScale = 1.0f;
        float palmLen = 5.8f;      // Hand -> middle MCP (Finger20) in world units
        float palmWidth = 4.2f;    // Index MCP (Finger10) -> pinky MCP (Finger40)
        float fingerLen = 4.5f;    // Finger20 -> Finger21 -> Finger22
        float thumbLen = 3.6f;     // Finger00 -> Finger01 -> Finger02
        float upperLen = 22.0f;
        float forearmLen = 21.0f;
        float palmRatio = 1.0f;    // measured palmLen relative to canonical 5.8u * bodyScale
        float palmThick = 0.0f;    // extra palm-normal (+N) clearance for larger hands / cuffed gauntlets
    };
    inline HandProfile MeasureHand(const Arm& a_arm, float a_bodyScale, float a_gloveThick = 0.0f)
    {
        HandProfile hp;
        const float bs = std::max(0.3f, a_bodyScale);
        if (a_arm.b[kHand]) hp.handScale = std::clamp(a_arm.b[kHand]->world.scale, 0.3f, 2.5f);
        if (a_arm.b[1] && a_arm.b[4]) hp.upperLen = Len(a_arm.b[4]->world.translate - a_arm.b[1]->world.translate);
        if (a_arm.b[4] && a_arm.b[kHand]) hp.forearmLen = Len(a_arm.b[kHand]->world.translate - a_arm.b[4]->world.translate);
        if (a_arm.b[kHand] && a_arm.Finger(2, 0)) {
            const float pl = Len(a_arm.Finger(2, 0)->world.translate - a_arm.b[kHand]->world.translate);
            if (pl > 1.5f * bs && pl < 14.0f * bs) hp.palmLen = pl;
        }
        if (a_arm.Finger(1, 0) && a_arm.Finger(4, 0)) {
            const float pw = Len(a_arm.Finger(1, 0)->world.translate - a_arm.Finger(4, 0)->world.translate);
            if (pw > 1.0f * bs && pw < 10.0f * bs) hp.palmWidth = pw;
        }
        if (a_arm.Finger(2, 0) && a_arm.Finger(2, 1) && a_arm.Finger(2, 2)) {
            hp.fingerLen = Len(a_arm.Finger(2, 1)->world.translate - a_arm.Finger(2, 0)->world.translate) +
                           Len(a_arm.Finger(2, 2)->world.translate - a_arm.Finger(2, 1)->world.translate);
        }
        if (a_arm.Finger(0, 0) && a_arm.Finger(0, 1) && a_arm.Finger(0, 2)) {
            hp.thumbLen = Len(a_arm.Finger(0, 1)->world.translate - a_arm.Finger(0, 0)->world.translate) +
                          Len(a_arm.Finger(0, 2)->world.translate - a_arm.Finger(0, 1)->world.translate);
        }
        hp.palmRatio = std::clamp(hp.palmLen / (7.05f * bs), 0.72f, 1.32f);
        const float relScale = hp.handScale / bs;
        hp.palmThick = std::clamp(std::max(0.0f, (relScale - 0.90f) * 1.15f) + a_gloveThick, 0.0f, 0.85f);
        return hp;
    }

    // The device hand round it. The device may end up elsewhere (an arm is only so long, and wrist bend / twist are bounded):
    // what is given back is where it sits in the hand that holds it, in that hand's own axes.
    struct InHand
    {
        P3 at, normal, up;   // hand space
    };
    inline InHand Hold(const Arm& a_arm, const RE::NiTransform& a_animHand, const Device& a_d, const P3& a_side, const P3& a_fwd,
        float a_scale, float a_elbowRad = 0.0f, std::optional<P3> a_pole = std::nullopt, float a_gloveThick = 0.0f)
    {
        const P3 worldUp{ 0.0f, 0.0f, 1.0f };
        const auto hp = MeasureHand(a_arm, a_scale, a_gloveThick);
        const float hS = hp.palmRatio * a_scale;
        auto N = Unit(a_d.normal), U = Unit(a_d.up - N * Dot(a_d.up, N));
        auto A = a_side * -1.0f;   // across it, to the far side
        A = A - N * Dot(A, N);
        A = Unit(A - U * Dot(A, U), Cross(N, U));
        // 2.6.0: a grip worked out on the skeleton's own hand with flesh on its bones (0.6 to 1.1 units about them): its back
        // on the palm and the fingers, their last joints round the far edge onto the bezel, the thumb over the near one.
        // For low or behind-the-back targets (groin, butt) where the arm reaches downward from the shoulder, grip from the
        // phone's top edge (flipping grip U/A by 180 deg while keeping screen normal N and returned upright U unchanged) so
        // the forearm flows naturally into the palm without twisting or hyperflexing the wrist.
        auto Ug = U, Ag = A;
        bool topGrip = false;
        if (a_arm.b[1]) {
            const auto armDir = Unit(a_d.at - a_arm.b[1]->world.translate, P3{ 0.0f, 1.0f, 0.0f });
            const auto fUp = Unit(A * 0.699f + U * 0.711f + N * 0.078f);
            const auto fDown = Unit(A * -0.699f - U * 0.711f + N * 0.078f);
            if (Dot(armDir, fDown) > Dot(armDir, fUp) + 0.35f) {
                Ug = U * -1.0f;
                Ag = A * -1.0f;
                topGrip = true;
            }
        }
        // 2.9.5: Keep held phones strictly upright portrait during normal reading (never let wrist/twist clamps roll U
        // sideways!). Only allow extreme Selfie Studio backwards angles (when requested screen is turned sharply away)
        // to deflect N/U with the wrist clamp.
        const P3 wantedN = N, wantedU = U;
        auto F = Unit(Ag * 0.699f + Ug * 0.711f + N * 0.078f), palm = Unit(N * 0.994f - Ag * 0.111f);
        // 2.10.0 / 2.10.1: Self-calibrated by each NPC's measured palmLen & handScale + glove thickness, shifted away
        // from the thumb thenar mound (Ag 3.75, N 3.60) so the phone never clips into the thumb webbing while all 4
        // fingertips hug the far bezel snugly!
        const auto holdOff = [&](const P3& a_ag, const P3& a_ug, const P3& a_n) {
            return a_ag * (4.15f * hS) + a_ug * (5.25f * hS) + a_n * ((3.15f * hp.palmRatio + hp.palmThick) * a_scale);
        };
        auto wrist = a_d.at - holdOff(Ag, Ug, N);
        const auto basePole = a_pole ? *a_pole : (topGrip ? (a_side * 0.65f - a_fwd * 0.55f + worldUp * 0.15f) : (a_side * 0.75f - worldUp * 0.75f - a_fwd * 0.1f));
        const auto pole = SwingPole(a_arm, wrist, basePole, a_side, a_elbowRad);
        Straighten(a_arm);
        Reach(a_arm, wrist, pole);
        if (auto *fore = a_arm.b[4], *handNode = a_arm.b[kHand]; fore && handNode) {
            const auto foreAxis = Unit(handNode->world.translate - fore->world.translate, F);
            // Clamp palm/back wrist flexion (~60 deg) and total wrist cone (~80 deg)
            bool clamped = false;
            const float flex = std::asin(std::clamp(Dot(foreAxis, palm), -1.0f, 1.0f));
            if (std::abs(flex) > kMaxWristFlex) {
                const auto flexAxis = Cross(palm, foreAxis);
                if (Len(flexAxis) > 1e-5f) {
                    const auto fix = AxisAngle(flexAxis, (flex > 0.0f ? 1.0f : -1.0f) * (std::abs(flex) - kMaxWristFlex));
                    F = Unit(fix * F), palm = Unit(fix * palm);
                    N = Unit(fix * N), U = Unit(fix * U - N * Dot(fix * U, N)), A = Unit(fix * A);
                    Ug = Unit(fix * Ug - N * Dot(fix * Ug, N)), Ag = Unit(fix * Ag);
                    clamped = true;
                }
            }
            const float cone = std::acos(std::clamp(Dot(foreAxis, F), -1.0f, 1.0f));
            if (cone > kMaxWristCone) {
                const auto coneAxis = Cross(F, foreAxis);
                const auto fix = AxisAngle(Len(coneAxis) > 1e-5f ? coneAxis : palm, cone - kMaxWristCone);
                F = Unit(fix * F), palm = Unit(fix * palm);
                N = Unit(fix * N), U = Unit(fix * U - N * Dot(fix * U, N)), A = Unit(fix * A);
                Ug = Unit(fix * Ug - N * Dot(fix * Ug, N)), Ag = Unit(fix * Ag);
                clamped = true;
            }
            if (clamped) {
                wrist = a_d.at - holdOff(Ag, Ug, N);
                Reach(a_arm, wrist, SwingPole(a_arm, wrist, basePole, a_side, a_elbowRad));
            }
        }
        Orient(a_arm, F, palm);
        M3 twistFix{};
        Unwring(a_arm, a_animHand, kMaxTwist, kMaxTotalTwist, &twistFix);
        const bool twistClamped = std::abs(twistFix.entry[0][0] - 1.0f) > 1e-4f || std::abs(twistFix.entry[1][1] - 1.0f) > 1e-4f || std::abs(twistFix.entry[2][2] - 1.0f) > 1e-4f;
        if (twistClamped && a_pole == std::nullopt) {
            // Only let extreme Selfie Studio angles (no readPole) deflect the device with forearm twist clamp
            N = Unit(twistFix * N);
            U = Unit(twistFix * U - N * Dot(twistFix * U, N));
            A = Unit(twistFix * A);
            Ug = Unit(twistFix * Ug - N * Dot(twistFix * Ug, N));
            Ag = Unit(twistFix * Ag);
        }
        // For casual reading (a_pole supplied), keep screen strictly upright portrait (no sideways tilt/roll!)
        if (a_pole.has_value()) {
            N = wantedN;
            U = Unit(wantedU - N * Dot(wantedU, N), wantedU);
        }
        const auto& hand = a_arm.b[kHand]->world;
        const auto at = (twistClamped && !a_pole.has_value()) ? (hand.translate + holdOff(Ag, Ug, N)) : (a_d.at + (hand.translate - wrist));
        Fingers(a_arm, { Bend{ 0.125f, 0.0f, 0.05f, 0.045f }, Bend{ 0.227f, 0.023f, 0.789f, 0.019f }, Bend{ 0.255f, 0.056f, 0.804f, -0.159f }, Bend{ 0.129f, 0.102f, 0.756f, -0.251f } }, a_scale);
        // 2.10.1: Thumb rests cleanly up and slightly outward along the outside of the near bezel (zero bezel/glass clip)
        Thumb(a_arm, { Ug * 0.86f - Ag * 0.44f + N * 0.26f, Ug * 0.88f - Ag * 0.22f + N * 0.42f, Ug * 0.82f - Ag * 0.05f + N * 0.56f });
        const auto inv = hand.rotate.Transpose();
        const float s = hand.scale > 0.01f ? hand.scale : 1.0f;
        return { (inv * (at - hand.translate)) / s, inv * N, inv * U };
    }
    // 2.8.8: 3-joint analytical thumb IK — aims the thumb pad tip directly at a_target on SlateScreen
    // while arching gently outward along +a_normal so the thumb clears the bezel cleanly without clipping.
    // Returns the resulting world thumb-tip position.
    inline P3 ThumbTo(const Arm& a_arm, const P3& a_target, const P3& a_normal, const P3& a_up, float a_scale)
    {
        auto *b0 = a_arm.Finger(0, 0), *b1 = a_arm.Finger(0, 1), *b2 = a_arm.Finger(0, 2);
        if (!b0 || !b1 || !b2) return a_target;
        const auto N = Unit(a_normal);
        const auto U = Unit(a_up - N * Dot(a_up, N));
        const P3 p0 = b0->world.translate;
        const float l0 = std::max(0.6f * a_scale, Len(b1->world.translate - p0));
        const float l1 = std::max(0.5f * a_scale, Len(b2->world.translate - b1->world.translate));
        const float l2 = 1.75f * a_scale;   // distal phalanx to thumb pad tip
        const float lDist = l1 + l2;
        const auto toT = a_target - p0;
        const float rawD = Len(toT);
        if (!(rawD > 1e-4f)) return b2->world.translate;
        const float maxReach = (l0 + lDist) * 0.99f;
        const float minReach = std::abs(l0 - lDist) + 0.25f * a_scale;
        const float d = std::clamp(rawD, minReach, maxReach);
        const auto dir = toT * (1.0f / rawD);
        // Arch pole: strongly +N (well in front of the front glass) with gentle +U so the thumb knuckle bows OVER the
        // side bezel and approaches the glass from above — never slicing through the screen!
        auto pole = N * 0.96f + U * 0.28f;
        pole = pole - dir * Dot(pole, dir);
        pole = Len(pole) > 1e-4f ? Unit(pole) : Unit(Cross(dir, U), N);
        const float a = (l0 * l0 - lDist * lDist + d * d) / (2.0f * d);
        const float h = std::sqrt(std::max(l0 * l0 - a * a, 0.0f));
        P3 mid = p0 + dir * a + pole * h;
        // Enforce minimum +N arch clearance on the middle thumb joint above the glass target plane
        const float midAbove = Dot(mid - a_target, N);
        const float minMidAbove = 1.15f * a_scale;
        if (midAbove < minMidAbove) mid = mid + N * (minMidAbove - midAbove);
        const auto d0 = Unit(mid - p0);
        const auto toEnd = Unit((p0 + dir * d) - mid);
        const auto d1 = Unit(toEnd * 0.84f + N * 0.45f);
        const auto d2 = Unit(toEnd * 0.90f - N * 0.34f);
        TurnWorld(b0, Between(Unit(b1->world.translate - b0->world.translate), d0));
        const P3 j1 = b1->world.translate;
        const auto cur1 = Unit(b2->world.translate - j1);
        const auto want1 = Unit(a_target - j1);
        const auto final1 = Unit(d1 * 0.45f + want1 * 0.55f);
        TurnWorld(b1, Between(cur1, final1));
        const P3 j2 = b2->world.translate;
        const auto final2 = Unit(a_target - j2, d2);
        TurnWorld(b2, Between(final1, final2));
        return j2 + final2 * l2;
    }

    // 2.9.6: Holding the phone outward to show its screen to someone else — anatomically verified palm-forward grip:
    //  - When a right hand is held palm-forward (+N toward viewer, +U up), A = Cross(U, N) points toward the INNER
    //    (thumb) edge (viewer's right) and -A points toward the OUTER (4-finger) edge (viewer's left).
    //  - Wrist sits centered directly behind the lower casing (shifted just 0.55 u toward outer -A, 2.45 u behind screen).
    //  - 4 fingers angle up & slightly outward (-A) behind the back casing and curl cleanly around the OUTER bezel edge (-A).
    //  - Thumb extends cleanly up & inward (+A) gripping the INNER bezel edge (+A) — pinching the phone naturally with
    //    zero glass obstruction and screen normal N / vertical U locked dead-on toward the viewer (0.0 deg yaw/roll!).
    inline InHand HoldShow(const Arm& a_arm, const RE::NiTransform& a_animHand, const Device& a_d, const P3& a_side, const P3& a_fwd, float a_scale, float a_gloveThick = 0.0f)
    {
        const P3 worldUp{ 0.0f, 0.0f, 1.0f };
        const auto hp = MeasureHand(a_arm, a_scale, a_gloveThick);
        const auto N = Unit(a_d.normal);
        const auto U = Unit(a_d.up - N * Dot(a_d.up, N));
        // 2.9.9 / 2.10.0: Hand-calibrated centered palm-forward presentation grip:
        //  - Wrist enters behind the lower-center back casing so the palm cradles the back of the phone squarely.
        //  - 4 fingers rise cleanly behind the back casing hugging the back & inner rim (zero glass occlusion),
        //    while the thumb grips the outer bezel (-A).
        const auto A = a_arm.right ? Unit(Cross(U, N)) : Unit(Cross(N, U));
        auto F = Unit(A * 0.26f + U * 0.96f - N * 0.12f);
        auto palm = Unit(N * 0.88f + U * 0.08f - A * 0.46f);
        const auto wristOff = [&](const P3& a_n, const P3& a_u, const P3& a_a) {
            return (a_u * (4.55f * hp.palmRatio) + a_n * (2.25f * hp.palmRatio + hp.palmThick) + a_a * (1.35f * hp.palmRatio)) * a_scale;
        };
        auto wrist = a_d.at - wristOff(N, U, A);
        const auto pole = a_side * 0.38f - worldUp * 0.90f + a_fwd * 0.18f;
        Straighten(a_arm);
        Reach(a_arm, wrist, pole);
        if (auto *fore = a_arm.b[4], *handNode = a_arm.b[kHand]; fore && handNode) {
            const auto foreAxis = Unit(handNode->world.translate - fore->world.translate, F);
            const float flex = std::asin(std::clamp(Dot(foreAxis, palm), -1.0f, 1.0f));
            if (std::abs(flex) > kMaxWristFlex) {
                const auto flexAxis = Cross(palm, foreAxis);
                if (Len(flexAxis) > 1e-5f) {
                    const auto fix = AxisAngle(flexAxis, (flex > 0.0f ? 1.0f : -1.0f) * (std::abs(flex) - kMaxWristFlex));
                    F = Unit(fix * F), palm = Unit(fix * palm);
                }
            }
            const float cone = std::acos(std::clamp(Dot(foreAxis, F), -1.0f, 1.0f));
            if (cone > kMaxWristCone) {
                const auto coneAxis = Cross(F, foreAxis);
                const auto fix = AxisAngle(Len(coneAxis) > 1e-5f ? coneAxis : palm, cone - kMaxWristCone);
                F = Unit(fix * F), palm = Unit(fix * palm);
            }
        }
        Orient(a_arm, F, palm);
        Unwring(a_arm, a_animHand, kMaxTwist, kMaxTotalTwist);
        const auto& hand = a_arm.b[kHand]->world;
        const auto at = a_d.at + (hand.translate - wrist);
        // Gentle open-cradle back support: fingers rest behind the casing and hug the inner rim (never across glass)
        Fingers(a_arm, { Bend{ 0.10f, 0.24f, 0.38f, 0.05f }, Bend{ 0.12f, 0.26f, 0.42f, 0.01f }, Bend{ 0.14f, 0.28f, 0.44f, -0.03f }, Bend{ 0.16f, 0.30f, 0.44f, -0.07f } }, a_scale);
        // Thumb rests naturally along the outer bezel (-A), balancing the phone cleanly
        Thumb(a_arm, { U * 0.60f - A * 0.76f + N * 0.24f, U * 0.80f - A * 0.56f + N * 0.20f, U * 0.92f - A * 0.32f + N * 0.16f });
        const auto inv = hand.rotate.Transpose();
        const float s = hand.scale > 0.01f ? hand.scale : 1.0f;
        return { (inv * (at - hand.translate)) / s, inv * N, inv * U };
    }

    // 2.8.8: Symmetrical Dual-Grip two-thumb hold for typing / whispers / editing / bidding:
    // Both hands cradle the lower-left & lower-right back casing cleanly while both thumbs use analytical 3-joint IK
    // (ThumbTo) to strike their exact target keys on the glass. Returns the holding hand's InHand transform plus the
    // actual left & right thumb tip positions in world space.
    struct DualResult
    {
        InHand inHand{};
        P3 leftTip{}, rightTip{};
        Device device{};
    };
    inline DualResult HoldDual(const Arm& a_left, const Arm& a_right, const RE::NiTransform& a_animL, const RE::NiTransform& a_animR,
        const Device& a_d, const P3& a_rightV, const P3& a_fwd, float a_scale, float a_bustPush,
        const P3& a_leftThumbTarget, const P3& a_rightThumbTarget, bool a_primaryRight, float a_gloveThick = 0.0f)
    {
        DualResult res;
        const P3 worldUp{ 0.0f, 0.0f, 1.0f };
        const auto N = Unit(a_d.normal);
        const auto U = Unit(a_d.up - N * Dot(a_d.up, N));
        // Screen horizontal axis pointing toward the viewer's right (+a_rightV projected into the screen plane)
        auto R = a_rightV - N * Dot(a_rightV, N);
        R = Unit(R - U * Dot(R, U), Cross(U, N));
        if (Dot(R, a_rightV) < 0.0f) R = R * -1.0f;

        // 2.10.3: True IRL portrait two-handed phone cradle (matching real phone width 4.51u = +-2.25u):
        //  - Wrists hug the lower-left / lower-right side bezels snugly (posR ~ 3.7u, NOT 5.8u floating in empty air!),
        //    with palms cupping the side bezels facing inward & slightly toward the screen.
        //  - All 4 fingers on each hand angle INWARD & UP behind the back casing (F = inward*0.66 + U*0.70 - N*0.28)
        //    with gentle flat supporting bends so all 8 fingers lie cleanly behind the phone's back (zero fingers
        //    curling below the bottom edge or forward in front of the screen!).
        //  - Thumbs sit naturally on the side bezels and arch effortlessly onto the lower keyboard half.
        const auto poseOne = [&](const Arm& arm, const RE::NiTransform& animH, bool isRight, const P3& thumbTarget) -> P3 {
            const float sx = isRight ? 1.0f : -1.0f;
            const auto hp = MeasureHand(arm, a_scale, a_gloveThick);
            const P3 inward = R * (-sx);   // toward the phone centerline from this hand's side
            const float posR = 3.25f + 1.65f * hp.palmRatio;
            const float posU = -(2.75f + 1.35f * hp.palmRatio);
            const float posN = -(2.05f + 0.55f * hp.palmRatio + hp.palmThick);
            auto F = Unit(inward * 0.10f + U * 0.90f - N * 0.42f);
            auto palm = Unit(inward * 0.44f + N * 0.86f + U * 0.20f);
            const auto wristOff = (R * (posR * sx) + U * posU + N * posN) * a_scale;
            auto wrist = a_d.at + wristOff;
            // Elbows rest comfortably beside & slightly behind the outer ribcage, clear of any bust size
            const auto pole = R * (sx * (0.54f + 0.18f * a_bustPush)) - worldUp * 0.78f - a_fwd * 0.38f;
            Straighten(arm);
            Reach(arm, wrist, pole);
            if (auto *fore = arm.b[4], *handNode = arm.b[kHand]; fore && handNode) {
                const auto foreAxis = Unit(handNode->world.translate - fore->world.translate, F);
                const float flex = std::asin(std::clamp(Dot(foreAxis, palm), -1.0f, 1.0f));
                if (std::abs(flex) > kMaxWristFlex) {
                    const auto flexAxis = Cross(palm, foreAxis);
                    if (Len(flexAxis) > 1e-5f) {
                        const auto fix = AxisAngle(flexAxis, (flex > 0.0f ? 1.0f : -1.0f) * (std::abs(flex) - kMaxWristFlex));
                        F = Unit(fix * F), palm = Unit(fix * palm);
                    }
                }
                const float cone = std::acos(std::clamp(Dot(foreAxis, F), -1.0f, 1.0f));
                if (cone > kMaxWristCone) {
                    const auto coneAxis = Cross(F, foreAxis);
                    const auto fix = AxisAngle(Len(coneAxis) > 1e-5f ? coneAxis : palm, cone - kMaxWristCone);
                    F = Unit(fix * F), palm = Unit(fix * palm);
                }
            }
            Orient(arm, F, palm);
            Unwring(arm, animH, kMaxTwist, kMaxTotalTwist);
            // Gentle flat back-casing support: all 8 fingers lie cleanly behind the back of the phone (N < -0.5u)
            Fingers(arm, {
                Bend{ 0.18f, 0.24f, 0.16f, 0.06f },
                Bend{ 0.20f, 0.26f, 0.18f, 0.02f },
                Bend{ 0.23f, 0.29f, 0.20f, -0.02f },
                Bend{ 0.26f, 0.32f, 0.22f, -0.06f }
            }, a_scale);
            return ThumbTo(arm, thumbTarget, N, U, a_scale);
        };

        res.leftTip = poseOne(a_left, a_animL, false, a_leftThumbTarget);
        res.rightTip = poseOne(a_right, a_animR, true, a_rightThumbTarget);

        const Arm& primary = a_primaryRight ? a_right : a_left;
        const auto& hand = primary.b[kHand]->world;
        const auto inv = hand.rotate.Transpose();
        const float s = hand.scale > 0.01f ? hand.scale : 1.0f;
        res.device = { a_d.at, N, U };
        res.inHand = { (inv * (a_d.at - hand.translate)) / s, inv * N, inv * U };
        return res;
    }
    // 2.9.1 / 2.9.2: Natural relaxed standing-at-side rest pose for the free arm during Single-Grip phone use
    // whenever the underlying idle animation tucks the free hand behind the back, on the hip, or inside the torso.
    inline void RestFreeArm(const Arm& a_arm, const RE::NiTransform& a_animHand, const P3& a_chest, const P3& a_freeSide,
        const P3& a_fwd, const P3& a_up, float a_scale, float a_bustPush)
    {
        const auto wrist = a_chest + (a_freeSide * (15.5f + 2.6f * a_bustPush) + a_fwd * 6.0f - a_up * 21.0f) * a_scale;
        const auto pole = a_freeSide * 0.68f - a_up * 0.66f - a_fwd * 0.32f;
        const auto F = Unit(a_up * -0.92f + a_fwd * 0.30f - a_freeSide * 0.16f);
        const auto palm = Unit(a_freeSide * -0.88f + a_fwd * 0.34f + a_up * 0.22f);
        Straighten(a_arm);
        Reach(a_arm, wrist, pole);
        Orient(a_arm, F, palm);
        Unwring(a_arm, a_animHand, kMaxTwist, kMaxTotalTwist);
        Fingers(a_arm, { Bend{ 0.32f, 0.42f, 0.28f, 0.03f }, Bend{ 0.36f, 0.46f, 0.32f, 0.0f }, Bend{ 0.42f, 0.50f, 0.35f, -0.03f }, Bend{ 0.48f, 0.54f, 0.38f, -0.06f } }, a_scale);
        Thumb(a_arm, { F * 0.72f + a_fwd * 0.55f - a_freeSide * 0.25f, F * 0.82f + a_fwd * 0.42f - a_freeSide * 0.25f, F * 0.88f + a_fwd * 0.28f - a_freeSide * 0.20f });
    }
    // The other hand at its screen: the index finger's tip at a_touch (a_lift off the glass already in it), the palm to it.
    // 2.9.3: Restored v2.8.7 approach vector, wrist offset, and forward ribside elbow pole so the tapping hand lands
    // squarely on the glass without floating off the screen or pulling the elbow backward into tapUnsafe.
    inline bool Tap(const Arm& a_arm, const RE::NiTransform& a_animHand, const Device& a_d, const P3& a_touch, const P3& a_side,
        float a_scale, const P3& a_fwd = { 0.0f, 0.0f, 0.0f }, float a_bustPush = 0.0f)
    {
        const P3 worldUp{ 0.0f, 0.0f, 1.0f };
        const auto N = Unit(a_d.normal), U = Unit(a_d.up - N * Dot(a_d.up, N));
        auto A = a_side * -1.0f;   // from the device's hand toward the tapping arm's own shoulder
        A = A - N * Dot(A, N);
        A = Unit(A - U * Dot(A, U), Cross(N, U));
        const auto H = Unit(A * -0.78f + U * 0.46f + N * 0.08f);
        const auto pole = a_side * -(0.38f + 0.12f * a_bustPush) - worldUp * 0.92f + a_fwd * 0.10f;
        const std::array<Bend, 4> bends{ Bend{ 0.42f, 0.72f, 0.35f, 0.0f }, Bend{ 1.15f, 1.35f, 0.9f, 0.0f }, Bend{ 1.2f, 1.35f, 0.9f, 0.0f }, Bend{ 1.25f, 1.35f, 0.9f, 0.0f } };
        auto wrist = a_touch - H * (10.0f * a_scale) + N * (2.8f * a_scale);
        P3 tip{};
        Straighten(a_arm);
        for (int i = 0; i < 2; ++i) {   // the second time with the finger's own length
            if (!Reach(a_arm, wrist, pole)) return false;
            Orient(a_arm, H, N * -1.0f);
            if (i == 0) tip = Fingers(a_arm, bends, a_scale);
            else tip = tip + (a_arm.b[kHand]->world.translate - wrist);
            if (i == 0) {
                const auto off = tip - a_arm.b[kHand]->world.translate;   // the hand's turn stays, so this does too
                wrist = a_touch - off;
                tip = a_touch;
            }
        }
        Unwring(a_arm, a_animHand);
        // 2.9.5: Post-Unwring 3-joint analytical index-finger IK micro-convergence so the real index fingertip lands
        // dead-on the exact key/character on SlateScreen (< 0.15 u) on every skeleton & hand scale!
        IndexTo(a_arm, a_touch, N, a_scale);
        Thumb(a_arm, { H * 0.75f - U * 0.45f + N * 0.15f, H * 0.95f - U * 0.15f - N * 0.05f, H * 0.97f - U * 0.05f - N * 0.15f });
        return true;
    }

    // Which way the body faces and where its chest is, from the bones that are drawn (the shoulders and the upper
    // spine), not from where the game says the character stands: the two part when they turn, run, sit down or get up.
    struct Body
    {
        P3 chest, fwd, right;
        float bust = 10.0f;      // how far ahead of the chest bone the body reaches there
        float scale = 1.0f;
        float pitchDeg = 0.0f;   // spine Pelvis->Spine2 pitch (+ forward lean, - backward recline)
        float tiltDeg = 0.0f;    // total spine angle from vertical (degrees; ~90 when lying flat)
        float rollDeg = 0.0f;    // shoulder-line tilt from horizontal (degrees)
        float headFwd = 0.0f;    // head overhang ahead of Spine2 (unscaled units)
        float headUp = 20.0f;    // head height above Spine2 (unscaled units)
        bool hasSpine = false;
        bool hasHead = false;
    };
    inline std::optional<Body> BodyOf(RE::NiAVObject* a_root, const Arm& a_r, const Arm& a_l)
    {
        auto* spine = Bone(a_root, "NPC Spine2 [Spn2]");
        if (!spine || !a_r.b[1] || !a_l.b[1]) return std::nullopt;
        FreshUpTo(a_root, spine);
        FreshUpTo(a_root, a_r.b[1]);
        FreshUpTo(a_root, a_l.b[1]);
        const P3 up{ 0.0f, 0.0f, 1.0f };
        Body b;
        b.scale = std::clamp(spine->world.scale, 0.3f, 3.0f);
        b.chest = spine->world.translate;
        const auto across3d = a_r.b[1]->world.translate - a_l.b[1]->world.translate;
        auto across = across3d;
        across.z = 0.0f;
        if (!(Len(across) > 2.0f)) return std::nullopt;   // lying on a side: no telling
        b.right = Unit(across);
        b.fwd = Cross(up, b.right);
        if (const float fullAcross = Len(across3d); fullAcross > 2.0f && std::isfinite(fullAcross)) {
            b.rollDeg = std::asin(std::clamp(std::abs(across3d.z) / fullAcross, 0.0f, 1.0f)) * kRadToDeg;
        }
        if (auto* pelv = Bone(a_root, "NPC Pelvis [Pelv]")) {
            FreshUpTo(a_root, pelv);
            const auto spineVec = b.chest - pelv->world.translate;
            if (const float sl = Len(spineVec); sl > 2.0f * b.scale && std::isfinite(sl)) {
                const auto sd = spineVec * (1.0f / sl);
                const float upDot = std::clamp(Dot(sd, up), -1.0f, 1.0f);
                const float fwdDot = Dot(sd, b.fwd);
                b.tiltDeg = std::acos(upDot) * kRadToDeg;
                b.pitchDeg = std::atan2(fwdDot, upDot) * kRadToDeg;
                b.hasSpine = true;
            }
        }
        if (auto* head = Bone(a_root, "NPC Head [Head]")) {
            FreshUpTo(a_root, head);
            const auto hOff = head->world.translate - b.chest;
            if (std::isfinite(hOff.x + hOff.y + hOff.z)) {
                b.headFwd = Dot(hOff, b.fwd) / b.scale;
                b.headUp = hOff.z / b.scale;
                b.hasHead = true;
            }
        }
        bool has3ba = false;
        for (const char* n : { "NPC L Breast", "NPC R Breast", "NPC L Breast01", "NPC R Breast01" }) {
            auto* bone = Bone(a_root, n);
            if (!bone) continue;
            FreshUpTo(a_root, bone);
            const float ahead = Dot(bone->world.translate - b.chest, b.fwd) + 5.5f * b.scale;
            if (std::isfinite(ahead)) b.bust = std::max(b.bust, std::min(ahead, 25.0f * b.scale));
        }
        for (const char* n : { "L Breast01", "R Breast01", "L Breast02", "R Breast02", "L Breast03", "R Breast03" }) {
            auto* bone = Bone(a_root, n);
            if (!bone) continue;
            has3ba = true;
            FreshUpTo(a_root, bone);
            const float ahead = Dot(bone->world.translate - b.chest, b.fwd) + 7.5f * b.scale;
            if (std::isfinite(ahead)) b.bust = std::max(b.bust, std::min(ahead, 25.0f * b.scale));
        }
        // 3BA/OBody morphs push the bust mesh forward even when physics bones stay near their default origin.
        if (has3ba) b.bust = std::max(b.bust, 15.0f * b.scale);
        return b;
    }

    // Whether the actor's torso posture is unsuitable for casually holding/reading a device in front of the chest
    // (table/rail leaning, chair napping, praying, hunched over, laying down supine/sideways).
    // Upright standing, walking, jogging, upright chair sitting, and upright back-to-wall leaning all pass.
    // a_gazing: true while Oculory's own ArmPose::Look is actively tilting the head down toward the device (skip
    // headFwd/headUp checks so looking down at the phone never triggers a false "they are bent over" put-away loop).
    inline const char* PostureReason(const Body& a_b, bool a_furniture = false, bool a_grace = false, bool a_gazing = false)
    {
        const float maxSupine = a_furniture ? 52.0f : 55.0f;
        const float maxFwd = a_grace ? 33.0f : (a_furniture ? 20.0f : 25.0f);
        const float maxBack = a_grace ? -32.0f : (a_furniture ? -24.0f : -28.0f);
        const float maxRoll = a_grace ? 28.0f : (a_furniture ? 22.0f : 24.0f);
        const float maxTilt = a_grace ? 35.0f : (a_furniture ? 27.0f : 30.0f);
        const float maxHeadFwd = a_grace ? 15.5f : (a_furniture ? 12.5f : 14.5f);
        const float minHeadUp = a_grace ? 10.0f : (a_furniture ? 11.5f : 10.5f);
        if (a_b.hasSpine && a_b.tiltDeg > maxSupine) return "they are lying down";
        if (a_b.hasSpine && a_b.pitchDeg > maxFwd) return "they are leaning forward";
        if (a_b.hasSpine && a_b.pitchDeg < maxBack) return "they are leaning back";
        if (a_b.rollDeg > maxRoll || (a_b.hasSpine && a_b.tiltDeg > maxTilt)) return "they are leaning sideways";
        if (!a_gazing && a_b.hasHead && (a_b.headFwd > maxHeadFwd || a_b.headUp < minHeadUp)) return "they are bent over";
        return nullptr;
    }

    // Game-thread posture check from the live skeleton; writes Body to a_outBody when valid.
    inline const char* CheckPosture(RE::Actor* a_actor, bool a_furniture = false, Body* a_outBody = nullptr, bool a_gazing = false)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return nullptr;
        const auto r = Find(root, true), l = Find(root, false);
        auto* spine = Bone(root, "NPC Spine2 [Spn2]");
        if (!spine || !r.b[1] || !l.b[1]) return nullptr;
        const auto body = BodyOf(root, r, l);
        if (!body) return "they are lying down";   // shoulders vertical (lying on a side)
        if (a_outBody) *a_outBody = *body;
        return PostureReason(*body, a_furniture, false, a_gazing);
    }

    // ---- the head (2.8.0) ---------------------------------------------------------------------------------------------------
    // What hangs below a bone goes with it as one piece, from wherever it is in the world: hair and veils under physics have
    // their places there and nowhere else (see above), so they are carried, never worked out again from their locals.
    // 2.10.0: When Faster HDT-SMP is active (a_skipSmpChains = true), skip multi-bone HDT-SMP hair/cloth NiNode chains
    // under NPC Head so HDT-SMP simulates Serana's hair smoothly from NPC Head without per-frame teleport impulses!
    inline bool LooksLikeSmpChain(RE::NiAVObject* a_obj)
    {
        auto* n = a_obj ? a_obj->AsNode() : nullptr;
        if (!n) return false;
        const char* nm = n->name.c_str();
        if (nm && *nm) {
            std::string lo(nm);
            for (char& ch : lo) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (lo.find("hair") != std::string::npos || lo.find("hdt") != std::string::npos || lo.find("smp") != std::string::npos ||
                lo.find("ponytail") != std::string::npos || lo.find("braid") != std::string::npos || lo.find("bang") != std::string::npos ||
                lo.find("strand") != std::string::npos || lo.find("tress") != std::string::npos || lo.find("cloth") != std::string::npos ||
                lo.find("cape") != std::string::npos || lo.find("sleeve") != std::string::npos) return true;
        }
        // Any NiNode directly under NPC Head whose child is another NiNode (bone chain) is a physics rig, not a rigid mesh
        for (auto& c : n->GetChildren()) {
            if (auto* co = c.get(); co && co->AsNode()) return true;
        }
        return false;
    }
    inline void CarryBelow(RE::NiAVObject* a_node, const RE::NiTransform& a_by, const RE::NiAVObject* a_but, bool a_skipSmpChains = false)
    {
        auto* node = a_node ? a_node->AsNode() : nullptr;
        if (!node) return;
        for (auto& c : node->GetChildren()) {
            auto* o = c.get();
            if (!o || o == a_but) continue;
            if (a_skipSmpChains && LooksLikeSmpChain(o)) continue;
            o->world = a_by * o->world;
            CarryBelow(o, a_by, a_but, a_skipSmpChains);
        }
    }
    struct HeadMemory
    {
        ArmMemory mem;   // the neck and the head in its first two places
        float turned = 0.0f;
        float eyeYawRad = 0.0f;     // 2.8.8: residual horizontal eye angle (+right, -left) after capped head turn
        float eyePitchRad = 0.0f;   // 2.8.8: residual vertical eye angle (+up, -down) after capped head turn
        float smoothYaw = 0.0f;     // 2.9.6: temporally smoothed body-anchored target yaw (rad)
        float smoothPitch = 0.0f;   // 2.9.6: temporally smoothed body-anchored target pitch (rad)
        bool smoothInit = false;
        P3 smoothFwd{ 0.0f, 1.0f, 0.0f };   // 2.9.9: smoothed horizontal body forward (immune to OAR idle Spine2 sway)
        bool smoothFwdInit = false;
        RE::NiTransform prevNeckWorld{}, prevHeadWorld{};
        bool prevValid = false;
    };
    // 2.8.8 / 2.9.6: Eye-first, head-limited, body-anchored object gaze (zero nodding, zero cloth/sleeve whip):
    // Computes desired (yaw, pitch) purely from the stable spine/chest frame (NPC Spine2) toward a_at, optionally
    // slews smoothly over time (a_dt > 0) so external headtracking/OGaze snaps can NEVER cause head oscillation,
    // turns neck (35%) and head (65%) cleanly to the capped target, outputs residual eye angles, and only carries
    // direct head children (hair/ears — never neck's collar/cloak/sleeve physics siblings!).
    inline bool Look(RE::NiAVObject* a_root, HeadMemory& a_m, const P3& a_ahead, const P3& a_at, float a_dead, float a_most, float a_w,
        bool a_eyeFirst = true, float a_maxDownRad = 0.45f, float a_dt = 0.0f, bool a_skipSmpHair = false)
    {
        auto *neck = Bone(a_root, "NPC Neck [Neck]"), *head = Bone(a_root, "NPC Head [Head]");
        if (!neck || !head || !neck->parent || !Below(head, neck)) return false;
        Arm a;
        a.b[0] = neck, a.b[1] = head;
        const RE::NiTransform headBefore = head->world;
        if (!Finite(headBefore)) return false;
        if (a_w <= 0.0f) {
            a_m.mem.Release(a);
            a_m.smoothInit = false;
            a_m.smoothFwdInit = false;
        } else if (!a_m.mem.Begin(a)) {
            return false;
        }
        FreshUpTo(a_root, head);
        a_m.turned = 0.0f;
        a_m.eyeYawRad = 0.0f;
        a_m.eyePitchRad = 0.0f;
        if (a_w > 0.0f) {
            const float s = std::clamp(head->world.scale, 0.3f, 3.0f);
            const auto face0 = Unit(head->world.rotate * a_ahead);
            const auto up0 = Unit(head->world.translate - neck->world.translate, P3{ 0.0f, 0.0f, 1.0f });
            const auto right0 = Unit(Cross(face0, up0), P3{ 1.0f, 0.0f, 0.0f });
            const auto orthoUp0 = Unit(Cross(right0, face0), up0);
            const auto eyePos0 = head->world.translate + (face0 * 5.0f + orthoUp0 * 3.0f) * s;
            const auto to0 = Unit(a_at - eyePos0, face0);
            const float off = std::acos(std::clamp(Dot(face0, to0), -1.0f, 1.0f));
            if (off < 2.4f) {
                if (a_eyeFirst) {
                    const P3 worldUp{ 0.0f, 0.0f, 1.0f };
                    P3 rawFwd = Unit(P3{ face0.x, face0.y, 0.0f }, P3{ 0.0f, 1.0f, 0.0f });
                    // 2.10.3: Use real shoulder-line torso forward (same as BodyOf — immune to Skyrim Spine2 bone roll!)
                    if (auto *shR = Bone(a_root, "NPC R UpperArm [RUar]"), *shL = Bone(a_root, "NPC L UpperArm [LUar]"); shR && shL) {
                        P3 across = shR->world.translate - shL->world.translate;
                        across.z = 0.0f;
                        if (Len(across) > 2.0f) rawFwd = Unit(Cross(worldUp, Unit(across)), rawFwd);
                    } else if (auto* sp2 = Bone(a_root, "NPC Spine2 [Spn2]")) {
                        const auto spF = sp2->world.rotate * P3{ 0.0f, 1.0f, 0.0f };
                        if (std::hypot(spF.x, spF.y) > 0.15f) rawFwd = Unit(P3{ spF.x, spF.y, 0.0f }, rawFwd);
                    }
                    // 2.9.9: Smooth horizontal body forward (tau = 0.65s; frozen during dt=0 relock) so OAR standing/sitting
                    // torso sway never wags flatFwd or induces subtle sideways head nodding!
                    P3 flatFwd = rawFwd;
                    if (!a_m.smoothFwdInit) {
                        a_m.smoothFwd = rawFwd;
                        a_m.smoothFwdInit = true;
                    } else if (a_dt > 0.0f) {
                        const float fAlpha = 1.0f - std::exp(-std::min(a_dt, 0.1f) / 0.65f);
                        a_m.smoothFwd = Unit(a_m.smoothFwd + (rawFwd - a_m.smoothFwd) * fAlpha, rawFwd);
                    }
                    flatFwd = a_m.smoothFwd;
                    const P3 flatRight = Unit(Cross(flatFwd, worldUp), right0);
                    // Anchor target ray at a head-rotation-invariant eye origin above the neck so turning the head never shifts the goal
                    const P3 anchorEye = neck->world.translate + (flatFwd * 4.5f + worldUp * 9.5f) * s;
                    const P3 toStable = Unit(a_at - anchorEye, flatFwd);
                    // Reject targets behind the torso (> 115 deg off chest forward)
                    if (Dot(toStable, flatFwd) > -0.42f) {
                        const float curYaw = std::atan2(Dot(face0, flatRight), std::max(0.05f, Dot(face0, flatFwd)));
                        const float curPitch = std::asin(std::clamp(Dot(face0, worldUp), -1.0f, 1.0f));
                        const float wantYaw = std::atan2(Dot(toStable, flatRight), std::max(0.05f, Dot(toStable, flatFwd)));
                        const float wantPitch = std::asin(std::clamp(Dot(toStable, worldUp), -1.0f, 1.0f));

                        constexpr float kMaxYaw = 0.96f;    // ~55 deg
                        constexpr float kMaxUp = 0.52f;     // ~30 deg
                        const float maxDown = std::max(0.15f, a_maxDownRad);
                        const float goalYaw = std::clamp(wantYaw, -kMaxYaw, kMaxYaw);
                        const float goalPitch = std::clamp(wantPitch, -maxDown, kMaxUp);
                        float targetYaw = goalYaw, targetPitch = goalPitch;
                        if (a_dt > 0.0f) {
                            if (!a_m.smoothInit) {
                                a_m.smoothYaw = std::clamp(curYaw, -kMaxYaw, kMaxYaw);
                                a_m.smoothPitch = std::clamp(curPitch, -maxDown, kMaxUp);
                                a_m.smoothInit = true;
                            }
                            const float alpha = 1.0f - std::exp(-std::min(a_dt, 0.1f) / 0.14f);
                            a_m.smoothYaw += (goalYaw - a_m.smoothYaw) * alpha;
                            a_m.smoothPitch += (goalPitch - a_m.smoothPitch) * alpha;
                            targetYaw = a_m.smoothYaw;
                            targetPitch = a_m.smoothPitch;
                        } else if (a_m.smoothInit) {
                            targetYaw = a_m.smoothYaw;
                            targetPitch = a_m.smoothPitch;
                        }
                        const float deadYaw = std::min(a_dead, 0.10f);
                        const float deadPitch = std::min(a_dead, 0.06f);
                        const auto trimDead = [](float v, float d) { return std::abs(v) <= d ? 0.0f : (v > 0.0f ? v - d : v + d); };
                        // 2.9.8: Absolute Spine2-anchored head orientation — computes exact world target direction from
                        // Spine2 + (targetYaw, targetPitch) and turns directly to it (35% neck, 65% head) blended by a_w,
                        // completely immune to partial-bone vanilla headtracking / TDM overwrites that caused nodding!
                        const auto wantYawR = AxisAngle(worldUp, -targetYaw);
                        const auto wantFaceDir = Unit(AxisAngle(wantYawR * flatRight, targetPitch) * (wantYawR * flatFwd));
                        const float angOff = std::acos(std::clamp(Dot(face0, wantFaceDir), -1.0f, 1.0f));
                        // 2.9.9: Zero deadzone leak in eye-first mode (0.3 deg floor instead of 3.5 deg) so subtle idle
                        // animation sway never leaks through as small sideways head nodding!
                        constexpr float kMinLock = 0.005f;
                        if (angOff > kMinLock) {
                            const auto spinAxis = Cross(face0, wantFaceDir);
                            if (Len(spinAxis) > 1e-4f) {
                                const float spinAng = angOff * a_w;
                                const auto applyTurn = [&](RE::NiAVObject* a_node, float a_frac) {
                                    const auto rStep = AxisAngle(spinAxis, spinAng * a_frac);
                                    a_node->local.rotate = Square(a_node->parent->world.rotate.Transpose() * (rStep * a_node->world.rotate));
                                    a_node->world = a_node->parent->world * a_node->local;
                                };
                                applyTurn(neck, 0.35f);
                                FreshUpTo(neck, head);
                                applyTurn(head, 0.65f);
                                // 2.10.1: Removed broken head->world.rotate*(0,0,1) roll-fix (on Skyrim's skeleton,
                                // local +Z on NPC Head is the LEFT ear, NOT up — that snapped heads violently left!).
                                a_m.turned = std::hypot(trimDead(targetYaw - curYaw, deadYaw), trimDead(targetPitch - curPitch, deadPitch)) * a_w;
                            }
                        }
                        // Measure exact residual angle from the turned head's eyes to a_at for FaceGen eye tracking!
                        const auto face1 = Unit(head->world.rotate * a_ahead);
                        const auto up1 = Unit(head->world.translate - neck->world.translate, worldUp);
                        const auto right1 = Unit(Cross(face1, up1), flatRight);
                        const auto orthoUp1 = Unit(Cross(right1, face1), up1);
                        const auto eyePos1 = head->world.translate + (face1 * 5.0f + orthoUp1 * 3.0f) * s;
                        const auto to1 = Unit(a_at - eyePos1, face1);
                        a_m.eyeYawRad = std::atan2(Dot(to1, right1), std::max(0.05f, Dot(to1, face1))) * a_w;
                        a_m.eyePitchRad = std::asin(std::clamp(Dot(to1, orthoUp1), -1.0f, 1.0f)) * a_w;
                    }
                } else {
                    const float by = std::min(std::max(0.0f, off - a_dead), a_most) * a_w;
                    const auto axis = Cross(face0, to0);
                    if (by > 1e-3f && Len(axis) > 1e-4f) {
                        const auto turn = [&](RE::NiAVObject* a_node, float a_angle) {
                            a_node->local.rotate = Square(a_node->parent->world.rotate.Transpose() * (AxisAngle(axis, a_angle) * a_node->world.rotate));
                            a_node->world = a_node->parent->world * a_node->local;
                        };
                        turn(neck, by * 0.4f);
                        FreshUpTo(neck, head);
                        turn(head, by * 0.6f);
                        a_m.turned = by;
                    }
                }
            }
            a_m.mem.End(a);
            // 2.10.3: Preserve true previous-frame world transforms on Neck & Head so HDT-SMP hair & DLSS motion
            // vectors never see 1-frame velocity impulses from animation overwrite + relock!
            if (a_dt > 0.0f) {
                neck->previousWorld = a_m.prevValid ? a_m.prevNeckWorld : neck->world;
                head->previousWorld = a_m.prevValid ? a_m.prevHeadWorld : head->world;
                a_m.prevNeckWorld = neck->world;
                a_m.prevHeadWorld = head->world;
                a_m.prevValid = true;
            } else if (a_m.prevValid) {
                neck->previousWorld = a_m.prevNeckWorld;
                head->previousWorld = a_m.prevHeadWorld;
            }
        }
        // 2.9.6 / 2.10.0: Only carry direct non-SMP head children (skip HDT-SMP hair bone chains so hair never shakes!)
        CarryBelow(head, head->world * headBefore.Invert(), nullptr, a_skipSmpHair);
        return true;
    }
}
