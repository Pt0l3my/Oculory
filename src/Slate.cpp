#include "Oculory.h"
#include "ArmPose.h"
#include "TapSense.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

#include <cmath>
#include <format>
#include <random>
#include <unordered_set>

// The resonance slate (1.14.0): the Dwemer device people of the world chat write and read on. Nobody carries
// it as an item: while an NPC near the player writes a post (from a few seconds before it appears) or reads one that
// names them, the plugin puts the slate in their hands and takes it away after, so SkyrimNet sees no equip events.
//
//  - The pose: the game's standing book-reading idle (IdleBook_Reading, both hands at the chest, head down); with
//    EnaPoser installed and wcSlatePoses on, its phone poses instead. The pose's own prop (the book, EnaPoser's phone)
//    is hidden and the slate takes its place: where the prop's middle is, its screen turned to the NPC's face, sized to
//    the prop. If no prop shows within a second and a half, the slate goes in the right hand.
//  - Who: an NPC whose 3D is loaded within wcSlateRange of the player, standing (not walking, sitting, sleeping, on a
//    horse, swimming or in furniture), not in combat, with no weapon out, not talking to the player, not in a scene's
//    animation, no child; at most two at a time, each at most once a minute.
//  - wcDevicePhone: with EnaPoser, its smartphone (its poses' own prop) is the device instead: NPCs write and read in its
//    phone poses, and its selfie and photo poses keep their phone.
//  - Sound (wcSlateSound): soft taps while they type, a short chime when the post goes out, at the NPC.
//  - How long (2.0.3, Device time): with wcDeviceAuto, from what they do with it (Device time below: the characters typed
//    at their own pace, emojis, tags and pictures chosen, what they read and look at, the reactions they add), scaled by
//    wcDeviceScale; otherwise wcDeviceSeconds for every use. With wcPostsWait the slate comes out first and the post
//    appears when they finish typing (BeginPost). With wcPoseHold a pose that ends on its own before the time is up is
//    played again (three times at most; then the slate stays in their hand). 2.0.2 put it away about half a second in:
//    the reading pose ended on its own, and the typing window began before the slate could come out.
//  - Meshes/Oculory/resonanceslate.nif and its textures are Oculory's own (tools/slate in the source).
//  - The arm alone (2.0.9, wcArmHold): an NPC who is walking, running or sitting (or, with "always", anyone) writes and
//    reads without a pose: only their arm comes up with the device in hand (Poses::HoldArm), steady in front of them
//    while the rest of them goes on as it was, and they are not held where they stand. 2.2.0: the device hangs on that
//    hand itself (Poses::DeviceInHand), so it goes wherever the hand does. The other hand taps and slides on the screen (Poses::SetArmTap): quick
//    taps while they write, slides and a tap now and then while they read.
//  - Oculory Sandbox (2.0.9, Sandbox.cpp): free NPCs spend a while on the device by the arm alone (sandbox users, not
//    counted among the two above). A post or a reaction of theirs that comes meanwhile is written in the same session.

namespace
{
    using Clock = Util::PlayClock;   // 2.1.6: stands still while the game is paused
    using namespace std::chrono_literals;

    enum class Why { Typing, Reading };
    enum class How { Book, Ena, Hand, Hover };   // Hover (1.16.0): in the air in front of a posed NPC (Dwemer levitation)

    struct Plan
    {
        std::string key;   // lower-case name
        Clock::time_point start, end;
        Why why = Why::Typing;
        float after = 1.2f;   // 2.0.3: seconds kept out after the post appears (a glance at it)
    };
    struct User
    {
        RE::FormID fid = 0;
        std::string key, name;
        Why why = Why::Typing;
        How how = How::Book;
        Clock::time_point started{}, until{};
        RE::NiPointer<RE::NiAVObject> slate;
        RE::NiPointer<RE::NiNode> parent;
        bool sent = false;
        bool external = false;   // held for a picture's pose (Eyes.cpp): it keeps the pose and ends it
        bool studio = false;     // held for Selfie Studio (SelfieStudio.cpp): no expiration timer
        bool showing = false;    // held for ShowPhone (ShowPhone.cpp): showing the screen to another person
        bool phone = false;      // EnaPoser's smartphone kept instead of the slate (wcDevicePhone)
        bool solid = false;      // its see-through screen made opaque (wcPhoneScreen, 1.15.0), or given up on
        RE::NiPoint3 hoverAt, hoverLook;   // a hovering device: where, and the face its screen turns to
        RE::NiPoint3 hoverCur;             // where it is now (it glides to hoverAt)
        bool hoverSet = false;
        char grip = 0;                     // 2.0.0: a hovering device held in this hand ('r' / 'l'), following it
        std::string photo;       // a picture waiting to go on its screen (once the device is there)
        bool onProp = false;     // the slate took a prop's place (when the prop goes, the pose has ended)
        std::array<TapSense, 6> taps;   // 2.2.1: a pose's own fingertips over the screen (thumb, first and middle finger of each hand)
        std::string tapFile, typingFile;   // 2.1.7: the sounds rolled for this time out, and for this post
        bool rolled = false, rolledTyping = false, posting = false;
        // 1.17.0: a small light at the device for pictures in the dark: wanted (Eyes.cpp), and on which side (the
        // screen's, toward their face for a selfie, or the back, toward what a photo is of)
        bool lightWanted = false, lightOut = false;
        float lightDark = 1.0f;  // 2.0.0: how dark it was where they stood when the light was asked for (0 at Dark below, 1 pitch dark)
        float lightK = 1.0f;     // 2.0.0: the strength the device's metering chose (1 = the soft fill at 100%; 0 = it did not fire)
        std::string lightMiss;   // 2.0.0: how the metering went wrong: "" (right), "strong", "weak" or "off"
        RE::NiPointer<RE::NiPointLight> light;
        RE::NiPointer<RE::NiAVObject> lamp;   // 2.0.5: the light's visible source on the device (wcDeviceLamp)
        bool held = false;       // 2.0.0: held still while they hold it (HoldStill)
        Clock::time_point poseAt{};   // 2.0.3: when the pose was (last) played
        int replays = 0;              // 2.0.3: times the pose was played again after it ended on its own
        std::string pose, notPose;    // 2.0.5: EnaPoser's phone pose played (and one not to play again for this use)
        bool arm = false;             // 2.0.9: the arm alone (Poses::HoldArm), no pose: they go on walking, running, sitting
        bool screenChecked = false;   // 2.2.0: the pose's screen was measured: to their own face, or shown to others
        bool leanChecked = false;     // 2.0.5: the pose was measured for a lean with nothing behind
        float after = 1.2f;           // 2.0.3: seconds kept out after the post appears
        int tap = 0;                  // 2.0.9: tapping at it (Slate::Tap): 0 by what they do, 1 scrolling, 2 typing
        bool sandbox = false;         // 2.0.9: Oculory Sandbox: a while on the device, no post asked of them
        // 2.1.1: the arm alone rides out a short interruption (sitting down, getting up, a sprint to catch up, an
        // animation that takes them over): the device goes away and comes back when it is over, put away for good only
        // when it lasts (kPauseLimit)
        bool paused = false;
        Clock::time_point pausedSince{};
        const char* pausedWhy = nullptr;
        Clock::time_point glanceTo{}, glanceNext{}, restAt{};   // 2.8.0: looking up until then, not again before then; the finger's rest in a talk
        std::vector<RE::NiPointer<RE::NiAVObject>> tucked;   // 2.6.1: what was in their hands, out of sight meanwhile
        Clock::time_point tuckAt{};
        // 2.8.7: true previous-frame world transforms per node/shape in u.slate so DLSS 5 NR motion vectors never jitter
        std::unordered_map<const RE::NiAVObject*, RE::NiTransform> prevWorld;
    };

    // 2.1.8: one device, one sound at a time. Everything a person's device plays goes through their one voice (Say): while
    // it sounds, a tap or a key is left out; the camera and "sent" cut in. How long it sounds is taken from the file, not
    // asked of the engine: a sound just started is not "playing" yet for a few frames, and until 2.1.7 the typing was
    // started again on every one of those, a dozen on top of each other.
    struct Voice
    {
        RE::BSSoundHandle handle;
        Clock::time_point until{};
        float base = 1.0f;     // its loudness before the distance
        bool cuts = false;     // the camera or "sent": not hushed as the device goes away
        bool clip = false;     // the typing clip (a pose's own hands)
    };
    std::map<RE::FormID, Voice> g_voices;   // game thread
    void HushVoice(RE::FormID a_fid, std::uint32_t a_ms)
    {
        const auto it = g_voices.find(a_fid);
        if (it == g_voices.end() || it->second.cuts) return;
        if (it->second.handle.IsValid()) it->second.handle.FadeOutAndRelease(a_ms);
        it->second.until = Clock::now() + std::chrono::milliseconds(a_ms);
        it->second.clip = false;
    }
    void Hush(User& a_u, std::uint32_t a_ms) { HushVoice(a_u.fid, a_ms); }
    // 2.1.4: the device is out where it can be seen and heard: the slate in their hand or on the pose's phone, or
    // EnaPoser's phone in its pose
    bool DeviceOut(const User& a_u, RE::Actor* a_actor)
    {
        if (a_u.paused) return false;
        if (a_u.phone) return a_actor && !Poses::Props(a_actor).empty();
        return a_u.slate && a_u.slate->parent && !a_u.slate->GetAppCulled();
    }

    // 2.1.4: reading or scrolling World chat on the slate now (not writing, not held for a picture): its screen goes live
    bool Scrolls(const User& a_u)
    {
        if (!a_u.slate || a_u.phone || a_u.external || a_u.paused) return false;
        const int mode = a_u.tap ? a_u.tap : (a_u.why == Why::Typing && !a_u.sent) ? 2 : 1;
        return mode == 1;
    }
    bool Flag(const char* a_key, bool a_default);
    // 2.1.5: a live screen on whatever they hold out, whatever they do on it (the screen follows: LiveScreens' apps); with
    // the apps off, as 2.1.4 (scrolling only)
    void WantLive(const User& a_u, RE::Actor* a_actor)
    {
        if (!Flag("wcLiveApps", true)) {
            if (Scrolls(a_u)) LiveScreens::Want(a_actor, a_u.slate.get(), 99.0f, false);
            return;
        }
        if (a_u.paused || !DeviceOut(a_u, a_actor)) return;
        const float outFor = std::chrono::duration<float>(Clock::now() - a_u.started).count();
        if (a_u.phone) {
            const auto props = Poses::Props(a_actor);
            if (!props.empty()) LiveScreens::Want(a_actor, props.front(), outFor, true);
            return;
        }
        if (a_u.slate) LiveScreens::Want(a_actor, a_u.slate.get(), outFor, false);
    }

    // ---- Held still (2.0.0) -----------------------------------------------------------------------------------------
    // A phone pose is a full-body idle: an NPC whose AI walks or turns them while it plays slides along the ground or
    // spins on the spot, and their picture fails. While they hold the slate (any pose, for a post or a picture) they are
    // held where they stand, as Papyrus SetDontMove does, and kept facing the way they faced when it began; they turn
    // before the pose, never during it. The hold ends a moment after the pose does (the pose blends out first), and a
    // save made meanwhile releases them again once loaded (SaveStill / LoadStill).
    struct Still
    {
        RE::FormID fid = 0;
        float yaw = 0.0f;
        int refs = 0;
    };
    std::vector<Still> g_still;                                          // game thread
    std::vector<std::pair<RE::FormID, Clock::time_point>> g_unstill;     // released at that time (after the blend out)
    std::vector<RE::FormID> g_staleStill;                                // held when a save was made: released once seen

