#include "Oculory.h"

#include "PublicAPI.h"

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// Oculory Sandbox: the people of World chat are on their device whenever nothing needs their hands (2.1.6; a short
// session now and then from 2.0.9 to 2.1.5). Despite its name it is not an AI package: a package that kept them on
// their device would have to win over the one that makes them follow you, keep a shop or play a scene, and end it. Only
// their arms are Oculory's (Slate::Sandbox, Poses::HoldArm), whatever package they run, so they follow, walk, run, sit
// and trade as always with the device in hand.
//  - Who: everyone of World chat's people whose 3D is loaded, and with wcSandboxEveryone anyone else (who only
//    scrolls), wcSandboxMax at most (no limit by default).
//  - When: one list of what puts the device away (Slate::Blocked): a fight (theirs or yours), a weapon out, a scene,
//    sleep, work at a bench or a forge, water, a horse, sneaking, an alarm, a picture being taken...
//    Nothing on it: the device comes out at once and stays out. What passes in a moment
//    (sitting down, a sprint, an animation) puts it away only when it lasts (kSoftFor). Checked a few times a second.
//    The clock stands still while the game is paused (Util::PlayClock).
//  - What they do on it follows what is new to them (wcAuto, NextByState), not timers: posts they have not read, for as
//    long as reading them takes; points earned, the Flare shop; a place nobody filmed yet, a short; someone they have just
//    read, their SkyBook page; else a look back over the channel. A post of theirs that comes is typed there and then
//    (Slate::BeginPost). Selfies start by themselves where there is something new to take one with (Selfies::Tick).
//    With wcAuto off, by chance and the waits of the menu, as before 2.1.6 (Next).
//  - Nothing unseen (wcPhysical): everyone whose 3D is loaded does what they do on Oculory with the device in hand, or not
//    at all. World chat, the parties, SkyBook and the shop ask Reach first: Ready (it is out: go on), Wait (it is being
//    taken out, or something is in the way: later) or Far (not loaded: as they like). A line that cannot be written for
//    three minutes is not written. What they know of the channel ends where they last looked (SeenUntil).
//  - A talk goes on with the device in hand (2.1.7; before, you talking to them put it away). Who is near someone on their
//    device is told so in SkyrimNet's prompt (oculory_device, submodules/user_final_instructions/0172) and may ask them to
//    put it away (AskToPutResonatorAway); someone you ask, or who wants to give a person their full attention, does it
//    themselves (PutResonatorAway), or does not. Asked by an NPC, they may refuse too: the LLM decides (oculory_put_away). It stays away until that talk is over: both quiet for a while, or gone apart.
//  - A jarl's hall (wcSandboxCourt): someone on their device at court may be told off by the jarl or the jarl's
//    housecarl (a line SkyrimNet voices, from a direct narration aimed at them; SNC:SN-WORLD-API), and put it away. Now and then a guard
//    gets a smack for it and lands on the floor (an animation from wcCourtSmackAnims, then PushActorAway). A jarl on
//    their device gets a word from the housecarl or the steward.

namespace
{
    using Clock = Util::PlayClock;   // 2.1.6: stands still while the game is paused
    using namespace std::chrono_literals;

    enum class Kind { World, Book, Flare, Chat, Upload, Short };
    struct Step
    {
        Kind kind = Kind::World;
        float secs = 15.0f;
        std::string whose;     // 2.1.6: whose SkyBook page ("": someone they know)
    };
    struct Session
    {
        RE::FormID fid = 0;
        std::string name;
        bool member = false;   // one of World chat's people (posts, shops, uploads); else they only scroll
        bool once = false;     // out for one thing (Reach), not for the pastime
        Step step;             // what they do on it now
        Clock::time_point started{}, stepEnd{};
        Clock::time_point lingerUntil{}; // 2.8.7: keep browsing/reading after activity until this passes with no new stimulus
        Clock::time_point softSince{};   // something that passes by itself has them since then
        std::string page;      // 2.1.7: whose SkyBook page they are on
        RE::FormID saw = 0;    // 2.1.7: they put it away for having seen this one told off
        std::string bought;    // 2.1.5: what this step's shop visit bought (decided as it begins, for the live screen)
        // court (wcSandboxCourt)
        RE::FormID scolder = 0;
        bool offenderJarl = false, guard = false, scolded = false, smack = false;
        Clock::time_point scoldAt{}, smackAt{}, pushAt{}, putAwayAt{};
    };
    // Someone near who may be on their device, on it or not.
    struct Person
    {
        std::string name;
        bool member = false, hands = true;
        const char* why = nullptr;      // what keeps the device away now (nullptr: nothing)
        Clock::time_point freeSince{};  // nothing has kept it away since then
        float after = 3.0f;             // seconds until it comes out this time (each time a little different)
        Clock::time_point notBefore{};  // a break, a telling-off
        const char* rest = nullptr;     // ...and which
        Clock::time_point shop{}, upload{}, film{};   // the next of each no sooner
        Clock::time_point seen{};
        // 2.1.6 (wcAuto): what is new to them
        std::uint32_t read = 0;         // the newest post they have read
        std::string author;             // who wrote something they have just read: a page to look at
        int points = -1;                // Flare points when they last looked at the shop
        // told off at court: in which hall, how often, by whom
        RE::FormID toldCell = 0, toldBy = 0;
        int told = 0;
        std::int64_t looked = 0;        // when they last had the channel before them (wall clock, ms)
    };
    struct Snap   // g_statusMx: what other threads may ask (Away, SeenUntil, Lookers)
    {
        RE::FormID fid = 0;
        bool out = false, away = false;
        std::int64_t looked = 0;
    };
    std::map<std::string, Snap> g_snaps;   // g_statusMx; lower-case name -> the loaded people now
    std::int64_t WallMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    std::vector<Session> g_sessions;                        // game thread
    std::string g_here, g_filmed;                           // game thread: the place you are in, and one where a short was filmed this visit
    std::map<RE::FormID, Person> g_people;                  // game thread
    std::map<RE::FormID, Clock::time_point> g_courtRest;    // game thread: a hall's next telling-off, by cell
    std::unordered_set<std::string> g_wanted;               // game thread: World chat's people (Tick)
    Clock::time_point g_nextLook{}, g_nextCheck{};
    std::mt19937 g_rng{ std::random_device{}() };
    std::mutex g_statusMx;
    std::string g_status;                                    // g_statusMx
    // 2.1.7: the people near now, for SkyrimNet's worker threads (whose device is out, and what they are doing on it).
    struct Near
    {
        RE::FormID fid = 0;
        std::string name, doing;   // doing: "" with no device in hand
        RE::NiPoint3 at;
    };
    std::vector<Near> g_close;                               // g_statusMx
    // 2.1.7: talks. g_talkMx (never held with another lock).
    struct Talk
    {
        RE::FormID with = 0;
        Clock::time_point at{};
        std::string said;          // their own last line to that person ("" none yet)
    };
    // Asked to put the device away. By you: they answer, and their reply itself decides (the action PutResonatorAway, or
    // not). By an NPC: Pending until the LLM has decided for them (oculory_put_away), from their own answer when they
    // gave one.
    enum class Asked { Pending, Away, Refused };
    struct Ask
    {
        Asked state = Asked::Away;
        int serial = 0;            // which asking the LLM's answer belongs to
        bool sent = false;         // Pending: the LLM is at it
        Clock::time_point at{}, replied{};
        std::string reply, why;    // what they answered; why they refused

        RE::FormID by = 0;         // who asked, or whom they give their attention (0: nobody known)
        bool own = false;          // their own choice
        Clock::time_point from{};  // after the words are said
        Clock::time_point last{};  // the last line between them
    };
    std::mutex g_talkMx;
    std::map<RE::FormID, Talk> g_talks;
    std::map<RE::FormID, Ask> g_asks;
    constexpr auto kReplyFor = 9s;        // asked by an NPC: this long for an answer of their own before the LLM decides without one
    constexpr auto kReplyDone = 3s;       // ...and after one, for the action that may come with it
    constexpr auto kDecideFor = 45s;      // no answer from the LLM: they go along with it
    constexpr auto kTalkNow = 15s;        // in a talk: a line of it this recently (voices lag behind the text)
    constexpr auto kTalkOver = 45s;       // over: both quiet this long
    constexpr float kTalkApart = 900.0f;  // ...or this far apart (13 m)
    constexpr float kTalkNear = 600.0f;   // near enough to speak to about it
    constexpr auto kSoftFor = 2500ms, kAnimationFor = 6000ms, kPostureFor = 600ms;
    constexpr float kShopEvery = 420.0f, kUploadEvery = 600.0f, kShortEvery = 1200.0f;   // seconds of play, a little varied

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

