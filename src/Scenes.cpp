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

    // Where each of them holds it: a direction from the face in its own axes (ahead, right, up), looked at anew now and then.
    struct Out
    {
        char hand = 0;             // 0: none free
        RE::NiPoint3 want, cur;    // unit vectors
        Clock::time_point look{}, last{}, seen{};
    };
    std::map<RE::FormID, Out> g_out;   // game thread

    float Clear(const RE::NiPoint3& a_p, const std::vector<RE::NiPoint3>& a_pts)
    {
        float out = 1e9f;
        for (const auto& p : a_pts) out = std::min(out, a_p.GetDistance(p));
        return out;
    }
    void Look(RE::Actor* a_actor, const std::vector<RE::Actor*>& a_others, bool a_force, Out& a_o)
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
        if (!free && !a_force) {
            a_o.hand = 0;
            return;
        }
        // ahead, to the hand's side, up: from a phone held out before the face to one held off to the side of somebody close
        static constexpr float kWays[][3] = { { 1.0f, 0.22f, -0.05f }, { 0.92f, 0.45f, 0.1f }, { 0.85f, 0.35f, 0.42f }, { 0.75f, 0.68f, 0.05f }, { 0.62f, 0.62f, 0.5f },
            { 0.88f, 0.35f, -0.35f }, { 0.5f, 0.86f, 0.12f }, { 0.55f, 0.78f, -0.3f }, { 0.35f, 0.75f, 0.58f }, { 0.25f, 0.96f, 0.15f } };
        float best = -1e9f;
        const auto was = a_o;
        for (const char hand : { 'r', 'l' }) {
            if (!a_force && hand != free) continue;
            const float side = hand == 'r' ? 1.0f : -1.0f;
            auto* shoulder = root->GetObjectByName(hand == 'r' ? "NPC R UpperArm [RUar]" : "NPC L UpperArm [LUar]");
            if (!shoulder) continue;
            const auto from = shoulder->world.translate;
            const auto own = Poses::BodyPoints(a_actor, hand);
            for (const auto& w : kWays) {
                const float len = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                const RE::NiPoint3 dir{ w[0] / len, w[1] * side / len, w[2] / len };
                const auto at = head + (ahead * dir.x + right * dir.y + up * dir.z) * 32.0f;
                float score = std::min(Clear(at, them), 24.0f) + 0.6f * std::min(Clear((at + from) * 0.5f, them), 12.0f) + 0.3f * std::min(Clear(at, own), 16.0f);
                score -= 9.0f * (1.0f - dir.x) + 1.2f * std::max(0.0f, at.GetDistance(from) - 40.0f);   // before the face, and within reach
                score += (hand == free ? 7.0f : 0.0f) + (hand == 'r' ? 1.5f : 0.0f);
                if (was.hand == hand) score += 3.0f + (ArmPose::Dot(was.want, dir) > 0.99f ? 4.0f : 0.0f);   // it stays where it is unless it gets crowded
                if (score > best) best = score, a_o.hand = hand, a_o.want = dir;
            }
        }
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

    std::optional<Grip> Hold(RE::Actor* a_actor, float a_ahead)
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
        if (!force && now - changed < 1200ms) {
            o.hand = 0, o.look = now;
            return std::nullopt;
        }
        if (now - o.seen > 2s) o = {};
        o.seen = now;
        if (now >= o.look) {
            o.look = now + 1200ms;
            std::vector<RE::Actor*> others;
            for (const auto f : With(a_actor)) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(f); a && a->Is3DLoaded()) others.push_back(a);
            }
            Look(a_actor, others, force, o);
        }
        if (!o.hand) return std::nullopt;
        const float dt = o.last == Clock::time_point{} ? 1.0f : std::clamp(std::chrono::duration<float>(now - o.last).count(), 0.0f, 1.0f);
        o.last = now;
        o.cur = o.cur + (o.want - o.cur) * (1.0f - std::exp(-dt / 0.35f));
        Grip g;
        RE::NiPoint3 head;
        Eyes::Face(a_actor, head, g.ahead, g.up, g.right);
        g.hand = o.hand;
        auto* root = a_actor->Get3D(false);
        const float scale = root ? std::clamp(root->world.scale, 0.3f, 3.0f) : 1.0f;
        g.at = head + (g.ahead * o.cur.x + g.right * o.cur.y + g.up * o.cur.z) * (a_ahead * scale);
        if (!std::isfinite(g.at.x + g.at.y + g.at.z)) return std::nullopt;
        return g;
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
    bool Take(RE::Actor* a_actor, const std::vector<RE::Actor*>& a_all, int a_thread)
    {
        char hand = Poses::SceneFreeHand(a_actor, a_all);
        if (const auto grip = MayHold(a_actor) ? Hold(a_actor, 38.0f) : std::nullopt) hand = grip->hand;
        if (!hand) return false;
        std::vector<RE::Actor*> others;
        for (auto* o : a_all) {
            if (o != a_actor) others.push_back(o);
        }
        if (!Eyes::SceneSelfie(a_actor, hand, others)) return false;
        std::string with;
        for (auto* o : others) with += (with.empty() ? "" : ", ") + NameOf(o);
        logger::info("Scenes: {} takes a selfie in an OStim scene with {} (the {} hand)", NameOf(a_actor), with, hand == 'r' ? "right" : "left");
        std::scoped_lock lock(g_mx);
        if (auto it = g_scenes.find(a_thread); it != g_scenes.end()) it->second.lastSelfie = Clock::now(), it->second.took.insert(a_actor->GetFormID());
        return true;
    }

    bool SelfieNow(RE::Actor* a_actor, std::string* a_why)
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
        return Take(a_actor, actors, scene.thread) || no("no hand of theirs was free");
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