    void DontMove(RE::Actor* a_actor, bool a_on)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm || !a_actor) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);   // binds a script object to the actor if it has none
        if (!self.IsObject()) return;
        auto object = self.GetObject();
        if (!object) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        vm->DispatchMethodCall(object, "SetDontMove", RE::MakeFunctionArguments(static_cast<bool>(a_on)), none);
    }
    void HoldStill(RE::Actor* a_actor, bool a_on)
    {
        if (!a_actor) return;
        const auto fid = a_actor->GetFormID();
        auto it = std::find_if(g_still.begin(), g_still.end(), [&](const Still& s) { return s.fid == fid; });
        if (a_on) {
            std::erase_if(g_unstill, [&](const auto& p) { return p.first == fid; });   // held again before the last release
            if (it != g_still.end()) {
                ++it->refs;
                return;
            }
            g_still.push_back({ fid, a_actor->GetHeading(false), 1 });
            DontMove(a_actor, true);
            a_actor->StopMoving(0.0f);
            return;
        }
        if (it == g_still.end() || --it->refs > 0) return;
        g_still.erase(it);
        g_unstill.emplace_back(fid, Clock::now() + 600ms);
    }
    // Every frame: the held keep their heading (their AI may turn them toward someone), and releases fall due.
    void TendStill()
    {
        const auto now = Clock::now();
        for (const auto& s : g_still) {
            auto* a = RE::TESForm::LookupByID<RE::Actor>(s.fid);
            if (!a || !a->Is3DLoaded()) continue;
            float d = a->GetHeading(false) - s.yaw;
            while (d > RE::NI_PI) d -= RE::NI_TWO_PI;
            while (d < -RE::NI_PI) d += RE::NI_TWO_PI;
            if (std::abs(d) > 0.01f) a->SetHeading(s.yaw);
        }
        for (auto& [fid, at] : g_unstill) {
            if (now < at) continue;
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid)) DontMove(a, false);
            fid = 0;
        }
        std::erase_if(g_unstill, [](const auto& p) { return p.first == 0; });
        for (auto& fid : g_staleStill) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid)) {
                DontMove(a, false);
                logger::debug("Slate: {} let go (held when the game was saved)", Util::GameText(a->GetDisplayFullName()));
            }
            fid = 0;
        }
        std::erase_if(g_staleStill, [](RE::FormID f) { return f == 0; });
    }

    std::mutex g_mx;                  // g_plans (any thread)
    std::vector<Plan> g_plans;
    std::vector<User> g_users;        // game thread
    std::map<std::string, Clock::time_point> g_lastUse;   // game thread
    std::atomic<bool> g_worldReady{ false };
    RE::NiPointer<RE::NiNode> g_model;   // the loaded mesh, cloned for each user
    bool g_modelTried = false;
    RE::TESIdleForm* g_readIdle = nullptr;
    bool g_idleTried = false;
    bool g_soundTried = false;
    // the mesh's own size: 2.1.3 a phone's shape, 8 x 16.6 units (12 x 17 before: matched to a phone by size it came out
    // wider than the phone and went through the fingers round it)
    constexpr float kSlateRadius = 9.21f;
    // 2.1.3: its cameras' lights (tools/slate/make_slate.cpp): the front one beside the front camera in the island at the
    // top of the screen, the rear one on the camera island on the back, beside the lenses
    constexpr RE::NiPoint3 kFlashFront{ 0.45f, 7.32f, 0.61f };
    constexpr RE::NiPoint3 kFlashRear{ 3.0f, 6.95f, -0.70f };
    std::map<RE::FormID, std::string> g_lastPhoto;   // game thread: each NPC's last picture, kept on their device's screen (1.17.0)
    std::mutex g_photoKeepMx;
    std::unordered_set<std::string> g_photoKeepLeaves;   // 2.9.6: lower-case leaf names of active g_lastPhoto entries
    void SyncPhotoKeep()
    {
        std::unordered_set<std::string> next;
        next.reserve(g_lastPhoto.size());
        for (const auto& [fid, tex] : g_lastPhoto) {
            const auto pos = tex.find_last_of("\\/");
            const auto leaf = pos == std::string::npos ? tex : tex.substr(pos + 1);
            if (!leaf.empty()) next.insert(Util::Lower(leaf));
        }
        std::scoped_lock lock(g_photoKeepMx);
        g_photoKeepLeaves = std::move(next);
    }
    struct TestSound   // 2.1.7: the menu's "Hear them" (game thread)
    {
        Clock::time_point at;
        const char* what;
        float volume;
    };
    std::vector<TestSound> g_test;

    // The device's light (1.17.0): a point light under the device, so it goes where the device goes, added to the
    // scene the way light mods add theirs (no shadows, never faded out). Game thread.
    int Num(const char* a_key, int a_default, int a_lo, int a_hi);
    bool Flag(const char* a_key, bool a_default);
    RE::NiPoint3 Unit(const RE::NiPoint3& a, const RE::NiPoint3& a_else);
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b);

    // 2.0.5: the light's visible source, a small glowing dot with a soft halo (meshes/Oculory/devicelamp.nif, made by
    // tools/slate/make_lamp.cpp). Since 2.0.0 the light is a soft fill spread wide, which lights the face evenly but
    // left nothing on the device to show it was on (1.17.0's short, bright light had lit the device and the hand).
    // On the slate: on the top edge of its face for the screen side (its halo shows over the edge from behind too), on
    // the back near the top for a photo. On EnaPoser's phone: on its back for a photo; on the screen side the screen is
    // the light, as on a real phone.
    // EnaPoser's phones (2.0.0): each mesh holds its screen at its own angle in its model (the vertices are authored that
    // way), so the slate takes the angle of the one the pose carries. Which one it is shows by where its screen's middle
    // sits in the model (the "Picture" shape's stored bound). Measured from each mesh's "Picture" shape: its short side
    // (across), long side toward the end away from the grip (up), the way it faces, and its middle. 1.17.0 turned the
    // slate's screen to the face once, as the prop appeared, while the pose was still blending in: it came out edge-on.
    struct PhoneAxes
    {
        const char* mesh;
        RE::NiPoint3 across, up, face, middle;
    };
    constexpr PhoneAxes kPhones[] = {
        { "DovaPhoneCamera", { -0.8931f, -0.3114f, -0.3248f }, { -0.4186f, 0.3103f, 0.8535f }, { -0.1650f, 0.8982f, -0.4074f }, { -4.6502f, 4.6341f, 6.9548f } },
        { "DovaPhoneCameraL", { 0.9028f, -0.3875f, -0.1865f }, { 0.3315f, 0.9034f, -0.2720f }, { 0.2739f, 0.1837f, 0.9440f }, { 2.2661f, 3.9901f, -0.8654f } },
        { "DovaPhoneCameraL2", { 0.8462f, -0.4862f, -0.2181f }, { 0.4218f, 0.8612f, -0.2835f }, { 0.3257f, 0.1479f, 0.9338f }, { 4.2735f, 4.5803f, -1.3085f } },
        { "DovaPhoneLine", { 0.9011f, -0.3315f, -0.2795f }, { 0.2312f, 0.9126f, -0.3371f }, { 0.3668f, 0.2392f, 0.8990f }, { 1.4782f, 2.4040f, 0.1689f } },
        { "DovaPhoneLine2", { 0.4819f, -0.3145f, -0.8179f }, { 0.3952f, 0.9110f, -0.1174f }, { 0.7820f, -0.2667f, 0.5633f }, { 0.3324f, 1.9148f, 2.3998f } },
        { "DovaPhoneTalk/Suika/X", { 0.8868f, -0.3772f, -0.2671f }, { 0.2981f, 0.9084f, -0.2933f }, { 0.3533f, 0.1805f, 0.9179f }, { 1.9196f, 2.4106f, 0.0912f } },
    };
    const PhoneAxes* PhoneOf(RE::NiAVObject* a_prop)
    {
        auto* node = a_prop ? a_prop->AsNode() : nullptr;
        auto* picture = node ? node->GetObjectByName("Picture") : nullptr;
        if (!picture || picture->worldBound.radius <= 0.0f) return nullptr;
        const auto local = a_prop->world.Invert() * picture->worldBound.center;   // the screen's middle in the model
        const PhoneAxes* best = nullptr;
        float bestD = 1.5f;
        for (const auto& p : kPhones) {
            const float d = local.GetDistance(p.middle);
            if (d < bestD) bestD = d, best = &p;
        }
        return best;
    }

    // 2.6.0: its screen in the world: the middle and the way it looks. Until 2.5.0 the right-hand phone's angle stood for
    // every one of them, and the mesh's own middle (the grip in the hand) for the screen's.
    struct PhoneScreen { RE::NiPoint3 at, normal; };
    std::optional<PhoneScreen> ScreenOf(RE::NiAVObject* a_prop)
    {
        const auto* p = PhoneOf(a_prop);
        if (!p) return std::nullopt;
        const auto n = a_prop->world.rotate * p->face;
        return PhoneScreen{ a_prop->world * p->middle, n / std::max(1e-4f, n.Length()) };
    }
    // Its cameras (2.6.0, measured from the same meshes): the rear one's light under the lens, the front one above the screen.
    RE::NiPoint3 PhoneFlash(const PhoneAxes& a_p, bool a_rear) { return a_rear ? a_p.middle + a_p.across * 1.6f + a_p.up * 3.0f - a_p.face * 0.6f : a_p.middle + a_p.up * 6.3f + a_p.face * 0.1f; }

    RE::NiPointer<RE::NiNode> g_lampModel;
    bool g_lampTried = false;
    RE::NiNode* LampModel()
    {
        if (g_lampModel || g_lampTried) return g_lampModel.get();
        g_lampTried = true;
        RE::BSModelDB::DBTraits::ArgsType args{};
        RE::BSModelDB::Demand("Oculory\\devicelamp.nif", g_lampModel, args);
        if (!g_lampModel) RE::BSModelDB::Demand("Meshes\\Oculory\\devicelamp.nif", g_lampModel, args);
        logger::info("Slate: the device lamp's mesh {}", g_lampModel ? "is loaded" : "could not be loaded");
        return g_lampModel.get();
    }
    void LampOn(User& a_u, RE::NiNode* a_node)
    {
        if (a_u.lamp || !a_node || !Flag("wcDeviceLamp", true)) return;
        if (a_u.phone && !a_u.lightOut) return;   // the phone's screen is its light
        auto* model = LampModel();
        auto* cloned = model ? model->Clone() : nullptr;
        RE::NiPointer<RE::NiAVObject> lamp(cloned ? cloned->AsNode() : nullptr);
        if (!lamp) return;
        lamp->name = "OculoryLamp";
        RE::NiTransform t;
        if (a_u.phone) {   // its measured screen normal; the lamp faces out of the back
            const RE::NiPoint3 z = kPhones[0].face * -1.0f;   // (a hovering phone is always that mesh)
            const auto x = Unit(Cross(RE::NiPoint3{ 0.0f, 0.0f, 1.0f }, z), RE::NiPoint3{ 1.0f, 0.0f, 0.0f });
            const auto y = Cross(z, x);
            for (int r = 0; r < 3; ++r) {
                t.rotate.entry[r][0] = r == 0 ? x.x : r == 1 ? x.y : x.z;
                t.rotate.entry[r][1] = r == 0 ? y.x : r == 1 ? y.y : y.z;
                t.rotate.entry[r][2] = r == 0 ? z.x : r == 1 ? z.y : z.z;
            }
            t.translate = PhoneFlash(kPhones[0], true);
            t.scale = 0.55f;
        } else if (a_u.lightOut) {   // the rear camera's light, facing away
            t.rotate.entry[0][0] = -1.0f;
            t.rotate.entry[2][2] = -1.0f;
            t.translate = kFlashRear + RE::NiPoint3{ 0.0f, 0.0f, -0.08f };
        } else {                     // the front camera's light, above the screen
            t.translate = kFlashFront + RE::NiPoint3{ 0.0f, 0.0f, 0.08f };
        }
        lamp->local = t;
        a_node->AttachChild(lamp.get(), true);
        RE::NiUpdateData ud{};
        lamp->Update(ud);
        a_u.lamp = lamp;
    }
    void LampOff(User& a_u)
    {
        if (!a_u.lamp) return;
        if (auto* parent = a_u.lamp->parent) parent->DetachChild(a_u.lamp.get());
        a_u.lamp.reset();
    }
    // 2.1.3: the slate's camera lights glow while lit: 1 the front one, 2 the rear one, 0 neither.
    void FlashGlow(RE::NiNode* a_slate, int a_which)
    {
        if (!a_slate) return;
        if (auto* f = a_slate->GetObjectByName("SlateFlashFrontLit")) f->SetAppCulled(a_which != 1);
        if (auto* r = a_slate->GetObjectByName("SlateFlashRearLit")) r->SetAppCulled(a_which != 2);
    }

    void LightOn(User& a_u)
    {
        if (a_u.light || !a_u.slate || a_u.lightK <= 0.0f) return;   // lightK 0: the light misfired
        auto* ssn = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
        auto* node = a_u.slate->AsNode();
        auto* light = ssn && node ? RE::NiPointLight::Create() : nullptr;
        if (!light) return;
        // A soft fill, not a spot (2.0.0): dim and spread wide, so a face a forearm away is lifted evenly instead of
        // burnt white (1.17.0's was bright and short, and the picture's brightening came on top: about 300 to 400% on
        // this scale). Its strength is what the device's metering chose when the light was asked for (Meter).
        constexpr float kFill = 0.675f;   // 100%
        auto& d = light->GetLightRuntimeData();
        d.ambient = { 0.0f, 0.0f, 0.0f };
        d.diffuse = { 0.80f, 0.76f, 0.69f };   // a warm white
        d.radius = { 520.0f, 520.0f, 520.0f };
        d.fade = kFill * a_u.lightK;
        light->SetLightAttenuation(520.0f);
        // the slate's screen faces its +Z, EnaPoser's phone's its measured normal
        const RE::NiPoint3 n = a_u.phone ? kPhones[0].face : RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
        light->local.translate = n * (a_u.lightOut ? -18.0f : 18.0f);
        light->local.translate += a_u.phone ? PhoneFlash(kPhones[0], a_u.lightOut) : a_u.lightOut ? kFlashRear : kFlashFront;   // 2.1.3: from that camera's light
        FlashGlow(node, a_u.phone ? 0 : a_u.lightOut ? 2 : 1);
        node->AttachChild(light, true);
        RE::NiUpdateData ud{};
        light->Update(ud);
        ssn->AddLight(light);
        a_u.light.reset(light);
        LampOn(a_u, node);
        logger::debug("Slate: {}'s device light is on ({}, darkness {:.2f}, strength {:.0f}%{})", a_u.name,
            a_u.lightOut ? "the back" : "the screen side", a_u.lightDark, a_u.lightK * 100.0f,
            a_u.lightMiss.empty() ? "" : ", metered " + std::string(a_u.lightMiss == "strong" ? "too strong" : "too weak"));
    }
    void LightOff(User& a_u)
    {
        LampOff(a_u);
        if (a_u.slate) FlashGlow(a_u.slate->AsNode(), 0);
        if (!a_u.light) return;
        if (auto* ssn = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0]) ssn->RemoveLight(a_u.light.get());
        if (auto* parent = a_u.light->parent) parent->DetachChild(a_u.light.get());
        a_u.light.reset();
    }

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
    bool On() { return Flag("wcSlate", true) && Config::Get("worldChat") != json(false); }
    // wcDevicePhone: EnaPoser's smartphone (its poses' own prop) instead of the slate, when EnaPoser is installed.
    bool PhoneMode() { return Flag("wcDevicePhone", false) && !Poses::EnaPoses(Poses::Use::Typing, true).empty(); }

    float Len(const RE::NiPoint3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
    RE::NiPoint3 Unit(const RE::NiPoint3& a, const RE::NiPoint3& a_else = { 0.0f, 0.0f, 1.0f })
    {
        const float l = Len(a);
        return l > 1e-5f ? RE::NiPoint3{ a.x / l, a.y / l, a.z / l } : a_else;
    }
    RE::NiPoint3 Cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    float Dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    RE::NiNode* Model()
    {
        if (g_model || g_modelTried) return g_model.get();
        g_modelTried = true;
        RE::BSModelDB::DBTraits::ArgsType args{};
        auto err = RE::BSModelDB::Demand("Oculory\\resonanceslate.nif", g_model, args);
        if (!g_model) err = RE::BSModelDB::Demand("Meshes\\Oculory\\resonanceslate.nif", g_model, args);
        logger::info("Slate: the mesh {}", g_model ? "is loaded" : std::format("could not be loaded (error {})", static_cast<int>(err)));
        return g_model.get();
    }

    // The game's standing book-reading idle, found once among all forms by its editor ID (idles keep theirs).
    RE::TESIdleForm* ReadIdle()
    {
        if (g_readIdle || g_idleTried) return g_readIdle;
        g_idleTried = true;
        auto [map, lock] = RE::TESForm::GetAllForms();
        RE::BSReadLockGuard guard(lock);
        if (map) {
            for (auto& [id, form] : *map) {
                auto* idle = form ? form->As<RE::TESIdleForm>() : nullptr;
                if (idle && _stricmp(idle->GetFormEditorID(), "IdleBook_Reading") == 0) {
                    g_readIdle = idle;
                    break;
                }
            }
        }
        logger::info("Slate: the book-reading idle {}", g_readIdle ? "is found" : "was not found (the slate goes in the hand)");
        return g_readIdle;
    }

    // A sound file at an NPC (the audio manager is asked once which spelling of the path it takes).
    // 2.1.4: device sounds are heard within wcSoundReach (210 units, 3 m) of you, fading with distance to a whisper at
    // its edge; the game's 3D model (heard up to some 1400 units) only places them. 2.1.3 played them to 19 m, so taps
    // seemed to come from people nowhere near a device.
    float SoundReach() { return static_cast<float>(Num("wcSoundReach", 210, 70, 1400)); }
    float SoundGain(float a_d, float a_reach)
    {
        const float nearD = std::min(35.0f, a_reach * 0.25f);
        const float t = std::clamp((a_d - nearD) / std::max(a_reach - nearD, 1.0f), 0.0f, 1.0f);
        return 0.18f + 0.82f * std::pow(1.0f - t, 1.4f);   // 2.6.0: half as loud half way (a quarter before, on top of the game's own fading)
    }
    RE::NiAVObject* SoundNode(RE::Actor* a_actor)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return nullptr;
        auto* at = root->GetObjectByName("NPC R Hand [RHnd]");
        if (!at) at = root->GetObjectByName("NPC Head [Head]");
        return at ? at : root;
    }
    RE::NiPoint3 Ear()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        RE::NiPoint3 ear = player ? player->GetPosition() : RE::NiPoint3{};
        if (auto* cam = RE::PlayerCamera::GetSingleton(); cam && cam->cameraRoot) ear = cam->cameraRoot->world.translate;
        return ear;
    }
    // Sounds playing at NPCs: their loudness follows the distance while they play (either of you may move), and one
    // carried out of earshot fades out.
    void TendHeard()
    {
        if (g_voices.empty()) return;
        const float reach = SoundReach();
        const auto ear = Ear();
        const auto now = Clock::now();
        for (auto it = g_voices.begin(); it != g_voices.end();) {
            auto& v = it->second;
            if (now >= v.until + 2s) {
                it = g_voices.erase(it);
                continue;
            }
            if (now < v.until && it->first != 0x14 && v.handle.IsValid()) {
                auto* at = SoundNode(RE::TESForm::LookupByID<RE::Actor>(it->first));
                const float d = at ? at->world.translate.GetDistance(ear) : 1.0e9f;
                if (d > reach * 1.05f) {
                    v.handle.FadeOutAndRelease(80);
                    v.until = now;
                } else {
                    v.handle.SetVolume(std::clamp(v.base * SoundGain(d, reach), 0.0f, 1.0f));
                }
            }
            ++it;
        }
    }

    // 2.1.7: each of the device's sounds comes in four (Sound/FX/Oculory/device, tools/slate/make_sounds.py), rolled by the
    // shares set in the menu (25 each by default; only how they compare counts, and one kind all at 0 is silent). Taps are
    // rolled once each time a device comes out, typing once a post, the camera and "sent" each time.
    struct SoundKind
    {
        const char* what;
        std::array<std::pair<const char*, const char*>, 4> choices;   // its name, its share's setting
    };
    constexpr std::array<SoundKind, 4> kSounds{ {
        { "typing", { { { "round", "wcTypingRound" }, { "light", "wcTypingLight" }, { "deep", "wcTypingDeep" }, { "android", "wcTypingAndroid" } } } },
        { "tap", { { { "round", "wcTapRound" }, { "light", "wcTapLight" }, { "deep", "wcTapDeep" }, { "android", "wcTapAndroid" } } } },
        { "camera", { { { "warm", "wcCameraWarm" }, { "soft", "wcCameraSoft" }, { "clear", "wcCameraClear" }, { "android", "wcCameraAndroid" } } } },
        { "sent", { { { "muted", "wcSentMuted" }, { "android", "wcSentAndroid" }, { "velvet", "wcSentVelvet" }, { "bubbles", "wcSentBubbles" } } } },
    } };
    constexpr float kTypingAt = 0.43f, kKeyAt = 0.5f, kTapAt = 0.55f, kCameraAt = 0.65f, kSentAt = 0.35f;   // the files are written loud
    std::string RollSound(std::string_view a_what)   // game thread; "" for silence
    {
        static std::mt19937 s_rng{ std::random_device{}() };
        for (const auto& k : kSounds) {
            if (a_what != k.what) continue;
            std::array<int, 4> share{};
            int all = 0;
            for (std::size_t i = 0; i < share.size(); ++i) all += share[i] = Num(k.choices[i].second, 25, 0, 100);
            if (all <= 0) return {};
            int at = std::uniform_int_distribution<int>(0, all - 1)(s_rng);
            for (std::size_t i = 0; i < share.size(); ++i) {
                if (at < share[i]) return std::format("device\\{}_{}.wav", k.what, k.choices[i].first);
                at -= share[i];
            }
        }
        return {};
    }

    void RollFor(User& a_u)   // the taps' sound once a time out, the typing's once a post
    {
        if (!a_u.rolled) a_u.rolled = true, a_u.tapFile = RollSound("tap");
        const bool post = a_u.why == Why::Typing && !a_u.sent;
        if (!a_u.rolledTyping) a_u.rolledTyping = true, a_u.typingFile = RollSound("typing");
        else if (!post && a_u.posting) a_u.rolledTyping = false;   // that post is out: the next has its own
        a_u.posting = post;
    }

    bool PlayAt(RE::BSSoundHandle& a_handle, const std::string& a_file, RE::Actor* a_actor, float a_volume, float* a_base = nullptr)
    {
        if (!Flag("wcSlateSound", true)) return false;
        if (!a_actor || a_file.empty()) return false;
        // 2.1.1: Util::SoundFromFile (data-relative, priority 128): 2.1.0's "Data\\Sound\\..." at priority 0 gave a
        // valid handle that never sounded
        const bool ok = Util::SoundFromFile(a_handle, std::string("Sound\\FX\\Oculory\\") + a_file);
        if (!g_soundTried) {
            g_soundTried = true;
            logger::info("Slate: sounds {}", ok ? "play from Sound\\FX\\Oculory" : "could not be played");
        }
        if (!ok) return false;
        // 2.1.2: each device's sound from where it is (their hand), fading with distance through a 3D output model; the
        // player's own (the menu's test, their shutter) stays flat. Out of earshot it is not played at all.
        float distanceGain = 1.0f;
        auto* player = RE::PlayerCharacter::GetSingleton();
        const bool atNpc = a_actor != player;
        if (atNpc) {
            auto* at = SoundNode(a_actor);
            if (!at) return false;
            const float reach = SoundReach();   // 2.1.4: 3 m by default, fading (SoundGain)
            const float d = at->world.translate.GetDistance(Ear());
            if (d > reach) return false;
            Util::Spatial(a_handle, at);
            distanceGain = SoundGain(d, reach);
        }
        // 2.0.5: Device sounds volume (wcSlateVolume), and the first plays of each sound in the log ("never hear typing
        // or the shutter": the files were also made louder, about 8 to 11 dB)
        const float base = std::clamp(a_volume * static_cast<float>(Num("wcSlateVolume", 100, 10, 200)) / 100.0f, 0.0f, 1.0f);
        const float volume = std::clamp(base * distanceGain, 0.0f, 1.0f);
        a_handle.SetVolume(volume);
        const bool played = a_handle.Play();
        if (a_base) *a_base = base;
        static std::map<std::string, int> s_logged;
        if (s_logged[a_file]++ < 2) {
            logger::info("Slate: {} at {} ({:.0f}% volume): {}", a_file, Util::GameText(a_actor->GetDisplayFullName()), volume * 100.0f,
                played ? "playing" : "the audio manager would not play it");
            if (played) {   // 2.1.1: and whether it is still sounding a moment later (a file that never loaded is not)
                Util::Spawn("Slate sound check", [handle = a_handle, file = a_file]() {
                    std::this_thread::sleep_for(std::chrono::milliseconds(150));
                    Util::RunOnGameThread([handle, file]() {
                        logger::info("Slate: {} {} 150 ms later", file, handle.IsPlaying() ? "is sounding" : "is not sounding (its file did not load)");
                    });
                });
            }
        }
        return played;
    }
    // How long a device sound lasts (its file: 16-bit mono at 44.1 kHz).
    float SecondsOf(const std::string& a_file)
    {
        static std::map<std::string, float> s_known;
        if (const auto it = s_known.find(a_file); it != s_known.end()) return it->second;
        std::error_code ec;
        const auto size = std::filesystem::file_size("Data\\Sound\\FX\\Oculory\\" + a_file, ec);
        return s_known[a_file] = ec || size <= 44 ? 0.5f : static_cast<float>(size - 44) / 88200.0f;
    }
    // Game thread: a sound from this person's device; false when it is still busy with the last one (or silent, or too far).
    bool Say(RE::Actor* a_actor, const std::string& a_file, float a_volume, bool a_cuts = false, bool a_clip = false)
    {
        if (!a_actor || a_file.empty()) return false;
        auto& v = g_voices[a_actor->GetFormID()];
        const auto now = Clock::now();
        if (now < v.until && !a_cuts) return false;
        if (v.handle.IsValid() && (now < v.until || v.handle.IsPlaying())) v.handle.Stop();
        v.handle = RE::BSSoundHandle{};
        v.cuts = a_cuts, v.clip = a_clip;
        const bool played = PlayAt(v.handle, a_file, a_actor, a_volume, &v.base);
        float seconds = SecondsOf(a_file);
        if (a_file.find("key_") != std::string::npos) seconds = std::min(seconds, 0.1f);   // 2.6.0: a key's tail gives way to the next key, which was left out before
        v.until = played ? now + std::chrono::milliseconds(static_cast<int>(seconds * 1000.0f)) : now;
        return played;
    }
    // One key press of the typing sound rolled for a post ("device\\typing_round.wav": key_round_1 to 6), never the same
    // twice running.
    std::string KeyOf(const std::string& a_typing)
    {
        const auto from = a_typing.find("typing_"), to = a_typing.rfind(".wav");
        if (from == std::string::npos || to == std::string::npos || to <= from + 7) return {};
        static std::mt19937 s_rng{ std::random_device{}() };
        static int s_last = 0;
        int k = std::uniform_int_distribution<int>(1, 5)(s_rng);
        if (k >= s_last) ++k;
        s_last = k;
        return std::format("device\\key_{}_{}.wav", a_typing.substr(from + 7, to - from - 7), k);
    }

    // 2.2.1, game thread, every frame: whether one of the pose's fingertips has just come down on the screen of the device
    // in it, by how far each is off the screen's plane (TapSense.h). Only fingers over the device count.
    bool FingerLands(User& a_u, RE::Actor* a_actor)
    {
        auto* root = a_actor->Get3D(false);
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!root || !player || a_actor->GetPosition().GetDistance(player->GetPosition()) > SoundReach() * 2.0f) return false;   // out of earshot
        RE::NiPoint3 at, normal;
        if (a_u.slate) {
            at = a_u.slate->world.translate;
            normal = Unit(a_u.slate->world.rotate * RE::NiPoint3{ 0.0f, 0.0f, 1.0f });
        } else {   // EnaPoser's phone itself (ScreenToFace)
            bool found = false;
            for (auto* p : Poses::Props(a_actor)) {
                const auto sc = ScreenOf(p);
                if (!sc) continue;
                at = sc->at;
                normal = sc->normal;
                found = true;
                break;
            }
            if (!found) return false;
        }
        static const std::array<RE::BSFixedString, 6> kTips{ "NPC L Finger02 [LF02]", "NPC L Finger12 [LF12]", "NPC L Finger22 [LF22]", "NPC R Finger02 [RF02]", "NPC R Finger12 [RF12]",
            "NPC R Finger22 [RF22]" };
        const double t = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
        const float scale = std::max(0.3f, root->world.scale);
        bool lands = false;
        for (std::size_t i = 0; i < kTips.size(); ++i) {
            const auto* tip = root->GetObjectByName(kTips[i]);
            if (!tip) continue;
            const auto d = tip->world.translate - at;
            const float off = Dot(d, normal) / scale;
            const float across = std::sqrt(std::max(0.0f, Dot(d, d) - off * off * scale * scale)) / scale;
            if (across > 9.0f || off < -1.5f || off > 5.0f) continue;   // not over the screen
            if (a_u.taps[i].Step(t, off)) lands = true;
        }
        return lands;
    }

    // 2.8.0, game thread, every frame: their eyes on the device in their hand. They look up only while nothing is typed,
    // scrolled, tapped or photographed, and nothing is about to be: a glance now and then, more of them on the move; talked
    // to, the finger rests and they look at whoever it is most of the time. (Until 2.7.2 the glances went by the clock alone,
    // and whatever the game or SkyrimNet had them look at came before the device.)
    void Gaze(User& a_u, RE::Actor* a_actor, Clock::time_point a_now)
    {
        if (a_u.showing) return;   // ShowPhone directs gaze toward the viewer instead of the phone's back
        const bool typing = (a_u.tap ? a_u.tap : a_u.why == Why::Typing && !a_u.sent ? 2 : 1) == 2;
        bool up = false;
        if (typing || a_u.external) {
            a_u.glanceTo = {};
        } else {
            const bool talk = Sandbox::InTalk(a_actor), moving = a_actor->IsMoving();
            if (talk && a_now >= a_u.restAt) {
                a_u.restAt = a_now + 4s;
                LiveScreens::Rests(a_u.name, 6.0f);
            }
            if (a_now < a_u.glanceTo) {
                up = true;
            } else if (a_now >= a_u.glanceNext) {
                const float whim = static_cast<float>((a_u.fid * 2654435761u + static_cast<std::uint32_t>(a_now.time_since_epoch().count() >> 20)) % 1000u) / 1000.0f;
                // 2.9.8: Calm, infrequent glances (never flipping up/down every 0.8s during tavern chatter -> zero nodding!)
                const float len = talk ? 3.2f + 1.8f * whim : 1.6f;
                const auto live = LiveScreens::Quiet(a_actor, len + 0.3f);
                if (live ? *live : Poses::TapQuiet(a_actor, len + 0.3f)) {
                    up = true;
                    const auto secs = [](float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); };
                    a_u.glanceTo = a_now + secs(len);
                    a_u.glanceNext = a_u.glanceTo + secs(talk ? 12.0f + 8.0f * whim : moving ? 10.0f + 8.0f * whim : 24.0f + 18.0f * whim);
                }
            }
        }
        if (up) return;   // the game turns their head
        auto at = a_u.slate->world.translate;
        // 2.9.6: Feed vanilla headtracking a matched-pitch target (~maxDownDeg below eye level, 65 u ahead along the phone's
        // bearing) so vanilla AI headtracking & TDM agree with ArmPose::Look within ~2 deg instead of pulling the head
        // +50 deg sideways/up (v2.9.5) or -55 deg down (v2.9.4) and causing nodding!
        auto ht = at;
        if (a_u.arm) {
            if (auto* root = a_actor->Get3D(false)) {
                if (auto* head = root->GetObjectByName("NPC Head [Head]")) {
                    const float s = std::clamp(head->world.scale, 0.3f, 3.0f);
                    const RE::NiPoint3 eye{ head->world.translate.x, head->world.translate.y, head->world.translate.z + 3.0f * s };
                    const float dx = at.x - eye.x, dy = at.y - eye.y;
                    const float hDist = std::hypot(dx, dy);
                    const auto maxDownV = Config::Get("wcGazeHeadMaxDown");
                    const float maxDownDeg = std::clamp(maxDownV.is_number() ? static_cast<float>(maxDownV.get<double>()) : 26.0f, 10.0f, 45.0f);
                    const float targetDist = std::max(hDist, 65.0f * s);
                    if (hDist > 1.0f) {
                        ht.x = eye.x + (dx / hDist) * targetDist;
                        ht.y = eye.y + (dy / hDist) * targetDist;
                    }
                    ht.z = eye.z - std::tan(maxDownDeg * 0.0174532925f) * targetDist;
                }
            }
        }
        if (auto* process = a_actor->GetActorRuntimeData().currentProcess) process->SetHeadtrackTarget(a_actor, ht);
        Poses::GazeAt(a_actor, at);
    }

    // 2.6.1: what the game (or a mod) has put into their hands: a flagon, bread, a book, a broom. Wherever it hangs: anything
    // drawn under a hand's bones or under an AnimObject node of any name. 2.6.0 looked at four nodes and the weapon's, and a
    // flagon hung elsewhere stayed in the hand beside the device. Not among it: the device itself, a shield on the arm, and
    // what is as small as a ring.
    std::vector<RE::BSGeometry*> InTheirHands(RE::Actor* a_actor)
    {
        std::vector<RE::BSGeometry*> out;
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        if (!root) return out;
        auto* left = a_actor->GetEquippedObject(true);
        const bool shield = left && left->Is(RE::FormType::Armor);
        const std::function<void(RE::NiAVObject*, bool, int)> look = [&](RE::NiAVObject* a_o, bool a_hand, int a_depth) {
            if (!a_o || a_depth > 60) return;
            const char* raw = a_o->name.c_str();
            const std::string_view name(raw ? raw : "");
            if (name.starts_with("Oculory") || (shield && name == "SHIELD") || (a_hand && PhoneOf(a_o))) return;
            if (auto* geom = a_o->AsGeometry()) {
                if (a_hand && geom->worldBound.radius > 1.6f) out.push_back(geom);
                return;
            }
            auto* node = a_o->AsNode();
            if (!node) return;
            const bool hand = a_hand || name == "NPC L Hand [LHnd]" || name == "NPC R Hand [RHnd]" || name.starts_with("AnimObject");
            for (auto& c : node->GetChildren()) look(c.get(), hand, a_depth + 1);
        };
        look(root, false, 0);
        return out;
    }
    bool Shown(RE::NiAVObject* a_o, RE::NiAVObject* a_root)
    {
        for (; a_o && a_o != a_root; a_o = a_o->parent) if (a_o->GetAppCulled()) return false;
        return true;
    }
    bool TorchInHand(RE::Actor* a_actor)
    {
        auto* left = a_actor ? a_actor->GetEquippedObject(true) : nullptr;
        return left && left->Is(RE::FormType::Light);
    }
    // For a pose of the whole body, where the pose brings what it needs. (The arm alone hides what is there: Tuck.)
    bool HandsFull(RE::Actor* a_actor)
    {
        if (TorchInHand(a_actor)) return true;
        const auto things = InTheirHands(a_actor);
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        return std::any_of(things.begin(), things.end(), [&](RE::BSGeometry* g) { return Shown(g, root); });
    }
    // 2.6.1: out of sight while the device is in their hand, every frame (the animation may bring it, or another, any time),
    // and back when it is put away.
    void Tuck(User& a_u, RE::Actor* a_actor)
    {
        for (auto& g : a_u.tucked) g->SetAppCulled(true);   // (the game shows it again now and then)
        const auto now = Clock::now();
        if (now < a_u.tuckAt) return;
        a_u.tuckAt = now + 150ms;
        const bool first = a_u.tucked.empty();
        for (auto* g : InTheirHands(a_actor)) {
            if (g->GetAppCulled()) continue;
            g->SetAppCulled(true);
            if (std::none_of(a_u.tucked.begin(), a_u.tucked.end(), [&](const auto& t) { return t.get() == g; })) a_u.tucked.emplace_back(g);
        }
        if (first && !a_u.tucked.empty()) logger::debug("Slate: {} has something else in hand ({}): out of sight while the device is out", a_u.name, a_u.tucked.front()->name.c_str());
    }
    void Untuck(User& a_u)
    {
        for (auto& g : a_u.tucked) g->SetAppCulled(false);
        a_u.tucked.clear();
        a_u.tuckAt = {};
    }

    // Whether an NPC is free to take the slate out now (a_range: how far from the player at most).
    bool FreeNpc(RE::Actor* a_actor, float a_range)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !player || a_actor->IsDead() || !a_actor->Is3DLoaded() || a_actor->IsChild() || a_actor->IsInCombat()) return false;
        if (Util::Unavailable(a_actor)) return false;   // 2.1.4: asleep, out cold, paralysed, held captive
        if (a_actor->IsOnMount() || a_actor->IsMoving() || a_actor->GetOccupiedFurniture().get()) return false;
        const auto* state = a_actor->AsActorState();
        if (!state || state->IsWeaponDrawn() || state->IsSwimming() || state->IsBleedingOut() || state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return false;
        bool driven = false;
        if (a_actor->GetGraphVariableBool("bAnimationDriven", driven) && driven) return false;   // a scene's animation (OStim and the like)
        if (Scenes::In(a_actor)) return false;   // 2.0.9: in an OStim scene (only a scene's selfie takes the device there)
        if (Sandbox::AskedAway(a_actor)) return false;   // 2.1.7
        if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->speaker && topics->speaker.get().get() == a_actor) return false;
        if (a_actor->GetPosition().GetDistance(player->GetPosition()) > a_range) return false;
        return !HandsFull(a_actor);
    }

    // 2.0.9: free for the arm alone: as FreeNpc, but walking, running and sitting are fine (only the arm moves).
    constexpr float kFollowerLeft = 2000.0f;             // 2.1.1: a follower puts it away past this far from you (600 before)
    constexpr auto kPauseLimit = std::chrono::seconds(12);   // 2.1.1: an interruption longer than this puts it away

    // What keeps the arm from holding the device now (2.1.1: named, so the activity log says which); nullptr when free.
    // a_soft (when given) says whether it passes by itself: sitting down or getting up, a sprint, an animation that has
    // them for a moment. The rest (a fight, a weapon, water, a horse, a scene, being asked to) ends a hold.
    bool WorldBetween(RE::Actor* a_actor, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to);

    // Checks live skeleton posture (forward/backward/sideways lean, bent over, lying flat/on-side) and forward
    // obstacle clearance at phone height (plus waist/tabletop height when using lean-only furniture such as
    // tables, bars, counters, or railings, while still permitting upright back-to-wall leaning).
    const char* PostureBlock(RE::Actor* a_actor, bool a_seated, bool a_leanOnlyFurniture)
    {
        ArmPose::Body body{};
        body.scale = 0.0f;
        // 2.8.7: pass Poses::Gazing so Oculory's own head-down gaze never falsely triggers "they are bent over"
        if (const char* why = ArmPose::CheckPosture(a_actor, a_seated || a_leanOnlyFurniture, &body, Poses::Gazing(a_actor))) return why;
        if (body.scale <= 0.0f) return nullptr;
        const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
        const float s = body.scale;
        // 2.8.7: only block for a tight solid obstruction directly against the chest (15 u), or full 26 u + waist check on lean-only furniture
        const float fwdReach = a_leanOnlyFurniture ? 26.0f : 15.0f;
        const auto phoneFrom = body.chest + (body.fwd * 6.0f + up * 1.0f) * s;
        const auto phoneTo = body.chest + (body.fwd * fwdReach + up * 1.0f) * s;
        if (WorldBetween(a_actor, phoneFrom, phoneTo)) return "something is right in front of them";
        if (a_leanOnlyFurniture) {
            const auto waistFrom = body.chest + (body.fwd * 4.0f - up * 13.0f) * s;
            const auto waistTo = body.chest + (body.fwd * 28.0f - up * 13.0f) * s;
            if (WorldBetween(a_actor, waistFrom, waistTo)) return "they are leaning on something";
        }
        return nullptr;
    }

    const char* ArmBlock(RE::Actor* a_actor, float a_range, bool* a_soft = nullptr)
    {
        if (a_soft) *a_soft = false;
        const auto soft = [&](const char* a_why) {
            if (a_soft) *a_soft = true;
            return a_why;
        };
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !player || a_actor->IsDead() || !a_actor->Is3DLoaded()) return "they were gone";
        if (a_actor->IsChild()) return "a child";
        if (a_actor->IsInCombat()) return "they are in a fight";
        if (const char* why = Util::Unavailable(a_actor)) return why;   // 2.1.4: asleep, out cold, paralysed, held captive...
        if (a_actor->IsOnMount()) return "they got on a horse";
        const auto* state = a_actor->AsActorState();
        if (!state) return "no actor state";
        if (state->IsWeaponDrawn()) return "they drew a weapon";
        if (state->IsSwimming()) return "they are swimming";
        if (state->IsBleedingOut()) return "they are bleeding out";
        const bool scene = Scenes::In(a_actor);
        if (scene && !Scenes::MayHold(a_actor)) return "they are in a scene";   // in an OStim scene (2.6.1: with wcSceneArm they keep it, held out of the way)
        if (Sandbox::AskedAway(a_actor)) return "asked to put it away";   // 2.1.7: a talk alone does not (it did before)
        if (a_actor->GetPosition().GetDistance(player->GetPosition()) > a_range) return "too far from you";
        if (scene) return nullptr;   // 2.6.1: its animation has them all the while; the arm goes over it (Scenes::Hold)
        using Sit = RE::SIT_SLEEP_STATE;
        const auto sit = state->GetSitSleepState();
        if (sit == Sit::kWantToSleep || sit == Sit::kWaitingForSleepAnim || sit == Sit::kIsSleeping || sit == Sit::kWantToWake) return "they went to sleep";
        if (sit != Sit::kNormal && sit != Sit::kIsSitting) return soft("they sat down or got up");   // seated is fine
        if (state->IsSprinting()) return soft("they sprinted");
        bool driven = false;   // furniture or an idle marker taking them over (2.1.1: not while seated: a chair keeps it set)
        if (sit != Sit::kIsSitting && a_actor->GetGraphVariableBool("bAnimationDriven", driven) && driven) return soft("an animation had them");
        if (TorchInHand(a_actor)) return soft("their hands are full");   // 2.6.0 (2.6.1: a flagon and the like go out of sight instead: Tuck)
        bool leanOnly = false;
        if (auto furniture = a_actor->GetOccupiedFurniture().get()) {
            auto* base = furniture->GetBaseObject();
            auto* f = base ? base->As<RE::TESFurniture>() : nullptr;
            if (f) {
                using F = RE::TESFurniture::ActiveMarker;
                leanOnly = f->furnFlags.any(F::kCanLean) && !f->furnFlags.any(F::kCanSit);
            }
        }
        if (const char* why = PostureBlock(a_actor, sit == Sit::kIsSitting, leanOnly)) return soft(why);
        return nullptr;
    }
    bool FreeForArm(RE::Actor* a_actor, float a_range) { return ArmBlock(a_actor, a_range) == nullptr; }
    // wcArmHold: 0 off (a pose or nothing), 1 the arm alone when they cannot pose (walking, running, sitting), 2 always
    int ArmMode()
    {
        const auto v = Config::Get("wcArmHold");
        const auto m = v.is_string() ? Util::Lower(v.get<std::string>()) : std::string("auto");
        return m == "off" ? 0 : m == "always" ? 2 : 1;
    }

    RE::Actor* FindNear(const std::string& a_key)
    {
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists) return nullptr;
        for (auto& handle : lists->highActorHandles) {
            auto a = handle.get();
            if (Util::Gone(a.get())) continue;
            const char* raw = a->GetDisplayFullName();
            if (raw && *raw && Util::Lower(Util::GameText(raw)) == a_key) return a.get();
        }
        return nullptr;
    }

    // 2.8.7: stamp accurate previous-frame world transforms across the entire slate hierarchy so Skyrim's motion-vector
    // G-buffer (used by TAA / DLSS / DLSS 5 Neural Rendering) receives clean per-frame velocities instead of intermediate IK poses.
    void StampMotion(User& a_u)
    {
        if (!a_u.slate) return;
        const std::function<void(RE::NiAVObject*)> walk = [&](RE::NiAVObject* a_o) {
            if (!a_o) return;
            if (const auto it = a_u.prevWorld.find(a_o); it != a_u.prevWorld.end()) a_o->previousWorld = it->second;
            else a_o->previousWorld = a_o->world;   // first frame attached: zero velocity (no origin-teleport spike)
            a_u.prevWorld[a_o] = a_o->world;
            if (auto* node = a_o->AsNode()) {
                for (auto& c : node->GetChildren()) walk(c.get());
            }
        };
        walk(a_u.slate.get());
    }

    void Detach(User& a_u)
    {
        LightOff(a_u);
        if (a_u.slate && a_u.parent && a_u.slate->parent == a_u.parent.get()) a_u.parent->DetachChild(a_u.slate.get());
        a_u.slate.reset();
        a_u.parent.reset();
        a_u.prevWorld.clear();
    }

    // 2.1.3: the pose's own prop (EnaPoser's phone) stays hidden after the slate goes until the pose has let go of it: the
    // game drops a pose's AnimObject only when its animation ends, a moment after Poses::Stop, and showing it again at
    // once put the pose's phone in their hand where the slate had been (seen in a selfie: slate, then phone).
    std::vector<std::pair<RE::FormID, Clock::time_point>> g_unhide;   // game thread
    constexpr auto kUnhideAfter = 4s;   // a pose still holding its prop after this is not ours: it is shown again

    void TendUnhide(Clock::time_point a_now);

    void Finish(User& a_u, bool a_stopPose, const char* a_why = nullptr)
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_u.fid);
        if (!a_u.external && a_why) {   // 2.0.4: the activity log
            Activity::Note(a_u.name, std::format("put the slate away after {:.1f} s ({}{})", std::chrono::duration<float>(Clock::now() - a_u.started).count(), a_why,
                a_u.replays ? std::format(", the pose played again {} time(s)", a_u.replays) : std::string{}));
        }
        if (a_u.held) HoldStill(actor, false);   // 2.0.0: free to move a moment after the pose ends
        a_u.held = false;
        if (a_u.arm && actor) Poses::ReleaseArm(actor);   // 2.0.9: the arm eases back into what they are doing
        if (a_u.arm) a_stopPose = false;                  // and nothing of theirs is stopped (they may be walking)
        Hush(a_u, 200);
        Untuck(a_u);
        if (actor && actor->Is3DLoaded()) {
            Detach(a_u);
            if (a_stopPose) Poses::Stop(actor);
            if (!a_u.arm && !Poses::Props(actor).empty()) {   // (2.6.0: with the arm alone, a prop there is the game's: a flagon)
                Poses::HideProps(actor, true);
                std::erase_if(g_unhide, [&](const auto& e) { return e.first == a_u.fid; });
                g_unhide.emplace_back(a_u.fid, Clock::now());
            }
        } else {
            LightOff(a_u);
            a_u.slate.reset();
            a_u.parent.reset();
        }
        g_lastUse[a_u.key] = Clock::now();
        logger::debug("Slate: {} puts the slate away", a_u.name);
    }

    // Puts the slate where the pose's prop is (its screen to the face, its size), or in the right hand.
    bool Attach(User& a_u, RE::Actor* a_actor)
    {
        auto* model = Model();
        auto* root = a_actor->Get3D(false);
        if (!model || !root) return false;
        RE::NiAVObject* anchor = nullptr;
        RE::NiPoint3 center;
        float scale = 0.62f;
        const auto props = Poses::Props(a_actor);
        if (!props.empty()) {
            anchor = props.front();
            center = anchor->worldBound.radius > 0.5f ? anchor->worldBound.center : anchor->world.translate;
            scale = std::clamp(anchor->worldBound.radius / kSlateRadius, 0.45f, 1.4f);
        } else if (Clock::now() - (a_u.poseAt == Clock::time_point{} ? a_u.started : a_u.poseAt) > 1500ms) {
            anchor = root->GetObjectByName("NPC R Hand [RHnd]");
            if (!anchor) return false;
            a_u.how = How::Hand;
            const auto up = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
            center = anchor->world.translate + Unit(Eyes::Head(a_actor) - anchor->world.translate) * 3.0f + up * 4.0f;
        } else {
            return false;   // the pose's prop may still come
        }
        auto* parent = props.empty() ? anchor->AsNode() : anchor->parent;
        if (!parent) return false;
        auto* cloned = model->Clone();
        RE::NiPointer<RE::NiAVObject> slate(cloned ? cloned->AsNode() : nullptr);
        if (!slate) return false;
        slate->name = "OculorySlate";
        if (const auto* phone = props.empty() ? nullptr : PhoneOf(anchor)) {
            // On the phone's screen, at the phone's own angle: beside it under the pose's AnimObject node, which is what
            // the animation moves, so it follows the hand as the phone would.
            RE::NiTransform onPhone;
            const auto set = [&](int c, const RE::NiPoint3& v) {
                onPhone.rotate.entry[0][c] = v.x;
                onPhone.rotate.entry[1][c] = v.y;
                onPhone.rotate.entry[2][c] = v.z;
            };
            set(0, phone->across);
            set(1, phone->up);
            set(2, phone->face);
            onPhone.translate = phone->middle;
            onPhone.scale = scale / std::max(0.01f, anchor->world.scale);
            slate->local = anchor->local * onPhone;
            parent->AttachChild(slate.get(), true);
            RE::NiUpdateData ud{};
            slate->Update(ud);
            Poses::HideProps(a_actor, true);
            a_u.onProp = true;
            a_u.slate = slate;
            a_u.parent.reset(parent);
            a_u.prevWorld.clear();
            StampMotion(a_u);
            logger::debug("Slate: {} holds the slate (on EnaPoser's {}, size {:.2f})", a_u.name, phone->mesh, scale);
            return true;
        }
        // The screen (+Z) toward the face, upright (+Y) as the world's up allows.
        const auto head = Eyes::Head(a_actor);
        const auto z = Unit(head - center);
        auto y = RE::NiPoint3{ 0.0f, 0.0f, 1.0f } - z * Dot(RE::NiPoint3{ 0.0f, 0.0f, 1.0f }, z);
        y = Unit(y, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
        const auto x = Cross(y, z);
        RE::NiTransform world;
        world.rotate.entry[0][0] = x.x, world.rotate.entry[1][0] = x.y, world.rotate.entry[2][0] = x.z;
        world.rotate.entry[0][1] = y.x, world.rotate.entry[1][1] = y.y, world.rotate.entry[2][1] = y.z;
        world.rotate.entry[0][2] = z.x, world.rotate.entry[1][2] = z.y, world.rotate.entry[2][2] = z.z;
        world.translate = center;
        world.scale = scale;
        slate->local = parent->world.Invert() * world;
        parent->AttachChild(slate.get(), true);
        RE::NiUpdateData ud{};
        slate->Update(ud);
        Poses::HideProps(a_actor, true);
        a_u.onProp = !props.empty();
        a_u.slate = slate;
        a_u.parent.reset(parent);
        a_u.prevWorld.clear();
        StampMotion(a_u);
        logger::debug("Slate: {} holds the slate ({}, size {:.2f})", a_u.name, a_u.how == How::Hand ? "in the hand" : "in place of the pose's prop", scale);
        return true;
    }

    // The model-to-world turn for a hovering device: its screen toward a_look, its top up. The slate's screen faces +Z
    // with its top +Y from its middle; EnaPoser's phone lies at an angle in its mesh (as held in the hand), so its screen's
    // axes are given here (measured from its "Picture" shape: long side, short side, the way its face looks; its middle).
    RE::NiTransform HoverWorld(bool a_phone, const RE::NiPoint3& a_at, const RE::NiPoint3& a_look, float a_scale, const RE::NiPoint3& a_up = { 0.0f, 0.0f, 1.0f })
    {
        const auto z = Unit(a_look - a_at);
        auto y = a_up - z * Dot(a_up, z);
        y = Unit(y, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
        const auto x = Cross(y, z);
        RE::NiMatrix3 world;   // columns: where the model's screen axes go
        const auto set = [](RE::NiMatrix3& m, int c, const RE::NiPoint3& v) {
            m.entry[0][c] = v.x;
            m.entry[1][c] = v.y;
            m.entry[2][c] = v.z;
        };
        set(world, 0, x);
        set(world, 1, y);
        set(world, 2, z);
        RE::NiTransform t;
        t.scale = a_scale;
        if (!a_phone) {
            t.rotate = world;
            t.translate = a_at;
            return t;
        }
        const auto &across = kPhones[0].across, &up = kPhones[0].up, &face = kPhones[0].face;
        const RE::NiPoint3 middle{ -4.65f, 4.634f, 6.955f };
        RE::NiMatrix3 model;   // rows: the model's screen axes (its transpose turns them onto x, y, z)
        model.entry[0][0] = across.x, model.entry[0][1] = across.y, model.entry[0][2] = across.z;
        model.entry[1][0] = up.x, model.entry[1][1] = up.y, model.entry[1][2] = up.z;
        model.entry[2][0] = face.x, model.entry[2][1] = face.y, model.entry[2][2] = face.z;
        t.rotate = world * model;
        t.translate = a_at - (t.rotate * middle) * a_scale;
        return t;
    }

    // A hovering device for a posed selfie: the slate, or EnaPoser's phone with the smartphone as everyone's device.
    // a_hand (2.2.0): hung on that node (a hand), not on the body.
    bool AttachHover(User& a_u, RE::Actor* a_actor, RE::NiNode* a_hand = nullptr)
    {
        if (!a_u.hoverSet) return false;
        const bool phone = PhoneMode() && Poses::PhoneModel();
        auto* model = phone ? Poses::PhoneModel() : Model();
        auto* root = a_actor->Get3D(false);
        auto* parent = a_hand ? a_hand : root ? root->AsNode() : nullptr;
        if (!model || !parent) return false;
        auto* cloned = model->Clone();
        RE::NiPointer<RE::NiAVObject> device(cloned ? cloned->AsNode() : nullptr);
        if (!device) return false;
        device->name = "OculorySlate";
        a_u.hoverCur = a_u.hoverAt;
        device->local = parent->world.Invert() * HoverWorld(phone, a_u.hoverAt, a_u.hoverLook, phone ? 1.0f : 0.75f);
        parent->AttachChild(device.get(), true);
        RE::NiUpdateData ud{};
        device->Update(ud);
        a_u.slate = device;
        a_u.parent.reset(parent);
        a_u.phone = phone;
        a_u.prevWorld.clear();
        StampMotion(a_u);
        logger::debug("Slate: {}'s {} hovers in front of them", a_u.name, phone ? "phone" : "slate");
        return true;
    }

    // 2.0.5: a phone pose that leans back (on a wall that is not there: one of EnaPoser's two typing poses leaves the
    // NPC hanging at an angle wherever they stand). Once a pose has settled, the head's place against the feet says
    // whether it leans and which way, kept for the session per pose (in the NPC's own frame); a short ray behind the
    // shoulders says whether anything is there to lean on. A leaning pose with nothing behind is swapped for another,
    // and is played again only where something is behind them.
    std::map<std::string, RE::NiPoint3> g_leans;   // pose -> lean direction (x right, y forward), game thread
    std::optional<RE::NiPoint3> BoneAt(RE::Actor* a_actor, const char* a_name)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        auto* bone = root ? root->GetObjectByName(a_name) : nullptr;
        if (!bone) return std::nullopt;
        return bone->world.translate;
    }
    // The world in the way between two points (walls, rocks, furniture; not actors), by the game's line-of-sight layer.
    bool WorldBetween(RE::Actor* a_actor, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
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
    RE::NiPoint3 WorldDir(RE::Actor* a_actor, const RE::NiPoint3& a_local)
    {
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f }, right{ std::cos(yaw), -std::sin(yaw), 0.0f };
        return right * a_local.x + fwd * a_local.y;
    }
    // Something to lean on that way, at shoulder height (within about 45 cm of the shoulders).
    bool Backed(RE::Actor* a_actor, const RE::NiPoint3& a_localDir)
    {
        auto at = BoneAt(a_actor, "NPC Spine2 [Spn2]");
        if (!at) {
            at = a_actor->GetPosition();
            at->z += 100.0f;
        }
        const auto dir = WorldDir(a_actor, a_localDir);
        return WorldBetween(a_actor, *at - dir * 4.0f, *at + dir * 32.0f);
    }
    // The pose just measured: true when it leans with nothing behind (the caller plays another).
    bool LeansOnNothing(User& a_u, RE::Actor* a_actor)
    {
        const auto head = BoneAt(a_actor, "NPC Head [Head]");
        const auto lf = BoneAt(a_actor, "NPC L Foot [Lft ]"), rf = BoneAt(a_actor, "NPC R Foot [Rft ]");
        if (!head || !lf || !rf) return false;
        RE::NiPoint3 v = *head - (*lf + *rf) * 0.5f;
        v.z = 0.0f;
        const float mag = v.Length();
        if (mag < 14.0f) return false;   // upright (within about 20 cm)
        const float yaw = a_actor->GetAngleZ();
        const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f }, right{ std::cos(yaw), -std::sin(yaw), 0.0f };
        const RE::NiPoint3 local{ Dot(v, right) / mag, Dot(v, fwd) / mag, 0.0f };
        g_leans[a_u.pose] = local;
        if (Backed(a_actor, local)) {
            logger::debug("Slate: {}'s pose {} leans ({:.0f} cm) on something behind them", a_u.name, a_u.pose, mag * 1.428f);
            return false;
        }
        logger::info("Slate: {}'s pose {} leans {:.0f} cm with nothing to lean on; another pose", a_u.name, a_u.pose, mag * 1.428f);
        Activity::Note(a_u.name, std::format("the phone pose {} leans with nothing behind them ({:.0f} cm): another pose", a_u.pose, mag * 1.428f));
        return true;
    }

    // Game thread: a plan whose time has come, if the NPC is near and free.
    // Plays the pose for a use: EnaPoser's phone poses (with its smartphone, or wcSlatePoses), else the game's reading
    // idle, else none (the slate in the hand). 2.0.3: also to play it again when it ended on its own.
    void PlayPose(User& a_u, RE::Actor* a_actor)
    {
        static std::mt19937 rng{ std::random_device{}() };
        bool posed = false;
        const bool phone = PhoneMode();
        a_u.phone = false;
        if (phone || Flag("wcSlatePoses", false)) {   // EnaPoser's phone poses, when chosen and installed
            auto poses = Poses::EnaPoses(Poses::Use::Typing);
            std::erase_if(poses, [&](const std::string& p) {   // 2.0.5: not one that leans on nothing here
                if (p == a_u.notPose) return true;
                const auto it = g_leans.find(p);
                return it != g_leans.end() && !Backed(a_actor, it->second);
            });
            if (!poses.empty()) {
                const auto pose = poses[std::uniform_int_distribution<std::size_t>(0, poses.size() - 1)(rng)];
                posed = Poses::Play(a_actor, pose);
                if (posed) {
                    a_u.how = How::Ena;
                    a_u.phone = phone;   // its smartphone stays; no slate
                    a_u.pose = pose;
                    a_u.leanChecked = false;
                    a_u.screenChecked = false;
                }
            }
        }
        if (!posed) {
            auto* process = a_actor->GetActorRuntimeData().currentProcess;
            if (auto* idle = ReadIdle(); idle && process) {
                posed = process->PlayIdle(a_actor, idle, nullptr);
                if (!posed && idle->animEventName.c_str() && *idle->animEventName.c_str()) posed = a_actor->NotifyAnimationGraph(idle->animEventName);
            }
            a_u.how = posed ? How::Book : How::Hand;
        }
        a_u.poseAt = Clock::now();
    }

    bool Start(const Plan& a_plan)
    {
        if (std::count_if(g_users.begin(), g_users.end(), [](const User& u) { return !u.sandbox; }) >= 2) return false;
        if (std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.key == a_plan.key; })) return false;
        if (const auto it = g_lastUse.find(a_plan.key); it != g_lastUse.end() && Clock::now() - it->second < 60s) return false;
        auto* actor = FindNear(a_plan.key);
        const float range = static_cast<float>(Num("wcSlateRange", 2000, 300, 6000));
        // 2.0.9: the arm alone for those who cannot stop for a pose (walking, running, sitting), or for everyone
        const int armMode = ArmMode();
        const bool posable = FreeNpc(actor, range);
        const bool arm = armMode == 2 ? FreeForArm(actor, range) : armMode == 1 && !posable && FreeForArm(actor, range);
        if ((!posable && !arm) || Eyes::Busy(actor) || Selfies::Has(actor)) return false;
        User u;
        u.fid = actor->GetFormID();
        u.key = a_plan.key;
        u.name = Util::GameText(actor->GetDisplayFullName());
        u.why = a_plan.why;
        u.started = Clock::now();
        u.until = a_plan.end;
        u.after = a_plan.after;
        if (arm) {   // 2.0.9: no pose; the arm comes up with the device in hand, steady in front of them
            u.arm = true;
            u.how = How::Hover;
            u.grip = Poses::HoldArm(actor, Poses::ArmUse::Read, 'r');
            Poses::SetArmTap(actor, u.why == Why::Typing ? 2 : 1);   // the other hand types, or scrolls
            u.poseAt = Clock::now();
        } else {
            PlayPose(u, actor);
        }
        const char* how = u.arm ? (actor->IsMoving() ? "the arm alone, on the move" : actor->AsActorState() && actor->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting ? "the arm alone, seated" : "the arm alone") :
                          u.how == How::Ena ? "EnaPoser's phone pose" : u.how == How::Book ? "the reading pose" : "in the hand";
        logger::debug("Slate: {} takes the slate out to {} for {:.1f} s ({})", u.name, u.why == Why::Typing ? "write" : "read",
            std::chrono::duration<float>(u.until - u.started).count(), how);
        Activity::Note(u.name, std::format("took the {} out to {} for {:.1f} s ({})", PhoneMode() ? "phone" : "slate", u.why == Why::Typing ? "write a post" : "read",
            std::chrono::duration<float>(u.until - u.started).count(), how));
        if (u.why != Why::Typing) OcEvents::Note(actor->GetFormID(), "device", u.name + " took out their resonator and read the world chat on it");   // 2.1.4
        if (!u.arm) {   // a pose holds them where they stand; the arm alone lets them go on
            HoldStill(actor, true);
            u.held = true;
        }
        g_users.push_back(std::move(u));
        return true;
    }

    // ---- Device time (2.0.3) -------------------------------------------------------------------------------------
    // Each NPC types and reads at a pace of their own, the same every game (from their name): 3.75 to 8.1 letters a
    // second (2.0.3's base, a quarter faster than the first design), 170 to 275 words a minute.
    struct Pace
    {
        float cps, wps;
    };
    Pace PaceOf(const std::string& a_key)
    {
        std::uint32_t h = 2166136261u;
        for (const unsigned char c : Util::Lower(a_key)) {
            h ^= c;
            h *= 16777619u;
        }
        return { (3.0f + static_cast<float>(h % 1000) / 1000.0f * 3.5f) * 1.25f, 2.8f + static_cast<float>((h >> 10) % 1000) / 1000.0f * 1.8f };
    }
    bool Automatic() { return Flag("wcAuto", true); }   // 2.1.6
    bool AutoTime() { return Automatic() || Flag("wcDeviceAuto", true); }
    float TimeScale() { return Automatic() ? 1.0f : static_cast<float>(Num("wcDeviceScale", 100, 50, 200)) / 100.0f; }
    float FixedTime() { return static_cast<float>(Num("wcDeviceSeconds", 8, 2, 30)); }
    int Words(const std::string& a_s)
    {
        int n = 0;
        bool in = false;
        for (const unsigned char c : a_s) {
            const bool sp = c == ' ' || c == '\n' || c == '\t';
            if (!sp && !in) ++n;
            in = !sp;
        }
        return n;
    }
    // Emojis (pictographs, and :name: codes the page draws), tags and @names, and the rest as letters typed.
    struct TextParts
    {
        int letters = 0, emoji = 0, tags = 0;
    };
    TextParts Parts(const std::string& a_s)
    {
        TextParts t;
        for (std::size_t i = 0; i < a_s.size();) {
            const unsigned char c = a_s[i];
            if (c == ':') {   // :name:
                std::size_t j = i + 1;
                while (j < a_s.size() && j - i < 24 && (std::isalnum(static_cast<unsigned char>(a_s[j])) || a_s[j] == '_')) ++j;
                if (j < a_s.size() && a_s[j] == ':' && j > i + 1) {
                    ++t.emoji;
                    i = j + 1;
                    continue;
                }
            }
            if ((c == '#' || c == '@') && i + 1 < a_s.size() && std::isalnum(static_cast<unsigned char>(a_s[i + 1]))) {
                ++t.tags;
                ++i;
                while (i < a_s.size() && (std::isalnum(static_cast<unsigned char>(a_s[i])) || a_s[i] == '_')) ++i;
                continue;
            }
            if (c >= 0xF0 && i + 3 < a_s.size()) {   // four-byte UTF-8: the emoji planes
                ++t.emoji;
                i += 4;
                continue;
            }
            if (c >= 0xE2 && c <= 0xEF && i + 2 < a_s.size()) {   // three-byte: symbols (☀ ❤ ✨ …) count as emoji, the rest as letters
                const std::uint32_t cp = ((c & 0x0F) << 12) | ((a_s[i + 1] & 0x3F) << 6) | (a_s[i + 2] & 0x3F);
                if ((cp >= 0x2600 && cp <= 0x27BF) || (cp >= 0x2B00 && cp <= 0x2BFF)) ++t.emoji;
                else if (cp != 0xFE0F && cp != 0x200D) ++t.letters;
                i += 3;
                continue;
            }
            if ((c & 0xC0) != 0x80) ++t.letters;
            ++i;
        }
        return t;
    }
    // Auto's raw seconds scaled and held within bounds; Fixed time otherwise.
    float Settle(float a_raw, float a_lo, float a_hi) { return AutoTime() ? std::clamp(a_raw * TimeScale(), a_lo, a_hi) : FixedTime(); }
    float Speed() { return static_cast<float>(Num("wcTypeSpeed", 100, 50, 200)) / 100.0f; }   // 2.6.6

    // Writing: until the post goes out (lead), and the glance after it.
    void WriteTimes(const std::string& a_key, const std::string& a_text, int a_pics, const std::string& a_answers, float& a_lead, float& a_after)
    {
        const auto p = PaceOf(a_key);
        const auto t = Parts(a_text);
        float lead = 1.0f;                                                                          // take it out, wake it
        if (!a_answers.empty()) lead += std::min(5.0f, static_cast<float>(Words(a_answers)) / p.wps);   // read what they answer
        const float speed = Speed();                                                                // 2.6.6: the setting, over each one's own pace
        lead += static_cast<float>(t.letters) / (p.cps * speed);                                    // type
        lead += (0.7f * static_cast<float>(t.emoji) + 0.4f * static_cast<float>(t.tags)) / speed;   // pick emojis, tags
        if (a_pics > 0) lead += 2.5f + static_cast<float>(a_pics - 1);                              // choose pictures
        lead += 0.3f;                                                                               // send
        const float after = 1.5f;                                                                   // glance at it
        const float total = Settle(lead + after, 3.0f / std::max(1.0f, speed), 30.0f / std::min(1.0f, speed));
        Poses::SetTypePace(speed);
        a_lead = total * lead / (lead + after);
        a_after = total - a_lead;
    }
    // Reading a post: its words, its pictures, the reactions on it, and the one they add (seconds).
    float ReadSeconds(const std::string& a_key, const std::string& a_text, int a_pics, int a_seen, float a_react)
    {
        const auto p = PaceOf(a_key);
        const float raw = 1.0f + static_cast<float>(Words(a_text)) / p.wps + 2.0f * static_cast<float>(a_pics) +
                          std::min(2.0f, 0.3f * static_cast<float>(a_seen)) + a_react + 0.6f;
        return Settle(raw, 2.0f, 25.0f);
    }
}

