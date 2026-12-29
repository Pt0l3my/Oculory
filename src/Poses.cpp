#include "Oculory.h"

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
            for (const auto& [k, v] : j.items()) {
                if (v.is_string() && v.get<std::string>().size() == 1) g_hands[Util::Lower(k)] = v.get<std::string>()[0];
            }
        } catch (...) {}
    }
    void SaveHands()   // g_mx held
    {
        json j = json::object();
        for (const auto& [k, v] : g_hands) j[k] = std::string(1, v);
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

    // ---- vector helpers -------------------------------------------------------------------------------------------
    float Len(const RE::NiPoint3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
    RE::NiPoint3 Unit(const RE::NiPoint3& a, const RE::NiPoint3& a_else = { 0.0f, 0.0f, 1.0f })
    {
        const float l = Len(a);
        return l > 1e-5f ? RE::NiPoint3{ a.x / l, a.y / l, a.z / l } : a_else;
    }
    float Dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

    // The rotation turning direction a onto direction b (both unit), the shortest way.
    RE::NiMatrix3 Between(const RE::NiPoint3& a, const RE::NiPoint3& b)
    {
        RE::NiMatrix3 m;
        const auto v = Cross(a, b);
        const float c = std::clamp(Dot(a, b), -1.0f, 1.0f);
        const float s = Len(v);
        if (s < 1e-6f) {
            if (c > 0.0f) return m;   // identity
            // opposite: half a turn around any axis at a right angle to a
            auto axis = Unit(Cross(a, std::abs(a.x) < 0.9f ? RE::NiPoint3{ 1.0f, 0.0f, 0.0f } : RE::NiPoint3{ 0.0f, 1.0f, 0.0f }));
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    const float ai = i == 0 ? axis.x : i == 1 ? axis.y : axis.z, aj = j == 0 ? axis.x : j == 1 ? axis.y : axis.z;
                    m.entry[i][j] = 2.0f * ai * aj - (i == j ? 1.0f : 0.0f);
                }
            }
            return m;
        }
        const auto k = RE::NiPoint3{ v.x / s, v.y / s, v.z / s };
        const float t = 1.0f - c;
        m.entry[0][0] = c + k.x * k.x * t;
        m.entry[0][1] = k.x * k.y * t - k.z * s;
        m.entry[0][2] = k.x * k.z * t + k.y * s;
        m.entry[1][0] = k.y * k.x * t + k.z * s;
        m.entry[1][1] = c + k.y * k.y * t;
        m.entry[1][2] = k.y * k.z * t - k.x * s;
        m.entry[2][0] = k.z * k.x * t - k.y * s;
        m.entry[2][1] = k.z * k.y * t + k.x * s;
        m.entry[2][2] = c + k.z * k.z * t;
        return m;
    }
    RE::NiMatrix3 AxisAngle(const RE::NiPoint3& a_axis, float a_angle)
    {
        const auto k = Unit(a_axis);
        RE::NiMatrix3 m;
        const float c = std::cos(a_angle), s = std::sin(a_angle), t = 1.0f - c;
        m.entry[0][0] = c + k.x * k.x * t;
        m.entry[0][1] = k.x * k.y * t - k.z * s;
        m.entry[0][2] = k.x * k.z * t + k.y * s;
        m.entry[1][0] = k.y * k.x * t + k.z * s;
        m.entry[1][1] = c + k.y * k.y * t;
        m.entry[1][2] = k.y * k.z * t - k.x * s;
        m.entry[2][0] = k.z * k.x * t - k.y * s;
        m.entry[2][1] = k.z * k.y * t + k.x * s;
        m.entry[2][2] = c + k.z * k.z * t;
        return m;
    }
    RE::NiMatrix3 FromColumns(const RE::NiPoint3& a, const RE::NiPoint3& b, const RE::NiPoint3& c)
    {
        RE::NiMatrix3 m;
        m.entry[0][0] = a.x, m.entry[1][0] = a.y, m.entry[2][0] = a.z;
        m.entry[0][1] = b.x, m.entry[1][1] = b.y, m.entry[2][1] = b.z;
        m.entry[0][2] = c.x, m.entry[1][2] = c.y, m.entry[2][2] = c.z;
        return m;
    }

    // Turns a node in the world by a_rot (about its own origin) and brings its subtree's world places up to date.
    void TurnWorld(RE::NiAVObject* a_node, const RE::NiMatrix3& a_rot)
    {
        if (!a_node || !a_node->parent) return;
        const auto world = a_rot * a_node->world.rotate;
        a_node->local.rotate = a_node->parent->world.rotate.Transpose() * world;
        RE::NiUpdateData ud{};
        a_node->Update(ud);
    }

    RE::NiAVObject* Bone(RE::NiAVObject* a_root, const char* a_name) { return a_root ? a_root->GetObjectByName(a_name) : nullptr; }

    // 2.1.8: a_node hangs somewhere below a_above, however many nodes are in between.
    bool Below(const RE::NiAVObject* a_node, const RE::NiAVObject* a_above)
    {
        for (const RE::NiNode* n = a_node ? a_node->parent : nullptr; n; n = n->parent) {
            if (n == a_above) return true;
        }
        return false;
    }
    // A bone that does not hang below the one that carries it (a flattened tree) is carried by hand: its place in the
    // world after its carrier turned by a_rot about a_pivot.
    void Carry(RE::NiAVObject* a_node, const RE::NiPoint3& a_pivot, const RE::NiMatrix3& a_rot)
    {
        if (!a_node || !a_node->parent) return;
        auto world = a_node->world;
        world.translate = a_pivot + a_rot * (world.translate - a_pivot);
        world.rotate = a_rot * world.rotate;
        a_node->local = a_node->parent->world.Invert() * world;
        RE::NiUpdateData ud{};
        a_node->Update(ud);
    }

    // Two-bone IK: the upper arm and forearm turned so the wrist reaches a_target, the elbow toward a_pole.
    // 2.1.8: until 2.1.7 it wanted the forearm right under the upper arm and the hand right under the forearm, as in the
    // game's own skeleton, and gave up without a word when they were not. Extended skeletons (XPMSSE and what builds on
    // it) put nodes in between, so nobody's arm ever came up there: their idle arms, with a hand turned and fingers
    // closed round a device at the hip.
    bool ReachArm(RE::NiAVObject* a_root, bool a_right, const RE::NiPoint3& a_target, const RE::NiPoint3& a_pole)
    {
        auto* upper = Bone(a_root, a_right ? "NPC R UpperArm [RUar]" : "NPC L UpperArm [LUar]");
        auto* fore = Bone(a_root, a_right ? "NPC R Forearm [RLar]" : "NPC L Forearm [LLar]");
        auto* hand = Bone(a_root, a_right ? "NPC R Hand [RHnd]" : "NPC L Hand [LHnd]");
        if (!upper || !fore || !hand) return false;
        const bool foreHangs = Below(fore, upper), handHangs = Below(hand, fore);
        if (static std::atomic<bool> said{ false }; !said.exchange(true)) {
            const auto over = [](RE::NiAVObject* a_n) { return a_n->parent ? std::string(a_n->parent->name.c_str()) : std::string("nothing"); };
            logger::info("Poses: the arm's bones: the forearm hangs from '{}'{}, the hand from '{}'{}", over(fore), foreHangs ? "" : " (not below the upper arm: carried)",
                over(hand), handHangs ? "" : " (not below the forearm: carried)");
        }
        const auto S = upper->world.translate, E0 = fore->world.translate, W0 = hand->world.translate;
        const float l1 = Len(E0 - S), l2 = Len(W0 - E0);
        if (l1 < 1.0f || l2 < 1.0f) return false;
        auto toT = a_target - S;
        float d = std::clamp(Len(toT), std::abs(l1 - l2) + 0.5f, (l1 + l2) * 0.995f);
        const auto n = Unit(toT);
        const auto T = S + n * d;
        const float a = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
        const float h = std::sqrt(std::max(l1 * l1 - a * a, 0.0f));
        auto p = a_pole - n * Dot(a_pole, n);
        p = Unit(p, RE::NiPoint3{ 0.0f, 0.0f, -1.0f });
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
        RE::NiPoint3 fingers, palm;
    };
    std::optional<HandFrame> FrameOf(RE::NiAVObject* a_root, bool a_right)
    {
        const char* s = a_right ? "R" : "L";
        auto* hand = Bone(a_root, a_right ? "NPC R Hand [RHnd]" : "NPC L Hand [LHnd]");
        auto* index = Bone(a_root, std::format("NPC {} Finger10 [{}F10]", s, s).c_str());
        auto* middle = Bone(a_root, std::format("NPC {} Finger20 [{}F20]", s, s).c_str());
        auto* pinky = Bone(a_root, std::format("NPC {} Finger40 [{}F40]", s, s).c_str());
        auto* thumbTip = Bone(a_root, std::format("NPC {} Finger02 [{}F02]", s, s).c_str());
        if (!hand || !index || !middle || !pinky) return std::nullopt;
        const auto fingers = Unit(middle->world.translate - hand->world.translate);
        // The way the relaxed fingers bend is toward the palm; when they are straight, the side the thumb sits on.
        RE::NiPoint3 curl{};
        for (const char* f : { "1", "2", "3" }) {
            auto* base = Bone(a_root, std::format("NPC {} Finger{}0 [{}F{}0]", s, f, s, f).c_str());
            auto* tip = Bone(a_root, std::format("NPC {} Finger{}2 [{}F{}2]", s, f, s, f).c_str());
            if (!base || !tip) continue;
            auto v = tip->world.translate - base->world.translate;
            curl = curl + (v - fingers * Dot(v, fingers));
        }
        auto palm = Unit(Cross(index->world.translate - pinky->world.translate, fingers));
        if (Len(curl) > 0.4f) {
            if (Dot(palm, curl) < 0.0f) palm = palm * -1.0f;
        } else if (thumbTip) {
            if (Dot(palm, thumbTip->world.translate - hand->world.translate) < 0.0f) palm = palm * -1.0f;
        }
        return HandFrame{ fingers, palm };
    }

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
    // walk, run, sit or move with a scene as the animation has them. The hand goes to a point that is steady: the
    // actor's own place (the character controller's, which does not bob) and their heading, smoothed a little, at the
    // chest or head height measured from the skeleton and smoothed over half a second, so the bob of a walk or a run is
    // taken up by the arm and the device stays still in front of them (what a stream needs). The grip, where one was
    // seen, is that of the phone poses they used standing (recorded once each in pose_arms.json); else a hold of
    // Oculory's own. Eased in and out.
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

    // The arm's bones, shoulder to finger tips, in order (a bone a skeleton lacks is skipped).
    const std::vector<std::string>& ArmChain(bool a_right)
    {
        static const auto make = [](const char* s) {
            std::vector<std::string> v = {
                std::format("NPC {} Clavicle [{}Clv]", s, s), std::format("NPC {} UpperArm [{}Uar]", s, s),
                std::format("NPC {} UpperarmTwist1 [{}Ut1]", s, s), std::format("NPC {} UpperarmTwist2 [{}Ut2]", s, s),
                std::format("NPC {} Forearm [{}Lar]", s, s), std::format("NPC {} ForearmTwist1 [{}Lt1]", s, s),
                std::format("NPC {} ForearmTwist2 [{}Lt2]", s, s), std::format("NPC {} Hand [{}Hnd]", s, s)
            };
            for (int f = 0; f <= 4; ++f) {
                for (int j = 0; j <= 2; ++j) v.push_back(std::format("NPC {} Finger{}{} [{}F{}{}]", s, f, j, s, f, j));
            }
            return v;
        };
        static const std::vector<std::string> r = make("R"), l = make("L");
        return a_right ? r : l;
    }
    constexpr std::size_t kFingerFrom = 8;   // the chain's finger bones start here (15 of them)

    struct ArmHold
    {
        RE::FormID fid = 0;
        Poses::ArmUse use = Poses::ArmUse::Read;
        char hand = 'r';
        float weight = 0.0f;
        bool leaving = false;
        float yaw = 0.0f, chest = 0.0f, head = 0.0f;   // smoothed heading, chest and head height above their feet
        bool framed = false;
        RE::NiPoint3 lens;                             // a selfie's lens (SetArmLens): the device goes just short of it
        bool lensSet = false;
        std::vector<RE::NiMatrix3> grip;               // the finger turns of a phone pose's grip (15), empty: Oculory's own
        std::chrono::steady_clock::time_point last{};
        int tap = 0;                                   // the other hand on the screen: 0 not, 1 scrolling (slides, a tap now and then), 2 typing
        float tapW = 0.0f;                             // that hand's own ease in and out
        float t = 0.0f, phase = 0.0f;                  // seconds held, and a phase of their own (no two tap alike)
        float liveW = 0.0f;                            // 2.1.4: how far the fingertip follows the live screen's script
        std::optional<LiveScreens::Tip> lastTip;       // its last place (eased out from there when the screen goes)
        float lastLift = 9.0f;                         // 2.1.4: the fingertip's height over the glass last frame (units)
        int touches = 0;                               // and the times it came down since TakeArmTouches
        RE::NiPointer<RE::NiAVObject> handNode;        // 2.1.6 (ArmDrawn): the device hand, where it was put, their feet
        RE::NiPoint3 put, goal;
        float feetZ = 0.0f;
        bool reached = false;                          // 2.1.8: the arm's bones took the reach
        bool told = false;
    };
    // Under g_armMx: an NPC's animation update may not come on the game's main thread.
    std::mutex g_armMx;
    std::vector<ArmHold> g_arms;
    std::atomic<int> g_armCount{ 0 };     // read from every NPC's animation update: nothing to do when 0

    // pose -> the device hand and the finger turns of its grip, as seen once it had settled (pose_arms.json)
    struct ArmRecord
    {
        char hand = 'r';
        std::vector<RE::NiMatrix3> fingers;
    };
    std::map<std::string, ArmRecord> g_armRecords;   // g_mx
    bool g_armRecordsLoaded = false;
    std::filesystem::path ArmsPath() { return GameFolder() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"pose_arms.json"; }
    void LoadArms()   // g_mx held
    {
        if (g_armRecordsLoaded) return;
        g_armRecordsLoaded = true;
        try {
            std::ifstream in(ArmsPath(), std::ios::binary);
            if (!in) return;
            const auto j = json::parse(in, nullptr, false);
            if (!j.is_object()) return;
            for (const auto& [pose, v] : j.items()) {
                ArmRecord r;
                r.hand = v.value("hand", std::string("r")) == "l" ? 'l' : 'r';
                for (const auto& m : v.value("fingers", json::array())) {
                    if (!m.is_array() || m.size() != 9) continue;
                    RE::NiMatrix3 x;
                    for (int i = 0; i < 9; ++i) x.entry[i / 3][i % 3] = m[i].get<float>();
                    r.fingers.push_back(x);
                }
                if (r.fingers.size() == 15) g_armRecords[pose] = std::move(r);
            }
        } catch (...) {}
    }
    void SaveArms()   // g_mx held
    {
        json j = json::object();
        for (const auto& [pose, r] : g_armRecords) {
            json f = json::array();
            for (const auto& m : r.fingers) {
                json x = json::array();
                for (int i = 0; i < 9; ++i) x.push_back(m.entry[i / 3][i % 3]);
                f.push_back(std::move(x));
            }
            j[pose] = { { "hand", std::string(1, r.hand) }, { "fingers", std::move(f) } };
        }
        std::error_code ec;
        std::filesystem::create_directories(ArmsPath().parent_path(), ec);
        const auto tmp = std::filesystem::path(ArmsPath().wstring() + L".tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return;
            out << j.dump();
        }
        std::filesystem::rename(tmp, ArmsPath(), ec);
    }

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
            face.mods[11] = std::max(face.mods[11], 20);              // look up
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

    bool EnaPoser()
    {
        std::scoped_lock lock(g_mx);
        LoadEna();
        return !g_enaEvents.empty();
    }

    // EnaPoser's poses that suit a use, among those in the player's install (EnaPoser 4.0's numbering; ObjPose 58, 59
    // and 94 are selfies with the phone held up, 60 the same kneeling, 61 and 62 photos taken with both hands, 65 and
    // 98 reading or typing on the phone standing).
    std::vector<std::string> EnaPoses(Use a_use)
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
        return want;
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
    int ShowOnScreen(RE::NiAVObject* a_device, const std::string& a_texture)
    {
        if (!a_device || a_texture.empty()) return 0;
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
            const bool glow = material->GetFeature() == RE::BSShaderMaterial::Feature::kGlowMap;
            if (auto* set = RE::BSShaderTextureSet::Create()) {
                set->SetTexturePath(RE::BSTextureSet::Texture::kDiffuse, glow ? "textures\\Oculory\\slate\\slate_screen_off.dds" : a_texture.c_str());
                set->SetTexturePath(RE::BSTextureSet::Texture::kNormal, "textures\\Oculory\\slate\\slate_screen_n.dds");
                if (glow) set->SetTexturePath(RE::BSTextureSet::Texture::kGlowMap, a_texture.c_str());
                fresh->OnLoadTextureSet(0, set);
            }
            const float wasMult = lighting->emissiveMult;
            lighting->SetMaterial(fresh, true);
            lighting->SetupGeometry(a_geom);
            lighting->FinishSetupGeometry(a_geom);
            if (glow) {   // the picture as it is, at the brightness set
                if (lighting->emissiveColor) *lighting->emissiveColor = RE::NiColor{ 1.0f, 1.0f, 1.0f };
                lighting->emissiveMult = bright;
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
            h->leaving = false;
        } else {
            g_arms.push_back({});
            h = &g_arms.back();
            h->fid = fid;
            h->last = std::chrono::steady_clock::now();
        }
        h->use = a_use;
        h->hand = a_hand == 'l' ? 'l' : 'r';
        if (a_use != ArmUse::Selfie) h->lensSet = false;
        if (a_use != ArmUse::Read) h->tap = 0;   // the other hand taps only on a device at the chest
        if (h->phase == 0.0f) h->phase = std::uniform_real_distribution<float>(0.5f, 6.0f)(rng);
        // the grip of a phone pose seen with the device in this hand, when there is one
        {
            std::scoped_lock lock(g_mx);
            LoadArms();
            std::vector<const ArmRecord*> fits;
            for (const auto& [pose, r] : g_armRecords) {
                if (r.hand == h->hand) fits.push_back(&r);
            }
            h->grip = fits.empty() ? std::vector<RE::NiMatrix3>{} : fits[std::uniform_int_distribution<std::size_t>(0, fits.size() - 1)(rng)]->fingers;
        }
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

    static void ArmFrame(RE::Actor* a_actor)
    {
        if (g_armCount.load() == 0 || !a_actor) return;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock armLock(g_armMx);
        auto it = std::find_if(g_arms.begin(), g_arms.end(), [&](const ArmHold& h) { return h.fid == fid; });
        if (it == g_arms.end()) return;
        auto& h = *it;
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::clamp(std::chrono::duration<float>(now - h.last).count(), 0.0f, 0.1f);
        h.last = now;
        h.t += dt;
        h.weight = std::clamp(h.weight + (h.leaving ? -dt / 0.3f : dt / 0.35f), 0.0f, 1.0f);
        h.tapW = std::clamp(h.tapW + ((h.tap && !h.leaving && h.use == ArmUse::Read) ? dt / 0.45f : -dt / 0.3f), 0.0f, 1.0f);
        auto* root = a_actor->Get3D(false);
        if ((h.leaving && h.weight <= 0.0f) || !root || a_actor->IsDead()) {
            g_arms.erase(it);
            g_armCount = static_cast<int>(g_arms.size());
            return;
        }
        RE::NiUpdateData ud{};
        root->Update(ud);   // this frame's animation in the bones' world places, which the arm is worked out from
        const bool right = h.hand != 'l';
        const auto& chain = ArmChain(right);
        std::vector<RE::NiAVObject*> bones(chain.size(), nullptr);
        std::vector<RE::NiTransform> before(chain.size());
        for (std::size_t i = 0; i < chain.size(); ++i) {
            bones[i] = Bone(root, chain[i].c_str());
            if (bones[i]) before[i] = bones[i]->local;
        }
        // the other arm, as the animation has it, for the hand that taps and slides on the screen
        const auto& otherChain = ArmChain(!right);
        std::vector<RE::NiAVObject*> other(otherChain.size(), nullptr);
        std::vector<RE::NiTransform> otherBefore(otherChain.size());
        if (h.tapW > 0.0f) {
            for (std::size_t i = 0; i < otherChain.size(); ++i) {
                other[i] = Bone(root, otherChain[i].c_str());
                if (other[i]) otherBefore[i] = other[i]->local;
            }
        }
        auto* top = bones[0] ? bones[0] : bones[1];   // the clavicle, else the upper arm
        auto* chestBone = Bone(root, "NPC Spine2 [Spn2]");
        auto* headBone = Bone(root, "NPC Head [Head]");
        if (!top || !bones[1] || !bones[4] || !bones[7] || !chestBone || !headBone) return;

        // The steady frame: their place (no bob) and heading, the chest and head heights smoothed.
        const auto feet = a_actor->GetPosition();
        const float yaw = a_actor->GetAngleZ();
        const float chestH = chestBone->world.translate.z - feet.z, headH = headBone->world.translate.z - feet.z;
        if (!h.framed) {
            h.yaw = yaw, h.chest = chestH, h.head = headH;
            h.framed = true;
        } else {
            h.yaw = SmoothAngle(h.yaw, yaw, dt, 0.15f);
            h.chest = Smooth(h.chest, chestH, dt, 0.5f);
            h.head = Smooth(h.head, headH, dt, 0.5f);
        }
        const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f }, fwd{ std::sin(h.yaw), std::cos(h.yaw), 0.0f };
        const auto rightV = Unit(Cross(fwd, up)), side = right ? rightV : rightV * -1.0f;
        const auto face = headBone->world.translate;
        RE::NiPoint3 target;
        if (h.lensSet) {   // a selfie: just short of the lens, below it and to the hand's side, as Oculory's snapped selfie
            const auto toFace = Unit(face - h.lens);
            target = h.lens - toFace * 6.0f + side * 5.0f - up * 10.0f;
        } else if (h.use == ArmUse::Film) {   // held up and ahead, the camera looking where they go
            target = feet + up * (h.head - 9.0f) + fwd * 30.0f + side * 9.0f;
        } else if (h.use == ArmUse::Selfie) {   // at arm's length before the face, as for a stream of themselves
            target = feet + up * (h.head + 3.0f) + fwd * 38.0f + side * 13.0f;
        } else {   // reading or writing: in front of the chest, the screen to the face
            // 2.1.8: a little higher and nearer the middle, the elbow bent about square, and never quite still: a slow
            // drift of a centimetre or so, each at their own pace
            const float t = h.t + h.phase * 3.0f;
            target = feet + up * (h.chest + 7.0f + 0.5f * std::sin(t * 0.9f)) + fwd * (22.5f + 0.4f * std::sin(t * 0.53f)) + side * (5.0f + 0.4f * std::sin(t * 0.37f));
        }
        const bool reached = ReachArm(root, right, target, side * 0.7f - up * 0.7f - fwd * 0.2f);   // the elbow down and out
        const auto toFace = Unit(face - target);
        OrientHand(root, right, Unit(up * 0.55f + fwd * 0.8f - toFace * 0.2f), toFace);   // fingers up and ahead, the palm to the face
        if (h.grip.size() == 15) {   // a phone pose's own grip
            for (std::size_t f = 0; f < 15; ++f) {
                if (auto* b = bones[kFingerFrom + f]) b->local.rotate = h.grip[f];
            }
        } else {
            SetFingers(root, right, { 0.35f, 0.9f, 0.9f, 0.9f, 0.9f });   // round the device
        }
        // Eased: between the animation's arm and the held one.
        for (std::size_t i = 0; i < chain.size(); ++i) {
            if (bones[i]) BlendLocal(bones[i], before[i], h.weight);
        }
        top->Update(ud);
        if (!h.told) {
            h.handNode.reset(bones[7]);
            h.put = bones[7]->world.translate;
            h.feetZ = feet.z;
            h.goal = target, h.reached = reached;
        }

        // The other hand on the screen (tapping and sliding): its index finger at the screen's face, the rest curled.
        // Scrolling: slow slides up and down with a tap now and then; typing: quick taps hopping about the lower half.
        auto* otherTop = other[0] ? other[0] : other[1];
        if (h.tapW > 0.0f && otherTop && other[1] && other[4] && other[7]) {
            const auto held = bones[7]->world.translate;   // the device hand, where it is now
            const auto toFaceH = Unit(face - held);
            const auto across = Unit(Cross(toFaceH, up), rightV);
            const auto screenUp = Unit(up - toFaceH * Dot(up, toFaceH), up);
            const auto screen = held + screenUp * 4.5f + toFaceH * 1.2f - side * 1.0f;   // the screen's middle, above the palm
            const float t = h.t + h.phase;
            RE::NiPoint3 touch;
            float lift;
            // 2.1.1: clearer gestures (2.1.0's slides were a few centimetres over five seconds and read as a frozen hand)
            const auto hash = [&](float a_k, float a_salt) { const float v = std::sin(a_k * 12.9898f + a_salt * 78.233f + h.phase) * 43758.5453f; return v - std::floor(v); };
            const auto ease = [](float a_from, float a_to, float a_u) { const float x = std::clamp((a_u - a_from) / (a_to - a_from), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
            if (h.tap == 2) {   // typing: about three keys a second (2.1.8, was five), the fingertip lifting clear and landing on the next
                const float k = std::floor(t * 3.2f), u = t * 3.2f - k;
                const auto key = [&](float a_k) { return screen + across * (hash(a_k, 1.0f) * 5.0f - 2.5f) + screenUp * (hash(a_k, 2.0f) * 2.8f - 3.6f); };
                const auto a = key(k), b = key(k + 1.0f);
                const float m = ease(0.15f, 0.85f, u);
                touch = a + (b - a) * m;
                lift = 1.7f * std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159f);
            } else {            // scrolling: a swipe up the screen every second and a half, now and then one down or a tap
                constexpr float kCycle = 1.5f;
                const float k = std::floor(t / kCycle), u = t / kCycle - k;
                // where a cycle's gesture begins and where its finger rests at its end (the next one moves on from there)
                const auto isTap = [&](float a_k) { return hash(a_k, 3.0f) < 0.2f; };
                const auto tapAt = [&](float a_k) { return screen + across * (hash(a_k, 5.0f) * 4.0f - 2.0f) + screenUp * (hash(a_k, 6.0f) * 4.0f - 2.0f); };
                const auto dirOf = [&](float a_k) { return hash(a_k, 3.0f) < 0.32f ? -1.0f : 1.0f; };
                const auto startOf = [&](float a_k) { return screen + across * (hash(a_k, 4.0f) * 2.4f - 1.2f) + screenUp * (-2.8f * dirOf(a_k)); };
                const auto restOf = [&](float a_k) { return isTap(a_k) ? tapAt(a_k) : startOf(a_k); };
                const auto from = restOf(k - 1.0f);
                if (isTap(k)) {   // a tap somewhere on the screen
                    const auto at = tapAt(k);
                    touch = from + (at - from) * ease(0.0f, 0.15f, u);
                    lift = 1.5f - 1.5f * ease(0.15f, 0.28f, u) + 1.5f * ease(0.32f, 0.45f, u);
                } else {          // a swipe: down onto the screen, a drag of about 6 cm, off it, back above the start
                    const float dir = dirOf(k);
                    const auto start = startOf(k);
                    const auto end = start + screenUp * (5.6f * dir) + across * (0.6f * dir);
                    const float drag = ease(0.12f, 0.45f, u), back = ease(0.55f, 0.95f, u);
                    touch = from + (start - from) * ease(0.0f, 0.12f, u) + (end - start) * (drag * (1.0f - back));
                    lift = 1.5f * (1.0f - ease(0.0f, 0.12f, u)) + 1.5f * ease(0.45f, 0.58f, u);
                }
            }
            // 2.1.4: a live screen (LiveScreens.cpp): the fingertip where the screen's script has it, so the feed moves
            // with it; eased in and out over a third of a second when the screen comes on or goes
            auto nrm = toFaceH, sup = screenUp;
            // 2.1.5: typing too: the keys the screen's composer has under the fingertip (the screen follows what they do)
            const auto live = LiveScreens::Fingertip(a_actor);
            h.liveW = std::clamp(h.liveW + (live ? dt : -dt) / 0.3f, 0.0f, 1.0f);
            if (live) h.lastTip = live;
            if (h.liveW <= 0.0f) h.lastTip.reset();
            if (const auto* lt = h.lastTip ? &*h.lastTip : nullptr; lt && h.liveW > 0.0f) {
                const float k = h.liveW;
                touch = touch + (lt->at - touch) * k;
                lift = lift + (lt->lift * 1.5f - lift) * k;
                nrm = Unit(toFaceH + (lt->normal - toFaceH) * k, toFaceH);
                sup = Unit(screenUp + (lt->up - screenUp) * k, screenUp);
            }
            // 2.1.4: each time the fingertip lands on the glass (the sound of it, Slate's TakeArmTouches)
            if (h.tapW * h.weight > 0.6f && !h.leaving) {
                if (h.lastLift >= 0.35f && lift < 0.2f) ++h.touches;
                h.lastLift = lift;
            } else {
                h.lastLift = 9.0f;
            }
            const auto tip = touch + nrm * lift;
            const auto pointing = Unit(side * 0.5f - nrm * 0.65f + sup * 0.45f);   // from the other side, into the screen, a little upward
            const auto wrist = tip - pointing * 8.5f;
            const auto otherSide = side * -1.0f;
            ReachArm(root, !right, wrist, otherSide * 0.7f - up * 0.7f - fwd * 0.1f);
            OrientHand(root, !right, pointing, nrm * -1.0f);   // the palm to the screen
            SetFingers(root, !right, { 0.55f, 0.04f, 1.0f, 1.05f, 1.05f });   // the index out, the rest curled
            const float w = h.tapW * h.weight;
            for (std::size_t i = 0; i < otherChain.size(); ++i) {
                if (other[i]) BlendLocal(other[i], otherBefore[i], w);
            }
            otherTop->Update(ud);
        }
    }

    void ArmFrames()
    {
        if (g_armCount.load() == 0) return;
        std::vector<RE::FormID> held;
        {
            std::scoped_lock armLock(g_armMx);
            for (const auto& h : g_arms) held.push_back(h.fid);
        }
        for (const auto fid : held) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid);
            if (actor && actor->Is3DLoaded()) {
                ArmFrame(actor);
                continue;
            }
            std::scoped_lock armLock(g_armMx);   // gone or unloaded: let go
            std::erase_if(g_arms, [&](const ArmHold& h) { return h.fid == fid; });
            g_armCount = static_cast<int>(g_arms.size());
        }
    }

    // 2.1.6: for a report of an arm that hangs: where the hand of the first few held arms is when the frame is shown,
    // against where it was put. More than a few units apart: something moved it after us.
    void ArmDrawn()
    {
        static std::atomic<int> s_told{ 0 };
        if (g_armCount.load() == 0 || s_told.load() >= 6) return;
        std::unique_lock armLock(g_armMx, std::try_to_lock);
        if (!armLock) return;
        for (auto& h : g_arms) {
            if (h.told || h.leaving || h.weight < 1.0f || !h.handNode) continue;
            h.told = true;
            ++s_told;
            const auto at = h.handNode->world.translate;
            logger::info("Poses: {:08X}'s device arm is up: the hand is {:.0f} units above the feet, {:.1f} from where it should be{}, {:.1f} from where it was put when the frame is shown", h.fid, at.z - h.feetZ,
                h.put.GetDistance(h.goal), h.reached ? "" : " (THE ARM'S BONES WERE NOT FOUND)", at.GetDistance(h.put));
            return;
        }
    }

    void RecordArm(RE::Actor* a_actor, const std::string& a_pose, char a_hand)
    {
        if (!a_actor || a_pose.empty() || (a_hand != 'r' && a_hand != 'l')) return;
        auto* root = a_actor->Get3D(false);
        if (!root) return;
        const auto key = Util::Lower(a_pose);
        {
            std::scoped_lock lock(g_mx);
            LoadArms();
            if (g_armRecords.contains(key)) return;
        }
        const auto& chain = ArmChain(a_hand == 'r');
        ArmRecord r;
        r.hand = a_hand;
        for (std::size_t f = 0; f < 15; ++f) {
            auto* b = Bone(root, chain[kFingerFrom + f].c_str());
            if (!b) return;   // a skeleton without every finger: not kept
            r.fingers.push_back(b->local.rotate);
        }
        std::scoped_lock lock(g_mx);
        g_armRecords[key] = std::move(r);
        SaveArms();
        logger::info("Poses: the grip of {} ({} hand) is kept for the device held while moving", a_pose, a_hand == 'r' ? "right" : "left");
    }

    std::size_t RecordedArms()
    {
        std::scoped_lock lock(g_mx);
        LoadArms();
        return g_armRecords.size();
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

    // A scene (OStim and the like): the hand touching nobody, their own body included; the one most clear of anyone.
    char SceneFreeHand(RE::Actor* a_actor, const std::vector<RE::Actor*>& a_others)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return 0;
        static const char* kBody[] = { "NPC Pelvis [Pelv]", "NPC Spine [Spn0]", "NPC Spine1 [Spn1]", "NPC Spine2 [Spn2]", "NPC Neck [Neck]",
            "NPC Head [Head]", "NPC L Thigh [LThg]", "NPC R Thigh [RThg]", "NPC L Calf [LClf]", "NPC R Calf [RClf]", "NPC L Foot [Lft ]",
            "NPC R Foot [Rft ]", "NPC L UpperArm [LUar]", "NPC R UpperArm [RUar]", "NPC L Forearm [LLar]", "NPC R Forearm [RLar]",
            "NPC L Hand [LHnd]", "NPC R Hand [RHnd]" };
        // Each body as points: its bones and the middle of each limb, so a hand on a thigh or a back counts.
        const auto bodyOf = [&](RE::NiAVObject* a_root, bool a_self, bool a_selfRight) {
            std::vector<RE::NiPoint3> pts;
            RE::NiPoint3 prev;
            bool have = false;
            for (const char* n : kBody) {
                const std::string_view name(n);
                if (a_self && (name.find(a_selfRight ? " R UpperArm" : " L UpperArm") != std::string_view::npos ||
                                  name.find(a_selfRight ? " R Forearm" : " L Forearm") != std::string_view::npos ||
                                  name.find(a_selfRight ? " R Hand" : " L Hand") != std::string_view::npos)) continue;   // the arm itself
                auto* b = Bone(a_root, n);
                if (!b) continue;
                const auto p = b->world.translate;
                if (have && p.GetDistance(prev) < 60.0f) pts.push_back((p + prev) * 0.5f);
                pts.push_back(p);
                prev = p;
                have = true;
            }
            return pts;
        };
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
            std::vector<RE::NiPoint3> others = bodyOf(root, true, right);
            for (auto* o : a_others) {
                if (auto* r = o && o != a_actor ? o->Get3D(false) : nullptr) {
                    const auto pts = bodyOf(r, false, false);
                    others.insert(others.end(), pts.begin(), pts.end());
                }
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