    // How long nothing must have been in the way before it comes out: with wcAuto a moment, not the same for everyone.
    float After() { return Slate::Auto() ? Rand(0.5f, 2.5f) : static_cast<float>(Num("wcSandboxAfter", 3, 1, 120)) * Rand(0.7f, 1.8f); }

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

    Clock::time_point g_scoldFree{};   // the words of the last telling-off are over
    // Whether the one who tells people off has them in view.
    bool Watches(RE::FormID a_scolder, RE::Actor* a_actor)
    {
        auto* a = a_scolder ? RE::TESForm::LookupByID<RE::Actor>(a_scolder) : nullptr;
        if (!a || !a->Is3DLoaded() || a->IsDead() || a->GetParentCell() != a_actor->GetParentCell() || a->GetPosition().GetDistance(a_actor->GetPosition()) > 3000.0f) return false;
        bool unused = false;
        return a->HasLineOfSight(a_actor, unused);
    }
    // wcAuto: told once, they (and whoever saw it) keep the device away while they are watched; told twice, until they
    // leave the hall. nullptr: nothing keeps it away.
    const char* KeptAway(const Person& a_p, RE::Actor* a_actor)
    {
        auto* cell = a_actor->GetParentCell();
        if (!a_p.told || !cell || cell->GetFormID() != a_p.toldCell) return nullptr;
        if (a_p.told >= 2) return "told off twice at court";
        return Watches(a_p.toldBy, a_actor) ? "told off at court, and watched" : nullptr;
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
        Ledger::Count(oName, "scolded");   // 2.3.0: and it costs them a little of their standing
        Ledger::Took(oName, -1, 0, "told off at court");
        Activity::Note(sName, "told " + oName + " off for being on the device at court");
        const auto now = Clock::now();
        // a guard close by may get a smack for it (after the words have started); else the device goes away
        const float apart = scolder->GetPosition().GetDistance(a_offender->GetPosition());
        if (Slate::Auto()) {   // the first time a word, and the others see it; a guard caught again gets a smack
            g_scoldFree = now + 12s;
            auto* cell = a_offender->GetParentCell();
            int times = 1;
            for (auto& s : g_sessions) {
                auto* a = RE::TESForm::LookupByID<RE::Actor>(s.fid);
                const auto it = g_people.find(s.fid);
                if (!a || !cell || it == g_people.end() || a->GetParentCell() != cell || (a != a_offender && (s.offenderJarl || !Watches(a_s.scolder, a)))) continue;
                auto& p = it->second;
                if (p.toldCell != cell->GetFormID()) p.told = 0;
                p.toldCell = cell->GetFormID(), p.toldBy = a_s.scolder;
                p.told = a == a_offender ? p.told + 1 : std::max(p.told, 1);
                if (a == a_offender) times = p.told;
                else if (s.putAwayAt == Clock::time_point{}) s.putAwayAt = now + Secs(Rand(1.0f, 4.0f)), s.saw = a_offender->GetFormID(), s.scolder = a_s.scolder, s.scolded = true;
            }
            if (a_s.guard && !a_s.offenderJarl && times >= 2 && apart < 600.0f) a_s.smack = true, a_s.smackAt = now + Secs(Rand(2.5f, 4.0f));
            else a_s.putAwayAt = now + Secs(Rand(2.5f, 5.0f));
            return;
        }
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

    // ---- On their device --------------------------------------------------------------------------------------------
    // 2.1.6 (wcAuto): the next thing they do on it, from what is new to them: posts they have not read (as long as reading
    // them takes), points to spend, a place nobody filmed yet, the page of someone they have just read; else a look round.
    Step NextByState(Person& a_p, Kind a_last, RE::Actor* a_actor)
    {
        const auto me = Util::Lower(a_p.name);
        float reading = 0.0f;
        std::uint32_t newest = a_p.read;
        for (const auto& f : WorldChat::Recent(24)) {   // newest first
            if (!f.id) continue;   // a death's notice: nothing to read on
            if (f.id <= a_p.read) break;
            newest = std::max(newest, f.id);
            if (Util::Lower(f.who) == me) continue;
            if (reading < 60.0f) reading += Slate::ReadTime(a_p.name, f.text, !f.pic.empty());
            if (a_p.author.empty() && !f.player && !f.who.empty()) a_p.author = f.who;
        }
        a_p.read = newest;
        if (reading > 0.0f) return { Kind::World, std::clamp(reading, 4.0f, 60.0f) };
        if (a_p.member) {
            if (Flag("wcSandboxShorts", true) && !g_here.empty() && g_filmed != g_here && !a_actor->IsMoving() && Slate::PlaceKey(a_actor) == g_here && Shorts::Ready() &&
                Shorts::MayFilm(a_actor)) {
                g_filmed = g_here;
                return { Kind::Short, 0.0f };
            }
            if (Flag("wcFlare", true)) {
                const int points = Shop::PointsOf(a_p.name);
                if (points > a_p.points) {   // earned some since they last looked
                    a_p.points = points;
                    return { Kind::Flare, Rand(12.0f, 24.0f) };
                }
                a_p.points = points;
            }
        }
        if (!a_p.author.empty() || a_last != Kind::Book) return { Kind::Book, Rand(12.0f, 26.0f), std::exchange(a_p.author, {}) };
        return { Kind::World, Rand(20.0f, 45.0f) };   // back over the older ones
    }

    // The next thing they do on it, after a_last.
    Step Next(Person& a_p, Kind a_last, RE::Actor* a_actor)
    {
        if (Slate::Auto()) return NextByState(a_p, a_last, a_actor);
        const auto now = Clock::now();
        std::vector<std::pair<Kind, double>> pool = { { Kind::World, 3.0 }, { Kind::Book, a_last == Kind::Book ? 0.4 : 2.0 } };
        if (a_p.member) {
            pool.emplace_back(Kind::Chat, a_last == Kind::Chat ? 0.6 : 2.0);
            if (Flag("wcFlare", true) && now >= a_p.shop) pool.emplace_back(Kind::Flare, 1.0);
            if (Flag("wcSandboxUploads", true) && Flag("wcSelfies", true) && Flag("wcPictures", true) && now >= a_p.upload) pool.emplace_back(Kind::Upload, 0.8);
            if (Flag("wcSandboxShorts", true) && now >= a_p.film && Shorts::Ready() && Shorts::MayFilm(a_actor)) pool.emplace_back(Kind::Short, 0.6);
        }
        std::vector<double> w;
        for (const auto& p : pool) w.push_back(p.second);
        const auto kind = pool[std::discrete_distribution<std::size_t>(w.begin(), w.end())(g_rng)].first;
        const float secs = kind == Kind::World ? Rand(15.0f, 40.0f) : kind == Kind::Book ? Rand(12.0f, 30.0f) : kind == Kind::Chat ? Rand(20.0f, 45.0f) :
                           kind == Kind::Flare ? Rand(12.0f, 25.0f) : 0.0f;
        if (kind == Kind::Flare) a_p.shop = now + Secs(kShopEvery * Rand(0.7f, 1.5f));
        if (kind == Kind::Upload) a_p.upload = now + Secs(kUploadEvery * Rand(0.7f, 1.5f));
        if (kind == Kind::Short) a_p.film = now + Secs(kShortEvery * Rand(0.7f, 1.5f));
        return { kind, secs };
    }

    void BeginStep(Session& a_s, RE::Actor* a_actor)
    {
        const auto& step = a_s.step;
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
            {
                // 2.8.8: occasionally watch a SkyTube short on the live screen instead of always scrolling World
                bool watched = false;
                if (static std::mt19937 s_wRng{ std::random_device{}() }; std::uniform_int_distribution<int>(0, 99)(s_wRng) < 18) {
                    const auto list = Shorts::PageList();
                    if (list.is_array() && !list.empty()) {
                        const auto& sh = list[std::uniform_int_distribution<std::size_t>(0, list.size() - 1)(s_wRng)];
                        const auto title = Util::JStr(sh, "title");
                        const auto id = Util::JStr(sh, "id");
                        const auto pic = !id.empty() ? ("short_" + id + ".jpg") : std::string{};
                        note = title.empty() ? "watches a SkyTube short" : ("watches a SkyTube short (" + title + ")");
                        LiveScreens::Watches(a_s.name, title.empty() ? "SkyTube Short" : title, step.secs, pic);
                        watched = true;
                    }
                }
                if (!watched) {
                    note = "scrolls World chat";
                    LiveScreens::Scrolls(a_s.name, step.secs);   // 2.1.5
                }
            }
            break;
        case Kind::Book:
            {
                // 2.1.4 (Who knows whom): mostly the page of someone they know, now and then anyone's
                std::string whose = step.whose;
                if (const auto on = Config::Get("wcFamiliarity"); whose.empty() && on.is_boolean() && on.get<bool>() && std::uniform_real_distribution<float>(0.0f, 1.0f)(g_rng) < 0.7f) {
                    if (const auto known = Familiarity::Of(a_s.name, 12); !known.empty()) {
                        whose = known[std::uniform_int_distribution<std::size_t>(0, known.size() - 1)(g_rng)].other;
                    }
                }
                if (whose.empty()) {
                    if (const auto people = WorldChat::Roster(); !people.empty()) whose = people[std::uniform_int_distribution<std::size_t>(0, people.size() - 1)(g_rng)].name;
                }
                if (whose.empty()) note = "looks through SkyBook";
                else note = Util::Lower(whose) == Util::Lower(a_s.name) ? "looks over their own SkyBook page" : "looks through " + whose + "'s SkyBook page";
                a_s.page = whose;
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
        const auto& step = a_s.step;
        if (step.kind == Kind::Flare && !a_s.bought.empty()) Activity::Note(a_s.name, "bought " + a_s.bought + " in the Flare shop (Oculory Sandbox)");
        (void)a_actor;
    }

    void Start(RE::Actor* a_actor, Person& a_p, bool a_once = false)
    {
        Session s;
        s.once = a_once;
        s.fid = a_actor->GetFormID();
        s.name = a_p.name;
        s.member = a_p.member;
        s.started = Clock::now();
        s.lingerUntil = s.started + Secs(Slate::LingerSeconds());
        if (!Slate::Sandbox(a_actor, Chance(15) ? 'l' : 'r')) return;
        // the first thing is never a picture: they have only just taken it out
        s.step = Next(a_p, Kind::World, a_actor);
        if (s.step.kind == Kind::Upload || s.step.kind == Kind::Short) s.step = { Kind::World, Rand(15.0f, 40.0f) };
        if (a_once) s.step = { Kind::World, 8.0f };
        // court: someone on their device in a jarl's hall may be told off
        if (Flag("wcSandboxCourt", true)) {
            const auto c = CourtOf(a_actor);
            auto* cell = a_actor->GetParentCell();
            const auto cellId = cell ? cell->GetFormID() : 0;
            const bool rested = Slate::Auto() || !g_courtRest.contains(cellId) || s.started >= g_courtRest[cellId];
            if (c.Valid() && rested && (Slate::Auto() || Chance(Num("wcCourtScoldChance", 60, 0, 100)))) {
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
        logger::debug("Sandbox: {} takes the {} out{}", s.name, Slate::Device(), s.scolder ? " (at court)" : "");
        Activity::Note(s.name, std::format("took the {} out ({})", Slate::Device(), a_once ? "something to do on it" : "nothing else to do, Oculory Sandbox"));
        BeginStep(s, a_actor);
        g_sessions.push_back(std::move(s));
    }

    // Put away. a_rest: not out again before that many seconds, for that reason (a break, a telling-off); else as soon as
    // nothing is in the way.
    // 2.1.7: what they are doing on it, for the event of their stopping.
    std::string DoingNow(const Session& a_s, RE::Actor* a_actor)
    {
        if (a_actor && Slate::Writing(a_actor)) return "writing a post on their resonator";
        switch (a_s.step.kind) {
        case Kind::Book:
            if (a_s.page.empty()) return "looking through SkyBook on their resonator";
            return Util::Lower(a_s.page) == Util::Lower(a_s.name) ? "looking over their own SkyBook page" : "looking through " + a_s.page + "'s SkyBook page";
        case Kind::Flare: return "browsing the Flare shop on their resonator";
        case Kind::Chat: return "chatting in World chat on their resonator";
        default: return "reading World chat on their resonator";
        }
    }
    // Game thread, before the device goes: the event, when it was out long enough to be noticed.
    void TellStop(const Session& a_s, RE::Actor* a_actor, const char* a_why)
    {
        if (!a_actor || !a_why || Clock::now() - a_s.started < 3s) return;
        const auto actorOf = [](RE::FormID a_f) { return a_f ? RE::TESForm::LookupByID<RE::Actor>(a_f) : nullptr; };
        const bool told = std::strcmp(a_why, "told off at court") == 0;
        Sandbox::NoteStop(a_actor, DoingNow(a_s, a_actor), told ? (a_s.saw ? "saw it" : "told off") : a_why, actorOf(a_s.scolder), actorOf(a_s.saw));
    }

    void Finish(Session& a_s, RE::Actor* a_actor, const char* a_why, float a_rest = 0.0f, const char* a_restWhy = nullptr)
    {
        if (a_actor && Slate::InSandbox(a_actor)) {
            TellStop(a_s, a_actor, a_why);
            Slate::SandboxEnd(a_actor, a_why);
        }
        if (a_s.member) WorldChat::OnDevice(a_s.name, "", 0.0f);
        if (const auto it = g_people.find(a_s.fid); it != g_people.end()) {
            auto& p = it->second;
            const auto now = Clock::now();
            p.freeSince = {};
            p.after = After();
            // 2.8.7: anti-thrash cooldown after posture/animation/obstacle put-aways so NPCs never yo-yo the phone every 1-2s
            if (a_why && a_rest <= 0.0f &&
                (std::strncmp(a_why, "they are leaning", 16) == 0 || std::strcmp(a_why, "they are bent over") == 0 ||
                 std::strcmp(a_why, "something is right in front of them") == 0 || std::strcmp(a_why, "an animation had them") == 0 ||
                 std::strcmp(a_why, "they sat down or got up") == 0)) {
                a_rest = Rand(8.0f, 14.0f);
                a_restWhy = a_why;
            }
            if (a_rest > 0.0f) p.notBefore = now + Secs(a_rest), p.rest = a_restWhy;
        }
        a_s.fid = 0;
    }

    // For the menu (its own thread): who is on theirs, and what keeps the others' away.
    void KeepStatus()
    {
        std::string out;
        for (const auto& s : g_sessions) out += (out.empty() ? "On their device now: " : ", ") + s.name + " (" + Doing(s.step.kind) + (s.scolder && !s.scolded ? ", at court" : "") + ")";
        out += out.empty() ? "Nobody near you is on their device right now." : ".";
        std::string away;
        int more = 0, n = 0;
        const auto now = Clock::now();
        for (const auto& [fid, p] : g_people) {
            if (!p.member || now - p.seen > 2s) continue;
            if (!p.why) continue;
            if (n++ < 12) away += (away.empty() ? "" : "; ") + p.name + ": " + p.why;
            else ++more;
        }
        if (!away.empty()) out += "\nPut away: " + away + (more ? std::format(" (and {} more)", more) : std::string{}) + ".";
        std::scoped_lock lock(g_statusMx);
        g_status = std::move(out);
    }

    // A few times a second: who is near, what is in whose way, and whose device comes out.
    void Look()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || !player->Is3DLoaded()) return;
        const auto now = Clock::now();
        const bool pastime = Flag("wcSandbox", true);
        const bool everyone = Flag("wcSandboxEveryone", false);
        const int cap = Slate::Auto() ? -1 : Num("wcSandboxMax", -1, -1, 50);
        struct Ready
        {
            RE::Actor* actor;
            float dist;
        };
        if (const auto here = Slate::PlaceKey(player); here != g_here) g_here = here, g_filmed.clear();   // somewhere else: another short may be filmed
        std::vector<Ready> ready;
        std::map<std::string, Snap> snaps;
        std::vector<Near> close;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || !a->Is3DLoaded() || a->IsDead() || a->IsChild()) continue;
            const float dist = a->GetPosition().GetDistance(player->GetPosition());
            const auto fid = a->GetFormID();
            auto it = g_people.find(fid);
            if (it == g_people.end()) {
                const auto name = NameOf(a.get());
                if (name.empty()) continue;
                Person p;
                p.hands = Humanoid(a.get());
                p.looked = WallMs();   // until now they were far off, and read along
                for (const auto& f : WorldChat::Recent(24)) p.read = std::max(p.read, f.id);
                p.points = p.member ? Shop::PointsOf(name) : 0;
                p.name = name;
                p.after = After();
                p.upload = now + Secs(kUploadEvery * Rand(0.1f, 1.0f));   // not all of them at once
                p.film = now + Secs(kShortEvery * Rand(0.2f, 1.0f));
                p.shop = now + Secs(kShopEvery * Rand(0.0f, 0.7f));
                it = g_people.emplace(fid, std::move(p)).first;
            }
            auto& p = it->second;
            if (now - p.seen > 5s) p.looked = WallMs();   // back from far off
            p.seen = now;
            p.member = g_wanted.contains(Util::Lower(p.name));
            const bool out = Slate::InSandbox(a.get());
            if (dist < 3000.0f) {   // 2.1.7
                const auto on = out ? std::find_if(g_sessions.begin(), g_sessions.end(), [&](const Session& x) { return x.fid == fid; }) : g_sessions.end();
                close.push_back({ fid, p.name, on != g_sessions.end() ? DoingNow(*on, a.get()) : !Slate::Holds(a.get()) ? std::string{} :
                    Eyes::Busy(a.get()) ? std::string("taking a picture with their resonator") : std::string("busy with their resonator"), a->GetPosition() });
            }
            auto& snap = snaps[Util::Lower(p.name)];
            snap.fid = fid;
            snap.out = out;
            if (out) {
                const auto on = std::find_if(g_sessions.begin(), g_sessions.end(), [&](const Session& x) { return x.fid == fid; });
                if (on != g_sessions.end() && now - on->started > 3s) p.looked = WallMs();
                snap.looked = p.looked;
                p.why = nullptr;
                continue;
            }
            snap.looked = p.looked;
            const char* why = p.hands ? Slate::Blocked(a.get()) : "no hands to hold it";
            snap.away = why != nullptr;
            if (!why && !p.member && !everyone) why = "not one of World chat's people";
            if (!why && Slate::Auto()) why = KeptAway(p, a.get());
            if (!why && now < p.notBefore) why = p.rest ? p.rest : "a break";
            // back from a picture or a post: the device stays out rather than going away and coming up again
            if (!why && p.why && (std::strcmp(p.why, "they are taking a picture") == 0 || std::strcmp(p.why, "their device is out for something else") == 0)) p.after = 0.1f;
            if (why != p.why) {
                if (why) logger::debug("Sandbox: {} keeps it away: {}", p.name, why);
                p.why = why;
            }
            if (why) {
                p.freeSince = {};
                continue;
            }
            if (p.freeSince == Clock::time_point{}) p.freeSince = now;
            if (pastime && now - p.freeSince >= Secs(p.after)) ready.push_back({ a.get(), dist });
        }
        std::erase_if(g_people, [&](const auto& e) { return now - e.second.seen > 10min; });
        {
            std::scoped_lock lock(g_statusMx);
            g_snaps = std::move(snaps);
            g_close = std::move(close);
        }
        std::sort(ready.begin(), ready.end(), [](const Ready& a, const Ready& b) { return a.dist < b.dist; });   // the nearest first, when only so many may
        int count = Slate::SandboxCount();
        for (const auto& r : ready) {
            if (cap >= 0 && count >= cap) break;
            Start(r.actor, g_people[r.actor->GetFormID()]);
            ++count;
        }
    }
}

