#include "Oculory.h"

#include "PublicAPI.h"

#include <array>
#include <cmath>
#include <format>
#include <map>
#include <random>
#include <set>

// SNC:SN-SNAP Eye pictures (1.13.0): now and then, while the player roams, a notable NPC near them takes a picture of
// what they see, kept in their own small bank (wcEyesCount, the oldest replaced) for World chat and the post action.
//
//  - Who and when: an NPC of the channel whose 3D is loaded 3-35 m away, not in combat, not talking to the player, no
//    menu open, the player not in combat or a talk; at most one picture every wcEyesMinutes.
//  - How: the player camera's per-frame update is hooked once: the call PlayerCamera::Update makes to TESCamera::Update
//    (1.15.0; 1.14.0 hooked PlayerCamera's vfunc 2, which the game never calls, so no hop ever drew). For an eye picture, after the
//    game has placed the camera, the camera root is moved to the NPC's eyes (a hand's width in front of the head, looking
//    where they look: their head-tracking target if they have one, else their heading) and updated, so the frame is
//    drawn from there. No camera state changes (no tfc). The HUD, Oculory's views and the player's first-person arms
//    are hidden for those frames. The swap chain's Present (Screen, in Snap.cpp) counts the frames drawn that way and
//    reads the third (temporal anti-aliasing has settled); with wcEyesHold none of them is shown, nor the two after, so
//    the screen keeps its last frame for about 80 ms instead of jumping. Then the camera follows the game again.
//  - The picture (as large as the screen since 2.8.0, 16:9 and at most 2560 px wide before; the vision row is sent a 1280 px copy) goes to SkyrimNet's vision row with the prompt
//    oculory_describe_eye: who took it, where, when, and who was in front of them (people in their view with a line
//    of sight, left to right). The description is what everyone reads when it is posted.
//  - Kept as pictures/eye_<name>_<time>.jpg, listed in pictures/eyes.json.
//
// Selfies (1.14.0): now and then (wcSelfiesMinutes) a free NPC of the channel near the player takes a selfie, kept in
// the same bank as a picture of its own kind (wcSelfiesCount per NPC, ids selfie1, selfie2...). The NPC first strikes
// the pose: one of EnaPoser's phone selfies when it is installed (wcSelfiePoses), its phone swapped for the slate; else
// the plugin snaps the arm toward the lens and the other hand into a V-sign, a thumbs-up or a wave for the frames that
// are drawn (Poses.cpp). A face from a Poser Hotkeys face pack (Nuance and the like) or Oculory's own goes on, the head
// turns to the lens; then the camera hops to the lens (at the phone, or at arm's length in front of the face, a little
// above and to the side), looking back at them, the same way as an eye picture. With the NSFW switch and
// wcNsfwSelfies, an adult NPC out of the player's sight may take one with a piece or two of clothing off (Pictures.cpp's
// undressing: put back right after, the equip events stopped, a journal for a crash). The vision row describes it with
// oculory_describe_selfie.
// With EnaPoser, an eye picture is taken the same way when the NPC is free: they hold up the slate in one of its photo
// poses, and the picture is taken from it.
// Since 1.15.0 selfies come in sessions run by Selfies.cpp (who, what of, where they stand); this file strikes the pose
// and takes each one (Eyes::Selfie), and tells Selfies.cpp when a shot is done and when it is described.

namespace
{
    using Clock = Util::PlayClock;   // 2.1.6: stands still while the game is paused
    using namespace std::chrono_literals;

    struct EyePic
    {
        std::string file, description, place;
        int day = 0;
        bool selfie = false, nsfw = false;
        std::string subject;   // a selfie's subject as written ("the Gildergreen", 1.15.0)
        bool photo = false;    // a photo they took of it, not a selfie (1.17.0; kept and counted with the selfies)
        std::vector<std::string> bareSubjects;   // 2.8.9: other bare NPCs pictured in this image
        bool fromScene = false;                  // 2.8.9: captured during an OStim scene
    };
    std::mutex g_mx;   // g_bank, g_names, g_loaded
    std::map<std::string, std::deque<EyePic>> g_bank;   // lower-case name -> their eye pictures, oldest first
    std::map<std::string, std::string> g_names;          // lower-case name -> as written
    bool g_loaded = false;

    // The hop (game thread only, but for g_hopOn).
    std::atomic<bool> g_hopOn{ false };
    bool g_visualsBack = false;   // 2.0.4: the HUD, the views, the device and the body are back (the frame was read)
    RE::NiPoint3 g_eye, g_fwd;
    bool g_menusShown = true;
    RE::NiAVObject* g_firstPerson = nullptr;
    RE::NiPointer<RE::NiAVObject> g_taker;   // the taker's body, hidden for a photo or an eye picture (2.0.0)
    std::uint32_t g_serial = 0;
    Clock::time_point g_next{}, g_hopStarted{};
    std::atomic<bool> g_worldReady{ false };
    std::atomic<int> g_describing{ 0 };   // descriptions asked for and not yet back (a selfie session asks for several)
    std::atomic<bool> g_cameraSeen{ false }, g_snapAfterAnim{ false };
    int g_cameraDrift = 0;   // hops whose frame was not where the camera was put (another mod moving the camera)

    struct Shot
    {
        std::string name, key, place, when;
        std::vector<std::string> people;
        std::uint32_t serial = 0;
        bool selfie = false;
        std::string face, gesture, pose, off;   // a selfie: the face, the free hand, EnaPoser's pose, what was taken off
        std::uint32_t session = 0;              // the selfie session it belongs to (Selfies.cpp), 0 none
        std::string subject, subjectKey, subjectKind, with;   // what the selfie is of; who is in it with them
        RE::FormID fid = 0;                     // who took it
        std::string style;                      // a selfie: "held" (the device in hand), "posed" (it hovers), "snapped"
        bool device = false, phone = false;     // a device took it (its screen shows the photo after), EnaPoser's phone
        std::string wearing, look;              // what they wear (each piece), how they look undressed (Undress.cpp)
        bool photo = false;                     // 1.17.0: a photo of the subject from their device (they are not in it)
        std::string why;                        // a photo: why they took it ("the fox finally held still")
        bool light = false;                     // their device's light was on for it (it was dark)
        std::string lightMiss;                  // 2.0.0: how the device's metering misjudged it ("", "strong", "weak", "off")
        bool canRetake = false;                 // 2.0.0: they judge it on their screen and may take it again (once a subject)
        int lightFix = 0;                       // 2.0.0: a retake: the light turned up (+1, it was too dark) or down (-1)
        std::string deviceSeen;                 // 2.0.4: where the device was at the shot (the activity log)
        bool you = false;                       // 2.6.1: you are in it, or what it is of
        bool bare = false;                      // 2.6.1: them, or who is in it, with nothing on the body: kept with the NSFW ones
        std::vector<std::string> bareSubjects;  // 2.8.9: other bare NPCs pictured in this shot
        bool fromScene = false;                 // 2.8.9: captured during an OStim scene
        float tall = 0.0f;                      // 2.6.3: the lens's own view: half its height as a tangent; 0: an everyday one (Lens)
        RE::NiPoint3 up;                        // which way is up in it (a face lying down is upright on its phone); 0: the world's
        std::string scene;                      // 2.0.9: a scene's selfie (OStim): who else is in the scene with them
        std::string angleTitle, angleTarget;    // 2.8.3: Selfie Studio angle profile & body target ("face", "bust", "groin", "butt")
        // 2.1.0: a short's background (Shorts.cpp): the frame is handed here (empty when it failed), not kept as a picture
        std::function<void(std::vector<std::uint8_t>, int, int)> plate;
    };
    Shot g_shot;
    // 2.8.3: latest selfie angle target per actor (for SkyrimNet decorator `oculory_selfie_angle`)
    std::mutex g_angleMx;
    std::unordered_map<RE::FormID, std::pair<std::string, std::string>> g_lastAngle;
    std::atomic<bool> g_angleDecReg{ false };

    // A pose struck before the shot (a selfie; an eye picture in EnaPoser's photo pose). Game thread.
    struct Prep
    {
        bool on = false;
        RE::FormID fid = 0;
        bool ena = false;
        Clock::time_point started{}, shootAt{};
        Shot shot;
        RE::FormID with = 0;   // someone in the selfie with them: they look into the lens too
        RE::FormID of = 0;     // 2.6.1: whom a photo is of
        float tilt = 0.0f;     // the lens this much lower, looking up (the sky behind them)
        bool solid = false;    // EnaPoser's phone screen made opaque (or not wanted)
        char posed = 0;        // a posed selfie (1.16.0): the pose's kind ('u', 's', 'k', 'g'), the device hovering in front
        bool review = false;   // the shot is taken: the photo is on the device's screen a moment before the pose ends
        Clock::time_point reviewUntil{};
        bool photo = false;    // 1.17.0: a photo, taken from the device toward `at`
        RE::NiPoint3 at;
        // 2.0.0, hands-free poses off: the pose is struck without the device, and once it has settled (handAt) the
        // hands are measured: a free hand takes the device (grip), else the pose gives way to a held one.
        bool handCheck = false;
        Clock::time_point handAt{};
        char grip = 0;
        // 2.0.4: an EnaPoser phone selfie to play instead (both hands were busy), tried again until heldUntil: right after
        // the pack pose is stopped, the animation graph can refuse a new pose for a moment (2.0.3 then took the selfie
        // with no device at all)
        bool heldRetry = false;
        Clock::time_point heldNext{}, heldUntil{};
        // 2.0.5: a hand between the lens and the face (SelfieFrame): the lens went this many degrees round the face
        // (90: from above); blocked when no angle was clear, by this much (game units); reposed once another phone
        // selfie was played for it; notPose, the pose that was in the way
        int orbit = 0;
        bool blocked = false, reposed = false;
        float blockedBy = 0.0f;
        std::string notPose;
        bool scene = false;         // 2.0.9: a scene's selfie (OStim): the arm alone, over the scene's animation
        bool sceneReview = false;   // its device brought down to look at the picture
        Clock::time_point takenAt{};   // 2.6.3: when the picture was taken: the arm stays out a moment longer
        // 2.0.9: a scene's selfie taps at the device first, until leadUntil (leadDone once it is raised to the lens)
        Clock::time_point leadUntil{};
        bool leadDone = true;
        // 2.0.9 (wcShotAfter): after the shot the pose ends and they tap away at the picture a while, to post it
        bool after = false, afterOn = false;
        std::uint32_t taking = 0;   // 2.5.0: the hidden camera's picture on its way (Screen::Hidden's number)
        Clock::time_point takingAt{};
        // Selfie Studio saved angle profile (unrestricted across every selfie)
        bool useAngle = false;
        SelfieStudio::ChosenAngle chosen{};
        std::vector<std::size_t> triedAngles;
        AngleCore::Angle bestAngle{};
        float bestPenalty = 1.0e9f;
        bool hasBest = false, restoredBest = false;
    };

