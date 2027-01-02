#include "Oculory.h"
#include "ArmPose.h"

#include <array>
#include <cmath>
#include <format>
#include <map>
#include <random>
#include <set>

// SNC:ENAPOSER-POSES SNC:PHP-FACEDATA Poses and faces for NPCs' selfies and the resonance slate (1.14.0).
//
//  - Faces: the face packs of Poser Hotkeys Plus found in Data/SKSE/Plugins/PoserHotKeys/FaceData (Nuance and the
//    like; read at runtime from the player's install, nothing of them is shipped), else Oculory's own few. A pack
//    keeps each face as 32 numbers: the expression (MFG's 0-16) and its strength, 14 modifiers, 16 phonemes, 0-100.
//    They are set on the NPC's face the way MFG and Photo Mode set them, and cleared after.
//  - EnaPoser (Nexus 123007): when EnaPoser.esp is loaded and its Poser Hotkeys list is there, its poses are played on
//    NPCs by their animation event names (what Poser Hotkeys sends), and stopped with IdleForceDefaultState. Only the
//    poses known to suit (a selfie with the phone, taking a photo, reading or typing on a phone) are used, each one
//    checked against the list in the player's install. Its phone appears as the pose's animation object, under the
//    skeleton's AnimObjectL/R node.
//  - Snapped pose (no pose pack): for the frames a selfie is drawn, the plugin sets the arm, hand and fingers itself
//    (two-bone IK on the skeleton's own lengths, finger curls toward the palm), so no animation file is needed.

namespace
{
    using namespace std::chrono_literals;

    struct Face
    {
        std::string name;
        int expression = 7, strength = 0;
        std::array<int, 14> mods{};
        std::array<int, 16> phonemes{};
    };
    std::mutex g_mx;
    std::vector<Face> g_faces;      // the packs' faces, else the built-in ones
    bool g_facesLoaded = false;
    std::string g_facePacks;        // their names, for the menu

    std::set<std::string> g_enaEvents;   // EnaPoser's animation events in the player's install (lower case)
    bool g_enaLoaded = false;
    // Poses to strike for a posed selfie (1.16.0): EnaPoser's standing, kneeling and sitting poses (V-signs, hearts,
    // dance, ballet, figure, its plain ones) and those of the other Poser Hotkeys pose packs installed.
    std::vector<Poses::Pose> g_posing;
    bool g_posingLoaded = false;
    std::map<RE::FormID, std::deque<std::string>> g_recentPoses;   // each NPC's last poses, not struck again soon
    std::map<std::string, char> g_hands;   // lower-case pose event -> 'r' / 'l' (a hand free for the device), '-' (both busy)
    bool g_handsLoaded = false;