// ---- talks (2.1.7) --------------------------------------------------------------------------------------------------
namespace
{
    Clock::time_point g_nextTalks{};   // game thread

    // Whom you talk to in Skyrim's own dialogue menu (0: nobody).
    RE::FormID MenuPartner()
    {
        auto* topics = RE::MenuTopicManager::GetSingleton();
        auto speaker = topics && topics->speaker ? topics->speaker.get() : RE::NiPointer<RE::TESObjectREFR>{};
        return speaker ? speaker->GetFormID() : 0;
    }

    void Decide(RE::FormID a_fid);

    // Game thread: the talks that are over; a device put away for one may come out again.
    void TendTalks()
    {
        const auto now = Clock::now();
        const auto menu = MenuPartner();
        std::vector<RE::FormID> over, decide;
        {
            std::scoped_lock lock(g_talkMx);
            std::erase_if(g_talks, [&](const auto& e) { return now - e.second.at > 2min; });
            for (auto it = g_asks.begin(); it != g_asks.end();) {
                auto& [fid, a] = *it;
                if (menu == fid && (a.by == 0x14 || !a.by)) a.last = now;
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid);
                auto* by = a.by ? RE::TESForm::LookupByID<RE::Actor>(a.by) : nullptr;
                const bool gone = !actor || !actor->Is3DLoaded() || (a.by && (!by || by->IsDead() || !by->Is3DLoaded() || by->GetPosition().GetDistance(actor->GetPosition()) > kTalkApart));
                if (gone || now - a.last > kTalkOver || (a.state == Asked::Pending && !Slate::Holds(actor))) {
                    if (a.state == Asked::Away) over.push_back(fid);
                    it = g_asks.erase(it);
                    continue;
                }
                if (a.state == Asked::Pending) {
                    a.last = now;   // (the talk is not over while they make up their mind)
                    if (!a.sent && (a.reply.empty() ? now - a.at > kReplyFor : now - a.replied > kReplyDone)) a.sent = true, a.at = now, decide.push_back(fid);
                    else if (a.sent && now - a.at > kDecideFor) a.state = Asked::Away, a.from = now;
                }
                ++it;
            }
        }
        for (const auto fid : over) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(fid)) logger::debug("Sandbox: {}'s talk is over; the device may come out again", NameOf(actor));
        }
        for (const auto fid : decide) Decide(fid);
    }

    // Any thread: someone near by name (part of one will do), 0 for nobody.
    RE::FormID NearByName(const std::string& a_name, RE::FormID a_not)
    {
        const auto key = Util::Lower(Util::Trim(a_name));
        if (key.empty()) return 0;
        if (key == Util::Lower(Util::PlayerName()) || key == "player" || key == "the player" || key == "you") return 0x14;
        std::scoped_lock lock(g_statusMx);
        for (const auto& c : g_close) {
            if (c.fid != a_not && Util::Lower(c.name) == key) return c.fid;
        }
        for (const auto& c : g_close) {
            if (c.fid != a_not && Util::Lower(c.name).find(key) != std::string::npos) return c.fid;
        }
        return 0;
    }
    // Any thread: those on their device close enough to someone to be spoken to about it.
    std::vector<Near> OnDeviceNear(RE::FormID a_fid)
    {
        std::vector<Near> out;
        std::scoped_lock lock(g_statusMx);
        const auto me = std::find_if(g_close.begin(), g_close.end(), [&](const Near& c) { return c.fid == a_fid; });
        if (me == g_close.end()) return out;
        for (const auto& c : g_close) {
            if (c.fid != a_fid && !c.doing.empty() && c.at.GetDistance(me->at) < kTalkNear) out.push_back(c);
        }
        std::sort(out.begin(), out.end(), [&](const Near& a, const Near& b) { return a.at.GetDistance(me->at) < b.at.GetDistance(me->at); });
        if (out.size() > 4) out.resize(4);
        return out;
    }
    // Any thread: the device they have in hand now, as words ("" for none).
    std::string DoingOf(RE::FormID a_fid)
    {
        std::scoped_lock lock(g_statusMx);
        const auto me = std::find_if(g_close.begin(), g_close.end(), [&](const Near& c) { return c.fid == a_fid; });
        return me == g_close.end() ? std::string{} : me->doing;
    }
    RE::FormID PartnerOf(RE::FormID a_fid)
    {
        std::scoped_lock lock(g_talkMx);
        const auto it = g_talks.find(a_fid);
        return it != g_talks.end() && Clock::now() - it->second.at < kTalkOver ? it->second.with : 0;
    }
    void PutAwayFor(RE::Actor* a_actor, RE::FormID a_by, bool a_own, float a_after)
    {
        const auto now = Clock::now();
        {
            std::scoped_lock lock(g_talkMx);
            Ask a;
            a.by = a_by, a.own = a_own, a.from = now + Secs(a_after), a.last = a.at = now;
            g_asks[a_actor->GetFormID()] = std::move(a);
        }
        auto* by = a_by ? RE::TESForm::LookupByID<RE::Actor>(a_by) : nullptr;
        logger::info("Sandbox: {} {} {}", NameOf(a_actor), a_own ? "puts the device away for" : "was asked to put the device away by",
            !by ? std::string("someone") : by->IsPlayerRef() ? Util::PlayerName() : NameOf(by));
    }
}

