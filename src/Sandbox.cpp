#include "Oculory.h"

#include "PublicAPI.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// Oculory Sandbox (2.0.9, wcSandbox): people near the player who have nothing to do spend a while on their device, as
// people do. Only the arm holds it (Slate::Sandbox, Poses::HoldArm), so their AI goes on: they may walk off with it,
// sit down, turn to someone, and the other hand taps and slides on the screen.
//  - Who: someone near (wcSandboxRange, 2.1.4; wcSlateRange before) standing idle or seated (at an inn's table, on a
//    bench, on a throne; not at a workbench), in an idle, sandbox or wait package (2.1.4: a follower told to wait, as
//    SeverActions and other follower mods do it, counts as idle), not talking, fighting, eating, sleeping, unconscious,
//    paralysed or in a scene. The people of
//    World chat first; with wcSandboxEveryone anyone else too (a guard, a patron), who only scrolls. At most
//    wcSandboxMax at a time, each again only after wcSandboxMinutes.
//  - What they do, in a few steps: scroll World chat, look through someone's SkyBook page, browse the Flare shop (and
//    buy something now and then, with the points they have), chat (World chat's next turn knows they are on their
//    device, so they are likelier to write; a post of theirs that comes is typed there and then, Slate::BeginPost), and
//    upload: a quick selfie session where they stand (Selfies::TakeFor), whose best goes to World chat; and, since
//    2.1.0, film a SkyTube short where they stand (Shorts::Film).
//  - A jarl's hall (wcSandboxCourt): someone on their device at court may be told off by the jarl or the jarl's
//    housecarl (a line SkyrimNet voices, from a direct narration aimed at them; SNC:SN-WORLD-API), and put it away. Now and then a guard
//    gets a smack for it and lands on the floor (an animation from wcCourtSmackAnims, then PushActorAway). A jarl on
//    their device gets a word from the housecarl or the steward.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    enum class Kind { World, Book, Flare, Chat, Upload, Short };
    struct Step
    {
        Kind kind = Kind::World;
        float secs = 15.0f;
    };
    struct Session
    {
        RE::FormID fid = 0;
        std::string name;
        bool member = false;   // one of World chat's people (posts, shops, uploads); else they only scroll
        std::vector<Step> steps;
        std::size_t i = 0;
        Clock::time_point started{}, stepEnd{};
        std::string bought;    // 2.1.5: what this step's shop visit bought (decided as it begins, for the live screen)
        // court (wcSandboxCourt)
        RE::FormID scolder = 0;
        bool offenderJarl = false, guard = false, scolded = false, smack = false;
        Clock::time_point scoldAt{}, smackAt{}, pushAt{}, putAwayAt{};
    };
    std::vector<Session> g_sessions;                        // game thread
    std::map<RE::FormID, Clock::time_point> g_rest;         // game thread: not again before
    std::map<RE::FormID, Clock::time_point> g_courtRest;    // game thread: a hall's next telling-off, by cell
    Clock::time_point g_nextLook{};
    std::mt19937 g_rng{ std::random_device{}() };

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
    float Rand(float a_lo, float a_hi) { return std::uniform_real_distribution<float>(a_lo, a_hi)(g_rng); }
    bool Chance(int a_percent) { return std::uniform_int_distribution<int>(0, 99)(g_rng) < a_percent; }
    Clock::duration Secs(float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); }

    std::string NameOf(RE::Actor* a_actor)
    {
        const char* n = a_actor ? a_actor->GetDisplayFullName() : nullptr;
        return n && *n ? Util::GameText(n) : std::string{};
    }
    const char* Doing(Kind a_kind)
    {
        switch (a_kind) {
        case Kind::World: return "scrolling World chat";
        case Kind::Book: return "on SkyBook";
        case Kind::Flare: return "in the Flare shop";
        case Kind::Chat: return "writing in World chat";
        case Kind::Upload: return "about to take a selfie";
        case Kind::Short: return "about to film a short";
        }
        return "on their device";
    }

    // The packages someone is busy in: not the time to take a device out.
    bool BusyPackage(RE::Actor* a_actor)
    {
        auto* pkg = a_actor->GetCurrentPackage();
        if (!pkg) return false;
        using P = RE::PACKAGE_PROCEDURE_TYPE;
        switch (pkg->procedureType.get()) {
        case P::kSleep:
        case P::kEat:
        case P::kDialogue:
        case P::kAlarm:
        case P::kGreet:
        case P::kObserveCombat:
        case P::kTalkToDead:
        case P::kFlee:
        case P::kTrespass:
        case P::kEscortActor:
        case P::kEscortObject:
        case P::kAccompany:
        case P::kUseItemAt:
        case P::kVampireFeed:
        case P::kAmbush:
        case P::kAmbushFollow:
        case P::kFleeNotCombat:
        case P::kSearchForAttacker:
        case P::kMountActor:
        case P::kDismountActor:
        case P::kExploreTravel:
        case P::kActivate:
        case P::kGetUpFromChairBed:
        case P::kStealWarning:
        case P::kPickPocketWarning:
        case P::kReactToDestroyedObject:
        case P::kReactToGrenadeOrMine:
            return true;
        default:
            return false;
        }
    }
    bool Humanoid(RE::Actor* a_actor)
    {
        auto* race = a_actor->GetRace();
        auto* root = a_actor->Get3D(false);
        return race && race->HasKeywordString("ActorTypeNPC") && root && root->GetObjectByName("NPC R Hand [RHnd]") && root->GetObjectByName("NPC L Hand [LHnd]");
    }

    // ---- A jarl's hall ---------------------------------------------------------------------------------------------
    struct Court
    {
        RE::FormID jarl = 0, housecarl = 0, steward = 0;
        bool Valid() const { return jarl != 0; }
    };
    // The jarl, housecarl and steward in the same interior cell as a_actor, from the roles World chat knows people by
    // ("Jarl of Whiterun", "housecarl to Jarl Balgruuf", "steward of Whiterun"), so the jarls it has by name.
    Court CourtOf(RE::Actor* a_actor)
    {
        Court c;
        auto* cell = a_actor ? a_actor->GetParentCell() : nullptr;
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!cell || !cell->IsInteriorCell() || !lists) return c;
        std::unordered_map<std::string, std::string> roles;
        for (const auto& p : WorldChat::Network()) roles[Util::Lower(p.name)] = Util::Lower(p.role);
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->GetParentCell() != cell) continue;
            const auto it = roles.find(Util::Lower(NameOf(a.get())));
            if (it == roles.end()) continue;
            const auto& role = it->second;
            if (role.rfind("jarl of ", 0) == 0 && role.find("'s ") == std::string::npos) c.jarl = a->GetFormID();
            else if (role.find("housecarl") != std::string::npos && !c.housecarl) c.housecarl = a->GetFormID();
            else if (role.rfind("steward", 0) == 0 && !c.steward) c.steward = a->GetFormID();
        }
        return c;
    }
    // Someone who can tell another off now: there, awake, not fighting, not talking to the player, not on a device.
    bool CanScold(RE::FormID a_fid, RE::Actor* a_offender)
    {
        auto* a = a_fid ? RE::TESForm::LookupByID<RE::Actor>(a_fid) : nullptr;
        if (!a || a == a_offender || !a->Is3DLoaded() || a->IsDead() || a->IsInCombat() || Slate::Holds(a) || Eyes::Busy(a)) return false;
        if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->speaker && topics->speaker.get().get() == a) return false;
        const auto* st = a->AsActorState();
        if (st && st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping) return false;
        return a->GetPosition().GetDistance(a_offender->GetPosition()) < 3000.0f;
    }

    // The telling-off, at its time: SkyrimNet's direct narration makes the scolder speak to them (bystanders hear it).
    void Scold(Session& a_s, RE::Actor* a_offender)
    {
        a_s.scolded = true;
        auto* scolder = RE::TESForm::LookupByID<RE::Actor>(a_s.scolder);
        if (!scolder || !CanScold(a_s.scolder, a_offender) || !Slate::InSandbox(a_offender)) return;
        const auto sName = NameOf(scolder), oName = NameOf(a_offender);
        const auto c = CourtOf(a_offender);
        std::string text;
        if (a_s.offenderJarl) {
            text = std::format("{} sees Jarl {} scrolling a resonator in the middle of court, with petitioners waiting.", sName, oName);
        } else if (a_s.scolder == c.jarl) {
            text = std::format("Jarl {} catches {} tapping away at a resonator in the middle of court, in front of everyone.", sName, oName);
        } else {
            text = std::format("{} catches {} scrolling a resonator {} in the Jarl's hall.", sName, oName, a_s.guard ? "while on duty" : "in the middle of court");
        }
        if (PublicRegisterEvent && SkyNet::Available()) PublicRegisterEvent("direct_narration", text.c_str(), scolder->GetFormID(), a_offender->GetFormID(), nullptr, 0);
        logger::info("Sandbox: {}", text);
        Activity::Note(oName, "was told off by " + sName + " for being on the device at court");
        Activity::Note(sName, "told " + oName + " off for being on the device at court");
        const auto now = Clock::now();
        // a guard close by may get a smack for it (after the words have started); else the device goes away
        const float apart = scolder->GetPosition().GetDistance(a_offender->GetPosition());
        if (a_s.guard && !a_s.offenderJarl && apart < 600.0f && Chance(Num("wcCourtSmackChance", 20, 0, 100))) {
            a_s.smack = true;
            a_s.smackAt = now + Secs(Rand(2.5f, 4.0f));
        } else if (!a_s.offenderJarl || Chance(50)) {
            a_s.putAwayAt = now + Secs(Rand(2.5f, 5.0f));
        }
    }

    // The smack: the scolder turns to them and plays the first of wcCourtSmackAnims their graph takes (an animation event,
    // or an idle by its editor id); the guard is knocked over a moment later (PushActorAway).
    void Smack(Session& a_s, RE::Actor* a_offender)
    {
        a_s.smack = false;
        auto* scolder = RE::TESForm::LookupByID<RE::Actor>(a_s.scolder);
        if (!scolder || !scolder->Is3DLoaded() || scolder->IsInCombat() || scolder->GetPosition().GetDistance(a_offender->GetPosition()) > 700.0f) {
            a_s.putAwayAt = Clock::now();
            return;
        }
        const auto d = a_offender->GetPosition() - scolder->GetPosition();
        scolder->SetHeading(std::atan2(d.x, d.y));
        std::vector<std::string> anims;
        {
            const auto v = Config::Get("wcCourtSmackAnims");
            std::string list = v.is_string() ? v.get<std::string>() : std::string{};
            std::size_t at = 0;
            while (at <= list.size()) {
                const auto comma = list.find(',', at);
                auto one = Util::Trim(list.substr(at, comma == std::string::npos ? std::string::npos : comma - at));
                if (!one.empty()) anims.push_back(one);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
            anims.push_back("IdlePointClose");   // a jab of the finger at them, which every humanoid graph has
        }
        std::string played;
        for (const auto& a : anims) {
            if (Poses::PlayIdle(scolder, a)) {
                played = a;
                break;
            }
        }
        logger::info("Sandbox: {} smacks {} ({})", NameOf(scolder), NameOf(a_offender), played.empty() ? "no animation would play" : played);
        a_s.pushAt = Clock::now() + 450ms;
    }

    void Push(Session& a_s, RE::Actor* a_offender)
    {
        a_s.pushAt = {};
        auto* scolder = RE::TESForm::LookupByID<RE::Actor>(a_s.scolder);
        Slate::SandboxEnd(a_offender, "knocked over at court");
        if (!scolder) return;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, scolder);
        if (!self.IsObject()) return;
        auto object = self.GetObject();
        if (!object) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        const float force = static_cast<float>(Num("wcCourtSmackForce", 3, 1, 10));
        vm->DispatchMethodCall(object, "PushActorAway", RE::MakeFunctionArguments(static_cast<RE::Actor*>(a_offender), static_cast<float>(force)), none);
        const auto text = std::format("{} knocks {} to the floor for scrolling a resonator on duty.", NameOf(scolder), NameOf(a_offender));
        if (PublicRegisterEvent && SkyNet::Available()) PublicRegisterEvent("persistent_generic", text.c_str(), scolder->GetFormID(), a_offender->GetFormID(), nullptr, 0);
        Activity::Note(NameOf(a_offender), "was knocked to the floor by " + NameOf(scolder) + " for being on the device at court");
    }

    // ---- Sessions ---------------------------------------------------------------------------------------------------
    std::vector<Step> Plan(bool a_member, bool a_shorts)
    {
        std::vector<Step> steps;
        const bool shop = a_member && Flag("wcFlare", true);
        const bool upload = a_member && Flag("wcSandboxUploads", true) && Flag("wcSelfies", true) && Flag("wcPictures", true);
        const bool shorts = a_member && a_shorts && Flag("wcSandboxShorts", true) && Shorts::Ready();
        const int count = a_member ? std::uniform_int_distribution<int>(2, 4)(g_rng) : std::uniform_int_distribution<int>(1, 2)(g_rng);
        for (int n = 0; n < count; ++n) {
            std::vector<std::pair<Kind, double>> pool = { { Kind::World, 3.0 }, { Kind::Book, 2.0 } };
            if (a_member) pool.emplace_back(Kind::Chat, 2.0);
            if (shop) pool.emplace_back(Kind::Flare, 1.0);
            if (upload && n == count - 1) pool.emplace_back(Kind::Upload, 1.2);   // an upload ends the session
            if (shorts && n == count - 1) pool.emplace_back(Kind::Short, 1.0);    // 2.1.0: so does a short
            std::vector<double> w;
            for (const auto& p : pool) w.push_back(p.second);
            const auto kind = pool[std::discrete_distribution<std::size_t>(w.begin(), w.end())(g_rng)].first;
            if (!steps.empty() && steps.back().kind == kind && kind != Kind::World) continue;
            const float secs = kind == Kind::World ? Rand(12.0f, 30.0f) : kind == Kind::Book ? Rand(10.0f, 25.0f) : kind == Kind::Chat ? Rand(15.0f, 35.0f) :
                               kind == Kind::Flare ? Rand(8.0f, 20.0f) : 0.0f;
            steps.push_back({ kind, secs });
        }
        if (steps.empty()) steps.push_back({ Kind::World, Rand(12.0f, 30.0f) });
        return steps;
    }

    float Total(const std::vector<Step>& a_steps)
    {
        float t = 2.0f;
        for (const auto& s : a_steps) t += s.secs;
        return t;
    }

    void BeginStep(Session& a_s, RE::Actor* a_actor)
    {
        const auto& step = a_s.steps[a_s.i];
        const auto now = Clock::now();
        a_s.stepEnd = now + Secs(step.secs);
        // 2.1.5: with live screens they read the channel until a post of theirs is asked for (Slate::BeginPost turns the
        // hand to typing with the real text); without them, the hand types as before
        const bool live = Flag("wcLiveScreens", true) && Flag("wcLiveApps", true);
        Slate::SandboxDoing(a_actor, step.kind == Kind::Chat && !live ? 2 : 1);
        a_s.bought.clear();
        if (a_s.member) WorldChat::OnDevice(a_s.name, Doing(step.kind), step.secs + 2.0f);
        std::string note;
        switch (step.kind) {
        case Kind::World:
            note = "scrolls World chat";
            LiveScreens::Scrolls(a_s.name, step.secs);   // 2.1.5
            break;
        case Kind::Book:
            {
                // 2.1.4 (Who knows whom): mostly the page of someone they know, now and then anyone's
                std::string whose;
                if (const auto on = Config::Get("wcFamiliarity"); on.is_boolean() && on.get<bool>() && std::uniform_real_distribution<float>(0.0f, 1.0f)(g_rng) < 0.7f) {
                    if (const auto known = Familiarity::Of(a_s.name, 12); !known.empty()) {
                        whose = known[std::uniform_int_distribution<std::size_t>(0, known.size() - 1)(g_rng)].other;
                    }
                }
                if (whose.empty()) {
                    if (const auto people = WorldChat::Roster(); !people.empty()) whose = people[std::uniform_int_distribution<std::size_t>(0, people.size() - 1)(g_rng)].name;
                }
                if (whose.empty()) note = "looks through SkyBook";
                else note = Util::Lower(whose) == Util::Lower(a_s.name) ? "looks over their own SkyBook page" : "looks through " + whose + "'s SkyBook page";
                LiveScreens::Visits(a_s.name, whose.empty() ? a_s.name : whose, step.secs);   // 2.1.5
            }
            break;
        case Kind::Flare:
            note = "browses the Flare shop";
            a_s.bought = Shop::Visit(a_s.name);   // 2.1.5: decided now, so their screen shows the purchase
            LiveScreens::Shops(a_s.name, a_s.bought, step.secs);
            break;
        case Kind::Chat:
            note = "chats in World chat";
            LiveScreens::Scrolls(a_s.name, step.secs);   // 2.1.5: reading until a post of theirs is asked for
            break;
        case Kind::Upload: note = "lines up a selfie to upload"; break;
        case Kind::Short: note = "gets a short ready"; break;
        }
        Activity::Note(a_s.name, std::format("{} on the {} ({:.0f} s, Oculory Sandbox)", note, Slate::Device(), step.secs));
        if (step.kind != Kind::Chat && step.kind != Kind::Upload && step.kind != Kind::Short)   // 2.1.4: SkyrimNet events (posts, pictures and shorts have their own)
            OcEvents::Note(a_actor->GetFormID(), "device", std::format("{} {} on their resonator", a_s.name, note));
    }

    void EndStep(Session& a_s, RE::Actor* a_actor)
    {
        const auto& step = a_s.steps[a_s.i];
        if (step.kind == Kind::Flare && !a_s.bought.empty()) Activity::Note(a_s.name, "bought " + a_s.bought + " in the Flare shop (Oculory Sandbox)");
        (void)a_actor;
    }

    void Rest(RE::FormID a_fid)
    {
        const int minutes = Num("wcSandboxMinutes", 4, 1, 120);
        g_rest[a_fid] = Clock::now() + Secs(static_cast<float>(minutes) * 60.0f * Rand(0.8f, 1.3f));
    }

    // Who of those near may take their device out now, and the pick (the people of World chat, and court, first).
    RE::Actor* Pick(const std::unordered_set<std::string>& a_wanted, bool& a_member)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists) return nullptr;
        // 2.1.4: its own reach (wcSandboxRange), no longer the slate's: Within for posts set to 400 to quiet the device
        // sounds left the sandbox nobody farther than 6 m from you
        const float range = static_cast<float>(Num("wcSandboxRange", 2000, 300, 6000));
        const bool everyone = Flag("wcSandboxEveryone", true);
        const auto now = Clock::now();
        std::vector<std::pair<RE::Actor*, bool>> cands;
        std::vector<double> w;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->IsChild()) continue;
            const auto name = NameOf(a.get());
            if (name.empty()) continue;
            const bool member = a_wanted.contains(Util::Lower(name));
            if (!member && !everyone) continue;
            if (const auto it = g_rest.find(a->GetFormID()); it != g_rest.end() && now < it->second) continue;
            const float apart = a->GetPosition().GetDistance(player->GetPosition());
            if (apart > range || BusyPackage(a.get()) || !Humanoid(a.get())) continue;
            if (Util::Unavailable(a.get())) continue;   // 2.1.4: asleep, out cold, paralysed, held captive
            if (a->IsPlayerTeammate() && apart > 2000.0f) continue;   // 2.1.1: as far as a follower keeps it out (Slate's kFollowerLeft)
            if (!Slate::FreeForSandbox(a.get(), range)) continue;
            double weight = member ? 2.0 : 1.0;
            const auto* st = a->AsActorState();
            if (st && st->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting) weight *= 1.5;   // seated at an inn's table, on a bench
            if (Flag("wcSandboxCourt", true) && CourtOf(a.get()).Valid()) weight *= 1.5;
            cands.emplace_back(a.get(), member);
            w.push_back(weight);
        }
        if (cands.empty()) return nullptr;
        const auto& c = cands[std::discrete_distribution<std::size_t>(w.begin(), w.end())(g_rng)];
        a_member = c.second;
        return c.first;
    }

    void Start(RE::Actor* a_actor, bool a_member)
    {
        Session s;
        s.fid = a_actor->GetFormID();
        s.name = NameOf(a_actor);
        s.member = a_member;
        s.steps = Plan(a_member, a_member && Shorts::MayFilm(a_actor));
        s.started = Clock::now();
        if (!Slate::Sandbox(a_actor, Total(s.steps) + 30.0f, Chance(15) ? 'l' : 'r')) return;   // the session ends it; the slate's own end is a backstop
        // court: someone on their device in a jarl's hall may be told off
        if (Flag("wcSandboxCourt", true)) {
            const auto c = CourtOf(a_actor);
            auto* cell = a_actor->GetParentCell();
            const auto cellId = cell ? cell->GetFormID() : 0;
            const bool rested = !g_courtRest.contains(cellId) || s.started >= g_courtRest[cellId];
            if (c.Valid() && rested && Chance(Num("wcCourtScoldChance", 60, 0, 100))) {
                s.offenderJarl = s.fid == c.jarl;
                s.guard = a_actor->IsGuard();
                if (s.offenderJarl) {
                    s.scolder = CanScold(c.housecarl, a_actor) ? c.housecarl : CanScold(c.steward, a_actor) ? c.steward : 0;
                } else {
                    const bool jarlFirst = Chance(55);
                    const RE::FormID first = jarlFirst ? c.jarl : c.housecarl, second = jarlFirst ? c.housecarl : c.jarl;
                    s.scolder = CanScold(first, a_actor) ? first : CanScold(second, a_actor) ? second : CanScold(c.steward, a_actor) ? c.steward : 0;
                }
                if (s.scolder) {
                    s.scoldAt = s.started + Secs(Rand(4.0f, 12.0f));
                    g_courtRest[cellId] = s.started + Secs(static_cast<float>(Num("wcCourtMinutes", 3, 1, 60)) * 60.0f);
                }
            }
        }
        logger::debug("Sandbox: {} takes the {} out ({} step(s), {:.0f} s{})", s.name, Slate::Device(), s.steps.size(), Total(s.steps),
            s.scolder ? ", at court" : "");
        BeginStep(s, a_actor);
        g_sessions.push_back(std::move(s));
    }

    void Finish(Session& a_s, RE::Actor* a_actor, const char* a_why)
    {
        if (a_actor && Slate::InSandbox(a_actor)) Slate::SandboxEnd(a_actor, a_why);
        if (a_s.member) WorldChat::OnDevice(a_s.name, "", 0.0f);
        Rest(a_s.fid);
        a_s.fid = 0;
    }
}