    std::filesystem::path GameFolder()
    {
        wchar_t buf[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path();
    }
    std::filesystem::path PoserFolder() { return GameFolder() / L"Data" / L"SKSE" / L"Plugins" / L"PoserHotKeys"; }
    std::filesystem::path HandsPath() { return GameFolder() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"pose_hands.json"; }

    // Oculory's own faces, as Poser Hotkeys keeps them (expression, strength, 14 modifiers, 16 phonemes).
    // Modifiers: blink L/R, brow down L/R, brow in L/R, brow up L/R, look down/left/right/up, squint L/R.
    // Phonemes: Aah, BigAah, BMP, ChJSh, DST, Eee, Eh, FV, I, K, N, Oh, OohQ, R, Th, W.
    const std::vector<Face>& BuiltInFaces()
    {
        static const std::vector<Face> faces = {
            { "smile", 10, 70, { 0, 0, 0, 0, 0, 0, 15, 15, 0, 0, 0, 0, 10, 10 }, { 0, 0, 0, 0, 0, 35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
            { "grin", 10, 90, { 0, 0, 0, 0, 0, 0, 20, 20, 0, 0, 0, 0, 30, 30 }, { 0, 10, 0, 0, 0, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
            { "wink", 10, 70, { 100, 0, 0, 0, 0, 0, 0, 40, 0, 0, 0, 0, 40, 0 }, { 0, 0, 0, 0, 0, 30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
            { "smug", 2, 50, { 0, 0, 0, 0, 0, 0, 60, 0, 0, 0, 0, 0, 0, 40 }, { 0, 0, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
            { "pouty", 7, 40, { 0, 0, 0, 0, 0, 0, 30, 30, 0, 0, 0, 0, 20, 20 }, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 70, 0, 0, 60 } },
            { "surprised", 12, 80, { 0, 0, 0, 0, 0, 0, 70, 70, 0, 0, 0, 0, 0, 0 }, { 0, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 30, 0, 0, 0, 0 } },
        };
        return faces;
    }

    void LoadFaces()   // g_mx held
    {
        if (g_facesLoaded) return;
        g_facesLoaded = true;
        std::error_code ec;
        std::vector<std::string> packs;
        for (const auto& e : std::filesystem::directory_iterator(PoserFolder() / L"FaceData", ec)) {
            if (!e.is_regular_file(ec) || e.path().extension() != L".json") continue;
            try {
                std::ifstream in(e.path(), std::ios::binary);
                const auto j = json::parse(in, nullptr, false, true);
                if (!j.is_object() || !j.contains("intList") || !j["intList"].is_object()) continue;
                int n = 0;
                for (const auto& [name, v] : j["intList"].items()) {
                    if (!v.is_array() || v.size() < 32) continue;
                    Face f;
                    f.name = Util::Lower(name);
                    const auto at = [&](std::size_t i) { return v[i].is_number() ? std::clamp(v[i].get<int>(), 0, 100) : 0; };
                    f.expression = std::clamp(v[0].is_number() ? v[0].get<int>() : 7, 0, 16);
                    f.strength = at(1);
                    for (std::size_t i = 0; i < 14; ++i) f.mods[i] = at(2 + i);
                    for (std::size_t i = 0; i < 16; ++i) f.phonemes[i] = at(16 + i);
                    g_faces.push_back(std::move(f));
                    ++n;
                }
                std::string pack = j.contains("string") && j["string"].is_object() ? j["string"].value("name", std::string{}) : std::string{};
                if (pack.empty()) pack = e.path().stem().string();
                if (n) packs.push_back(std::format("{} ({})", pack, n));
            } catch (...) {}
        }
        for (const auto& p : packs) g_facePacks += (g_facePacks.empty() ? "" : ", ") + p;
        if (g_faces.empty()) {
            g_faces = BuiltInFaces();
            logger::info("Poses: no Poser Hotkeys face pack found; Oculory's own {} faces are used", g_faces.size());
        } else {
            logger::info("Poses: {} faces from Poser Hotkeys face packs: {}", g_faces.size(), g_facePacks);
        }
    }

    // A Poser Hotkeys pose group to a kind of pose by its name: 'u' upper body to the lens (V-signs, hearts), 's'
    // standing, 'k' kneeling, 'g' sitting on the ground; 0 not for a selfie (chairs, beds, props, fights, walking...).
    char KindOfGroup(const std::string& a_group)
    {
        const auto g = Util::Lower(a_group);
        for (const char* no : { "chair", "obj", "bed", "lay", "lie", "lying", "prone", "sex", "combat", "anim", "walk", "run", "horse", "bench",
                 "wall", "lean", "throne", "furniture", "couple", "pair", "duo", "packnames", "etc" }) {
            if (g.find(no) != std::string::npos) return 0;
        }
        const bool upper = g.find("vsign") != std::string::npos || g.find("heart") != std::string::npos || g.find("peace") != std::string::npos ||
                           g.find("selfie") != std::string::npos || g.find("cute") != std::string::npos;
        if (g.find("kneel") != std::string::npos) return upper ? 'u' : 'k';
        if (g.find("sit") != std::string::npos) return upper ? 'u' : 'g';
        if (upper) return 'u';
        if (g.find("stand") != std::string::npos || g.find("dance") != std::string::npos || g.find("ballet") != std::string::npos ||
            g.find("figure") != std::string::npos || g.find("pose") != std::string::npos || g.find("idle") != std::string::npos)
            return 's';
        return 0;
    }

    // Each pose's animation file (1.17.0), from the FNIS lists the packs ship (Nemesis and newer behavior engines read the same lists):
    // "b -h,md Ena_PoseStand_1 Ena_PoseStand_1.hkx" in meshes/actors/character/animations/EnaPoser/FNIS_EnaPoser_List.txt.
    // Phantasm plays such a file on its view of an NPC (the idle hint "file:<path>"), so the poses go into its pictures.
    // Animated-object lines ("o") are left out: their object would be missing.
    std::map<std::string, std::string> AnimFiles()   // g_mx held, once
    {
        std::map<std::string, std::string> out;
        std::error_code ec;
        const auto root = GameFolder() / L"Data" / L"meshes" / L"actors" / L"character" / L"animations";
        for (const auto& dir : std::filesystem::directory_iterator(root, ec)) {
            if (!dir.is_directory(ec)) continue;
            for (const auto& f : std::filesystem::directory_iterator(dir.path(), ec)) {
                const auto name = Util::Lower(f.path().filename().string());
                if (!f.is_regular_file(ec) || !name.starts_with("fnis_") || !name.ends_with("_list.txt")) continue;
                std::ifstream in(f.path());
                std::string line;
                const auto folder = dir.path().filename().string();
                while (std::getline(in, line)) {
                    if (line.size() < 4 || line[0] != 'b' || (line[1] != ' ' && line[1] != '\t')) continue;
                    std::istringstream words(line);
                    std::string type, w1, w2, w3;
                    words >> type >> w1 >> w2 >> w3;
                    const bool opts = w1.starts_with("-");   // "-h,md" options come before the event and the file
                    const std::string ev = opts ? w2 : w1, file = opts ? w3 : w2;
                    if (ev.empty() || !Util::Lower(file).ends_with(".hkx")) continue;
                    out.emplace(Util::Lower(ev), "actors\\character\\animations\\" + folder + "\\" + file);
                }
            }
        }
        return out;
    }

    std::filesystem::path HandsPath();
    // pose_hands.json: what each pose was measured to leave free (2.0.0), so each is measured once.
    void LoadHands()   // g_mx held
    {
        if (g_handsLoaded) return;
        g_handsLoaded = true;
        try {
            std::ifstream in(HandsPath(), std::ios::binary);
            const auto j = json::parse(in, nullptr, false);
            if (!j.is_object()) return;
            const bool screens = j.value("screens", std::string{}) == "2";   // 2.6.0: verdicts on screens from before are not kept: left-hand phones were judged by the right-hand one's angle
            for (const auto& [k, v] : j.items()) {
                if (k == "screens" || (!screens && k.starts_with("screen:"))) continue;
                if (v.is_string() && v.get<std::string>().size() == 1) g_hands[Util::Lower(k)] = v.get<std::string>()[0];
            }
        } catch (...) {}
    }
    void SaveHands()   // g_mx held
    {
        json j = json::object();
        for (const auto& [k, v] : g_hands) j[k] = std::string(1, v);
        j["screens"] = "2";
        std::error_code ec;
        std::filesystem::create_directories(HandsPath().parent_path(), ec);
        const auto tmp = std::filesystem::path(HandsPath().wstring() + L".tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << Util::Dump(j, 1);
        }
        std::filesystem::rename(tmp, HandsPath(), ec);
    }

    void LoadPosing()   // g_mx held
    {
        if (g_posingLoaded) return;
        g_posingLoaded = true;
        const auto files = AnimFiles();
        std::error_code ec;
        std::map<std::string, int> packs;
        for (const auto& e : std::filesystem::directory_iterator(PoserFolder() / L"poserdata", ec)) {
            if (!e.is_regular_file(ec) || e.path().extension() != L".json") continue;
            const bool ena = Util::Lower(e.path().stem().string()) == "enaposer";
            if (ena) {
                auto* dh = RE::TESDataHandler::GetSingleton();
                if (!dh || !dh->LookupModByName("EnaPoser.esp")) continue;
            }
            try {
                std::ifstream in(e.path(), std::ios::binary);
                const auto j = json::parse(in, nullptr, false, true);
                if (!j.is_object() || !j.contains("stringList") || !j["stringList"].is_object()) continue;
                std::string pack = j.contains("string") && j["string"].is_object() ? j["string"].value("name", std::string{}) : std::string{};
                if (pack.empty()) pack = e.path().stem().string();
                for (const auto& [group, list] : j["stringList"].items()) {
                    const char kind = KindOfGroup(group);
                    if (!kind || !list.is_array()) continue;
                    for (const auto& ev : list) {
                        if (!ev.is_string() || ev.get<std::string>().empty()) continue;
                        const auto f = files.find(Util::Lower(ev.get<std::string>()));
                        g_posing.push_back({ ev.get<std::string>(), kind, pack, Util::Lower(group), f == files.end() ? std::string{} : f->second });
                        ++packs[pack];
                    }
                }
            } catch (...) {}
        }
        std::string list;
        for (const auto& [pack, n] : packs) list += (list.empty() ? "" : ", ") + std::format("{} ({})", pack, n);
        const auto withFile = std::count_if(g_posing.begin(), g_posing.end(), [](const Poses::Pose& a_p) { return !a_p.file.empty(); });
        logger::info("Poses: {} poses to strike for selfies{} ({} with their animation file, for Phantasm's pictures)", g_posing.size(),
            list.empty() ? std::string{} : ": " + list, withFile);
    }

    void LoadEna()   // g_mx held
    {
        if (g_enaLoaded) return;
        g_enaLoaded = true;
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh || !dh->LookupModByName("EnaPoser.esp")) return;
        try {
            std::ifstream in(PoserFolder() / L"poserdata" / L"EnaPoser.json", std::ios::binary);
            const auto j = json::parse(in, nullptr, false, true);
            if (!j.is_object() || !j.contains("stringList") || !j["stringList"].is_object()) return;
            for (const auto& [key, list] : j["stringList"].items()) {
                if (!list.is_array() || key == "packnames") continue;
                for (const auto& e : list) {
                    if (e.is_string()) g_enaEvents.insert(Util::Lower(e.get<std::string>()));
                }
            }
        } catch (...) {}
        logger::info("Poses: EnaPoser {}", g_enaEvents.empty() ? "is loaded but its Poser Hotkeys list was not found" : std::format("found ({} poses)", g_enaEvents.size()));
    }

    // ---- the arm's geometry: ArmPose.h ------------------------------------------------------------------------------
    using namespace ArmPose;
    bool ReachArm(RE::NiAVObject* a_root, bool a_right, const RE::NiPoint3& a_target, const RE::NiPoint3& a_pole) { return Reach(Find(a_root, a_right), a_target, a_pole); }
    std::optional<HandFrame> FrameOf(RE::NiAVObject* a_root, bool a_right) { return ArmPose::FrameOf(Find(a_root, a_right)); }

    // Turns the hand so its fingers point along a_fingers and its palm faces a_palm.
    void OrientHand(RE::NiAVObject* a_root, bool a_right, const RE::NiPoint3& a_fingers, const RE::NiPoint3& a_palm)
    {
        auto* hand = Bone(a_root, a_right ? "NPC R Hand [RHnd]" : "NPC L Hand [LHnd]");
        const auto now = FrameOf(a_root, a_right);
        if (!hand || !now) return;
        const auto f0 = now->fingers, p0 = Unit(now->palm - f0 * Dot(now->palm, f0));
        const auto f1 = Unit(a_fingers), p1 = Unit(a_palm - f1 * Dot(a_palm, f1), Cross(f1, RE::NiPoint3{ 0.0f, 0.0f, 1.0f }));
        const auto from = FromColumns(f0, p0, Cross(f0, p0)), to = FromColumns(f1, p1, Cross(f1, p1));
        TurnWorld(hand, to * from.Transpose());
    }

    void SetFingers(RE::NiAVObject* a_root, bool a_right, const std::array<float, 5>& a_bends)
    {
        const auto frame = FrameOf(a_root, a_right);
        if (!frame) return;
        for (int f = 0; f < 5; ++f) {
            const float b = a_bends[static_cast<std::size_t>(f)];
            if (b < 0.0f) continue;   // left as the animation has it
            const char* s = a_right ? "R" : "L";
            auto* base = Bone(a_root, std::format("NPC {} Finger{}0 [{}F{}0]", s, f, s, f).c_str());
            auto* tip = Bone(a_root, std::format("NPC {} Finger{}1 [{}F{}1]", s, f, s, f).c_str());
            if (!base || !tip) continue;
            // straight first (each joint along the finger's own base direction), then bent by b at each joint
            const auto straight = f == 0 ? Unit(tip->world.translate - base->world.translate) : frame->fingers;
            for (int j = 0; j < 3; ++j) {
                auto* bone = Bone(a_root, std::format("NPC {} Finger{}{} [{}F{}{}]", s, f, j, s, f, j).c_str());
                auto* next = Bone(a_root, std::format("NPC {} Finger{}{} [{}F{}{}]", s, f, j + 1, s, f, j + 1).c_str());
                if (!bone || !next) break;
                const auto dir = Unit(next->world.translate - bone->world.translate);
                const auto axis = Cross(straight, frame->palm);
                const auto want = Unit(AxisAngle(axis, b * static_cast<float>(j + 1)) * straight);
                TurnWorld(bone, Between(dir, want));
            }
        }
    }
}

namespace
{
    // ---- 2.0.9: the device arm over whatever the body is doing ---------------------------------------------------------
    // Only the arm (shoulder to finger tips) is set, after the game's animation for the frame, so legs, body and head
    // walk, run, sit or move with a scene as the animation has them. 2.2.0: the device goes before the chest, by the
    // chest's own bones, and the hand goes round the device (ArmPose.h has the geometry and what went wrong before it).
    // Eased in and out.
    struct Quat
    {
        float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;
    };
    Quat ToQuat(const RE::NiMatrix3& m)
    {
        Quat q;
        const float tr = m.entry[0][0] + m.entry[1][1] + m.entry[2][2];
        if (tr > 0.0f) {
            const float s = std::sqrt(tr + 1.0f) * 2.0f;
            q.w = 0.25f * s;
            q.x = (m.entry[2][1] - m.entry[1][2]) / s;
            q.y = (m.entry[0][2] - m.entry[2][0]) / s;
            q.z = (m.entry[1][0] - m.entry[0][1]) / s;
        } else if (m.entry[0][0] > m.entry[1][1] && m.entry[0][0] > m.entry[2][2]) {
            const float s = std::sqrt(1.0f + m.entry[0][0] - m.entry[1][1] - m.entry[2][2]) * 2.0f;
            q.w = (m.entry[2][1] - m.entry[1][2]) / s;
            q.x = 0.25f * s;
            q.y = (m.entry[0][1] + m.entry[1][0]) / s;
            q.z = (m.entry[0][2] + m.entry[2][0]) / s;
        } else if (m.entry[1][1] > m.entry[2][2]) {
            const float s = std::sqrt(1.0f + m.entry[1][1] - m.entry[0][0] - m.entry[2][2]) * 2.0f;
            q.w = (m.entry[0][2] - m.entry[2][0]) / s;
            q.x = (m.entry[0][1] + m.entry[1][0]) / s;
            q.y = 0.25f * s;
            q.z = (m.entry[1][2] + m.entry[2][1]) / s;
        } else {
            const float s = std::sqrt(1.0f + m.entry[2][2] - m.entry[0][0] - m.entry[1][1]) * 2.0f;
            q.w = (m.entry[1][0] - m.entry[0][1]) / s;
            q.x = (m.entry[0][2] + m.entry[2][0]) / s;
            q.y = (m.entry[1][2] + m.entry[2][1]) / s;
            q.z = 0.25f * s;
        }
        return q;
    }
    RE::NiMatrix3 ToMatrix(const Quat& q)
    {
        RE::NiMatrix3 m;
        const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        m.entry[0][0] = 1.0f - 2.0f * (yy + zz), m.entry[0][1] = 2.0f * (xy - wz), m.entry[0][2] = 2.0f * (xz + wy);
        m.entry[1][0] = 2.0f * (xy + wz), m.entry[1][1] = 1.0f - 2.0f * (xx + zz), m.entry[1][2] = 2.0f * (yz - wx);
        m.entry[2][0] = 2.0f * (xz - wy), m.entry[2][1] = 2.0f * (yz + wx), m.entry[2][2] = 1.0f - 2.0f * (xx + yy);
        return m;
    }
    RE::NiMatrix3 Blend(const RE::NiMatrix3& a_from, const RE::NiMatrix3& a_to, float a_t)
    {
        if (a_t >= 0.999f) return a_to;
        if (a_t <= 0.001f) return a_from;
        Quat a = ToQuat(a_from), b = ToQuat(a_to);
        float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
        if (d < 0.0f) b = { -b.w, -b.x, -b.y, -b.z }, d = -d;
        Quat q;
        if (d > 0.9995f) {
            q = { a.w + (b.w - a.w) * a_t, a.x + (b.x - a.x) * a_t, a.y + (b.y - a.y) * a_t, a.z + (b.z - a.z) * a_t };
        } else {
            const float th = std::acos(std::clamp(d, -1.0f, 1.0f)), sn = std::sin(th);
            const float ka = std::sin((1.0f - a_t) * th) / sn, kb = std::sin(a_t * th) / sn;
            q = { a.w * ka + b.w * kb, a.x * ka + b.x * kb, a.y * ka + b.y * kb, a.z * ka + b.z * kb };
        }
        const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
        if (n > 1e-6f) q = { q.w / n, q.x / n, q.y / n, q.z / n };
        return ToMatrix(q);
    }

    void BlendLocal(RE::NiAVObject* a_node, const RE::NiTransform& a_from, float a_t)
    {
        a_node->local.rotate = Blend(a_from.rotate, a_node->local.rotate, a_t);
        a_node->local.translate = a_from.translate + (a_node->local.translate - a_from.translate) * a_t;
    }

    struct ArmHold
    {
        RE::FormID fid = 0;
        Poses::ArmUse use = Poses::ArmUse::Read;
        char hand = 'r';
        float weight = 0.0f;
        float postureW = 1.0f;                   // smooth fade-out if an idle/furniture bends the torso awkwardly
        float tapSafeW = 1.0f;                   // smooth fade-out for the tapping hand alone if it would clip the head/flare awkwardly
        float freeRestW = 0.0f;                  // 2.9.1: smooth rest pose for free arm when underlying idle tucks it behind the back
        bool leaving = false;
        // 2.2.0: from the bones that are drawn (ArmPose::BodyOf): the way the chest faces and where it is, smoothed by a
        // hair (never more than 3 degrees and a centimetre behind), and how far ahead the body reaches there
        float yaw = 0.0f, bust = 10.0f;
        RE::NiPoint3 chest;
        bool framed = false;
        ArmMemory mem[2];                              // 0 the left arm, 1 the right: the animation's, told from ours
        InHand inHand;                                 // the device in the hand that holds it (hand space)
        bool holds = false;
        bool scene = false;                            // 2.6.1: in a scene, held out clear of whoever is there (Scenes::Hold)
        RE::NiPoint3 lens;                             // a selfie's lens (SetArmLens): the device goes just short of it
        bool lensSet = false;
        RE::NiPoint3 showTarget{};                     // ArmUse::Show: viewer's face position to face perpendicularly
        RE::NiPoint3 showSmoothed{};
        bool showTargetSet = false;
        bool showSmoothedSet = false;
        float showRelYaw = 0.0f;                       // signed angle (rad) from chest fwd to viewer (+ right, - left)
        RE::NiPoint3 glideAt{}, glideNormal{};         // smooth glide when switching Read <-> Show
        float glideT = 1.0f;
        AngleCore::Angle angle;                        // Selfie Studio angle profile (SetArmAngle)
        bool angleSet = false;
        bool studio = false;
        Poses::ArmSnapshot snap;
        std::chrono::steady_clock::time_point last{};
        int tap = 0;                                   // the other hand on the screen: 0 not, 1 scrolling (slides, a tap now and then), 2 typing
        float tapW = 0.0f;                             // that hand's own ease in and out
        // 2.8.8: smooth Dual-Grip two-thumb hold transition (0 = single-handed, 1 = dual-grip two-thumb) + 3.5s hysteresis
        float dualW = 0.0f;
        std::chrono::steady_clock::time_point dualHoldUntil{};
        float lastLiftL = 9.0f, lastLiftR = 9.0f;      // independent dual-thumb sound-sync landing trackers
        bool upL = false, fallingL = false, upR = false, fallingR = false;
        float t = 0.0f, phase = 0.0f;                  // seconds held, and a phase of their own (no two tap alike)
        bool quiet = false;                            // 2.8.0: the finger is off the screen (without a live one), and for how long yet
        float quietFor = 0.0f;
        float liveW = 0.0f;                            // 2.1.4: how far the fingertip follows the live screen's script
        std::optional<LiveScreens::Tip> lastTip;       // its last place (eased out from there when the screen goes)
        float lastLift = 9.0f;                         // 2.1.4: the fingertip's height over the glass last frame (units)
        bool up = false, falling = false;              // 2.6.0: it has been up since it last came down; it was on its way down last frame
        int touches = 0;                               // and the times it came down since TakeArmTouches
        RE::NiPointer<RE::NiAVObject> handNode;        // 2.1.6 (ArmDrawn): the device hand, where it was put, their feet
        RE::NiPointer<RE::NiAVObject> otherNode;       // 2.9.4: the free/tapping hand for full both-arm drift telemetry
        RE::NiPoint3 put;
        RE::NiPoint3 putOther;
        float off = 0.0f;                              // the device from where it should be (an arm is only so long)
        float feetZ = 0.0f;
        float lastDualU = 0.0f;
        bool otherFine = true;
        std::uint32_t rescued = 0;                     // 2.9.4: total rescues across all hook sites
        std::array<std::uint32_t, 4> rescueSite{};     // 2.10.3: 0=preMain, 1=postMain, 2=ogaze, 3=beforeDraw
        std::uint32_t rescueLocal = 0, rescueWorld = 0;
        bool reached = false;                          // 2.1.8: the arm's bones took the reach
        bool told = false;
        // 2.8.7: preserve true previous-frame world transforms so multi-pass IK Refresh() never corrupts motion vectors (DLSS 5 NR)
        std::array<RE::NiTransform, kChain> prevHeldWorld{}, prevOtherWorld{};
        bool prevHeldValid = false, prevOtherValid = false;
        // 2.6.0: the meshes the arms' bones move (hands, gloves, sleeves): CarryBounds
        std::vector<RE::NiPointer<RE::BSGeometry>> skins;
        RE::NiAVObject* skinsOf = nullptr;
        std::chrono::steady_clock::time_point skinsAt{};
    };

    void Enclose(RE::NiBound& a_bound, const RE::NiPoint3& a_at, float a_radius)   // the least sphere round both
    {
        if (!(a_bound.radius > 0.0f)) return;   // nothing known of it: left alone
        const auto to = a_at - a_bound.center;
        const float d = Len(to);
        if (!std::isfinite(d) || d + a_radius <= a_bound.radius) return;
        if (d + a_bound.radius <= a_radius) {
            a_bound.center = a_at, a_bound.radius = a_radius;
            return;
        }
        const float radius = (d + a_bound.radius + a_radius) * 0.5f;
        a_bound.center = a_bound.center + to * ((radius - a_bound.radius) / d);
        a_bound.radius = radius;
    }
    // 2.6.0: a mesh is drawn when the sphere the game keeps round it is in view, and that sphere is worked out with the
    // animation, before the arms are put elsewhere here. Standing far off that made no difference; close up, with the
    // hands' own place (on their lap) out of the picture and the device in it, the hands were not drawn at all and the
    // device hung in the air. So the meshes the arms move get a sphere that takes in the arms where they are now.
    void CarryBounds(ArmHold& a_h, RE::NiAVObject* a_root, const Arm& a_one, const Arm& a_two, float a_scale, std::chrono::steady_clock::time_point a_now)
    {
        if (a_h.skinsOf != a_root || a_now - a_h.skinsAt > std::chrono::seconds(2)) {
            a_h.skinsOf = a_root, a_h.skinsAt = a_now;
            a_h.skins.clear();
            RE::BSVisit::TraverseScenegraphGeometries(a_root, [&](RE::BSGeometry* a_geom) {
                auto* skin = a_geom ? a_geom->GetGeometryRuntimeData().skinInstance.get() : nullptr;
                const auto count = skin && skin->bones && skin->skinData ? skin->skinData->GetBoneCount() : 0u;
                for (std::uint32_t i = 0; i < count && i < 512; ++i) {
                    const auto* bone = skin->bones[i];
                    if (!bone) continue;
                    const auto moved = [&](const Arm& a_arm) { return std::find(a_arm.b.begin() + 1, a_arm.b.end(), bone) != a_arm.b.end(); };
                    if (!moved(a_one) && !moved(a_two)) continue;
                    a_h.skins.emplace_back(a_geom);
                    break;
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }
        std::vector<std::pair<RE::NiPoint3, float>> places;
        for (const auto* arm : { &a_one, &a_two }) {
            if (arm->b[kHand]) places.emplace_back(arm->b[kHand]->world.translate, 14.0f * a_scale);   // the hand, fingers and all
            if (arm->b[4]) places.emplace_back(arm->b[4]->world.translate, 12.0f * a_scale);           // the elbow and the sleeve about it
        }
        for (const auto& skin : a_h.skins) {
            for (RE::NiAVObject* o = skin.get(); o; o = o->parent) {
                for (const auto& [at, radius] : places) Enclose(o->worldBound, at, radius);
                if (o == a_root) break;
            }
        }
    }
    // Under g_armMx: an NPC's animation update may not come on the game's main thread.
    std::mutex g_armMx;
    std::vector<ArmHold> g_arms;
    std::atomic<float> g_typePace{ 1.0f };   // 2.6.6: the setting "Typing speed"
    std::atomic<int> g_armCount{ 0 };     // read from every NPC's animation update: nothing to do when 0

    float Smooth(float a_from, float a_to, float a_dt, float a_tau) { return a_from + (a_to - a_from) * (1.0f - std::exp(-a_dt / a_tau)); }
    float SmoothAngle(float a_from, float a_to, float a_dt, float a_tau)
    {
        float d = std::remainder(a_to - a_from, 6.2831853f);
        return a_from + d * (1.0f - std::exp(-a_dt / a_tau));
    }
}

namespace Poses
{
    std::string FacePacks()
    {
        std::scoped_lock lock(g_mx);
        LoadFaces();
        return g_facePacks;
    }

    std::size_t FaceCount()
    {
        std::scoped_lock lock(g_mx);
        LoadFaces();
        return g_faces.size();
    }

    // Faces that suit a selfie, by the names the packs use; any face when a pack has none of them.
    std::string PickSelfieFace()
    {
        static const std::vector<std::string> wanted = { "smile", "grin", "smirk", "smug", "wink", "pouty", "puckered", "charm",
            "allure", "coy", "glee", "joy", "ecstatic", "o", "amazed", "surprised", "feisty", "patronize", "speechless", "yikes" };
        static std::mt19937 rng{ std::random_device{}() };
        std::scoped_lock lock(g_mx);
        LoadFaces();
        std::vector<std::string> options;
        for (const auto& f : g_faces) {
            if (std::find(wanted.begin(), wanted.end(), f.name) != wanted.end()) options.push_back(f.name);
        }
        if (options.empty()) {
            for (const auto& f : g_faces) options.push_back(f.name);
        }
        if (options.empty()) return {};
        return options[std::uniform_int_distribution<std::size_t>(0, options.size() - 1)(rng)];
    }

    // Game thread: a face on the NPC. a_toLens: the eyes kept on a lens in front of them, a little above (the look
    // modifiers of a pack's face aim at the player's camera, not at a phone).
    bool SetFace(RE::Actor* a_actor, const std::string& a_name, bool a_toLens)
    {
        Face face;
        {
            std::scoped_lock lock(g_mx);
            LoadFaces();
            const auto it = std::find_if(g_faces.begin(), g_faces.end(), [&](const Face& f) { return f.name == a_name; });
            if (it == g_faces.end()) return false;
            face = *it;
        }
        auto* data = a_actor ? a_actor->GetFaceGenAnimationData() : nullptr;
        if (!data) return false;
        if (a_toLens) {
            face.mods[8] = 0, face.mods[9] = 0, face.mods[10] = 0;   // look down, left, right
            // 2.8.8: when eye-first object gaze is active, GazeFrames locks eyes accurately onto the exact 3D lens
            const auto eg = Config::Get("wcEyeGaze");
            if (eg.is_boolean() && !eg.get<bool>()) face.mods[11] = std::max(face.mods[11], 20);
            else face.mods[11] = 0;
        }
        data->exprOverride = false;
        data->SetExpressionOverride(static_cast<std::uint32_t>(face.expression), static_cast<float>(face.strength) / 100.0f);
        data->exprOverride = true;
        RE::BSSpinLockGuard guard(data->lock);
        for (std::uint32_t i = 0; i < 14; ++i) data->modifierKeyFrame.SetValue(i, static_cast<float>(face.mods[i]) / 100.0f);
        for (std::uint32_t i = 0; i < 16; ++i) data->phenomeKeyFrame.SetValue(i, static_cast<float>(face.phonemes[i]) / 100.0f);
        return true;
    }

    void ClearFace(RE::Actor* a_actor)
    {
        auto* data = a_actor ? a_actor->GetFaceGenAnimationData() : nullptr;
        if (!data) return;
        data->ClearExpressionOverride();
        data->Reset(0.0f, true, true, true, false);
    }

    void SetMood(RE::Actor* a_actor, const std::string& a_mood)
    {
        auto* data = a_actor ? a_actor->GetFaceGenAnimationData() : nullptr;
        if (!data) return;
        using Frame = RE::BSFaceGenKeyframeMultiple;
        static const std::map<std::string, std::uint32_t> kMoods = { { "angry", Frame::MoodAnger }, { "afraid", Frame::MoodFear }, { "happy", Frame::MoodHappy }, { "sad", Frame::MoodSad },
            { "surprised", Frame::MoodSurprise }, { "puzzled", Frame::MoodPuzzled }, { "disgusted", Frame::MoodDisgusted } };
        const auto it = kMoods.find(a_mood);
        data->exprOverride = false;
        if (it == kMoods.end()) {
            data->ClearExpressionOverride();
            return;
        }
        data->SetExpressionOverride(it->second, 0.7f);
        data->exprOverride = true;
    }

    // Phantasm draws a chosen expression (neutral, and every portrait, too) on the face as it is drawn now, once it has
    // taken off what the game says the face is doing: a glance down or aside, a squint. The game goes on working those
    // out for people whose face it no longer redraws (too far off, not in view), so a glance was taken off a face that
    // never had it: the eyeballs went up and aside in their sockets, and under them one looked into the head. With the
    // game's word for their face at nothing meanwhile there is nothing to take off. Set after the game's own update of
    // the frame and before anything is drawn.
    std::mutex g_restMx;
    std::map<RE::FormID, std::chrono::steady_clock::time_point> g_rest;
    void RestFace(RE::FormID a_actor, float a_seconds)
    {
        if (!a_actor) return;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(a_seconds * 1000.0f));
        std::scoped_lock lock(g_restMx);
        if (a_seconds <= 0.0f) {   // over
            g_rest.erase(a_actor);
            return;
        }
        auto& at = g_rest[a_actor];
        at = std::max(at, until);
    }
    void FaceFrames()
    {
        std::vector<RE::FormID> now;
        {
            std::scoped_lock lock(g_restMx);
            if (g_rest.empty()) return;
            const auto t = std::chrono::steady_clock::now();
            std::erase_if(g_rest, [&](const auto& a_r) { return a_r.second < t; });
            for (const auto& [fid, until] : g_rest) now.push_back(fid);
        }
        for (const auto fid : now) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid);
            auto* data = actor && actor->Is3DLoaded() ? actor->GetFaceGenAnimationData() : nullptr;
            if (!data) continue;
            RE::BSSpinLockGuard guard(data->lock);
            for (auto* frame : { &data->expression3, &data->modifier3, &data->phoneme3 }) {
                for (std::uint32_t i = 0; frame->values && i < frame->count && i < 64; ++i) frame->values[i] = 0.0f;
            }
        }
    }

    bool EnaPoser()
    {
        std::scoped_lock lock(g_mx);
        LoadEna();
        return !g_enaEvents.empty();
    }

    // EnaPoser's poses that suit a use, among those in the player's install (EnaPoser 4.0's numbering; ObjPose 58, 59
    // and 94 are selfies with the phone held up, 60 the same kneeling, 61 and 62 photos taken with both hands, 65 and
    // 98 reading or typing on the phone standing).
    std::vector<std::string> EnaPoses(Use a_use, bool a_all)
    {
        std::vector<std::string> want;
        switch (a_use) {
        case Use::Selfie: want = { "Ena_ObjPose_58", "Ena_ObjPose_59", "Ena_ObjPose_94" }; break;
        case Use::Photo: want = { "Ena_ObjPose_61", "Ena_ObjPose_62" }; break;
        case Use::Typing: want = { "Ena_ObjPose_65", "Ena_ObjPose_98" }; break;
        case Use::Kneel: want = { "Ena_ObjPose_60" }; break;
        }
        std::scoped_lock lock(g_mx);
        LoadEna();
        std::erase_if(want, [](const std::string& e) { return !g_enaEvents.contains(Util::Lower(e)); });
        if (!a_all) {
            LoadHands();
            std::erase_if(want, [](const std::string& e) {
                const auto it = g_hands.find("screen:" + Util::Lower(e));
                return it != g_hands.end() && it->second == 'o';
            });
        }
        return want;
    }

    bool NoteScreen(const std::string& a_pose, float a_toFace)
    {
        if (a_pose.empty()) return false;
        const bool away = a_toFace < 0.15f;
        std::scoped_lock lock(g_mx);
        LoadHands();
        auto& v = g_hands["screen:" + Util::Lower(a_pose)];
        const char next = !away ? 'i' : v == '1' || v == 'o' ? 'o' : '1';
        if (v != next) {
            v = next;
            SaveHands();
            logger::info("Poses: {}'s screen looks {} ({:.2f}){}", a_pose, away ? "away from their own face" : "at their own face", a_toFace, next == 'o' ? ": not used for typing, reading or pictures any more" : "");
        }
        return away;
    }

    bool Play(RE::Actor* a_actor, const std::string& a_event)
    {
        return a_actor && !a_event.empty() && a_actor->NotifyAnimationGraph(a_event);
    }

    // 2.0.9: an idle by its editor id (the game's own idles keep theirs), played through the AI as the console's
    // playidle does, else its event; or, when no idle has that id, the name sent as an animation event. False when the
    // animation graph takes none of it.
    // 2.1.1: the idles of the load order whose editor id has one of these words (the menu's smack animations), sorted,
    // read once a session: the game keeps the editor ids of idles (PlayIdle finds them the same way)
    std::vector<std::string> IdlesLike(const std::vector<std::string>& a_words)
    {
        static std::mutex mx;
        static std::map<std::string, std::vector<std::string>> cache;
        std::string key;
        for (const auto& w : a_words) key += Util::Lower(w) + ",";
        std::scoped_lock lock(mx);
        if (const auto it = cache.find(key); it != cache.end()) return it->second;
        std::set<std::string> found;
        auto [map, formLock] = RE::TESForm::GetAllForms();
        {
            RE::BSReadLockGuard guard(formLock);
            if (map) {
                for (auto& [id, form] : *map) {
                    auto* i = form ? form->As<RE::TESIdleForm>() : nullptr;
                    const char* ed = i ? i->GetFormEditorID() : nullptr;
                    if (!ed || !*ed) continue;
                    const auto low = Util::Lower(ed);
                    for (const auto& w : a_words) {
                        if (low.find(Util::Lower(w)) != std::string::npos) {
                            found.insert(ed);
                            break;
                        }
                    }
                }
            }
        }
        return cache[key] = std::vector<std::string>(found.begin(), found.end());
    }

    bool PlayIdle(RE::Actor* a_actor, const std::string& a_name)
    {
        if (!a_actor || a_name.empty()) return false;
        static std::mutex mx;
        static std::unordered_map<std::string, RE::TESIdleForm*> cache;
        RE::TESIdleForm* idle = nullptr;
        {
            std::scoped_lock lock(mx);
            const auto key = Util::Lower(a_name);
            if (const auto it = cache.find(key); it != cache.end()) {
                idle = it->second;
            } else {
                auto [map, formLock] = RE::TESForm::GetAllForms();
                RE::BSReadLockGuard guard(formLock);
                if (map) {
                    for (auto& [id, form] : *map) {
                        auto* i = form ? form->As<RE::TESIdleForm>() : nullptr;
                        if (i && i->GetFormEditorID() && _stricmp(i->GetFormEditorID(), a_name.c_str()) == 0) {
                            idle = i;
                            break;
                        }
                    }
                }
                cache[key] = idle;
            }
        }
        if (idle) {
            if (auto* process = a_actor->GetActorRuntimeData().currentProcess; process && process->PlayIdle(a_actor, idle, nullptr)) return true;
            if (idle->animEventName.c_str() && *idle->animEventName.c_str() && a_actor->NotifyAnimationGraph(idle->animEventName)) return true;
        }
        return a_actor->NotifyAnimationGraph(a_name);
    }

    // Back to their normal stance: the event the console's "sae IdleForceDefaultState" sends, and (1.16.0) the AI's own
    // stop of its current idle, which ends a pose the event alone did not.
    void Stop(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        a_actor->NotifyAnimationGraph("IdleForceDefaultState");
        if (auto* process = a_actor->GetActorRuntimeData().currentProcess) process->StopCurrentIdle(a_actor, true);
    }

    std::size_t PosingCount()
    {
        std::scoped_lock lock(g_mx);
        LoadPosing();
        return g_posing.size();
    }

    // A pose for a posed selfie that this NPC has not struck lately (their last 40 are left out while others remain).
    std::optional<Pose> PickPosing(RE::FormID a_fid, bool a_needHand)
    {
        std::scoped_lock lock(g_mx);
        LoadPosing();
        LoadHands();
        if (g_posing.empty()) return std::nullopt;
        auto& recent = g_recentPoses[a_fid];
        const auto usable = [&](const Pose& p) {
            if (!a_needHand) return true;
            const auto it = g_hands.find(Util::Lower(p.event));
            return it == g_hands.end() || it->second != '-';   // never one known to keep both hands busy
        };
        std::vector<const Pose*> fresh;
        for (const auto& p : g_posing) {
            if (usable(p) && std::find(recent.begin(), recent.end(), p.event) == recent.end()) fresh.push_back(&p);
        }
        if (fresh.empty()) {
            recent.clear();
            for (const auto& p : g_posing) {
                if (usable(p)) fresh.push_back(&p);
            }
        }
        if (fresh.empty()) return std::nullopt;
        static std::mt19937 rng{ std::random_device{}() };
        if (a_needHand) {   // known to hold the device most of the time; an untried one now and then, to learn it
            std::vector<const Pose*> known;
            for (const auto* p : fresh) {
                if (g_hands.contains(Util::Lower(p->event))) known.push_back(p);
            }
            if (!known.empty() && (known.size() == fresh.size() || std::uniform_int_distribution<int>(0, 99)(rng) < 70)) fresh = known;
            else std::erase_if(fresh, [&](const Pose* p) { return g_hands.contains(Util::Lower(p->event)) && known.size() < fresh.size(); });
        }
        const auto* pick = fresh[std::uniform_int_distribution<std::size_t>(0, fresh.size() - 1)(rng)];
        recent.push_back(pick->event);
        while (recent.size() > 40) recent.pop_front();
        return *pick;
    }

    char FreeHand(RE::Actor* a_actor)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return 0;
        const auto at = [&](const char* a_name) -> std::optional<RE::NiPoint3> {
            auto* o = root->GetObjectByName(a_name);
            return o ? std::optional<RE::NiPoint3>(o->world.translate) : std::nullopt;
        };
        const auto head = at("NPC Head [Head]"), chest = at("NPC Spine2 [Spn2]"), r = at("NPC R Hand [RHnd]"), l = at("NPC L Hand [LHnd]");
        if (!head || !chest || !r || !l) return 0;
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f };
        const float apart = r->GetDistance(*l);
        float best = -1.0f;
        char pick = 0;
        for (const auto& [hand, which] : { std::pair{ *r, 'r' }, std::pair{ *l, 'l' } }) {
            const float reach = hand.GetDistance(*head);           // about arm's length from the face
            const float front = Dot(hand - *chest, ahead);         // in front of them
            const bool raised = hand.z > chest->z - 4.0f;          // at chest height or above
            if (reach < 28.0f || reach > 82.0f || front < 6.0f || !raised || apart < 22.0f) continue;
            if (front > best) best = front, pick = which;
        }
        return pick;
    }

    void NoteHands(const std::string& a_event, char a_hand)
    {
        if (a_event.empty()) return;
        std::scoped_lock lock(g_mx);
        LoadHands();
        const char v = a_hand == 'r' || a_hand == 'l' ? a_hand : '-';
        auto& slot = g_hands[Util::Lower(a_event)];
        if (slot == v) return;
        slot = v;
        SaveHands();
    }

    HandCounts CountHands()
    {
        std::scoped_lock lock(g_mx);
        LoadPosing();
        LoadHands();
        HandCounts c;
        c.total = g_posing.size();
        for (const auto& p : g_posing) {
            const auto it = g_hands.find(Util::Lower(p.event));
            if (it == g_hands.end()) continue;
            ++c.measured;
            (it->second == '-' ? c.busy : c.oneHand)++;
        }
        return c;
    }

    std::vector<Pose> PosingSample(const std::string& a_word, std::size_t a_count)
    {
        std::scoped_lock lock(g_mx);
        LoadPosing();
        std::vector<Pose> fit;
        for (const auto& p : g_posing) {
            if (!p.file.empty() && p.group.find(a_word) != std::string::npos) fit.push_back(p);
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::shuffle(fit.begin(), fit.end(), rng);
        if (fit.size() > a_count) fit.resize(a_count);
        return fit;
    }

    // The picture just taken on a device's screen (1.16.0): the slate's glass ("SlateScreen", its glow too) or EnaPoser's
    // phone's black panel ("Picture", made opaque; its camera overlay "disp" hidden so the photo shows clean). A new
    // material for that shape alone, the way Photo Mode puts a screenshot on a canvas, so other copies are untouched.
    // Game thread. How many shapes took it.
    bool ValidShotTexture(const std::string& a_texture)
    {
        if (a_texture.empty()) return false;
        const auto low = Util::Lower(a_texture);
        constexpr std::string_view kShots = "textures\\oculory\\shots\\";
        if (!low.starts_with(kShots)) return true;   // built-in/static texture path
        const auto leaf = std::string_view(a_texture).substr(kShots.size());
        if (!Util::IsLeafName(leaf)) return false;
        std::error_code ec;
        const auto path = Pictures::FolderFs().parent_path().parent_path().parent_path() / std::filesystem::path(a_texture);
        const auto sz = std::filesystem::file_size(path, ec);
        if (ec || sz < 128) return false;
        std::ifstream f(path, std::ios::binary);
        char magic[4]{};
        f.read(magic, 4);
        return f.gcount() == 4 && std::memcmp(magic, "DDS ", 4) == 0;
    }

    int ShowOnScreen(RE::NiAVObject* a_device, const std::string& a_texture)
    {
        if (!a_device || a_texture.empty() || !ValidShotTexture(a_texture)) return 0;
        // 2.0.5: the slate's screen glows with the picture alone, at Screen brightness (wcScreenBright, 45%): 2.0.4 kept the
        // glass's own strong glow and its shine, and the picture was lit as well (the device's light is a hand away), so
        // it came out white and harsh. Now the lit layer is black, the glow is the picture, and the glass does not shine.
        const auto setting = Config::Get("wcScreenBright");
        const float bright = std::clamp((setting.is_number() ? setting.get<float>() : 45.0f) / 100.0f, 0.1f, 1.5f);
        int done = 0;
        RE::BSVisit::TraverseScenegraphGeometries(a_device, [&](RE::BSGeometry* a_geom) {
            if (!a_geom) return RE::BSVisit::BSVisitControl::kContinue;
            const auto name = Util::Lower(a_geom->name.c_str());
            if (name == "disp") {
                a_geom->SetAppCulled(true);
                return RE::BSVisit::BSVisitControl::kContinue;
            }
            if (name != "slatescreen" && name != "picture") return RE::BSVisit::BSVisitControl::kContinue;
            auto* lighting = a_geom->lightingShaderProp_cast();
            auto* material = lighting ? static_cast<RE::BSLightingShaderMaterialBase*>(lighting->material) : nullptr;
            if (!material) return RE::BSVisit::BSVisitControl::kContinue;
            auto* fresh = RE::BSLightingShaderMaterialBase::CreateMaterial(material->GetFeature());
            if (!fresh) return RE::BSVisit::BSVisitControl::kContinue;
            fresh->CopyMembers(material);
            fresh->ClearTextures();
            fresh->materialAlpha = 1.0f;
            fresh->specularColorScale = 0.0f;   // 2.0.5: no shine on the glass
            if (name == "picture") {   // 2.6.0: the phone's panel shows 92% of a texture's width and wraps round at the bottom: the picture is fitted to it
                for (int i = 0; i < 2; ++i) {
                    fresh->texCoordScale[i] = { 1.0f / (0.928711f - 0.008377f), 1.0f / (1.02637f + 0.002554f) };
                    fresh->texCoordOffset[i] = { -0.008377f * fresh->texCoordScale[i].x, 0.002554f * fresh->texCoordScale[i].y };
                }
            }
            const bool glow = material->GetFeature() == RE::BSShaderMaterial::Feature::kGlowMap;
            if (auto* set = RE::BSShaderTextureSet::Create()) {
                // 2.9.4: Keep a_texture on diffuse (never pure black slate_screen_off.dds, which multiplies to black under
                // Community Shaders Linear Lighting) and pair with gentle emissiveColor scaling so photos never blow out.
                set->SetTexturePath(RE::BSTextureSet::Texture::kDiffuse, a_texture.c_str());
                set->SetTexturePath(RE::BSTextureSet::Texture::kNormal, "textures\\Oculory\\slate\\slate_screen_n.dds");
                if (glow) set->SetTexturePath(RE::BSTextureSet::Texture::kGlowMap, a_texture.c_str());
                fresh->OnLoadTextureSet(0, set);
            }
            const float wasMult = lighting->emissiveMult;
            lighting->SetMaterial(fresh, true);
            lighting->SetupGeometry(a_geom);
            lighting->FinishSetupGeometry(a_geom);
            if (glow) {   // the picture as it is, at the brightness set
                if (lighting->emissiveColor) *lighting->emissiveColor = RE::NiColor{ 0.45f, 0.45f, 0.45f };
                lighting->emissiveMult = bright;
                using Flag8 = RE::BSShaderProperty::EShaderPropertyFlag8;
                lighting->SetFlags(Flag8::kSpecular, false);
                lighting->SetFlags(Flag8::kReceiveShadows, false);
                lighting->SetFlags(Flag8::kCastShadows, false);
                lighting->SetFlags(Flag8::kTwoSided, false);
                static bool logged = false;
                if (!logged) {
                    logged = true;
                    logger::debug("Poses: the screen glows at {:.2f} (its own glow was {:.2f})", bright, wasMult);
                }
            }
            fresh->~BSLightingShaderMaterialBase();
            RE::MemoryManager::GetSingleton()->GetThreadScrapHeap()->Deallocate(fresh);
            a_geom->SetAppCulled(false);
            ++done;
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        return done;
    }

    // EnaPoser's phone as a mesh of its own, for one hovering in front of a posed NPC (game thread).
    RE::NiNode* PhoneModel()
    {
        static RE::NiPointer<RE::NiNode> model;
        static bool tried = false;
        if (model || tried) return model.get();
        tried = true;
        RE::BSModelDB::DBTraits::ArgsType args{};
        RE::BSModelDB::Demand("AnimObjects\\EnaPoser\\DovaPhoneCamera.nif", model, args);
        if (!model) RE::BSModelDB::Demand("Meshes\\AnimObjects\\EnaPoser\\DovaPhoneCamera.nif", model, args);
        logger::info("Poses: EnaPoser's phone mesh {}", model ? "is loaded (for hovering phones)" : "could not be loaded");
        return model.get();
    }

    // The animation objects a pose holds (EnaPoser's phone, a book), attached under the skeleton's AnimObject nodes.
    std::vector<RE::NiAVObject*> Props(RE::Actor* a_actor)
    {
        std::vector<RE::NiAVObject*> out;
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return out;
        for (const char* n : { "AnimObjectL", "AnimObjectR", "AnimObjectA", "AnimObjectB" }) {
            auto* node = root->GetObjectByName(n);
            auto* ni = node ? node->AsNode() : nullptr;
            if (!ni) continue;
            for (auto& c : ni->GetChildren()) {
                if (c && std::string_view(c->name.c_str()) != "OculorySlate") out.push_back(c.get());
            }
        }
        return out;
    }

    std::optional<RE::NiPoint3> PropCenter(RE::Actor* a_actor)
    {
        for (auto* p : Props(a_actor)) {
            if (p->worldBound.radius > 0.5f) return p->worldBound.center;
            return p->world.translate;
        }
        return std::nullopt;
    }

    // The prop's every shape too (1.16.0): the game shows and hides an animation object by its root node itself, so a
    // hidden root came back (EnaPoser's phone stayed in sight over the slate); the shapes under it it leaves alone.
    void HideProps(RE::Actor* a_actor, bool a_hide)
    {
        for (auto* p : Props(a_actor)) {
            p->SetAppCulled(a_hide);
            RE::BSVisit::TraverseScenegraphGeometries(p, [&](RE::BSGeometry* a_geom) {
                if (a_geom) a_geom->SetAppCulled(a_hide);
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }
    }

    // EnaPoser's smartphone has a see-through screen: its camera overlay's middle is cut out by its alpha, and the black
    // panel behind it ("Picture") has its material alpha at 0. With the smartphone as everyone's device (1.15.0), that
    // panel is made opaque on the phone an NPC holds, so the screen shows black behind the camera overlay. The material
    // may be shared by every copy of that phone mesh while it is loaded; EnaPoser's files are not touched.
    int SolidScreens(RE::Actor* a_actor)
    {
        int done = 0;
        for (auto* p : Props(a_actor)) {
            RE::BSVisit::TraverseScenegraphGeometries(p, [&](RE::BSGeometry* a_geom) {
                if (!a_geom || Util::Lower(a_geom->name.c_str()) != "picture") return RE::BSVisit::BSVisitControl::kContinue;
                if (auto* prop = a_geom->lightingShaderProp_cast(); prop && prop->material) {
                    auto* mat = static_cast<RE::BSLightingShaderMaterialBase*>(prop->material);
                    if (mat->materialAlpha < 0.99f) {
                        mat->materialAlpha = 1.0f;
                        ++done;
                    }
                }
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }
        return done;
    }

    // Game thread, once per drawn frame of a selfie: the arm reaching for the lens, the other hand's gesture.
    void ApplySnap(RE::Actor* a_actor, const SnapPlan& a_plan)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return;
        // 2.2.0: from the animation's own arms each time, and only the arms brought up to date (ArmPose.h says why)
        static ArmMemory mem[2];   // game thread
        static RE::FormID whose = 0;
        static RE::NiAVObject* body = nullptr;
        const auto arm = Find(root, true), other = Find(root, false);
        if (whose != a_actor->GetFormID() || body != root) {
            whose = a_actor->GetFormID(), body = root;
            mem[0] = {}, mem[1] = {};
        }
        const bool fine = mem[0].Begin(arm);
        if (!mem[1].Begin(other) || !fine) return;
        for (const auto* one : { &arm, &other }) {
            if (!one->Top()) continue;
            FreshUpTo(root, one->Top());
            Refresh(one->Top());
        }
        struct Done   // however it ends: what was left, told from the animation the next time
        {
            const Arm &a, &b;
            ~Done()
            {
                mem[0].End(a);
                mem[1].End(b);
            }
        } done{ arm, other };
        const auto head = Eyes::Head(a_actor);
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f }, up{ 0.0f, 0.0f, 1.0f };
        const auto right = Unit(Cross(fwd, up));
        // the phone hand: just short of the lens, to the side and below it, so the arm comes in from the lower corner
        const auto toFace = Unit(head - a_plan.lens);
        const auto handAt = a_plan.lens - toFace * 6.0f + right * 5.0f - up * 10.0f;
        ReachArm(root, true, handAt, (right * 0.6f - up) + fwd * -0.2f);
        OrientHand(root, true, Unit(up + toFace * -0.4f), toFace);   // fingers up behind the slate, the palm toward the face
        SetFingers(root, true, { 0.35f, 0.9f, 0.9f, 0.9f, 0.9f });   // holding the slate
        if (a_plan.gesture == "vsign") {
            ReachArm(root, false, head - right * 13.0f + fwd * 11.0f + up * 1.0f, (right * -0.7f - up * 0.7f));
            OrientHand(root, false, up + right * -0.15f, toFace * -1.0f + right * 0.2f);   // fingers up, palm to the lens
            SetFingers(root, false, { 0.9f, 0.0f, 0.0f, 1.3f, 1.3f });
        } else if (a_plan.gesture == "thumbsup") {
            ReachArm(root, false, head - right * 9.0f + fwd * 15.0f - up * 18.0f, (right * -0.8f - up * 0.6f));
            OrientHand(root, false, toFace * -1.0f, right);   // knuckles to the lens, palm to the body's middle
            SetFingers(root, false, { 0.0f, 1.4f, 1.4f, 1.4f, 1.4f });
            if (auto* t0 = Bone(root, "NPC L Finger00 [LF00]")) {   // the thumb up
                if (auto* t1 = Bone(root, "NPC L Finger01 [LF01]")) TurnWorld(t0, Between(Unit(t1->world.translate - t0->world.translate), up));
            }
        } else if (a_plan.gesture == "wave") {
            ReachArm(root, false, head - right * 20.0f + fwd * 6.0f + up * 6.0f, (right * -0.9f - up * 0.4f));
            OrientHand(root, false, up, toFace * -1.0f);
            SetFingers(root, false, { 0.1f, 0.0f, 0.0f, 0.0f, 0.0f });
        }
    }

    // ---- 2.0.9: the device arm ------------------------------------------------------------------------------------
    char HoldArm(RE::Actor* a_actor, ArmUse a_use, char a_hand)
    {
        if (!a_actor) return 0;
        static std::mt19937 rng{ std::random_device{}() };
        const auto fid = a_actor->GetFormID();
        std::scoped_lock armLock(g_armMx);
        auto it = std::find_if(g_arms.begin(), g_arms.end(), [&](const ArmHold& h) { return h.fid == fid; });
        ArmHold* h = nullptr;
        if (it != g_arms.end()) {
            h = &*it;
            if ((h->use == ArmUse::Show) != (a_use == ArmUse::Show) && h->holds && h->snap.valid) {
                h->glideAt = h->snap.devAt;
                h->glideNormal = h->snap.devNormal;
                h->glideT = 0.0f;
            }
            h->leaving = false;
        } else {
            g_arms.push_back({});
            h = &g_arms.back();
            h->fid = fid;
            h->last = std::chrono::steady_clock::now();
        }
        h->use = a_use;
        h->hand = a_hand == 'l' ? 'l' : 'r';
        if (a_use != ArmUse::Selfie) {
            h->lensSet = false;
            h->angleSet = false;
            h->studio = false;
            h->snap = {};
        }
        if (a_use != ArmUse::Show) {
            h->showTargetSet = false;
            h->showSmoothedSet = false;
        }
        if (a_use != ArmUse::Read) h->tap = 0;   // the other hand taps only on a device at the chest
        if (h->phase == 0.0f) h->phase = std::uniform_real_distribution<float>(0.5f, 6.0f)(rng);
        g_armCount = static_cast<int>(g_arms.size());
        return h->hand;
    }

    void ReleaseArm(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid == fid) h.leaving = true;
        }
    }

    bool ArmHeld(RE::Actor* a_actor)
    {
        if (!a_actor || g_armCount.load() == 0) return false;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock armLock(g_armMx);
        return std::any_of(g_arms.begin(), g_arms.end(), [&](const ArmHold& h) { return h.fid == fid && !h.leaving; });
    }

    void SetTypePace(float a_pace) { g_typePace = std::clamp(a_pace, 0.5f, 2.0f); }
    void SetArmTap(RE::Actor* a_actor, int a_mode)
    {
        if (!a_actor) return;
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid == a_actor->GetFormID()) h.tap = h.use == ArmUse::Read ? std::clamp(a_mode, 0, 2) : 0;
        }
    }

    ArmTouches TakeArmTouches(RE::Actor* a_actor)
    {
        ArmTouches out;
        if (!a_actor || g_armCount.load() == 0) return out;
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid != a_actor->GetFormID()) continue;
            out.touches = h.touches;
            h.touches = 0;
            const bool on = !h.leaving && h.weight > 0.5f && h.tapW > 0.5f;
            out.tapping = on;
            out.typing = on && h.tap == 2;
        }
        return out;
    }

    bool TapQuiet(RE::Actor* a_actor, float a_seconds)
    {
        if (!a_actor || g_armCount.load() == 0) return true;
        std::scoped_lock armLock(g_armMx);
        for (const auto& h : g_arms) if (h.fid == a_actor->GetFormID()) return h.tap == 0 || (h.tap == 1 && h.quiet && h.quietFor >= a_seconds);
        return true;
    }

    void SetArmLens(RE::Actor* a_actor, const RE::NiPoint3& a_lens)
    {
        if (!a_actor) return;
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid == a_actor->GetFormID()) {
                h.lens = a_lens;
                h.lensSet = true;
            }
        }
    }

    void SetArmShowTarget(RE::Actor* a_actor, const RE::NiPoint3& a_targetFace)
    {
        if (!a_actor || !std::isfinite(a_targetFace.x + a_targetFace.y + a_targetFace.z)) return;
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid == a_actor->GetFormID()) {
                h.showTarget = a_targetFace;
                h.showTargetSet = true;
            }
        }
    }