namespace
{
    // Any thread: those near a_fid on their device whom they have not asked yet in this talk (or who turned them down).
    std::vector<Near> Askable(RE::FormID a_fid)
    {
        auto out = OnDeviceNear(a_fid);
        std::scoped_lock lock(g_talkMx);
        std::erase_if(out, [&](const Near& c) { const auto it = g_asks.find(c.fid); return it != g_asks.end() && it->second.by == a_fid; });
        return out;
    }
    std::string NameNow(RE::FormID a_fid)   // any thread, someone near
    {
        if (a_fid == 0x14) return Util::PlayerName();
        std::scoped_lock lock(g_statusMx);
        for (const auto& c : g_close) if (c.fid == a_fid) return c.name;
        return {};
    }

    // Game thread: the LLM has decided for someone an NPC asked (or could not: they go along with it).
    void Decided(RE::FormID a_fid, int a_serial, bool a_away, const std::string& a_why)
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_fid);
        RE::FormID by = 0;
        bool answered = false;
        {
            std::scoped_lock lock(g_talkMx);
            const auto it = g_asks.find(a_fid);
            if (it == g_asks.end() || it->second.serial != a_serial || it->second.state != Asked::Pending) return;   // put away or over meanwhile
            auto& a = it->second;
            by = a.by;
            answered = !a.reply.empty();
            a.last = Clock::now();
            if (a_away) a.state = Asked::Away, a.from = Clock::now() + 500ms;
            else a.state = Asked::Refused, a.why = a_why;
        }
        if (!actor) return;
        const auto name = NameOf(actor), asker = NameNow(by).empty() ? std::string("someone") : NameNow(by);
        logger::info("Sandbox: {} {} the device away, asked by {}{}", name, a_away ? "puts" : "refuses to put", asker, a_why.empty() ? std::string{} : " (" + a_why + ")");
        if (a_away) return;   // the event comes as the device goes (NoteStop)
        const auto because = a_why.empty() ? std::string{} : ": " + a_why;
        Activity::Note(name, "refused to put the device away for " + asker + because);
        if (!answered && by && PublicRegisterEvent && SkyNet::Available()) {   // not a word yet: they say it now
            const auto text = std::format("{} asked {} to put their resonator away for their talk. {} refuses and keeps it in hand{}", asker, name, name, because);
            PublicRegisterEvent("direct_narration", text.c_str(), a_fid, by, nullptr, 0);
        } else {
            OcEvents::Note(a_fid, "refused", std::format("{} was asked by {} to put their resonator away and refused{}", name, asker, because), by);
        }
    }

    // Game thread: asks the LLM whether they do what an NPC asked of them.
    void Decide(RE::FormID a_fid)
    {
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_fid);
        Ask ask;
        {
            std::scoped_lock lock(g_talkMx);
            const auto it = g_asks.find(a_fid);
            if (it == g_asks.end()) return;
            ask = it->second;
        }
        std::string said;
        {
            std::scoped_lock lock(g_talkMx);
            if (const auto it = g_talks.find(ask.by); it != g_talks.end() && it->second.with == a_fid) said = it->second.said;
        }
        const auto serial = ask.serial;
        if (!actor || !SkyNet::Available() || !PublicSendCustomPromptToLLM) return Decided(a_fid, serial, true, {});
        auto* by = RE::TESForm::LookupByID<RE::Actor>(ask.by);
        const auto name = NameOf(actor), asker = by ? NameOf(by) : NameNow(ask.by);
        const auto tie = Familiarity::Get(name, asker);
        auto* loc = actor->GetCurrentLocation();
        auto* player = RE::PlayerCharacter::GetSingleton();
        const json ctx = { { "npc_name", name }, { "npc_uuid", PublicFormIDToUUID ? PublicFormIDToUUID(a_fid) : 0 }, { "asker", asker },
            { "asker_uuid", PublicFormIDToUUID ? PublicFormIDToUUID(ask.by) : 0 }, { "tie", tie.how }, { "said", said }, { "reply", ask.reply },
            { "doing", DoingOf(a_fid) }, { "place", loc && loc->GetName() ? Util::GameText(loc->GetName()) : std::string{} }, { "time", Eyes::When() },
            { "player_name", Util::PlayerName() }, { "player_near", player && player->GetPosition().GetDistance(actor->GetPosition()) < 1000.0f } };
        logger::debug("Sandbox: asking whether {} puts the device away for {}", name, asker);
        const bool queued = PublicSendCustomPromptToLLM("oculory_put_away", SnLink::Row().c_str(), Util::Dump(ctx).c_str(), [a_fid, serial](const char* a_response, int a_success) {
            bool away = true;
            std::string why;
            if (a_success && a_response) {
                const std::string text = a_response;
                const auto open = text.find('{'), close = text.rfind('}');
                if (open != std::string::npos && close != std::string::npos && close > open) {
                    try {
                        const auto j = json::parse(text.substr(open, close - open + 1));
                        if (const auto it = j.find("puts_away"); it != j.end() && it->is_boolean()) away = it->get<bool>();
                        why = Util::Trim(Util::JStr(j, "why")).substr(0, 200);
                    } catch (...) {}
                }
            }
            Util::RunOnGameThread([a_fid, serial, away, why]() { Util::Safely("Put away: the answer", [&] { Decided(a_fid, serial, away, why); }); });
        });
        if (!queued) Decided(a_fid, serial, true, {});
    }
}

