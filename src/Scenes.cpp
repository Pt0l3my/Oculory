#include "Oculory.h"

#include "ArmPose.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// SNC:OSTIM-EVENTS 2.0.9: OStim scenes, for the selfies people take in them (wcSceneShots, NSFW only).
//  - Which scenes run and who is in them: OStim's mod events (ostim_thread_start, ostim_thread_scenechanged,
//    ostim_thread_end; the thread's id in numArg, as OStimNet reads them) and, for each, Papyrus OThread.GetActors(id).
//    Without OStim nothing is ever sent, and nothing happens.
//  - The selfie: now and then, in a scene that has gone on a while and is near the player, one of its NPCs whose hand
//    is free (Poses::SceneFreeHand: touching nobody, their own body included) raises the device in that hand by the
//    arm alone (Eyes::SceneSelfie), over the scene's animation, which goes on. 2.6.1: in the player's own scenes (thread
//    0) too, where the picture leaves your view alone (quick pictures, the hidden camera).
//  - 2.6.1: the device in a scene (wcSceneArm, NSFW only): whoever is on theirs holds it out before their face, on the
//    side where nobody is, over the animation: "always" with the clearer hand whatever it was doing, "free" only while a
//    hand touches nobody, "off" the device is put away for the scene.
//  - Nothing of this, and no picture, in a scene with a child in it or with one near.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    struct Scene
    {
        int thread = 0;
        std::vector<RE::FormID> actors;
        bool child = false;             // 2.6.1: somebody in it is one: nothing of Oculory's happens there
        Clock::time_point started{};
        Clock::time_point changed{};    // 2.6.1: another animation began
        Clock::time_point lastSelfie{};
        std::set<RE::FormID> took;   // 2.1.6 (wcAuto): who has had theirs
    };
    std::mutex g_mx;
    std::map<int, Scene> g_scenes;      // under g_mx
    std::atomic<bool> g_seen{ false };  // an OStim event ever came (for the menu)
    Clock::time_point g_next{};          // game thread

    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_default, a_lo, a_hi);
    }

    bool Young(RE::Actor* a_actor)
    {
        auto* race = a_actor ? a_actor->GetRace() : nullptr;
        return a_actor && (a_actor->IsChild() || (race && race->IsChildRace()));
    }

    // OThread.GetActors(id)'s answer.
    class ActorsBack : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit ActorsBack(int a_thread) : _thread(a_thread) {}
        void operator()(RE::BSScript::Variable a_result) override
        {
            std::vector<RE::FormID> fids;
            bool child = false;
            if (a_result.IsArray()) {
                if (auto arr = a_result.GetArray()) {
                    for (auto& v : *arr) {
                        if (auto* actor = RE::BSScript::UnpackValue<RE::Actor*>(&v)) fids.push_back(actor->GetFormID()), child = child || Young(actor);
                    }
                }
            }
            std::scoped_lock lock(g_mx);
            if (auto it = g_scenes.find(_thread); it != g_scenes.end()) {
                it->second.actors = std::move(fids);
                it->second.child = child;
                logger::debug("Scenes: OStim thread {} has {} actor(s)", _thread, it->second.actors.size());
            }
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

    private:
        int _thread;
    };

    void AskActors(int a_thread)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> back(new ActorsBack(a_thread));
        auto* args = RE::MakeFunctionArguments(static_cast<std::int32_t>(a_thread));
        if (!vm->DispatchStaticCall("OThread", "GetActors", args, back)) logger::debug("Scenes: OThread.GetActors({}) could not be called", a_thread);
    }

    class ModEvents : public RE::BSTEventSink<SKSE::ModCallbackEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
        {
            if (!a_event) return RE::BSEventNotifyControl::kContinue;
            const std::string_view name(a_event->eventName.c_str() ? a_event->eventName.c_str() : "");
            if (!name.starts_with("ostim_thread_")) return RE::BSEventNotifyControl::kContinue;
            const int thread = static_cast<int>(a_event->numArg);
            if (!g_seen.exchange(true)) logger::info("Scenes: OStim's events are arriving");
            if (name == "ostim_thread_start" || name == "ostim_thread_scenechanged") {
                bool ask = false;
                {
                    std::scoped_lock lock(g_mx);
                    auto& s = g_scenes[thread];
                    if (s.started == Clock::time_point{}) {
                        s.thread = thread;
                        s.started = Clock::now();
                    }
                    s.changed = Clock::now();
                    ask = name == "ostim_thread_start" || s.actors.empty();
                }
                if (ask || name == "ostim_thread_scenechanged") AskActors(thread);   // actors come and go between scenes (OStimNet)
            } else if (name == "ostim_thread_end") {
                std::scoped_lock lock(g_mx);
                g_scenes.erase(thread);
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    ModEvents g_sink;

    std::string ArmWay()   // wcSceneArm
    {
        const auto v = Config::Get("wcSceneArm");
        const auto way = v.is_string() ? Util::Lower(v.get<std::string>()) : std::string("always");
        return way == "off" || way == "free" ? way : "always";
    }

    // Where each of them holds it: a place from the head in the face's own axes (ahead, right, up; game units), looked at anew
    // now and then. 2.6.3: near and low to read, as far out as the arm goes for a selfie (it was one direction for both, eight
    // units farther out for the selfie: the arm was nearly straight already and hardly moved).
    struct Out
    {
        char hand = 0;             // 0: none free
        char keep = 0;             // a selfie being taken: the hand it is taken with
        bool selfie = false;
        float inWay = 0.0f;        // a selfie: how far somebody reaches between the device and the face
        RE::NiPoint3 want, cur;
        Clock::time_point look{}, last{}, seen{}, kept{};
    };
    std::map<RE::FormID, Out> g_out;   // game thread

    float Clear(const RE::NiPoint3& a_p, const std::vector<RE::NiPoint3>& a_pts)
    {
        float out = 1e9f;
        for (const auto& p : a_pts) out = std::min(out, a_p.GetDistance(p));
        return out;
    }
    // How far the worst of a_pts reaches into the cone from a lens to a face (what is at or beside the face does not count).
    float InWay(const RE::NiPoint3& a_lens, const RE::NiPoint3& a_face, const std::vector<RE::NiPoint3>& a_pts)
    {
        const auto to = a_face - a_lens;
        const float d = to.Length();
        if (d < 12.0f) return 0.0f;
        const auto dir = to / d;
        float worst = 0.0f;
        for (const auto& p : a_pts) {
            const auto v = p - a_lens;
            const float t = ArmPose::Dot(v, dir);
            if (t < 3.0f || t > d - 7.0f) continue;
            worst = std::max(worst, 6.0f * t / d + 5.0f - (v - dir * t).Length());
        }
        return worst;
    }
    void Look(RE::Actor* a_actor, const std::vector<RE::Actor*>& a_others, bool a_force, bool a_selfie, Out& a_o)
    {
        auto* root = a_actor->Get3D(false);
        if (!root) return;
        RE::NiPoint3 head, ahead, up, right;
        Eyes::Face(a_actor, head, ahead, up, right);
        std::vector<RE::NiPoint3> them;
        for (auto* o : a_others) {
            const auto pts = Poses::BodyPoints(o);
            them.insert(them.end(), pts.begin(), pts.end());
        }
        const char free = Poses::SceneFreeHand(a_actor, a_others);
        if (!free && !a_force && !a_o.keep) {
            a_o.hand = 0;
            return;
        }
        // ahead, to the hand's side, up: from a phone held out before the face to one held off to the side of somebody close
        static constexpr float kRead[][3] = { { 1.0f, 0.2f, -0.45f }, { 0.92f, 0.45f, -0.25f }, { 0.85f, 0.3f, -0.6f }, { 0.75f, 0.68f, -0.15f }, { 0.62f, 0.62f, 0.4f },
            { 0.88f, 0.35f, 0.3f }, { 0.5f, 0.86f, 0.0f }, { 0.55f, 0.78f, -0.4f }, { 0.35f, 0.75f, 0.58f }, { 0.25f, 0.96f, 0.15f } };
        // 2.6.3: a selfie: the arm out, from a little above and to its side; straight on, lower or right round to the side when
        // somebody is there
        static constexpr float kShot[][3] = { { 0.95f, 0.25f, 0.3f }, { 0.9f, 0.4f, 0.4f }, { 1.0f, 0.15f, 0.12f }, { 0.85f, 0.55f, 0.25f }, { 0.78f, 0.5f, 0.55f }, { 0.72f, 0.7f, 0.3f },
            { 0.92f, 0.4f, -0.1f }, { 0.6f, 0.8f, 0.2f }, { 0.55f, 0.65f, 0.6f }, { 0.75f, 0.65f, -0.15f }, { 0.4f, 0.9f, 0.3f } };
        constexpr float kReadAt = 25.0f, kShotAt = 44.0f;
        float best = -1e9f, low = 1e9f;
        for (const auto& p : them) low = std::min(low, p.z);
        for (const auto& p : Poses::BodyPoints(a_actor, 0)) low = std::min(low, p.z);
        const float scale = std::clamp(root->world.scale, 0.3f, 3.0f);
        const auto face = head + (ahead * 4.0f + up * 3.0f) * scale;
        const auto was = a_o;
        const float(*ways)[3] = a_selfie ? static_cast<const float(*)[3]>(kShot) : static_cast<const float(*)[3]>(kRead);
        const std::size_t count = a_selfie ? std::size(kShot) : std::size(kRead);
        for (const char hand : { 'r', 'l' }) {
            if (a_o.keep ? hand != a_o.keep : !a_force && hand != free) continue;
            const float side = hand == 'r' ? 1.0f : -1.0f;
            auto* shoulder = root->GetObjectByName(hand == 'r' ? "NPC R UpperArm [RUar]" : "NPC L UpperArm [LUar]");
            if (!shoulder) continue;
            const auto from = shoulder->world.translate;
            auto* elbow = root->GetObjectByName(hand == 'r' ? "NPC R Forearm [RLar]" : "NPC L Forearm [LLar]");
            auto* wrist = root->GetObjectByName(hand == 'r' ? "NPC R Hand [RHnd]" : "NPC L Hand [LHnd]");
            const float arm = elbow && wrist ? from.GetDistance(elbow->world.translate) + elbow->world.translate.GetDistance(wrist->world.translate) : 31.0f * scale;
            const float reach = arm * 0.97f + 5.5f * scale;   // the device's middle is a hand beyond the wrist
            const auto own = Poses::BodyPoints(a_actor, hand);
            for (std::size_t i = 0; i < count; ++i) {
                const auto& w = ways[i];
                const float len = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                const RE::NiPoint3 dir{ w[0] / len, w[1] * side / len, w[2] / len };
                const auto line = ahead * dir.x + right * dir.y + up * dir.z;
                float out = (a_selfie ? kShotAt : kReadAt) * scale;
                const auto off = head - from;   // no farther than the arm goes: |off + line * t| = reach
                const float b = ArmPose::Dot(off, line), under = b * b - ArmPose::Dot(off, off) + reach * reach;
                if (under <= 0.0f) continue;
                out = std::min(out, -b + std::sqrt(under));
                if (out < 14.0f * scale) continue;
                const auto at = head + line * out;
                float score = std::min(Clear(at, them), a_selfie ? 16.0f : 24.0f) + 0.6f * std::min(Clear((at + from) * 0.5f, them), 12.0f) + 0.3f * std::min(Clear(at, own), 16.0f);
                score -= 9.0f * (1.0f - dir.x);   // before the face
                if (at.z < low + 3.0f) score -= 25.0f;   // into the bed or the floor
                float block = 0.0f;
                if (a_selfie) {   // the farther the better, and nobody (nor their own other arm) between it and the face
                    block = std::max(InWay(at, face, them), InWay(at, face, own));
                    score += 0.8f * out / scale - 3.0f * block;
                }
                score += (hand == free ? 7.0f : 0.0f) + (hand == 'r' ? 1.5f : 0.0f);
                if (was.hand == hand) score += 3.0f + (was.selfie == a_selfie && ArmPose::Dot(ArmPose::Unit(was.want), dir) > 0.99f ? 4.0f : 0.0f);   // it stays where it is unless it gets crowded
                if (score > best) best = score, a_o.hand = hand, a_o.want = dir * out, a_o.inWay = block;
            }
        }
        a_o.selfie = a_selfie;
        if (was.hand != a_o.hand) a_o.cur = a_o.want;
    }

    std::string NameOf(RE::Actor* a_actor)
    {
        if (!a_actor) return {};
        if (a_actor->IsPlayerRef()) return Util::PlayerName();
        const char* n = a_actor->GetDisplayFullName();
        return n ? Util::GameText(n) : std::string{};
    }
}

namespace Scenes
{
    void Init()
    {
        if (auto* source = SKSE::GetModCallbackEventSource()) {
            source->AddEventSink(&g_sink);
            logger::info("Scenes: listening for OStim's scenes (selfies in them: wcSceneShots; the device in them: wcSceneArm)");
        }
    }

    void Revert()
    {
        std::scoped_lock lock(g_mx);
        g_scenes.clear();
        g_out.clear();
        OGazeLink::Clear();
    }

    bool MayHold(RE::Actor* a_actor)
    {
        if (!a_actor || a_actor->IsPlayerRef()) return false;
        {
            const auto fid = a_actor->GetFormID();
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_scenes.begin(), g_scenes.end(), [&](const auto& e) { return std::find(e.second.actors.begin(), e.second.actors.end(), fid) != e.second.actors.end(); });
            if (it == g_scenes.end() || it->second.child) return false;
        }
        return Flag("wcNsfw", false) && ArmWay() != "off";
    }

    std::vector<RE::Actor*> Others(RE::Actor* a_actor)
    {
        std::vector<RE::Actor*> others;
        for (const auto f : With(a_actor)) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(f); a && a->Is3DLoaded()) others.push_back(a);
        }
        return others;
    }

    std::optional<Grip> Hold(RE::Actor* a_actor, bool a_selfie)
    {
        if (!a_actor || !a_actor->Is3DLoaded()) return std::nullopt;
        const auto now = Clock::now();
        const auto fid = a_actor->GetFormID();
        auto& o = g_out[fid];
        const bool force = ArmWay() == "always";
        Clock::time_point changed{};
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [id, s] : g_scenes) {
                if (std::find(s.actors.begin(), s.actors.end(), fid) != s.actors.end()) changed = s.changed;
            }
        }
        // Only a free hand: with another animation the arm goes back to it for a second, to see what the hand does in it now.
        if (o.keep && now - o.kept > 60s) o.keep = 0;   // (its picture ended unseen)
        if (!force && !o.keep && OGazeLink::HandsBusy(a_actor)) {
            o.hand = 0, o.look = now;
            return std::nullopt;
        }
        if (!force && !o.keep && now - changed < 1200ms) {
            o.hand = 0, o.look = now;
            return std::nullopt;
        }
        if (now - o.seen > 2s) o = {};
        o.seen = now;
        if (now >= o.look || o.selfie != a_selfie) {
            o.look = now + 1200ms;
            Look(a_actor, Others(a_actor), force, a_selfie, o);
        }
        if (!o.hand) return std::nullopt;
        const float dt = o.last == Clock::time_point{} ? 1.0f : std::clamp(std::chrono::duration<float>(now - o.last).count(), 0.0f, 1.0f);
        o.last = now;
        o.cur = o.cur + (o.want - o.cur) * (1.0f - std::exp(-dt / (a_selfie ? 0.3f : 0.35f)));
        Grip g;
        RE::NiPoint3 head;
        Eyes::Face(a_actor, head, g.ahead, g.up, g.right);
        g.hand = o.hand;
        g.at = head + g.ahead * o.cur.x + g.right * o.cur.y + g.up * o.cur.z;
        if (!std::isfinite(g.at.x + g.at.y + g.at.z)) return std::nullopt;
        return g;
    }

    void Keep(RE::Actor* a_actor, char a_hand)
    {
        if (!a_actor) return;
        auto& o = g_out[a_actor->GetFormID()];
        o.keep = a_hand;
        o.kept = o.seen = Clock::now();
        if (a_hand) o.look = {};
    }
    bool Settled(RE::Actor* a_actor)
    {
        const auto it = a_actor ? g_out.find(a_actor->GetFormID()) : g_out.end();
        return it == g_out.end() || !it->second.hand || (it->second.selfie && it->second.cur.GetDistance(it->second.want) < 1.5f);
    }

    bool ChildNear(RE::Actor* a_actor)
    {
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!a_actor || !lists) return true;   // (not known: no picture)
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (!Util::Gone(a.get()) && Young(a.get()) && a->Is3DLoaded() && a->GetPosition().GetDistance(a_actor->GetPosition()) < 2500.0f) return true;
        }
        return false;
    }

    // One of them takes a selfie now. With a hand of theirs: a free one, or (wcSceneArm "always") the clearer one.
    bool Take(RE::Actor* a_actor, const std::vector<RE::Actor*>& a_all, int a_thread, std::uint32_t a_session = 0)
    {
        std::vector<RE::Actor*> others;
        for (auto* o : a_all) {
            if (o != a_actor) others.push_back(o);
        }
        const bool hasAngles = SelfieStudio::EnabledCount() > 0;
        char hand = Poses::SceneFreeHand(a_actor, a_all);
        if (MayHold(a_actor)) {   // 2.6.3: the hand a selfie can be taken with: the arm out, and a clear view of the face from there
            Out o;
            if (const auto it = g_out.find(a_actor->GetFormID()); it != g_out.end()) o = it->second;
            o.keep = 0;
            Look(a_actor, others, ArmWay() == "always", true, o);
            hand = o.hand;
            if (hand && o.inWay > 6.0f && !hasAngles) {
                logger::debug("Scenes: no selfie of {} now: somebody is between the device and the face from every side ({:.0f} units)", NameOf(a_actor), o.inWay);
                return false;
            }
        }
        if (!hand && hasAngles && ArmWay() == "always") hand = 'r';
        if (!hand) return false;
        if (!Eyes::SceneSelfie(a_actor, hand, others, a_session)) return false;
        if (const auto dev = Poses::DeviceInHand(a_actor); dev && dev->hand && std::string_view(dev->hand->name.c_str()).find("L Hand") != std::string_view::npos) hand = 'l';
        else if (const auto snap = Poses::GetArmSnapshot(a_actor)) hand = snap->hand;
        Keep(a_actor, hand);
        std::string with;
        for (auto* o : others) with += (with.empty() ? "" : ", ") + NameOf(o);
        logger::info("Scenes: {} takes a selfie in an OStim scene with {} (the {} hand)", NameOf(a_actor), with, hand == 'r' ? "right" : "left");
        std::scoped_lock lock(g_mx);
        if (auto it = g_scenes.find(a_thread); it != g_scenes.end()) it->second.lastSelfie = Clock::now(), it->second.took.insert(a_actor->GetFormID());
        return true;
    }

    bool SelfieNow(RE::Actor* a_actor, std::string* a_why, std::uint32_t a_session)
    {
        const auto no = [&](const char* a_reason) {
            if (a_why) *a_why = a_reason;
            return false;
        };
        if (!Flag("wcSceneShots", true) || !Flag("wcNsfw", false)) return no("selfies in scenes are off");
        Scene scene;
        {
            const auto fid = a_actor ? a_actor->GetFormID() : 0;
            std::scoped_lock lock(g_mx);
            for (const auto& [id, s] : g_scenes) {
                if (std::find(s.actors.begin(), s.actors.end(), fid) != s.actors.end()) scene = s;
            }
        }
        if (scene.actors.empty()) return no("they are in no scene");
        if (scene.child || ChildNear(a_actor)) return no("a child is near");
        if (!Eyes::CanShoot()) return no("another picture is being taken");
        if (Slate::Taken(a_actor)) return no("the device was still in their hand");
        std::vector<RE::Actor*> actors;
        for (const auto f : scene.actors) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(f); a && a->Is3DLoaded() && !a->IsDead()) actors.push_back(a);
        }
        return Take(a_actor, actors, scene.thread, a_session) || no("no hand of theirs was free, or somebody was in front of their face");
    }

    bool In(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock lock(g_mx);
        for (const auto& [id, s] : g_scenes) {
            if (std::find(s.actors.begin(), s.actors.end(), fid) != s.actors.end()) return true;
        }
        return false;
    }

    std::vector<RE::FormID> With(RE::Actor* a_actor)
    {
        std::vector<RE::FormID> out;
        if (!a_actor) return out;
        const auto fid = a_actor->GetFormID();
        std::scoped_lock lock(g_mx);
        for (const auto& [id, s] : g_scenes) {
            if (std::find(s.actors.begin(), s.actors.end(), fid) == s.actors.end()) continue;
            for (const auto f : s.actors) {
                if (f != fid) out.push_back(f);
            }
            break;
        }
        return out;
    }

    void Tick()
    {
        const auto now = Clock::now();
        if (now < g_next || !Flag("wcSceneShots", true) || !Flag("wcNsfw", false)) return;
        g_next = now + 5s;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !Eyes::CanShoot()) return;
        const auto every = std::chrono::minutes(Num("wcSceneSelfieMinutes", 4, 1, 60));   // (wcAuto: for the same one again)
        const auto after = std::chrono::seconds(Num("wcSceneSelfieAfter", 25, 5, 300));
        std::vector<Scene> scenes;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [id, s] : g_scenes) scenes.push_back(s);
        }
        static std::mt19937 rng{ std::random_device{}() };
        for (const auto& s : scenes) {
            if (s.child || s.actors.empty()) continue;
            if (s.thread == 0 && !Eyes::Hidden() && !Screen::QuickReady()) continue;   // the player's own: only where the picture leaves your view alone
            // 2.1.6 (wcAuto): each of them once a scene, as soon as a hand of theirs is free
            const bool automatic = Slate::Auto();
            if (now - s.started < (automatic ? 25s : after)) continue;
            if (!automatic && s.lastSelfie != Clock::time_point{} && now - s.lastSelfie < every) continue;
            std::vector<RE::Actor*> actors;
            for (const auto fid : s.actors) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid); a && a->Is3DLoaded() && !a->IsDead()) actors.push_back(a);
            }
            if (actors.size() != s.actors.size() || std::any_of(actors.begin(), actors.end(), Young) || ChildNear(actors.front())) continue;
            if (actors.front()->GetPosition().GetDistance(player->GetPosition()) > static_cast<float>(Num("wcSlateRange", 2000, 300, 6000)) * 1.75f) continue;
            // A chance each look, so a scene's selfie comes at a time of its own; who takes it, by a free hand.
            if (!automatic && std::uniform_int_distribution<int>(0, 99)(rng) >= 35) continue;
            std::shuffle(actors.begin(), actors.end(), rng);
            for (auto* a : actors) {
                if (a->IsPlayerRef() || a->IsChild() || Slate::Taken(a) || (automatic && s.took.contains(a->GetFormID()) && now - s.lastSelfie < every)) continue;   // (2.6.1: again after a while, in a long one)
                if (Take(a, actors, s.thread)) return;
            }
            // nobody had a hand free: looked at again a while later
            std::scoped_lock lock(g_mx);
            if (auto it = g_scenes.find(s.thread); it != g_scenes.end()) it->second.lastSelfie = now - every + 30s;
        }
    }

    std::string Status()
    {
        std::scoped_lock lock(g_mx);
        if (!g_seen.load()) return "No OStim scene seen this session.";
        return std::format("{} OStim scene(s) running.", g_scenes.size());
    }
}
