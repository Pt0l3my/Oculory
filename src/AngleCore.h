#pragma once
// Selfie Studio angle profiles: SKSE/Plugins/Oculory/selfie_angles.json, defensive clamping, weighted picking, undo,
// mirror, checks and camera-plane geometry. Pure C++ without game dependencies (tested by tests/live/angles.cpp).

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AngleCore
{
    using json = nlohmann::json;

    struct Vec3
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        constexpr Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
        constexpr Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
        constexpr Vec3 operator*(float s) const { return { x * s, y * s, z * s }; }
        constexpr Vec3 operator/(float s) const { return { x / s, y / s, z / s }; }
    };

    inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline Vec3 Cross(const Vec3& a, const Vec3& b)
    {
        return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    }
    inline float Len(const Vec3& a) { return std::sqrt(Dot(a, a)); }
    inline Vec3 Unit(const Vec3& a, const Vec3& fallback = { 0.0f, 0.0f, 1.0f })
    {
        const float l = Len(a);
        return l > 1e-5f && std::isfinite(l) ? a / l : fallback;
    }

    inline std::string NormalizeTarget(std::string_view a_raw)
    {
        std::string s;
        s.reserve(a_raw.size());
        for (const char c : a_raw) {
            if (c >= 'A' && c <= 'Z') s.push_back(static_cast<char>(c - 'A' + 'a'));
            else if (c >= 'a' && c <= 'z') s.push_back(c);
        }
        if (s == "bust" || s == "torso" || s == "chest") return "bust";
        if (s == "groin" || s == "pelvis" || s == "hips" || s == "crotch") return "groin";
        if (s == "butt" || s == "rear" || s == "back" || s == "glutes" || s == "ass") return "butt";
        return "face";
    }

    struct Angle
    {
        std::string title;
        bool on = true;
        float weight = 1.0f;
        char hand = 'r';           // 'r' or 'l'
        std::string target = "face";   // "face", "bust", "groin", or "butt"
        // Phone position from the head as [right, ahead, up], divided by body->scale.
        std::array<float, 3> at{ 12.0f, 34.0f, 11.0f };
        // Degrees turned away from looking straight at the target.
        float yaw = 0.0f;
        float pitch = 0.0f;
        float roll = 0.0f;
        // Degrees of elbow swing around the shoulder-to-wrist line.
        float elbow = 0.0f;
    };

    inline bool NearlySame(float a, float b, float eps = 1e-3f) { return std::abs(a - b) <= eps; }
    inline bool SameAngle(const Angle& a, const Angle& b)
    {
        return a.title == b.title && a.on == b.on && a.hand == b.hand && a.target == b.target &&
               NearlySame(a.weight, b.weight) &&
               NearlySame(a.at[0], b.at[0]) && NearlySame(a.at[1], b.at[1]) && NearlySame(a.at[2], b.at[2]) &&
               NearlySame(a.yaw, b.yaw) && NearlySame(a.pitch, b.pitch) && NearlySame(a.roll, b.roll) &&
               NearlySame(a.elbow, b.elbow);
    }

    inline std::string CleanTitle(std::string a_title)
    {
        std::erase_if(a_title, [](char c) { return static_cast<unsigned char>(c) < 0x20; });
        while (!a_title.empty() && a_title.front() == ' ') a_title.erase(0, 1);
        while (!a_title.empty() && a_title.back() == ' ') a_title.pop_back();
        std::size_t n = std::min<std::size_t>(a_title.size(), 64);
        while (n > 0 && n < a_title.size() && (static_cast<unsigned char>(a_title[n]) & 0xC0) == 0x80) --n;
        a_title.resize(n);
        while (!a_title.empty() && a_title.back() == ' ') a_title.pop_back();
        return a_title;
    }

    inline std::string UniqueTitle(std::string a_want, const std::vector<Angle>& a_all, int a_ignoreIndex = -1)
    {
        auto base = CleanTitle(std::move(a_want));
        if (base.empty()) base = "Angle";
        const auto taken = [&](const std::string& s) {
            for (std::size_t i = 0; i < a_all.size(); ++i) {
                if (static_cast<int>(i) == a_ignoreIndex) continue;
                if (a_all[i].title == s) return true;
            }
            return false;
        };
        if (!taken(base)) return base;
        for (int n = 2;; ++n) {
            const auto cand = CleanTitle(std::format("{} ({})", base.substr(0, 52), n));
            if (!taken(cand)) return cand;
        }
    }

    inline float ClampFinite(float v, float lo, float hi, float def = 0.0f)
    {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : def;
    }

    inline Angle Clamp(Angle a)
    {
        a.title = CleanTitle(std::move(a.title));
        a.weight = ClampFinite(a.weight, 0.0f, 100.0f, 1.0f);
        a.hand = (a.hand == 'l' || a.hand == 'L') ? 'l' : 'r';
        a.target = NormalizeTarget(a.target);
        for (float& c : a.at) c = ClampFinite(c, -150.0f, 150.0f, 0.0f);
        a.yaw = ClampFinite(a.yaw, -180.0f, 180.0f, 0.0f);
        a.pitch = ClampFinite(a.pitch, -89.0f, 89.0f, 0.0f);
        a.roll = ClampFinite(a.roll, -180.0f, 180.0f, 0.0f);
        a.elbow = ClampFinite(a.elbow, -180.0f, 180.0f, 0.0f);
        return a;
    }

    // Mirror across the body's sagittal plane: swap hand, negate at[0], yaw and roll.
    inline Angle Mirror(Angle a)
    {
        a.hand = (a.hand == 'l' || a.hand == 'L') ? 'r' : 'l';
        a.at[0] = -a.at[0];
        a.yaw = -a.yaw;
        a.roll = -a.roll;
        return Clamp(std::move(a));
    }

    // Built-in starter angles used when no file is present yet.
    inline std::vector<Angle> Defaults()
    {
        return {
            Angle{ "High right",     true, 1.0f, 'r', "face",  {  12.0f,  34.0f,  11.0f },  0.0f, -6.0f,  4.0f,  18.0f },
            Angle{ "High left",      true, 1.0f, 'l', "face",  { -12.0f,  34.0f,  11.0f },  0.0f, -6.0f, -4.0f,  18.0f },
            Angle{ "Eye level",      true, 0.8f, 'r', "face",  {   7.0f,  36.0f,   3.5f },  0.0f, -3.0f,  0.0f,   8.0f },
            Angle{ "Three-quarter",  true, 0.7f, 'r', "face",  {  18.0f,  31.0f,   8.0f }, -4.0f, -5.0f,  5.0f,  22.0f },
            Angle{ "Bust front",     true, 0.9f, 'r', "bust",  {   4.0f,  35.0f, -14.0f },  0.0f, -4.0f,  0.0f,  12.0f },
            Angle{ "Bust angled",    true, 0.9f, 'r', "bust",  {  22.0f,  29.0f, -11.0f }, -3.0f, -5.0f,  5.0f,  20.0f },
            Angle{ "Groin front",    true, 0.8f, 'r', "groin", {   4.0f,  31.0f, -28.0f },  0.0f,  0.0f,  0.0f,   8.0f },
            Angle{ "Groin angled",   true, 0.8f, 'r', "groin", {  20.0f,  26.0f, -33.0f },  0.0f,  0.0f,  6.0f,  -8.0f },
            Angle{ "Butt rear",      true, 0.8f, 'r', "butt",  {  14.0f, -27.0f, -40.0f },  0.0f,  0.0f,  0.0f,   5.0f },
            Angle{ "Butt angled",    true, 0.8f, 'r', "butt",  {  24.0f, -22.0f, -32.0f },  0.0f,  0.0f, -6.0f, -10.0f },
        };
    }

    inline std::optional<Angle> ParseEntry(const json& j)
    {
        if (!j.is_object()) return std::nullopt;
        const auto tIt = j.find("title");
        if (tIt == j.end() || !tIt->is_string()) return std::nullopt;
        Angle a;
        a.title = CleanTitle(tIt->get<std::string>());
        if (a.title.empty()) return std::nullopt;

        if (const auto onIt = j.find("on"); onIt != j.end()) {
            if (!onIt->is_boolean()) return std::nullopt;
            a.on = onIt->get<bool>();
        }
        if (const auto hIt = j.find("hand"); hIt != j.end()) {
            if (!hIt->is_string()) return std::nullopt;
            const auto hs = hIt->get<std::string>();
            if (hs == "r" || hs == "R" || hs == "right" || hs == "Right") a.hand = 'r';
            else if (hs == "l" || hs == "L" || hs == "left" || hs == "Left") a.hand = 'l';
            else return std::nullopt;
        }
        if (const auto tgtIt = j.find("target"); tgtIt != j.end()) {
            if (!tgtIt->is_string()) return std::nullopt;
            a.target = NormalizeTarget(tgtIt->get<std::string>());
        }

        const auto atIt = j.find("at");
        if (atIt == j.end() || !atIt->is_array() || atIt->size() != 3) return std::nullopt;
        for (std::size_t i = 0; i < 3; ++i) {
            if (!(*atIt)[i].is_number()) return std::nullopt;
            const double v = (*atIt)[i].get<double>();
            if (!std::isfinite(v)) return std::nullopt;
            a.at[i] = static_cast<float>(v);
        }

        const auto readNum = [&](const char* key, float& dst) -> bool {
            const auto it = j.find(key);
            if (it == j.end()) return true;
            if (!it->is_number()) return false;
            const double v = it->get<double>();
            if (!std::isfinite(v)) return false;
            dst = static_cast<float>(v);
            return true;
        };
        if (!readNum("weight", a.weight) || !readNum("yaw", a.yaw) || !readNum("pitch", a.pitch) ||
            !readNum("roll", a.roll) || !readNum("elbow", a.elbow)) {
            return std::nullopt;
        }
        return Clamp(std::move(a));
    }

    inline double Round2(float v) { return std::round(static_cast<double>(v) * 100.0) / 100.0; }

    inline json ToJson(const Angle& raw)
    {
        const auto a = Clamp(raw);
        json out{
            { "title", a.title },
            { "on", a.on },
            { "weight", Round2(a.weight) },
            { "hand", a.hand == 'l' ? "l" : "r" },
            { "target", a.target },
            { "at", json::array({ Round2(a.at[0]), Round2(a.at[1]), Round2(a.at[2]) }) },
            { "yaw", Round2(a.yaw) },
            { "pitch", Round2(a.pitch) },
            { "roll", Round2(a.roll) },
            { "elbow", Round2(a.elbow) }
        };
        return out;
    }

    struct Loaded
    {
        std::vector<Angle> angles;
        bool ok = true;        // false when the file existed on disk and could not be read/parsed
        bool missing = false;  // true when the file did not exist on disk
        int skipped = 0;       // broken entries skipped
        std::string error;
    };

    inline Loaded ParseDocument(const json& doc)
    {
        Loaded out;
        const json* arr = nullptr;
        if (doc.is_array()) {
            arr = &doc;
        } else if (doc.is_object()) {
            const auto it = doc.find("angles");
            if (it != doc.end() && it->is_array()) arr = &*it;
        }
        if (!arr) {
            out.ok = false;
            out.error = "expected a JSON array or an object with an 'angles' array";
            return out;
        }
        for (const auto& item : *arr) {
            if (auto parsed = ParseEntry(item)) out.angles.push_back(std::move(*parsed));
            else ++out.skipped;
        }
        return out;
    }

    inline json WriteDocument(const std::vector<Angle>& angles)
    {
        json arr = json::array();
        for (const auto& a : angles) {
            if (!CleanTitle(a.title).empty()) arr.push_back(ToJson(a));
        }
        return json{
            { "version", 1 },
            { "about", "Oculory Selfie Studio angle profiles. at: [right, ahead, up] from the head divided by skeleton scale; yaw/pitch/roll: degrees from looking straight at the face; elbow: swing in degrees around shoulder-to-wrist." },
            { "angles", std::move(arr) }
        };
    }

    inline Loaded LoadFile(const std::filesystem::path& path)
    {
        Loaded out;
        std::error_code ec;
        const bool exists = std::filesystem::exists(path, ec);
        if (ec) {
            out.ok = false;
            out.error = ec.message();
            return out;
        }
        if (!exists) {
            out.ok = true;
            out.missing = true;
            out.angles = Defaults();
            return out;
        }
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            out.ok = false;
            out.error = "could not open file";
            return out;
        }
        const auto doc = json::parse(in, nullptr, false, true);   // no exceptions, comments allowed
        if (doc.is_discarded()) {
            out.ok = false;
            out.error = "malformed JSON";
            return out;
        }
        return ParseDocument(doc);
    }

    // Never overwrites a file that exists and could not be read.
    inline bool SaveFile(const std::filesystem::path& path, const std::vector<Angle>& angles, bool lastReadOk, std::string* why = nullptr)
    {
        std::error_code ec;
        if (!lastReadOk && std::filesystem::exists(path, ec)) {
            if (why) *why = "selfie_angles.json could not be read, so it was not overwritten";
            return false;
        }
        if (std::filesystem::exists(path, ec) && !ec) {
            // Double-check the existing file on disk is readable JSON before replacing it.
            std::ifstream checkIn(path, std::ios::binary);
            if (!checkIn) {
                if (why) *why = "selfie_angles.json could not be opened, so it was not overwritten";
                return false;
            }
            const auto existing = json::parse(checkIn, nullptr, false, true);
            if (existing.is_discarded() || !ParseDocument(existing).ok) {
                if (why) *why = "selfie_angles.json on disk is unreadable, so it was not overwritten";
                return false;
            }
        }
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
        const auto tmp = std::filesystem::path(path.native() + std::filesystem::path(".tmp").native());
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (why) *why = "could not write temporary file";
                return false;
            }
            out << WriteDocument(angles).dump(2, ' ', false, json::error_handler_t::replace) << '\n';
            if (!out) {
                if (why) *why = "write failed";
                return false;
            }
        }
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::copy_file(tmp, path, std::filesystem::copy_options::overwrite_existing, ec);
            std::error_code rmEc;
            std::filesystem::remove(tmp, rmEc);
            if (ec) {
                if (why) *why = ec.message();
                return false;
            }
        }
        return true;
    }

    // Picks an enabled angle index by weight (u01 in [0, 1)), avoiding lastTitle when another enabled angle exists,
    // and skipping indices in exclude.
    inline std::optional<std::size_t> Choose(const std::vector<Angle>& angles, double u01, std::string_view lastTitle = {},
        const std::vector<std::size_t>& exclude = {})
    {
        const auto excluded = [&](std::size_t idx) {
            return std::find(exclude.begin(), exclude.end(), idx) != exclude.end();
        };
        std::vector<std::size_t> enabled;
        for (std::size_t i = 0; i < angles.size(); ++i) {
            if (angles[i].on && !excluded(i)) enabled.push_back(i);
        }
        if (enabled.empty()) return std::nullopt;

        std::vector<std::size_t> fresh;
        if (!lastTitle.empty()) {
            for (const auto idx : enabled) {
                if (angles[idx].title != lastTitle) fresh.push_back(idx);
            }
        }
        const auto& pool = !fresh.empty() ? fresh : enabled;

        double total = 0.0;
        for (const auto idx : pool) total += std::max(0.0, static_cast<double>(angles[idx].weight));

        const double clampedU = std::clamp(std::isfinite(u01) ? u01 : 0.0, 0.0, 0.999999999);
        if (!(total > 0.0)) {
            const auto k = static_cast<std::size_t>(clampedU * static_cast<double>(pool.size()));
            return pool[std::min(k, pool.size() - 1)];
        }
        double target = clampedU * total;
        for (const auto idx : pool) {
            const double w = std::max(0.0, static_cast<double>(angles[idx].weight));
            if (w <= 0.0) continue;
            if (target < w) return idx;
            target -= w;
        }
        for (auto it = pool.rbegin(); it != pool.rend(); ++it) {
            if (angles[*it].weight > 0.0f) return *it;
        }
        return pool.back();
    }

    // Whole-angle undo/redo stack for the editor.
    class History
    {
    public:
        static constexpr std::size_t kLimit = 128;

        void Clear()
        {
            _undo.clear();
            _redo.clear();
        }
        void Push(const Angle& state)
        {
            if (!_undo.empty() && SameAngle(_undo.back(), state)) return;
            if (_undo.size() >= kLimit) _undo.erase(_undo.begin());
            _undo.push_back(state);
            _redo.clear();
        }
        bool CanUndo() const { return !_undo.empty(); }
        bool CanRedo() const { return !_redo.empty(); }
        bool Undo(Angle& current)
        {
            if (_undo.empty()) return false;
            if (_redo.size() >= kLimit) _redo.erase(_redo.begin());
            _redo.push_back(current);
            current = _undo.back();
            _undo.pop_back();
            return true;
        }
        bool Redo(Angle& current)
        {
            if (_redo.empty()) return false;
            if (_undo.size() >= kLimit) _undo.erase(_undo.begin());
            _undo.push_back(current);
            current = _redo.back();
            _redo.pop_back();
            return true;
        }

    private:
        std::vector<Angle> _undo;
        std::vector<Angle> _redo;
    };

    // ---- Checks, on saving and on use (Section 7) -------------------------------------------------------------------
    struct CheckInput
    {
        Vec3 phoneAt;
        Vec3 lensEye;
        Vec3 lensFwd;     // unit normal out of phone screen
        Vec3 lensUp;      // phone top axis
        Vec3 face;
        Vec3 chest;
        Vec3 chestFwd;
        Vec3 chestRight;
        float bust = 10.0f;   // world units
        float scale = 1.0f;
        float picTanH = 0.36f;
        float picTanV = 0.45f;
        float handBlock = 0.0f;   // game units from Blocks(); <= 0 means clear
        bool wallBetween = false;
    };

    struct CheckReport
    {
        bool faceInFrame = true;
        bool clearOfHand = true;
        bool goodDistance = true;
        bool clearOfChest = true;
        bool clearOfWall = true;
        float faceU = 0.5f, faceV = 0.5f;   // [0..1] across picture; [0.08..0.92] has 8% margin
        float distance = 35.0f;             // unscaled units from phone to face
        float handBlock = 0.0f;
        float chestClear = 10.0f;           // unscaled units ahead of bust

        bool AllOk() const { return faceInFrame && clearOfHand && goodDistance && clearOfChest && clearOfWall; }

        // Penalty score for picking the least-obstructed candidate when all enabled profiles trigger some warning.
        float Penalty() const
        {
            float p = 0.0f;
            if (!clearOfWall) p += 1000.0f;
            if (!clearOfHand) p += 200.0f + std::max(0.0f, handBlock) * 10.0f;
            if (!clearOfChest) p += 150.0f + std::max(0.0f, -chestClear) * 5.0f;
            if (!faceInFrame) {
                const float du = std::max({ 0.0f, 0.08f - faceU, faceU - 0.92f });
                const float dv = std::max({ 0.0f, 0.08f - faceV, faceV - 0.92f });
                p += 50.0f + (du + dv) * 80.0f;
            }
            if (!goodDistance) {
                const float dd = std::max({ 0.0f, 20.0f - distance, distance - 60.0f });
                p += 10.0f + dd;
            }
            return p;
        }

        std::vector<std::string> Warnings() const
        {
            std::vector<std::string> out;
            if (!clearOfWall) out.emplace_back("A wall or object is between the lens and the face.");
            if (!clearOfHand) out.push_back(std::format("A hand or arm covers the face ({:.1f} units in the way).", handBlock));
            if (!faceInFrame) out.emplace_back("The face lies outside the 8% picture margin.");
            if (!goodDistance) out.push_back(std::format("Phone is {:.0f} units from the face (usual range: 20 to 60).", distance));
            if (!clearOfChest) out.emplace_back("Phone is too close to the chest.");
            return out;
        }
    };

    inline CheckReport EvaluateChecks(const CheckInput& in)
    {
        CheckReport r;
        const float s = std::max(0.3f, in.scale);
        const auto fwd = Unit(in.lensFwd, { 0.0f, -1.0f, 0.0f });
        const auto up = Unit(in.lensUp - fwd * Dot(in.lensUp, fwd), { 0.0f, 0.0f, 1.0f });
        const auto right = Cross(fwd, up);

        const auto toFace = in.face - in.lensEye;
        const float z = Dot(toFace, fwd);
        if (z > 1.0f && in.picTanH > 1e-4f && in.picTanV > 1e-4f) {
            r.faceU = 0.5f + 0.5f * (Dot(toFace, right) / (z * in.picTanH));
            r.faceV = 0.5f - 0.5f * (Dot(toFace, up) / (z * in.picTanV));
            r.faceInFrame = r.faceU >= 0.08f && r.faceU <= 0.92f && r.faceV >= 0.08f && r.faceV <= 0.92f;
        } else {
            r.faceU = -1.0f;
            r.faceV = -1.0f;
            r.faceInFrame = false;
        }

        r.handBlock = in.handBlock;
        r.clearOfHand = !(in.handBlock > 0.0f);

        r.distance = Len(in.phoneAt - in.face) / s;
        r.goodDistance = r.distance >= 20.0f && r.distance <= 60.0f;

        const auto fromChest = in.phoneAt - in.chest;
        const float acrossChest = std::abs(Dot(fromChest, Unit(in.chestRight, { 1.0f, 0.0f, 0.0f }))) / s;
        const float upChest = (in.phoneAt.z - in.chest.z) / s;
        const float forwardDist = Dot(fromChest, Unit(in.chestFwd, { 0.0f, 1.0f, 0.0f })) / s;
        const float aheadChest = forwardDist - in.bust / s;
        const float behindChest = -forwardDist - 8.5f;   // rear torso clearance for back/butt shots
        r.chestClear = forwardDist >= 0.0f ? aheadChest : behindChest;
        // Inside the torso's column (within 13 units sideways and [-14, +14] vertically of Spine2), must clear front bust or back.
        if (acrossChest < 13.0f && upChest > -14.0f && upChest < 14.0f) {
            r.clearOfChest = r.chestClear >= 1.5f;
        } else {
            r.clearOfChest = true;
        }

        r.clearOfWall = !in.wallBetween;
        return r;
    }

    // ---- Camera frustum projection & ray-plane intersection for 3D handles ------------------------------------------
    struct CameraFrame
    {
        bool valid = false;
        Vec3 origin{};
        Vec3 fwd{ 0.0f, 1.0f, 0.0f };    // unit center ray
        Vec3 p00{};                      // top-left ray scaled so Dot(p00, fwd) == 1
        Vec3 spanU{};                    // top-right - top-left on the Dot == 1 plane
        Vec3 spanV{};                    // bottom-left - top-left on the Dot == 1 plane

        static CameraFrame FromCornerRays(const Vec3& a_origin, const Vec3& a_centerDir,
            const Vec3& a_topLeftDir, const Vec3& a_topRightDir, const Vec3& a_bottomLeftDir)
        {
            CameraFrame c;
            c.origin = a_origin;
            c.fwd = Unit(a_centerDir, { 0.0f, 1.0f, 0.0f });
            const float d00 = Dot(a_topLeftDir, c.fwd);
            const float d10 = Dot(a_topRightDir, c.fwd);
            const float d01 = Dot(a_bottomLeftDir, c.fwd);
            if (!(d00 > 1e-4f && d10 > 1e-4f && d01 > 1e-4f)) return c;
            c.p00 = a_topLeftDir / d00;
            c.spanU = (a_topRightDir / d10) - c.p00;
            c.spanV = (a_bottomLeftDir / d01) - c.p00;
            if (Dot(c.spanU, c.spanU) < 1e-6f || Dot(c.spanV, c.spanV) < 1e-6f) return c;
            c.valid = true;
            return c;
        }

        Vec3 Right() const { return Unit(spanU, { 1.0f, 0.0f, 0.0f }); }
        Vec3 Up() const { return Unit(spanV * -1.0f, { 0.0f, 0.0f, 1.0f }); }

        // Projects world point to normalized viewport UV in [0..1] x [0..1] (unclamped when off-screen, nullopt behind near).
        std::optional<std::pair<float, float>> ProjectUV(const Vec3& worldPt, float nearPlane = 2.0f) const
        {
            if (!valid) return std::nullopt;
            const auto rel = worldPt - origin;
            const float depth = Dot(rel, fwd);
            if (!(depth >= nearPlane)) return std::nullopt;
            const auto onPlane = (rel / depth) - p00;
            const float uu = Dot(spanU, spanU), vv = Dot(spanV, spanV);
            if (!(uu > 1e-6f && vv > 1e-6f)) return std::nullopt;
            return std::pair<float, float>{ Dot(onPlane, spanU) / uu, Dot(onPlane, spanV) / vv };
        }

        // Unprojects normalized viewport UV in [0..1] x [0..1] into a unit world ray direction from origin.
        Vec3 RayDir(float u, float v) const
        {
            return Unit(p00 + spanU * u + spanV * v, fwd);
        }
    };

    inline std::optional<Vec3> MeetPlane(const Vec3& rayOrigin, const Vec3& rayDir, const Vec3& planePoint, const Vec3& planeNormal)
    {
        const float denom = Dot(rayDir, planeNormal);
        if (std::abs(denom) < 1e-5f) return std::nullopt;
        const float t = Dot(planePoint - rayOrigin, planeNormal) / denom;
        if (!(t > 0.0f && t < 1.0e6f && std::isfinite(t))) return std::nullopt;
        return rayOrigin + rayDir * t;
    }
}