namespace Sandbox
{
    void Spoke(RE::FormID a_speaker, RE::FormID a_listener, const std::string& a_text)
    {
        if (!a_speaker || a_speaker == a_listener) return;
        const auto now = Clock::now();
        std::scoped_lock lock(g_talkMx);
        if (a_listener) {
            g_talks[a_speaker] = { a_listener, now, a_text };
            auto& other = g_talks[a_listener];
            if (other.with != a_speaker) other.said.clear();
            other.with = a_speaker, other.at = now;
        }
        for (auto& [fid, a] : g_asks) {
            // (your own line often names nobody: it keeps every talk of yours going)
            if ((fid == a_speaker && (!a_listener || !a.by || a.by == a_listener)) || (a.by == a_speaker && (!a_listener || a_listener == fid))) a.last = now;
            if (a.state == Asked::Pending && fid == a_speaker && a.reply.empty() && (!a_listener || a_listener == a.by) && now - a.at > 500ms) a.reply = a_text, a.replied = now;
        }
    }

    bool InTalk(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        if (MenuPartner() == a_actor->GetFormID()) return true;
        std::scoped_lock lock(g_talkMx);
        const auto it = g_talks.find(a_actor->GetFormID());
        return it != g_talks.end() && Clock::now() - it->second.at < kTalkNow;
    }

    bool AskedAway(RE::Actor* a_actor)
    {
        if (!a_actor) return false;
        std::scoped_lock lock(g_talkMx);
        const auto it = g_asks.find(a_actor->GetFormID());
        return it != g_asks.end() && it->second.state == Asked::Away && Clock::now() >= it->second.from;
    }