namespace Slate
{
    void TendTest();
    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        {
            std::scoped_lock lock(g_mx);
            g_plans.clear();
        }
        if (!a_ready) {
            Util::RunOnGameThread([]() {
                for (auto& u : g_users) Finish(u, false);
                g_users.clear();
            });
        }
    }

    void Writes(const std::string& a_name, std::chrono::steady_clock::time_point a_at, const std::string& a_text, int a_pics)
    {
        if (!On() || Physical() || a_name.empty() || Util::Lower(a_name) == Util::Lower(Util::PlayerName())) return;   // 2.1.6: they write it when it is due
        float lead = 0.0f, after = 0.0f;
        WriteTimes(a_name, a_text, a_pics, {}, lead, after);
        const auto secs = [](float s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(s)); };
        a_at = Clock::FromWall(a_at);
        // too late to type it all before the post is due: with wcPostsWait the post waits for them instead (BeginPost)
        if (a_at - secs(lead) < Clock::now() - 1s && Flag("wcPostsWait", true)) return;
        std::scoped_lock lock(g_mx);
        g_plans.push_back({ Util::Lower(a_name), a_at - secs(lead), a_at + secs(after + 0.5f), Why::Typing, after });
        if (g_plans.size() > 40) g_plans.erase(g_plans.begin());
    }

    void NotWritten(const std::string& a_name)
    {
        const auto key = Util::Lower(a_name);
        const auto now = Clock::now();
        std::scoped_lock lock(g_mx);
        std::erase_if(g_plans, [&](const Plan& p) { return p.key == key && p.why == Why::Typing && p.start > now; });
    }

    float LingerSeconds()
    {
        const int base = Num("wcLingerSeconds", 30, 0, 120);
        if (base <= 0) return 0.0f;
        static std::mt19937 rng{ std::random_device{}() };
        return static_cast<float>(base) * std::uniform_real_distribution<float>(0.85f, 1.15f)(rng);
    }

    // 2.0.3 (wcPostsWait): a post that is due, by a writer near the player and free to use the device: the slate comes
    // out now and the post waits until they finish typing. nullopt: post it now (the setting is off, the writer is not
    // in view or busy, two others hold theirs, or they used it less than a minute ago). Game thread.
    std::optional<std::chrono::steady_clock::time_point> BeginPost(const std::string& a_name, const std::string& a_text, int a_pics, const std::string& a_answers,
        const std::string& a_where, const std::string& a_picture)
    {
        if (!On() || (!Flag("wcPostsWait", true) && !Physical()) || a_name.empty() || Util::Lower(a_name) == Util::Lower(Util::PlayerName())) return std::nullopt;
        float lead = 0.0f, after = 0.0f;
        WriteTimes(a_name, a_text, a_pics, a_answers, lead, after);
        const auto now = Clock::now();
        const auto secs = [](float s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(s)); };
        // 2.0.9: on the device already (Oculory Sandbox or lingering after an earlier action): write it there and then
        for (auto& u : g_users) {
            if (u.key != Util::Lower(a_name) || u.external || (u.why == Why::Typing && !u.sent)) continue;
            u.why = Why::Typing;
            u.sent = false;
            u.after = after;
            u.until = std::max(u.until, now + secs(lead + after + 2.0f));
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(u.fid)) Poses::SetArmTap(actor, 2);
            Sandbox::Touch(a_name);
            Activity::Note(u.name, std::format("writes a post on the {} ({:.1f} s)", PhoneMode() ? "phone" : "slate", lead));
            LiveScreens::Writes(a_name, a_where, a_text, lead, a_picture);   // 2.1.5: typed key by key on its screen
            return Clock::ToWall(now + secs(lead));
        }
        // the post goes out at now + lead; the slate stays out a little past it in case the post is late a tick
        if (!Start({ Util::Lower(a_name), now, now + secs(lead + after + 2.0f), Why::Typing, after })) return std::nullopt;
        LiveScreens::Writes(a_name, a_where, a_text, lead, a_picture);   // 2.1.5
        return Clock::ToWall(now + secs(lead));
    }

    bool Typing(const std::string& a_name)
    {
        const auto key = Util::Lower(a_name);
        return std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.fid && u.key == key && u.why == Why::Typing && !u.sent; });
    }

    // 2.0.3: someone near reacts to a post (a reaction turn): the device out to read it and add the reaction. Returns
    // when the reaction should land, or nullopt when they are not in view or not free. Game thread.
    std::optional<std::chrono::steady_clock::time_point> Reacts(const std::string& a_name, const std::string& a_text, int a_pics, int a_seen, int a_kind)
    {
        if (!On() || a_name.empty()) return std::nullopt;
        const float react = a_kind == 2 ? 2.5f : a_kind == 1 ? 1.3f : 0.8f;   // a boost, an emoji, a like or dislike
        const float total = ReadSeconds(a_name, a_text, a_pics, a_seen, react);
        const auto now = Clock::now();
        const auto secs = [](float s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(s)); };
        for (auto& u : g_users) {   // 2.0.9: on the device already (Oculory Sandbox or lingering)
            if (u.key != Util::Lower(a_name) || u.external) continue;
            const float linger = LingerSeconds();
            u.until = std::max(u.until, now + secs(total + (u.sandbox ? 1.0f : linger)));
            Sandbox::Touch(a_name);
            return Clock::ToWall(now + secs(std::max(1.0f, total - 0.6f - react * 0.5f)));
        }
        const float linger = LingerSeconds();
        if (!Start({ Util::Lower(a_name), now, now + secs(total + linger), Why::Reading, 0.6f })) return std::nullopt;
        return Clock::ToWall(now + secs(std::max(1.0f, total - 0.6f - react * 0.5f)));   // the reaction lands as they tap it, near the end
    }

    // 2.0.3: someone near buys a Flare item: they browse the shop on the device first (longer for dearer things).
    void Browses(const std::string& a_name, int a_tier)
    {
        if (!On() || Physical() || a_name.empty()) return;
        const float raw = 1.0f + 4.0f + static_cast<float>(std::clamp(a_tier, 0, 10)) + 1.0f + 1.0f;
        const float total = Settle(raw, 3.0f, 25.0f);
        const auto key = Util::Lower(a_name);
        Util::RunOnGameThread([key, total]() {
            const auto now = Clock::now();
            Start({ key, now, now + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(total)), Why::Reading, 0.6f });
        });
    }

    // 2.0.3: a selfie's or photo's framing before the shutter (more people in the shot, the light coming on), and the
    // look at it after. Seconds.
    float FrameSeconds(int a_people, bool a_dark)
    {
        const float raw = 1.5f + 0.6f * static_cast<float>(std::max(0, a_people)) + (a_dark ? 0.8f : 0.0f);
        return AutoTime() ? std::clamp(raw * TimeScale(), 0.8f, 12.0f) : FixedTime() * 0.4f;
    }
    float ReviewSeconds() { return AutoTime() ? std::clamp(2.0f * TimeScale(), 1.0f, 8.0f) : FixedTime() * 0.4f; }

    float TypeSpeed() { return Speed(); }

    void Pinged(const std::vector<std::string>& a_names)
    {
        if (a_names.empty() || !On() || !Flag("wcSlateSound", true) || !Flag("wcPing", true)) return;
        std::vector<std::string> keys;
        for (const auto& n : a_names) keys.push_back(Util::Lower(n));
        Util::RunOnGameThread([keys] {
            for (const auto& key : keys) if (auto* actor = FindNear(key); actor && actor->Is3DLoaded() && !actor->IsDead()) Say(actor, "ping.wav", 0.4f);
        });
    }

    void Posted(const std::string& a_writer, const std::string& a_text)
    {
        if (!On()) return;
        const auto writer = Util::Lower(a_writer), text = Util::Lower(a_text);
        Util::RunOnGameThread([writer, text]() {
            for (auto& u : g_users) {   // the writer's chime; 2.8.7: linger browsing naturally after posting instead of pocketing immediately
                if (u.key != writer || u.why != Why::Typing || u.sent) continue;
                u.sent = true;
                u.why = Why::Reading;
                const float linger = LingerSeconds();
                if (u.sandbox) {   // 2.0.9: back to scrolling; the session goes on
                    if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(u.fid)) Poses::SetArmTap(actor, 1);
                    Sandbox::Touch(u.name);
                } else {
                    const float keepFor = std::max(u.after, linger);
                    u.until = std::max(u.until, Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(keepFor)));
                    if (u.arm) {
                        if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(u.fid)) Poses::SetArmTap(actor, 1);
                    }
                    if (keepFor > 4.0f) LiveScreens::Scrolls(u.name, keepFor);
                }
                Hush(u, 100);
                // 2.1.4: the chime only from a device they really hold out
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(u.fid); actor && DeviceOut(u, actor)) Say(actor, RollSound("sent"), kSentAt, true);
            }
            if (Physical()) return;   // 2.1.6: people read it on the device they have in hand (Sandbox.cpp)
            // Someone near who is named reads it; now and then someone near checks the hum anyway.
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) return;
            static std::mt19937 rng{ std::random_device{}() };
            std::vector<std::string> named, others;
            for (auto& handle : lists->highActorHandles) {
                auto a = handle.get();
                if (Util::Gone(a.get()) || !a->Is3DLoaded()) continue;
                const char* raw = a->GetDisplayFullName();
                if (!raw || !*raw) continue;
                const auto key = Util::Lower(Util::GameText(raw));
                if (key == writer) continue;
                const auto first = key.substr(0, key.find(' '));
                if (text.find(key) != std::string::npos || (first.size() >= 4 && text.find(first) != std::string::npos)) named.push_back(key);
                else others.push_back(key);
            }
            const auto now = Clock::now();
            const auto secs = [](float s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(s)); };
            std::scoped_lock lock(g_mx);
            for (const auto& k : named) {   // 2.0.3: as long as reading it takes them (Device time)
                g_plans.push_back({ k, now + 800ms, now + 800ms + secs(ReadSeconds(k, text, 0, 0, 0.0f)), Why::Reading, 0.6f });
            }
            if (!others.empty() && std::uniform_int_distribution<int>(0, 99)(rng) < 12) {   // a glance at the hum
                const auto& k = others[std::uniform_int_distribution<std::size_t>(0, others.size() - 1)(rng)];
                const float glance = AutoTime() ? std::clamp(std::uniform_real_distribution<float>(2.5f, 6.0f)(rng) * TimeScale(), 1.5f, 15.0f) : FixedTime();
                g_plans.push_back({ k, now + 1500ms, now + 1500ms + secs(glance), Why::Reading, 0.6f });
            }
        });
    }

    // Game thread, every drawn frame (the camera's update).
    // Each frame, once the device is there: its last picture on the screen (until the next one), its light as wanted.
    void Tend(User& a_u)
    {
        if (!a_u.slate) return;
        if (a_u.photo.empty() && Flag("wcKeepPhoto", true)) {
            if (const auto it = g_lastPhoto.find(a_u.fid); it != g_lastPhoto.end()) {
                if (Poses::ValidShotTexture(it->second)) {
                    a_u.photo = it->second;
                } else {
                    g_lastPhoto.erase(it);
                    SyncPhotoKeep();
                }
            }
        }
        if (!a_u.photo.empty() && a_u.photo != "-") {
            if (Poses::ValidShotTexture(a_u.photo)) Poses::ShowOnScreen(a_u.slate.get(), a_u.photo);
            a_u.photo = "-";   // shown; "-" keeps the last picture from being put on again each frame
        }
        if (a_u.lightWanted && !a_u.light) LightOn(a_u);
        else if (!a_u.lightWanted && a_u.light) LightOff(a_u);
        // 2.0.4: the picture on the screen the right way up: on a pose's prop or in the hand, the slate follows the hand,
        // and some poses hold their phone upside down (the picture was shown upside down). Turned half round on its
        // screen when its top points down; the hovering device is always placed upright.
        if (a_u.how != How::Hover && a_u.slate->parent && a_u.slate->world.rotate.entry[2][1] < -0.25f) {
            auto& r = a_u.slate->local.rotate;
            for (int i = 0; i < 3; ++i) {
                r.entry[i][0] = -r.entry[i][0];
                r.entry[i][1] = -r.entry[i][1];
            }
            RE::NiUpdateData ud{};
            a_u.slate->Update(ud);
            logger::debug("Slate: {}'s slate turned the right way up", a_u.name);
        }
    }

    void TendUnhide(Clock::time_point a_now)
    {
        std::erase_if(g_unhide, [&](const auto& e) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(e.first);
            if (!actor || !actor->Is3DLoaded()) return true;
            if (Poses::Props(actor).empty()) return true;   // the pose let go of it
            const bool ours = std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.fid == e.first; });
            if (!ours && a_now - e.second > kUnhideAfter) {   // a pose of someone else's (a pose mod's own use): theirs to see
                Poses::HideProps(actor, false);
                return true;
            }
            Poses::HideProps(actor, true);   // the game may show the prop's shapes again: hidden every frame
            return false;
        });
    }

    // 2.9.4: Re-sync attached phone/slate local transform right before Main::Draw after LockArmsBeforeDraw() rescues an overwritten arm.
    void SyncBeforeDraw()
    {
        if (!g_worldReady.load() || g_users.empty()) return;
        for (auto& u : g_users) {
            if (u.paused || !u.slate || u.how != How::Hover || !u.grip) continue;
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(u.fid);
            if (!actor || !actor->Is3DLoaded() || actor->IsDead()) continue;
            const auto dev = Poses::DeviceInHand(actor);
            if (!dev || !dev->hand) continue;
            auto* hand = dev->hand->AsNode();
            if (!hand || u.parent.get() != hand) continue;
            u.hoverAt = u.hoverCur = dev->at;
            u.hoverLook = dev->at + dev->normal * 40.0f;
            u.slate->local = hand->world.Invert() * HoverWorld(u.phone, dev->at, u.hoverLook, (u.phone ? 1.0f : 0.62f) * dev->scale, dev->up);
            RE::NiUpdateData ud{};
            u.slate->Update(ud);
        }
    }

    void Frame()
    {
        if (!g_worldReady.load()) return;
        TendStill();
        TendHeard();   // 2.1.4: device sounds follow the distance while they play
        if (!g_test.empty()) TendTest();   // 2.1.7
        const auto now = Clock::now();
        TendUnhide(now);
        std::vector<Plan> due;
        {
            std::scoped_lock lock(g_mx);
            std::erase_if(g_plans, [&](const Plan& p) {
                if (p.end <= now) return true;
                if (p.start > now) return false;
                due.push_back(p);
                return true;
            });
        }
        if (On()) {
            for (const auto& p : due) Start(p);
        }
        for (auto& u : g_users) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(u.fid);
            const bool gone = !actor || !actor->Is3DLoaded() || actor->IsDead();
            auto* pc = RE::PlayerCharacter::GetSingleton();
            // 2.0.0: a follower puts it away when you walk off; 2.1.1: only past kFollowerLeft (2000; 600 before), with the
            // arm alone or in a pose
            const float apart = !gone && pc && actor->IsPlayerTeammate() ? pc->GetPosition().GetDistance(actor->GetPosition()) : 0.0f;
            // 2.0.9: with the arm alone, moving is fine; swimming, a mount or a weapon drawn are not
            // 2.1.1: which check broke it goes in the activity log (it said only "they moved, fought or left you")
            const char* breaker = nullptr;
            const char* pause = nullptr;
            // 2.1.6: someone on their device of their own accord is Sandbox.cpp's to judge (Slate::Blocked)
            if (!gone && !u.external && !u.sandbox) {
                if (apart > kFollowerLeft) breaker = "you walked away from them";
                else if (actor->IsInCombat()) breaker = "they are in a fight";
                else if (pc && pc->IsInCombat()) breaker = "you are in a fight";
                else if (!u.arm && actor->IsMoving()) breaker = "they moved out of the pose";
                else if (u.arm) {
                    bool soft = false;
                    const char* why = ArmBlock(actor, 1.0e9f, &soft);
                    (soft ? pause : breaker) = why;
                }
                if (!breaker && actor->AsActorState() && actor->AsActorState()->IsWeaponDrawn()) breaker = "they drew a weapon";
            }
            // 2.1.1: a short interruption puts the device away for a moment; it comes back when it is over
            if (!breaker && u.arm && !gone) {
                if (pause) {
                    if (!u.paused) {
                        u.paused = true;
                        u.pausedSince = now;
                        u.pausedWhy = pause;
                        Poses::ReleaseArm(actor);
                        Hush(u, 150);
                        Detach(u);
                        Untuck(u);
                        logger::debug("Slate: {} puts the device down a moment ({})", u.name, pause);
                    } else if (now - u.pausedSince > kPauseLimit) {
                        breaker = u.pausedWhy ? u.pausedWhy : pause;
                    }
                } else if (u.paused) {
                    u.paused = false;
                    u.grip = Poses::HoldArm(actor, Poses::ArmUse::Read, u.grip == 'l' ? 'l' : 'r');
                    Poses::SetArmTap(actor, u.tap ? u.tap : 1);
                    u.poseAt = now;
                    logger::debug("Slate: {} takes the device up again after {:.1f} s", u.name, std::chrono::duration<float>(now - u.pausedSince).count());
                }
            }
            const bool broken = breaker != nullptr;
            if (gone || broken || (!u.studio && !u.showing && now >= u.until) || (!On() && !u.external)) {
                const std::string why = gone ? std::string("they were gone") : broken ? std::string("interrupted: ") + breaker : now >= u.until ? std::string("done") : std::string("the slate was switched off");
                Finish(u, !gone && !u.external, why.c_str());
                u.fid = 0;
                continue;
            }
            if (u.paused) continue;   // the device is down for a moment
            if (u.arm) Tuck(u, actor);   // 2.6.1
            if (u.how == How::Hover && u.grip) {   // in their hand (2.0.0): on the palm, its screen to their face
                const auto dev = Poses::DeviceInHand(actor);
                if (dev) {   // 2.2.0: an arm Oculory holds up: in its palm, hung on the hand itself, so it goes wherever the hand does
                    u.hoverAt = u.hoverCur = dev->at;
                    u.hoverLook = dev->at + dev->normal * 40.0f;
                    u.hoverSet = true;
                    auto* hand = dev->hand->AsNode();
                    if (u.slate && u.parent.get() != hand) Detach(u);
                    if (!u.slate) AttachHover(u, actor, hand);
                    if (u.slate) {
                        u.slate->local = hand->world.Invert() * HoverWorld(u.phone, dev->at, u.hoverLook, (u.phone ? 1.0f : 0.62f) * dev->scale, dev->up);
                        RE::NiUpdateData ud{};
                        u.slate->Update(ud);
                        StampMotion(u);
                    }
                } else if (!Poses::ArmHeld(actor)) {   // a pose's own hand (a posed selfie): on the palm, its screen to their face
                    if (auto* root = actor->Get3D(false)) {
                        auto* hand = root->GetObjectByName(u.grip == 'l' ? "NPC L Hand [LHnd]" : "NPC R Hand [RHnd]");
                        auto* headNode = root->GetObjectByName("NPC Head [Head]");
                        if (hand && headNode) {
                            const auto h = hand->world.translate, face = headNode->world.translate;
                            u.hoverAt = h + Unit(face - h) * 5.0f + RE::NiPoint3{ 0.0f, 0.0f, 1.5f };
                            u.hoverLook = face;
                            u.hoverCur = u.hoverAt;
                            u.hoverSet = true;
                        }
                    }
                    if (!u.slate) {
                        AttachHover(u, actor);
                    } else if (u.parent && u.hoverSet) {
                        u.slate->local = u.parent->world.Invert() * HoverWorld(u.phone, u.hoverAt, u.hoverLook, u.phone ? 1.0f : 0.62f);
                        RE::NiUpdateData ud{};
                        u.slate->Update(ud);
                        StampMotion(u);
                    }
                }
                if (u.slate) Gaze(u, actor, now);
                Tend(u);
                WantLive(u, actor);   // 2.1.4: the feed on its glass, with the finger; 2.1.5: whatever they do on it
                // 2.1.4: the sounds of what the other hand really does on the screen, in the sandbox and out of it: a soft
                // tap each time the fingertip lands on the glass (a tap, the start of a swipe; with a live screen, the
                // very moment the feed takes the touch), the typing clip only while it types. 2.1.2 played a tap every
                // few seconds whatever the hand did.
                RollFor(u);
                if (u.arm && DeviceOut(u, actor)) {
                    const auto t = Poses::TakeArmTouches(actor);
                    // 2.1.8: one key sound for each key the finger really hits (a clip of typing went on by itself before)
                    if (t.tapping && t.touches > 0) Say(actor, t.typing ? KeyOf(u.typingFile) : u.tapFile, t.typing ? kKeyAt : kTapAt);
                }
                continue;
            }
            if (u.how == How::Hover) {   // in the air in front of them, bobbing a little (Dwemer levitation)
                if (!u.slate) {
                    AttachHover(u, actor);
                } else if (u.parent && u.hoverSet) {
                    const float t = std::chrono::duration<float>(now - u.started).count();
                    u.hoverCur = u.hoverCur + (u.hoverAt - u.hoverCur) * 0.12f;   // a glide, not a jump
                    auto at = u.hoverCur;
                    at.z += std::sin(t * 2.2f) * 0.6f;
                    u.slate->local = u.parent->world.Invert() * HoverWorld(u.phone, at, u.hoverLook, u.phone ? 1.0f : 0.75f);
                    RE::NiUpdateData ud{};
                    u.slate->Update(ud);
                    StampMotion(u);
                }
                Tend(u);
                continue;
            }
            // 2.0.5: a phone pose that has settled, measured once: leaning back on nothing, another pose (or the book)
            if (u.how == How::Ena && !u.external && !u.pose.empty() && !u.leanChecked && now - u.poseAt > 900ms) {
                u.leanChecked = true;
                if (LeansOnNothing(u, actor)) {
                    u.notPose = u.pose;
                    u.pose.clear();
                    if (!u.phone && u.slate) {
                        Detach(u);
                        u.onProp = false;
                    }
                    PlayPose(u, actor);
                    u.solid = false;
                    continue;
                }
            }
            // 2.2.0: a pose that shows the screen to others is no pose to type or read in: another
            if (u.how == How::Ena && !u.external && !u.pose.empty() && u.leanChecked && !u.screenChecked && now - u.poseAt > 1200ms) {
                if (const auto to = ScreenToFace(actor)) {
                    u.screenChecked = true;
                    if (Poses::NoteScreen(u.pose, *to)) {
                        Activity::Note(u.name, std::format("the phone pose {} shows the screen to others, not to them: another pose", u.pose));
                        u.notPose = u.pose;
                        u.pose.clear();
                        if (!u.phone && u.slate) {
                            Detach(u);
                            u.onProp = false;
                        }
                        PlayPose(u, actor);
                        u.solid = false;
                        continue;
                    }
                }
            }
            if (u.phone) {
                // EnaPoser's smartphone is the device: nothing to put in place, its screen made opaque once it is there
                if (!u.solid) u.solid = !Flag("wcPhoneScreen", true) || Poses::SolidScreens(actor) > 0 || now - u.started > 4s;
                // 2.0.3: its pose ended on its own (the phone is gone): played again while there is time, else put away
                if (!u.external && now - u.poseAt > 1500ms && Poses::Props(actor).empty()) {
                    if (Flag("wcPoseHold", true) && now + 1s < u.until && u.replays++ < 3) {
                        PlayPose(u, actor);
                        u.solid = false;
                    } else {
                        Finish(u, false, "the phone pose ended before they were done");
                        u.fid = 0;
                        continue;
                    }
                }
            } else if (!u.slate) {
                Attach(u, actor);
            } else {
                const auto props = Poses::Props(actor);
                if (u.onProp && props.empty() && !u.external) {   // the pose ended on its own (the NPC's AI moved on)
                    // 2.0.3 (wcPoseHold): played again while there is time left, three times at most; after that the
                    // slate goes in their hand (Attach, once no prop shows)
                    if (Flag("wcPoseHold", true) && now + 1s < u.until) {
                        Detach(u);
                        u.onProp = false;
                        if (u.replays++ < 3) {
                            PlayPose(u, actor);
                            logger::debug("Slate: {}'s pose ended early; played again ({})", u.name, u.replays);
                        } else {
                            u.how = How::Hand;
                            u.poseAt = now - 2s;   // straight to the hand
                        }
                        continue;
                    }
                    Finish(u, false, "the pose ended before they were done");
                    u.fid = 0;
                    continue;
                }
                Poses::HideProps(actor, true);   // the pose may bring its prop back (its shapes, which the game leaves alone)
            }
            Tend(u);
            StampMotion(u);
            WantLive(u, actor);   // 2.1.4: the feed on its glass (a pose's own hand scrolls); 2.1.5: whatever they do on it
            // 2.8.0: a pose looks at its device by itself; the head stays near it when the game would have it look elsewhere
            if (!u.external && DeviceOut(u, actor)) if (const auto at = Where(actor)) Poses::GazeAt(actor, *at, 0.6f);
            // a pose's own hands (2.2.1): one sound each time one of its fingers really comes down on the screen, a key
            // while they write a post, else a tap. A clip of typing ran on for three seconds at a time before, over a
            // pose that may tap once.
            RollFor(u);
            if (!u.external && DeviceOut(u, actor) && FingerLands(u, actor)) {
                const bool writes = u.why == Why::Typing && !u.sent;
                Say(actor, writes ? KeyOf(u.typingFile) : u.tapFile, writes ? kKeyAt : kTapAt);
            }
        }
        std::erase_if(g_users, [](const User& u) { return u.fid == 0; });
    }

    bool Holds(RE::Actor* a_actor)
    {
        return a_actor && std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.fid == a_actor->GetFormID(); });
    }

    bool Free(RE::Actor* a_actor, float a_range) { return FreeNpc(a_actor, a_range); }

    std::string Device() { return PhoneMode() ? "phone" : "slate"; }

    // A picture's pose (Eyes.cpp): the pose's prop (EnaPoser's phone) becomes the slate until Release.
    void Swap(RE::Actor* a_actor)
    {
        SandboxEnd(a_actor, "for a picture");   // 2.1.6: the same device, now in the picture's pose
        if (!a_actor || !Flag("wcSlate", true) || PhoneMode() || Holds(a_actor)) return;   // with the smartphone chosen, it stays
        User u;
        u.fid = a_actor->GetFormID();
        u.name = Util::GameText(a_actor->GetDisplayFullName());
        u.key = Util::Lower(u.name);
        u.why = Why::Reading;
        u.how = How::Ena;
        u.external = true;
        u.started = Clock::now();
        u.until = u.started + 12s;
        HoldStill(a_actor, true);
        u.held = true;
        g_users.push_back(std::move(u));
    }

    void Still(RE::Actor* a_actor, bool a_on) { HoldStill(a_actor, a_on); }

    json SaveStill()
    {
        json out = json::array();
        for (const auto& s : g_still) out.push_back(s.fid);
        for (const auto& [fid, at] : g_unstill) out.push_back(fid);
        return out;
    }
    void LoadStill(const json& a_j)
    {
        g_still.clear();
        g_unstill.clear();
        g_staleStill.clear();
        if (!a_j.is_array()) return;
        for (const auto& f : a_j) {
            if (f.is_number_unsigned()) g_staleStill.push_back(f.get<RE::FormID>());
        }
    }

    void Release(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.external) continue;
            Finish(u, false);
            u.fid = 0;
        }
        std::erase_if(g_users, [](const User& u) { return u.fid == 0; });
    }

    bool Hover(RE::Actor* a_actor)
    {
        SandboxEnd(a_actor, "for a picture");   // 2.1.6
        if (!a_actor || Holds(a_actor)) return false;
        User u;
        u.fid = a_actor->GetFormID();
        u.name = Util::GameText(a_actor->GetDisplayFullName());
        u.key = Util::Lower(u.name);
        u.why = Why::Reading;
        u.how = How::Hover;
        u.external = true;
        u.started = Clock::now();
        u.until = u.started + 20s;
        HoldStill(a_actor, true);
        u.held = true;
        g_users.push_back(std::move(u));
        return true;
    }

    void HoverAt(RE::Actor* a_actor, const RE::NiPoint3& a_at, const RE::NiPoint3& a_look)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || u.how != How::Hover) continue;
            u.hoverAt = a_at;
            u.hoverLook = a_look;
            u.hoverSet = true;
        }
    }

    bool InHand(RE::Actor* a_actor, char a_hand)
    {
        SandboxEnd(a_actor, "for a picture");   // 2.1.6
        if (!a_actor || Holds(a_actor)) return false;
        User u;
        u.fid = a_actor->GetFormID();
        u.name = Util::GameText(a_actor->GetDisplayFullName());
        u.key = Util::Lower(u.name);
        u.why = Why::Reading;
        u.how = How::Hover;
        u.external = true;
        u.arm = true;   // Finish lets the arm go, and stops nothing of theirs
        u.grip = a_hand == 'l' ? 'l' : 'r';
        u.started = Clock::now();
        u.until = u.started + 20s;
        g_users.push_back(std::move(u));
        return true;
    }

    bool ShowPhoneStart(RE::Actor* a_actor, char a_hand)
    {
        if (!a_actor || !a_actor->Is3DLoaded() || a_actor->IsDead() || !On() || ArmMode() == 0) return false;
        const char grip = a_hand == 'l' ? 'l' : 'r';
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID()) continue;
            if (u.showing) return true;
            if (u.sandbox) {
                // Seamlessly claim the already-out sandbox device without dropping/re-raising it
                u.sandbox = false;
                u.external = true;
                u.showing = true;
                u.arm = true;
                u.why = Why::Reading;
                u.tap = 1;
                u.until = Clock::now() + std::chrono::hours(1);
                if (!u.grip) u.grip = grip;
                Poses::HoldArm(a_actor, Poses::ArmUse::Read, u.grip);
                Poses::SetArmTap(a_actor, 1);
                return true;
            }
            return false;   // busy with a picture / studio / typing post
        }
        User u;
        u.fid = a_actor->GetFormID();
        u.name = Util::GameText(a_actor->GetDisplayFullName());
        u.key = Util::Lower(u.name);
        u.why = Why::Reading;
        u.how = How::Hover;
        u.external = true;
        u.showing = true;
        u.arm = true;
        u.tap = 1;
        u.started = Clock::now();
        u.until = u.started + std::chrono::hours(1);
        u.grip = Poses::HoldArm(a_actor, Poses::ArmUse::Read, grip);
        Poses::SetArmTap(a_actor, 1);
        u.poseAt = u.started;
        g_users.push_back(std::move(u));
        return true;
    }

    void ShowPhonePresent(RE::Actor* a_actor, bool a_presenting)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.showing) continue;
            u.tap = a_presenting ? 0 : 1;
            if (a_presenting) Hush(u, 150);
            Poses::HoldArm(a_actor, a_presenting ? Poses::ArmUse::Show : Poses::ArmUse::Read, u.grip == 'l' ? 'l' : 'r');
            Poses::SetArmTap(a_actor, u.tap);
            return;
        }
    }

    void ShowPhoneEnd(RE::Actor* a_actor, const char* a_why)
    {
        if (!a_actor) return;
        const bool normalDone = !a_why || std::strcmp(a_why, "done showing") == 0;
        const float linger = normalDone ? LingerSeconds() : 0.0f;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.showing) continue;
            // 2.8.7: after finishing ShowPhone naturally, linger browsing/scrolling instead of pocketing abruptly
            if (linger > 0.0f && a_actor->Is3DLoaded() && !a_actor->IsDead() && !ArmBlock(a_actor, 1.0e9f)) {
                u.showing = false;
                u.external = false;
                u.why = Why::Reading;
                u.tap = 1;
                u.until = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(linger));
                Poses::HoldArm(a_actor, Poses::ArmUse::Read, u.grip == 'l' ? 'l' : 'r');
                Poses::SetArmTap(a_actor, 1);
                LiveScreens::Scrolls(u.name, linger);
                return;
            }
            Finish(u, false, a_why ? a_why : "done showing");
            u.fid = 0;
        }
        std::erase_if(g_users, [](const User& u) { return u.fid == 0; });
    }

    bool Showing(RE::Actor* a_actor)
    {
        return a_actor && std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.showing && u.fid == a_actor->GetFormID(); });
    }

    bool StudioHold(RE::Actor* a_actor, char a_hand)
    {
        if (!a_actor || !a_actor->Is3DLoaded() || a_actor->IsDead()) return false;
        SandboxEnd(a_actor, "for the selfie studio");
        const char grip = a_hand == 'l' ? 'l' : 'r';
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID()) continue;
            if (u.studio) {
                u.grip = grip;
                return true;
            }
            Finish(u, false, "for the selfie studio");
            u.fid = 0;
        }
        std::erase_if(g_users, [](const User& u) { return u.fid == 0; });
        User u;
        u.fid = a_actor->GetFormID();
        u.name = a_actor->IsPlayerRef() ? Util::PlayerName() : Util::GameText(a_actor->GetDisplayFullName());
        u.key = Util::Lower(u.name);
        u.why = Why::Reading;
        u.how = How::Hover;
        u.external = true;
        u.studio = true;
        u.arm = true;
        u.grip = grip;
        u.started = Clock::now();
        u.until = u.started + std::chrono::hours(1000);
        if (!a_actor->IsPlayerRef()) {
            HoldStill(a_actor, true);
            u.held = true;
        }
        g_users.push_back(std::move(u));
        return true;
    }

    void StudioFrame(RE::Actor* a_actor)
    {
        TendStill();
        if (!a_actor || !a_actor->Is3DLoaded()) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.studio) continue;
            Tuck(u, a_actor);
            if (const auto dev = Poses::DeviceInHand(a_actor)) {
                u.hoverAt = u.hoverCur = dev->at;
                u.hoverLook = dev->at + dev->normal * 40.0f;
                u.hoverSet = true;
                auto* hand = dev->hand->AsNode();
                if (u.slate && u.parent.get() != hand) Detach(u);
                if (!u.slate) AttachHover(u, a_actor, hand);
                if (u.slate) {
                    u.slate->local = hand->world.Invert() * HoverWorld(u.phone, dev->at, u.hoverLook, (u.phone ? 1.0f : 0.62f) * dev->scale, dev->up);
                    RE::NiUpdateData ud{};
                    u.slate->Update(ud);
                    StampMotion(u);
                }
            }
            Tend(u);
            return;
        }
    }

    void Tap(RE::Actor* a_actor, int a_mode)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID()) continue;
            u.tap = std::clamp(a_mode, 0, 2);
            if (u.tap == 0) Hush(u, 150);
        }
        Poses::SetArmTap(a_actor, a_mode);
    }

    // ---- Oculory Sandbox (2.0.9) ------------------------------------------------------------------------------------
    // 2.1.6: the one list of what makes someone put their device away, or not take it out. Whatever is not on it is
    // fine: standing, walking, running, sitting, leaning, following you, travelling, waiting, being on guard.
    // 2.9.9: Skyrim faction phone/slate ownership filter + future DeviceTier foundation (Standard / Luxury / Tablet)
    bool MayOwnPhone(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return true;
        const auto onV = Config::Get("wcPhoneFilter");
        if (onV.is_boolean() && !onV.get<bool>()) return true;
        const auto cfg = Config::Get("wcPhoneFactions");
        const auto allowed = [&](const char* a_key, bool a_def) {
            if (cfg.is_object() && cfg.contains(a_key) && cfg[a_key].is_boolean()) return cfg[a_key].get<bool>();
            return a_def;
        };
        if (a_actor->IsPlayerTeammate()) return allowed("followers", true);
        auto* base = a_actor->GetActorBase();
        bool matchedExplicit = false;
        bool anyAllowed = false;
        bool hasDisallowedOutcast = false;
        auto checkKey = [&](const char* a_key, bool a_def, bool a_outcast = false) {
            matchedExplicit = true;
            if (allowed(a_key, a_def)) anyAllowed = true;
            else if (a_outcast) hasDisallowedOutcast = true;
        };
        if (base) {
            for (const auto& f : base->factions) {
                if (!f.faction || f.rank < 0) continue;
                const auto edid = Util::Lower(f.faction->GetFormEditorID() ? f.faction->GetFormEditorID() : "");
                const auto fn = Util::Lower(f.faction->GetName() ? f.faction->GetName() : "");
                const auto has = [&](const char* k) { return edid.find(k) != std::string::npos || fn.find(k) != std::string::npos; };
                if (has("beggar")) checkKey("beggars", false, true);
                else if (has("bandit")) checkKey("bandits", false, true);
                else if (has("forsworn")) checkKey("forsworn", false, true);
                else if (has("necromancer") || has("warlock")) checkKey("necromancers", false, true);
                else if (has("prisoner") || has("outlaw")) checkKey("outlaws", false, true);
                else if (has("jarl") || has("noble") || has("court") || has("housecarl") || has("steward")) checkKey("nobles", true);
                else if (has("guard") || has("legion") || has("stormcloak") || has("soldier") || has("cwimperial") || has("cwsons")) checkKey("guards", true);
                else if (has("companion")) checkKey("companions", true);
                else if (has("collegeofwinterhold") || has("winterhold")) checkKey("college", true);
                else if (has("thievesguild")) checkKey("thieves", true);
                else if (has("darkbrotherhood")) checkKey("brotherhood", true);
                else if (has("dawnguard")) checkKey("dawnguard", true);
                else if (has("volkihar") || has("dlc1vampire")) checkKey("volkihar", true);
                else if (has("bard")) checkKey("bards", true);
                else if (has("priest") || has("vigilant") || has("temple") || has("greybeard")) checkKey("priests", true);
                else if (has("merchant") || has("vendor") || has("blacksmith") || has("innkeeper") || has("apothecary") || has("job")) checkKey("merchants", true);
                else if (has("town") || has("citizen") || has("whiterun") || has("solitude") || has("windhelm") || has("riften") || has("markarth") || has("falkreath") || has("morthal") || has("dawnstar")) checkKey("citizens", true);
            }
        }
        if (hasDisallowedOutcast && !anyAllowed) return false;
        if (matchedExplicit) return anyAllowed;
        return allowed("citizens", true) || allowed("followers", true);
    }

    DeviceTier TierOf(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return DeviceTier::Luxury;
        if (auto* base = a_actor->GetActorBase()) {
            for (const auto& f : base->factions) {
                if (!f.faction || f.rank < 0) continue;
                const auto edid = Util::Lower(f.faction->GetFormEditorID() ? f.faction->GetFormEditorID() : "");
                if (edid.find("jarl") != std::string::npos || edid.find("archmage") != std::string::npos || edid.find("emperor") != std::string::npos) return DeviceTier::Tablet;
                if (edid.find("noble") != std::string::npos || edid.find("steward") != std::string::npos || edid.find("court") != std::string::npos) return DeviceTier::Luxury;
            }
        }
        return DeviceTier::Standard;
    }

    const char* Blocked(RE::Actor* a_actor, bool* a_soft)
    {
        if (a_soft) *a_soft = false;
        const auto soft = [&](const char* a_why) {
            if (a_soft) *a_soft = true;
            return a_why;
        };
        if (!a_actor || a_actor->IsPlayerRef()) return "nobody";
        if (!MayOwnPhone(a_actor)) return "their faction is filtered from owning a resonator";
        bool passing = false;
        if (const char* why = ArmBlock(a_actor, 1.0e9f, &passing)) return passing ? soft(why) : why;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (player && player->IsInCombat()) return "you are in a fight";
        if (a_actor->IsHostileToActor(player)) return "they are hostile to you";
        if (a_actor->IsSneaking()) return "they are sneaking";
        if (Eyes::Busy(a_actor) || Selfies::Has(a_actor)) return "they are taking a picture";
        if (Taken(a_actor)) return "their device is out for something else";
        if (Scenes::MayHold(a_actor)) return nullptr;   // 2.6.1
        if (auto furniture = a_actor->GetOccupiedFurniture().get()) {   // a chair, a bench or an upright wall lean, not work or forward table/rail leaning
            auto* base = furniture->GetBaseObject();
            auto* f = base ? base->As<RE::TESFurniture>() : nullptr;
            if (f) {
                using F = RE::TESFurniture::ActiveMarker;
                if (f->workBenchData.benchType.get() != RE::TESFurniture::WorkBenchData::BenchType::kNone) return "they are working";
                if (!f->furnFlags.any(F::kCanSit, F::kCanLean)) return "they are working";
                if (f->furnFlags.any(F::kCanLean) && !f->furnFlags.any(F::kCanSit)) {
                    const auto edid = Util::Lower(f->GetFormEditorID() ? f->GetFormEditorID() : "");
                    const auto fname = Util::Lower(f->GetName() ? f->GetName() : "");
                    const auto has = [&](const char* k) { return edid.find(k) != std::string::npos || fname.find(k) != std::string::npos; };
                    if (has("table") || has("counter") || has("rail") || has("bar") || has("desk") || has("balcony")) {
                        return "they are leaning on a table or railing";
                    }
                }
            }
        }
        if (const auto* pkg = a_actor->GetCurrentPackage()) {
            using P = RE::PACKAGE_PROCEDURE_TYPE;
            switch (pkg->procedureType.get()) {
            case P::kSleep: return "they are going to bed";
            case P::kAlarm:
            case P::kObserveCombat:
            case P::kFlee:
            case P::kFleeNotCombat:
            case P::kTrespass:
            case P::kAmbush:
            case P::kAmbushFollow:
            case P::kSearchForAttacker:
            case P::kStealWarning:
            case P::kPickPocketWarning:
            case P::kReactToDestroyedObject:
            case P::kReactToGrenadeOrMine: return "something alarmed them";
            case P::kVampireFeed: return "they are feeding";
            case P::kMountActor:
            case P::kDismountActor: return "they are at a horse";
            case P::kUseItemAt:
            case P::kActivate:
            case P::kGetUpFromChairBed: return soft("their hands are busy");
            default: break;
            }
        }
        return nullptr;
    }

    bool Auto() { return Automatic(); }
    float ReadTime(const std::string& a_name, const std::string& a_text, bool a_picture) { return ReadSeconds(a_name, a_text, a_picture ? 1 : 0, 0, 0.0f); }
    std::string PlaceKey(RE::Actor* a_actor)
    {
        auto* loc = a_actor ? a_actor->GetCurrentLocation() : nullptr;
        return loc ? std::format("{:08X}", loc->GetFormID()) : std::string{};
    }

    bool Physical() { return Flag("wcPhysical", true) && On() && ArmMode() != 0; }

    bool Taken(RE::Actor* a_actor)
    {
        return a_actor && std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return !u.sandbox && u.fid == a_actor->GetFormID(); });
    }

    bool Sandbox(RE::Actor* a_actor, char a_hand)
    {
        if (!On() || ArmMode() == 0 || Holds(a_actor) || Blocked(a_actor)) return false;
        User u;
        u.fid = a_actor->GetFormID();
        u.name = Util::GameText(a_actor->GetDisplayFullName());
        u.key = Util::Lower(u.name);
        u.why = Why::Reading;
        u.how = How::Hover;
        u.arm = true;
        u.sandbox = true;
        u.tap = 1;
        u.started = Clock::now();
        u.until = u.started + std::chrono::hours(1000);   // 2.1.6: until something needs their hands (Sandbox.cpp)
        u.grip = Poses::HoldArm(a_actor, Poses::ArmUse::Read, a_hand == 'l' ? 'l' : 'r');
        Poses::SetArmTap(a_actor, 1);
        u.poseAt = u.started;
        g_users.push_back(std::move(u));
        return true;
    }

    void SandboxDoing(RE::Actor* a_actor, int a_tap)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.sandbox || (u.why == Why::Typing && !u.sent)) continue;   // a post being written goes on
            u.tap = std::clamp(a_tap, 1, 2);
            if (!u.paused) Poses::SetArmTap(a_actor, u.tap);
        }
    }

    void SandboxEnd(RE::Actor* a_actor, const char* a_why)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.sandbox) continue;
            Finish(u, false, a_why);
            u.fid = 0;
        }
        std::erase_if(g_users, [](const User& u) { return u.fid == 0; });
    }

    bool InSandbox(RE::Actor* a_actor)
    {
        return a_actor && std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.sandbox && u.fid == a_actor->GetFormID(); });
    }

    bool Writing(RE::Actor* a_actor)
    {
        return a_actor && std::any_of(g_users.begin(), g_users.end(), [&](const User& u) { return u.fid == a_actor->GetFormID() && u.why == Why::Typing && !u.sent; });
    }

    int SandboxCount()
    {
        return static_cast<int>(std::count_if(g_users.begin(), g_users.end(), [](const User& u) { return u.sandbox; }));
    }

    void Grip(RE::Actor* a_actor, char a_hand)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid == a_actor->GetFormID() && u.how == How::Hover) u.grip = a_hand == 'l' ? 'l' : 'r';
        }
    }

    // The picture just taken, on the screen of the device they hold or that hovers (the pose's own phone when the
    // smartphone is everyone's device). Game thread.
    bool KeepShot(std::string_view a_leafName)
    {
        if (a_leafName.empty()) return false;
        const auto low = Util::Lower(std::string(a_leafName));
        std::scoped_lock lock(g_photoKeepMx);
        return g_photoKeepLeaves.contains(low);
    }

    void ShowPhoto(RE::Actor* a_actor, const std::string& a_texture)
    {
        if (!a_actor || a_texture.empty() || !Poses::ValidShotTexture(a_texture)) return;
        g_lastPhoto[a_actor->GetFormID()] = a_texture;   // kept on their device until the next one (1.17.0)
        SyncPhotoKeep();
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID()) continue;
            if (u.slate) {
                Poses::ShowOnScreen(u.slate.get(), a_texture);
                u.photo = "-";
            } else {
                u.photo = a_texture;   // once it is there
            }
            return;
        }
        for (auto* p : Poses::Props(a_actor)) Poses::ShowOnScreen(p, a_texture);   // EnaPoser's own phone
    }

    std::optional<float> ScreenToFace(RE::Actor* a_actor)
    {
        auto* root = a_actor ? a_actor->Get3D(false) : nullptr;
        auto* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
        if (!head) return std::nullopt;
        const auto of = [&](const RE::NiTransform& a_w, const RE::NiPoint3& a_axis) { return Dot(Unit(a_w.rotate * a_axis), Unit(head->world.translate - a_w.translate)); };
        for (const auto& u : g_users) {
            if (u.fid == a_actor->GetFormID() && u.slate) return of(u.slate->world, { 0.0f, 0.0f, 1.0f });
        }
        for (auto* p : Poses::Props(a_actor)) {   // EnaPoser's phone itself: the way its screen looks, by which of its meshes it is
            if (const auto sc = ScreenOf(p)) return Dot(sc->normal, Unit(head->world.translate - sc->at));
        }
        return std::nullopt;
    }

    std::optional<RE::NiPoint3> Where(RE::Actor* a_actor)
    {
        if (!a_actor) return std::nullopt;
        for (const auto& u : g_users) {
            if (u.fid == a_actor->GetFormID() && u.slate) return u.slate->world.translate;
        }
        return std::nullopt;
    }

    // 2.0.4: where their device is, for the activity log: which device, how it is held, whether anything hides it, how
    // far it is from each hand and the face (cm), its size. Game thread.
    std::string Describe(RE::Actor* a_actor)
    {
        if (!a_actor) return "no one";
        const User* u = nullptr;
        for (const auto& x : g_users) {
            if (x.fid == a_actor->GetFormID()) u = &x;
        }
        auto* root = a_actor->Get3D(false);
        const auto at = [&](const char* a_name) -> std::optional<RE::NiPoint3> {
            auto* o = root ? root->GetObjectByName(a_name) : nullptr;
            return o ? std::optional<RE::NiPoint3>(o->world.translate) : std::nullopt;
        };
        const auto cm = [](const RE::NiPoint3& a, const std::optional<RE::NiPoint3>& b) { return b ? std::format("{:.0f}", a.GetDistance(*b) * 1.428f) : std::string("?"); };
        const auto props = Poses::Props(a_actor);
        std::string propText;
        for (auto* p : props) {
            const bool hidden = p->GetAppCulled();
            propText += (propText.empty() ? "" : ", ") + std::string(p->name.c_str()) + (hidden ? " (hidden)" : "");
        }
        if (!u) return props.empty() ? "no device" : "no slate; the pose's prop: " + propText;
        if (u->phone) return "EnaPoser's phone (the pose's own prop" + (propText.empty() ? std::string(", not there now)") : ": " + propText + ")");
        if (!u->slate) return std::string("the slate is not out yet (") + (u->how == How::Hover ? "to hover" : u->how == How::Ena ? "for EnaPoser's phone" : u->how == How::Book ? "for the book" : "for the hand") + ")";
        std::string culled;
        for (const RE::NiAVObject* o = u->slate.get(); o; o = o->parent) {
            if (o->GetAppCulled()) culled += (culled.empty() ? "" : ", ") + std::string(o == u->slate.get() ? "the slate itself" : o->name.c_str());
        }
        int shapes = 0, hidden = 0;
        RE::BSVisit::TraverseScenegraphGeometries(u->slate.get(), [&](RE::BSGeometry* a_geom) {
            ++shapes;
            if (a_geom && a_geom->GetAppCulled()) ++hidden;
            return RE::BSVisit::BSVisitControl::kContinue;
        });
        if (hidden) culled += (culled.empty() ? "" : ", ") + std::format("its shapes ({} of {})", hidden, shapes);

        const auto w = u->slate->world.translate;
        return std::format("the slate {} ({}), {}{}, {} cm from the right hand, {} cm from the left, {} cm from the head, size {:.2f}{}",
            u->how == How::Hover ? (u->grip ? std::string("gripped in the ") + (u->grip == 'l' ? "left" : "right") + " hand" : std::string("hovering")) :
            u->how == How::Ena ? "on EnaPoser's phone" : u->how == How::Book ? "in place of the book" : "in the hand",
            u->parent ? u->parent->name.c_str() : "?", culled.empty() ? std::string("shown") : "HIDDEN by " + culled,
            u->light ? std::format(", its light on ({:.0f}%)", u->lightK * 100.0f) : std::string(u->lightWanted ? ", its light wanted but not on" : ""),
            cm(w, at("NPC R Hand [RHnd]")), cm(w, at("NPC L Hand [LHnd]")), cm(w, at("NPC Head [Head]")), u->slate->world.scale,
            propText.empty() ? std::string{} : "; the pose's prop: " + propText);
    }

    // 2.0.5: the SKSE menu's test: the shutter and the typing at the player, to hear whether the sounds play at all
    void TendTest()
    {
        const auto now = Clock::now();
        auto* player = RE::PlayerCharacter::GetSingleton();
        for (auto& t : g_test) {
            if (now < t.at) continue;
            if (player && player->Is3DLoaded()) Say(player, RollSound(t.what), t.volume, true);
            t.what = nullptr;
        }
        std::erase_if(g_test, [](const TestSound& t) { return !t.what; });
    }

    std::string TestSounds()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->Is3DLoaded()) return "Load a game first.";
        if (!Flag("wcSlateSound", true)) return "Typing sounds is off: no device sound plays.";
        // 2.1.7: one roll of each sound, one after another as they come in play; the clock waits for the menu to close
        for (const auto& k : kSounds) {
            for (const auto& c : k.choices) {
                std::error_code ec;
                const auto file = std::format("Data\\Sound\\FX\\Oculory\\device\\{}_{}.wav", k.what, c.first);
                if (!std::filesystem::exists(file, ec)) return "Missing: " + file + ". Install Oculory's download again.";
            }
        }
        const auto now = Clock::now();
        g_test = { { now + 300ms, "tap", kTapAt }, { now + 1100ms, "tap", kTapAt }, { now + 1900ms, "typing", kTypingAt }, { now + 5400ms, "sent", kSentAt }, { now + 6700ms, "camera", kCameraAt } };
        return "Close this menu to hear them: two taps, about three seconds of typing, sent, the camera.";
    }

    void Shutter(RE::Actor* a_actor)
    {
        if (a_actor && Flag("wcShutterSound", true)) Say(a_actor, RollSound("camera"), kCameraAt, true);
    }

    float Darkness(RE::Actor* a_actor);

    // The device meters the dark the way a phone's auto flash does (2.0.0), once, when the light is first asked for:
    // with Follow the darkness (wcDeviceLightAuto, on) the darker it is where they stand, the stronger (a faint glow, 20%,
    // just under Dark below; full strength in pitch dark), times Device light strength (wcDeviceLightStrength, 10 to 200%).
    // Like a real camera it gets it a little wrong every time and badly wrong now and then (Light misjudged,
    // wcLightMistakes, 15% of lit pictures): far too strong (a washed-out, shiny face), too weak (a dim one), or it does
    // not fire at all. The picture is kept as it came out; its description says what went wrong, so people can point it
    // out. Without Follow the darkness the light is always the set strength, with no metering and no mistakes.
    // a_fix (a retake of a picture they judged poor): +1 they turned the light up (it came out too dark, or the light did
    // not come on), -1 down (it was washed out). Set by hand, so no metering mistake.
    void Meter(User& a_u, RE::Actor* a_actor, int a_fix)
    {
        static std::mt19937 rng{ std::random_device{}() };
        std::uniform_real_distribution<float> u01(0.0f, 1.0f);
        a_u.lightDark = Darkness(a_actor);
        a_u.lightMiss.clear();
        const float pct = static_cast<float>(Num("wcDeviceLightStrength", 100, 10, 200)) / 100.0f;
        if (a_fix > 0) { a_u.lightK = pct * std::max(0.6f, 1.4f * (0.2f + 0.8f * a_u.lightDark)); return; }
        if (a_fix < 0) { a_u.lightK = pct * 0.45f * (Flag("wcDeviceLightAuto", true) ? 0.2f + 0.8f * a_u.lightDark : 1.0f); return; }
        if (!Flag("wcDeviceLightAuto", true)) { a_u.lightK = pct; return; }
        float k = pct * (0.2f + 0.8f * a_u.lightDark);
        const float miss = static_cast<float>(Num("wcLightMistakes", 15, 0, 50)) / 100.0f;
        const float r = u01(rng);
        if (r < miss * 0.4f) { a_u.lightMiss = "strong"; k *= 2.2f + u01(rng); }
        else if (r < miss * 0.8f) { a_u.lightMiss = "weak"; k *= 0.25f + 0.2f * u01(rng); }
        else if (r < miss) { a_u.lightMiss = "off"; k = 0.0f; }
        else k *= std::exp(std::normal_distribution<float>(0.0f, 0.12f)(rng));   // a little off every time
        a_u.lightK = k;
        if (a_u.lightMiss == "off") logger::debug("Slate: {}'s device light did not fire (metering)", a_u.name);
    }

    void Light(RE::Actor* a_actor, bool a_on, bool a_outward, int a_fix)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID()) continue;
            if (u.light && u.lightOut != a_outward) LightOff(u);   // the other side: put on again there
            // how dark it is, measured once when the light is first asked for: once it is on, the level where they
            // stand includes the device's own light
            if (a_on && !u.lightWanted && !u.light) Meter(u, a_actor, a_fix);
            u.lightWanted = a_on;
            u.lightOut = a_outward;
            Tend(u);
        }
    }

    bool Dark(RE::Actor* a_actor)
    {
        auto* process = a_actor ? a_actor->GetActorRuntimeData().currentProcess : nullptr;
        if (!process || !process->high) return false;
        const auto v = Config::Get("wcDeviceLightLevel");
        const float level = v.is_number() ? v.get<float>() : 30.0f;
        return process->high->lightLevel < level;
    }

    std::string LightMiss(RE::Actor* a_actor)
    {
        for (const auto& u : g_users)
            if (a_actor && u.fid == a_actor->GetFormID() && u.lightWanted) return u.lightMiss;
        return {};
    }

    // 2.0.0: 0 at the Dark below level, 1 in pitch dark (light level 0), for Follow the darkness.
    float Darkness(RE::Actor* a_actor)
    {
        auto* process = a_actor ? a_actor->GetActorRuntimeData().currentProcess : nullptr;
        if (!process || !process->high) return 1.0f;
        const auto v = Config::Get("wcDeviceLightLevel");
        const float level = std::max(1.0f, v.is_number() ? v.get<float>() : 30.0f);
        return std::clamp((level - process->high->lightLevel) / level, 0.0f, 1.0f);
    }

    json SavePhotos()
    {
        json out = json::object();
        for (const auto& [fid, tex] : g_lastPhoto) out[std::to_string(fid)] = tex;
        return out;
    }

    void LoadPhotos(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        g_lastPhoto.clear();
        if (!a_j.is_object() || !a_intfc) return;
        std::error_code ec;
        for (const auto& [k, v] : a_j.items()) {
            RE::FormID fid = 0, resolved = 0;
            try {
                fid = static_cast<RE::FormID>(std::stoul(k));
            } catch (...) {
                continue;
            }
            if (!v.is_string() || !a_intfc->ResolveFormID(fid, resolved) || !resolved) continue;
            auto tex = v.get<std::string>();   // "textures\\Oculory\\shots\\x.dds": only while the file is still there
            constexpr std::string_view kShots = "textures\\Oculory\\shots\\", kOldShots = "textures\\SNChatbox\\shots\\";
            if (tex.starts_with(kOldShots)) tex = std::string(kShots) + tex.substr(kOldShots.size());   // a save from before the rename
            if (!tex.starts_with(kShots) || !Util::IsLeafName(std::string_view(tex).substr(kShots.size()))) continue;   // only the plugin's own shots
            if (Poses::ValidShotTexture(tex)) g_lastPhoto[resolved] = tex;
        }
        SyncPhotoKeep();
    }

    // 2.0.4: only the slate's shapes are hidden for a picture taken from it. 2.0.3 hid the slate's whole node, and the
    // device's light hangs under it: the light went out for the very frames of the picture (pictures too dark, retaken
    // with the light "turned up", dark again).
    void Show(RE::Actor* a_actor, bool a_show)
    {
        if (!a_actor) return;
        for (auto& u : g_users) {
            if (u.fid != a_actor->GetFormID() || !u.slate) continue;
            u.slate->SetAppCulled(false);
            RE::BSVisit::TraverseScenegraphGeometries(u.slate.get(), [&](RE::BSGeometry* a_geom) {
                if (a_geom) a_geom->SetAppCulled(!a_show);
                return RE::BSVisit::BSVisitControl::kContinue;
            });
        }
    }
}