    std::optional<float> ArmShowRelYaw(RE::Actor* a_actor)
    {
        if (!a_actor || g_armCount.load() == 0) return std::nullopt;
        std::scoped_lock armLock(g_armMx);
        for (const auto& h : g_arms) {
            if (h.fid == a_actor->GetFormID() && h.use == ArmUse::Show && h.showTargetSet) return h.showRelYaw;
        }
        return std::nullopt;
    }

    void SetArmAngle(RE::Actor* a_actor, const AngleCore::Angle& a_angle, bool a_studio)
    {
        if (!a_actor) return;
        const auto clamped = AngleCore::Clamp(a_angle);
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid != a_actor->GetFormID()) continue;
            h.angle = clamped;
            if (h.hand != (clamped.hand == 'l' ? 'l' : 'r')) {
                h.hand = clamped.hand == 'l' ? 'l' : 'r';
                if (!a_studio) h.weight = 0.0f;
            }
            h.angleSet = true;
            h.studio = a_studio;
            if (a_studio) h.weight = 1.0f;
        }
    }

    void ClearArmAngle(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        std::scoped_lock armLock(g_armMx);
        for (auto& h : g_arms) {
            if (h.fid != a_actor->GetFormID()) continue;
            h.angleSet = false;
            h.studio = false;
            h.snap = {};
        }
    }

    std::optional<ArmSnapshot> GetArmSnapshot(RE::Actor* a_actor)
    {
        if (!a_actor || g_armCount.load() == 0) return std::nullopt;
        std::scoped_lock armLock(g_armMx);
        for (const auto& h : g_arms) {
            if (h.fid == a_actor->GetFormID() && h.holds && h.snap.valid) return h.snap;
        }
        return std::nullopt;
    }

    // a_scene: they are in a scene (OStim) and may hold the device there; a_grip: where (none: no hand of theirs is free now)
    // a_relock (2.9.4): pre-draw rescue pass (dt = 0) when Skyrim's background animation batch or OGaze overwrote our arm after PlayerCamera::Update.
    static void ArmFrame(RE::Actor* a_actor, bool a_scene, const std::optional<Scenes::Grip>& a_grip, bool a_relock = false)
    {
        if (g_armCount.load() == 0 || !a_actor) return;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock armLock(g_armMx);
        auto it = std::find_if(g_arms.begin(), g_arms.end(), [&](const ArmHold& h) { return h.fid == fid; });
        if (it == g_arms.end()) return;
        auto& h = *it;
        const auto now = std::chrono::steady_clock::now();
        const float dt = a_relock ? 0.0f : std::clamp(std::chrono::duration<float>(now - h.last).count(), 0.0f, 0.1f);
        if (!a_relock) {
            h.last = now;
            h.t += dt;
        }
        if (a_grip && !h.angleSet && !h.leaving && h.hand != a_grip->hand) h.hand = a_grip->hand, h.weight = 0.0f;   // the other one is the freer now
        h.scene = a_scene;
        const bool rest = a_scene && !a_grip && !h.angleSet;
        if (h.studio && !h.leaving) h.weight = 1.0f;
        else h.weight = std::clamp(h.weight + (h.leaving || rest ? -dt / 0.3f : dt / 0.35f), 0.0f, 1.0f);
        h.tapW = std::clamp(h.tapW + ((h.tap && !h.leaving && !a_scene && h.use == ArmUse::Read) ? dt / 0.45f : -dt / 0.3f), 0.0f, 1.0f);
        auto* root = a_actor->Get3D(false);
        const bool right = h.hand != 'l';
        const auto held = Find(root, right), other = Find(root, !right);
        auto &mem = h.mem[right ? 1 : 0], &otherMem = h.mem[right ? 0 : 1];
        if ((h.leaving && h.weight <= 0.0f) || !root || a_actor->IsDead()) {
            if (root) {   // the arms are the animation's again
                mem.Release(held);
                otherMem.Release(other);
            }
            OGazeLink::ReleaseHands(a_actor);
            g_arms.erase(it);
            g_armCount = static_cast<int>(g_arms.size());
            return;
        }
        h.holds = false;
        h.snap.valid = false;
        if (!held.Whole()) return;
        const bool fine = mem.Begin(held);
        const bool otherFine = otherMem.Begin(other);
        h.otherFine = otherFine;
        if (!otherFine || !fine) {   // the animation's own arm is broken this frame: not touched
            mem.End(held);
            otherMem.End(other);
            return;
        }
        auto* headBone = Bone(root, "NPC Head [Head]");
        auto body = headBone ? BodyOf(root, right ? held : other, right ? other : held) : std::nullopt;
        RE::NiPoint3 customUp{ 0.0f, 0.0f, 1.0f };
        bool useCustomBasis = false;
        if (headBone && !body) {   // lying on a side: a scene's arm goes by the face, not by the chest
            if (a_grip) {
                body = Body{};
                body->fwd = a_grip->ahead, body->right = a_grip->right;
                body->scale = std::clamp(headBone->world.scale, 0.3f, 3.0f);
                body->chest = headBone->world.translate - a_grip->up * (20.0f * body->scale);
                customUp = a_grip->up;
                useCustomBasis = true;
            } else if (h.angleSet) {
                RE::NiPoint3 fh, fa, fu, fr;
                Eyes::Face(a_actor, fh, fa, fu, fr);
                body = Body{};
                body->fwd = fa, body->right = fr;
                body->scale = std::clamp(root->world.scale, 0.3f, 3.0f);
                body->chest = headBone->world.translate - fu * (20.0f * body->scale);
                customUp = fu;
                useCustomBasis = true;
            }
        }
        if (!body || rest) {   // no telling which way they face (lying on a side): the arm goes with the animation
            mem.End(held);
            otherMem.End(other);
            return;
        }
        const bool casualRead = !h.angleSet && !a_grip && !h.lensSet && h.use == ArmUse::Read;
        const bool badPosture = casualRead && ArmPose::PostureReason(*body, false, true, Poses::Gazing(a_actor)) != nullptr;
        h.postureW = std::clamp(h.postureW + (badPosture ? -dt / 0.22f : dt / 0.35f), 0.0f, 1.0f);
        const float effW = h.weight * h.postureW;
        if (effW <= 0.001f) {
            mem.End(held);
            otherMem.End(other);
            return;
        }
        FreshUpTo(root, headBone);
        Refresh(held.Top());   // the arm as the animation has it now, in the world
        const float s = body->scale;

        // 2.2.0: where the chest is and faces, from the bones themselves. Until 2.1.9 it was the character's own place and
        // heading as the game keeps them, smoothed: on a turn the arms came round after the body, running pulled them in,
        // and sitting down or getting up, where the animation carries the body off that place, left them hanging in the air.
        const float yaw = std::atan2(body->fwd.x, body->fwd.y);
        if (!h.framed || h.studio) {
            h.yaw = yaw, h.chest = body->chest, h.bust = body->bust;
            h.framed = true;
        } else {
            h.yaw = SmoothAngle(h.yaw, yaw, dt, 0.12f);
            float behind = std::remainder(h.yaw - yaw, 6.2831853f);
            h.yaw = yaw + std::clamp(behind, -0.05f, 0.05f);
            auto lag = h.chest + (body->chest - h.chest) * (1.0f - std::exp(-dt / 0.1f)) - body->chest;
            if (const float l = Len(lag); !(l < 0.8f * s)) lag = l > 0.0f && std::isfinite(l) ? lag * (0.8f * s / l) : RE::NiPoint3{};
            h.chest = body->chest + lag;
            h.bust = Smooth(h.bust, body->bust, dt, 0.4f);   // (it bounces)
        }
        const auto up = useCustomBasis ? customUp : (a_grip && !h.angleSet ? a_grip->up : RE::NiPoint3{ 0.0f, 0.0f, 1.0f });
        const auto fwd = useCustomBasis ? body->fwd : (a_grip && !h.angleSet ? a_grip->ahead : RE::NiPoint3{ std::sin(h.yaw), std::cos(h.yaw), 0.0f });
        const auto rightV = Unit(Cross(fwd, up)), side = right ? rightV : rightV * -1.0f;
        const auto face = headBone->world.translate + (up * 3.0f + fwd * 4.0f) * s;
        auto aimPoint = face;
        if (h.angleSet && h.angle.target != "face") {
            auto* pelvBone = Bone(root, "NPC Pelvis [Pelv]");
            if (pelvBone) FreshUpTo(root, pelvBone);
            const auto pelv = pelvBone ? pelvBone->world.translate : (body->chest - up * (30.0f * s));
            if (h.angle.target == "bust") {
                aimPoint = body->chest + fwd * (body->bust + 1.0f * s) - up * (1.0f * s);
            } else if (h.angle.target == "groin") {
                aimPoint = pelv + fwd * (5.5f * s) - up * (3.0f * s);
            } else if (h.angle.target == "butt") {
                aimPoint = pelv - fwd * (7.5f * s) - up * (1.5f * s);
            }
        }
        Device want;
        float elbowRad = 0.0f;
        std::optional<RE::NiPoint3> readPole;
        const float bustPush = casualRead ? std::clamp((h.bust / s - 10.0f) / 11.0f, 0.0f, 1.0f) : 0.0f;
        if (h.angleSet) {   // Selfie Studio angle profile: relative to head position and chest facing
            const auto targetAt = headBone->world.translate +
                                  (rightV * h.angle.at[0] + fwd * h.angle.at[1] + up * h.angle.at[2]) * s;
            want = TurnDevice(targetAt, aimPoint, up, h.angle.yaw, h.angle.pitch, h.angle.roll);
            elbowRad = h.angle.elbow * kDegToRad;
        } else if (a_grip) {   // 2.6.1: a scene: held out before their face, on the side where nobody is
            want.at = a_grip->at;
            want.normal = Unit(face - want.at);
            want.up = up;
        } else if (h.lensSet) {   // a selfie: just short of the lens, below it and to the hand's side, as Oculory's snapped selfie
            want.at = h.lens - Unit(face - h.lens) * 1.0f + (side * 5.0f - up * 8.5f) * s;
            want.normal = Unit(face - want.at);
            want.up = up;
        } else if (h.use == ArmUse::Film) {   // held up and ahead, the camera looking where they go
            want.at = headBone->world.translate + (up * -7.0f + fwd * 28.0f + side * 8.0f) * s;
            want.normal = Unit(face - want.at);
            want.up = up;
        } else if (h.use == ArmUse::Selfie) {   // at arm's length before the face, as for a stream of themselves
            want.at = headBone->world.translate + (up * 4.5f + fwd * 34.0f + side * 12.0f) * s;
            want.normal = Unit(face - want.at);
            want.up = up;
        } else if (h.use == ArmUse::Show) {
            // 2.8.8: Showing the phone screen to another person: comfortable chest/upper-chest height (never hoisted up
            // beside the ear when seated), natural 85..115 deg elbow bend, screen facing perpendicularly toward viewer.
            RE::NiPoint3 viewer = h.showTargetSet ? h.showTarget : (face + fwd * (95.0f * s));
            if (!h.showSmoothedSet || h.showSmoothed.GetDistance(viewer) > 120.0f * s) {
                h.showSmoothed = viewer;
                h.showSmoothedSet = true;
            } else {
                const float alpha = 1.0f - std::exp(-dt / 0.08f);
                h.showSmoothed = h.showSmoothed + (viewer - h.showSmoothed) * alpha;
            }
            viewer = h.showSmoothed;
            const auto toViewer = viewer - h.chest;
            const float dist2D = std::hypot(toViewer.x, toViewer.y);
            const RE::NiPoint3 flatTo = dist2D > 1e-3f ? RE::NiPoint3{ toViewer.x / dist2D, toViewer.y / dist2D, 0.0f } : fwd;
            const float relYaw = std::atan2(Dot(flatTo, rightV), Dot(flatTo, fwd));
            h.showRelYaw = relYaw;
            // Comfortable natural shoulder azimuth (wider on the holding hand's own side, narrower across the chest)
            const float minYaw = right ? -0.44f : -0.90f;
            const float maxYaw = right ? 0.90f : 0.44f;
            const float armYaw = std::clamp(relYaw, minYaw, maxYaw);
            const auto armDir = fwd * std::cos(armYaw) + rightV * std::sin(armYaw);
            // 2.9.5: Center phone cleanly ahead toward viewer (reduced lateral offset 2.2 u vs 5.5 u) and keep wide
            // yaw tracking so the screen faces dead-on perpendicularly toward the viewer's face, never sideways!
            const float minReach = std::max(24.5f * s, h.bust + 5.5f * s);
            const float reach = std::clamp(dist2D - 40.0f * s, minReach, std::max(minReach + 2.0f * s, 31.5f * s));
            const float wantZ = std::clamp(viewer.z - 8.0f * s, h.chest.z - 4.0f * s, h.chest.z + 13.0f * s);
            want.at = { h.chest.x + armDir.x * reach + side.x * (2.2f * s), h.chest.y + armDir.y * reach + side.y * (2.2f * s), wantZ };
            // Cap reach from shoulder so elbow stays naturally bent (~85..115 deg, never locked rigid)
            if (held.b[1]) {
                const auto sh = held.b[1]->world.translate;
                const auto fromSh = want.at - sh;
                const float shDist = Len(fromSh);
                const float maxReach = 32.5f * s;
                if (shDist > maxReach && shDist > 1e-3f) want.at = sh + fromSh * (maxReach / shDist);
            }
            // Screen normal points perpendicularly at the viewer's face, wide yaw comfort window so screen stays dead-on
            const auto toFaceNow = viewer - want.at;
            const float fFlatLen = std::hypot(toFaceNow.x, toFaceNow.y);
            const RE::NiPoint3 fFlat = fFlatLen > 1e-3f ? RE::NiPoint3{ toFaceNow.x / fFlatLen, toFaceNow.y / fFlatLen, 0.0f } : armDir;
            const auto armRight = Unit(Cross(armDir, up));
            const float nYawDiff = std::clamp(std::atan2(Dot(fFlat, armRight), Dot(fFlat, armDir)), -0.72f, 0.72f);
            const auto nHoriz = armDir * std::cos(nYawDiff) + armRight * std::sin(nYawDiff);
            const float pitch = std::clamp(std::atan2(toFaceNow.z, std::max(fFlatLen, 8.0f * s)), -0.62f, 0.62f);
            want.normal = Unit(nHoriz * std::cos(pitch) + up * std::sin(pitch));
            want.up = up;
        } else {
            // Reading or writing: biomechanically natural IRL standing phone posture with holding elbow held back & clear of bust;
            // smoothly centers the phone as dualW ramps 0 -> 1 for Dual-Grip two-thumb typing!
            const float t = h.t + h.phase * 3.0f;
            const float bustU = h.bust / s;
            const float bustExtra = std::clamp(bustU - 11.5f, 0.0f, 10.0f);
            const float dualU0 = h.dualW * h.dualW * (3.0f - 2.0f * h.dualW);
            float ahead = std::clamp(23.8f + bustExtra * 0.28f, 23.8f, 26.8f);
            float upOff = std::clamp(2.2f - bustExtra * 0.16f, 0.6f, 2.2f);
            float singleSideOff = 2.8f + bustPush * 1.8f - 0.6f * h.tapW;
            float kneeOutBias = 0.0f;
            // 2.9.9: Sitting raised-leg / knee-up compensation (detects OAR chair idles with one knee pulled up onto
            // the seat via NPC L/R Calf relative to Spine2 and lifts/shifts phone & arms clear of the raised thigh!)
            if (auto* st = a_actor->AsActorState(); st && st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting) {
                float bestLift = 0.0f;
                float bestSideSign = 0.0f;
                for (const auto& [bname, bsign] : { std::pair{ "NPC L Calf [LClf]", -1.0f }, std::pair{ "NPC R Calf [RClf]", 1.0f } }) {
                    if (auto* calf = Bone(root, bname)) {
                        const auto relK = calf->world.translate - h.chest;
                        const float kUp = relK.z / s;
                        const float kFwd = Dot(relK, fwd) / s;
                        if (kUp > -18.5f && kFwd > 3.5f) {
                            const float lift = std::clamp((kUp + 18.5f) / 14.0f, 0.0f, 1.0f);
                            if (lift > bestLift) {
                                bestLift = lift;
                                bestSideSign = Dot(relK, rightV) >= 0.0f ? 1.0f : -1.0f;
                            }
                        }
                    }
                }
                if (bestLift > 0.01f) {
                    upOff += bestLift * 7.8f;
                    ahead += bestLift * 1.6f;
                    const float holdSign = right ? 1.0f : -1.0f;
                    singleSideOff += (bestSideSign * holdSign > 0.0f ? -3.4f : 2.2f) * bestLift;
                    kneeOutBias = bestLift * 0.22f;
                }
            }
            const float sideOff = singleSideOff * (1.0f - dualU0);
            want.at = h.chest + (up * (upOff + 0.30f * std::sin(t * 0.9f)) + fwd * (ahead + 0.20f * std::sin(t * 0.53f)) + side * (sideOff + 0.20f * std::sin(t * 0.37f))) * s;
            // Head-clearance guard: never let a bowed head sit ahead of or on top of want.at.
            const auto headPos = headBone->world.translate;
            const float headClearZ = headPos.z - 8.0f * s;
            if (want.at.z > headClearZ) want.at.z = std::max(h.chest.z - 5.0f * s, headClearZ);
            const auto toFace = face - want.at;
            if (Dot(toFace, fwd) > -2.0f * s || want.at.GetDistance(headPos) < 14.0f * s) {
                want.normal = Unit(up * 0.82f - fwd * 0.57f);
            } else {
                // Aim screen naturally up toward the eyes (no verticalization offset that wrenches the wrist backward)
                want.normal = Unit(Unit(toFace) + up * 0.08f);
            }
            want.up = up;
            // Holding elbow pulled firmly back & outward alongside the outer ribcage so the upper arm stays clear of the bust
            readPole = side * (0.68f + 0.20f * bustPush + kneeOutBias) - up * 0.42f - fwd * 1.12f;
        }
        if (h.glideT < 1.0f && !h.angleSet && !a_grip) {
            h.glideT = std::min(1.0f, h.glideT + dt / 0.36f);
            const float u = h.glideT * h.glideT * (3.0f - 2.0f * h.glideT);
            want.at = h.glideAt + (want.at - h.glideAt) * u;
            const float arc = std::sin(u * 3.14159265f) * 0.42f;
            want.normal = Unit(h.glideNormal * (1.0f - u) + want.normal * u + side * arc, want.normal);
        }

        // 2.8.8: Live screen tip & Dual-Grip two-thumb decision (with 3.5s hysteresis and 0.6s smoothstep transition)
        const auto live = casualRead ? LiveScreens::Fingertip(a_actor) : std::nullopt;
        h.liveW = std::clamp(h.liveW + (live ? dt : -dt) / 0.3f, 0.0f, 1.0f);
        if (live) h.lastTip = live;
        if (h.liveW <= 0.0f) h.lastTip.reset();
        const bool dualEnabled = Config::Get("wcDualGrip") != json(false);
        const bool rawWantDual = dualEnabled && casualRead && !h.leaving && other.Whole() &&
                                 ((live && live->dual) || (!live && h.tap == 2));
        if (rawWantDual) h.dualHoldUntil = now + std::chrono::milliseconds(3500);
        const bool wantDual = dualEnabled && casualRead && !h.leaving && other.Whole() && (rawWantDual || now < h.dualHoldUntil);
        h.dualW = std::clamp(h.dualW + (wantDual ? dt / 0.60f : -dt / 0.60f), 0.0f, 1.0f);
        const float dualU = h.dualW * h.dualW * (3.0f - 2.0f * h.dualW);
        h.lastDualU = dualU;

        // 2.9.6: Prevent Havok AnimObject/tavern idles (SilverGoblet, SilverPlatter, 3DBread, ChairDrinking) from
        // inflating female NPCs' NPC R/L Hand local.scale from XPMSSE's resting 0.8517 up to 1.000 (+62% hand volume!).
        const bool isFemaleHuman = a_actor->GetActorBase() && a_actor->GetActorBase()->IsFemale() &&
                                   a_actor->GetRace() && a_actor->GetRace()->HasKeywordString("ActorTypeNPC") && !a_actor->IsChild();
        auto clampFemaleHandScale = [&](const Arm& a_arm, float a_blend) {
            if (!isFemaleHuman || !a_arm.b[kHand] || !(a_blend > 0.001f)) return;
            constexpr float kXpmsseFemaleHand = 0.8517f;
            const float cur = a_arm.b[kHand]->local.scale;
            if (cur > 0.90f && cur < 1.15f) {
                a_arm.b[kHand]->local.scale = cur + (kXpmsseFemaleHand - cur) * a_blend;
            }
        };

        // 2.9.5 / 2.9.6: Exact current-frame glass mapping + finger-pad surface clearance so the 3D fingertip mesh
        // kisses the glass surface cleanly instead of pushing the bone centerline halfway through the screen!
        // Slate glass dimensions match tools/slate/make_slate.cpp (7.28 x 15.88, z=0.51) at Slate.cpp's 0.62f scale.
        constexpr float kGlassW = 7.28f * 0.62f, kGlassH = 15.88f * 0.62f, kGlassZ = 0.51f * 0.62f;
        const float tapHandScale = (other.b[kHand] && other.b[kHand]->world.scale > 0.2f)
                                       ? std::min(other.b[kHand]->world.scale, isFemaleHuman ? 0.86f * s : 1.5f * s)
                                       : s;
        const float padClear = 0.92f * tapHandScale;
        const float thumbPadClear = 1.12f * tapHandScale;
        auto glassPoint = [&](const Device& a_dev, float a_gx, float a_gy, float a_extraN = 0.0f) -> RE::NiPoint3 {
            const auto gUp = a_dev.up;
            auto gRight = Unit(Cross(gUp, a_dev.normal), rightV);
            if (Dot(gRight, rightV) < 0.0f) gRight = gRight * -1.0f;
            return a_dev.at + gRight * (std::clamp(a_gx, -0.49f, 0.49f) * kGlassW * s) +
                   gUp * (std::clamp(a_gy, -0.49f, 0.49f) * kGlassH * s) + a_dev.normal * (kGlassZ * s + a_extraN);
        };
        auto clampToGlass = [&](const Device& a_dev, const RE::NiPoint3& a_pt, float a_extraN = 0.0f) -> RE::NiPoint3 {
            const auto gUp = a_dev.up;
            auto gRight = Unit(Cross(gUp, a_dev.normal), rightV);
            if (Dot(gRight, rightV) < 0.0f) gRight = gRight * -1.0f;
            const auto d = a_pt - a_dev.at;
            const float gx = std::clamp(Dot(d, gRight), -kGlassW * 0.5f * s, kGlassW * 0.5f * s);
            const float gy = std::clamp(Dot(d, gUp), -kGlassH * 0.5f * s, kGlassH * 0.5f * s);
            const float gz = std::clamp(Dot(d, a_dev.normal), kGlassZ * s + a_extraN, (kGlassZ + 0.8f) * s + a_extraN);
            return a_dev.at + gRight * gx + gUp * gy + a_dev.normal * gz;
        };

        // Helper: compute exact left & right thumb 3D screen targets + landing sound sync for Dual-Grip
        auto computeDualTargets = [&](const Device& a_dev, RE::NiPoint3& a_leftTgt, RE::NiPoint3& a_rightTgt) {
            const auto sUp = a_dev.up;
            auto sRight = rightV - a_dev.normal * Dot(rightV, a_dev.normal);
            sRight = Unit(sRight - sUp * Dot(sRight, sUp), Cross(sUp, a_dev.normal));
            if (Dot(sRight, rightV) < 0.0f) sRight = sRight * -1.0f;
            const auto sCenter = a_dev.at + a_dev.normal * (kGlassZ * s + thumbPadClear);
            const auto hash = [&](float a_k, float a_salt) { const float v = std::sin(a_k * 12.9898f + a_salt * 78.233f + h.phase) * 43758.5453f; return v - std::floor(v); };
            const auto ease = [](float a_from, float a_to, float a_u) { const float x = std::clamp((a_u - a_from) / (a_to - a_from), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
            const float t = h.t + h.phase;
            const float rate = 3.6f * g_typePace.load();
            const float k = std::floor(t * rate), u = t * rate - k;
            const bool activeLeft = (static_cast<int>(k) % 2) == 0;
            const auto keySide = [&](float a_k, bool isLeft) {
                const float hx = isLeft ? -(0.35f + hash(a_k, 1.0f) * 1.45f) : (0.35f + hash(a_k, 1.0f) * 1.45f);
                const float hy = -(1.65f + hash(a_k, 2.0f) * 1.95f);
                return sCenter + (sRight * hx + sUp * hy) * s;
            };
            float liftL = activeLeft ? (0.44f * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159f)) : 0.42f;
            float liftR = !activeLeft ? (0.44f * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159f)) : 0.42f;
            RE::NiPoint3 posL = activeLeft ? (keySide(k - 2.0f, true) + (keySide(k, true) - keySide(k - 2.0f, true)) * ease(0.10f, 0.80f, u)) : keySide(k + 1.0f, true);
            RE::NiPoint3 posR = !activeLeft ? (keySide(k - 2.0f, false) + (keySide(k, false) - keySide(k - 2.0f, false)) * ease(0.10f, 0.80f, u)) : keySide(k + 1.0f, false);
            auto nrm = a_dev.normal;
            if (live && live->dual && h.liveW > 0.0f) {
                const float lk = h.liveW;
                const float cLgy = std::clamp(live->lgy, -0.40f, -0.08f);
                const float cRgy = std::clamp(live->rgy, -0.40f, -0.08f);
                const auto cL = live->hasGlass ? glassPoint(a_dev, std::clamp(live->lgx, -0.42f, -0.05f), cLgy, thumbPadClear) : clampToGlass(a_dev, live->leftAt, thumbPadClear);
                const auto cR = live->hasGlass ? glassPoint(a_dev, std::clamp(live->rgx, 0.05f, 0.42f), cRgy, thumbPadClear) : clampToGlass(a_dev, live->rightAt, thumbPadClear);
                posL = posL + (cL - posL) * lk;
                posR = posR + (cR - posR) * lk;
                liftL = liftL + (live->leftLift * 0.44f - liftL) * lk;
                liftR = liftR + (live->rightLift * 0.44f - liftR) * lk;
                nrm = a_dev.normal;
            }
            // Synchronized per-thumb sound-landing detection (independent left & right thumb strikes; skipped on dt=0 relock)
            if (!a_relock && dualU > 0.5f && h.weight > 0.6f && !h.leaving) {
                auto checkLanding = [&](float curLift, float& lastL, bool& wasUp, bool& wasFalling) {
                    if (wasUp && (curLift < 0.09f || (wasFalling && curLift > lastL && lastL < 0.34f))) ++h.touches, wasUp = false;
                    else if (curLift >= 0.16f && curLift >= lastL) wasUp = true;
                    wasFalling = curLift < lastL;
                    lastL = curLift;
                };
                checkLanding(liftL, h.lastLiftL, h.upL, h.fallingL);
                checkLanding(liftR, h.lastLiftR, h.upR, h.fallingR);
            } else {
                h.lastLiftL = h.lastLiftR = 9.0f;
                h.upL = h.fallingL = h.upR = h.fallingR = false;
            }
            a_leftTgt = posL + nrm * (liftL * s);
            a_rightTgt = posR + nrm * (liftR * s);
        };

        // Helper: run Single-Grip other-hand tap & sound sync (plus 2.9.3 hardened relaxed free-arm guard for Read & Show)
        auto runSingleTap = [&](const Device& a_dev) {
            if (!other.Whole()) return;
            // Check if the underlying idle animation tucks the free arm behind the back, on the hip, or inside the torso
            // (keep active even while h.leaving so putting the phone away smoothly relaxes by effW instead of snapping behind back)
            Refresh(other.Top());
            bool freeBehind = false;
            if ((casualRead || h.use == ArmUse::Show) && other.b[kHand]) {
                const auto wr = other.b[kHand]->world.translate;
                const auto el = other.b[4] ? other.b[4]->world.translate : wr;
                const float wrFwd = Dot(wr - h.chest, fwd);
                const float elFwd = Dot(el - h.chest, fwd);
                const float wrOut = Dot(wr - h.chest, side * -1.0f);   // positive = safely outside torso on free arm's side
                if (wrFwd < 5.5f * s || elFwd < -3.0f * s || (h.tapW <= 0.05f && wrOut < 10.5f * s && wrFwd < 13.5f * s)) {
                    freeBehind = true;
                }
            }
            h.freeRestW = std::clamp(h.freeRestW + (freeBehind ? dt / 0.22f : -dt / 0.40f), 0.0f, 1.0f);
            const float freeRestU = h.freeRestW * h.freeRestW * (3.0f - 2.0f * h.freeRestW);
            std::array<RE::NiTransform, kChain> baseOther = otherMem.anim;
            if (freeRestU > 0.005f) {
                RestFreeArm(other, otherMem.anim[kHand], h.chest, side * -1.0f, fwd, up, s, bustPush);
                const float rw = effW * freeRestU;
                for (std::size_t i = 0; i < kChain; ++i) {
                    if (other.b[i]) {
                        BlendLocal(other.b[i], otherMem.anim[i], rw);
                        baseOther[i] = other.b[i]->local;
                    }
                }
                Refresh(other.Top());
            }
            if (!(h.tapW > 0.0f)) return;
            const auto screenUp = a_dev.up;
            auto across = Unit(Cross(screenUp, a_dev.normal), rightV);
            if (Dot(across, rightV) < 0.0f) across = across * -1.0f;
            const auto screen = a_dev.at + a_dev.normal * (kGlassZ * s + padClear);
            const float t = h.t + h.phase;
            RE::NiPoint3 touch;
            float lift;
            const auto hash = [&](float a_k, float a_salt) { const float v = std::sin(a_k * 12.9898f + a_salt * 78.233f + h.phase) * 43758.5453f; return v - std::floor(v); };
            const auto ease = [](float a_from, float a_to, float a_u) { const float x = std::clamp((a_u - a_from) / (a_to - a_from), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
            if (h.tap == 2) {
                const float rate = 3.2f * g_typePace.load(), k = std::floor(t * rate), u = t * rate - k;
                // 2.9.5: Scaled cleanly inside 0.62f glass bounds (kGlassW ~4.5u, kGlassH ~9.8u)
                const auto key = [&](float a_k) { return screen + (across * (hash(a_k, 1.0f) * 3.1f - 1.55f) + screenUp * (hash(a_k, 2.0f) * 1.9f - 3.6f)) * s; };
                const auto a = key(k), b = key(k + 1.0f);
                touch = a + (b - a) * ease(0.15f, 0.85f, u);
                // 2.9.8: Shorter, gentler IRL fingertip tap stroke (~0.45u instead of 1.15u lunge/stab)
                lift = 0.45f * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159f);
            } else {
                constexpr float kCycle = 6.5f;
                const float k = std::floor(t / kCycle), u = (t / kCycle - k) * kCycle;
                const auto isTap = [&](float a_k) { return hash(a_k, 3.0f) < 0.45f; };
                const auto tapAt = [&](float a_k) { return screen + (across * (hash(a_k, 5.0f) * 2.8f - 1.4f) + screenUp * (hash(a_k, 6.0f) * 3.2f - 1.6f)) * s; };
                float last = k - 1.0f;
                while (last > k - 8.0f && !isTap(last)) last -= 1.0f;
                const auto from = tapAt(last), drift = (across * (0.20f * std::sin(t * 0.7f)) + screenUp * (0.24f * std::sin(t * 0.47f))) * s;
                touch = isTap(k) ? from + (tapAt(k) - from) * ease(0.0f, 0.35f, u) : from;
                lift = isTap(k) ? 0.52f - 0.52f * ease(0.35f, 0.55f, u) + 0.52f * ease(0.7f, 0.95f, u) : 0.52f;
                touch = touch + drift * std::clamp(lift / 0.52f, 0.0f, 1.0f);
                h.quiet = !isTap(k) || u > 0.95f;
                h.quietFor = (isTap(k + 1.0f) ? 0.0f : kCycle) + kCycle - u;
            }
            auto nrm = a_dev.normal;
            if (const auto* lt = h.lastTip ? &*h.lastTip : nullptr; lt && live && h.liveW > 0.0f) {
                const float k = h.liveW;
                const auto cAt = lt->hasGlass ? glassPoint(a_dev, lt->gx, lt->gy, padClear) : clampToGlass(a_dev, lt->at, padClear);
                touch = touch + (cAt - touch) * k;
                lift = lift + (lt->lift * 0.52f - lift) * k;
                nrm = a_dev.normal;
            }
            if (!a_relock && dualU <= 0.5f && h.tapW * h.weight > 0.6f && !h.leaving) {
                if (h.up && (lift < 0.10f || (h.falling && lift > h.lastLift && h.lastLift < 0.38f))) ++h.touches, h.up = false;
                else if (lift >= 0.18f && lift >= h.lastLift) h.up = true;
                h.falling = lift < h.lastLift;
                h.lastLift = lift;
            } else {
                h.lastLift = 9.0f, h.up = h.falling = false;
            }
            // Reset other arm to animation baseline before solving Tap IK (preserving live bone scales!), then blend against baseOther
            for (std::size_t i = 0; i < kChain; ++i) {
                if (other.b[i]) {
                    other.b[i]->local.rotate = otherMem.anim[i].rotate;
                    other.b[i]->local.translate = otherMem.anim[i].translate;
                }
            }
            Refresh(other.Top());
            // 2.9.5: Zero artificial +0.15u hover gap when touching the glass — fingertip contacts exact character!
            const float hoverOff = lift <= 0.05f ? 0.0f : (lift * s);
            if (Tap(other, otherMem.anim[kHand], a_dev, touch + nrm * hoverOff, side, s, fwd, bustPush)) {
                bool tapUnsafe = false;
                if (casualRead && other.b[1] && other.b[4] && other.b[kHand]) {
                    const auto sh = other.b[1]->world.translate;
                    const auto el = other.b[4]->world.translate;
                    const auto wr = other.b[kHand]->world.translate;
                    const auto hd = headBone->world.translate;
                    if (wr.GetDistance(hd) < 11.0f * s || el.GetDistance(hd) < 11.0f * s ||
                        wr.z > sh.z + 10.0f * s || el.z > sh.z + 6.0f * s ||
                        Dot(el - h.chest, fwd) < -10.0f * s) {
                        tapUnsafe = true;
                    }
                }
                h.tapSafeW = std::clamp(h.tapSafeW + (tapUnsafe ? -dt / 0.18f : dt / 0.3f), 0.0f, 1.0f);
                const float w = h.tapW * effW * h.tapSafeW;
                for (std::size_t i = 0; i < kChain; ++i) {
                    if (other.b[i]) BlendLocal(other.b[i], baseOther[i], w);
                }
            } else if (freeRestU > 0.005f) {
                for (std::size_t i = 0; i < kChain; ++i) {
                    if (other.b[i]) {
                        other.b[i]->local.rotate = baseOther[i].rotate;
                        other.b[i]->local.translate = baseOther[i].translate;
                    }
                }
            }
        };

        const auto& leftArm = right ? other : held;
        const auto& rightArm = right ? held : other;
        const auto& animL = h.mem[0].anim[kHand];
        const auto& animR = h.mem[1].anim[kHand];

        // 2.10.0: Detect worn gloves/gauntlets so palm-normal clearance self-adjusts for bare hands vs cloth/light/heavy armor!
        float gloveThick = 0.0f;
        {
            using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
            const auto handMask = static_cast<std::uint32_t>(Slot::kHands) | static_cast<std::uint32_t>(Slot::kForearms);
            for (auto& [obj, data] : a_actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); })) {
                const auto* arm = obj && data.second && data.second->IsWorn() ? obj->As<RE::TESObjectARMO>() : nullptr;
                if (!arm || !(static_cast<std::uint32_t>(arm->GetSlotMask().underlying()) & handMask)) continue;
                if (arm->IsHeavyArmor()) gloveThick = std::max(gloveThick, 0.36f);
                else if (arm->IsLightArmor()) gloveThick = std::max(gloveThick, 0.24f);
                else gloveThick = std::max(gloveThick, 0.14f);
            }
        }

        if (dualU <= 0.001f) {
            // Pure Single-Grip (or Show / Selfie / Film)
            // 2.9.6: Normalize Havok-inflated female hand scale before solving Hold/Tap so finger & palm geometry matches
            clampFemaleHandScale(held, effW);
            if (other.Whole() && (h.tapW > 0.01f || h.freeRestW > 0.01f)) clampFemaleHandScale(other, effW);
            Refresh(held.Top());
            h.inHand = (h.use == ArmUse::Show && !h.angleSet && !a_grip)
                           ? HoldShow(held, mem.anim[kHand], want, side, fwd, s, gloveThick)
                           : Hold(held, mem.anim[kHand], want, side, fwd, s, elbowRad, readPole, gloveThick);
            for (std::size_t i = 0; i < kChain; ++i) {
                if (held.b[i]) BlendLocal(held.b[i], mem.anim[i], effW);
            }
            clampFemaleHandScale(held, effW);
            mem.End(held);
            Refresh(held.Top());
            const auto& hand0 = held.b[kHand]->world;
            const Device dev0{ hand0.translate + hand0.rotate * (h.inHand.at * hand0.scale), Unit(hand0.rotate * h.inHand.normal), Unit(hand0.rotate * h.inHand.up) };
            runSingleTap(dev0);
            if (other.Whole() && (h.tapW > 0.01f || h.freeRestW > 0.01f)) clampFemaleHandScale(other, effW);
            otherMem.End(other);
            if ((h.tapW > 0.0f || h.freeRestW > 0.0f) && other.Top()) Refresh(other.Top());
        } else if (dualU >= 0.999f) {
            // Pure Dual-Grip two-thumb hold
            clampFemaleHandScale(held, effW);
            clampFemaleHandScale(other, effW);
            Refresh(held.Top());
            RE::NiPoint3 leftTgt{}, rightTgt{};
            computeDualTargets(want, leftTgt, rightTgt);
            Refresh(other.Top());
            const auto dr = HoldDual(leftArm, rightArm, animL, animR, want, rightV, fwd, s, bustPush, leftTgt, rightTgt, right, gloveThick);
            h.inHand = dr.inHand;
            for (std::size_t i = 0; i < kChain; ++i) {
                if (held.b[i]) BlendLocal(held.b[i], mem.anim[i], effW);
                if (other.b[i]) BlendLocal(other.b[i], otherMem.anim[i], effW);
            }
            clampFemaleHandScale(held, effW);
            clampFemaleHandScale(other, effW);
            mem.End(held);
            otherMem.End(other);
            Refresh(held.Top());
            if (other.Top()) Refresh(other.Top());
        } else {
            // Smooth 0.6s Single <-> Dual Grip transition: compute Single, snapshot both arms, restore anim,
            // compute Dual, and SLERP-blend every bone of both arms + phone hand-space offset cleanly!
            clampFemaleHandScale(held, effW);
            clampFemaleHandScale(other, effW);
            Refresh(held.Top());
            const InHand singleIn = Hold(held, mem.anim[kHand], want, side, fwd, s, elbowRad, readPole, gloveThick);
            std::array<RE::NiTransform, kChain> singleHeld{}, singleOther{};
            for (std::size_t i = 0; i < kChain; ++i) {
                if (held.b[i]) BlendLocal(held.b[i], mem.anim[i], effW), singleHeld[i] = held.b[i]->local;
            }
            Refresh(held.Top());
            const auto& handS = held.b[kHand]->world;
            const Device devS{ handS.translate + handS.rotate * (singleIn.at * handS.scale), Unit(handS.rotate * singleIn.normal), Unit(handS.rotate * singleIn.up) };
            runSingleTap(devS);
            for (std::size_t i = 0; i < kChain; ++i) {
                if (other.b[i]) singleOther[i] = other.b[i]->local;
            }
            // Restore animation baseline for Dual-Grip solve (preserving live bone scales!)
            for (std::size_t i = 0; i < kChain; ++i) {
                if (held.b[i]) {
                    held.b[i]->local.rotate = mem.anim[i].rotate;
                    held.b[i]->local.translate = mem.anim[i].translate;
                }
                if (other.b[i]) {
                    other.b[i]->local.rotate = otherMem.anim[i].rotate;
                    other.b[i]->local.translate = otherMem.anim[i].translate;
                }
            }
            Refresh(held.Top());
            if (other.Top()) Refresh(other.Top());
            RE::NiPoint3 leftTgt{}, rightTgt{};
            computeDualTargets(want, leftTgt, rightTgt);
            const auto dr = HoldDual(leftArm, rightArm, animL, animR, want, rightV, fwd, s, bustPush, leftTgt, rightTgt, right, gloveThick);
            for (std::size_t i = 0; i < kChain; ++i) {
                if (held.b[i]) {
                    BlendLocal(held.b[i], mem.anim[i], effW);
                    BlendLocal(held.b[i], singleHeld[i], dualU);
                }
                if (other.b[i]) {
                    BlendLocal(other.b[i], otherMem.anim[i], effW);
                    BlendLocal(other.b[i], singleOther[i], dualU);
                }
            }
            h.inHand.at = singleIn.at + (dr.inHand.at - singleIn.at) * dualU;
            h.inHand.normal = Unit(singleIn.normal * (1.0f - dualU) + dr.inHand.normal * dualU, dr.inHand.normal);
            h.inHand.up = Unit(singleIn.up * (1.0f - dualU) + dr.inHand.up * dualU, dr.inHand.up);
            mem.End(held);
            otherMem.End(other);
            Refresh(held.Top());
            if (other.Top()) Refresh(other.Top());
        }

        // Notify OGaze which arms Oculory is currently holding so OGaze disables shoulder twist on them
        OGazeLink::SetHandHeld(a_actor, right, effW > 0.1f && !h.leaving);
        OGazeLink::SetHandHeld(a_actor, !right, effW > 0.1f && !h.leaving && (dualU > 0.05f || h.tapW > 0.1f || h.freeRestW > 0.1f));

        h.holds = true;
        const auto& hand = held.b[kHand]->world;
        const Device dev{ hand.translate + hand.rotate * (h.inHand.at * hand.scale), Unit(hand.rotate * h.inHand.normal), Unit(hand.rotate * h.inHand.up) };
        h.snap.valid = true;
        h.snap.hand = h.hand;
        h.snap.scale = s;
        h.snap.bust = body->bust;
        h.snap.head = headBone->world.translate;
        h.snap.face = face;
        h.snap.chest = body->chest;
        h.snap.targetPoint = aimPoint;
        h.snap.right = rightV;
        h.snap.fwd = fwd;
        h.snap.up = up;
        h.snap.shoulder = held.b[1] ? held.b[1]->world.translate : RE::NiPoint3{};
        h.snap.elbow = held.b[4] ? held.b[4]->world.translate : RE::NiPoint3{};
        h.snap.wrist = hand.translate;
        h.snap.devAt = dev.at;
        h.snap.devNormal = dev.normal;
        h.snap.devUp = dev.up;
        if (h.angleSet) {
            h.snap.reached = h.angle;
            const auto rel = (dev.at - headBone->world.translate) * (1.0f / std::max(0.3f, s));
            h.snap.reached.at = { Dot(rel, rightV), Dot(rel, fwd), Dot(rel, up) };
            ReadTurn(dev, aimPoint, up, h.snap.reached.yaw, h.snap.reached.pitch, h.snap.reached.roll);
            h.snap.reached = AngleCore::Clamp(std::move(h.snap.reached));
        }
        // 2.9.5: Always update put/putOther every frame so LockArmsBeforeDraw can detect parent-bone/locomotion world drift!
        h.handNode.reset(held.b[kHand]);
        h.otherNode.reset(other.b[kHand]);
        h.put = hand.translate;
        h.putOther = other.b[kHand] ? other.b[kHand]->world.translate : RE::NiPoint3{};
        h.feetZ = a_actor->GetPosition().z;
        h.off = dev.at.GetDistance(want.at);
        // 2.8.7 / 2.10.3: ALWAYS preserve true previous-frame world transforms on arm bones (including on a_relock!)
        // so HDT-SMP cloth/sleeves and DLSS 5 NR motion vectors never see idle-snap velocity spikes!
        if (!a_relock) {
            for (std::size_t i = 0; i < kChain; ++i) {
                if (auto* b = held.b[i]) {
                    b->previousWorld = h.prevHeldValid ? h.prevHeldWorld[i] : b->world;
                    h.prevHeldWorld[i] = b->world;
                }
                if (auto* b = other.b[i]) {
                    b->previousWorld = h.prevOtherValid ? h.prevOtherWorld[i] : b->world;
                    h.prevOtherWorld[i] = b->world;
                }
            }
            h.prevHeldValid = true;
            h.prevOtherValid = true;
        } else if (h.prevHeldValid) {
            for (std::size_t i = 0; i < kChain; ++i) {
                if (auto* b = held.b[i]) b->previousWorld = h.prevHeldWorld[i];
                if (h.prevOtherValid) if (auto* b = other.b[i]) b->previousWorld = h.prevOtherWorld[i];
            }
        }
        CarryBounds(h, root, held, other, s, now);   // 2.6.0
    }

    std::optional<HeldDevice> DeviceInHand(RE::Actor* a_actor)
    {
        auto* root = a_actor && g_armCount.load() ? a_actor->Get3D(false) : nullptr;
        if (!root) return std::nullopt;
        std::scoped_lock armLock(g_armMx);
        for (const auto& h : g_arms) {
            if (h.fid != a_actor->GetFormID()) continue;
            auto* hand = Bone(root, h.hand == 'l' ? "NPC L Hand [LHnd]" : "NPC R Hand [RHnd]");
            if (!h.holds || !hand) return std::nullopt;
            const auto& w = hand->world;
            return HeldDevice{ hand, w.translate + w.rotate * (h.inHand.at * w.scale), Unit(w.rotate * h.inHand.normal), Unit(w.rotate * h.inHand.up), std::clamp(root->world.scale, 0.3f, 3.0f) };
        }
        return std::nullopt;
    }

    // 2.8.0 / 2.8.8: eye-first, head-limited object gaze (phone screen, selfie lens, ShowPhone) with OGaze yield.
    struct Gazing
    {
        RE::FormID fid = 0;
        RE::NiPoint3 at;
        float dead = 0.35f, w = 0.0f;
        float eyeYaw = 0.0f, eyePitch = 0.0f;     // smoothed residual eye angles (rad)
        float normYaw = 0.0f, normPitch = 0.0f;   // 2.9.1: cached normalized modifiers for post-OGaze frame callback
        float blinkVal = 0.0f;
        bool eyeActive = false;
        float saccadeT = 0.0f;                    // subtle reading micro-saccade timer
        float blinkT = 0.0f;                      // soft blink timer on larger gaze shifts
        bool wroteEyes = false;
        bool htPaused = false;                    // 2.10.3: true while Havok bHeadTrack is paused so Skyrim doesn't nod-fight ArmPose::Look
        std::chrono::steady_clock::time_point until{}, last{};
        ArmPose::HeadMemory mem;
    };
    static std::vector<Gazing> g_gazes;   // game thread
    void GazeAt(RE::Actor* a_actor, const RE::NiPoint3& a_at, float a_dead)
    {
        if (!a_actor || a_actor->GetFormID() == 0x14 || !std::isfinite(a_at.x + a_at.y + a_at.z)) return;
        const auto now = std::chrono::steady_clock::now();
        const auto fid = a_actor->GetFormID();
        auto it = std::find_if(g_gazes.begin(), g_gazes.end(), [&](const Gazing& g) { return g.fid == fid; });
        if (it == g_gazes.end()) {
            if (g_gazes.size() >= 24) return;
            g_gazes.emplace_back();
            it = std::prev(g_gazes.end());
            it->fid = fid, it->last = now;
        }
        // (the device moves with the hand that holds it: its place of the last frame, a little smoothed)
        it->at = it->w > 0.0f && it->at.GetDistance(a_at) < 30.0f ? it->at + (a_at - it->at) * 0.35f : a_at;
        it->dead = a_dead;
        it->until = now + std::chrono::milliseconds(150);
    }
    bool Gazing(RE::Actor* a_actor)
    {
        if (!a_actor || g_gazes.empty()) return false;
        const auto fid = a_actor->GetFormID();
        const auto now = std::chrono::steady_clock::now();
        return std::any_of(g_gazes.begin(), g_gazes.end(), [&](const Gazing& g) { return g.fid == fid && (g.w > 0.05f || now < g.until); });
    }
    static bool HasHdtSmp()
    {
        static const bool s_has = GetModuleHandleA("hdtsmp64.dll") != nullptr;
        return s_has;
    }
    static void StepGaze(bool a_allowPaused, bool a_relock)
    {
        if (g_gazes.empty()) return;
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        const auto studioFid = SelfieStudio::Open() ? SelfieStudio::EditingActor() : 0;
        if (paused && !a_allowPaused && !studioFid) return;
        const bool eyeGaze = Config::Get("wcEyeGaze") != json(false);
        const bool skipSmpHair = HasHdtSmp();
        const auto maxDownV = Config::Get("wcGazeHeadMaxDown");
        const float maxDownDeg = std::clamp(maxDownV.is_number() ? static_cast<float>(maxDownV.get<double>()) : 26.0f, 10.0f, 45.0f);
        const float maxDownRad = maxDownDeg * kDegToRad;
        const auto now = std::chrono::steady_clock::now();
        std::erase_if(g_gazes, [&](Gazing& g) {
            if (paused && g.fid != studioFid) return false;
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(g.fid);
            auto* root = actor && actor->Is3DLoaded() ? actor->Get3D(false) : nullptr;
            if (!root || actor->IsDead()) return true;
            const float dt = a_relock ? 0.0f : std::clamp(std::chrono::duration<float>(now - g.last).count(), 0.0f, 0.1f);
            if (!a_relock) g.last = now;
            const bool ogazeOwns = OGazeLink::IsDriving(actor);
            const bool on = !ogazeOwns && now < g.until && !actor->IsInCombat() && !Scenes::In(actor) && !actor->IsInKillMove() && !actor->IsInRagdollState();
            if (!a_relock) {
                g.w = g.fid == studioFid && on ? 1.0f : std::clamp(g.w + (on ? dt / 0.70f : -dt / 0.80f), 0.0f, 1.0f);
                // 2.10.3: Pause vanilla Havok bHeadTrack while Oculory drives the head so passersby/dialogue never nod-fight!
                const bool wantPause = g.w > 0.01f && !ogazeOwns;
                if (wantPause != g.htPaused) {
                    actor->SetGraphVariableBool("bHeadTrack", !wantPause);
                    g.htPaused = wantPause;
                }
            } else {
                // 2.10.1: Skip redundant head relock when Neck & Head locals already match mem.ours (zero SMP hair disturb!)
                auto *neck = Bone(root, "NPC Neck [Neck]"), *head = Bone(root, "NPC Head [Head]");
                if (neck && head && g.mem.mem.set[0] && g.mem.mem.set[1] &&
                    ArmMemory::Same(neck->local, g.mem.mem.ours[0]) && ArmMemory::Same(head->local, g.mem.mem.ours[1])) {
                    return false;
                }
            }
            const float w = g.w * g.w * (3.0f - 2.0f * g.w);
            // 2.9.6 / 2.10.0: Body-anchored temporally-smoothed head gaze + skip CarryBelow on HDT-SMP hair bone chains!
            const bool done = ArmPose::Look(root, g.mem, { 0.0f, 1.0f, 0.0f }, g.at, g.dead, 1.3f, w, eyeGaze, maxDownRad, a_relock ? 0.0f : dt, skipSmpHair);
            // Drive BOTH modifierKeyFrame and final rendered modifier3 (LookDown 8, LookLeft 9, LookRight 10, LookUp 11);
            // NEVER write BlinkLeft/BlinkRight (0/1)!
            if (auto* fg = actor->GetFaceGenAnimationData(); fg && !ogazeOwns) {
                if (eyeGaze && w > 0.01f) {
                    const float alpha = g.fid == studioFid ? 1.0f : (1.0f - std::exp(-dt / 0.07f));
                    g.eyeYaw += (g.mem.eyeYawRad - g.eyeYaw) * alpha;
                    g.eyePitch += (g.mem.eyePitchRad - g.eyePitch) * alpha;
                    g.saccadeT += dt;
                    const float phase = static_cast<float>(g.fid & 0xFFu) * 0.17f;
                    const float microY = (g.fid == studioFid) ? 0.0f : (0.032f * std::sin(g.saccadeT * 2.1f + phase) + 0.016f * std::sin(g.saccadeT * 5.3f));
                    const float microP = (g.fid == studioFid) ? 0.0f : (0.020f * std::sin(g.saccadeT * 1.4f + phase * 1.3f));
                    const float normYaw = std::clamp((g.eyeYaw + microY) / 0.628f, -1.0f, 1.0f) * w;
                    const float normPitch = std::clamp((g.eyePitch + microP) / 0.524f, -1.0f, 1.0f) * w;
                    g.normYaw = normYaw;
                    g.normPitch = normPitch;
                    g.blinkVal = 0.0f;
                    g.eyeActive = true;
                    const float vDown = normPitch < 0.0f ? -normPitch : 0.0f;
                    const float vLeft = normYaw < 0.0f ? -normYaw : 0.0f;
                    const float vRight = normYaw > 0.0f ? normYaw : 0.0f;
                    const float vUp = normPitch > 0.0f ? normPitch : 0.0f;
                    RE::BSSpinLockGuard guard(fg->lock);
                    fg->eyesHeadingOffset = 0.0f;
                    fg->eyesPitchOffset = 0.0f;
                    fg->modifierKeyFrame.SetValue(8, vDown);
                    fg->modifierKeyFrame.SetValue(9, vLeft);
                    fg->modifierKeyFrame.SetValue(10, vRight);
                    fg->modifierKeyFrame.SetValue(11, vUp);
                    fg->modifier3.SetValue(8, vDown);
                    fg->modifier3.SetValue(9, vLeft);
                    fg->modifier3.SetValue(10, vRight);
                    fg->modifier3.SetValue(11, vUp);
                    g.wroteEyes = true;
                } else {
                    g.eyeActive = false;
                    if (g.wroteEyes) {
                        RE::BSSpinLockGuard guard(fg->lock);
                        for (std::uint32_t idx : { 8u, 9u, 10u, 11u }) {
                            fg->modifierKeyFrame.SetValue(idx, 0.0f);
                            fg->modifier3.SetValue(idx, 0.0f);
                        }
                        g.wroteEyes = false;
                    }
                }
            } else {
                g.eyeActive = false;
            }
            static int s_told = 0;
            if (!a_relock && done && g.w >= 1.0f && s_told < 3) ++s_told, logger::info("Poses: eye-first gaze on device (body-anchored, head {:.0f} deg, eyes yaw {:.0f} / pitch {:.0f} deg)",
                g.mem.turned * 57.2958f, g.eyeYaw * 57.2958f, g.eyePitch * 57.2958f);
            const bool erase = !a_relock && g.w <= 0.0f && !on;
            if (erase && g.htPaused) {
                actor->SetGraphVariableBool("bHeadTrack", true);
                g.htPaused = false;
            }
            return erase;
        });
    }

    void GazeFrames(bool a_allowPaused)
    {
        if (g_gazes.empty()) return;
        StepGaze(a_allowPaused, false);
    }

    // 2.9.6: Pre-Draw Head Gaze Lock (called in Eyes::BeforeDraw right before Main::Draw alongside LockArmsBeforeDraw):
    // Re-applies the exact smoothed body-anchored head orientation (dt=0) if Skyrim's post-camera animation/headtracking
    // or OGaze overwrote Neck/Head after PlayerCamera::Update — completely eliminating frame-to-frame nodding!
    void LockGazeBeforeDraw()
    {
        if (g_gazes.empty()) return;
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        if (paused) return;
        StepGaze(false, true);
    }

    // 2.10.1: True Pre-Physics Lock (invoked from Main::Update+0xc26 BEFORE Faster HDT-SMP steps cloth/hair physics
    // and BEFORE OGaze!). Immediately puts any animation-overwritten phone arms & head gaze back onto the phone so
    // Faster HDT-SMP NEVER sees a 1-frame snap back to idle — eliminating Aranea's sleeve swing and Serana's hair shake!
    void LockBeforePhysics(int a_site)
    {
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        if (paused) return;
        LockGazeBeforeDraw();
        if (LockArmsBeforeDraw(a_site)) Slate::SyncBeforeDraw();
    }

    // 2.10.0: Invoked from OGaze's AddFrameCallback inside Main::Update+0xc26 (AFTER Faster HDT-SMP & OGaze):
    // Re-applies FaceGen eye modifiers and only touches arms/head if OGaze or another mod actually overwrote them.
    void ApplyEyeGaze(float)
    {
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        if (paused) return;
        LockGazeBeforeDraw();
        if (LockArmsBeforeDraw(2)) Slate::SyncBeforeDraw();
        if (g_gazes.empty()) return;
        for (const auto& g : g_gazes) {
            if (!g.eyeActive) continue;
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(g.fid);
            if (!actor || !actor->Is3DLoaded() || actor->IsDead() || OGazeLink::IsDriving(actor)) continue;
            if (auto* fg = actor->GetFaceGenAnimationData()) {
                const float vDown = g.normPitch < 0.0f ? -g.normPitch : 0.0f;
                const float vLeft = g.normYaw < 0.0f ? -g.normYaw : 0.0f;
                const float vRight = g.normYaw > 0.0f ? g.normYaw : 0.0f;
                const float vUp = g.normPitch > 0.0f ? g.normPitch : 0.0f;
                RE::BSSpinLockGuard guard(fg->lock);
                fg->eyesHeadingOffset = 0.0f;
                fg->eyesPitchOffset = 0.0f;
                fg->modifierKeyFrame.SetValue(8, vDown);
                fg->modifierKeyFrame.SetValue(9, vLeft);
                fg->modifierKeyFrame.SetValue(10, vRight);
                fg->modifierKeyFrame.SetValue(11, vUp);
                fg->modifier3.SetValue(8, vDown);
                fg->modifier3.SetValue(9, vLeft);
                fg->modifier3.SetValue(10, vRight);
                fg->modifier3.SetValue(11, vUp);
            }
        }
    }

    void ArmFrames(bool a_allowPaused)
    {
        if (g_armCount.load() == 0) return;
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        const auto studioFid = SelfieStudio::Open() ? SelfieStudio::EditingActor() : 0;
        if (paused && !a_allowPaused && !studioFid) return;   // 2.2.0: nothing is animated: the arms stay as they are
        std::vector<std::pair<RE::FormID, bool>> held;
        {
            std::scoped_lock armLock(g_armMx);
            for (const auto& h : g_arms) {
                if (paused && h.fid != studioFid) continue;
                held.emplace_back(h.fid, h.use == ArmUse::Selfie);
            }
        }
        for (const auto& [fid, selfie] : held) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid);
            if (actor && actor->Is3DLoaded()) {
                // 2.6.1: in a scene (looked up before the arms' lock is taken)
                const bool scene = Scenes::MayHold(actor);
                std::optional<Scenes::Grip> grip;
                if (scene) grip = Scenes::Hold(actor, selfie);
                ArmFrame(actor, scene, grip);
                continue;
            }
            std::scoped_lock armLock(g_armMx);   // gone or unloaded: let go
            std::erase_if(g_arms, [&](const ArmHold& h) { return h.fid == fid; });
            g_armCount = static_cast<int>(g_arms.size());
        }
        if (Config::Get("wcPoseProbe") != json(false)) DumpNearbyPoses(false);
    }

    // 2.9.9: Per-actor post-animation hook (called right after Character::UpdateAnimation, BEFORE Faster HDT-SMP steps
    // cloth physics!). Re-applies this actor's held arms + gaze immediately with dt=0 so HDT-SMP sleeves/capes NEVER see
    // a 1-frame snap-back to idle and LockArmsBeforeDraw rescues drop to 0!
    void LockActorPostAnim(RE::Actor* a_actor)
    {
        if (!a_actor || (g_armCount.load() == 0 && g_gazes.empty())) return;
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        if (paused || a_actor->IsDead() || !a_actor->Is3DLoaded()) return;
        const auto fid = a_actor->GetFormID();
        // Gaze relock (dt = 0) for this actor alone
        if (!g_gazes.empty()) {
            const auto it = std::find_if(g_gazes.begin(), g_gazes.end(), [&](const Gazing& g) { return g.fid == fid; });
            if (it != g_gazes.end() && it->w > 0.001f && !OGazeLink::IsDriving(a_actor)) {
                if (auto* root = a_actor->Get3D(false)) {
                    const bool eyeGaze = Config::Get("wcEyeGaze") != json(false);
                    const auto maxDownV = Config::Get("wcGazeHeadMaxDown");
                    const float maxDownRad = std::clamp(maxDownV.is_number() ? static_cast<float>(maxDownV.get<double>()) : 26.0f, 10.0f, 45.0f) * kDegToRad;
                    const float w = it->w * it->w * (3.0f - 2.0f * it->w);
                    ArmPose::Look(root, it->mem, { 0.0f, 1.0f, 0.0f }, it->at, it->dead, 1.3f, w, eyeGaze, maxDownRad, 0.0f, HasHdtSmp());
                }
            }
        }
        // Arm relock (dt = 0) for this actor alone
        if (g_armCount.load() == 0) return;
        bool hasArm = false, isSelfie = false;
        {
            std::scoped_lock armLock(g_armMx);
            for (const auto& h : g_arms) {
                if (h.fid == fid && !h.leaving && h.holds) {
                    hasArm = true;
                    isSelfie = (h.use == ArmUse::Selfie);
                    break;
                }
            }
        }
        if (!hasArm) return;
        const bool scene = Scenes::MayHold(a_actor);
        std::optional<Scenes::Grip> grip;
        if (scene) grip = Scenes::Hold(a_actor, isSelfie);
        ArmFrame(a_actor, scene, grip, true);
    }

    // 2.9.4: Pre-Draw Arm Lock Pass (called from Eyes::BeforeDraw right before Main::Draw):
    // Checks whether Skyrim's background animation batches or OGaze overwrote our held/tapping arms AFTER PlayerCamera::Update.
    // Zero cost when untouched; if any arm bone moved away from mem.ours, immediately re-solves with dt = 0 before rendering!
    bool LockArmsBeforeDraw(int a_site)
    {
        if (g_armCount.load() == 0) return false;
        const bool paused = RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused();
        if (paused) return false;
        const int si = std::clamp(a_site, 0, 3);
        std::vector<std::pair<RE::FormID, bool>> dirty;
        {
            std::scoped_lock armLock(g_armMx);
            for (auto& h : g_arms) {
                if (h.leaving || !h.holds) continue;
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(h.fid);
                auto* root = actor && actor->Is3DLoaded() && !actor->IsDead() ? actor->Get3D(false) : nullptr;
                if (!root) continue;
                const bool right = h.hand != 'l';
                const auto held = Find(root, right), other = Find(root, !right);
                const auto &mem = h.mem[right ? 1 : 0], &otherMem = h.mem[right ? 0 : 1];
                auto overwritten = [](const Arm& a, const ArmMemory& m) {
                    for (std::size_t i : { std::size_t{ 1 }, std::size_t{ 4 }, kHand }) {
                        if (a.b[i] && m.set[i] && !ArmMemory::Same(a.b[i]->local, m.ours[i])) return true;
                    }
                    return false;
                };
                const bool worldDrifted = (h.handNode && h.handNode->world.translate.GetDistance(h.put) > 1.25f) ||
                                          (h.otherNode && (h.tapW > 0.05f || h.lastDualU > 0.05f || h.freeRestW > 0.05f) &&
                                              h.otherNode->world.translate.GetDistance(h.putOther) > 1.25f);
                const bool locDirty = overwritten(held, mem) || (other.Whole() && overwritten(other, otherMem));
                if (worldDrifted || locDirty) {
                    ++h.rescued;
                    ++h.rescueSite[static_cast<std::size_t>(si)];
                    if (locDirty) ++h.rescueLocal;
                    if (worldDrifted) ++h.rescueWorld;
                    dirty.emplace_back(h.fid, h.use == ArmUse::Selfie);
                }
            }
        }
        for (const auto& [fid, selfie] : dirty) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid);
            if (!actor || !actor->Is3DLoaded()) continue;
            const bool scene = Scenes::MayHold(actor);
            std::optional<Scenes::Grip> grip;
            if (scene) grip = Scenes::Hold(actor, selfie);
            ArmFrame(actor, scene, grip, true);
        }
        return !dirty.empty();
    }

    // 2.10.0: Comprehensive per-NPC body, armor, skeleton, hand-scale, animation & phone-local bone diagnostic probe!
    int DumpNearbyPoses(bool a_all)
    {
        if (g_armCount.load() == 0) return 0;
        static std::set<std::string> s_seen;
        if (a_all) s_seen.clear();
        struct SnapReq {
            RE::FormID fid = 0;
            ArmUse use = ArmUse::Read;
            char hand = 'r';
            int tap = 0;
            float tapW = 0.0f, safeW = 0.0f, restW = 0.0f, dualU = 0.0f, weight = 0.0f, bust = 10.0f, off = 0.0f;
            std::uint32_t rescued = 0, rLocal = 0, rWorld = 0;
            std::array<std::uint32_t, 4> rSite{};
            ArmSnapshot snap;
        };
        std::vector<SnapReq> reqs;
        {
            std::scoped_lock armLock(g_armMx);
            for (const auto& h : g_arms) {
                if (h.leaving || !h.holds || h.weight < 0.95f || !h.snap.valid) continue;
                if (h.lastDualU > 0.05f && h.lastDualU < 0.98f) continue;   // wait for Dual transition to settle before logging
                reqs.push_back({ h.fid, h.use, h.hand, h.tap, h.tapW, h.tapSafeW, h.freeRestW, h.lastDualU, h.weight, h.snap.bust, h.off, h.rescued, h.rescueLocal, h.rescueWorld, h.rescueSite, h.snap });
            }
        }
        int wrote = 0;
        for (const auto& rq : reqs) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(rq.fid);
            auto* root = actor && actor->Is3DLoaded() ? actor->Get3D(false) : nullptr;
            if (!actor || !root) continue;
            const char* mode = rq.use == ArmUse::Show ? "Show" : rq.use == ArmUse::Selfie ? "Selfie" : rq.use == ArmUse::Film ? "Film" : (rq.dualU > 0.5f ? "Dual" : "Single");
            const auto sitState = actor->AsActorState() ? actor->AsActorState()->GetSitSleepState() : RE::SIT_SLEEP_STATE::kNormal;
            const bool sitting = sitState == RE::SIT_SLEEP_STATE::kIsSitting;
            const std::string key = std::format("{:08X}:{}:{}:{}", rq.fid, mode, rq.hand, sitting ? "sit" : "stand");
            if (!a_all && s_seen.contains(key)) continue;
            s_seen.insert(key);

            const auto* base = actor->GetActorBase();
            const auto* race = actor->GetRace();
            const char* rawName = actor->GetDisplayFullName();
            const std::string name = rawName && *rawName ? Util::GameText(rawName) : std::format("{:08X}", rq.fid);
            const char* raceEdid = race && race->GetFormEditorID() ? race->GetFormEditorID() : "?";
            const float actorWt = base ? base->GetWeight() : -1.0f;
            const float actorSc = actor->GetScale();
            const bool isFem = base && base->IsFemale();
            const bool has3ba = Bone(root, "L Breast01") != nullptr || Bone(root, "R Breast01") != nullptr;
            const bool hasXpmsse = Bone(root, "CME Body [Body]") != nullptr || Bone(root, "NPC L Finger10 [LF10]") != nullptr;
            // Count HDT/SMP bones & inspect worn torso/hands/forearms/hair armor
            int hdtBones = 0;
            std::function<void(RE::NiAVObject*)> countSmp = [&](RE::NiAVObject* o) {
                if (!o) return;
                if (o->AsNode() && ArmPose::LooksLikeSmpChain(o)) ++hdtBones;
                if (auto* n = o->AsNode()) for (auto& c : n->GetChildren()) if (c) countSmp(c.get());
            };
            countSmp(root);

            std::string wornDesc;
            float gloveThick = 0.0f;
            {
                using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
                const auto interest = static_cast<std::uint32_t>(Slot::kBody) | static_cast<std::uint32_t>(Slot::kHands) |
                                      static_cast<std::uint32_t>(Slot::kForearms) | static_cast<std::uint32_t>(Slot::kHair) | static_cast<std::uint32_t>(Slot::kLongHair);
                for (auto& [obj, data] : actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); })) {
                    const auto* arm = obj && data.second && data.second->IsWorn() ? obj->As<RE::TESObjectARMO>() : nullptr;
                    if (!arm) continue;
                    const auto m = static_cast<std::uint32_t>(arm->GetSlotMask().underlying());
                    if (!(m & interest)) continue;
                    const char* an = arm->GetName();
                    const char* ty = arm->IsHeavyArmor() ? "Heavy" : arm->IsLightArmor() ? "Light" : "Cloth";
                    if (m & (static_cast<std::uint32_t>(Slot::kHands) | static_cast<std::uint32_t>(Slot::kForearms))) {
                        gloveThick = std::max(gloveThick, arm->IsHeavyArmor() ? 0.36f : arm->IsLightArmor() ? 0.24f : 0.14f);
                    }
                    if (!wornDesc.empty()) wornDesc += "; ";
                    wornDesc += std::format("{} [{}, mask=0x{:X}]", an && *an ? an : "?", ty, m);
                }
            }

            // Phone basis (R, U, N)
            const auto N = Unit(rq.snap.devNormal);
            const auto U = Unit(rq.snap.devUp - N * Dot(rq.snap.devUp, N), rq.snap.up);
            auto R = Unit(Cross(U, N), rq.snap.right);
            if (Dot(R, rq.snap.right) < 0.0f) R = R * -1.0f;
            auto toPhone = [&](const RE::NiPoint3& p) -> std::string {
                const auto d = p - rq.snap.devAt;
                const float pr = Dot(d, R), pu = Dot(d, U), pn = Dot(d, N);
                const bool clip = std::abs(pr) < 2.55f && std::abs(pu) < 5.65f && pn > -0.30f && pn < 0.28f;
                return std::format("({:+.2f},{:+.2f},{:+.2f}){}", pr, pu, pn, clip ? "[CLIP!]" : "");
            };

            const auto armL = Find(root, false), armR = Find(root, true);
            const auto hpL = MeasureHand(armL, rq.snap.scale, gloveThick);
            const auto hpR = MeasureHand(armR, rq.snap.scale, gloveThick);
            auto dumpArm = [&](const char* lbl, const Arm& arm, const HandProfile& hp) -> std::string {
                if (!arm.Whole()) return std::format("  {} hand: incomplete\n", lbl);
                const auto wr = arm.b[kHand]->world.translate;
                const auto el = arm.b[4]->world.translate;
                const auto sh = arm.b[1]->world.translate;
                const float elDeg = std::acos(std::clamp(Dot(Unit(sh - el), Unit(wr - el)), -1.0f, 1.0f)) * 57.29578f;
                std::string tips;
                for (int f = 0; f < 5; ++f) {
                    if (auto* b = arm.Finger(f, 2)) tips += std::format(" F{}={}", f, toPhone(b->world.translate));
                }
                return std::format("  {} hand: locSc={:.3f} wldSc={:.3f} palmLen={:.2f}(r={:.2f}) palmW={:.2f} thick={:.2f} elbow={:.1f}deg | wrist={} elbow={} | tips:{}\n",
                    lbl, arm.b[kHand]->local.scale, hp.handScale, hp.palmLen, hp.palmRatio, hp.palmWidth, hp.palmThick, elDeg, toPhone(wr), toPhone(el), tips);
            };

            std::string block;
            block += std::format("=== {} [{:08X}] | mode={} hand={} sit={} | sex={} race={} wt={:.0f} actSc={:.3f} rootSc={:.3f} spnSc={:.3f} 3BA={} XPMSSE={} hdtNodes={}\n",
                name, rq.fid, mode, rq.hand, sitting ? 1 : 0, isFem ? "F" : "M", raceEdid, actorWt, actorSc, root->world.scale, rq.snap.scale, has3ba ? 1 : 0, hasXpmsse ? 1 : 0, hdtBones);
            block += std::format("  state: dualU={:.2f} tap={} tapW={:.2f} safeW={:.2f} restW={:.2f} bust={:.1f} devOff={:.2f}u rescued={} (pre={} post={} ogz={} drw={} | loc={} wld={}) ogaze={} hdtSmp={}\n",
                rq.dualU, rq.tap, rq.tapW, rq.safeW, rq.restW, rq.bust, rq.off, rq.rescued, rq.rSite[0], rq.rSite[1], rq.rSite[2], rq.rSite[3], rq.rLocal, rq.rWorld, OGazeLink::IsDriving(actor) ? 1 : 0, HasHdtSmp() ? 1 : 0);
            block += std::format("  worn: {}\n", wornDesc.empty() ? "bare" : wornDesc);
            block += dumpArm("L", armL, hpL);
            block += dumpArm("R", armR, hpR);
            Probe::WritePose(block);
            ++wrote;
        }
        return wrote;
    }

    // 2.1.6 / 2.9.4: Full both-arm telemetry (held + tapping/free arm drift, weights, Dual-Grip, and pre-draw rescues).
    void ArmDrawn()
    {
        static std::atomic<int> s_told{ 0 };
        if (g_armCount.load() == 0 || s_told.load() >= 12) return;
        std::unique_lock armLock(g_armMx, std::try_to_lock);
        if (!armLock) return;
        for (auto& h : g_arms) {
            if (h.told || h.leaving || h.weight < 1.0f || !h.handNode) continue;
            h.told = true;
            ++s_told;
            const auto at = h.handNode->world.translate;
            const float heldDrift = at.GetDistance(h.put);
            const float otherDrift = h.otherNode ? h.otherNode->world.translate.GetDistance(h.putOther) : -1.0f;
            const float heldLocS = h.handNode->local.scale, heldWldS = h.handNode->world.scale;
            const float othLocS = h.otherNode ? h.otherNode->local.scale : -1.0f;
            const float othWldS = h.otherNode ? h.otherNode->world.scale : -1.0f;
            const char* mode = h.use == ArmUse::Show ? "Show" : h.use == ArmUse::Selfie ? "Selfie" : h.use == ArmUse::Film ? "Film" : "Read";
            logger::info("Poses: {:08X}'s device arm is up ({}, hand {}): held z+{:.0f}u devOff {:.1f}u heldDrift {:.1f}u | otherDrift {:.1f}u tap={} tapW={:.2f} safeW={:.2f} restW={:.2f} dualU={:.2f} hSc={:.3f}/{:.3f} oSc={:.3f}/{:.3f} rescued={}",
                h.fid, mode, h.hand, at.z - h.feetZ, h.off, heldDrift, otherDrift, h.tap, h.tapW, h.tapSafeW, h.freeRestW, h.lastDualU, heldLocS, heldWldS, othLocS, othWldS, h.rescued);
            return;
        }
    }

    char PropHand(RE::Actor* a_actor)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        const auto prop = PropCenter(a_actor);
        if (!root || !prop) return 0;
        auto* r = Bone(root, "NPC R Hand [RHnd]");
        auto* l = Bone(root, "NPC L Hand [LHnd]");
        if (!r || !l) return 0;
        const float dr = prop->GetDistance(r->world.translate), dl = prop->GetDistance(l->world.translate);
        if (std::min(dr, dl) > 20.0f) return 0;
        return dr <= dl ? 'r' : 'l';
    }

    // A body as points: its bones and the middle of each limb, so a hand on a thigh or a back counts.
    std::vector<RE::NiPoint3> BodyPoints(RE::Actor* a_actor, char a_withoutArm)
    {
        static const char* kBody[] = { "NPC Pelvis [Pelv]", "NPC Spine [Spn0]", "NPC Spine1 [Spn1]", "NPC Spine2 [Spn2]", "NPC Neck [Neck]",
            "NPC Head [Head]", "NPC L Thigh [LThg]", "NPC R Thigh [RThg]", "NPC L Calf [LClf]", "NPC R Calf [RClf]", "NPC L Foot [Lft ]",
            "NPC R Foot [Rft ]", "NPC L UpperArm [LUar]", "NPC R UpperArm [RUar]", "NPC L Forearm [LLar]", "NPC R Forearm [RLar]",
            "NPC L Hand [LHnd]", "NPC R Hand [RHnd]" };
        std::vector<RE::NiPoint3> pts;
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return pts;
        const bool right = a_withoutArm == 'r';
        RE::NiPoint3 prev;
        bool have = false;
        for (const char* n : kBody) {
            const std::string_view name(n);
            if (a_withoutArm && (name.find(right ? " R UpperArm" : " L UpperArm") != std::string_view::npos || name.find(right ? " R Forearm" : " L Forearm") != std::string_view::npos ||
                                    name.find(right ? " R Hand" : " L Hand") != std::string_view::npos)) continue;   // the arm itself
            auto* b = Bone(root, n);
            if (!b) continue;
            const auto p = b->world.translate;
            if (have && p.GetDistance(prev) < 60.0f) pts.push_back((p + prev) * 0.5f);
            pts.push_back(p);
            prev = p;
            have = true;
        }
        return pts;
    }

    // A scene (OStim and the like): the hand touching nobody, their own body included; the one most clear of anyone.
    char SceneFreeHand(RE::Actor* a_actor, const std::vector<RE::Actor*>& a_others)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return 0;
        float best = 0.0f;
        char pick = 0;
        for (const char which : { 'r', 'l' }) {
            const bool right = which == 'r';
            const char* s = right ? "R" : "L";
            std::vector<RE::NiPoint3> hand;
            for (const auto& n : { std::format("NPC {} Hand [{}Hnd]", s, s), std::format("NPC {} Finger12 [{}F12]", s, s),
                     std::format("NPC {} Finger22 [{}F22]", s, s), std::format("NPC {} Finger02 [{}F02]", s, s) }) {
                if (auto* b = Bone(root, n.c_str())) hand.push_back(b->world.translate);
            }
            if (hand.empty()) continue;
            std::vector<RE::NiPoint3> others = BodyPoints(a_actor, which);
            for (auto* o : a_others) {
                if (!o || o == a_actor) continue;
                const auto pts = BodyPoints(o);
                others.insert(others.end(), pts.begin(), pts.end());
            }
            float clear = 1e9f;
            for (const auto& hp : hand) {
                for (const auto& op : others) clear = std::min(clear, hp.GetDistance(op));
            }
            if (clear > 14.0f && clear > best + (right ? 0.0f : 3.0f)) best = clear, pick = which;   // the right hand when both are free
        }
        return pick;
    }
}