    void RegisterTalk()
    {
        if (!PublicRegisterDecoratorArgs || !PublicUUIDToFormID) return;
        const auto fidOf = [](const char* a_args) -> RE::FormID {
            const auto args = json::parse(a_args ? a_args : "[]");
            return args.empty() || !args[0].is_number() ? 0 : PublicUUIDToFormID(args[0].get<std::uint64_t>());
        };
        // {{ oculory_device(npc.UUID) }}: { doing, away_for, own, others: [ { name, doing } ] }, "" when there is nothing to say
        const bool device = PublicRegisterDecoratorArgs("oculory_device",
            "Oculory: what this character is doing on their resonator right now, and who near them is on theirs",
            [fidOf](const char* a_args) -> std::string {
                try {
                    const auto fid = fidOf(a_args);
                    if (!fid || fid == 0x14) return {};
                    json out = { { "doing", DoingOf(fid) }, { "away_for", "" }, { "own", false }, { "asked_by", "" }, { "refused", "" }, { "why", "" }, { "can_ask", Flag("wcTalkAway", true) }, { "can_tell", Flag("wcTalkAway", true) }, { "others", json::array() } };
                    std::optional<Ask> ask;
                    std::map<RE::FormID, std::string> turned;   // those who turned this one down
                    {
                        std::scoped_lock lock(g_talkMx);
                        if (const auto it = g_asks.find(fid); it != g_asks.end()) ask = it->second;
                        for (const auto& [f, a] : g_asks) if (a.by == fid && a.state == Asked::Refused) turned[f] = a.why;
                    }
                    if (ask) {
                        auto name = NameNow(ask->by);
                        if (name.empty()) name = "someone";
                        switch (ask->state) {
                        case Asked::Away: out["away_for"] = name, out["own"] = ask->own, out["doing"] = ""; break;
                        case Asked::Pending: out["asked_by"] = name; break;
                        case Asked::Refused: out["refused"] = name, out["why"] = ask->why; break;
                        }
                    }
                    const bool away = ask && ask->state == Asked::Away;
                    if (Askable(fid).empty()) out["can_tell"] = false;
                    for (const auto& c : OnDeviceNear(fid)) out["others"].push_back({ { "name", c.name }, { "doing", c.doing }, { "refused", turned.contains(c.fid) }, { "why", turned.contains(c.fid) ? turned[c.fid] : std::string{} } });
                    const auto shownTo = ShowPhone::ShowingTo(fid);
                    const auto showable = ShowPhone::CatalogFor(fid);
                    const bool canShow = Flag("wcShowPhone", true);
                    out["showing_to_you"] = shownTo;
                    out["showable"] = showable;
                    out["can_show"] = canShow;
                    if (out["doing"].get<std::string>().empty() && !away && out["others"].empty() && shownTo.is_null() && (!canShow || showable.empty())) return {};
                    return Util::Dump(out);
                } catch (...) {
                    return {};
                }
            });
        // the people AskToPutResonatorAway can be about: {{ oculory_on_device(npc.UUID) }}
        const bool choices = PublicRegisterDecoratorArgs("oculory_on_device", "Oculory: the people near this character who are on their resonator, as choices",
            [fidOf](const char* a_args) -> std::string {
                json out = json::array();
                try {
                    for (const auto& c : Askable(fidOf(a_args))) out.push_back({ { "value", c.name }, { "label", c.name + ", " + c.doing } });
                } catch (...) {}
                return Util::Dump(out);
            });
        bool put = false, ask = false;
        if (PublicRegisterNativeActionHandler && PublicGetVersion && PublicGetVersion() >= 22) {
            const auto run = [](std::uint64_t a_uuid, const char* a_params, const char* a_what, auto a_do) {
                const auto fid = PublicUUIDToFormID(a_uuid);
                auto* actor = fid ? RE::TESForm::LookupByID<RE::Actor>(fid) : nullptr;
                if (!actor || actor->IsPlayerRef() || !Flag("wcTalkAway", true)) return false;
                json p;
                try { p = json::parse(a_params ? a_params : "{}"); } catch (...) { return false; }
                bool ok = false;
                Util::Safely(a_what, [&] { ok = a_do(actor, p); });
                return ok;
            };
            const auto word = [](const json& a_p, const char* a_key) {
                const auto it = a_p.find(a_key);
                return it != a_p.end() && it->is_string() ? Util::Trim(it->template get<std::string>()) : std::string{};
            };
            put = PublicRegisterNativeActionHandler("Oculory.PutResonatorAway",
                [](std::uint64_t a_uuid) { const auto fid = PublicUUIDToFormID(a_uuid); return fid && fid != 0x14 && Flag("wcTalkAway", true) && !DoingOf(fid).empty(); },
                [run, word](std::uint64_t a_uuid, const char* a_params) {
                    return run(a_uuid, a_params, "The PutResonatorAway action", [&](RE::Actor* a_actor, const json& a_p) {
                        if (!Slate::Holds(a_actor)) return false;
                        const auto fid = a_actor->GetFormID();
                        const auto said = word(a_p, "asked_by"), low = Util::Lower(said);
                        const bool own = said.empty() || low == "none" || low == "nobody" || low == "no one" || low == "myself" || low == Util::Lower(NameOf(a_actor));
                        auto by = own ? RE::FormID{ 0 } : NearByName(said, fid);
                        if (!by) by = PartnerOf(fid);
                        PutAwayFor(a_actor, by, own, Rand(0.6f, 1.6f));
                        return true;
                    });
                });
            ask = PublicRegisterNativeActionHandler("Oculory.AskToPutResonatorAway",
                [](std::uint64_t a_uuid) { const auto fid = PublicUUIDToFormID(a_uuid); return fid && fid != 0x14 && Flag("wcTalkAway", true) && !Askable(fid).empty(); },
                [run, word](std::uint64_t a_uuid, const char* a_params) {
                    return run(a_uuid, a_params, "The AskToPutResonatorAway action", [&](RE::Actor* a_actor, const json& a_p) {
                        const auto fid = a_actor->GetFormID();
                        const auto on = Askable(fid);
                        auto whom = NearByName(word(a_p, "who"), fid);
                        if (!whom) whom = PartnerOf(fid);
                        const auto it = std::find_if(on.begin(), on.end(), [&](const Near& c) { return c.fid == whom; });
                        const auto target = it != on.end() ? it->fid : on.size() == 1 && !whom ? on.front().fid : 0;
                        auto* them = target ? RE::TESForm::LookupByID<RE::Actor>(target) : nullptr;
                        if (!them || !Slate::Holds(them)) return false;
                        {   // whether they do is theirs to say: their own answer, then the LLM (Decide)
                            static int s_serial = 0;
                            std::scoped_lock lock(g_talkMx);
                            Ask a;
                            a.state = Asked::Pending, a.serial = ++s_serial, a.by = fid, a.at = a.last = Clock::now();
                            g_asks[target] = std::move(a);
                        }
                        logger::info("Sandbox: {} asks {} to put the device away", NameOf(a_actor), NameOf(them));
                        Activity::Note(NameOf(a_actor), "asked " + NameOf(them) + " to put the device away");
                        return true;
                    });
                });
        }
        logger::info("Sandbox: talks: device decorator {}, choices {}, PutResonatorAway {}, AskToPutResonatorAway {}", device ? "ready" : "refused", choices ? "ready" : "refused",
            put ? "handled" : "not handled", ask ? "handled" : "not handled");
    }

    void Tick(const std::unordered_set<std::string>& a_wanted)
    {
        if (!Flag("wcSandbox", true) && !Slate::Physical()) {
            if (!g_people.empty()) Revert();
            return;
        }
        g_wanted = a_wanted;
    }