    // 2.0.9: before a selfie or a photo, the device comes out by the arm alone and they tap and slide through it a few
    // seconds (wcShotLead); then they line up for it (BeginPrep). After the shot the pose ends and they tap away at it
    // a good ten seconds (wcShotAfter: the post), then put it away (EndPrep).
    struct Lead
    {
        bool on = false;
        RE::FormID fid = 0;
        Eyes::SelfieOrder order;
        Clock::time_point until{};
        std::string name;
    };
    // 2.5.0: with the hidden camera (below) several of them take pictures at once: a seat each, and whatever runs works on
    // the seat it was sat down in (Sit). g_prep and g_lead are that seat's. The last seat is never sat in: a frame
    // for a short's background, or an eye picture with no pose, has none.
    struct Seat { Prep prep; Lead lead; };
    std::array<Seat, 11> g_seats;
    Seat* g_at = &g_seats[0];
    Seat* g_hopSeat = &g_seats[10];   // whose picture the hop is
    struct Sit
    {
        Seat* was = g_at;
        explicit Sit(Seat& a_s) { g_at = &a_s; }
        ~Sit() { g_at = was; }
        Sit(const Sit&) = delete;
        Sit& operator=(const Sit&) = delete;
    };
#define g_prep (g_at->prep)
#define g_lead (g_at->lead)
    int Seated() { return static_cast<int>(std::count_if(g_seats.begin(), g_seats.end(), [](const Seat& a_s) { return a_s.prep.on || a_s.lead.on; })); }
    Seat* FreeSeat()
    {
        for (std::size_t i = 0; i + 1 < g_seats.size(); ++i) if (!g_seats[i].prep.on && !g_seats[i].lead.on) return &g_seats[i];
        return nullptr;
    }
    Seat* SeatOf(RE::FormID a_fid)
    {
        for (auto& st : g_seats) if ((st.prep.on && st.prep.fid == a_fid) || (st.lead.on && st.lead.fid == a_fid)) return &st;
        return nullptr;
    }
    Clock::duration Secs(float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); }
    float Jitter(float a_s, float a_lo, float a_hi)
    {
        static std::mt19937 rng{ std::random_device{}() };
        return a_s <= 0.0f ? 0.0f : a_s * std::uniform_real_distribution<float>(a_lo, a_hi)(rng);
    }
    // 2.0.5: each phone selfie pose's shots: clear, and with a hand in front of the face from every angle. One that keeps
    // getting in the way (twice, and more often than not) is not picked while others are clear.
    std::map<std::string, std::pair<int, int>> g_heldScore;
    std::string KindOf(const Shot& a_s) { return a_s.photo ? "photo" : a_s.selfie ? "selfie" : "eye picture"; }
    std::atomic<bool> g_snapOn{ false };   // the hop draws a snapped selfie: arm and hand set each frame
    RE::FormID g_snapFid = 0;
    Poses::SnapPlan g_snapPlan;

    Eyes::Kind KindIn(const EyePic& a_p) { return a_p.nsfw ? Eyes::Kind::Nsfw : a_p.selfie ? Eyes::Kind::Selfie : Eyes::Kind::Eye; }   // 2.6.1

    std::filesystem::path BankFile() { return Pictures::FolderFs() / L"eyes.json"; }

    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? v.get<int>() : a_default, a_lo, a_hi);
    }
    bool On() { return Flag("wcEyes", true) && Flag("wcPictures", true) && Config::Get("worldChat") != json(false); }

    std::string Slug(const std::string& a_text)
    {
        std::string out;
        for (const char c : Util::Lower(a_text)) {
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
            else if (!out.empty() && out.back() != '_') out += '_';
        }
        while (!out.empty() && out.back() == '_') out.pop_back();
        return out.empty() ? std::string("npc") : out;
    }

    void Save();
    void Load()   // g_mx held
    {
        if (g_loaded) return;
        g_loaded = true;
        int moved = 0;
        try {
            std::ifstream in(BankFile(), std::ios::binary);
            if (!in) return;
            const auto j = json::parse(in, nullptr, false);
            if (!j.is_object()) return;
            for (const auto all = j.value("npcs", json::object()); const auto& [key, p] : all.items()) {
                g_names[key] = p.value("name", key);
                auto& bank = g_bank[key];
                for (const auto& e : p.value("pictures", json::array())) {
                    EyePic pic{ e.value("file", std::string{}), e.value("description", std::string{}), e.value("place", std::string{}), e.value("day", 0),
                        e.value("selfie", false), e.value("nsfw", false), e.value("subject", std::string{}), e.value("photo", false),
                        e.value("bare_subjects", std::vector<std::string>{}), e.value("from_scene", false) };
                    std::error_code ec;
                    if (!Util::IsPictureFile(pic.file) || !std::filesystem::exists(Pictures::FolderFs() / std::filesystem::path(pic.file), ec)) continue;
                    if (pic.nsfw && !pic.file.starts_with("nsfw/")) {   // 2.6.1: from before they had a folder of their own
                        const auto folder = Pictures::FolderFs();
                        std::filesystem::create_directories(folder / L"nsfw", ec);
                        std::filesystem::rename(folder / std::filesystem::path(pic.file), folder / L"nsfw" / std::filesystem::path(pic.file), ec);
                        if (!ec) pic.file = "nsfw/" + pic.file, ++moved;
                    }
                    bank.push_back(std::move(pic));
                }
            }
        } catch (...) {}
        if (moved) {
            logger::info("Selfies: {} NSFW picture(s) moved into pictures/nsfw", moved);
            Save();
        }
    }
    void Save()   // g_mx held
    {
        json npcs = json::object();
        for (const auto& [key, bank] : g_bank) {
            if (bank.empty()) continue;
            json pics = json::array();
            for (const auto& p : bank) {
                json e = { { "file", p.file }, { "description", p.description }, { "place", p.place }, { "day", p.day } };
                if (p.selfie) e["selfie"] = true;
                if (p.photo) e["photo"] = true;
                if (p.nsfw) e["nsfw"] = true;
                if (!p.subject.empty()) e["subject"] = p.subject;
                if (!p.bareSubjects.empty()) e["bare_subjects"] = p.bareSubjects;
                if (p.fromScene) e["from_scene"] = true;
                pics.push_back(std::move(e));
            }
            npcs[key] = { { "name", g_names.contains(key) ? g_names[key] : key }, { "pictures", pics } };
        }
        try {
            std::ofstream out(BankFile(), std::ios::binary | std::ios::trunc);
            out << Util::Dump({ { "version", 1 }, { "npcs", npcs } }, 1);
        } catch (...) {}
    }

    std::string PlaceOf(RE::Actor* a_actor)   // game thread
    {
        auto* loc = a_actor ? a_actor->GetCurrentLocation() : nullptr;
        std::string place = loc && loc->GetName() && *loc->GetName() ? Util::GameText(loc->GetName()) : std::string{};
        auto* cell = a_actor ? a_actor->GetParentCell() : nullptr;
        if (cell && cell->IsInteriorCell() && cell->GetFullName() && *cell->GetFullName()) {
            const auto room = Util::GameText(cell->GetFullName());
            if (Util::Lower(room) != Util::Lower(place)) place = place.empty() ? room : room + ", " + place;
        }
        return place;
    }
    std::string WhenText()   // game thread
    {
        auto* cal = RE::Calendar::GetSingleton();
        if (!cal) return {};
        const float h = cal->GetHour();
        const char* part = h < 5 ? "at night" : h < 8 ? "at dawn" : h < 12 ? "in the morning" : h < 17 ? "in the afternoon" : h < 20 ? "in the evening" : "at night";
        std::string out = part;
        if (auto* sky = RE::Sky::GetSingleton(); sky && sky->currentWeather) {
            const auto flags = sky->currentWeather->data.flags;
            if (flags.any(RE::TESWeather::WeatherDataFlag::kSnow)) out += ", in snow";
            else if (flags.any(RE::TESWeather::WeatherDataFlag::kRainy)) out += ", in the rain";
        }
        return out;
    }
    RE::NiPoint3 HeadOf(RE::Actor* a_actor)
    {
        if (auto* root = a_actor ? a_actor->Get3D() : nullptr) {
            if (auto* head = root->GetObjectByName("NPC Head [Head]")) return head->world.translate;
        }
        auto p = a_actor ? a_actor->GetPosition() : RE::NiPoint3{};
        p.z += 115.0f;
        return p;
    }
    RE::NiPoint3 Unit(RE::NiPoint3 a_v)
    {
        const float len = std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y + a_v.z * a_v.z);
        return len > 1e-4f ? RE::NiPoint3{ a_v.x / len, a_v.y / len, a_v.z / len } : RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
    }
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    float Dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    RE::NiPoint3 Column(const RE::NiMatrix3& m, int c) { return { m.entry[0][c], m.entry[1][c], m.entry[2][c] }; }
    void SetColumn(RE::NiMatrix3& m, int c, const RE::NiPoint3& v)
    {
        m.entry[0][c] = v.x;
        m.entry[1][c] = v.y;
        m.entry[2][c] = v.z;
    }

    // The rotation that looks along a_fwd, level, with the same axis roles as the camera root has now (which of its
    // axes looks forward and which points up are read from the camera, not assumed).
    std::optional<RE::NiMatrix3> LookRotation(const RE::NiMatrix3& a_now, const RE::NiPoint3& a_nowFwd, const RE::NiPoint3& a_fwd, const RE::NiPoint3& a_up = {})
    {
        const RE::NiPoint3 worldUp{ 0.0f, 0.0f, 1.0f };
        int cf = 0, cu = 0;
        float bf = -1.0f, bu = -1.0f;
        for (int c = 0; c < 3; ++c) {
            const float d = std::abs(Dot(Column(a_now, c), a_nowFwd));
            if (d > bf) { bf = d; cf = c; }
        }
        for (int c = 0; c < 3; ++c) {
            if (c == cf) continue;
            const float d = std::abs(Dot(Column(a_now, c), worldUp));
            if (d > bu) { bu = d; cu = c; }
        }
        if (bf < 0.8f || bu < 0.3f) return std::nullopt;   // the camera is tilted too far to read its axes
        const int cr = 3 - cf - cu;
        const float sf = Dot(Column(a_now, cf), a_nowFwd) >= 0.0f ? 1.0f : -1.0f;
        const float su = Dot(Column(a_now, cu), worldUp) >= 0.0f ? 1.0f : -1.0f;
        const auto F0 = Column(a_now, cf) * sf, U0 = Column(a_now, cu) * su;
        const float k = Dot(Column(a_now, cr), Cross(F0, U0)) >= 0.0f ? 1.0f : -1.0f;
        const auto f = Unit(a_fwd);
        auto u = worldUp - f * Dot(worldUp, f);
        if (const auto own = a_up - f * Dot(a_up, f); Dot(own, own) > 0.05f) u = own;   // 2.6.3
        u = Unit(u);
        RE::NiMatrix3 out = a_now;
        SetColumn(out, cf, f * sf);
        SetColumn(out, cu, u * su);
        SetColumn(out, cr, Cross(f, u) * k);
        return out;
    }

    void Restore(bool a_ok);   // game thread
    void PrepFrame();   // game thread
    void PaceFrame();
    void LeadFrame();   // game thread (2.0.9)
    void EndLead(const char* a_why);
    void EndPrep(bool a_ok, const char* a_why = "");   // game thread
    void RestoreVisuals(bool a_read);   // game thread
    bool HiddenOn();
    // Phantasm draws nothing while a pose is on and your camera may jump; the hidden camera is no hindrance to it (2.5.0).
    void HoldPhantasm(bool a_held) { Pictures::Hold(Pictures::kHoldEyes, a_held && !HiddenOn()); }

    // The camera's per-frame update: after the game, the slate, the selfie sessions and a pose being struck get their
    // frame; while a hop runs, the camera root goes to the NPC's eyes (or the selfie's lens).
    void HopFrame(RE::PlayerCamera* a_this);
    // 2.0.5: the camera root as the game left it, before a hop frame moved it to the NPC's lens; put back before the
    // game's next camera update. The game's camera states read the root's place from the frame before (the third-person
    // camera eases from it), so after a hop the view eased back from the NPC's lens to you: a zoom for a split second,
    // then back, at every picture.
    // 2.6.3: a picture's own field of view. The camera that draws a picture is the game's, and so was how wide it sees: OStim sets
    // it to 45 degrees for its scenes (90 is usual), a bow or a spyglass narrows it too, and a selfie from arm's length showed
    // half a cheek. An everyday view is kept to when the game's is narrower than any game is played with; a shot may ask for its own.
    constexpr float kTallLeast = 0.34f, kTallUsual = 0.45f;   // half the height, as a tangent (65 degrees at 16:9; about 78)
    struct LensView
    {
        RE::NiFrustum before{}, set{};
        float world = 0.0f, worldSet = 0.0f, draw = 0.0f, drawSet = 0.0f;
        bool on = false;
        // Before the camera's nodes are updated (its matrix is made from this then).
        void To(float a_tall)
        {
            Back();
            auto* cam = RE::Main::WorldRootCamera();
            auto* pc = RE::PlayerCamera::GetSingleton();
            if (!cam || !pc) return;
            auto& f = cam->GetRuntimeData2().viewFrustum;
            const float now = (f.fTop - f.fBottom) * 0.5f;
            if (f.bOrtho || !(now > 0.01f) || !(now < 10.0f)) return;
            const float want = a_tall > 0.0f ? a_tall : now < kTallLeast ? kTallUsual : now;
            const float k = want / now;
            if (std::abs(k - 1.0f) < 0.02f) return;
            before = f;
            f.fLeft *= k, f.fRight *= k, f.fTop *= k, f.fBottom *= k;
            set = f;
            // The game's own numbers for it too, should anything work the view out from them again before it is drawn.
            const auto wider = [k](float a_deg) { return a_deg > 1.0f && a_deg < 175.0f ? std::atan(std::tan(a_deg * 0.0087266463f) * k) / 0.0087266463f : a_deg; };
            auto& data = pc->GetRuntimeData2();
            auto& drawn = RE::DrawWorld::GetSingleton();
            world = data.worldFOV, worldSet = data.worldFOV = wider(world);
            draw = drawSet = drawn.worldFOV;   // the same number, in degrees or in radians: whichever it is kept in; anything else is left alone
            if (std::abs(draw - world) < 0.5f) drawSet = drawn.worldFOV = worldSet;
            else if (std::abs(draw - world * 0.0174532925f) < 0.02f) drawSet = drawn.worldFOV = worldSet * 0.0174532925f;
            on = true;
            static int s_told = 0;
            if (s_told++ < 4) logger::info("Pictures: the game's view is {:.0f} degrees ({:.2f} tall), the picture's {:.0f} ({:.2f} tall)", world, now, worldSet, want);
        }
        void Back()   // what somebody else has changed since stays theirs
        {
            if (!std::exchange(on, false)) return;
            auto* cam = RE::Main::WorldRootCamera();
            auto* pc = RE::PlayerCamera::GetSingleton();
            if (cam) {
                auto& f = cam->GetRuntimeData2().viewFrustum;
                if (f.fTop == set.fTop && f.fRight == set.fRight) f.fLeft = before.fLeft, f.fRight = before.fRight, f.fTop = before.fTop, f.fBottom = before.fBottom;
            }
            if (pc && pc->GetRuntimeData2().worldFOV == worldSet) pc->GetRuntimeData2().worldFOV = world;
            if (auto& drawn = RE::DrawWorld::GetSingleton(); drawn.worldFOV == drawSet) drawn.worldFOV = draw;
        }
    };
    LensView g_lensView;              // the hop's
    std::function<void()> g_atLens;   // 2.6.1: done as the camera first goes to the lens (what your own frame before it still shows)
    RE::NiTransform g_rootBefore;
    bool g_rootMoved = false;
    void PutRootBack()
    {
        g_lensView.Back();   // (before the nodes' update below)
        if (!g_rootMoved) return;
        g_rootMoved = false;
        auto* pc = RE::PlayerCamera::GetSingleton();
        auto* root = pc ? pc->cameraRoot.get() : nullptr;
        if (!root) return;
        root->local = g_rootBefore;
        RE::NiUpdateData ud{};
        root->Update(ud);
    }
    void TestFrame();   // 2.1.9
    // Everything of Oculory's that runs once a drawn frame.
    void EachFrame()
    {
        // 2.0.4: the hop's frame was read: everything back now, before this frame is drawn (the picture is
        // still being converted on a worker; Restore follows when it is done)
        if (g_hopOn.load() && !g_visualsBack && !Screen::HopActive()) RestoreVisuals(true);
        {   // 2.1.6: the clock of what they do on their devices stands still while the game is paused
            auto* ui = RE::UI::GetSingleton();
            Util::PlayClock::Tick(!(ui && ui->GameIsPaused()));
        }
        if (g_worldReady.load()) Screen::Prepare();   // 2.1.8
        // 2.1.6: the device arms, here, after the frame's animation: the game updates most NPCs' animation in
        // batches that never go through the vtable hooked above, so their arm stayed down with the device at it
        Poses::FaceFrames();   // 2.2.0
        Util::Safely("Heads to the devices", [] { Poses::GazeFrames(); });   // 2.8.0: before the arms: the device's screen goes by the face
        Poses::ArmFrames();
        Slate::Frame();
        SelfieStudio::Frame();
        LiveScreens::Frame();   // 2.1.4: after the slate's frame has said who scrolls
        Selfies::Frame();
        Sandbox::Frame();   // 2.0.9
        ShowPhone::Frame();   // 2.8.5
        Shorts::Frame();    // 2.1.0
        CurseShow::Frame();   // 2.4.0
        PaceFrame();
        PrepFrame();
        PlayerSelfie::Frame();   // 2.2.0
        HopFrame(RE::PlayerCamera::GetSingleton());
        TestFrame();   // 2.1.9
    }
    // 2.6.1: with the camera flying free (OStim's scenes, tfc, Photo Mode) the game moves it without the call hooked below, and
    // everything above stood still for everybody: devices hung at the hand with no arm held up, nobody took a picture. The
    // frame is then done right before the world is drawn (the call that draws it is wrapped, Snap.cpp).
    bool g_cameraRan = false;   // the hook below ran for this frame (the game's main thread, as both are)
    bool g_ownFrame = false;
    void BeforeDraw()
    {
        if (std::exchange(g_cameraRan, false)) {
            Util::Safely("Lock arms & gaze before draw", [] {
                Poses::LockGazeBeforeDraw();
                if (Poses::LockArmsBeforeDraw()) Slate::SyncBeforeDraw();
            });
            return;
        }
        auto* camera = RE::PlayerCamera::GetSingleton();
        auto* ui = RE::UI::GetSingleton();
        if (!g_worldReady.load() || !camera || !ui || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) return;
        if (!camera->IsInFreeCameraMode()) {
            if (SelfieStudio::Open()) {
                Util::PlayClock::Tick(!ui->GameIsPaused());
                Util::Safely("Selfie Studio paused frame", [] {
                    Poses::GazeFrames(true);
                    Poses::ArmFrames(true);
                    if (auto* sa = RE::TESForm::LookupByID<RE::Actor>(SelfieStudio::EditingActor())) Slate::StudioFrame(sa);
                    SelfieStudio::Frame();
                });
            }
            return;
        }
        if (ui->GameIsPaused()) {
            Util::PlayClock::Tick(false);
            if (SelfieStudio::Open()) {
                Util::Safely("Selfie Studio free-camera paused frame", [] {
                    Poses::GazeFrames(true);
                    Poses::ArmFrames(true);
                    if (auto* sa = RE::TESForm::LookupByID<RE::Actor>(SelfieStudio::EditingActor())) Slate::StudioFrame(sa);
                    SelfieStudio::Frame();
                });
            }
            return;
        }
        static bool s_told = false;
        if (!std::exchange(s_told, true)) logger::info("Eye pictures: the camera flies free: Oculory's frames come from the drawing of the world meanwhile");
        g_ownFrame = true;
        EachFrame();
    }
    void AfterDraw()
    {
        if (std::exchange(g_ownFrame, false)) PutRootBack();   // (nothing else would before the camera's own next move)
    }
    // 2.10.1: Pre-physics hook at Main::Update+0xc26 (installed lazily on the first camera frame, strictly AFTER
    // Faster HDT-SMP and OGaze have installed their hooks!). Re-locks any animation-overwritten phone arms & head gaze
    // BEFORE Faster HDT-SMP steps cloth/hair physics so sleeves & SMP hair never see a 1-frame snap back to idle.
    struct MainUpdatePrePhysics
    {
        static std::uintptr_t thunk(std::uintptr_t a1, std::uintptr_t a2, std::uintptr_t a3, std::uintptr_t a4)
        {
            Util::Safely("Pre-physics arm & gaze lock", [] { Poses::LockBeforePhysics(0); });
            const auto r = func(a1, a2, a3, a4);
            Util::Safely("Post-main-update arm & gaze lock", [] { Poses::LockBeforePhysics(1); });
            return r;
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
    void InstallPrePhysicsHook()
    {
        if (!REL::Module::IsAE()) return;
        const auto ver = REL::Module::get().version();
        if (ver < REL::Version(1, 6, 1130, 0)) return;
        const REL::Relocation<std::uintptr_t> site{ REL::ID(36564), 0xC26 };
        const auto addr = site.address();
        if (!addr || *reinterpret_cast<const std::uint8_t*>(addr) != 0xE8) {
            logger::info("Poses: Main::Update+0xc26 opcode mismatch (not 0xE8), skipping pre-physics hook");
            return;
        }
        MainUpdatePrePhysics::func = SKSE::GetTrampoline().write_call<5>(addr, MainUpdatePrePhysics::thunk);
        logger::info("Poses: pre-physics lock installed at Main::Update+0xc26 (runs BEFORE Faster HDT-SMP & OGaze)");
    }

    struct CameraUpdate
    {
        static void thunk(RE::TESCamera* a_this)
        {
            Util::Safely("The camera's root back", [] { PutRootBack(); Probe::BeforeUpdate(); });
            func(a_this);
            Util::Safely("The probe's frame", [] { Probe::Frame(); });
            Util::Safely("The camera's frame", [&] {
                if (!g_cameraSeen.exchange(true)) {
                    logger::info("Eye pictures: the camera's frames are arriving");
                    InstallPrePhysicsHook();
                }
                g_cameraRan = true;
                EachFrame();
            });
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
    // A selfie's arm and hand right after the NPC's animation update, so the game's animation cannot undo them before
    // the frame is drawn (also set from the camera's frame, in case this one runs before it).
    struct CharacterAnimation
    {
        static void thunk(RE::Character* a_this, float a_delta)
        {
            func(a_this, a_delta);
            if (!a_this) return;
            // 2.9.9: Lock held phone arms & head gaze immediately after Character::UpdateAnimation (BEFORE Faster
            // HDT-SMP steps cloth/sleeve physics!) so sleeves never twitch and LockArmsBeforeDraw rescues drop to 0.
            Poses::LockActorPostAnim(a_this);
            if (!g_snapOn.load() || a_this->GetFormID() != g_snapFid) return;
            Util::Safely("The selfie's arm", [&] {
                Poses::ApplySnap(a_this, g_snapPlan);
                if (!g_snapAfterAnim.exchange(true)) logger::info("Selfies: the arm is set after the NPC's animation update");
            });
        }
        static inline REL::Relocation<decltype(thunk)> func;
    };
    // 2.7.2: you in the pictures people take while you play in first person. The game keeps your third-person body posed and in
    // its place then, but hidden (its root culled): it is shown for the picture's own frames and hidden again before yours.
    bool FirstPerson()
    {
        auto* pc = RE::PlayerCamera::GetSingleton();
        return pc && pc->IsInFirstPerson();
    }
    RE::NiAVObject* YourBody()   // the body to show, nullptr when there is none that could be
    {
        const auto v = Config::Get("wcYouInFirst");
        if (v.is_boolean() && !v.get<bool>()) return nullptr;
        auto* me = RE::PlayerCharacter::GetSingleton();
        auto* body = me && me->Is3DLoaded() ? me->Get3D(false) : nullptr;
        if (!body || body == me->Get3D(true)) return nullptr;
        const auto head = HeadOf(me), feet = me->GetPosition();   // where it should be? (a first-person body mod may keep it elsewhere)
        const float up = head.z - feet.z, off = std::hypot(head.x - feet.x, head.y - feet.y);
        static int told = 0;
        if (up < 30.0f || up > 260.0f || off > 90.0f) {
            if (told++ < 3) logger::info("Pictures: your body is not where you stand in first person (its head {:.0f} up and {:.0f} beside): you are left out", up, off);
            return nullptr;
        }
        return body;
    }
    // It is shown while this lives. Game or render thread, wherever the picture's frame is drawn.
    struct YourBodyShown
    {
        RE::NiPointer<RE::NiAVObject> body;
        float fade = -1.0f;
        void On()
        {
            auto* b = FirstPerson() ? YourBody() : nullptr;
            if (!b || !b->GetAppCulled()) return;
            b->SetAppCulled(false);
            body.reset(b);
            if (auto* f = b->AsFadeNode()) {
                auto& now = f->GetRuntimeData().currentFade;
                if (now < 0.99f) fade = now, now = 1.0f;
            }
            static bool told = false;
            if (!std::exchange(told, true)) logger::info("Pictures: you are in people's pictures in first person too: your body is shown for their frame alone");
        }
        void Off()
        {
            if (!body) return;
            if (fade >= 0.0f) if (auto* f = body->AsFadeNode()) f->GetRuntimeData().currentFade = fade;
            fade = -1.0f;
            body->SetAppCulled(true);
            body.reset();
        }
    };
    YourBodyShown g_you;   // for the hop (the hidden camera has one of its own for each picture)

    void HeadToLens(RE::FormID a_fid, const RE::NiPoint3& a_lens)
    {
        if (a_fid == 0x14 && FirstPerson()) return;   // your eyes stay where you look
        auto* actor = a_fid ? RE::TESForm::LookupByID<RE::Actor>(a_fid) : nullptr;
        if (!actor || !actor->Is3DLoaded()) return;
        if (auto* process = actor->GetActorRuntimeData().currentProcess) {
            auto at = a_lens;
            process->SetHeadtrackTarget(actor, at);
        }
        Poses::GazeAt(actor, a_lens, 0.3f);   // 2.8.0: and stay on it, whoever passes or speaks
    }
    void SceneView(RE::Actor* a_actor, RE::Actor* a_with, Shot& a_shot, RE::NiPoint3& a_eye, RE::NiPoint3& a_fwd);
    void HopFrame(RE::PlayerCamera* a_this)
    {
        {
            if (!g_hopOn.load() || !Screen::HopActive() || !Screen::LensNow()) return;
            auto* root = a_this ? a_this->cameraRoot.get() : nullptr;
            auto* cam = RE::Main::WorldRootCamera();
            if (!root || !cam) return;
            RE::NiPoint3 origin, nowFwd;
            if (!cam->WindowPointToRay(1, 1, origin, nowFwd, 2.0f, 2.0f)) return;
            const Sit sit(*g_hopSeat);
            if (g_prep.on && g_prep.useAngle && g_shot.selfie && g_prep.shot.serial == g_shot.serial) {
                if (auto* who = RE::TESForm::LookupByID<RE::Actor>(g_prep.fid); who && who->Is3DLoaded()) {
                    if (const auto snap = Poses::GetArmSnapshot(who)) {
                        g_eye = snap->devAt + snap->devNormal * (3.0f * snap->scale);
                        g_fwd = snap->devNormal;
                        g_shot.up = snap->devUp;
                        g_shot.tall = SelfieStudio::PicFullTanV();
                    }
                }
            } else if (g_prep.on && g_prep.scene && g_shot.selfie && g_prep.shot.serial == g_shot.serial) {   // 2.6.3: the face goes on moving in a scene
                auto* with = g_prep.with ? RE::TESForm::LookupByID<RE::Actor>(g_prep.with) : nullptr;
                if (auto* who = RE::TESForm::LookupByID<RE::Actor>(g_prep.fid); who && who->Is3DLoaded()) SceneView(who, with, g_shot, g_eye, g_fwd);
            }
            const auto rot = LookRotation(root->world.rotate, Unit(nowFwd), g_fwd, g_shot.up);
            if (!rot) return;
            if (g_atLens) std::exchange(g_atLens, nullptr)();   // 2.6.1: the first frame from there: out of it what is not to be in it
            RE::NiTransform world;
            world.rotate = *rot;
            world.translate = g_eye;
            world.scale = root->world.scale;
            if (!g_rootMoved) {   // the game's own place for it this frame, put back before its next update
                g_rootBefore = root->local;
                g_rootMoved = true;
            }
            root->local = root->parent ? root->parent->world.Invert() * world : world;
            g_lensView.To(g_shot.tall);
            RE::NiUpdateData ud{};
            root->Update(ud);
            const auto p = cam->world.translate;
            if (std::abs(p.x - g_eye.x) + std::abs(p.y - g_eye.y) + std::abs(p.z - g_eye.z) > 60.0f) {
                ++g_cameraDrift;   // something else holds the camera: not this frame
                Screen::MarkHopFrame(false);
                return;
            }
            if (g_prep.on && g_prep.shot.selfie) {   // a selfie: the eyes stay on the lens (and those of whoever is in it)
                HeadToLens(g_prep.fid, g_eye);
                HeadToLens(g_prep.with, g_eye);
            }
            if (g_snapOn.load()) {   // the selfie's arm and hand, set after the game's animation for this frame
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_snapFid); actor && actor->Is3DLoaded()) Poses::ApplySnap(actor, g_snapPlan);
            }
            Screen::MarkHopFrame();
        }
    }
    // ---- 2.1.9: the second camera's test (the menu's button) --------------------------------------------------------
    // Three goes, each with your own view measured before and after: a view taken before the game's effects, one with
    // them, and a run of views as a short would need. The pictures go beside the log, the numbers into it.
    struct CameraTest
    {
        int step = 0;                 // 0 off, 1 waiting for the menu to close, 2 measuring, 3 a view on its way, 4 measuring after it
        int go = 0;                   // the ways to begin the view (2.6.0), then a run
        int wayBefore = 0, lit = -1;  // the way in use before the test; the first that gave a lit view
        Clock::time_point at{};
        std::size_t asked = 0;        // your view's frames measured when the view was asked for
        int views = 0;
        float cpu = 0.0f, all = 0.0f, gpu = 0.0f, worst = 0.0f;
        int gpuCount = 0;
        bool answered = false;
        Screen::ExtraResult last;     // without its pixels
        RE::FormID fid = 0;
        std::string name;
        std::vector<std::string> lines, found;
    } g_test;
    std::mutex g_testMx;
    std::string g_testText;           // under g_testMx (the menu reads it)
    void Say(std::string a_text)
    {
        std::scoped_lock lock(g_testMx);
        g_testText = std::move(a_text);
    }
    void FreezeAdaptation(bool a_on);
    bool LookFrozen();
    constexpr int kTestBefore = 10, kTestAfter = 14, kTestRun = 12;

    // The camera put somewhere for a second view, inside the frame, and back (as HopFrame puts it for whole frames).
    struct SecondPlace
    {
        RE::NiTransform before;
        bool moved = false, frozen = false;
        RE::NiAVObject* firstPerson = nullptr;
        RE::NiPointer<RE::NiAVObject> hidden;
        YourBodyShown you;   // 2.7.2
        LensView view;
        bool To(const RE::NiPoint3& a_eye, const RE::NiPoint3& a_fwd, RE::Actor* a_hide, bool a_post, float a_tall = 0.0f, const RE::NiPoint3& a_up = {}, bool a_you = false)
        {
            auto* pc = RE::PlayerCamera::GetSingleton();
            auto* root = pc ? pc->cameraRoot.get() : nullptr;
            auto* cam = RE::Main::WorldRootCamera();
            if (!root || !cam) return false;
            RE::NiPoint3 origin, nowFwd;
            if (!cam->WindowPointToRay(1, 1, origin, nowFwd, 2.0f, 2.0f)) return false;
            const auto rot = LookRotation(root->world.rotate, Unit(nowFwd), a_fwd, a_up);
            if (!rot) return false;
            RE::NiTransform world;
            world.rotate = *rot;
            world.translate = a_eye;
            world.scale = root->world.scale;
            before = root->local;
            moved = true;
            root->local = root->parent ? root->parent->world.Invert() * world : world;
            view.To(a_tall);
            RE::NiUpdateData ud{};
            root->Update(ud);
            if (cam->world.translate.GetDistance(a_eye) > 60.0f) return false;   // something else holds the camera (Back follows)
            if (pc->IsInFirstPerson()) {
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (auto* fp = player ? player->Get3D(true) : nullptr; fp && !fp->GetAppCulled()) {
                    fp->SetAppCulled(true);
                    firstPerson = fp;
                }
                if (a_you && !(a_hide && a_hide->IsPlayerRef())) you.On();
            }
            if (a_hide) {
                if (auto* body = a_hide->Get3D(false); body && !body->GetAppCulled()) {
                    body->SetAppCulled(true);
                    hidden.reset(body);
                }
            }
            if (a_post && !LookFrozen()) {
                FreezeAdaptation(true);
                frozen = LookFrozen();
            }
            return true;
        }
        void Back()
        {
            if (frozen) FreezeAdaptation(false);
            frozen = false;
            if (hidden) hidden->SetAppCulled(false);
            hidden.reset();
            you.Off();
            if (firstPerson) firstPerson->SetAppCulled(false);
            firstPerson = nullptr;
            if (!moved) return;
            moved = false;
            view.Back();
            auto* pc = RE::PlayerCamera::GetSingleton();
            if (auto* root = pc ? pc->cameraRoot.get() : nullptr) {
                root->local = before;
                RE::NiUpdateData ud{};
                root->Update(ud);
            }
        }
    };

    std::filesystem::path TestFolder()
    {
        const auto logs = SKSE::log::log_directory();
        return logs ? *logs / "Oculory" : std::filesystem::path{};
    }
    void TestAsk(RE::Actor* a_actor)
    {
        const auto head = HeadOf(a_actor);
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f };
        const auto eye = head + ahead * 110.0f + RE::NiPoint3{ 0.0f, 0.0f, 8.0f };
        const auto fwd = Unit(head - RE::NiPoint3{ 0.0f, 0.0f, 12.0f } - eye);
        const bool post = false, read = g_test.go < Screen::kWays;   // 2.6.0: each way in turn, then a run
        if (g_test.go == 0) g_test.wayBefore = Screen::Way(), g_test.lit = -1;
        if (read) Screen::SetWay(g_test.go);
        else Screen::SetWay(g_test.lit >= 0 ? g_test.lit : g_test.wayBefore);
        auto place = std::make_shared<SecondPlace>();
        g_test.answered = false;
        const int go = g_test.go;
        const bool ok = Screen::BeginExtra(post, read, [place, eye, fwd, post]() { return place->To(eye, fwd, nullptr, post); }, [place]() { place->Back(); },
            [go, read](Screen::ExtraResult a_r) {
                std::string saved;
                if (read && a_r.error.empty() && !a_r.rgba.empty()) {
                    int ow = 0, oh = 0;
                    const int cw = std::min(a_r.w, a_r.h * 16 / 9);
                    const auto pic = Screen::Fit(a_r.rgba, a_r.w, (a_r.w - cw) / 2, 0, cw, a_r.h, 2560, ow, oh);
                    const auto file = TestFolder() / std::format("second_camera_way_{}.jpg", go);
                    std::error_code ec;
                    std::filesystem::create_directories(file.parent_path(), ec);
                    if (Screen::Write(file, Pictures::Jpeg(pic.data(), ow, oh, 92))) saved = file.filename().string();
                }
                if (read && go == 0 && !a_r.own.empty()) {   // your own world, read the same way: what the others should look like
                    int ow = 0, oh = 0;
                    const int cw = std::min(a_r.ownW, a_r.ownH * 16 / 9);
                    const auto pic = Screen::Fit(a_r.own, a_r.ownW, (a_r.ownW - cw) / 2, 0, cw, a_r.ownH, 2560, ow, oh);
                    Screen::Write(TestFolder() / "second_camera_your_own_view.jpg", Pictures::Jpeg(pic.data(), ow, oh, 92));
                }
                a_r.rgba.clear(), a_r.own.clear();
                Util::RunOnGameThread([r = std::move(a_r), saved, go, read]() {
                    if (g_test.step != 3) return;
                    g_test.last = r;
                    g_test.answered = true;
                    if (!saved.empty()) g_test.lines.push_back("saved as " + saved);
                    if (read && r.error.empty()) {
                        g_test.lines.push_back(std::format("{:.0f}% black (your own view {})", r.dark * 100.0f, r.ownDark < 0.0f ? std::string("not read") : std::format("{:.0f}%", r.ownDark * 100.0f)));
                        if (g_test.lit < 0 && r.dark <= 0.62f) g_test.lit = go;
                    }
                });
            });
        if (ok) g_test.step = 3;
        else {
            const auto why = Screen::ExtraWhyNot();
            Say("It cannot be tried here: " + (why.empty() ? std::string("another view is waiting") : why) + ".");
            g_test = {};
        }
    }
    void TestEnd(const std::string& a_text)
    {
        Screen::CancelExtra();
        Screen::EndExtra();
        if (a_text.starts_with("done")) {
            std::string all;
            for (const auto& l : g_test.found) all += (all.empty() ? "" : "\n") + l;
            Say(all);
        } else {
            Say("The test " + a_text + ".");
        }
        logger::info("Second camera test: {}", a_text);
        g_test = {};
    }
    // Game thread, every frame.
    void TestFrame()
    {
        if (!g_test.step) return;
        auto* ui = RE::UI::GetSingleton();
        const auto now = Clock::now();
        if (g_test.step == 1) {
            if (!ui || ui->GameIsPaused() || Menu::WindowOpen()) g_test.at = now + 1500ms;
            if (now < g_test.at) return;
        } else if (now > g_test.at) {   // a step's own limit
            TestEnd(std::format("gave up at go {}: {}", g_test.go + 1, g_test.step == 3 ? "the view was never drawn" : "your view could not be measured"));
            return;
        }
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_test.fid);
        if (!actor || !actor->Is3DLoaded() || !g_worldReady.load() || (ui && ui->GameIsPaused())) {
            TestEnd("stopped: the game was paused, or " + g_test.name + " is no longer there");
            return;
        }
        const auto moved = Screen::OwnMoved();
        const auto mean = [&](std::size_t a_from, std::size_t a_to) {
            float sum = 0.0f;
            for (std::size_t i = a_from; i < a_to && i < moved.size(); ++i) sum += moved[i];
            return a_to > a_from ? sum / static_cast<float>(a_to - a_from) : 0.0f;
        };
        switch (g_test.step) {
        case 1:
            Screen::WatchOwn(kTestBefore + kTestAfter + 200);
            if (const auto why = Screen::ExtraWhyNot(); !why.empty()) {
                TestEnd("cannot be done here: " + why);
                return;
            }
            g_test.step = 2;
            g_test.at = now + 5s;
            break;
        case 2:
            if (moved.size() < static_cast<std::size_t>(kTestBefore)) return;
            g_test.asked = moved.size();
            g_test.views = 0, g_test.gpuCount = 0;
            g_test.cpu = g_test.all = g_test.gpu = g_test.worst = 0.0f;
            g_test.at = now + 15s;   // (a 4K frame's conversion and its JPEG are in it)
            TestAsk(actor);
            break;
        case 3: {
            if (!g_test.answered) return;
            const auto& r = g_test.last;
            if (!r.error.empty()) {
                g_test.lines.push_back("failed: " + r.error);
                g_test.step = 4;
                g_test.at = now + 5s;
                return;
            }
            ++g_test.views;
            g_test.cpu += r.cpuMs, g_test.all += r.allMs;
            g_test.worst = std::max(g_test.worst, r.allMs);
            if (r.gpuMs >= 0.0f) g_test.gpu += r.gpuMs, ++g_test.gpuCount;
            g_test.at = now + 5s;
            if (g_test.go == Screen::kWays && g_test.views < kTestRun) {
                TestAsk(actor);
                return;
            }
            g_test.step = 4;
            break;
        }
        case 4: {
            if (moved.size() < g_test.asked + static_cast<std::size_t>(kTestAfter)) return;
            const auto what = g_test.go < Screen::kWays ? std::format("way {}", g_test.go) : std::string("a run of views");
            const float usual = mean(1, g_test.asked);
            std::string after;
            for (std::size_t i = g_test.asked; i < moved.size() && i < g_test.asked + 12; ++i) after += (after.empty() ? "" : " ") + std::format("{:.1f}", moved[i]);
            const float n = static_cast<float>(std::max(1, g_test.views));
            std::string said;
            for (const auto& l : g_test.lines) said += "; " + l;
            const auto line = std::format("{}: {} view(s), {:.1f} ms each on the processor ({:.1f} with keeping and putting back, {:.1f} at worst), {} on the graphics card, the pixels read in {:.1f} ms; {}x{} format {}, scale {:.2f}; "
                                          "your view changes {:.1f} a frame, and after it {}{}",
                what, g_test.views, g_test.cpu / n, g_test.all / n, g_test.worst, g_test.gpuCount ? std::format("{:.1f} ms each", g_test.gpu / static_cast<float>(g_test.gpuCount)) : std::string("not measured"),
                g_test.last.readMs, g_test.last.w, g_test.last.h, g_test.last.format, g_test.last.scaleW, usual, after, said);
            logger::info("Second camera test: {}", line);
            spdlog::default_logger()->flush();
            g_test.found.push_back(line);
            g_test.lines.clear();
            if (++g_test.go > Screen::kWays) {
                if (g_test.lit >= 0) {   // 2.6.0: this one is used from here on
                    Screen::SetWay(g_test.lit);
                    Config::Set("hcWay", g_test.lit);
                    Eyes::HiddenAgain();
                }
                g_test.found.push_back(g_test.lit >= 0 ? std::format("way {} gives a lit view and is used", g_test.lit) : std::string("no way gives a lit view here"));
                TestEnd("done, of " + g_test.name + ". The pictures are in the log folder's Oculory folder");
                Chat::System("Second camera test: done. What it found is in Oculory.log; its pictures are beside it, in the Oculory folder.");
                return;
            }
            Screen::WatchOwn(kTestBefore + kTestAfter + 200);
            g_test.step = 2;
            g_test.at = now + 5s;
            break;
        }
        default: break;
        }
    }

    bool g_hooked = false;
    void HookCamera()
    {
        if (g_hooked) return;
        g_hooked = true;
        // PlayerCamera::Update (49852, 50784) calls TESCamera::Update directly at +0x1A6, the same in SE and AE: the
        // place True Directional Movement, Precision and others hook for "after the game placed the camera". Through
        // PlayerCamera's vtable (1.14.0) it is never called.
        REL::Relocation<std::uintptr_t> site{ RELOCATION_ID(49852, 50784), 0x1A6 };
        CameraUpdate::func = SKSE::GetTrampoline().write_call<5>(site.address(), CameraUpdate::thunk);
        REL::Relocation<std::uintptr_t> character{ RE::VTABLE_Character[0] };
        CharacterAnimation::func = character.write_vfunc(0x7D, CharacterAnimation::thunk);
        logger::info("Eye pictures: the camera update is hooked (TESCamera::Update in PlayerCamera::Update), and NPC animation updates");
        Screen::WatchDraw(&BeforeDraw, &AfterDraw);   // 2.6.1
    }

    // Game thread: what a hop hid comes back: the HUD and Oculory's views, the first-person arms, the taker's body; the
    // selfie's arm is let go; a pose struck for it moves on to the look at the photo on the device (the device shown
    // again), with the shutter's click. 2.0.4: as soon as the hop's frame is read (a_read), not once the picture is
    // converted (Restore): the HUD blinked off for that long at every picture, and the device was gone from their hand.
    // 2.0.5: the eye's adaptation held still while the camera is at the NPC's lens. The hop's frames are drawn like any
    // others, so the game's eye adaptation took them in: a close, lit face (or a dark corner) moved the exposure, and
    // back at the player's view the whole screen came out too bright or too dark for a moment, fading back: the white
    // or dark flash at each picture. While a hop runs, the imagespace in use is a copy of the current one with the
    // adaptation speed at 0 (ImageSpaceManager's override, as Photo Mode overrides it); it is let go when the view is
    // back. Not when something else (Photo Mode) holds the override.
    RE::ImageSpaceBaseData g_frozenLook{};
    bool g_lookFrozen = false;
    bool LookFrozen() { return g_lookFrozen; }
    void FreezeAdaptation(bool a_on)
    {
        auto* ism = RE::ImageSpaceManager::GetSingleton();
        if (!ism) return;
        auto& d = ism->GetRuntimeData();
        if (a_on) {
            if (g_lookFrozen || d.overrideBaseData || !d.currentBaseData) return;
            g_frozenLook = *d.currentBaseData;
            g_frozenLook.hdr.eyeAdaptSpeed = 0.0f;
            d.overrideBaseData = &g_frozenLook;
            g_lookFrozen = true;
        } else if (g_lookFrozen) {
            if (d.overrideBaseData == &g_frozenLook) d.overrideBaseData = nullptr;
            g_lookFrozen = false;
        }
    }

    // The picture is taken: the shutter's click, and a pose struck for it moves on to the look at it on the device.
    void Taken(const Shot& a_shot)
    {
        if (a_shot.device) {   // the shutter's click from their device (1.17.0)
            if (auto* taker = RE::TESForm::LookupByID<RE::Actor>(a_shot.fid); taker && taker->Is3DLoaded()) Slate::Shutter(taker);
        }
        if (g_prep.on && !g_prep.review) {   // a pose struck for it: they look at the photo on their device a moment first (1.16.0)
            g_prep.review = true;
            g_prep.takenAt = Clock::now();
            // 2.0.3: as long as Device time says they look at it; 2.0.9: a selfie or a photo, the pose down and a good
            // ten seconds of tapping at it (wcShotAfter), the post
            const int after = Slate::Auto() ? 10 : Num("wcShotAfter", 10, 0, 60);
            g_prep.after = g_prep.shot.selfie && after > 0;
            g_prep.reviewUntil = Clock::now() + Secs(g_prep.after ? Jitter(static_cast<float>(after), 0.8f, 1.25f) : Slate::ReviewSeconds());
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_prep.fid)) {
                Slate::Show(actor, true);
                Poses::HideProps(actor, !Slate::Device().starts_with("phone") && Slate::Holds(actor));
            }
        }
    }

    void RestoreVisuals(bool a_read)
    {
        const Sit sit(*g_hopSeat);
        if (g_visualsBack) return;
        g_visualsBack = true;
        g_atLens = nullptr;
        FreezeAdaptation(false);
        if (auto* ui = RE::UI::GetSingleton(); ui && g_menusShown && !ui->IsShowingMenus()) ui->ShowMenus(true);
        if (g_taker) {
            g_taker->SetAppCulled(false);
            g_taker.reset();
        }
        if (g_firstPerson) {
            g_firstPerson->SetAppCulled(false);
            g_firstPerson = nullptr;
        }
        g_you.Off();
        UIState::HideForSnap(false);
        g_snapOn = false;
        if (a_read) Taken(g_shot);
        Screen::HopRestored();
    }

    // Game thread: back to normal after a hop (or when one is given up).
    void Restore(bool a_ok)
    {
        const Sit sit(*g_hopSeat);
        g_hopOn = false;
        Screen::EndHop();
        if (!g_visualsBack) RestoreVisuals(a_ok);
        g_visualsBack = false;
        HoldPhantasm(Seated() > 0);
        if (a_ok && g_prep.on) return;   // the look at the photo goes on (PrepFrame ends it)
        EndPrep(a_ok, a_ok ? "" : "the picture was not drawn");
    }
    // The people in front of a_from's eyes, left to right (the player only when their body is drawn).
    std::vector<std::string> PeopleInView(RE::Actor* a_from, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_fwd)
    {
        std::vector<std::pair<float, std::string>> seen;
        auto* lists = RE::ProcessLists::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* camera = RE::PlayerCamera::GetSingleton();
        const auto right = Unit(Cross(a_fwd, RE::NiPoint3{ 0.0f, 0.0f, 1.0f }));
        const auto consider = [&](RE::Actor* a, const std::string& name) {
            if (!a || a == a_from || a->IsDead() || !a->Is3DLoaded() || name.empty()) return;
            const auto to = HeadOf(a) - a_eye;
            const float dist = to.Length();
            if (dist < 30.0f || dist > 2500.0f) return;
            const auto dir = Unit(to);
            const float ahead = Dot(dir, a_fwd);
            if (ahead < std::cos(38.0f * 3.14159f / 180.0f)) return;
            bool unused = false;
            if (!a_from->HasLineOfSight(a, unused)) return;
            seen.emplace_back(Dot(dir, right), name + (dist < 300.0f ? " (close)" : dist > 1200.0f ? " (far off)" : ""));
        };
        if (lists) {
            for (auto& handle : lists->highActorHandles) {
                auto a = handle.get();
                if (Util::Gone(a.get())) continue;
                const char* raw = a->GetDisplayFullName();
                consider(a.get(), raw && *raw ? Util::GameText(raw) : std::string{});
            }
        }
        if (player && camera && (camera->IsInThirdPerson() || (FirstPerson() && YourBody()))) consider(player, Util::PlayerName());   // 2.7.2: in first person too
        std::sort(seen.begin(), seen.end());
        std::vector<std::string> out;
        for (auto& [x, n] : seen) {
            if (out.size() < 6) out.push_back(std::move(n));
        }
        return out;
    }

    // Game thread: the NPC who takes the next eye picture, and where they look from.
    struct Pick
    {
        RE::Actor* actor = nullptr;
        std::string name;
        RE::NiPoint3 eye, fwd;
    };
    std::optional<Pick> Candidate(const std::unordered_set<std::string>& a_wanted)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || player->IsInCombat()) return std::nullopt;
        const auto here = player->GetPosition();
        auto* topics = RE::MenuTopicManager::GetSingleton();
        const auto speaker = topics ? topics->speaker.get() : RE::NiPointer<RE::TESObjectREFR>{};
        std::vector<std::pair<float, Pick>> options;
        static std::mt19937 rng{ std::random_device{}() };
        std::uniform_real_distribution<float> jitter(0.0f, 600.0f);
        for (auto& handle : lists->highActorHandles) {
            auto a = handle.get();
            if (Util::Gone(a.get()) || a->IsDead() || a->IsInCombat() || !a->Is3DLoaded() || a->IsChild()) continue;
            if (SelfieStudio::Open() && a->GetFormID() == SelfieStudio::EditingActor()) continue;
            if (speaker && speaker.get() == a.get()) continue;
            const char* raw = a->GetDisplayFullName();
            if (!raw || !*raw) continue;
            const auto name = Util::GameText(raw);
            const auto key = Util::Lower(name);
            if (!a_wanted.contains(key)) continue;
            const float d = here.GetDistance(a->GetPosition());
            if (d < 300.0f || d > Eyes::Range(3500.0f) || SeatOf(a->GetFormID()) || Selfies::Has(a.get())) continue;
            if (Util::Unavailable(a.get())) continue;   // 2.1.4: asleep in bed (a close-up of the pillow), out cold, paralysed
            const auto head = HeadOf(a.get());
            RE::NiPoint3 fwd;
            bool aimed = false;
            if (auto* process = a->GetActorRuntimeData().currentProcess) {   // whom they are looking at
                if (auto target = process->GetHeadtrackTarget().get(); target && target.get() != a.get()) {
                    RE::NiPoint3 at = target->GetPosition();
                    if (auto* ta = target->As<RE::Actor>()) at = HeadOf(ta);
                    else at.z += 60.0f;
                    fwd = Unit(at - head);
                    aimed = fwd.z > -0.7f && fwd.z < 0.7f;
                }
            }
            if (!aimed) {
                const float yaw = a->GetAngleZ();
                fwd = Unit(RE::NiPoint3{ std::sin(yaw), std::cos(yaw), -0.08f });
            }
            const auto eye = head + Unit(RE::NiPoint3{ fwd.x, fwd.y, 0.0f }) * 18.0f + RE::NiPoint3{ 0.0f, 0.0f, 2.0f };
            std::size_t have = 0;
            {
                std::scoped_lock lock(g_mx);
                Load();
                if (const auto it = g_bank.find(key); it != g_bank.end()) have = it->second.size();
            }
            // Fewer pictures first, followers a little ahead, and some chance among the rest.
            const float score = static_cast<float>(have) * 400.0f + d * 0.2f - (a->IsPlayerTeammate() ? 500.0f : 0.0f) + jitter(rng);
            options.push_back({ score, Pick{ a.get(), name, eye, fwd } });
        }
        if (options.empty()) return std::nullopt;
        std::sort(options.begin(), options.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        return options.front().second;
    }

    // Phone cameras brighten a dim room, and so does this (1.16.0): the picture's middle is lifted toward a fair
    // brightness (at most 2.6 times), the highlights rolled off instead of clipped. 1.15.0's selfies indoors were near black.
    // a_lit (2.0.0): their device's light lit it, so its middle is lifted far less (at most 1.25 times) and the
    // highlights roll off from lower down, so a lit face is never burnt white.
    // 2.0.0: how much someone cares how their pictures look, the same for them every time: about a third are fussy
    // (they take a poor one again), a third hardly care (they keep it), the rest go by the picture and the moment.
    std::string Fussy(const std::string& a_name)
    {
        std::uint32_t h = 2166136261u;
        for (const char c : Util::Lower(a_name)) h = (h ^ static_cast<std::uint8_t>(c)) * 16777619u;
        const auto r = (h >> 8) % 100;
        return r < 33 ? "fussy" : r >= 67 ? "careless" : "";
    }

    // 2.0.0: the light to try on a retake, from what they said was wrong with it: +1 up (too dark), -1 down (washed out).
    int LightFixFor(const std::string& a_why, const Shot& a_shot)
    {
        const auto w = Util::Lower(a_why);
        const auto has = [&](std::initializer_list<const char*> a_words) {
            for (const char* x : a_words) if (w.find(x) != std::string::npos) return true;
            return false;
        };
        if (has({ "washed", "too bright", "blown", "glare", "overexposed", "shiny", "harsh", "flash", "blinding" })) return a_shot.light ? -1 : 0;
        if (has({ "dark", "dim", "shadow", "black", "underexposed", "can't see", "cannot see", "barely" })) return 1;
        return 0;
    }

    void Expose(std::vector<std::uint8_t>& a_px, int a_w, int a_h)
    {
        double sum = 0.0;
        std::size_t n = 0;
        for (int y = a_h / 4; y < a_h * 3 / 4; y += 2) {
            for (int x = a_w / 4; x < a_w * 3 / 4; x += 2) {
                const auto* p = &a_px[(static_cast<std::size_t>(y) * a_w + x) * 4];
                sum += 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
                ++n;
            }
        }
        if (!n) return;
        const double mean = sum / static_cast<double>(n) / 255.0;
        const double gain = std::clamp(0.40 / std::max(mean, 0.02), 1.0, 2.6);
        if (gain < 1.05) return;
        const double knee = 0.75;
        std::array<std::uint8_t, 256> lut{};
        for (int v = 0; v < 256; ++v) {
            const double x = v / 255.0 * gain;
            const double y = x < knee ? x : knee + (1.0 - knee) * std::tanh((x - knee) / (1.0 - knee));
            lut[static_cast<std::size_t>(v)] = static_cast<std::uint8_t>(std::lround(std::clamp(y, 0.0, 1.0) * 255.0));
        }
        for (std::size_t i = 0; i + 3 < a_px.size(); i += 4) {
            a_px[i] = lut[a_px[i]];
            a_px[i + 1] = lut[a_px[i + 1]];
            a_px[i + 2] = lut[a_px[i + 2]];
        }
    }

    // The picture for the device's screen (1.16.0): its middle cut to the screen's shape (EnaPoser's phone 1:2, the
    // slate's glass about 5:7), an uncompressed DDS (B8G8R8A8, one level) in Data/Textures/Oculory/shots, the newest
    // twelve kept. Returns the game's path to it ("textures\Oculory\shots\..."), "" if it was not written.
    std::string ScreenTexture(const std::vector<std::uint8_t>& a_px, int a_w, int a_h, bool a_phone, std::uint32_t a_serial, RE::FormID a_fid)
    {
        // 2.1.3: the slate's glass is a phone's shape now (7.28 x 15.88; 512 x 712 for its old one)
        const int tw = a_phone ? 496 : 472, th = 1024;   // (2.6.0: the phone's panel is 6.70 x 13.87)
        int cw = a_w, ch = a_h;
        if (cw * th > ch * tw) cw = ch * tw / th;
        else ch = cw * th / tw;
        const int x0 = (a_w - cw) / 2, y0 = (a_h - ch) / 2;
        std::vector<std::uint8_t> out(static_cast<std::size_t>(tw) * th * 4);
        for (int y = 0; y < th; ++y) {
            const int sy = std::clamp(y0 + y * ch / th, 0, a_h - 1);
            for (int x = 0; x < tw; ++x) {
                const int sx = std::clamp(x0 + x * cw / tw, 0, a_w - 1);
                const auto* src = &a_px[(static_cast<std::size_t>(sy) * a_w + sx) * 4];
                auto* dst = &out[(static_cast<std::size_t>(y) * tw + x) * 4];
                dst[0] = src[2];
                dst[1] = src[1];
                dst[2] = src[0];
                dst[3] = 255;
            }
        }
        std::uint32_t header[32]{};
        header[0] = 124;                                    // dwSize
        header[1] = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000;         // caps, height, width, pitch, pixel format
        header[2] = static_cast<std::uint32_t>(th);
        header[3] = static_cast<std::uint32_t>(tw);
        header[4] = static_cast<std::uint32_t>(tw * 4);     // pitch
        header[18] = 32;                                    // the pixel format's size
        header[19] = 0x40 | 0x1;                            // RGB with alpha
        header[21] = 32;
        header[22] = 0x00FF0000;
        header[23] = 0x0000FF00;
        header[24] = 0x000000FF;
        header[25] = 0xFF000000;
        header[26] = 0x1000;                                // a texture
        const auto data = Pictures::FolderFs().parent_path().parent_path().parent_path();   // Data
        const auto folder = data / L"Textures" / L"Oculory" / L"shots";
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const auto name = std::format("shot_{:08X}_{}_{}.dds", a_fid, stamp, a_serial);
        try {
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            // 2.9.6: Atomic write (.tmp -> flush -> size verify -> rename to .dds) so Skyrim's texture loader can never
            // read a half-written DDS file and trigger an Engine Fixes invalid-DDS warning.
            const auto finalPath = folder / std::filesystem::path(name);
            const auto tmpPath = folder / std::filesystem::path(name + ".tmp");
            {
                std::ofstream f(tmpPath, std::ios::binary | std::ios::trunc);
                f.write("DDS ", 4);
                f.write(reinterpret_cast<const char*>(header), sizeof(header) - 4);   // 124 bytes after the magic
                f.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
                f.flush();
                if (!f) {
                    f.close();
                    std::filesystem::remove(tmpPath, ec);
                    return {};
                }
            }
            const auto expectedBytes = static_cast<std::uintmax_t>(128 + out.size());
            if (std::filesystem::file_size(tmpPath, ec) != expectedBytes || ec) {
                std::filesystem::remove(tmpPath, ec);
                return {};
            }
            std::filesystem::rename(tmpPath, finalPath, ec);
            if (ec) {
                std::filesystem::remove(tmpPath, ec);
                return {};
            }
            // 1.17.0 / 2.9.6: each NPC's last picture stays on their device until the next one, so each keeps their newest two;
            // never unlink a file still referenced by Slate::KeepShot() or created within the last 120s (protects Skyrim's async loader).
            struct Old
            {
                std::string who;
                std::string leaf;
                long long stamp;
                std::filesystem::path path;
            };
            std::vector<Old> old;
            for (const auto& e : std::filesystem::directory_iterator(folder, ec)) {
                if (!e.is_regular_file(ec)) continue;
                const auto ext = Util::Lower(e.path().extension().string());
                const auto fn = e.path().stem().string();
                if (ext != ".dds" || !fn.starts_with("shot_")) continue;
                std::vector<std::string> parts;   // shot, who, stamp, serial (1.16.0: shot, stamp, serial)
                for (std::size_t a = 0, b; a <= fn.size(); a = b + 1) {
                    b = fn.find('_', a);
                    if (b == std::string::npos) b = fn.size();
                    parts.push_back(fn.substr(a, b - a));
                }
                long long st = 0;
                try {
                    st = std::stoll(parts.size() >= 4 ? parts[2] : parts.size() >= 2 ? parts[1] : "0");
                } catch (...) {}
                old.push_back({ parts.size() >= 4 ? parts[1] : std::string{}, e.path().filename().string(), st, e.path() });
            }
            std::sort(old.begin(), old.end(), [](const Old& a, const Old& b) { return a.stamp > b.stamp; });
            std::map<std::string, int> seen;
            for (std::size_t i = 0; i < old.size(); ++i) {
                const int n = ++seen[old[i].who];
                const bool recent = old[i].stamp > 0 && (stamp - old[i].stamp) < 120000;
                if (recent || Slate::KeepShot(old[i].leaf)) continue;
                if (i >= 80 || old[i].who.empty() || n > 2) std::filesystem::remove(old[i].path, ec);
            }
        } catch (...) {
            return {};
        }
        return "textures\\Oculory\\shots\\" + name;
    }

    // What an actor wears, piece by piece ("Vampire Royal Armor, Boots"), for the describe prompts. Game thread.
    std::string WearingOf(RE::Actor* a_actor)
    {
        std::string out;
        if (!a_actor) return out;
        auto inv = a_actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
        for (auto& [obj, data] : inv) {
            if (!data.second || !data.second->IsWorn() || !obj) continue;
            const char* n = obj->GetName();
            if (!n || !*n) continue;
            const auto name = Util::GameText(n);
            if (Util::Lower(name).find("wig") != std::string::npos) continue;
            out += (out.empty() ? "" : ", ") + name;
        }
        return out;
    }

    // Worker thread: the read frame to a picture in the NPC's bank, described by SkyrimNet.
    void Keep(std::vector<std::uint8_t> a_rgba, int a_w, int a_h, Shot a_shot)
    {
        // 2.8.0: the whole screen, pixel for pixel (wcPictureSize, wcPictureShape); as before it is 16:9 from the middle, a
        // selfie standing up (4:5), at most 2560 px. What an NPC's eyes saw stays as it was: nobody opens many of those.
        const bool own = a_shot.selfie || a_shot.photo;
        const auto [cw, ch] = Pictures::CutOf(a_w, a_h, a_shot.selfie, own);
        int ow = 0, oh = 0;
        // the vision row is sent a small copy (VisionJpeg below)
        auto pic = Screen::Fit(a_rgba, a_w, (a_w - cw) / 2, (a_h - ch) / 2, cw, ch, own ? Pictures::LongSide() : 2560, ow, oh);
        // 2.0.0: selfies and photos are kept as the camera took them, its light metered by the device (Slate::Meter),
        // mistakes and all; only eye pictures (what an NPC saw, eyes used to the dark) are brightened.
        if (!a_shot.selfie && !a_shot.photo && Flag("wcPictureExposure", true)) Expose(pic, ow, oh);
        if (a_shot.device && a_shot.fid && (a_shot.selfie || a_shot.photo)) {   // 2.1.5: the look at it on a live screen of theirs
            const float after = a_shot.selfie && !a_shot.photo ? static_cast<float>(Slate::Auto() ? 10 : Num("wcShotAfter", 10, 0, 60)) : 3.0f;
            LiveScreens::Shot(a_shot.name, pic, ow, oh, a_shot.selfie && !a_shot.photo, std::max(2.5f, after));
        }
        if (a_shot.device && a_shot.fid) {   // on the device's screen at once, while they look at it
            if (const auto tex = ScreenTexture(pic, ow, oh, a_shot.phone, a_shot.serial, a_shot.fid); !tex.empty()) {
                Util::RunOnGameThread([fid = a_shot.fid, tex]() {
                    if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid); actor && actor->Is3DLoaded()) Slate::ShowPhoto(actor, tex);
                });
            }
        }
        // 2.0.8: through DLSS NR when it is on (after the device's screen got it, so that is not held up); 2.1.1: by
        // default in a quiet moment instead (Neural::Later, once the file is written): a second of the GPU at once was a
        // stutter in play
        const char* nrWhat = a_shot.photo ? "a photo" : a_shot.selfie ? "a selfie" : "an eye picture";
        const bool nrLater = Neural::Deferred();
        if (!nrLater) Neural::Process(pic, ow, oh, nrWhat);
        const int quality = std::max(ow, oh) > 2560 ? 91 : 92;   // 2.0.8: 92 (86 before): full colour, finer detail
        const auto jpg = Pictures::Jpeg(pic.data(), ow, oh, quality);
        const auto stamp = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        // 2.6.1: with skin or a scene in it: a folder of its own, with its own limit
        const bool nsfw = (a_shot.selfie || a_shot.photo) && (a_shot.bare || !a_shot.off.empty() || !a_shot.scene.empty());
        const auto file = std::format("{}{}_{}_{}.jpg", nsfw ? "nsfw/" : "", a_shot.photo ? "photo" : a_shot.selfie ? "selfie" : "eye", Slug(a_shot.name), stamp);
        const char* what = a_shot.selfie ? "Selfies" : "Eye pictures";
        if (jpg.empty() || !Screen::Write(Pictures::FolderFs() / std::filesystem::path(file), jpg)) {
            logger::warn("{}: {}'s picture could not be saved", what, a_shot.name);
            if (a_shot.session) Selfies::Kept(a_shot.session, {}, {}, {});
            return;
        }
        Pictures::KeepSmall(file, pic, ow, oh);   // 2.8.0: what a chat full of pictures shows
        if (nrLater) Neural::Later(Pictures::FolderFs() / std::filesystem::path(file), quality, nrWhat);
        const bool canAsk = SkyNet::Available() && PublicSendCustomPromptToLLM && PublicGetVersion && PublicGetVersion() >= 8;
        if (!canAsk) {
            std::error_code ec;
            Pictures::Remove(file);
            if (a_shot.session) Selfies::Kept(a_shot.session, {}, {}, {});
            return;
        }
        const auto rowValue = Config::Get("wcVisionRow");
        auto row = rowValue.is_string() ? Util::Trim(rowValue.get<std::string>()) : std::string{};
        if (row.empty()) row = "vision";
        // 2.8.3: preserve finer facial detail on ultrawide (21:9) selfies where 1280px wide shrinks faces to ~540px tall
        const int visionMax = a_shot.selfie && ow < oh ? 1024 : (a_shot.selfie && ow >= oh * 2 ? 1600 : 1280);
        const auto seen = Screen::VisionJpeg(pic, ow, oh, visionMax);
        json ctx = { { "imageDataUrl", "data:image/jpeg;base64," + Screen::Base64Of(seen) }, { "npc_name", a_shot.name },
            { "place", a_shot.place }, { "time", a_shot.when }, { "people", a_shot.people }, { "player_name", Util::PlayerName() },
            { "nsfw", Flag("wcNsfw", false) } };
        ctx["device"] = Slate::Device();
        if (!a_shot.scene.empty()) ctx["scene"] = a_shot.scene;   // 2.0.9: taken in a scene (OStim) with them
        if (a_shot.selfie) {
            ctx["face"] = a_shot.face;
            ctx["gesture"] = a_shot.gesture;
            ctx["posed"] = !a_shot.pose.empty();
            ctx["undressed"] = a_shot.off;
            ctx["subject"] = a_shot.subject;         // what it is of, as written: the vision row cannot know the name (1.15.0)
            ctx["subject_kind"] = a_shot.subjectKind;
            ctx["with"] = a_shot.with;
            ctx["style"] = a_shot.style;             // 1.16.0: "posed" = the device hovered in front of them, hands free
            ctx["look"] = a_shot.look;               // how they look with those pieces off (described from a render)
            ctx["photo"] = a_shot.photo;             // 1.17.0: a photo of the subject, not a selfie
            ctx["why"] = a_shot.why;
            // 2.8.3: angle profile target ("face", "bust", "groin", "butt") so vision evaluates the intended body area
            ctx["angle_target"] = a_shot.angleTarget.empty() ? std::string("face") : a_shot.angleTarget;
            ctx["angle_title"] = a_shot.angleTitle;
            ctx["companion_missing"] = !a_shot.with.empty() && a_shot.people.empty();
            if (a_shot.fid) {
                std::scoped_lock lock(g_angleMx);
                g_lastAngle[a_shot.fid] = { ctx["angle_target"].get<std::string>(), a_shot.angleTitle };
            }
        }
        ctx["light"] = a_shot.light && a_shot.lightMiss != "off";   // 1.17.0: their device's light lit it
        ctx["light_miss"] = a_shot.light ? a_shot.lightMiss : "";     // 2.0.0: "strong", "weak", "off" (asked for, did not fire)
        ctx["light_fix"] = a_shot.lightFix;          // 2.0.0: a retake with the light turned up (1) or down (-1) by hand
        ctx["judge"] = a_shot.canRetake && a_shot.session != 0 && (a_shot.selfie || a_shot.photo);   // 2.0.0: KEEP / RETAKE line
        ctx["fussy"] = Fussy(a_shot.name);           // 2.0.0: "fussy", "careless" or "" (how much they care how a picture looks)
        if (a_shot.selfie || a_shot.photo) {   // 2.2.0: what covers a face is no reason to throw a picture away, unless asked for here (all off)
            json refuse = json::array();
            for (const auto& [key, words] : { std::pair{ "wcRefuseBlindfold", "a blindfold" }, { "wcRefuseMask", "a mask or a veil over the face" }, { "wcRefuseHelmet", "a helmet, a hat or a hood" },
                     { "wcRefuseOrnament", "another ornament on the face (glasses, a gag, a nose or lip ring, a face chain)" } }) {
                if (Flag(key, false)) refuse.push_back(words);
            }
            ctx["refuse"] = std::move(refuse);
        }
        ctx["wearing"] = a_shot.wearing;             // what they really wear: no nudity is made up in a dark picture
        ++g_describing;
        const std::string angleTag = a_shot.selfie && !a_shot.angleTarget.empty()
            ? std::format(", angle {} [{}]", a_shot.angleTitle.empty() ? std::string("custom") : a_shot.angleTitle, a_shot.angleTarget)
            : std::string{};
        logger::info("{}: {} took a {} at {} ({}x{}, {} KB, {} others in view{}{}); asking the '{}' row", what, a_shot.name,
            a_shot.photo ? "photo" : a_shot.selfie ? "selfie" : "picture", a_shot.place.empty() ? std::string("?") : a_shot.place, ow, oh, jpg.size() / 1024,
            a_shot.people.size(), a_shot.off.empty() ? std::string{} : ", " + a_shot.off + " off", angleTag, row);
        const auto day = static_cast<int>(RE::Calendar::GetSingleton() ? RE::Calendar::GetSingleton()->GetDaysPassed() : 0.0f);
        const bool queued = PublicSendCustomPromptToLLM(a_shot.photo ? "oculory_describe_photo" : a_shot.selfie ? "oculory_describe_selfie" : "oculory_describe_eye", row.c_str(), Util::Dump(ctx).c_str(),
            [file, a_shot, day, what, nsfw](const char* a_response, int a_success) {
                --g_describing;
                auto text = Util::Trim(a_response ? a_response : "");
                // 2.0.0: the last line may be their own judgement of it: "KEEP" or "RETAKE: what is wrong"
                std::string verdict, verdictWhy;
                {
                    const auto nl = text.find_last_of('\n');
                    const auto from = nl == std::string::npos ? 0 : nl + 1;
                    auto last = Util::Trim(text.substr(from));
                    while (!last.empty() && (last.front() == '*' || last.front() == '-' || last.front() == '[')) last.erase(0, 1);
                    const auto low = Util::Lower(last);
                    if (low.starts_with("keep") || low.starts_with("retake")) {
                        verdict = low.starts_with("keep") ? "keep" : "retake";
                        verdictWhy = Util::Trim(last.substr(verdict.size()));
                        while (!verdictWhy.empty() && (verdictWhy.front() == ':' || verdictWhy.front() == '-' || verdictWhy.front() == ' ' || verdictWhy.front() == '*' || verdictWhy.front() == ']')) verdictWhy.erase(0, 1);
                        text = Util::Trim(from == 0 ? std::string{} : text.substr(0, from));
                    }
                }
                if (verdict.empty() && a_shot.canRetake) {   // on the description's own line: "... the light. RETAKE: too dark"
                    const auto r = text.rfind("RETAKE"), k = text.rfind("KEEP");
                    const auto p = r == std::string::npos ? k : k == std::string::npos ? r : std::max(r, k);
                    if (p != std::string::npos && p > text.size() / 3) {
                        verdict = text.compare(p, 4, "KEEP") == 0 ? "keep" : "retake";
                        verdictWhy = Util::Trim(text.substr(p + (verdict == "keep" ? 4 : 6)));
                        while (!verdictWhy.empty() && (verdictWhy.front() == ':' || verdictWhy.front() == '-' || verdictWhy.front() == ' ' || verdictWhy.front() == '*')) verdictWhy.erase(0, 1);
                        text = Util::Trim(text.substr(0, p));
                    }
                }
                while (text.size() >= 2 && (text.front() == '"' || text.front() == '\'') && text.back() == text.front()) text = Util::Trim(text.substr(1, text.size() - 2));
                std::replace(text.begin(), text.end(), '\n', ' ');
                if (text.size() > 500) text = text.substr(0, 500);
                std::error_code ec;
                // 2.0.0: the vision row checks the picture first; "REJECT: why" when it does not show what it is of.
                if (a_success && Util::Lower(text).starts_with("reject")) {
                    auto why = Util::Trim(text.substr(6));
                    while (!why.empty() && (why.front() == ':' || why.front() == '-' || why.front() == ' ')) why.erase(0, 1);
                    if (why.empty()) why = "it did not show what it was of";
                    logger::info("{}: {}'s picture is not kept{}: {}", what, a_shot.name,
                        a_shot.angleTarget.empty() ? std::string{} : std::format(" [angle {} ({})]", a_shot.angleTitle, a_shot.angleTarget), why.substr(0, 200));
                    Activity::Note(a_shot.name, std::format("the {} is not kept: {} [{}; pose {}; angle {}; device: {}]", KindOf(a_shot), why.substr(0, 200), file,
                        a_shot.pose.empty() ? std::string("none") : a_shot.pose,
                        a_shot.angleTarget.empty() ? std::string("default") : (a_shot.angleTitle + "/" + a_shot.angleTarget),
                        a_shot.deviceSeen.empty() ? std::string("-") : a_shot.deviceSeen));
                    Pictures::Remove(file);
                    // 2.0.0: too dark to make out: the retake has the device's light on (or turned up), as anyone would
                    if (a_shot.session) Selfies::Rejected(a_shot.session, a_shot.subjectKey, why, false, (a_shot.selfie || a_shot.photo) ? LightFixFor(why, a_shot) : 0);
                    return;
                }
                // 2.0.0: they looked at it on their screen, did not like it, and take it again (once a subject)
                if (a_success && verdict == "retake" && a_shot.canRetake && a_shot.session && !text.empty()) {
                    if (verdictWhy.empty()) verdictWhy = "it came out poorly";
                    const int fix = LightFixFor(verdictWhy + " " + text, a_shot);
                    Activity::Note(a_shot.name, std::format("looks at the {} and takes it again: {} [pose {}]", KindOf(a_shot), verdictWhy.substr(0, 160), a_shot.pose.empty() ? std::string("none") : a_shot.pose));
                    logger::info("{}: {} looks at it and takes it again ({}{}): {}", what, a_shot.name, verdictWhy.substr(0, 120),
                        fix > 0 ? ", the light turned up" : fix < 0 ? ", the light turned down" : "", text.substr(0, 120));
                    Pictures::Remove(file);
                    Selfies::Rejected(a_shot.session, a_shot.subjectKey, verdictWhy, true, fix);
                    return;
                }
                if (verdict == "keep" && !verdictWhy.empty()) logger::debug("{}: {} keeps it as it is ({})", what, a_shot.name, verdictWhy.substr(0, 120));
                if (!a_success || text.empty()) {
                    logger::warn("{}: no description for {}'s picture: {}", what, a_shot.name, text.substr(0, 200));
                    Pictures::Remove(file);
                    if (a_shot.session) Selfies::Kept(a_shot.session, {}, {}, {});
                    return;
                }
                std::scoped_lock lock(g_mx);
                Load();
                g_names[a_shot.key] = a_shot.name;
                auto& bank = g_bank[a_shot.key];
                bank.push_back({ file, text, a_shot.place, day, a_shot.selfie, nsfw, a_shot.subject, a_shot.photo, a_shot.bareSubjects, a_shot.fromScene });   // 2.0.9: a scene's are NSFW
                const auto keep = static_cast<std::size_t>(nsfw ? Num("wcNsfwCount", 24, 1, 200) : a_shot.selfie ? Num("wcSelfiesCount", 24, 1, 60) : Num("wcEyesCount", 12, 1, 40));
                const auto ofIts = KindIn(bank.back());
                std::size_t kind = 0;
                for (const auto& p : bank) kind += KindIn(p) == ofIts ? 1 : 0;
                while (kind > keep) {   // the oldest of the same kind goes
                    const auto it = std::find_if(bank.begin(), bank.end(), [&](const EyePic& p) { return KindIn(p) == ofIts; });
                    if (it == bank.end()) break;
                    Pictures::Remove(it->file);
                    bank.erase(it);
                    --kind;
                }
                Save();
                logger::info("{}: {} keeps it ({} of this kind): {}", what, a_shot.name, kind, text.substr(0, 160));
                Activity::Note(a_shot.name, std::format("kept the {} as {} (the {}{} of theirs) [pose {}; device: {}]: {}", KindOf(a_shot), file, kind,
                    kind == 1 ? "st" : kind == 2 ? "nd" : kind == 3 ? "rd" : "th", a_shot.pose.empty() ? std::string("none") : a_shot.pose,
                    a_shot.deviceSeen.empty() ? std::string("-") : a_shot.deviceSeen, text.substr(0, 200)));
                if (a_shot.session && nsfw && !Eyes::ShowsNsfw("wcNsfwPost")) Selfies::Kept(a_shot.session, {}, {}, {});   // kept, not shown around
                else if (a_shot.session) Selfies::Kept(a_shot.session, file, text, a_shot.subject);
                if (a_shot.selfie || a_shot.photo) {   // 2.1.4: SkyrimNet events: a selfie or a photo they took and kept
                    std::string what = a_shot.photo ? a_shot.name + " took a photo" + (a_shot.subject.empty() ? std::string{} : " of " + a_shot.subject) + " with their resonator"
                                                    : a_shot.name + " took a selfie with their resonator" + (a_shot.with.empty() ? std::string{} : " with " + a_shot.with);
                    if (!a_shot.place.empty()) what += " at " + a_shot.place;
                    if (!text.empty()) what += " (it shows " + Util::Utf8Prefix(text, 180) + ")";
                    OcEvents::Note(a_shot.fid, "picture", what);
                }
            });
        if (!queued) {
            --g_describing;
            std::error_code ec;
            Pictures::Remove(file);
            if (a_shot.session) Selfies::Kept(a_shot.session, {}, {}, {});
        }
    }

    // Game thread: the camera to a_eye looking along a_fwd for the frames drawn, then the picture to Keep.
    // a_atLens: what goes out of the picture (the device), or into it (an arm), as the first frame from there is drawn.
    bool StartHop(const Shot& a_shot, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_fwd, std::function<void()> a_atLens = nullptr)
    {
        auto* ui = RE::UI::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!ui || !player || !camera || !Screen::Hook()) return false;
        HookCamera();
        g_eye = a_eye;
        g_fwd = a_fwd;
        g_shot = a_shot;
        g_hopSeat = g_prep.on && g_prep.shot.serial == a_shot.serial && !a_shot.plate ? g_at : &g_seats.back();
        const bool hold = Flag("wcEyesHold", true);
        if (!Screen::BeginHop(hold, [a_shot](std::vector<std::uint8_t> a_rgba, int a_w, int a_h, std::string a_error) {
                const bool ok = a_error.empty() && !a_rgba.empty();
                Util::RunOnGameThread([ok]() { Restore(ok); });
                if (a_shot.plate) {   // 2.1.0: a short's background, for Shorts.cpp alone
                    if (ok) g_cameraDrift = 0;
                    a_shot.plate(ok ? std::move(a_rgba) : std::vector<std::uint8_t>{}, ok ? a_w : 0, ok ? a_h : 0);
                    return;
                }
                if (!ok) {
                    logger::info("{}: {}'s picture failed: {}", a_shot.selfie ? "Selfies" : "Eye pictures", a_shot.name, a_error);
                    return;
                }
                g_cameraDrift = 0;
                if (a_shot.session) Selfies::Expect(a_shot.session);   // its description is on its way (before Keep can report it)
                Keep(std::move(a_rgba), a_w, a_h, a_shot);
            }, a_shot.plate ? 3 : 0)) {   // 2.1.8: a short's background is softened anyway: three frames, not a third of a second of them
            return false;
        }
        const bool quick = Screen::Quick();   // 2.6.1: your own frame is drawn once more before the camera goes: nothing leaves it yet
        // 2.1.6: the HUD and every page stay on: the picture is the frame from before they are drawn (Snap.cpp)
        const bool hud = Screen::HudStays();
        g_menusShown = ui->IsShowingMenus() && !hud;
        if (g_menusShown) ui->ShowMenus(false);
        if (!quick && Flag("wcHoldExposure", true)) FreezeAdaptation(true);   // (a quick one's effects never see the lens's light)
        g_atLens = [fid = a_shot.fid, hide = !a_shot.selfie, you = !a_shot.plate, more = std::move(a_atLens)]() {
        if (more) more();
        auto* me = RE::PlayerCharacter::GetSingleton();
        auto* mine = RE::PlayerCamera::GetSingleton();
        if (me && mine && mine->IsInFirstPerson()) {
            if (auto* fp = me->Get3D(true); fp && !fp->GetAppCulled()) {
                fp->SetAppCulled(true);
                g_firstPerson = fp;
            }
            if (you) g_you.On();   // 2.6.1; 2.7.2: whoever's picture it is, where you stand in view
        }
        // A photo or an eye picture is taken from their device or their eyes, looking away from them: their own body is
        // hidden for those frames. 1.17.0 left it, and the hands round the device sat right in front of the lens, lit
        // white by the device's light: a bright blur at the bottom of each photo.
        if (hide && fid) {
            if (auto* taker = RE::TESForm::LookupByID<RE::Actor>(fid); taker && taker->Is3DLoaded()) {
                if (auto* body = taker->Get3D(false); body && !body->GetAppCulled()) {
                    body->SetAppCulled(true);
                    g_taker.reset(body);
                }
            }
        }
        };
        if (!quick) std::exchange(g_atLens, nullptr)();
        if (!hud) UIState::HideForSnap(true);
        Pictures::Hold(Pictures::kHoldEyes, true);
        g_hopStarted = std::chrono::steady_clock::now();   // the wall's: a menu that stops the frames ends the hop too
        g_visualsBack = false;
        g_hopOn = true;
        Probe::Start(std::format("{} {}: the camera moves to their {} for the picture", a_shot.name, a_shot.plate ? "films a short (its background)" : a_shot.photo ? "takes a photo" : a_shot.selfie ? "takes a selfie" : "takes an eye picture",
            a_shot.selfie || a_shot.photo || a_shot.plate ? "lens" : "eyes"));
        return true;
    }

    // ---- 2.5.0: the hidden camera -------------------------------------------------------------------------------------
    // The world is drawn once more after your own frame, from the NPC's lens, copied out, and your frame put back before
    // anything is seen of it (Screen::Hidden in Snap.cpp). Your camera never moves and nothing stands still, so several of
    // them can take pictures at once, and your menus and the chatbox are no hindrance: they are drawn later.
    //  - Off where the call it needs is not found (hcOn, Screen::HiddenHere), after three failures in a row (then the way
    //    it was, for the session), and after a crash: a marker file stands while each of a session's first pictures is on
    //    its way, and one found at the start means the game went down in one. Then it switches itself off and says so.
    //  - Waits while the game runs below hcFps.
    std::atomic<int> g_hiddenFails{ 0 };
    bool g_crashTell = false;   // to be told once in the game
    int g_hiddenTold = 0;
    float g_fps = 60.0f;
    bool g_slow = false;
    Clock::time_point g_slowSince{};
    std::filesystem::path HiddenMarker()
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"hidden_camera.running";
    }
    void Mark(bool a_on)
    {
        static bool s_there = false;
        std::error_code ec;
        if (a_on && !s_there && Screen::HiddenCost().first < 15) {
            std::ofstream(HiddenMarker(), std::ios::trunc) << "Oculory's hidden camera is drawing. Found at the start, the game went down in it.\n";
            s_there = true;
        } else if (!a_on && s_there) {
            std::filesystem::remove(HiddenMarker(), ec);
            s_there = false;
        }
    }
    // 2.6.0: a renderer may give the second view no light (Snap.cpp's Slots): such a picture is never used. Two in a row before
    // one came out well: the next way to begin the view; none left: the way it was before 2.5.0, until the next version or
    // until the camera is switched on again.
    std::atomic<bool> g_hiddenUnlit{ false };
    int g_unlit = 0, g_waysTried = 0;
    bool g_litOnce = false;
    void Unlit()   // game thread
    {
        if (g_litOnce || ++g_unlit < 2) return;   // (once it has worked, a black picture is a dark place)
        g_unlit = 0;
        if (++g_waysTried < Screen::kWays) {
            Screen::SetWay((Screen::Way() + 1) % Screen::kWays);
            logger::warn("Hidden camera: its view comes out without light with this renderer: trying way {}", Screen::Way());
            return;
        }
        g_hiddenUnlit = true;
        Config::Set("hcUnlit", PLUGIN_VERSION);
        logger::warn("Hidden camera: none of its ways gives a lit view with this renderer; pictures are taken the old way (Pictures > Camera > The second camera's test shows and saves what each gives)");
    }
    // Your upscaler's or Community Shaders' effects run once a frame: a second time they give your own view back.
    bool OnceAFrame() { return GetModuleHandleW(L"CommunityShaders.dll") || GetModuleHandleW(L"SkyrimUpscaler.dll"); }
    bool HiddenOn() { return Flag("hcOn", true) && g_hiddenFails.load() < 3 && !g_hiddenUnlit.load() && Screen::HiddenHere(); }
    // Every frame: how fast the game runs (not while it is paused).
    void PaceFrame()
    {
        static auto s_last = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - s_last).count();
        s_last = now;
        auto* ui = RE::UI::GetSingleton();
        if (dt <= 0.0f || dt > 0.5f || (ui && ui->GameIsPaused())) return;
        g_fps += (1.0f / dt - g_fps) * std::min(1.0f, dt * 1.5f);   // about the last second
        const float least = static_cast<float>(Num("hcFps", 30, 0, 60));
        const auto at = Clock::now();
        if (least < 20.0f || g_fps >= least + (g_slow ? 3.0f : 0.0f)) {
            if (g_slow && at - g_slowSince > 3s) g_slow = false;
        } else {
            g_slowSince = at;
            if (!g_slow) logger::debug("Hidden camera: the game runs at {:.0f} frames a second, below {:.0f}: pictures wait", g_fps, least);
            g_slow = true;
        }
    }
    void HiddenDone(std::uint32_t a_serial, bool a_ok, const std::string& a_why)   // game thread
    {
        Mark(false);
        const bool unlit = !a_ok && a_why.starts_with(Screen::kUnlit);
        if (unlit) Unlit();
        if (a_ok) {
            if (!g_litOnce && Num("hcWay", 0, 0, Screen::kWays - 1) != Screen::Way()) Config::Set("hcWay", Screen::Way());
            g_litOnce = true, g_unlit = 0;
        }
        if (a_ok || unlit) g_hiddenFails = 0;
        else if (++g_hiddenFails >= 3) logger::warn("Hidden camera: three failures in a row ({}); pictures are taken the old way until the game is started again", a_why);
        for (auto& st : g_seats) {
            if (!st.prep.on || st.prep.shot.serial != a_serial || !st.prep.taking) continue;
            const Sit sit(st);
            g_prep.taking = 0;
            if (a_ok) Taken(g_prep.shot);
            else EndPrep(false, "the picture was not drawn");
            return;
        }
    }
    // Game thread: a_shot by the hidden camera; its number, 0 when it cannot be now. a_arm: a selfie with the arm out and no
    // device in it: the arm is set for that view alone.
    std::uint32_t StartHidden(const Shot& a_shot, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_fwd, std::optional<Poses::SnapPlan> a_arm = std::nullopt)
    {
        HookCamera();
        const bool post = Config::Get("hcFinish") == json("game") && !OnceAFrame();
        const bool hide = !a_shot.selfie;
        auto place = std::make_shared<SecondPlace>();
        const auto fid = a_shot.fid;
        const auto n = Screen::Hidden(post,
            [place, a_eye, a_fwd, post, hide, fid, a_arm, tall = a_shot.tall, up = a_shot.up, you = !a_shot.plate]() {
                auto* who = fid ? RE::TESForm::LookupByID<RE::Actor>(fid) : nullptr;
                if (fid && (!who || !who->Is3DLoaded())) return false;
                Mark(true);
                if (who) {
                    if (a_arm) Poses::ApplySnap(who, *a_arm);
                    Slate::Show(who, false);
                    Poses::HideProps(who, true);
                }
                return place->To(a_eye, a_fwd, hide ? who : nullptr, post, tall, up, you);
            },
            [place, fid]() {
                place->Back();
                if (auto* who = fid ? RE::TESForm::LookupByID<RE::Actor>(fid) : nullptr; who && who->Is3DLoaded()) {
                    Slate::Show(who, true);
                    Poses::HideProps(who, !Slate::Device().starts_with("phone") && Slate::Holds(who));
                }
            },
            [a_shot](std::vector<std::uint8_t> a_rgba, int a_w, int a_h, std::string a_error) {
                const bool ok = a_error.empty() && !a_rgba.empty();
                Util::RunOnGameThread([ok, serial = a_shot.serial, a_error]() { HiddenDone(serial, ok, a_error); });
                if (a_shot.plate) {
                    a_shot.plate(ok ? std::move(a_rgba) : std::vector<std::uint8_t>{}, ok ? a_w : 0, ok ? a_h : 0);
                    return;
                }
                if (!ok) {
                    logger::info("{}: {}'s picture failed (hidden camera): {}", a_shot.selfie ? "Selfies" : "Eye pictures", a_shot.name, a_error);
                    return;
                }
                if (a_shot.session) Selfies::Expect(a_shot.session);
                Keep(std::move(a_rgba), a_w, a_h, a_shot);
            });
        if (n && g_hiddenTold++ == 0) logger::info("Hidden camera: in use ({}; up to {} at once, {} units away, waiting below {} frames a second)",
            post ? "the game's own effects" : "Oculory's own finish", Num("hcPictures", 3, 1, 10), Num("hcRange", 2100, 500, 5000), Num("hcFps", 30, 0, 60));
        return n;
    }

    // Game thread: a pose struck for a picture is taken back (the pose, the face, the slate, clothes).
    void EndPrep(bool a_ok, const char* a_why)
    {
        if (!g_prep.on) return;
        g_prep.on = false;
        const auto session = g_prep.shot.session;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_prep.fid);
        if (actor && actor->Is3DLoaded()) {
            if (g_prep.useAngle) {
                Poses::ClearArmAngle(actor);
                Poses::ReleaseArm(actor);
            }
            Slate::Release(actor);
            if (g_prep.ena) Poses::Stop(actor);
            if (g_prep.shot.selfie && !g_prep.shot.face.empty()) Poses::ClearFace(actor);
        }
        Slate::Still(actor, false);
        if (g_prep.scene) Scenes::Keep(actor, 0);   // 2.6.3
        HoldPhantasm(Seated() > 0);
        if (session) Selfies::ShotDone(session, a_ok, a_why ? a_why : "");
    }

    // The lens of a selfie: at the phone in EnaPoser's pose, else at arm's length in front of the face, a little above
    // and to the right.
    RE::NiPoint3 SelfieLens(RE::Actor* a_actor, bool a_ena)
    {
        const auto head = HeadOf(a_actor);
        if (a_ena) {   // the slate in place of EnaPoser's phone, else the phone itself
            auto c = Slate::Where(a_actor);
            if (!c) c = Poses::PropCenter(a_actor);
            if (c && c->GetDistance(head) > 15.0f && c->GetDistance(head) < 90.0f) return *c + Unit(head - *c) * 2.0f;
        }
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f }, up{ 0.0f, 0.0f, 1.0f };
        const auto right = Unit(Cross(fwd, up));
        return head + fwd * 44.0f + right * 9.0f + up * 11.0f;
    }
    // 2.0.9: the way a head faces, from its bone, whatever the body does (a scene may lie them down): the head bone's own
    // axis that points ahead, measured once on the player standing (skeletons share their bones' axes), turned with any
    // head, and kept square to the neck. Nothing measured yet: the way they face.
    RE::NiPoint3 g_headAhead{};
    bool g_headAheadSet = false;
    RE::NiPoint3 FaceAhead(RE::Actor* a_actor)
    {
        const float yaw = a_actor ? a_actor->GetAngleZ() : 0.0f;
        const RE::NiPoint3 flat{ std::sin(yaw), std::cos(yaw), 0.0f };
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        auto* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
        auto* neck = root ? root->GetObjectByName("NPC Neck [Neck]") : nullptr;
        if (!head || !neck) return flat;
        if (!g_headAheadSet) {
            auto* pc = RE::PlayerCharacter::GetSingleton();
            auto* pr = pc ? pc->Get3D(false) : nullptr;
            auto* ph = pr ? pr->GetObjectByName("NPC Head [Head]") : nullptr;
            const auto* st = pc ? pc->AsActorState() : nullptr;
            bool driven = false;
            if (ph && st && st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal && !pc->IsOnMount() && !st->IsSwimming() &&
                !(pc->GetGraphVariableBool("bAnimationDriven", driven) && driven)) {
                const float py = pc->GetAngleZ();
                g_headAhead = Unit(ph->world.rotate.Transpose() * RE::NiPoint3{ std::sin(py), std::cos(py), 0.0f });
                g_headAheadSet = true;
                logger::info("Selfies: a head's ahead measured on the player ({:.2f}, {:.2f}, {:.2f} in the head bone's axes)", g_headAhead.x, g_headAhead.y, g_headAhead.z);
            } else {
                return flat;
            }
        }
        const auto up = Unit(head->world.translate - neck->world.translate);
        auto ahead = head->world.rotate * g_headAhead;
        ahead = ahead - up * Dot(ahead, up);
        return Dot(ahead, ahead) < 0.04f ? flat : Unit(ahead);   // looking straight up or down: the way they face
    }
    // 2.6.3: a scene's selfie as the device in their hand sees it: a phone's wide front camera, just clear of the fingers round
    // it, upright to their face however they lie; the face in the upper middle, and whoever is with them drawn into it.
    void SceneView(RE::Actor* a_actor, RE::Actor* a_with, Shot& a_shot, RE::NiPoint3& a_eye, RE::NiPoint3& a_fwd)
    {
        constexpr float kWide = 0.7f;   // half its height: 70 degrees from top to bottom, as a phone's front camera held upright
        RE::NiPoint3 head, ahead, up, right;
        Eyes::Face(a_actor, head, ahead, up, right);
        auto* root = a_actor->Get3D(false);
        const float s = root ? std::clamp(root->world.scale, 0.3f, 3.0f) : 1.0f;
        const auto face = head + (ahead * 4.0f + up * 3.0f) * s;
        auto at = Slate::Where(a_actor);
        if (!at || at->GetDistance(face) > 90.0f * s || at->GetDistance(face) < 8.0f * s) at = head + (ahead * 36.0f + up * 8.0f) * s;
        const auto to = Unit(face - *at);
        a_eye = *at + to * (4.5f * s);
        const float tall = a_eye.GetDistance(face) * kWide, wide = tall * 0.8f;   // half the picture where the face is
        auto aim = face - up * (tall * 0.2f);
        if (a_with && a_with->Is3DLoaded()) {
            const auto off = HeadOf(a_with) - face;
            const auto across = off - to * Dot(off, to);
            const float apart = across.Length();
            if (apart > 1.0f && apart < 90.0f * s && Dot(HeadOf(a_with) - a_eye, to) > 8.0f * s) aim = aim + across / apart * std::min(apart * 0.5f, wide * 0.38f);
        }
        a_fwd = Unit(aim - a_eye);
        a_shot.tall = kWide;
        a_shot.up = up;
    }

    // 2.0.5: the hands: wrists, finger tips and the middle of each forearm (a hand in front of the face spoils a selfie).
    std::vector<RE::NiPoint3> HandPoints(RE::Actor* a_actor)
    {
        std::vector<RE::NiPoint3> out;
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return out;
        for (const char* side : { "L", "R" }) {
            const auto at = [&](const std::string& a_name) -> std::optional<RE::NiPoint3> {
                if (auto* o = root->GetObjectByName(a_name.c_str())) return o->world.translate;
                return std::nullopt;
            };
            const auto hand = at(std::format("NPC {} Hand [{}Hnd]", side, side));
            const auto fore = at(std::format("NPC {} Forearm [{}Lar]", side, side));
            if (hand) out.push_back(*hand);
            if (hand && fore) out.push_back((*hand + *fore) * 0.5f);
            for (int f = 0; f <= 4; ++f) {   // thumb to little finger, their tips
                if (const auto tip = at(std::format("NPC {} Finger{}2 [{}F{}2]", side, f, side, f))) out.push_back(*tip);
            }
        }
        return out;
    }
    // How far (game units) the worst of a_pts reaches into the cone from the lens to the face; 0 when none is in the way.
    // The hand holding the device (at the lens) and a hand beside or behind the face do not count.
    float Blocks(const RE::NiPoint3& a_lens, const RE::NiPoint3& a_head, const std::vector<RE::NiPoint3>& a_pts)
    {
        const auto toHead = a_head - a_lens;
        const float d = toHead.Length() - 6.0f;   // the face, in front of the head's bone
        if (d < 12.0f) return 0.0f;
        const auto dir = Unit(toHead);
        float worst = 0.0f;
        for (const auto& p : a_pts) {
            const auto v = p - a_lens;
            const float t = Dot(v, dir);
            if (t < 6.0f || t > d - 2.0f) continue;
            const float r = (v - dir * t).Length();
            worst = std::max(worst, 7.0f * t / d + 3.5f - r);   // the face's half width at that depth, and a hand's
        }
        return worst;
    }

    // The camera's vertical half-angle as a tangent (from its frustum), for framing; 0.45 if it cannot be read.
    float HalfTanV()
    {
        if (auto* cam = RE::Main::WorldRootCamera()) {
            const auto& f = cam->GetRuntimeData2().viewFrustum;
            const float tv = (f.fTop - f.fBottom) * 0.5f;
            if (tv > 0.01f && tv < kTallLeast) return kTallUsual;   // 2.6.3: what the picture will have (LensView)
            if (tv > 0.15f && tv < 2.0f) return tv;
        }
        return 0.45f;
    }

    // Where a selfie is taken from and looks to. A posed one (1.16.0) from in front, as far as its kind of pose needs to
    // fit in the picture (the upper body for V-signs and hearts, all of them standing, kneeling or sitting), from the
    // camera's own angle; with someone beside them, far enough for both (1.15.0 cut them off at the edges); with the sky
    // behind them (g_prep.tilt), from lower down, looking up.
    void SelfieFrame(RE::Actor* a_actor, RE::NiPoint3& a_eye, RE::NiPoint3& a_fwd)
    {
        const auto head = HeadOf(a_actor);
        const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
        const float tv = HalfTanV(), th = tv * 0.8f;   // the picture is the screen's middle, 4:5
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f };
        RE::NiPoint3 lens, look = head;
        if (g_prep.posed) {
            float cover = 26.0f, drop = 4.0f;   // half the height to fit; how far below the head its middle is
            switch (g_prep.posed) {
            case 's': cover = 74.0f, drop = 50.0f; break;
            case 'k': cover = 52.0f, drop = 30.0f; break;
            case 'g': cover = 46.0f, drop = 26.0f; break;
            default: break;
            }
            look = head - up * drop;
            const float d = std::clamp(cover / (tv * 0.9f), 45.0f, 280.0f);
            lens = look + ahead * d + up * (g_prep.posed == 'u' ? 6.0f : 12.0f);
        } else {
            lens = SelfieLens(a_actor, g_prep.ena);
        }
        if (auto* with = g_prep.with ? RE::TESForm::LookupByID<RE::Actor>(g_prep.with) : nullptr; with && with->Is3DLoaded()) {
            const auto other = HeadOf(with);
            const float apart = std::hypot(other.x - head.x, other.y - head.y);
            if (apart < 300.0f) {
                look = (head + other) * 0.5f;
                auto away = lens - head;
                away.z = 0.0f;
                if (away.Length() < 1.0f) away = ahead;
                const float d = std::clamp((apart * 0.5f + 30.0f) / (th * 0.85f), 60.0f, 340.0f);
                lens = look + Unit(away) * d + up * 6.0f;
            }
        }
        if (g_prep.tilt > 0.0f) {
            lens.z -= g_prep.tilt;
            look.z += g_prep.tilt * 0.6f;
        }
        // 2.0.5: a hand between the lens and the face (EnaPoser's Ena_ObjPose_59: "face obscured by gloved hand" in all
        // three of its pictures): the lens goes round the face, away from it, 20 or 40 degrees, else a little from above.
        // With nothing clear, the shot (Frame) plays another phone selfie instead.
        g_prep.orbit = 0;
        g_prep.blocked = false;
        g_prep.blockedBy = 0.0f;
        if (!g_prep.with) {
            const auto pts = HandPoints(a_actor);
            float worst = Blocks(lens, head, pts);
            if (worst > 0.0f) {
                auto best = lens;
                int bestDeg = 0;
                const auto v = lens - look;
                for (const int deg : { 20, -20, 40, -40, 90 }) {
                    RE::NiPoint3 cand;
                    if (deg == 90) {
                        const float len = v.Length();
                        cand = look + Unit(v + up * (len * 0.27f)) * len;
                    } else {
                        const float r = static_cast<float>(deg) * 0.0174533f;
                        cand = look + RE::NiPoint3{ v.x * std::cos(r) - v.y * std::sin(r), v.x * std::sin(r) + v.y * std::cos(r), v.z };
                    }
                    const float b = Blocks(cand, head, pts);
                    if (b < worst) {
                        worst = b;
                        best = cand;
                        bestDeg = deg;
                    }
                    if (worst <= 0.0f) break;
                }
                lens = best;
                g_prep.orbit = bestDeg;
            }
            g_prep.blocked = worst > 0.0f;
            g_prep.blockedBy = worst;
        }
        a_eye = lens;
        a_fwd = Unit(look - lens);
    }

    // Hands-free poses off (2.0.0): the pose has settled; a free hand takes the device, else the pose gives way to one of
    // EnaPoser's held selfie poses (or an arm out with no device). What the pose left free is kept, so it is measured once.
    // One of EnaPoser's phone selfies (the device held up at arm's length), the slate in place of its phone. 2.0.4.
    bool PlayHeld(RE::Actor* a_actor, Clock::time_point a_now)
    {
        auto held = Poses::EnaPoses(Poses::Use::Selfie);
        if (held.empty()) return false;
        {   // 2.0.5: not the one just in the way, nor one that keeps getting in the way, while others are clear
            auto clear = held;
            std::erase_if(clear, [](const std::string& p) {
                if (p == g_prep.notPose) return true;
                const auto it = g_heldScore.find(p);
                return it != g_heldScore.end() && it->second.second >= 2 && it->second.second > it->second.first;
            });
            if (!clear.empty()) held = std::move(clear);
        }
        static std::mt19937 rng{ std::random_device{}() };
        const auto pose = held[std::uniform_int_distribution<std::size_t>(0, held.size() - 1)(rng)];
        if (!Poses::Play(a_actor, pose)) return false;
        g_prep.ena = true;
        g_prep.shot.pose = pose;
        g_prep.shot.style = "held";
        g_prep.shot.device = true;
        g_prep.shot.gesture.clear();   // the pose's own hands
        Slate::Swap(a_actor);
        if (Flag("wcDeviceLight", true) && (Slate::Dark(a_actor) || g_prep.shot.lightFix > 0)) {
            g_prep.shot.light = true;
            Slate::Light(a_actor, true, false, g_prep.shot.lightFix);
            g_prep.shot.lightMiss = Slate::LightMiss(a_actor);
        }
        g_prep.shootAt = a_now + std::max<Clock::duration>(1700ms, std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(
            Slate::FrameSeconds(g_prep.with ? 2 : 1, g_prep.shot.light))));
        Activity::Note(g_prep.shot.name, "plays EnaPoser's phone selfie " + pose + " instead (the device held up)");
        return true;
    }

    // Hands-free poses off (2.0.0): the pose has settled; a free hand takes the device, else the pose gives way to one of
    // EnaPoser's held selfie poses. What the pose left free is kept, so it is measured once. 2.0.4: never a selfie
    // without the device while hands-free poses are off: the held pose is tried again for a second and a half, and if
    // none will play, this selfie is given up (2.0.3 took it with an arm out and no device).
    void HandCheck(RE::Actor* a_actor, Clock::time_point a_now)
    {
        g_prep.handCheck = false;
        const char hand = Poses::FreeHand(a_actor);
        Poses::NoteHands(g_prep.shot.pose, hand);
        if (hand) {
            g_prep.grip = hand;
            g_prep.shot.style = "held";
            g_prep.shot.device = true;
            Slate::Hover(a_actor);
            Slate::Grip(a_actor, hand);
            if (Flag("wcDeviceLight", true) && (Slate::Dark(a_actor) || g_prep.shot.lightFix > 0)) {
                g_prep.shot.light = true;
                Slate::Light(a_actor, true, false, g_prep.shot.lightFix);
                g_prep.shot.lightMiss = Slate::LightMiss(a_actor);
            }
            g_prep.shootAt = std::max(g_prep.shootAt, a_now + 900ms);
            logger::debug("Selfies: {} holds the device in the {} hand ({})", g_prep.shot.name, hand == 'l' ? "left" : "right", g_prep.shot.pose);
            Activity::Note(g_prep.shot.name, std::format("the device goes into the {} hand ({})", hand == 'l' ? "left" : "right", g_prep.shot.pose));
            return;
        }
        logger::debug("Selfies: {}'s pose {} keeps both hands busy; a held selfie instead", g_prep.shot.name, g_prep.shot.pose);
        Activity::Note(g_prep.shot.name, "the pose " + g_prep.shot.pose + " keeps both hands busy (remembered: it is not picked again while hands-free poses are off)");
        Poses::Stop(a_actor);
        g_prep.posed = 0;
        g_prep.ena = false;
        if (PlayHeld(a_actor, a_now)) return;
        g_prep.heldRetry = true;
        g_prep.heldNext = a_now + 250ms;
        g_prep.heldUntil = a_now + 1500ms;
        g_prep.shootAt = g_prep.heldUntil + 2s;
    }
    // The held pose would not play at once: again, or (in time) the selfie without it.
    bool HeldRetry(RE::Actor* a_actor, Clock::time_point a_now)   // false: the shot is given up
    {
        if (a_now < g_prep.heldNext) return true;
        if (PlayHeld(a_actor, a_now)) {
            g_prep.heldRetry = false;
            return true;
        }
        if (a_now < g_prep.heldUntil) {
            g_prep.heldNext = a_now + 250ms;
            return true;
        }
        g_prep.heldRetry = false;
        if (!Flag("wcHandsFreePoses", false) && !Poses::EnaPoses(Poses::Use::Selfie).empty()) {
            logger::info("Selfies: {}'s selfie is given up: no pose would hold the device", g_prep.shot.name);
            Activity::Note(g_prep.shot.name, "gave the selfie up: EnaPoser's phone selfie would not play, and hands-free poses are off");
            return false;
        }
        g_prep.ena = false;   // the arm out, no device (hands-free poses on, or no phone selfies)
        g_prep.shot.pose.clear();
        g_prep.shot.style = "snapped";
        g_prep.shot.device = false;
        g_prep.shootAt = a_now + 800ms;
        Activity::Note(g_prep.shot.name, "takes it with the arm out, no device (no phone selfie pose)");
        return true;
    }

    // Game thread, every frame while a pose is struck: the head to the lens, and the shot when the pose has settled.
    void PrepSeat();
    void PrepFrame()
    {
        for (auto& st : g_seats) {
            if (!st.prep.on && !st.lead.on) continue;
            const Sit sit(st);
            PrepSeat();
        }
    }
    void PrepSeat()
    {
        if (g_lead.on) {   // 2.0.9: the device out before the pose
            if (!g_hopOn.load()) LeadFrame();
            return;
        }
        if (!g_prep.on || g_hopOn.load()) return;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_prep.fid);
        const auto now = Clock::now();
        if (g_prep.taking) {   // 2.5.0: the hidden camera has it
            if (now - g_prep.takingAt > 3s && Screen::HiddenCancel(g_prep.taking)) HiddenDone(g_prep.shot.serial, false, "no frame drew it");
            else if (now - g_prep.takingAt > 12s) HiddenDone(g_prep.shot.serial, false, "its pixels never came");
            return;
        }
        if (g_prep.review) {   // the shot is taken: they look at the photo on their device, then the pose ends
            if (!actor || !actor->Is3DLoaded() || actor->IsDead() || actor->IsInCombat() || now >= g_prep.reviewUntil) {
                if (actor && actor->IsInCombat()) Sandbox::NoteStop(actor, g_prep.photo ? "looking at the photo they had just taken" : "posting the selfie they had just taken", "they are in a fight");   // 2.1.7
                EndPrep(true);
            } else if (g_prep.scene && now - g_prep.takenAt < 1300ms) {   // 2.6.3: held out a moment longer, as one does
                if (const auto at = Slate::Where(actor)) HeadToLens(g_prep.fid, *at);
            } else {
                if (g_prep.after && !g_prep.afterOn) {   // 2.0.9: the pose down, the device at the chest, and they tap away at it
                    g_prep.afterOn = true;
                    const char hand = g_prep.grip ? g_prep.grip : 'r';
                    if (!g_prep.scene) {
                        if (g_prep.ena) {
                            Poses::Stop(actor);
                            g_prep.ena = false;
                        }
                        g_prep.posed = 0;
                        Slate::Release(actor);   // the pose's device (or its prop) goes, and theirs is in the hand
                        if (Slate::InHand(actor, hand)) g_prep.grip = Poses::HoldArm(actor, Poses::ArmUse::Read, hand);
                    } else {
                        g_prep.sceneReview = true;
                        Poses::HoldArm(actor, Poses::ArmUse::Read, g_prep.grip);
                    }
                    if (!g_prep.shot.face.empty()) Poses::ClearFace(actor);
                    Slate::Tap(actor, 2);
                    if (Seated() <= 1) Pictures::Hold(Pictures::kHoldEyes, false);   // nothing more to draw
                    Activity::Note(g_prep.shot.name, std::format("taps away at the {} for {:.0f} s (to post it), then puts the {} away", KindOf(g_prep.shot),
                        std::chrono::duration<float>(g_prep.reviewUntil - now).count(), Slate::Device()));
                }
                if (g_prep.posed && !g_prep.afterOn) {   // the hovering device comes in close, its screen to their face, while they look
                    const auto head = HeadOf(actor);
                    const float yaw = actor->GetAngleZ();
                    const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f };
                    Slate::HoverAt(actor, head + ahead * 34.0f - RE::NiPoint3{ 0.0f, 0.0f, 9.0f }, head);
                }
                if (g_prep.scene && !g_prep.sceneReview) {   // 2.0.9: the device comes down to look at the picture
                    g_prep.sceneReview = true;
                    Poses::HoldArm(actor, Poses::ArmUse::Read, g_prep.grip);
                }
                if (const auto at = Slate::Where(actor)) HeadToLens(g_prep.fid, *at);
            }
            return;
        }
        const bool moved = actor && now - g_prep.started > 600ms && !g_prep.scene && actor->IsMoving();
        const auto patience = HiddenOn() ? 8s : 4s;   // 2.5.0: several wait their turn
        if (!actor || !actor->Is3DLoaded() || actor->IsDead() || actor->IsInCombat() || moved || now > g_prep.shootAt + patience) {
            const char* why = !actor || !actor->Is3DLoaded() ? "they are gone" :
                              moved ? "they moved" : now > g_prep.shootAt + patience ? "it was not taken in time" : "they were busy";
            logger::info("{}: {}'s picture is given up ({})", g_prep.shot.selfie ? "Selfies" : "Eye pictures", g_prep.shot.name, why);
            Activity::Note(g_prep.shot.name, std::format("gave the {} up ({})", KindOf(g_prep.shot), why));
            if (actor && actor->IsInCombat()) Sandbox::NoteStop(actor, g_prep.photo ? "taking a photo with their resonator" : "taking a selfie with their resonator", "they are in a fight");   // 2.1.7
            EndPrep(false, why);
            return;
        }
        RE::NiPoint3 lens, look;
        if (g_prep.photo) {   // 1.17.0: from the device, toward what it is of; they look at their screen
            // 2.8.4: keep aiming at the live subject so a slightly moving NPC stays centered in the shot
            if (g_prep.of) {
                if (auto* target = RE::TESForm::LookupByID<RE::Actor>(g_prep.of); target && target->Is3DLoaded() && !target->IsDead()) {
                    auto aim = HeadOf(target);
                    aim.z -= 16.0f;
                    g_prep.at = aim;
                }
            }
            const auto head = HeadOf(actor);
            const float yaw = actor->GetAngleZ();
            const RE::NiPoint3 ahead{ std::sin(yaw), std::cos(yaw), 0.0f };
            if (g_prep.posed == 'p') Slate::HoverAt(actor, head + ahead * 26.0f - RE::NiPoint3{ 0.0f, 0.0f, 9.0f }, head);
            auto c = Slate::Where(actor);
            if (!c) c = Poses::PropCenter(actor);
            lens = c && c->GetDistance(head) < 90.0f ? *c : head + ahead * 22.0f - RE::NiPoint3{ 0.0f, 0.0f, 6.0f };
            look = Unit(g_prep.at - lens);
            lens = lens + look * 4.0f;   // just in front of the device's back
            HeadToLens(g_prep.fid, c ? *c : lens);
        } else if (g_prep.shot.selfie) {
            if (g_prep.handCheck && now >= g_prep.handAt) HandCheck(actor, now);
            if (g_prep.heldRetry && !HeldRetry(actor, now)) {
                EndPrep(false, "no pose would hold the device");
                return;
            }
            if (g_prep.scene && !g_prep.leadDone) {   // 2.0.9: tapping at it first, the device at the chest
                if (now < g_prep.leadUntil) {
                    if (const auto at = Slate::Where(actor)) HeadToLens(g_prep.fid, *at);
                    return;
                }
                g_prep.leadDone = true;
                Slate::Tap(actor, 0);
                Poses::HoldArm(actor, Poses::ArmUse::Selfie, g_prep.grip);
                if (g_prep.useAngle) Poses::SetArmAngle(actor, g_prep.chosen.angle);
            }
            if (g_prep.useAngle) {
                if (const auto snap = Poses::GetArmSnapshot(actor)) {
                    lens = snap->devAt + snap->devNormal * (3.0f * snap->scale);
                    look = snap->devNormal;
                    g_prep.shot.up = snap->devUp;
                    g_prep.shot.tall = SelfieStudio::PicFullTanV();
                } else if (const auto dev = Poses::DeviceInHand(actor)) {
                    lens = dev->at + dev->normal * (3.0f * dev->scale);
                    look = dev->normal;
                    g_prep.shot.up = dev->up;
                    g_prep.shot.tall = SelfieStudio::PicFullTanV();
                } else {
                    const auto head = HeadOf(actor);
                    lens = head + RE::NiPoint3{ std::sin(actor->GetAngleZ()), std::cos(actor->GetAngleZ()), 0.0f } * 36.0f;
                    look = Unit(head - lens);
                }
                if (g_prep.ena) Poses::HideProps(actor, true);
            } else if (g_prep.scene) {   // 2.6.3
                auto* with = g_prep.with ? RE::TESForm::LookupByID<RE::Actor>(g_prep.with) : nullptr;
                SceneView(actor, with, g_prep.shot, lens, look);
            } else if (g_prep.grip) {   // in their hand (2.0.0): the device's front camera, a forearm or two from the face
                const auto head = HeadOf(actor);
                auto c = Slate::Where(actor);
                lens = c ? *c + Unit(head - *c) * 3.0f : head;
                look = Unit(head - lens);
                if (!c) lens = head + RE::NiPoint3{ std::sin(actor->GetAngleZ()), std::cos(actor->GetAngleZ()), 0.0f } * 50.0f;
            } else {
                SelfieFrame(actor, lens, look);
            }
            HeadToLens(g_prep.fid, lens);
            HeadToLens(g_prep.with, lens);
            if (g_prep.posed && !g_prep.handCheck && !g_prep.grip && !g_prep.useAngle) Slate::HoverAt(actor, lens, HeadOf(actor));   // the device hangs where the picture is taken from
        }
        if (!g_prep.solid && g_prep.ena) {   // EnaPoser's phone kept as the device: its screen opaque once it is there
            g_prep.solid = !Flag("wcPhoneScreen", true) || !Slate::Device().starts_with("phone") || Poses::SolidScreens(actor) > 0 || now - g_prep.started > 3s;
        }
        if (now < g_prep.shootAt || g_prep.heldRetry) return;
        if (g_prep.scene && !g_prep.useAngle && now < g_prep.shootAt + 2500ms && !Scenes::Settled(actor)) return;   // 2.6.3: the arm is still on its way out
        if (g_prep.useAngle && g_prep.shot.selfie) {
            if (const auto snap = Poses::GetArmSnapshot(actor)) {
                std::vector<RE::Actor*> others;
                if (g_prep.scene) {
                    for (const auto f : Scenes::With(actor)) {
                        if (auto* o = RE::TESForm::LookupByID<RE::Actor>(f); o && o->Is3DLoaded()) others.push_back(o);
                    }
                } else if (auto* w = g_prep.with ? RE::TESForm::LookupByID<RE::Actor>(g_prep.with) : nullptr; w && w->Is3DLoaded()) {
                    others.push_back(w);
                }
                const auto report = SelfieStudio::CheckActorAngle(actor, *snap, others);
                const float pen = report.Penalty();
                if (!g_prep.hasBest || pen < g_prep.bestPenalty) {
                    g_prep.hasBest = true;
                    g_prep.bestPenalty = pen;
                    g_prep.bestAngle = g_prep.chosen.angle;
                }
                if (!report.AllOk() && g_prep.triedAngles.size() < 3) {
                    if (const auto next = SelfieStudio::PickAngle(actor->GetFormID(), g_prep.triedAngles)) {
                        g_prep.triedAngles.push_back(next->index);
                        g_prep.chosen = *next;
                        g_prep.grip = next->angle.hand;
                        Slate::Grip(actor, g_prep.grip);
                        if (g_prep.scene) Scenes::Keep(actor, g_prep.grip);
                        Poses::HoldArm(actor, Poses::ArmUse::Selfie, g_prep.grip);
                        Poses::SetArmAngle(actor, next->angle);
                        g_prep.shootAt = now + 750ms;
                        logger::debug("Selfies: {} tries another saved angle '{}' (attempt {} of 3)", g_prep.shot.name, next->angle.title, g_prep.triedAngles.size());
                        return;
                    }
                }
                if (!report.AllOk() && g_prep.hasBest && !g_prep.restoredBest && pen > g_prep.bestPenalty + 1.0f) {
                    g_prep.restoredBest = true;
                    g_prep.chosen.angle = g_prep.bestAngle;
                    g_prep.grip = g_prep.bestAngle.hand;
                    Slate::Grip(actor, g_prep.grip);
                    if (g_prep.scene) Scenes::Keep(actor, g_prep.grip);
                    Poses::HoldArm(actor, Poses::ArmUse::Selfie, g_prep.grip);
                    Poses::SetArmAngle(actor, g_prep.bestAngle);
                    g_prep.shootAt = now + 750ms;
                    return;
                }
            }
            SelfieStudio::NoteUsed(actor->GetFormID(), g_prep.chosen.angle.title);
            g_prep.shot.angleTitle = g_prep.chosen.angle.title;
            g_prep.shot.angleTarget = g_prep.chosen.angle.target;
        }
        const bool hidden = HiddenOn();
        if (hidden && (g_slow || !Screen::HiddenFree())) return;   // 2.5.0: one a frame; the next one's turn comes
        if (!hidden && !Screen::QuickReady() && !Input::Overlay().empty()) {   // a menu, a window or another mod's page would be in the picture: a moment later
            g_prep.shootAt = now + 500ms;
            return;
        }
        if (g_prep.shot.selfie && g_prep.ena && !g_prep.grip && g_prep.shot.style == "held" && !g_prep.shot.pose.empty()) {
            // 2.2.0: a pose that shows the screen to others is no selfie: another phone selfie, as with a hand in the way
            const auto toFace = Slate::ScreenToFace(actor);
            const bool away = toFace && Poses::NoteScreen(g_prep.shot.pose, *toFace);
            if (away && !g_prep.reposed) g_prep.blocked = true;
            auto& score = g_heldScore[g_prep.shot.pose];
            (g_prep.blocked ? score.second : score.first) += 1;
            if (g_prep.blocked && !g_prep.reposed) {   // 2.0.5: a hand in front of the face from every angle: another phone selfie
                g_prep.reposed = true;
                g_prep.notPose = g_prep.shot.pose;
                logger::debug("Selfies: {}'s pose {} has a hand in front of the face from every angle; another phone selfie", g_prep.shot.name, g_prep.shot.pose);
                Activity::Note(g_prep.shot.name, away ? std::format("{} shows the screen to others, not to them: another phone selfie", g_prep.shot.pose) :
                    std::format("a hand is in front of the face in {} from every angle ({:.0f} cm in the way): another phone selfie", g_prep.shot.pose, g_prep.blockedBy * 1.428f));
                Poses::Stop(actor);
                g_prep.ena = false;
                if (!PlayHeld(actor, now)) {
                    g_prep.heldRetry = true;
                    g_prep.heldNext = now + 250ms;
                    g_prep.heldUntil = now + 1500ms;
                    g_prep.shootAt = g_prep.heldUntil + 2s;
                }
                return;
            }
            if (g_prep.orbit) {
                Activity::Note(g_prep.shot.name, g_prep.orbit == 90 ? std::format("a hand was in front of the face in {}: the lens went a little higher", g_prep.shot.pose) :
                    std::format("a hand was in front of the face in {}: the lens went {} degrees round the face", g_prep.shot.pose, std::abs(g_prep.orbit)));
            }
        }
        if (g_prep.photo && g_prep.ena && !g_prep.shot.pose.empty()) {   // 2.2.0: a photo's screen is for who takes it, too
            if (const auto to = Slate::ScreenToFace(actor)) Poses::NoteScreen(g_prep.shot.pose, *to);
        }
        // 2.8.4: final range & line-of-sight guard right before the shutter fires so a wall or a subject who walked
        // away during the lead-in/pose never produces a wasted reject.
        if (g_prep.photo && g_prep.of) {
            auto* target = RE::TESForm::LookupByID<RE::Actor>(g_prep.of);
            if (!target || !target->Is3DLoaded() || target->IsDead()) {
                logger::info("Selfies: {} cancels photo of {} (subject is gone)", g_prep.shot.name, g_prep.shot.subject);
                EndPrep(false, "subject is gone");
                return;
            }
            const float dist = target->GetPosition().GetDistance(actor->GetPosition());
            if (dist > 500.0f) {
                logger::info("Selfies: {} cancels photo of {} (subject moved {:.1f} m away)", g_prep.shot.name, g_prep.shot.subject, dist / 70.0f);
                EndPrep(false, "subject moved too far away");
                return;
            }
            bool losUnused = false;
            if (!actor->HasLineOfSight(target, losUnused)) {
                logger::info("Selfies: {} cancels photo of {} (no line of sight)", g_prep.shot.name, g_prep.shot.subject);
                EndPrep(false, "subject is out of sight");
                return;
            }
        }
        g_prep.shot.deviceSeen = Slate::Describe(actor);   // 2.0.4: before it is hidden for the picture
        Activity::Note(g_prep.shot.name, std::format("takes the {} ({}): device: {}", KindOf(g_prep.shot), g_prep.shot.pose.empty() ? std::string("no pose") : g_prep.shot.pose, g_prep.shot.deviceSeen));
        RE::NiPoint3 eye, fwd;
        std::optional<Poses::SnapPlan> arm;
        if (g_prep.photo) {
            eye = lens;   // the device is the camera: not in its own picture (`out` below)
            fwd = look;
            g_prep.shot.people = PeopleInView(actor, eye, fwd);
        } else if (g_prep.shot.selfie) {
            eye = lens;   // the slate is at the lens: out of the picture
            fwd = look;
            if (!g_prep.ena && !g_prep.scene && !g_prep.useAngle) {   // 2.0.9: a scene's selfie has its arm held already
                arm = { SelfieLens(actor, false), g_prep.shot.gesture };
            }
            g_prep.shot.people = PeopleInView(actor, eye, fwd);
        } else {   // EnaPoser's photo pose: from the slate held up, looking where they face
            const auto head = HeadOf(actor);
            auto c = Slate::Where(actor);
            if (!c) c = Poses::PropCenter(actor);
            const float yaw = actor->GetAngleZ();
            fwd = Unit(RE::NiPoint3{ std::sin(yaw), std::cos(yaw), -0.08f });
            eye = c && c->GetDistance(head) < 90.0f ? *c + fwd * 3.0f : head + Unit(RE::NiPoint3{ fwd.x, fwd.y, 0.0f }) * 18.0f;
            g_prep.shot.people = PeopleInView(actor, eye, fwd);
        }
        g_prep.shot.wearing = WearingOf(actor);   // as they are at the shot (something may have come off since the pose began)
        if (g_prep.shot.selfie) {
            g_prep.shot.off = Undress::What(actor);
            g_prep.shot.look = Undress::Look(actor);
        }
        if (g_prep.shot.selfie || g_prep.shot.photo) {   // 2.6.1
            const auto of = g_prep.with ? g_prep.with : g_prep.of;
            auto* with = of ? RE::TESForm::LookupByID<RE::Actor>(of) : nullptr;
            g_prep.shot.you = of == 0x14;
            g_prep.shot.fromScene = !g_prep.shot.scene.empty();
            g_prep.shot.bareSubjects.clear();
            const auto addBare = [&](RE::Actor* other) {
                if (!other || other == actor || other->IsDead() || other->IsChild() || !Eyes::Bare(other)) return;
                const std::string n = other->IsPlayerRef() ? Util::PlayerName() : (other->GetDisplayFullName() && *other->GetDisplayFullName() ? Util::GameText(other->GetDisplayFullName()) : std::string{});
                if (n.empty()) return;
                for (const auto& ex : g_prep.shot.bareSubjects) if (Util::Lower(ex) == Util::Lower(n)) return;
                g_prep.shot.bareSubjects.push_back(n);
            };
            addBare(with);
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                for (auto& handle : lists->highActorHandles) {
                    auto other = handle.get();
                    if (!other || other.get() == actor || Util::Gone(other.get()) || !other->Is3DLoaded() || other->IsDead()) continue;
                    const auto diff = HeadOf(other.get()) - eye;
                    const float dist = diff.Length();
                    if (dist < 10.0f || dist > 850.0f) continue;
                    if (Dot(diff / dist, fwd) < 0.35f) continue;
                    bool los = false;
                    if (!actor->HasLineOfSight(other.get(), los)) continue;
                    addBare(other.get());
                }
            }
            if (auto* pl = RE::PlayerCharacter::GetSingleton(); pl && pl != actor && pl->Is3DLoaded()) {
                const auto diff = HeadOf(pl) - eye;
                const float dist = diff.Length();
                if (dist >= 10.0f && dist <= 850.0f && Dot(diff / dist, fwd) >= 0.35f) {
                    bool los = false;
                    if (actor->HasLineOfSight(pl, los)) addBare(pl);
                }
            }
            g_prep.shot.bare = (g_prep.shot.selfie && !g_prep.shot.photo && Eyes::Bare(actor)) || (with && Eyes::Bare(with)) || !g_prep.shot.bareSubjects.empty();
            if ((g_prep.shot.bare || !g_prep.shot.off.empty() || !g_prep.shot.scene.empty()) && Scenes::ChildNear(actor)) {
                EndPrep(false, "a child is near");
                return;
            }
        }
        g_prep.shot.serial = ++g_serial;
        if (hidden) {
            g_prep.taking = StartHidden(g_prep.shot, eye, fwd, arm);
            g_prep.takingAt = now;
            if (!g_prep.taking) EndPrep(false, "the hidden camera could not be used");
            return;
        }
        const auto out = [fid = actor->GetFormID(), arm]() {   // 2.6.1: as the camera goes, not before: your own view still had a frame to come
            auto* who = RE::TESForm::LookupByID<RE::Actor>(fid);
            if (!who || !who->Is3DLoaded()) return;
            Slate::Show(who, false), Poses::HideProps(who, true);
            if (arm) g_snapFid = fid, g_snapPlan = *arm, g_snapOn = true;
        };
        if (!StartHop(g_prep.shot, eye, fwd, out)) {
            g_snapOn = false;
            EndPrep(false, "the camera could not hop");
        }
    }

    // Game thread: a pose struck for a picture: a selfie (a_order: its session, subject and company), or (a_selfie false)
    // an eye picture in EnaPoser's photo pose.
    bool BeginPrep(RE::Actor* a_actor, bool a_selfie, const Eyes::SelfieOrder* a_order = nullptr)
    {
        static std::mt19937 rng{ std::random_device{}() };
        const auto pick = [&](const std::vector<std::string>& a_list) {
            return a_list.empty() ? std::string{} : a_list[std::uniform_int_distribution<std::size_t>(0, a_list.size() - 1)(rng)];
        };
        Prep prep;
        prep.on = true;
        prep.fid = a_actor->GetFormID();
        prep.started = Clock::now();
        prep.shot.name = Util::GameText(a_actor->GetDisplayFullName());
        prep.shot.key = Util::Lower(prep.shot.name);
        prep.shot.place = PlaceOf(a_actor);
        prep.shot.when = WhenText();
        prep.shot.selfie = a_selfie;
        if (a_order) {
            prep.shot.session = a_order->session;
            prep.shot.subject = a_order->phrase;
            prep.shot.subjectKey = a_order->subjectKey;
            prep.shot.subjectKind = a_order->subjectKind;
            prep.with = a_order->with;
            prep.of = a_order->of;
            prep.tilt = a_order->tilt;
            prep.photo = a_order->photo;
            prep.at = a_order->at;
            prep.shot.photo = a_order->photo;
            prep.shot.why = a_order->why;
            prep.shot.canRetake = a_order->canRetake;
            prep.shot.lightFix = a_order->lightFix;
            if (auto* w = a_order->with ? RE::TESForm::LookupByID<RE::Actor>(a_order->with) : nullptr) {
                const char* n = w->IsPlayerRef() ? nullptr : w->GetDisplayFullName();
                prep.shot.with = w->IsPlayerRef() ? Util::PlayerName() : n ? Util::GameText(n) : std::string{};
            }
        }
        auto poses = Poses::EnaPoses(a_selfie ? Poses::Use::Selfie : Poses::Use::Photo);
        const bool kneel = a_selfie && a_order && a_order->kneel;
        if (kneel) {   // beside a big trophy: EnaPoser's kneeling selfie, when it is there
            if (auto k = Poses::EnaPoses(Poses::Use::Kneel); !k.empty()) poses = k;
        }
        const bool posesOn = a_selfie ? Flag("wcSelfiePoses", true) : Flag("wcEyesPoses", true);
        const bool handsFree = Flag("wcHandsFreePoses", false);   // 2.0.0: off = the device always in a hand
        const auto studioPick = (a_selfie && !prep.photo) ? SelfieStudio::PickAngle(a_actor->GetFormID()) : std::nullopt;
        // A selfie (1.16.0): now and then the device held up in one of EnaPoser's phone selfies, mostly one of the
        // hundreds of poses of the installed pose packs with the device hovering in front of them (both hands free).
        // 2.0.4: with hands-free poses off, always a phone selfie: a pack pose with the device put in a free hand never
        // looked like someone taking a selfie.
        const bool held = !a_selfie || kneel || Poses::PosingCount() == 0 || !handsFree ||
                          std::uniform_int_distribution<int>(0, 99)(rng) < std::clamp(static_cast<int>(Config::Get("wcSelfieHeldChance").is_number() ? Config::Get("wcSelfieHeldChance").get<int>() : 25), 0, 100);
        if (prep.photo) {   // 1.17.0: a photo: EnaPoser's photo pose (the slate held up), else the device hovering before them
            const auto photoPoses = Poses::EnaPoses(Poses::Use::Photo);
            if (posesOn && !photoPoses.empty()) {
                const auto pose = pick(photoPoses);
                if (Poses::Play(a_actor, pose)) {
                    prep.ena = true;
                    prep.shot.pose = pose;
                    Slate::Swap(a_actor);
                }
            }
            if (!prep.ena && Slate::Hover(a_actor)) prep.posed = 'p';
            prep.shot.style = "photo";
        } else if (studioPick) {
            // Unrestricted Selfie Studio angle profile: applies to every selfie (dressed, undressed, group, kneeling, posed).
            if (posesOn && kneel) {
                if (const auto kPoses = Poses::EnaPoses(Poses::Use::Kneel); !kPoses.empty()) {
                    const auto pose = pick(kPoses);
                    if (Poses::Play(a_actor, pose)) {
                        prep.ena = true;
                        prep.shot.pose = pose;
                        Poses::HideProps(a_actor, true);
                    }
                }
            } else if (posesOn && handsFree && Poses::PosingCount() > 0) {
                if (const auto p = Poses::PickPosing(a_actor->GetFormID(), false)) {
                    if (Poses::Play(a_actor, p->event)) {
                        prep.ena = true;
                        prep.shot.pose = p->event;
                        Poses::HideProps(a_actor, true);
                    }
                }
            }
            Slate::Release(a_actor);
            const char hand = studioPick->angle.hand == 'l' ? 'l' : 'r';
            Slate::InHand(a_actor, hand);
            prep.grip = Poses::HoldArm(a_actor, Poses::ArmUse::Selfie, hand);
            Poses::SetArmAngle(a_actor, studioPick->angle);
            prep.useAngle = true;
            prep.chosen = *studioPick;
            prep.triedAngles = { studioPick->index };
            prep.shot.style = "held";
            prep.shot.tall = SelfieStudio::PicFullTanV();
        }
        if (!prep.photo && !prep.useAngle && posesOn && held && !poses.empty()) {
            const auto pose = pick(poses);
            if (Poses::Play(a_actor, pose)) {
                prep.ena = true;
                prep.shot.pose = pose;
                prep.shot.style = "held";
                Slate::Swap(a_actor);   // EnaPoser's phone becomes the slate (unless the smartphone is everyone's device)
            }
        }
        if (a_selfie && !prep.photo && !prep.useAngle && posesOn && !prep.ena && handsFree && Poses::PosingCount() > 0) {
            for (int i = 0; i < 4 && !prep.posed; ++i) {
                const auto p = Poses::PickPosing(a_actor->GetFormID(), !handsFree);
                if (!p) break;
                if (Poses::Play(a_actor, p->event)) {
                    prep.posed = p->kind;
                    prep.ena = true;   // a pose to take back at the end
                    prep.shot.pose = p->event;
                    prep.shot.style = "posed";
                }
            }
            if (prep.posed && handsFree) Slate::Hover(a_actor);
            if (prep.posed && !handsFree) {   // the device comes once a hand is seen free for it
                prep.handCheck = true;
                prep.handAt = prep.started + 900ms;
            }
        }
        // 2.0.4: no pack pose would play: with hands-free poses off, one of EnaPoser's phone selfies rather than an arm
        // out with no device
        if (a_selfie && !prep.photo && !prep.useAngle && posesOn && !prep.ena && !handsFree && !poses.empty()) {
            for (int i = 0; i < 3 && !prep.ena; ++i) {
                const auto pose = pick(poses);
                if (Poses::Play(a_actor, pose)) {
                    prep.ena = true;
                    prep.shot.pose = pose;
                    prep.shot.style = "held";
                    Slate::Swap(a_actor);
                }
            }
        }
        // 2.0.4: hands-free poses off and the phone selfie would not play yet: tried again for a second and a half
        // (HeldRetry), then given up; never an arm out with no device
        if (a_selfie && !prep.photo && !prep.useAngle && posesOn && !prep.ena && !handsFree && !poses.empty()) {
            prep.heldRetry = true;
            prep.heldNext = prep.started + 250ms;
            prep.heldUntil = prep.started + 1500ms;
        }
        if (!a_selfie && !prep.ena) return false;   // an eye picture without the pose is taken the old way
        if (prep.photo && !prep.ena && !prep.posed) return false;   // a photo needs the device (the session moves on)
        if (a_selfie && !prep.photo) {
            if (prep.shot.style.empty()) prep.shot.style = "snapped";
            if (!prep.ena && !prep.useAngle && Flag("wcSelfieGestures", true)) prep.shot.gesture = pick({ "vsign", "vsign", "thumbsup", "wave", "", "" });
            if (Flag("wcSelfieFaces", true)) {
                prep.shot.face = Poses::PickSelfieFace();
                if (!prep.shot.face.empty() && !Poses::SetFace(a_actor, prep.shot.face, true)) prep.shot.face.clear();
            }
            // Nothing comes off here (1.16.0): an NPC who has taken something off for these selfies did it for a reason
            // of their own (Undress.cpp), and the selfie only says so.
            prep.shot.off = Undress::What(a_actor);
            prep.shot.look = Undress::Look(a_actor);
        }
        prep.shot.fid = a_actor->GetFormID();
        prep.shot.device = prep.useAngle || ((prep.ena || prep.posed) && !prep.handCheck);
        prep.shot.phone = Slate::Device().starts_with("phone");
        prep.shot.wearing = WearingOf(a_actor);
        // 1.17.0: in the dark, the device's light comes on: toward their face for a selfie, out the back for a photo
        if (prep.shot.device && Flag("wcDeviceLight", true) && (Slate::Dark(a_actor) || prep.shot.lightFix > 0)) prep.shot.light = true;
        // The shutter once the pose has settled (the least below), or later: 2.0.3, the framing Device time gives them
        // (longer with someone else in the shot, and with the light to come on)
        const auto settle = prep.photo ? 1600ms : prep.handCheck ? 2600ms : prep.posed ? 2200ms : prep.ena ? 1700ms : prep.useAngle ? 1200ms : 800ms;
        const auto frame = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(
            (prep.shot.device || prep.ena) ? Slate::FrameSeconds(prep.with ? 2 : 1, prep.shot.light) : 0.0f));
        prep.shootAt = prep.started + std::max<Clock::duration>(settle, frame);
        HoldPhantasm(true);
        g_prep = std::move(prep);
        Slate::Still(a_actor, true);   // 2.0.0: no walking or turning while the pose is on (they slid and the picture failed)
        if (g_prep.shot.light) {
            Slate::Light(a_actor, true, g_prep.photo, g_prep.shot.lightFix);
            g_prep.shot.lightMiss = Slate::LightMiss(a_actor);
        }
        Activity::Note(g_prep.shot.name, std::format("strikes a pose for {} {}: {}{}{}{}{}", g_prep.shot.photo ? "a" : a_selfie ? "a" : "an", KindOf(g_prep.shot),
            g_prep.posed ? std::format("pose-pack pose {} (kind {}, {})", g_prep.shot.pose, g_prep.posed, g_prep.handCheck ? "the device to a free hand" : "the device hovering") :
            g_prep.ena ? "EnaPoser's " + g_prep.shot.pose + (a_selfie && !g_prep.photo ? " (the device held up)" : "") : std::string("arm out, no device"),
            g_prep.shot.face.empty() ? std::string{} : ", face " + g_prep.shot.face,
            g_prep.shot.subject.empty() ? std::string{} : ", " + g_prep.shot.subject,
            g_prep.shot.with.empty() ? std::string{} : ", with " + g_prep.shot.with,
            g_prep.shot.place.empty() ? std::string{} : ", at " + g_prep.shot.place));
        logger::debug("{}: {} strikes a pose ({}{}{}){}", a_selfie ? "Selfies" : "Eye pictures", g_prep.shot.name,
            g_prep.posed ? std::string(1, g_prep.posed) + " " + g_prep.shot.pose + (g_prep.handCheck ? ", the device to a free hand" : ", the device hovering") : g_prep.ena ? "EnaPoser " + g_prep.shot.pose :
            g_prep.shot.gesture.empty() ? std::string("arm out") : "arm out, " + g_prep.shot.gesture,
            g_prep.shot.face.empty() ? std::string{} : ", face " + g_prep.shot.face, g_prep.shot.off.empty() ? std::string{} : ", " + g_prep.shot.off + " off",
            g_prep.shot.subject.empty() ? std::string{} : " " + g_prep.shot.subject + (g_prep.shot.with.empty() || g_prep.shot.subject.find(g_prep.shot.with) != std::string::npos ? std::string{} : " with " + g_prep.shot.with));
        return true;
    }

    // 2.0.9: the device out before the pose, every frame while it is: their eyes on the screen; when the time is up the
    // pose comes in as the arm eases out (BeginPrep), or the shot is given up.
    void LeadFrame()
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_lead.fid);
        const auto now = Clock::now();
        const char* why = !actor || !actor->Is3DLoaded() ? "they are gone" : actor->IsDead() || actor->IsInCombat() ? "they were busy" :
                          !Slate::Holds(actor) ? "the device was put away" : nullptr;
        if (!why && now < g_lead.until) {
            if (const auto at = Slate::Where(actor)) HeadToLens(g_lead.fid, *at);
            return;
        }
        if (actor && actor->IsInCombat()) Sandbox::NoteStop(actor, "lining up a picture on their resonator", "they are in a fight");   // 2.1.7
        auto order = std::move(g_lead.order);
        const auto name = g_lead.name;
        g_lead = Lead{};
        if (actor) Slate::Release(actor);
        if (!why && !Eyes::CanShoot()) why = "a menu or another picture came in the way";
        const bool posed = !why && BeginPrep(actor, true, &order);
        Slate::Still(actor, false);   // BeginPrep holds them for the pose itself
        if (!posed) {
            Activity::Note(name, std::format("puts the {} away without the {} ({})", Slate::Device(), order.photo ? "photo" : "selfie", why ? why : "no pose would hold it"));
            if (order.session) Selfies::ShotDone(order.session, false, why ? why : "no pose would hold the device");
        }
    }

    void EndLead(const char* a_why)
    {
        if (!g_lead.on) return;
        const auto lead = std::move(g_lead);
        g_lead = Lead{};
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(lead.fid);
        if (actor) Slate::Release(actor);
        Slate::Still(actor, false);
        Activity::Note(lead.name, std::format("puts the {} away before the {} ({})", Slate::Device(), lead.order.photo ? "photo" : "selfie", a_why ? a_why : ""));
        if (lead.order.session) Selfies::ShotDone(lead.order.session, false, a_why ? a_why : "");
    }
}