namespace Sandbox
{
    void Tick(const std::unordered_set<std::string>& a_wanted)
    {
        if (!Flag("wcSandbox", true)) {
            if (!g_sessions.empty()) Revert();
            return;
        }
        const auto now = Clock::now();
        if (now < g_nextLook || Util::GameHalted()) return;
        g_nextLook = now + Secs(static_cast<float>(Num("wcSandboxEvery", 15, 3, 300)) * Rand(0.7f, 1.3f));
        // 2.1.1: 0 to 50 at once, or no limit (-1)
        if (const int cap = Num("wcSandboxMax", 3, -1, 50); cap >= 0 && Slate::SandboxCount() >= cap) return;
        bool member = false;
        if (auto* a = Pick(a_wanted, member)) Start(a, member);
    }

    void Frame()
    {
        if (g_sessions.empty()) return;
        const auto now = Clock::now();
        for (auto& s : g_sessions) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid);
            if (!actor || !Slate::InSandbox(actor)) {   // put away by the slate (they fought, talked, left, were gone...)
                Finish(s, actor, nullptr);
                continue;
            }
            // court
            if (s.scolder && !s.scolded && now >= s.scoldAt) Scold(s, actor);
            if (s.smack && now >= s.smackAt) Smack(s, actor);
            if (s.pushAt != Clock::time_point{} && now >= s.pushAt) {
                Push(s, actor);
                Finish(s, actor, nullptr);
                continue;
            }
            if (s.putAwayAt != Clock::time_point{} && now >= s.putAwayAt && !Slate::Writing(actor)) {
                Finish(s, actor, "told off at court");
                continue;
            }
            // the steps
            if (now < s.stepEnd || Slate::Writing(actor)) continue;   // a post being written is finished first
            EndStep(s, actor);
            if (++s.i >= s.steps.size()) {
                Finish(s, actor, "done");
                continue;
            }
            if (s.steps[s.i].kind == Kind::Short) {   // 2.1.0: a SkyTube short where they stand
                const auto name = s.name;
                Finish(s, actor, "to film a short");
                if (!Shorts::Film(actor)) Activity::Note(name, "wanted to film a short, but could not here (Oculory Sandbox)");
                continue;
            }
            if (s.steps[s.i].kind == Kind::Upload) {   // a selfie session where they stand; its best goes to World chat
                const auto name = s.name;
                Finish(s, actor, "to take a selfie to upload");
                const int count = std::uniform_int_distribution<int>(1, 2)(g_rng);
                std::string why;
                Activity::Note(name, Selfies::TakeFor(actor, count, WorldChat::Wanted(), &why) ? std::string("goes to take a selfie to upload (Oculory Sandbox)") :
                                                                                                std::format("wanted to upload a selfie, but could not take one here: {} (Oculory Sandbox)", why));
                continue;
            }
            BeginStep(s, actor);
        }
        std::erase_if(g_sessions, [](const Session& s) { return s.fid == 0; });
    }

    void Revert()
    {
        for (auto& s : g_sessions) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid);
            if (actor && Slate::InSandbox(actor)) Slate::SandboxEnd(actor, "the sandbox was switched off");
            if (s.member) WorldChat::OnDevice(s.name, "", 0.0f);
        }
        g_sessions.clear();
    }

    void Clear()
    {
        g_sessions.clear();
        g_rest.clear();
        g_courtRest.clear();
    }

    std::string Status()
    {
        if (g_sessions.empty()) return "Nobody near you is on their device for the sandbox right now.";
        std::string out;
        for (const auto& s : g_sessions) {
            if (!out.empty()) out += ", ";
            out += s.name + " (" + (s.i < s.steps.size() ? Doing(s.steps[s.i].kind) : "putting it away") + (s.scolder && !s.scolded ? ", at court" : "") + ")";
        }
        return "On their device now: " + out + ".";
    }
}