    void Frame()
    {
        const auto now = Clock::now();
        if (now >= g_nextTalks) g_nextTalks = now + 250ms, TendTalks();   // 2.1.7
        if (g_wanted.empty() && g_sessions.empty()) return;
        const bool on = (Flag("wcSandbox", true) || Slate::Physical()) && !Util::GameHalted();
        const bool check = now >= g_nextCheck;   // what is in their way: ten times a second
        if (check) g_nextCheck = now + 100ms;
        for (auto& s : g_sessions) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid);
            if (!actor || !Slate::InSandbox(actor)) {   // gone, unloaded, or the device went to a picture
                Finish(s, actor, nullptr);
                continue;
            }
            if (check) {
                bool soft = false;
                const char* why = Slate::Blocked(actor, &soft);
                if (!why) s.softSince = {};
                else if (soft) {
                    if (s.softSince == Clock::time_point{}) s.softSince = now;
                    // (2.6.0: a flagon or a torch in their hands: away at once, not both in one hand meanwhile)
                    const bool postureWhy = std::strncmp(why, "they are leaning", 16) == 0 ||
                                            std::strcmp(why, "they are lying down") == 0 ||
                                            std::strcmp(why, "they are bent over") == 0 ||
                                            std::strcmp(why, "something is right in front of them") == 0;
                    const auto waitFor = std::strcmp(why, "an animation had them") == 0 ? kAnimationFor : postureWhy ? kPostureFor : kSoftFor;
                    if (std::strcmp(why, "their hands are full") != 0 && now - s.softSince < waitFor) why = nullptr;
                }
                if (why) {
                    Finish(s, actor, why);
                    continue;
                }
            }
            // court
            // (2.1.6, wcAuto: when the scolder sees them at it, and not while busy telling another off)
            if (s.scolder && !s.scolded && now >= s.scoldAt && (!Slate::Auto() || (now >= g_scoldFree && Watches(s.scolder, actor)))) Scold(s, actor);
            if (s.smack && now >= s.smackAt) Smack(s, actor);
            if (s.pushAt != Clock::time_point{} && now >= s.pushAt) {
                TellStop(s, actor, "knocked down");
                Push(s, actor);
                Finish(s, actor, nullptr, Slate::Auto() ? 0.0f : Rand(60.0f, 180.0f), "told off at court");
                continue;
            }
            if (s.putAwayAt != Clock::time_point{} && now >= s.putAwayAt && !Slate::Writing(actor)) {
                Finish(s, actor, "told off at court", Slate::Auto() ? 0.0f : Rand(60.0f, 180.0f), "told off at court");
                continue;
            }
            // what they do on it, one thing after another
            if (Slate::Writing(actor)) {   // 2.8.7: active typing resets post-activity linger window
                s.lingerUntil = std::max(s.lingerUntil, now + Secs(Slate::LingerSeconds()));
                continue;
            }
            if (now < s.stepEnd) continue;
            EndStep(s, actor);
            const auto it = g_people.find(s.fid);
            if (it == g_people.end()) {
                Finish(s, actor, "done");
                continue;
            }
            if (s.once) {
                // 2.8.7: keep browsing/reading naturally for wcLingerSeconds after finishing a task (resets on any new stimulus)
                if (now < s.lingerUntil) {
                    const float rem = std::max(3.0f, std::chrono::duration<float>(s.lingerUntil - now).count());
                    s.step = { Kind::World, rem };
                    BeginStep(s, actor);
                    continue;
                }
                Finish(s, actor, "done");
                continue;
            }
            const int share = Slate::Auto() ? 100 : Num("wcSandboxShare", 100, 10, 100);
            if (share < 100 && now >= s.lingerUntil && Chance(35)) {   // breaks, only once idle linger has elapsed
                const float spent = std::chrono::duration<float>(now - s.started).count();
                Finish(s, actor, "a break", std::max(10.0f, spent * static_cast<float>(100 - share) / static_cast<float>(share)), "a break");
                continue;
            }
            const std::uint32_t prevRead = it->second.read;
            s.step = Next(it->second, s.step.kind, actor);
            if (it->second.read > prevRead || s.step.kind == Kind::Flare || s.step.kind == Kind::Chat) {
                s.lingerUntil = std::max(s.lingerUntil, now + Secs(Slate::LingerSeconds()));
            }
            if ((s.step.kind == Kind::Short || s.step.kind == Kind::Upload) && Scenes::In(actor)) {   // 2.6.1: no walking off to pose: a scene's selfie, or they scroll on
                std::string why;
                if (s.step.kind == Kind::Upload && Scenes::SelfieNow(actor, &why)) {
                    it->second.upload = now + Secs(Rand(180.0f, 420.0f));
                    continue;   // (the device is the selfie's now: this session ends by itself)
                }
                s.step = { Kind::World, Rand(15.0f, 40.0f) };
            }
            if (s.step.kind == Kind::Short) {   // 2.1.0: a SkyTube short where they stand
                const auto name = s.name;
                Finish(s, actor, "to film a short");
                if (!Shorts::Film(actor)) Activity::Note(name, "wanted to film a short, but could not here (Oculory Sandbox)");
                continue;
            }
            if (s.step.kind == Kind::Upload) {   // a selfie session where they stand; its best goes to World chat
                std::string why;
                const int count = std::uniform_int_distribution<int>(1, 2)(g_rng);
                if (Selfies::TakeFor(actor, count, g_wanted, &why)) {
                    Activity::Note(s.name, "goes to take a selfie to upload (Oculory Sandbox)");
                    Finish(s, actor, "to take a selfie to upload");
                    continue;
                }
                // not here, not now: they go on scrolling, and try again in a few minutes
                Activity::Note(s.name, std::format("wanted to upload a selfie, but could not take one here: {} (Oculory Sandbox)", why));
                it->second.upload = now + Secs(Rand(120.0f, 300.0f));
                s.step = { Kind::World, Rand(15.0f, 40.0f) };
            }
            BeginStep(s, actor);
        }
        std::erase_if(g_sessions, [](const Session& s) { return s.fid == 0; });
        if (on && now >= g_nextLook) {
            g_nextLook = now + 300ms;
            Look();
            KeepStatus();
        }
    }

    void Revert()
    {
        for (auto& s : g_sessions) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid);
            if (actor && Slate::InSandbox(actor)) Slate::SandboxEnd(actor, "the sandbox was switched off");
            if (s.member) WorldChat::OnDevice(s.name, "", 0.0f);
        }
        g_sessions.clear();
        g_people.clear();
        g_wanted.clear();
        std::scoped_lock lock(g_statusMx);
        g_snaps.clear();
        g_close.clear();
        g_status.clear();
    }

    void Clear()
    {
        {
            std::scoped_lock lock(g_talkMx);
            g_talks.clear();
            g_asks.clear();
        }
        g_sessions.clear();
        g_people.clear();
        g_courtRest.clear();
        g_wanted.clear();
        std::scoped_lock lock(g_statusMx);
        g_snaps.clear();
        g_close.clear();
        g_status.clear();
    }

    // ---- nothing unseen (wcPhysical) --------------------------------------------------------------------------------
    RE::Actor* Loaded(const std::string& a_name)
    {
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!lists || a_name.empty()) return nullptr;
        const auto key = Util::Lower(a_name);
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || !a->Is3DLoaded()) continue;
            if (Util::Lower(NameOf(a.get())) == key) return a.get();
        }
        return nullptr;
    }

    Use Reach(const std::string& a_name)
    {
        if (!Slate::Physical()) return Use::Far;
        auto* actor = Loaded(a_name);
        if (!actor) return Use::Far;
        if (Util::GameHalted()) return Use::Wait;
        const auto fid = actor->GetFormID();
        if (Slate::InSandbox(actor)) {
            const auto it = std::find_if(g_sessions.begin(), g_sessions.end(), [&](const Session& s) { return s.fid == fid; });
            const bool settled = it != g_sessions.end() && Clock::now() - it->started > 1500ms;   // up, unlocked, the channel open
            return settled && !Slate::Writing(actor) ? Use::Ready : Use::Wait;
        }
        const auto it = g_people.find(fid);
        if (it == g_people.end() || !it->second.hands || Slate::Blocked(actor)) return Use::Wait;
        Start(actor, it->second, !Flag("wcSandbox", true) || (!it->second.member && !Flag("wcSandboxEveryone", false)));
        return Use::Wait;
    }

    bool HasOut(const std::string& a_name)
    {
        if (!Slate::Physical()) return true;
        auto* actor = Loaded(a_name);
        return !actor || Slate::InSandbox(actor);
    }

    const char* Away(const std::string& a_name)
    {
        if (!Slate::Physical()) return nullptr;
        std::scoped_lock lock(g_statusMx);
        const auto it = g_snaps.find(Util::Lower(a_name));
        return it != g_snaps.end() && it->second.away ? "away from their resonator" : nullptr;
    }

    std::optional<std::int64_t> SeenUntil(const std::string& a_name)
    {
        if (!Slate::Physical()) return std::nullopt;
        std::scoped_lock lock(g_statusMx);
        const auto it = g_snaps.find(Util::Lower(a_name));
        if (it == g_snaps.end() || it->second.out) return std::nullopt;
        return it->second.looked;
    }

    // ---- why they stopped (2.1.7) -----------------------------------------------------------------------------------
    // A name in a sentence: a person's own, "a bandit" for anyone who is one of many.
    std::string Called(RE::Actor* a_actor)
    {
        if (!a_actor) return {};
        if (a_actor->IsPlayerRef()) return Util::PlayerName();
        const auto name = NameOf(a_actor);
        auto* base = a_actor->GetActorBase();
        if (name.empty() || !base || base->IsUnique()) return name;
        const auto low = Util::Lower(name);
        return (std::string("aeiou").find(low.front()) != std::string::npos ? "an " : "a ") + low;
    }
    // Whom they are fighting: their own target, else whoever has them for one.
    RE::Actor* FoeOf(RE::Actor* a_actor)
    {
        if (!a_actor) return nullptr;
        if (auto t = a_actor->GetActorRuntimeData().currentCombatTarget.get()) return t.get();
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& h : lists->highActorHandles) {
                auto a = h.get();
                if (!a || a.get() == a_actor || !a->IsInCombat()) continue;
                if (auto t = a->GetActorRuntimeData().currentCombatTarget.get(); t && t.get() == a_actor) return a.get();
            }
        }
        return nullptr;
    }

    void NoteStop(RE::Actor* a_actor, const std::string& a_doing, const char* a_why, RE::Actor* a_by, RE::Actor* a_other)
    {
        if (!a_actor || !a_why || a_actor->IsDead() || !a_actor->Is3DLoaded()) return;
        const std::string_view why = a_why;
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto name = NameOf(a_actor), you = Util::PlayerName();
        if (name.empty()) return;
        bool own = false;        // their choice, not something that happened to them
        std::string reason;
        RE::Actor* with = why == "told off" || why == "knocked down" || why == "saw it" ? a_by : nullptr;   // (a court session has its scolder from the start)
        const auto fight = [&](RE::Actor* a_whose) {
            with = FoeOf(a_whose);
            const auto foe = with == a_actor ? std::string{} : Called(with);
            return foe.empty() ? std::string{} : " with " + foe;
        };
        if (why == "they are in a fight" || why == "in a fight") reason = "a fight broke out" + fight(a_actor);
        else if (why == "you are in a fight") {
            reason = you + " got into a fight" + fight(player);
            if (!with) with = player;
        } else if (why == "they are hostile to you") reason = "they turned on " + you, with = player;
        else if (why == "asked to put it away") {
            {
                std::scoped_lock lock(g_talkMx);
                if (const auto it = g_asks.find(a_actor->GetFormID()); it != g_asks.end()) {
                    own = it->second.own;
                    with = it->second.by ? RE::TESForm::LookupByID<RE::Actor>(it->second.by) : nullptr;
                }
            }
            const auto who = with ? Called(with) : std::string("someone");
            reason = own ? "to give " + who + " their full attention" : who + " asked them to put it away for their talk";
        } else if (why == "told off") reason = (a_by ? Called(a_by) : std::string("someone")) + " told them off for being on it at court";
        else if (why == "knocked down") reason = (a_by ? Called(a_by) : std::string("someone")) + " knocked them to the floor for being on it at court";
        else if (why == "unconscious" || why == "down and bleeding out" || why == "they are bleeding out") reason = "they went down" + (FoeOf(a_actor) ? " in a fight" + fight(a_actor) : std::string{});
        else if (why == "paralysed" || why == "held captive" || why == "in a kill move") reason = why == "paralysed" ? "they were paralysed" : why == "held captive" ? "they were taken captive" : "they were in a fight for their life", with = FoeOf(a_actor);
        else if (why == "something alarmed them") {
            using P = RE::PACKAGE_PROCEDURE_TYPE;
            const auto* pkg = a_actor->GetCurrentPackage();
            switch (pkg ? pkg->procedureType.get() : P::kAlarm) {
            case P::kObserveCombat: reason = "a fight broke out nearby"; break;
            case P::kFlee:
            case P::kFleeNotCombat: reason = "they had to run for it"; break;
            case P::kTrespass: reason = "someone was where they should not be"; break;
            case P::kStealWarning: reason = "they caught someone eyeing what is not theirs"; break;
            case P::kPickPocketWarning: reason = "they caught someone at their pockets"; break;
            case P::kReactToDestroyedObject: reason = "something near them broke"; break;
            default: reason = "something alarmed them"; break;
            }
        }
        // their own choice
        else if (why == "asleep" || why == "they went to sleep" || why == "they are going to bed") own = true, reason = "to get some sleep";
        else if (why == "they are working") {
            own = true;
            auto furniture = a_actor->GetOccupiedFurniture().get();
            auto* base = furniture ? furniture->GetBaseObject() : nullptr;
            const char* at = base ? base->GetName() : nullptr;
            reason = at && *at ? "to work at the " + Util::Lower(Util::GameText(at)) : std::string("to get on with their work");
        } else if (why == "they got on a horse" || why == "they are at a horse") own = true, reason = "to ride";
        else if (why == "they are swimming") own = true, reason = "to swim";
        else if (why == "they are sneaking") own = true, reason = player && player->IsSneaking() ? "to sneak along with " + you : std::string("to move unseen");
        else if (why == "they drew a weapon") {
            if (auto* foe = FoeOf(a_actor)) with = foe, reason = Called(foe) + " was about to attack";
            else {
                own = true;
                auto* held = a_actor->GetEquippedObject(false);
                const char* what = held ? held->GetName() : nullptr;
                reason = what && *what ? "to have their " + Util::GameText(what) + " in hand" : std::string("to have a weapon in hand");
            }
        } else if (why == "they are in a scene" || why == "busy with someone") {
            own = true;
            const auto others = Scenes::With(a_actor);
            with = others.empty() ? nullptr : RE::TESForm::LookupByID<RE::Actor>(others.front());
            reason = with ? "to be with " + Called(with) : std::string("to be with someone");
        } else if (why == "you walked off") own = true, reason = "to follow " + you, with = player;
        else if (why == "they sprinted") own = true, reason = a_actor->IsPlayerTeammate() ? "to catch up with " + you : std::string("to run");
        else if (why == "they are feeding") own = true, reason = "to feed";
        else if (why == "saw it") {
            own = true;
            reason = "after seeing " + (a_by ? Called(a_by) : std::string("someone")) + " tell " + (a_other ? Called(a_other) : std::string("another")) + " off for being on theirs";
        } else if (why == "they sat down or got up" || why == "an animation had them" || why == "their hands are busy") own = true, reason = "to have both hands free";
        else if (why == "a break") own = true, reason = "for a break from it";
        else if (why == "done") own = true, reason = "as they were done with it";
        else return;   // a picture or a short (the device stays out), switched off, gone

        // the same again a moment later (a fight that flares up twice) is not news
        static std::map<RE::FormID, std::pair<std::string, Clock::time_point>> s_last;
        const auto now = Clock::now();
        auto& last = s_last[a_actor->GetFormID()];
        if (last.first == why && now - last.second < 2min) return;
        last = { std::string(why), now };
        const auto text = own ? std::format("{} was {} and decided to put it away {}", name, a_doing, reason) :
                                std::format("{} was interrupted while {}: {}", name, a_doing, reason);
        Activity::Note(name, own ? "decided to put the device away " + reason : "was interrupted: " + reason);
        const auto smart = Config::Get("snSmart");   // 2.6.5: put away for its own sake is no event, only for a reason somebody can talk about
        const bool dull = why == "they sat down or got up" || why == "an animation had them" || why == "their hands are busy" || why == "a break" || why == "done";
        if (dull && (!smart.is_boolean() || smart.get<bool>())) return;
        OcEvents::Note(a_actor->GetFormID(), own ? "putaway" : "interrupted", text, with && with != a_actor ? with->GetFormID() : 0);
    }

    void Touch(const std::string& a_name)
    {
        if (a_name.empty()) return;
        const auto key = Util::Lower(a_name);
        const auto now = Clock::now();
        const float linger = Slate::LingerSeconds();
        if (linger <= 0.0f) return;
        for (auto& s : g_sessions) {
            if (Util::Lower(s.name) == key) {
                s.lingerUntil = std::max(s.lingerUntil, now + Secs(linger));
            }
        }
    }

    std::vector<RE::FormID> Lookers()
    {
        std::vector<RE::FormID> out;
        std::scoped_lock lock(g_statusMx);
        for (const auto& [name, s] : g_snaps) {
            if (s.out) out.push_back(s.fid);
        }
        return out;
    }

    std::string Status()
    {
        if (!Flag("wcSandbox", true) && !Slate::Physical()) return "Off.";
        if (Flag("wcSlate", true) == false) return "Off: the device itself is switched off (The device).";
        if (const auto v = Config::Get("wcArmHold"); v.is_string() && Util::Lower(v.get<std::string>()) == "off") return "Off: \"On the move\" is Off (The device), and it needs the arm alone.";
        std::scoped_lock lock(g_statusMx);
        return g_status.empty() ? std::string("Nobody near you yet.") : g_status;
    }
}