namespace Eyes
{
    // 2.7.2: whether you would be drawn in a picture taken now
    bool SeesYou()
    {
        auto* pc = RE::PlayerCamera::GetSingleton();
        return pc && (pc->IsInThirdPerson() || (pc->IsInFirstPerson() && YourBody()));
    }
    // 2.1.9: the menu's button: the second camera tried on whoever is nearest to you.
    void TestSecondCamera()
    {
        if (g_test.step) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!g_worldReady.load() || !player || !lists) return Say("Load a game first.");
        HookCamera();
        RE::Actor* best = nullptr;
        float bestAt = 1400.0f;
        for (auto& handle : lists->highActorHandles) {
            auto a = handle.get();
            if (Util::Gone(a.get()) || a->IsDead() || !a->Is3DLoaded() || a->IsChild() || Util::Unavailable(a.get())) continue;
            if (const float d = player->GetPosition().GetDistance(a->GetPosition()); d < bestAt) bestAt = d, best = a.get();
        }
        if (!best) return Say("Nobody is within 20 m of you.");
        g_test = {};
        g_test.fid = best->GetFormID();
        const char* raw = best->GetDisplayFullName();
        g_test.name = raw && *raw ? Util::GameText(raw) : "someone";
        g_test.step = 1;
        g_test.at = Clock::now() + 1500ms;
        logger::info("Second camera test: asked for");
        Say("Close this menu, look at " + g_test.name + " and stand still for about five seconds.");
    }
    std::string TestText()
    {
        std::scoped_lock lock(g_testMx);
        return g_testText;
    }

    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        if (a_ready && !g_angleDecReg.exchange(true) && PublicRegisterDecoratorArgs && PublicUUIDToFormID) {
            PublicRegisterDecoratorArgs("oculory_selfie_angle", "Oculory: active selfie angle target and profile title for an actor",
                [](const char* a_args) -> std::string {
                    try {
                        const auto args = json::parse(a_args ? a_args : "[]");
                        if (!args.is_array() || args.empty() || !args[0].is_number_unsigned()) return "{}";
                        const auto fid = PublicUUIDToFormID(args[0].get<std::uint64_t>());
                        std::scoped_lock lock(g_angleMx);
                        const auto it = g_lastAngle.find(fid);
                        if (it == g_lastAngle.end()) return R"({"target":"face","title":""})";
                        return Util::Dump(json{ { "target", it->second.first }, { "title", it->second.second } });
                    } catch (...) {
                        return "{}";
                    }
                });
        }
        if (!a_ready && (g_hopOn.load() || Seated())) {
            Util::RunOnGameThread([]() {
                if (g_hopOn.load()) Restore(false);
                for (auto& st : g_seats) {
                    const Sit sit(st);
                    if (g_prep.taking) Screen::HiddenCancel(g_prep.taking);
                    g_prep.taking = 0;
                    EndPrep(false, "the game is loading");
                    EndLead("the game is loading");
                }
                Mark(false);
            });
        }
        if (a_ready && std::exchange(g_crashTell, false)) Chat::System("The game stopped while Oculory's hidden camera was drawing last time, so it is switched off and pictures are taken the old way. Oculory > Pictures > Camera turns it on again.");
        if (a_ready) Util::RunOnGameThread([]() { HookCamera(); });   // the slate's and the sessions' frames run from the camera's update
        g_next = Clock::now() + 2min;
    }

    // Game thread: nothing stands in the way of a picture now (no other one on its way, no menu, the camera free). A
    // short's own background frames (a_short) may come while it films; nothing else may.
    bool CanShootCore(bool a_short)
    {
        if (!g_worldReady.load() || g_hopOn.load() || Snap::Aiming()) return false;
        const int seated = Seated();
        if (HiddenOn()) {   // 2.5.0: only what stops the world from being drawn, and how many at once
            auto* ui = RE::UI::GetSingleton();
            if (!ui || ui->GameIsPaused() || ui->IsMenuOpen("Loading Menu") || ui->IsMenuOpen("RaceSex Menu") || g_slow) return false;
            return a_short ? Screen::HiddenFree() : seated < Num("hcPictures", 3, 1, 10) && FreeSeat();
        }
        // 2.6.1: a quick picture leaves your own view and all that is on it alone: neither the box, a window over the game nor
        // a free camera (OStim's scenes) is in its way
        const bool quick = !a_short && Screen::QuickReady();
        if (seated || (!a_short && Shorts::Filming()) || (!quick && UIState::IsOpen()) || g_cameraDrift >= 3) return false;
        if (!Screen::MayHop()) return false;   // 2.1.8: only where the picture never shows on the player's screen
        auto* ui = RE::UI::GetSingleton();
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!ui || !camera || ui->GameIsPaused() || (!quick && camera->IsInFreeCameraMode())) return false;
        for (const char* menu : { "Dialogue Menu", "Console", "Loading Menu", "InventoryMenu", "MapMenu", "Crafting Menu", "Book Menu",
                 "Sleep/Wait Menu", "ContainerMenu", "BarterMenu", "MagicMenu", "TweenMenu", "Journal Menu", "Lockpicking Menu", "LevelUp Menu",
                 "StatsMenu", "FavoritesMenu", "GiftMenu", "Training Menu", "RaceSex Menu" }) {
            if (ui->IsMenuOpen(menu)) return false;
        }
        // 1.16.0: nothing on screen the frame would catch (1.15.0 took selfies of the SKSE Menu Framework window).
        return quick || Input::Overlay().empty();
    }
    bool CanShoot() { return CanShootCore(false); }
    bool CanFilm()   // 2.5.0: a short may begin: with the hidden camera, pictures under way are no hindrance
    {
        return HiddenOn() ? CanShootCore(true) || (g_worldReady.load() && !Screen::HiddenFree()) : CanShootCore(false);
    }
    bool Hidden() { return HiddenOn(); }
    float Range(float a_usual) { return HiddenOn() ? static_cast<float>(Num("hcRange", 2100, 500, 5000)) : a_usual; }
    void HiddenAgain()   // the menu: switched on again, or a test found a way: from the start
    {
        g_hiddenUnlit = false, g_hiddenFails = 0, g_unlit = 0, g_waysTried = 0, g_litOnce = false;
        Config::Set("hcUnlit", "");
    }
    void HiddenInit()   // kDataLoaded: a marker left behind: the game went down in it
    {
        Screen::SetWay(Num("hcWay", 0, 0, Screen::kWays - 1));   // 2.6.0
        // 2.6.1: Community Shaders lights nothing in a second view of a frame, whatever is tried: not asked again at each new
        // version (it cost each game its first six pictures); a quick picture does without it
        const auto unlit = Config::Get("hcUnlit");
        g_hiddenUnlit = unlit == json(PLUGIN_VERSION) || (GetModuleHandleW(L"CommunityShaders.dll") && unlit.is_string() && !unlit.get<std::string>().empty());
        std::error_code ec;
        if (!std::filesystem::exists(HiddenMarker(), ec)) return;
        std::filesystem::remove(HiddenMarker(), ec);
        Config::Set("hcOn", false);
        Config::Set("hcCrashed", true);
        g_crashTell = true;
        logger::warn("Hidden camera: the game stopped while it was drawing last time. It is switched off (Pictures > Camera > The hidden camera), and pictures are taken the old way");
    }
    std::string HiddenStatus()
    {
        const auto [n, ms] = Screen::HiddenCost();
        if (!Flag("hcOn", true)) return Flag("hcCrashed", false) ? "Switched off: the game stopped while it was drawing last time. That need not have been its fault: turn it on to try again." : "Off: your own camera jumps to the lens for each picture.";
        if (const auto why = Screen::ExtraWhyNot(); !why.empty()) return "It cannot be used here: " + why + ". Pictures are taken the old way.";
        if (g_hiddenUnlit.load()) return "Its pictures come out without light with this renderer, whichever way they are begun, so your own camera takes them (Quick pictures, above). Switch it off and on to have it try again; the test below saves what each way gives.";   // 2.6.0
        if (g_hiddenFails.load() >= 3) return "It failed three times in a row this session; pictures are taken the old way until the game is started again.";
        return std::format("{} picture(s) this session{}. The game runs at {:.0f} frames a second{}.", n, n ? std::format(", {:.1f} ms of a frame each", ms) : std::string{}, g_fps, g_slow ? ": too slow, so pictures wait" : "");
    }

    bool Selfie(RE::Actor* a_actor, const SelfieOrder& a_order)
    {
        if (!a_actor || !a_actor->Is3DLoaded() || !CanShoot()) return false;
        auto* seat = FreeSeat();
        if (!seat || SeatOf(a_actor->GetFormID())) return false;
        const Sit sit(*seat);
        // 2.0.9: the device out first and a few seconds of tapping and sliding through it, then the pose (LeadFrame)
        const float lead = Jitter(static_cast<float>((Slate::Auto() ? 4 : Num("wcShotLead", 4, 0, 30))), 0.7f, 1.4f);
        if (lead >= 0.5f && Slate::InHand(a_actor, 'r')) {
            Poses::HoldArm(a_actor, Poses::ArmUse::Read, 'r');
            Slate::Tap(a_actor, 1);
            Slate::Still(a_actor, true);
            g_lead.on = true;
            g_lead.fid = a_actor->GetFormID();
            g_lead.order = a_order;
            g_lead.until = Clock::now() + Secs(lead);
            g_lead.name = Util::GameText(a_actor->GetDisplayFullName());
            Activity::Note(g_lead.name, std::format("takes the {} out and taps through it for {:.1f} s before the {}", Slate::Device(), lead, a_order.photo ? "photo" : "selfie"));
            LiveScreens::Camera(g_lead.name, !a_order.photo, lead);   // 2.1.5: the camera open on their screen until the shot
            return true;
        }
        return BeginPrep(a_actor, true, &a_order);
    }

    // 2.1.0: a short's background (Shorts.cpp): one hop of the camera to a_eye looking along a_fwd, with a_actor hidden
    // (what is behind them from their device), the frame handed to a_done on a worker (empty when it failed).
    bool Plate(RE::Actor* a_actor, const RE::NiPoint3& a_eye, const RE::NiPoint3& a_fwd,
        std::function<void(std::vector<std::uint8_t>, int, int)> a_done, float a_tall, const RE::NiPoint3& a_up)
    {
        if (!a_actor || !a_actor->Is3DLoaded() || !a_done || !CanShootCore(true)) return false;
        Shot s;
        s.name = Util::GameText(a_actor->GetDisplayFullName());
        s.key = Util::Lower(s.name);
        s.fid = a_actor->GetFormID();   // hidden for the frame (not a selfie)
        s.plate = std::move(a_done);
        s.tall = a_tall;
        s.up = a_up;
        s.serial = ++g_serial;
        if (HiddenOn()) return StartHidden(s, a_eye, a_fwd) != 0;
        return StartHop(s, a_eye, a_fwd);
    }

    bool RayBlocked(RE::Actor* a_actor, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
    {
        auto* cell = a_actor ? a_actor->GetParentCell() : nullptr;
        auto* world = cell ? cell->GetbhkWorld() : nullptr;
        if (!world) return false;
        RE::bhkPickData pick;
        const float scale = RE::bhkWorld::GetWorldScale();
        pick.rayInput.from = RE::hkVector4(a_from * scale);
        pick.rayInput.to = RE::hkVector4(a_to * scale);
        pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);
        RE::BSReadLockGuard lock(world->worldLock);
        return world->PickObject(pick) && pick.rayOutput.HasHit();
    }

    float FaceHandBlock(RE::Actor* a_actor, const RE::NiPoint3& a_lens, const RE::NiPoint3& a_head, char a_holdingHand)
    {
        auto pts = HandPoints(a_actor);
        if (a_holdingHand) {
            auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
            const float s = root ? std::clamp(root->world.scale, 0.3f, 3.0f) : 1.0f;
            // Exclude fingertips/wrist gripping the phone right behind/around the lens itself; forearm or non-holding hand still counts.
            std::erase_if(pts, [&](const RE::NiPoint3& p) { return p.GetDistance(a_lens) < 9.5f * s; });
        }
        return Blocks(a_lens, a_head, pts);
    }

    bool SceneSelfie(RE::Actor* a_actor, char a_hand, const std::vector<RE::Actor*>& a_others, std::uint32_t a_session)
    {
        if (!a_actor || !a_actor->Is3DLoaded() || !CanShoot() || (a_hand != 'r' && a_hand != 'l')) return false;
        auto* seat = FreeSeat();
        if (!seat || SeatOf(a_actor->GetFormID())) return false;
        const Sit sit(*seat);
        const auto studioPick = SelfieStudio::PickAngle(a_actor->GetFormID());
        const char hand = studioPick ? (studioPick->angle.hand == 'l' ? 'l' : 'r') : a_hand;
        if (!Slate::InHand(a_actor, hand)) return false;
        Prep prep;
        prep.on = true;
        prep.fid = a_actor->GetFormID();
        prep.started = Clock::now();
        prep.scene = true;
        prep.grip = hand;
        if (studioPick) {
            prep.useAngle = true;
            prep.chosen = *studioPick;
            prep.triedAngles = { studioPick->index };
            prep.shot.tall = SelfieStudio::PicFullTanV();
        }
        prep.shot.name = Util::GameText(a_actor->GetDisplayFullName());
        prep.shot.key = Util::Lower(prep.shot.name);
        prep.shot.place = PlaceOf(a_actor);
        prep.shot.when = WhenText();
        prep.shot.selfie = true;
        prep.shot.session = a_session;
        prep.shot.style = "held";
        std::string names;
        for (auto* o : a_others) {
            if (!o) continue;
            const char* n = o->IsPlayerRef() ? nullptr : o->GetDisplayFullName();
            const auto name = o->IsPlayerRef() ? Util::PlayerName() : n ? Util::GameText(n) : std::string{};
            if (name.empty()) continue;
            names += (names.empty() ? "" : " and ") + name;
            if (!prep.with) prep.with = o->GetFormID();   // they look into the lens too
        }
        prep.shot.scene = names.empty() ? std::string("someone") : names;
        prep.shot.with = names;
        prep.shot.subject = "with " + prep.shot.scene + ", in the middle of a private moment";
        prep.shot.fid = a_actor->GetFormID();
        prep.shot.device = true;
        prep.shot.phone = Slate::Device().starts_with("phone");
        prep.shot.wearing = WearingOf(a_actor);
        if (Flag("wcDeviceLight", true) && Slate::Dark(a_actor)) prep.shot.light = true;
        const float lead = Jitter(static_cast<float>((Slate::Auto() ? 4 : Num("wcShotLead", 4, 0, 30))), 0.7f, 1.4f);
        if (lead >= 0.5f) {   // 2.0.9: tapping at it first, the device at the chest; raised to the lens after
            prep.leadUntil = prep.started + Secs(lead);
            prep.leadDone = false;
            Poses::HoldArm(a_actor, Poses::ArmUse::Read, hand);
        } else {
            Poses::HoldArm(a_actor, Poses::ArmUse::Selfie, hand);
            if (prep.useAngle) Poses::SetArmAngle(a_actor, prep.chosen.angle);
        }
        const auto frame = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(Slate::FrameSeconds(2, prep.shot.light)));
        prep.shootAt = std::max(prep.started, prep.leadUntil) + std::max<Clock::duration>(2200ms, frame);
        HoldPhantasm(true);
        g_prep = std::move(prep);
        if (!g_prep.leadDone) Slate::Tap(a_actor, 1);
        if (g_prep.shot.light) {
            Slate::Light(a_actor, true, false, 0);
            g_prep.shot.lightMiss = Slate::LightMiss(a_actor);
        }
        Activity::Note(g_prep.shot.name, std::format("raises the {} for a selfie in a scene with {} (the {} hand, the arm alone){}", Slate::Device(),
            g_prep.shot.scene, hand == 'r' ? "right" : "left", g_prep.shot.place.empty() ? std::string{} : ", at " + g_prep.shot.place));
        return true;
    }

    void Interrupt(RE::Actor* a_actor, const char* a_why)
    {
        auto* seat = a_actor ? SeatOf(a_actor->GetFormID()) : nullptr;
        if (!seat) return;
        const Sit sit(*seat);
        if (a_actor && g_lead.on && g_lead.fid == a_actor->GetFormID()) {   // 2.0.9: still tapping before the pose
            EndLead(a_why);
            return;
        }
        if (!a_actor || !g_prep.on || g_prep.fid != a_actor->GetFormID() || g_hopOn.load() || g_prep.taking) return;   // a hop running finishes (~0.1 s)
        logger::info("Selfies: {}'s selfie is stopped ({})", g_prep.shot.name, a_why);
        EndPrep(false, a_why);
    }

    void Tick(const std::unordered_set<std::string>& a_wanted)
    {
        const auto now = Clock::now();
        if (g_hopOn.load()) {   // a hop that never got its frames (the camera held by another mod, a menu)
            if (std::chrono::steady_clock::now() - g_hopStarted > 2s) {
                logger::info("{}: {}'s picture was not drawn in time; given up", g_shot.selfie ? "Selfies" : "Eye pictures", g_shot.name);
                Restore(false);
                ++g_cameraDrift;   // three of these in a row and it waits half an hour
                g_next = now + 2min;
            }
            return;
        }
        for (auto& st : g_seats) {
            const Sit sit(st);
            if (g_lead.on && now > g_lead.until + 10s) EndLead("the pose never came");   // 2.0.9: tapping before the pose: its frames end it, else this does
            if (!g_prep.on || g_prep.taking) continue;
            // a pose is being struck: its frames take it, but whatever happens it ends here (1.15.0). 2.0.9: twelve seconds
            // from the pose (after a scene's tapping), or a little past the look at the picture
            const auto limit = g_prep.review ? g_prep.reviewUntil + 3s : std::max({ g_prep.started + 12s, g_prep.leadUntil + 12s, g_prep.shootAt + 9s });
            if (now > limit) {
                logger::info("{}: {}'s pose had no frames to finish it; ended", g_prep.shot.selfie ? "Selfies" : "Eye pictures", g_prep.shot.name);
                g_snapOn = false;
                EndPrep(false, "the pose ran too long");
            }
        }
        const bool hidden = HiddenOn();
        if (Seated() && !hidden) return;
        if (g_cameraDrift >= 3 && !hidden) {   // three hops in a row the camera would not move: another mod holds it
            g_next = now + 30min;
            g_cameraDrift = 0;
            Selfies::Wait(30min);
            logger::info("Eye pictures: the camera did not follow three times (another camera mod?); trying again in 30 minutes");
            return;
        }
        if (!On() || now < g_next || g_describing.load() > 0 || (!hidden && Selfies::Busy()) || !CanShoot()) return;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || player->IsInCombat()) return;
        // 2.1.6 (wcAuto): one a place: the first of them to look round somewhere new; the next when you are somewhere else
        const bool automatic = Slate::Auto();
        static std::string s_place;
        const auto place = automatic ? Slate::PlaceKey(player) : std::string{};
        if (automatic && (place.empty() || place == s_place)) {
            if (place.empty()) s_place.clear();   // out in the open again: coming back counts as new
            g_next = now + 3s;
            return;
        }
        g_next = now + (automatic ? 5s : std::chrono::duration_cast<std::chrono::seconds>(std::chrono::minutes(Num("wcEyesMinutes", 5, 1, 120))));
        const auto pick = Candidate(a_wanted);
        if (!pick) {
            g_next = now + (automatic ? 5s : 45s);
            return;
        }
        // With EnaPoser, a free NPC holds up the slate in a photo pose first; otherwise from their eyes at once.
        if (!Poses::EnaPoses(Poses::Use::Photo).empty() && Flag("wcEyesPoses", true) && Slate::Free(pick->actor, Range(3500.0f)) && !Slate::Taken(pick->actor) &&
            [&] {
                auto* seat = SeatOf(pick->actor->GetFormID()) ? nullptr : FreeSeat();
                if (!seat) return false;
                const Sit sit(*seat);
                return BeginPrep(pick->actor, false);
            }()) {
            s_place = place;
            return;
        }
        // 2.1.6 (wcPhysical): not from their bare eyes: only with the device in hand
        if (Slate::Physical() && !Slate::InSandbox(pick->actor)) {
            g_next = now + 5s;
            return;
        }
        s_place = place;
        Shot shot;
        shot.name = pick->name;
        shot.key = Util::Lower(pick->name);
        shot.place = PlaceOf(pick->actor);
        shot.when = WhenText();
        shot.people = PeopleInView(pick->actor, pick->eye, pick->fwd);
        shot.fid = pick->actor->GetFormID();   // their own hair or hood out of the frame (2.0.0)
        shot.serial = ++g_serial;
        if (hidden ? StartHidden(shot, pick->eye, pick->fwd) != 0 : StartHop(shot, pick->eye, pick->fwd)) logger::debug("Eye pictures: {} looks ({} in view)", shot.name, shot.people.size());
    }

    std::vector<Pictures::Pic> Of(const std::string& a_name)
    {
        const bool nsfw = ShowsNsfw("wcNsfwPost");   // (every selfie of theirs, newest first; ids shift as new ones come)
        std::scoped_lock lock(g_mx);
        Load();
        std::vector<Pictures::Pic> out;
        if (const auto it = g_bank.find(Util::Lower(a_name)); it != g_bank.end()) {
            int eyes = 0, selfies = 0;
            for (auto p = it->second.rbegin(); p != it->second.rend(); ++p) {   // newest first: eye1 / selfie1 is the latest
                const auto where = p->place.empty() ? std::string{} : " at " + p->place;
                if (p->selfie) {
                    ++selfies;
                    if (p->nsfw && !nsfw) continue;   // the undressed ones only while NSFW is on
                    out.push_back({ "selfie" + std::to_string(selfies) + (p->nsfw ? "_nsfw" : ""), p->file,
                        "a selfie they took" + where + (p->subject.empty() ? std::string{} : " (" + p->subject + ")") + ": " + p->description });
                } else {
                    out.push_back({ "eye" + std::to_string(++eyes), p->file, "a picture they took of what they saw" + where + ": " + p->description });
                }
            }
        }
        return out;
    }

    std::string Describe(const std::string& a_file)
    {
        const std::string_view name = a_file.starts_with("nsfw/") ? std::string_view(a_file).substr(5) : std::string_view(a_file);
        if (!name.starts_with("eye_") && !name.starts_with("selfie_") && !name.starts_with("photo_")) return {};
        std::scoped_lock lock(g_mx);
        Load();
        for (const auto& [key, bank] : g_bank) {
            for (const auto& p : bank) {
                if (p.file == a_file) return p.description + (p.place.empty() ? std::string{} : " (at " + p.place + ")");
            }
        }
        return {};
    }

    bool Has(const std::string& a_file)
    {
        std::scoped_lock lock(g_mx);
        Load();
        return std::any_of(g_bank.begin(), g_bank.end(), [&](const auto& b) { return std::any_of(b.second.begin(), b.second.end(), [&](const EyePic& p) { return p.file == a_file; }); });
    }

    std::size_t Count(Kind a_kind)
    {
        std::scoped_lock lock(g_mx);
        Load();
        std::size_t n = 0;
        for (const auto& [key, bank] : g_bank) {
            for (const auto& p : bank) n += KindIn(p) == a_kind ? 1 : 0;
        }
        return n;
    }

    bool ShowsNsfw(const char* a_where) { return Flag("wcNsfw", false) && Flag(a_where, true); }
    bool Bare(RE::Actor* a_actor)
    {
        auto* race = a_actor ? a_actor->GetRace() : nullptr;
        if (!race || !race->HasKeywordString("ActorTypeNPC") || a_actor->IsChild()) return false;   // (a horse wears nothing either)
        using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
        // Anything that is more than a hat, gloves, boots or jewellery counts as dressed (outfits in pieces use slots of their own).
        const auto trifles = static_cast<std::uint32_t>(Slot::kHead) | static_cast<std::uint32_t>(Slot::kHair) | static_cast<std::uint32_t>(Slot::kHands) | static_cast<std::uint32_t>(Slot::kForearms) |
                             static_cast<std::uint32_t>(Slot::kAmulet) | static_cast<std::uint32_t>(Slot::kRing) | static_cast<std::uint32_t>(Slot::kFeet) | static_cast<std::uint32_t>(Slot::kCalves) |
                             static_cast<std::uint32_t>(Slot::kShield) | static_cast<std::uint32_t>(Slot::kTail) | static_cast<std::uint32_t>(Slot::kLongHair) | static_cast<std::uint32_t>(Slot::kCirclet) |
                             static_cast<std::uint32_t>(Slot::kEars);
        for (auto& [obj, data] : a_actor->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); })) {
            const auto* armor = obj && data.second && data.second->IsWorn() ? obj->As<RE::TESObjectARMO>() : nullptr;
            if (armor && (static_cast<std::uint32_t>(armor->GetSlotMask().underlying()) & ~trifles)) return false;
        }
        return true;
    }
    std::string Where(const std::string& a_file)
    {
        if (a_file.empty() || a_file.starts_with("nsfw/") || !Util::IsLeafName(a_file) || !(a_file.starts_with("selfie_") || a_file.starts_with("photo_"))) return a_file;
        std::error_code ec;
        const auto folder = Pictures::FolderFs();
        const std::filesystem::path name(a_file);
        return !std::filesystem::exists(folder / name, ec) && std::filesystem::exists(folder / L"nsfw" / name, ec) ? "nsfw/" + a_file : a_file;
    }

    BareInfo BareSubjects(const std::string& a_file)
    {
        if (a_file.empty()) return {};
        const auto w = Where(a_file);
        std::scoped_lock lock(g_mx);
        Load();
        for (const auto& [key, bank] : g_bank) {
            for (const auto& p : bank) {
                if (p.file == a_file || p.file == w) return { p.bareSubjects, p.fromScene };
            }
        }
        return {};
    }

    void Forget(Kind a_kind)
    {
        std::scoped_lock lock(g_mx);
        Load();
        std::error_code ec;
        for (auto& [key, bank] : g_bank) {
            std::erase_if(bank, [&](const EyePic& p) {
                if (KindIn(p) != a_kind) return false;
                Pictures::Remove(p.file);
                return true;
            });
        }
        Save();
    }

    bool Busy(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        if (SelfieStudio::Open() && a_actor->GetFormID() == SelfieStudio::EditingActor()) return true;
        return SeatOf(a_actor->GetFormID()) ||
               (g_snapOn.load() && g_snapFid == a_actor->GetFormID());
    }

    // Every NPC's eye pictures and selfies for the menu (1.15.0), newest first, with the ids World chat knows them by.
    std::vector<std::pair<std::string, std::vector<Entry>>> List()
    {
        std::scoped_lock lock(g_mx);
        Load();
        std::vector<std::pair<std::string, std::vector<Entry>>> out;
        for (const auto& [key, bank] : g_bank) {
            if (bank.empty()) continue;
            std::vector<Entry> list;
            int eyes = 0, selfies = 0;
            for (auto p = bank.rbegin(); p != bank.rend(); ++p) {
                const auto id = p->selfie ? "selfie" + std::to_string(++selfies) + (p->nsfw ? "_nsfw" : "") : "eye" + std::to_string(++eyes);
                list.push_back({ id, p->file, p->description, p->place, p->subject, p->day, p->selfie, p->nsfw, p->photo });
            }
            out.emplace_back(g_names.contains(key) ? g_names[key] : key, std::move(list));
        }
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        return out;
    }

    void Remove(const std::string& a_name, const std::string& a_file)
    {
        std::scoped_lock lock(g_mx);
        Load();
        const auto it = g_bank.find(Util::Lower(a_name));
        if (it == g_bank.end()) return;
        std::error_code ec;
        std::erase_if(it->second, [&](const EyePic& p) {
            if (p.file != a_file) return false;
            Pictures::Remove(p.file);
            return true;
        });
        Save();
    }

    std::size_t Describing() { return static_cast<std::size_t>(std::max(0, g_describing.load())); }

    std::string Place(RE::Actor* a_actor) { return PlaceOf(a_actor); }
    std::string When() { return WhenText(); }
    RE::NiPoint3 Head(RE::Actor* a_actor) { return HeadOf(a_actor); }
    void Face(RE::Actor* a_actor, RE::NiPoint3& a_head, RE::NiPoint3& a_ahead, RE::NiPoint3& a_up, RE::NiPoint3& a_right)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        auto* neck = root ? root->GetObjectByName("NPC Neck [Neck]") : nullptr;
        a_head = HeadOf(a_actor);
        a_ahead = Unit(FaceAhead(a_actor));
        a_right = Unit(Cross(a_ahead, neck ? Unit(a_head - neck->world.translate) : RE::NiPoint3{ 0.0f, 0.0f, 1.0f }));
        a_up = Unit(Cross(a_right, a_ahead));
    }
}
