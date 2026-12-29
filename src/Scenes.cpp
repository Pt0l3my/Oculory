#include "Oculory.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// SNC:OSTIM-EVENTS 2.0.9: OStim scenes, for the selfies people take in them (wcSceneSelfies, NSFW only).
//  - Which scenes run and who is in them: OStim's mod events (ostim_thread_start, ostim_thread_scenechanged,
//    ostim_thread_end; the thread's id in numArg, as OStimNet reads them) and, for each, Papyrus OThread.GetActors(id).
//    Without OStim nothing is ever sent, and nothing happens.
//  - The selfie: now and then, in a scene that has gone on a while and is near the player, one of its NPCs whose hand
//    is free (Poses::SceneFreeHand: touching nobody, their own body included) raises the device in that hand by the
//    arm alone (Eyes::SceneSelfie), over the scene's animation, which goes on. The player's own scenes (thread 0) are
//    left alone: OStim holds the camera there.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    struct Scene
    {
        int thread = 0;
        std::vector<RE::FormID> actors;
        Clock::time_point started{};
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

    // OThread.GetActors(id)'s answer.
    class ActorsBack : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit ActorsBack(int a_thread) : _thread(a_thread) {}
        void operator()(RE::BSScript::Variable a_result) override
        {
            std::vector<RE::FormID> fids;
            if (a_result.IsArray()) {
                if (auto arr = a_result.GetArray()) {
                    for (auto& v : *arr) {
                        if (auto* actor = RE::BSScript::UnpackValue<RE::Actor*>(&v)) fids.push_back(actor->GetFormID());
                    }
                }
            }
            std::scoped_lock lock(g_mx);
            if (auto it = g_scenes.find(_thread); it != g_scenes.end()) {
                it->second.actors = std::move(fids);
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
            logger::info("Scenes: listening for OStim's scenes (selfies in them: wcSceneSelfies)");
        }
    }

    void Revert()
    {
        std::scoped_lock lock(g_mx);
        g_scenes.clear();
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
        if (now < g_next || !Flag("wcSceneSelfies", false) || !Flag("wcNsfw", false)) return;
        g_next = now + 5s;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !Eyes::CanShoot()) return;
        const auto every = std::chrono::minutes(Num("wcSceneSelfieMinutes", 4, 1, 60));
        const auto after = std::chrono::seconds(Num("wcSceneSelfieAfter", 25, 5, 300));
        std::vector<Scene> scenes;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [id, s] : g_scenes) scenes.push_back(s);
        }
        static std::mt19937 rng{ std::random_device{}() };
        for (const auto& s : scenes) {
            if (s.thread == 0 || s.actors.empty()) continue;            // the player's own scene: OStim holds the camera
            // 2.1.6 (wcAuto): each of them once a scene, as soon as a hand of theirs is free
            const bool automatic = Slate::Auto();
            if (now - s.started < (automatic ? 25s : after)) continue;
            if (!automatic && s.lastSelfie != Clock::time_point{} && now - s.lastSelfie < every) continue;
            std::vector<RE::Actor*> actors;
            for (const auto fid : s.actors) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid); a && a->Is3DLoaded() && !a->IsDead()) actors.push_back(a);
            }
            if (actors.size() != s.actors.size()) continue;
            if (actors.front()->GetPosition().GetDistance(player->GetPosition()) > static_cast<float>(Num("wcSlateRange", 2000, 300, 6000)) * 1.75f) continue;
            // A chance each look, so a scene's selfie comes at a time of its own; who takes it, by a free hand.
            if (!automatic && std::uniform_int_distribution<int>(0, 99)(rng) >= 35) continue;
            std::shuffle(actors.begin(), actors.end(), rng);
            for (auto* a : actors) {
                if (a->IsPlayerRef() || a->IsChild() || Slate::Taken(a) || (automatic && s.took.contains(a->GetFormID()))) continue;
                const char hand = Poses::SceneFreeHand(a, actors);
                if (!hand) continue;
                std::vector<RE::Actor*> others;
                for (auto* o : actors) {
                    if (o != a) others.push_back(o);
                }
                if (Eyes::SceneSelfie(a, hand, others)) {
                    std::scoped_lock lock(g_mx);
                    if (auto it = g_scenes.find(s.thread); it != g_scenes.end()) it->second.lastSelfie = now, it->second.took.insert(a->GetFormID());
                    std::string with;
                    for (auto* o : others) with += (with.empty() ? "" : ", ") + NameOf(o);
                    logger::info("Scenes: {} takes a selfie in an OStim scene with {} ({} hand free)", NameOf(a), with, hand == 'r' ? "right" : "left");
                    return;
                }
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
