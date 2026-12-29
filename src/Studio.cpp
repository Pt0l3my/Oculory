// The avatar studio (2.0.0): portraits of the network's people who have never been near the player, so World chat
// and Oculory show a face for everyone.
//
// Phantasm can only draw an actor whose 3D is loaded, so the studio places a temporary copy of the NPC's base far
// below the player (out of sight, and out of SkyrimNet's hearing), with its AI off and a blank name (so no name-based
// search of Oculory's or anyone's finds it), waits for its 3D, takes the Portrait and deletes the copy. The copy loads
// the NPC's own FaceGen, so the face is theirs; it wears their default outfit, so a studio portrait is retaken from
// the real NPC the next time they are near (Pictures). Leveled NPCs are skipped (a copy would roll another face), the
// gods have drawn sigils, and a creature that cannot be drawn shows its drawn emblem.
//
// No copy of an NPC whose base carries Papyrus scripts is made (2.0.0, after a test): a copy runs its base's scripts
// like the real NPC, and Durnehviir's taught the player a word of Soul Tear and moved his quest on when a copy of him
// loaded in Tamriel. 2.0.3: the base's scripts are read from its winning plugin record (Records, on a worker thread,
// once a session), and from its template's when the base takes its scripts from one. 2.0.1 and 2.0.2 read the scripts
// bound to a real NPC's reference instead, which also counted the reference's own scripts (WIDeadBodyCleanupScript,
// quest scripts on one placed NPC) and bare "Actor" or "ObjectReference" bindings (some Papyrus code holds the
// reference), none of which a copy runs: three people in four were refused for them. A base whose record cannot be
// read is not copied, and neither is a dragon or any creature with a drawn emblem. (2.0.1 placed a copy to read its
// scripts and deleted it in the same frame; the game still had work queued for the new actor and crashed on it a
// second later.) A few vanilla scripts that only act after the actor's death or through a dialogue choice are let
// through (HarmlessScript). Those not copied keep their emblem or monogram until they are near the player and have a
// real portrait taken.
//
// SkyrimNet watches every actor that appears, copies too: each copy got an entity and a row in its database (named
// " " once the copy is renamed; its events were dropped as too far away). Its actor filter does not stop that: it
// decides who may speak or get a diary, after the entity exists. 2.0.5, from a 103-portrait scan: the copy shield
// keeps every event about copies from SkyrimNet (10,329 of them), but the rows still come: SkyrimNet's nearby-actor
// scan runs on the main thread about every 0.75 s and adds each actor it finds as an entity with a UUID row, with
// its AI and events switched off and the blacklist faction on the copy. No event is involved, so no sink stops it.
// The only actor it skipped was one with no name at all; a copy cannot have none (an empty display name falls back
// to the NPC's own name), so each copy leaves one row: Name ' ', BioTemplate '__<id>'. 2.1.5: the base's own name is
// empty while a copy of it is out, so the copy has none either and the scan leaves it out (Blank; stNoRows). 2.0.2: while copies are out (a scan, or the
// background's one now and then, which is therefore off by default), SkyrimNet is switched off: its master switch (Game general.globalAIEnabled, the setting its
// toggle hotkey flips: "all AI systems are disabled regardless of their individual settings") and its event
// processing (Events global.enabled, the "SkyrimNet Enabled" switch of its own config menu). Both are read first with
// SkyrimNetApi.GetConfigBool and set with PatchConfig, so only what was on is turned off, quietly (the hotkey's own
// function posts "SkyrimNet Disabled" each time), and put back once the last copy is deleted. What was turned off is
// written to Oculory's settings first (stSkyrimNetPaused), so a crash or a load in the middle puts it back after the
// next load. Setting: stPauseSkyrimNet.
//
// A copy is never deleted in the frame it was placed or let go: it is disabled at once and deleted a few seconds
// later (Bury). Nothing is placed until the game has settled after a load (Ready: the loading screen gone for a while,
// no message box, the player's 3D loaded, no fight, no dialogue). Each copy is logged before it is placed, with its
// base, its plugins and who asked for it, then when it is disabled and deleted.
//
// - The scanner: after a save loads, a sleep or a fast travel (a loading or sleep screen closing), if more than
//   stAskOver (10) people can be taken and the player is not fighting, a window in the chatbox asks; Yes takes them
//   all at once (three copies at a time) in a window that has the input (controls off, the camera still) and shows
//   each name and portrait as it comes, then the results. The game is not paused: a copy's 3D finishes loading in the
//   world's update. A fight stops it. The SKSE menu starts it too (Pictures > Portraits).
// - In the background, otherwise, one every 90 seconds at a quiet moment (stBackground).
// - Oculory_avatars.txt (beside the SKSE logs): one row per person, where their portrait came from and the last
//   attempt's result with Phantasm's reason, written after each scan and from the menu.

#include "Oculory.h"
#include "Records.h"

#include <set>

namespace Studio
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;

        struct Target
        {
            std::string name, role, group;
            RE::FormID base = 0;
        };
        struct Slot
        {
            Target t;
            RE::ObjectRefHandle copy;
            RE::FormID copyId = 0;
            Clock::time_point placed{}, loaded{}, asked{};
            RE::FormID blank = 0;   // 2.1.5: its base's name made blank while the copy is out (Blank)
            std::string scripts;    // 2.6.1: its base's, and the makings the shield had caught before its own
            int inits = 0;
            int phase = 0;        // 0 to place, 1 waiting for its 3D, 2 shot asked, 3 answered
            int tries = 0;        // shots asked (a classic-pose answer is asked again)
            bool ok = false;
            std::string why;
        };
        struct Row
        {
            std::string name, state, why, avatar;   // state: ok, skip, fail
            int ms = 0;
        };
        enum class Mode { Off, Background, Scanner };

        std::mutex g_mx;   // the slots' answers (from Phantasm's worker threads) and the rows
        Mode g_mode = Mode::Off;
        std::deque<Target> g_queue;
        std::vector<std::shared_ptr<Slot>> g_slots;
        std::vector<Row> g_rows;                       // this scan's, newest last
        std::map<std::string, Row> g_last;             // lower-case name -> the last result this session (the report)
        std::unordered_set<RE::FormID> g_copies;
        int g_total = 0, g_okN = 0, g_skipN = 0, g_failN = 0;
        std::string g_stopWhy;
        Clock::time_point g_nextBackground{}, g_lastAsk{}, g_askAt{}, g_progressAt{}, g_scanStart{};
        bool g_asked = false;                          // the ask window is up
        bool g_shown = false;                          // the scanner window is up
        bool g_finished = false;                       // the results are up
        // 2.0.0: the window wanted on screen ("ask", "run", "done"): it opens the box as soon as the box can take the
        // input (a message box or another mod's menu at the moment stops it; it is tried again each second), and only
        // then counts as shown. Before, a refused open left the ask "up" where nobody saw it, and the menu's scan never
        // showed its window.
        std::string g_want;
        Clock::time_point g_wantSince{};
        std::atomic<bool> g_loop{ false };
        // 2.0.3: each network base's scripts, read from its winning plugin record once a session (Records; g_mx)
        struct BaseScripts
        {
            bool known = false;
            std::string scripts;   // those a copy would run ("" none)
            std::string why;       // why they are not known
        };
        std::unordered_map<RE::FormID, BaseScripts> g_baseScripts;
        std::atomic<bool> g_basesRead{ false };   // read and stored
        bool g_basesAsked = false;                // the read was started (game thread)
        // 2.0.2: copies being let go, disabled at once and deleted a few seconds later (game thread).
        struct Grave
        {
            RE::ObjectRefHandle copy;
            RE::FormID id = 0;
            std::string name;
            Clock::time_point placed{}, disabled{};
            RE::FormID blank = 0;   // 2.1.5: the base whose name is blank while this copy is about (Unblank once it is gone)
        };
        std::vector<Grave> g_graves;
        std::mutex g_copyMx;                                   // g_copies and g_hidden, read from other threads (IsCopy, the shield)
        std::unordered_map<RE::FormID, Clock::time_point> g_hidden;   // 2.0.3: deleted copies, still shielded until then
        std::atomic<RE::FormID> g_placingBase{ 0 };            // 2.0.3: the base being placed, while PlaceObjectAtMe runs
        std::mutex g_blankMx;                                  // 2.1.5: g_blankIds, for the shield on other threads
        std::unordered_set<RE::FormID> g_blankIds;             // the bases whose name is blank right now (Blank)
        Clock::time_point g_settledAt{};                       // when the last loading screen closed; {} while loading
        bool g_swept = false;                                  // copies left in a save looked for since the load
        constexpr auto kSettle = 15s;                          // nothing is placed sooner after a load
        // 2.0.2: SkyrimNet switched off while copies are out (game thread; the Papyrus answers come back through tasks).
        enum class Hush { Off, Asking, On };
        Hush g_hush = Hush::Off;
        int g_hushWaiting = 0;                                 // Papyrus answers still to come
        bool g_hushEvents = false, g_hushAi = false;           // what was on (and is turned off, then back on)
        Clock::time_point g_hushAsked{}, g_hushIdleSince{};
        bool g_hushChecked = false;                            // a pause left by a crash or a load looked for
        constexpr auto kGrace = 3s;                            // a copy let go is deleted this long after it is disabled

        int Setting(const char* a_key, int a_def)
        {
            const auto v = Config::Get(a_key);
            return v.is_number() ? v.get<int>() : a_def;
        }
        bool Flag(const char* a_key, bool a_def)
        {
            const auto v = Config::Get(a_key);
            return v.is_boolean() ? v.get<bool>() : a_def;
        }
        std::string Hex(RE::FormID a_id) { return std::format("{:08X}", a_id); }

        // Vanilla scripts that only ever act on the actor they are on, after its death or through a dialogue choice:
        // a copy that lives a few seconds runs none of what they do (2.0.3).
        bool HarmlessScript(const std::string& a_name)
        {
            // 2.0.5: "wideadbodycleanupscript" was spelt with two d's, so the one script on most vanilla NPCs (it only acts
            // after their death) refused them all: 215 of 336 refusals in one report
            static const std::set<std::string> kHarmless{ "wideadbodycleanupscript", "rentroomscript", "trainergoldscript" };
            return kHarmless.contains(Util::Lower(a_name));
        }
        // 2.6.0: whether a script does anything by itself: Papyrus knows its events, and one with none that come when an actor
        // is made, loaded, dressed or moved (it answers a hit, a death, a dialogue line, somebody using it) does nothing on a
        // copy that stands still for three seconds. Until now any script not on the short list above kept its owner out:
        // some 120 people of a big setup. Game thread; a script whose type cannot be had counts as acting.
        bool ActsAlone(const std::string& a_name)
        {
            static std::map<std::string, bool> s_known;
            const auto key = Util::Lower(a_name);
            if (const auto it = s_known.find(key); it != s_known.end()) return it->second;
            static const std::set<std::string> kAlone{ "oninit", "onload", "onunload", "oncellload", "oncellattach", "oncelldetach", "onattachedtocell", "ondetachedfromcell", "onreset", "onupdate", "onupdategametime",
                "onobjectequipped", "onobjectunequipped", "onequipped", "onunequipped", "onitemadded", "onitemremoved", "oncontainerchanged", "onpackagestart", "onpackagechange", "onpackageend", "onlocationchange",
                "oncombatstatechanged", "onraceswitchcomplete", "onanimationevent", "onanimationeventunregistered", "ontranslationcomplete", "ontranslationalmostcomplete", "ontranslationfailed", "onmagiceffectapply",
                "onplayerloadgame", "ongainlos", "onlostlos", "onsit", "ongetup", "onspellcast", "oneffectstart" };
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> type;
            bool acts = true;
            if (vm && vm->GetScriptObjectType1(RE::BSFixedString(a_name.c_str()), type) && type) {
                acts = false;
                const auto look = [&](const RE::BSScript::IFunction* a_f) {
                    if (a_f && kAlone.contains(Util::Lower(a_f->GetName().c_str()))) acts = true;
                };
                int deep = 0;
                for (const auto* t = type.get(); t && !acts && deep < 12; t = t->GetParent(), ++deep) {
                    const auto name = Util::Lower(t->GetName() ? t->GetName() : "");
                    if (name == "actor" || name == "objectreference" || name == "form") break;   // the game's own: every event is there, empty
                    if (const auto* f = t->GetMemberFuncIter()) for (std::uint32_t i = 0; i < t->GetNumMemberFuncs(); ++i) look(f[i].func.get());
                    if (const auto* s = t->GetNamedStateIter()) {
                        for (std::uint32_t i = 0; i < t->GetNumNamedStates(); ++i) {
                            if (const auto* f = s[i].GetFuncIter()) for (std::uint32_t k = 0; k < s[i].GetNumFuncs(); ++k) look(f[k].func.get());
                        }
                    }
                }
                if (deep >= 12) acts = true;
            }
            return s_known[key] = acts;
        }
        // 2.6.1: scripts are no reason to stay out any more. Papyrus hears of an actor's making, loading, dressing and moving
        // from the same event sources the shield below stands first in (its virtual machine is one of their listeners), so a
        // copy's scripts are never told anything and never run a line; with its AI off nothing else would wake them. It is
        // not taken on trust: each such copy's making has to have been caught by the shield, or the copy goes at once and
        // the others of its kind stay out for the session (then as 2.6.0 had it). Mannequins stay out: they are no people.
        std::atomic<bool> g_quiet{ true };
        std::atomic<int> g_inits{ 0 };            // makings of copies the shield has kept back
        std::string KeptOut(const std::string& a_scripts)   // "" they may be copied
        {
            if (a_scripts.empty()) return {};
            if (Util::Lower(a_scripts).find("mannequin") != std::string::npos) return "a mannequin";
            return g_quiet.load() ? std::string{} : "has scripts of its own (" + a_scripts + "): a copy would run them";
        }
        // What a copy of this base would run, as read from its plugin record: "" none; nullopt not known (with why).
        std::optional<std::string> CopyScripts(RE::FormID a_base, std::string* a_why = nullptr)   // any thread
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_baseScripts.find(a_base);
            if (it == g_baseScripts.end()) {
                if (a_why) *a_why = g_basesRead ? "its plugin record was not read" : "its plugin record is not read yet";
                return std::nullopt;
            }
            if (!it->second.known) {
                if (a_why) *a_why = it->second.why;
                return std::nullopt;
            }
            return it->second.scripts;
        }
        bool IsDragon(const RE::TESNPC* a_npc)
        {
            if (!a_npc) return false;
            if (a_npc->HasKeywordString("ActorTypeDragon")) return true;
            if (const auto* race = a_npc->race) {
                if (race->HasKeywordString("ActorTypeDragon")) return true;
                const char* id = race->GetFormEditorID();
                if (id && Util::Lower(id).find("dragon") != std::string::npos && Util::Lower(id).find("dragonpriest") == std::string::npos) return true;
            }
            return false;
        }

        // Whether a copy of this NPC would look like them, and why not.
        std::string Refusal(const WorldChat::Person& a_p, RE::TESNPC*& a_npc)
        {
            a_npc = nullptr;
            if (a_p.group == "divine") return Pictures::HasSigil(a_p.name) ? "a god: drawn sigil" : "a god: no body to draw";
            if (!a_p.base) return "not in this game";
            auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(a_p.base);
            if (!npc) return "not in this game";
            if (npc->IsDynamicForm()) return "leveled (a copy would have another face)";
            for (RE::TESForm* t = npc->baseTemplateForm; t;) {
                if (t->Is(RE::FormType::LeveledNPC)) return "leveled (a copy would have another face)";
                auto* tn = t->As<RE::TESNPC>();
                t = tn && tn != npc ? tn->baseTemplateForm : nullptr;
            }
            if (IsDragon(npc)) return "a dragon: drawn emblem";
            if (!Pictures::CreatureKind(a_p.name, a_p.role).empty()) return "a creature: drawn emblem";
            if (g_basesRead) {   // before the read, they count as missing; nothing is placed until it is done (Ready)
                std::string why;
                const auto scripts = CopyScripts(npc->GetFormID(), &why);
                if (!scripts) return "its scripts could not be read (" + why + ")";
                if (const auto out = KeptOut(*scripts); !out.empty()) return out;
            }
            a_npc = npc;
            return {};
        }

        bool IsCopyId(RE::FormID a_id)
        {
            std::scoped_lock lock(g_copyMx);
            return g_copies.contains(a_id);
        }

        // ---- The copy shield (2.0.3) ----------------------------------------------------------------------------
        // SkyrimNet made a database entry for 124 of 2.0.2's 130 copies, even switched off: its event handlers (an
        // equip event as the copy is dressed, mostly; seen on the game's and Papyrus' threads) add an entity for any
        // actor they meet, before any switch or actor filter is looked at. So events about a copy never reach them:
        // this sink sits first in each of the game's script event sources SkyrimNet listens to (and a few more) and
        // stops an event about a copy there (kStop: no later sink sees it, SkyrimNet's, other mods' or Papyrus').
        // A copy is: one in g_copies; one deleted less than 10 s ago (g_hidden); the actor of the base being placed,
        // while PlaceObjectAtMe runs (its first events come before it returns); and a nameless created actor (" ")
        // left in a save, before SweepLeftovers removes it. Only created references (FF......) are looked at.
        enum Kind { kActivate, kEffect, kAttach, kCombat, kContainer, kDeath, kBleedout, kEquip, kHit, kCast, kRace, kMagic,
            kLoaded, kInit, kMove, kKinds };
        constexpr const char* kKindNames[kKinds] = { "activate", "effect", "attach", "combat", "container", "death", "bleedout",
            "equip", "hit", "cast", "race", "magic effect", "loaded", "init", "move" };
        std::array<std::atomic<int>, kKinds> g_shielded{};

        bool HiddenId(RE::FormID a_id, const RE::TESObjectREFR* a_ref)
        {
            if (a_id < 0xFF000000) return false;
            {
                std::scoped_lock lock(g_copyMx);
                if (g_copies.contains(a_id)) return true;
                if (const auto it = g_hidden.find(a_id); it != g_hidden.end() && Clock::now() < it->second) return true;
            }
            if (!a_ref) a_ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id);
            if (!a_ref) return false;
            const auto* base = a_ref->GetBaseObject();
            if (const auto placing = g_placingBase.load(); placing && base && base->GetFormID() == placing) return true;
            if (a_ref->GetFormType() == RE::FormType::ActorCharacter) {
                const char* name = const_cast<RE::TESObjectREFR*>(a_ref)->GetDisplayFullName();
                if (name && name[0] == ' ' && name[1] == '\0') return true;   // nameless: only the studio's copies are
                if (name && name[0] == '\0' && base && g_placingBase.load() == 0) {   // 2.1.5: a copy of a blanked base
                    std::scoped_lock lock(g_blankMx);
                    if (g_blankIds.contains(base->GetFormID())) return true;
                }
            }
            return false;
        }
        bool Hidden(const RE::NiPointer<RE::TESObjectREFR>& a_ref) { return a_ref && HiddenId(a_ref->GetFormID(), a_ref.get()); }
        bool HiddenRef(RE::FormID a_id) { return a_id >= 0xFF000000 && HiddenId(a_id, nullptr); }

        class Shield final :
            public RE::BSTEventSink<RE::TESActivateEvent>,
            public RE::BSTEventSink<RE::TESActiveEffectApplyRemoveEvent>,
            public RE::BSTEventSink<RE::TESCellAttachDetachEvent>,
            public RE::BSTEventSink<RE::TESCombatEvent>,
            public RE::BSTEventSink<RE::TESContainerChangedEvent>,
            public RE::BSTEventSink<RE::TESDeathEvent>,
            public RE::BSTEventSink<RE::TESEnterBleedoutEvent>,
            public RE::BSTEventSink<RE::TESEquipEvent>,
            public RE::BSTEventSink<RE::TESHitEvent>,
            public RE::BSTEventSink<RE::TESSpellCastEvent>,
            public RE::BSTEventSink<RE::TESSwitchRaceCompleteEvent>,
            public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>,
            public RE::BSTEventSink<RE::TESObjectLoadedEvent>,
            public RE::BSTEventSink<RE::TESInitScriptEvent>,
            public RE::BSTEventSink<RE::TESMoveAttachDetachEvent>,
            public RE::BSTEventSink<RE::TESActorLocationChangeEvent>
        {
            using C = RE::BSEventNotifyControl;
            static C Stop(bool a_hide, Kind a_kind)
            {
                if (!a_hide) return C::kContinue;
                g_shielded[a_kind].fetch_add(1, std::memory_order_relaxed);
                return C::kStop;
            }
            template <class E>
            static void Front(RE::ScriptEventSourceHolder* a_holder, RE::BSTEventSink<E>* a_sink)
            {
                auto* src = a_holder->GetEventSource<E>();
                if (!src) return;
                RE::BSSpinLockGuard guard(src->lock);
                if (src->notifying) return;   // this thread is sending one of its events: next time
                auto& v = src->sinks;
                if (!v.empty() && v.front() == a_sink) return;
                if (const auto it = std::find(v.begin(), v.end(), a_sink); it != v.end()) v.erase(it);
                v.push_front(a_sink);
            }

        public:
            static Shield* Get()
            {
                static Shield s;
                return &s;
            }
            // First in each source (again: a sink added to the front later would come before it). Game thread.
            void Install()
            {
                auto* h = RE::ScriptEventSourceHolder::GetSingleton();
                if (!h) return;
                Front<RE::TESActivateEvent>(h, this);
                Front<RE::TESActiveEffectApplyRemoveEvent>(h, this);
                Front<RE::TESCellAttachDetachEvent>(h, this);
                Front<RE::TESCombatEvent>(h, this);
                Front<RE::TESContainerChangedEvent>(h, this);
                Front<RE::TESDeathEvent>(h, this);
                Front<RE::TESEnterBleedoutEvent>(h, this);
                Front<RE::TESEquipEvent>(h, this);
                Front<RE::TESHitEvent>(h, this);
                Front<RE::TESSpellCastEvent>(h, this);
                Front<RE::TESSwitchRaceCompleteEvent>(h, this);
                Front<RE::TESMagicEffectApplyEvent>(h, this);
                Front<RE::TESObjectLoadedEvent>(h, this);
                Front<RE::TESInitScriptEvent>(h, this);
                Front<RE::TESMoveAttachDetachEvent>(h, this);
                Front<RE::TESActorLocationChangeEvent>(h, this);   // 2.6.1
            }

            C ProcessEvent(const RE::TESActivateEvent* e, RE::BSTEventSource<RE::TESActivateEvent>*) override
            {
                return Stop(e && (Hidden(e->objectActivated) || Hidden(e->actionRef)), kActivate);
            }
            C ProcessEvent(const RE::TESActiveEffectApplyRemoveEvent* e, RE::BSTEventSource<RE::TESActiveEffectApplyRemoveEvent>*) override
            {
                return Stop(e && (Hidden(e->target) || Hidden(e->caster)), kEffect);
            }
            C ProcessEvent(const RE::TESCellAttachDetachEvent* e, RE::BSTEventSource<RE::TESCellAttachDetachEvent>*) override
            {
                return Stop(e && Hidden(e->reference), kAttach);
            }
            C ProcessEvent(const RE::TESCombatEvent* e, RE::BSTEventSource<RE::TESCombatEvent>*) override
            {
                return Stop(e && (Hidden(e->actor) || Hidden(e->targetActor)), kCombat);
            }
            C ProcessEvent(const RE::TESContainerChangedEvent* e, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
            {
                return Stop(e && (HiddenRef(e->oldContainer) || HiddenRef(e->newContainer)), kContainer);
            }
            C ProcessEvent(const RE::TESDeathEvent* e, RE::BSTEventSource<RE::TESDeathEvent>*) override
            {
                return Stop(e && Hidden(e->actorDying), kDeath);
            }
            C ProcessEvent(const RE::TESEnterBleedoutEvent* e, RE::BSTEventSource<RE::TESEnterBleedoutEvent>*) override
            {
                return Stop(e && Hidden(e->actor), kBleedout);
            }
            C ProcessEvent(const RE::TESEquipEvent* e, RE::BSTEventSource<RE::TESEquipEvent>*) override
            {
                return Stop(e && Hidden(e->actor), kEquip);
            }
            C ProcessEvent(const RE::TESHitEvent* e, RE::BSTEventSource<RE::TESHitEvent>*) override
            {
                return Stop(e && (Hidden(e->target) || Hidden(e->cause)), kHit);
            }
            C ProcessEvent(const RE::TESSpellCastEvent* e, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
            {
                return Stop(e && Hidden(e->object), kCast);
            }
            C ProcessEvent(const RE::TESSwitchRaceCompleteEvent* e, RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) override
            {
                return Stop(e && Hidden(e->subject), kRace);
            }
            C ProcessEvent(const RE::TESMagicEffectApplyEvent* e, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override
            {
                return Stop(e && (Hidden(e->target) || Hidden(e->caster)), kMagic);
            }
            C ProcessEvent(const RE::TESObjectLoadedEvent* e, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
            {
                return Stop(e && HiddenRef(e->formID), kLoaded);
            }
            C ProcessEvent(const RE::TESInitScriptEvent* e, RE::BSTEventSource<RE::TESInitScriptEvent>*) override
            {
                const auto c = Stop(e && Hidden(e->objectInitialized), kInit);
                if (c == C::kStop) ++g_inits;   // 2.6.1
                return c;
            }
            C ProcessEvent(const RE::TESMoveAttachDetachEvent* e, RE::BSTEventSource<RE::TESMoveAttachDetachEvent>*) override
            {
                return Stop(e && Hidden(e->movedRef), kMove);
            }
            C ProcessEvent(const RE::TESActorLocationChangeEvent* e, RE::BSTEventSource<RE::TESActorLocationChangeEvent>*) override
            {
                return Stop(e && Hidden(e->actor), kMove);
            }
        };

        // What the shield kept back since the last report: in the log once the copies are gone.
        void ShieldReport()
        {
            int total = 0;
            std::string parts;
            for (int k = 0; k < kKinds; ++k) {
                const int n = g_shielded[k].exchange(0);
                if (!n) continue;
                total += n;
                parts += (parts.empty() ? "" : ", ") + std::format("{} {}", n, kKindNames[k]);
            }
            if (total) logger::info("Studio: the shield kept {} event(s) about copies from SkyrimNet and every other listener ({})", total, parts);
        }
        // Copies forgotten (deleted, or never placed): shielded 10 s more, for the events their removal sends.
        void Forget(RE::FormID a_id)   // g_copyMx held
        {
            g_copies.erase(a_id);
            g_hidden[a_id] = Clock::now() + 10s;
        }

        // 2.0.3: reads the scripts of every network base from its winning plugin record, on a worker thread: what a copy
        // would run is its base's scripts, or its template's when the base takes them from one ("Use Script"). The
        // forms are looked at here on the game thread; the files are read on the worker. Once a session (the plugins
        // do not change while the game runs).
        void ReadBases()
        {
            if (g_basesAsked) return;
            g_basesAsked = true;
            // 2.0.1 and 2.0.2 kept refusals read from references here; they would go on refusing bases a copy can take
            std::error_code ec;
            if (std::filesystem::remove("Data/SKSE/Plugins/Oculory/studio_refused.json", ec))
                logger::info("Studio: studio_refused.json removed (2.0.3 reads the scripts from the base records)");
            struct Job
            {
                RE::FormID base;
                std::string file;   // the winning plugin
                Records::Want want;
                std::string why;    // not read: why
            };
            std::vector<Job> jobs;
            std::set<RE::FormID> seen;
            for (const auto& p : WorldChat::Network()) {
                if (!p.base || !seen.insert(p.base).second) continue;
                auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(p.base);
                if (!npc) continue;
                Job j{ p.base };
                const RE::TESNPC* src = npc;
                for (int depth = 0; depth < 8 && src->actorData.templateUseFlags.any(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kScript); ++depth) {
                    auto* t = src->baseTemplateForm;
                    auto* tn = t ? t->As<RE::TESNPC>() : nullptr;
                    if (!tn) {
                        j.why = "its scripts come from a leveled template";
                        break;
                    }
                    src = tn;
                }
                const auto* origin = src->GetFile(0);
                const auto* winner = src->GetFile(-1);
                if (j.why.empty() && (!origin || !winner)) j.why = "it is not from a plugin";
                if (j.why.empty()) {
                    j.file = std::string(winner->GetFilename());
                    j.want = { std::string(origin->GetFilename()), origin->IsLight() ? src->GetFormID() & 0xFFF : src->GetFormID() & 0xFFFFFF };
                }
                jobs.push_back(std::move(j));
            }
            std::thread([jobs = std::move(jobs)]() mutable {
                const auto started = Clock::now();
                std::map<std::string, std::vector<std::size_t>> byFile;
                for (std::size_t i = 0; i < jobs.size(); ++i) {
                    if (jobs[i].why.empty()) byFile[jobs[i].file].push_back(i);
                }
                std::unordered_map<RE::FormID, BaseScripts> results;
                for (const auto& j : jobs) {
                    if (!j.why.empty()) results[j.base] = { false, {}, j.why };
                }
                for (const auto& [file, list] : byFile) {
                    std::vector<Records::Want> wants;
                    for (const auto i : list) wants.push_back(jobs[i].want);
                    std::vector<Records::Scripts> read;
                    try {
                        read = Records::NpcScripts(std::filesystem::path("Data") / file, wants);
                    } catch (...) {
                        read.assign(wants.size(), Records::Scripts{ false, {}, "its plugin could not be read" });
                    }
                    for (std::size_t k = 0; k < list.size(); ++k) {
                        auto& r = results[jobs[list[k]].base];
                        r.known = read[k].known;
                        r.why = read[k].why;
                        for (const auto& name : read[k].names) {
                            if (HarmlessScript(name)) continue;
                            if (!r.scripts.empty()) r.scripts += ", ";
                            r.scripts += name;
                        }
                    }
                }
                int none = 0, scripted = 0, unknown = 0;
                for (const auto& [base, r] : results) {
                    if (!r.known) ++unknown;
                    else if (r.scripts.empty()) ++none;
                    else ++scripted;
                }
                logger::info("Studio: base records read from {} plugin(s) in {} ms: {} without scripts a copy would run, {} with, {} not readable",
                    byFile.size(), std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count(), none, scripted, unknown);
                for (const auto& [base, r] : results) {
                    if (!r.known) logger::debug("Studio: the scripts of {} are not known: {}", Hex(base), r.why);
                }
                // 2.6.0: a script that never acts by itself keeps nobody out (Papyrus is asked on the game's thread)
                Util::RunOnGameThread([results = std::move(results)]() mutable {
                    int freed = 0;
                    std::map<std::string, int> left;
                    for (auto& [base, r] : results) {
                        if (!r.known || r.scripts.empty()) continue;
                        std::string acting, name;
                        std::stringstream names(r.scripts);
                        while (std::getline(names, name, ',')) {
                            name = Util::Trim(name);
                            if (name.empty() || !ActsAlone(name)) continue;
                            acting += (acting.empty() ? "" : ", ") + name;
                            ++left[name];
                        }
                        if (acting.empty()) ++freed;
                        r.scripts = acting;
                    }
                    std::vector<std::pair<int, std::string>> most;
                    for (const auto& [n, c] : left) most.emplace_back(c, n);
                    std::sort(most.rbegin(), most.rend());
                    std::string said;
                    for (std::size_t i = 0; i < most.size() && i < 8; ++i) said += (said.empty() ? "" : ", ") + std::format("{} ({})", most[i].second, most[i].first);
                    logger::info("Studio: {} more can be copied: none of their scripts does anything by itself. Scripts that still keep people out: {}", freed, said.empty() ? "none" : said);
                    {
                        std::scoped_lock lock(g_mx);
                        g_baseScripts = std::move(results);
                    }
                    g_basesRead = true;
                });
            }).detach();
        }

        std::vector<Target> Missing(int* a_skipped = nullptr)
        {
            std::vector<Target> out;
            int skipped = 0;
            for (const auto& p : WorldChat::Network()) {
                if (Pictures::HasOwnAvatar(p.name)) continue;
                RE::TESNPC* npc = nullptr;
                if (!Refusal(p, npc).empty()) {
                    if (p.group != "divine") ++skipped;
                    continue;
                }
                out.push_back({ p.name, p.role, p.group, p.base });
            }
            if (a_skipped) *a_skipped = skipped;
            return out;
        }

        bool Quiet()
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            if (!player || !ui || !player->Is3DLoaded() || player->IsInCombat()) return false;
            if (ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) return false;
            return true;
        }
        // 2.0.2: the one gate before anything is placed, for every path (the scanner, the background, the menu): quiet,
        // the loading screen gone for kSettle and the real actors looked up since (Tick), no message box or fade.
        bool Ready()
        {
            if (!g_swept || !g_basesRead || !Quiet() || g_settledAt == Clock::time_point{} || Clock::now() - g_settledAt < kSettle) return false;
            auto* ui = RE::UI::GetSingleton();
            return ui && !ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) && !ui->IsMenuOpen(RE::FaderMenu::MENU_NAME);
        }

        void Note(const Target& a_t, const std::string& a_state, const std::string& a_why, int a_ms)
        {
            Row row{ a_t.name, a_state, a_why, a_state == "ok" ? Pictures::AvatarOf(a_t.name, a_t.role) : std::string{}, a_ms };
            std::scoped_lock lock(g_mx);
            g_last[Util::Lower(a_t.name)] = row;
            if (g_mode == Mode::Scanner) {
                g_rows.push_back(row);
                (a_state == "ok" ? g_okN : a_state == "skip" ? g_skipN : g_failN)++;
                g_progressAt = Clock::now();
            }
        }

        // ---- SkyrimNet's switch ---------------------------------------------------------------------------------------
        class PapyrusAnswer final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            explicit PapyrusAnswer(std::function<void(RE::BSScript::Variable)> a_fn) : _fn(std::move(a_fn)) {}
            void operator()(RE::BSScript::Variable a_result) override { _fn(a_result); }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

        private:
            std::function<void(RE::BSScript::Variable)> _fn;
        };
        // A global of SkyrimNetApi; a_done gets its result on the game thread (false: it could not be called).
        template <class... Args>
        bool CallSkyrimNet(const char* a_fn, std::function<void(bool, RE::BSScript::Variable)> a_done, Args&&... a_args)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) return false;
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new PapyrusAnswer([a_done](RE::BSScript::Variable a_result) {
                Util::Task("Studio SkyrimNet answer", [a_done, a_result]() { a_done(true, a_result); });
            }));
            auto* args = RE::MakeFunctionArguments(std::forward<Args>(a_args)...);
            return vm->DispatchStaticCall("SkyrimNetApi", a_fn, args, cb);
        }
        void PatchSkyrimNet(const char* a_config, const char* a_json)
        {
            const std::string what = std::string(a_config) + " " + a_json;
            const bool sent = CallSkyrimNet(
                "PatchConfig", [what](bool, RE::BSScript::Variable a_r) {
                    if (!(a_r.IsBool() && a_r.GetBool())) logger::warn("Studio: SkyrimNet refused {}", what);
                },
                RE::BSFixedString(a_config), RE::BSFixedString(a_json));
            if (!sent) logger::warn("Studio: could not reach SkyrimNetApi.PatchConfig ({})", what);
        }
        // Puts back what a pause turned off (this one, or one a crash or a load left in the settings).
        void Unhush(bool a_events, bool a_ai, const char* a_why)
        {
            if (a_ai) PatchSkyrimNet("Game", "{ \"general\": { \"globalAIEnabled\": true } }");
            if (a_events) PatchSkyrimNet("Events", "{ \"global\": { \"enabled\": true } }");
            if (a_events || a_ai) logger::info("Studio: SkyrimNet switched back on ({}{}{}; {})", a_ai ? "master switch" : "",
                a_events && a_ai ? ", " : "", a_events ? "event processing" : "", a_why);
            Config::Set("stSkyrimNetPaused", json{ { "events", false }, { "ai", false } });
        }
        void EndHush(const char* a_why)
        {
            if (g_hush == Hush::Off) return;
            const bool events = g_hushEvents, ai = g_hushAi;
            g_hush = Hush::Off;
            g_hushEvents = g_hushAi = false;
            g_hushWaiting = 0;
            Unhush(events, ai, a_why);
        }
        // Before the first copy: reads SkyrimNet's switch and turns off what is on. true once it is safe to place.
        bool Hushed()
        {
            if (!Flag("stPauseSkyrimNet", true)) {
                if (g_hush != Hush::Off) EndHush("the setting was turned off");
                return true;
            }
            if (g_hush == Hush::On) return true;
            const auto now = Clock::now();
            if (g_hush == Hush::Asking) {
                if (g_hushWaiting > 0 && now - g_hushAsked < 5s) return false;
                if (g_hushWaiting > 0) logger::warn("Studio: SkyrimNet did not answer in time; copies are placed without pausing it");
                // both read: turn off what was on, the state written first so a crash still puts it back
                Config::Set("stSkyrimNetPaused", json{ { "events", g_hushEvents }, { "ai", g_hushAi } });
                if (g_hushAi) PatchSkyrimNet("Game", "{ \"general\": { \"globalAIEnabled\": false } }");
                if (g_hushEvents) PatchSkyrimNet("Events", "{ \"global\": { \"enabled\": false } }");
                if (g_hushEvents || g_hushAi) logger::info("Studio: SkyrimNet switched off while copies are out ({}{}{})", g_hushAi ? "master switch" : "",
                    g_hushEvents && g_hushAi ? ", " : "", g_hushEvents ? "event processing" : "");
                g_hush = Hush::On;
                g_hushAsked = now;   // the patches are queued in Papyrus: a moment before the first copy
                return false;
            }
            g_hush = Hush::Asking;
            g_hushAsked = now;
            g_hushEvents = g_hushAi = false;
            g_hushWaiting = 0;
            const auto ask = [](const char* a_config, const char* a_path, bool* a_out) {
                const bool sent = CallSkyrimNet(
                    "GetConfigBool", [a_out](bool, RE::BSScript::Variable a_r) {
                        if (g_hush != Hush::Asking) return;
                        *a_out = a_r.IsBool() && a_r.GetBool();
                        --g_hushWaiting;
                    },
                    RE::BSFixedString(a_config), RE::BSFixedString(a_path), true);
                if (sent) ++g_hushWaiting;
            };
            ask("Game", "general.globalAIEnabled", &g_hushAi);
            ask("Events", "global.enabled", &g_hushEvents);
            if (!g_hushWaiting) logger::info("Studio: SkyrimNetApi could not be called; copies are placed without pausing SkyrimNet");
            return false;
        }
        bool HushSettled() { return g_hush != Hush::On || Clock::now() - g_hushAsked >= 600ms; }
        // A pause a crash or a load left behind (the settings say what was turned off): put back once, after a load.
        void UnhushLeftover()
        {
            if (g_hushChecked || g_hush != Hush::Off) return;
            g_hushChecked = true;
            const auto v = Config::Get("stSkyrimNetPaused");
            const bool events = Util::JBool(v, "events"), ai = Util::JBool(v, "ai");
            if (events || ai) Unhush(events, ai, "left switched off by an earlier session or load");
        }

        // ---- No SkyrimNet row for a copy (2.1.5) ----------------------------------------------------------------------
        // SkyrimNet's nearby-actor scan adds a row for every named actor it finds, and the only one it ever left out was
        // an actor with no name at all. A copy renamed " " still has one (an empty display name falls back to the base's
        // name), so each copy left a row (Name ' ', BioTemplate '__<id>'). Now, with SkyrimNet there, the base's own
        // name is made empty while a copy of it is out, and put back once the copy is deleted; the copy gets no name
        // of its own. Never when an actor of that base is loaded anywhere (the real NPC would lose their name for those
        // seconds): then the copy is named " " as before. The base's name is not marked changed, so a save made
        // meanwhile keeps the plugin's name. Game thread.
        struct Blanked
        {
            RE::BSFixedString name;
            int refs = 0;
        };
        std::unordered_map<RE::FormID, Blanked> g_blanked;
        RE::TESFaction* SnBlacklist()
        {
            static RE::TESFaction* const s_faction = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(0x12DB, "SkyrimNet.esp");
            return s_faction;
        }
        bool LoadedElsewhere(const RE::TESNPC* a_npc)
        {
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) return true;
            for (auto* list : { &lists->highActorHandles, &lists->middleHighActorHandles, &lists->middleLowActorHandles, &lists->lowActorHandles }) {
                for (auto& h : *list) {
                    auto a = h.get();
                    if (a && a->GetActorBase() == a_npc && !IsCopyId(a->GetFormID())) return true;
                }
            }
            return false;
        }
        bool Blank(RE::TESNPC* a_npc)
        {
            if (!a_npc || !SnBlacklist() || !Flag("stNoRows", true)) return false;   // no SkyrimNet: no row to keep out
            const auto id = a_npc->GetFormID();
            if (auto it = g_blanked.find(id); it != g_blanked.end()) {
                ++it->second.refs;
                return true;
            }
            if (LoadedElsewhere(a_npc)) return false;
            auto& b = g_blanked[id];
            b.name = a_npc->fullName;
            b.refs = 1;
            {
                std::scoped_lock lock(g_blankMx);
                g_blankIds.insert(id);
            }
            a_npc->fullName = "";
            return true;
        }
        void Unblank(RE::FormID a_base)
        {
            const auto it = g_blanked.find(a_base);
            if (it == g_blanked.end() || --it->second.refs > 0) return;
            if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(a_base)) npc->fullName = it->second.name;
            g_blanked.erase(it);
            std::scoped_lock lock(g_blankMx);
            g_blankIds.erase(a_base);
        }
        void UnblankAll()
        {
            for (auto& [id, b] : g_blanked) {
                if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(id)) npc->fullName = b.name;
            }
            if (!g_blanked.empty()) logger::info("Studio: {} name(s) put back", g_blanked.size());
            g_blanked.clear();
            std::scoped_lock lock(g_blankMx);
            g_blankIds.clear();
        }

        // A copy let go: disabled now, deleted kGrace later (Bury). Deleting an actor in the frame it was placed left
        // the game's own queued work for it running on a deleted actor (2.0.1's crash).
        void Remove(Slot& a_s)
        {
            if (!a_s.copyId) {
                if (a_s.blank) Unblank(a_s.blank);
                a_s.blank = 0;
                return;
            }
            if (auto ref = a_s.copy.get()) {
                if (!ref->IsDisabled()) ref->Disable();
                logger::info("Studio: copy {} of {} disabled", Hex(a_s.copyId), a_s.t.name);
                g_graves.push_back({ a_s.copy, a_s.copyId, a_s.t.name, a_s.placed, Clock::now(), a_s.blank });
            } else {
                std::scoped_lock lock(g_copyMx);
                Forget(a_s.copyId);
                if (a_s.blank) Unblank(a_s.blank);
            }
            a_s.copy = {};
            a_s.copyId = 0;
            a_s.blank = 0;
        }
        // Game thread: the copies whose time has come are deleted.
        void Bury()
        {
            if (g_graves.empty()) return;
            const auto now = Clock::now();
            for (auto it = g_graves.begin(); it != g_graves.end();) {
                if (now - it->disabled < kGrace) {
                    ++it;
                    continue;
                }
                if (auto ref = it->copy.get(); ref && !ref->IsDeleted()) {
                    ref->SetDelete(true);
                    logger::info("Studio: copy {} of {} deleted ({} ms after it was placed)", Hex(it->id), it->name,
                        std::chrono::duration_cast<std::chrono::milliseconds>(now - it->placed).count());
                }
                {
                    std::scoped_lock lock(g_copyMx);
                    Forget(it->id);
                }
                if (it->blank) Unblank(it->blank);
                it = g_graves.erase(it);
            }
            if (g_graves.empty()) {
                bool any = false;
                {
                    std::scoped_lock lock(g_copyMx);
                    const auto now2 = Clock::now();
                    std::erase_if(g_hidden, [&](const auto& h) { return now2 >= h.second; });
                    any = !g_copies.empty();
                }
                if (!any) ShieldReport();
            }
        }
        // Copies a save kept (one made while a copy was out): nameless created actors of the network's bases. Disabled
        // and deleted like any other. Game thread, once the game has settled after a load.
        void SweepLeftovers()
        {
            std::unordered_set<RE::FormID> bases;
            for (const auto& p : WorldChat::Network()) {
                if (p.base) bases.insert(p.base);
            }
            std::vector<RE::Actor*> found;
            {
                auto [map, lock] = RE::TESForm::GetAllForms();
                RE::BSReadLockGuard guard(lock);
                if (map) {
                    for (auto& [id, form] : *map) {
                        if (id < 0xFF000000 || !form || form->GetFormType() != RE::FormType::ActorCharacter || form->IsDeleted()) continue;
                        auto* actor = static_cast<RE::Actor*>(form);
                        auto* base = actor->GetActorBase();
                        const char* name = actor->GetDisplayFullName();
                        // " ": named so by the studio; 2.1.5: a copy of a blanked base kept its own name when the save loaded
                        // again, so a created actor of a network base in SkyrimNet's blacklist faction counts too
                        const bool marked = name && std::string_view(name) == " ";
                        const bool listed = SnBlacklist() && actor->IsInFaction(SnBlacklist());
                        if (base && bases.contains(base->GetFormID()) && (marked || listed)) found.push_back(actor);
                    }
                }
            }
            for (auto* actor : found) {
                const auto id = actor->GetFormID();
                {
                    std::scoped_lock lock(g_copyMx);
                    g_copies.insert(id);
                }
                actor->Disable();
                g_graves.push_back({ actor->GetHandle(), id, "a copy left in the save", Clock::now(), Clock::now() });
            }
            if (!found.empty()) logger::info("Studio: {} copy(ies) left in the save found; they are removed", found.size());
        }

        json StateJson(const char* a_state)
        {
            std::scoped_lock lock(g_mx);
            json rows = json::array();
            const std::size_t from = g_rows.size() > 60 ? g_rows.size() - 60 : 0;
            for (std::size_t i = from; i < g_rows.size(); ++i) {
                const auto& r = g_rows[i];
                rows.push_back({ { "name", r.name }, { "state", r.state }, { "why", r.why }, { "avatar", r.avatar } });
            }
            const int done = g_okN + g_skipN + g_failN;
            json working = json::array();
            for (const auto& s : g_slots) working.push_back(s->t.name);
            return { { "state", a_state }, { "total", g_total }, { "done", done }, { "ok", g_okN }, { "skip", g_skipN }, { "fail", g_failN },
                { "rows", rows }, { "working", working }, { "stop", g_stopWhy } };
        }

        void Push(const char* a_state)
        {
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(StateJson(a_state)));
        }

        // The window to show: pushed at once when the box has the input, else the box is opened as soon as it can be
        // (TryShow, each second and when the box gets the input).
        void ShowWindow(const char* a_state)
        {
            if (g_want != a_state) g_wantSince = Clock::now();
            g_want = a_state;
            if (UIState::IsOpen()) {
                g_shown = g_want != "ask";
                g_asked = g_want == "ask";
                Push(a_state);
            } else {
                UIState::TryOpen();   // OnBoxOpened pushes it once the box has the input
            }
        }

        void TryShow()
        {
            if (g_want.empty() || g_shown || g_asked) return;
            if (g_want == "ask" && Clock::now() - g_wantSince > 90s) {   // never got the box: ask after the next load
                logger::info("Studio: the ask window could not be shown (the box could not take the input)");
                g_want.clear();
                return;
            }
            if (UIState::IsOpen()) ShowWindow(g_want.c_str());
            else if (Quiet()) UIState::TryOpen();
        }

        void Loop();

        void EnsureLoop()
        {
            if (g_loop.exchange(true)) return;
            Util::Spawn("Studio loop", []() {
                while (g_loop.load()) {
                    std::this_thread::sleep_for(150ms);
                    Util::Task("Studio tick", []() { Loop(); });
                }
            });
        }

        void Finish(const std::string& a_why)
        {
            for (auto& s : g_slots) {
                Pictures::StudioCancel(s->t.name);
                Remove(*s);
            }
            g_slots.clear();
            g_queue.clear();
            const bool scanner = g_mode == Mode::Scanner;
            g_mode = Mode::Off;
            if (scanner) {
                g_stopWhy = a_why;
                g_finished = true;
                logger::info("Studio: scan done in {} s: {} taken, {} skipped, {} failed{}", std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - g_scanStart).count(),
                    g_okN, g_skipN, g_failN, a_why.empty() ? "" : " (" + a_why + ")");
                WriteReport();
                if (g_shown) {
                    g_want = "done";
                    Push("done");
                } else if (g_want == "run") {
                    g_want = "done";   // the results show when the box next opens
                }
                WorldChat::PushPage();
            }
        }

        // Game thread, every 150 ms while the studio works.
        void Loop()
        {
            Bury();
            if (g_mode == Mode::Off) {
                // SkyrimNet back on a moment after the last copy is gone
                if (g_graves.empty() && g_hush != Hush::Off) {
                    if (g_hushIdleSince == Clock::time_point{}) g_hushIdleSince = Clock::now();
                    if (Clock::now() - g_hushIdleSince > 1s) EndHush("the copies are gone");
                    return;
                }
                if (g_graves.empty()) g_loop = false;
                return;
            }
            g_hushIdleSince = {};
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || !player->Is3DLoaded()) return;
            if (player->IsInCombat()) {
                Finish(g_mode == Mode::Scanner ? "a fight started" : "");
                return;
            }
            const auto now = Clock::now();
            const std::size_t width = g_mode == Mode::Scanner ? static_cast<std::size_t>(std::clamp(Setting("stCopies", 4), 1, 8)) : 1;   // 2.0.4: up to 8
            const bool ready = Ready() && Hushed() && HushSettled();
            while (ready && g_slots.size() < width && !g_queue.empty()) {
                auto s = std::make_shared<Slot>();
                s->t = g_queue.front();
                g_queue.pop_front();
                g_slots.push_back(s);
            }
            bool changed = false;
            for (auto it = g_slots.begin(); it != g_slots.end();) {
                auto& s = **it;
                bool done = false;
                if (s.phase == 0) {   // place the copy: never of a base with scripts, or whose scripts are not known
                    if (!ready) {
                        ++it;
                        continue;
                    }
                    auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(s.t.base);
                    std::string refusal;
                    std::optional<std::string> known;
                    if (!npc) refusal = "not in this game";
                    else if (IsDragon(npc)) refusal = "a dragon: drawn emblem";
                    else if (!Pictures::CreatureKind(s.t.name, s.t.role).empty()) refusal = "a creature: drawn emblem";
                    else if (std::string why; (known = CopyScripts(npc->GetFormID(), &why)), !known) refusal = "its scripts could not be read (" + why + ")";
                    else refusal = KeptOut(*known);
                    if (!refusal.empty()) {
                        logger::info("Studio: {} is not copied: {}", s.t.name, refusal);
                        Note(s.t, "skip", refusal.starts_with("has scripts") ? std::string("has scripts of its own") : refusal, 0);
                        changed = true;
                        it = g_slots.erase(it);
                        continue;
                    }
                    const auto* first = npc->GetFile(0);
                    const auto* last = npc->GetFile(-1);
                    logger::info("Studio: placing a copy of {} (base {}, {}{}; for the {})", s.t.name, Hex(s.t.base), first ? first->GetFilename() : "?",
                        last && last != first ? std::format(", last changed by {}", last->GetFilename()) : std::string{},
                        g_mode == Mode::Scanner ? "scanner" : "background");
                    Shield::Get()->Install();             // 2.0.3: still first, in case a sink was put in front since
                    g_placingBase = npc->GetFormID();     // its first events come before PlaceObjectAtMe returns
                    s.blank = Blank(npc) ? npc->GetFormID() : 0;   // 2.1.5: nameless while it is out (no SkyrimNet row)
                    s.scripts = *known, s.inits = g_inits.load();   // 2.6.1
                    auto ref = player->PlaceObjectAtMe(npc, false);
                    if (!ref) {
                        g_placingBase = 0;
                        if (s.blank) Unblank(s.blank);
                        s.blank = 0;
                        Note(s.t, "fail", "could not place a copy", 0);
                        done = true;
                    } else {
                        s.copy = ref->GetHandle();
                        s.copyId = ref->GetFormID();
                        {
                            std::scoped_lock lock(g_copyMx);
                            g_copies.insert(s.copyId);
                            g_hidden.erase(s.copyId);
                        }
                        g_placingBase = 0;
                        s.placed = now;
                        s.phase = 1;
                        auto pos = player->GetPosition();
                        pos.z -= 6000.0f;
                        ref->SetPosition(pos);
                        if (!s.blank) ref->SetDisplayName(" ", true);   // a blank name: no search by name finds the copy (2.1.5: unless its base's is empty)
                        if (auto* a = ref->As<RE::Actor>()) {
                            a->EnableAI(false);
                            // 2.0.3: into SkyrimNet's own blacklist faction (SkyrimNet_ActorBlacklistFaction, what its
                            // "block this NPC" uses), in the frame it is placed: SkyrimNet's nearby-actor scan applies its
                            // actor filter, and it made an entry for every copy it saw (2.0.2's scan: 124 of 130).
                            static RE::TESFaction* const s_blacklist = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(0x12DB, "SkyrimNet.esp");
                            if (s_blacklist) a->AddToFaction(s_blacklist, 0);
                        }
                        logger::info("Studio: copy {} of {} placed", Hex(s.copyId), s.t.name);
                    }
                } else if (s.phase == 1) {   // its 3D, then a moment for the skins to bind
                    auto ref = s.copy.get();
                    if (!ref) {
                        Note(s.t, "fail", "the copy vanished", 0);
                        done = true;
                    } else if (ref->Is3DLoaded() && !s.scripts.empty() && g_inits.load() == s.inits) {   // 2.6.1: nobody caught its making: its scripts may have
                        g_quiet = false;
                        logger::warn("Studio: the shield did not catch the making of {}'s copy; people with scripts of their own ({}) are not copied this session", s.t.name, s.scripts);
                        Note(s.t, "skip", "has scripts of its own", 0);
                        done = true;
                    } else if (ref->Is3DLoaded()) {
                        if (s.loaded == Clock::time_point{}) s.loaded = now;
                        if (now - s.loaded > 500ms) {   // 2.0.4: 500 ms (700 before)
                            auto slot = *it;
                            const bool asked = Pictures::StudioShot(s.copyId, s.t.name, [slot](bool a_ok, std::string a_why) {
                                std::scoped_lock lock(g_mx);
                                slot->ok = a_ok;
                                slot->why = std::move(a_why);
                                slot->phase = 3;
                            });
                            if (!asked) {
                                Note(s.t, "fail", "Phantasm refused the shot", 0);
                                done = true;
                            } else {
                                s.asked = now;
                                ++s.tries;
                                std::scoped_lock lock(g_mx);
                                s.phase = 2;
                            }
                        }
                    } else if (now - s.placed > 10s) {
                        Note(s.t, "fail", "its 3D never loaded", 0);
                        done = true;
                    }
                } else {
                    int phase;
                    bool ok;
                    std::string why;
                    {
                        std::scoped_lock lock(g_mx);
                        phase = s.phase;
                        ok = s.ok;
                        why = s.why;
                    }
                    const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now - s.placed).count());
                    if (phase == 3 && !ok && why == "classic-pose" && s.tries < 3) {   // skins not bound yet: again in a moment
                        std::scoped_lock lock(g_mx);
                        s.phase = 1;
                        s.loaded = now + 800ms;
                    } else if (phase == 3) {
                        if (ok) logger::info("Studio: {}'s portrait taken in {} ms", s.t.name, ms);
                        else logger::info("Studio: no portrait of {} ({}, {} ms)", s.t.name, why, ms);
                        Note(s.t, ok ? "ok" : "fail", ok ? std::string{} : (why == "classic-pose" ? "drawn in the classic pose" : why), ms);
                        done = true;
                    } else if (now - s.asked > 15s) {
                        Pictures::StudioCancel(s.t.name);
                        Note(s.t, "fail", "timed-out", ms);
                        done = true;
                    }
                }
                if (done) {
                    Remove(s);
                    it = g_slots.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
            if (changed && g_mode == Mode::Scanner && g_shown) Push("run");
            if (changed) WorldChat::PushPage();
            if (g_slots.empty() && g_queue.empty()) Finish({});
        }

        class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!a_e || a_e->opening) return RE::BSEventNotifyControl::kContinue;
                if (a_e->menuName == RE::LoadingMenu::MENU_NAME) {   // a load or a fast travel: the game settles first
                    g_settledAt = Clock::now();
                    g_swept = false;
                    g_askAt = g_settledAt + kSettle;
                    g_nextBackground = std::max(g_nextBackground, g_settledAt + kSettle + 30s);
                } else if (a_e->menuName == RE::SleepWaitMenu::MENU_NAME) {
                    g_askAt = Clock::now() + 4s;   // after a rest: ask in a moment (Tick)
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Init()
    {
        static MenuSink sink;
        if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&sink);
        Shield::Get()->Install();
        logger::info("Studio: the copy shield is in place (events about studio copies stop before SkyrimNet sees them)");
    }

    bool IsCopy(RE::FormID a_id) { return a_id && IsCopyId(a_id); }

    // A save is about to load: the copies of this session go with the old world (their handles would be stale), and
    // nothing is placed until the new one has settled.
    void OnPreLoad()   // the game thread (SKSE's kPreLoadGame)
    {
        for (auto& s : g_slots) Pictures::StudioCancel(s->t.name);
        g_slots.clear();
        g_queue.clear();
        g_graves.clear();
        UnblankAll();   // 2.1.5: every name blanked for a copy is put back before the next world
        g_mode = Mode::Off;
        g_settledAt = {};
        g_swept = false;
        // a pause stays written in the settings: Papyrus calls queued now may not survive the load, so it is put back
        // once the new game has settled (UnhushLeftover)
        g_hush = Hush::Off;
        g_hushEvents = g_hushAi = false;
        g_hushWaiting = 0;
        g_hushChecked = false;
        {
            std::scoped_lock lock(g_copyMx);
            g_copies.clear();
            g_hidden.clear();
        }
        g_placingBase = 0;
        ShieldReport();
        Shield::Get()->Install();   // still first for the save about to load (its leftover copies, if any)
        // the base records stay read: the plugins do not change while the game runs
    }
    bool Busy() { return g_mode != Mode::Off; }

    json Status()
    {
        int skipped = 0;
        const auto missing = Missing(&skipped);
        json s = StateJson(g_mode == Mode::Scanner ? "run" : g_finished ? "done" : "idle");
        s["missing"] = missing.size();
        s["skipped"] = skipped;
        s["ready"] = Pictures::StudioReady();
        s["paused"] = g_mode == Mode::Scanner && RE::UI::GetSingleton() && RE::UI::GetSingleton()->GameIsPaused() && Clock::now() - g_progressAt > 3s;
        return s;
    }

    // The scanner, from the ask window's Yes or the menu's button. Game thread.
    bool Start(bool a_fromMenu)
    {
        if (!Pictures::StudioReady()) return false;
        if (g_mode == Mode::Scanner) return true;
        for (auto& s : g_slots) {   // a background shot in progress gives way
            Pictures::StudioCancel(s->t.name);
            Remove(*s);
        }
        g_slots.clear();
        const auto missing = Missing();
        g_queue.assign(missing.begin(), missing.end());
        {
            std::scoped_lock lock(g_mx);
            g_rows.clear();
            g_total = static_cast<int>(g_queue.size());
            g_okN = g_skipN = g_failN = 0;
        }
        g_stopWhy.clear();
        g_finished = false;
        g_asked = false;
        g_scanStart = g_progressAt = Clock::now();
        g_shown = false;
        if (g_queue.empty()) {
            g_finished = true;
            if (!a_fromMenu) ShowWindow("done");
            return true;
        }
        g_mode = Mode::Scanner;
        logger::info("Studio: scanning {} portrait(s){}", g_total, a_fromMenu ? " (from the menu: its window opens when the menu closes)" : "");
        ShowWindow("run");
        EnsureLoop();
        return true;
    }

    void Stop()
    {
        if (g_mode == Mode::Scanner) Finish("stopped");
    }

    // The page: the ask window's answer, Stop, and OK on the results.
    void OnPage(const std::string& a_cmd, const std::string& a_arg)
    {
        if (a_cmd == "scanAnswer") {
            g_asked = false;
            g_want.clear();
            if (a_arg == "yes") {
                Start(false);
            } else {
                logger::info("Studio: the scan was declined");
                if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
                UIState::Close();
            }
        } else if (a_cmd == "scanStop") {
            Stop();
        } else if (a_cmd == "scanClose") {
            g_shown = false;
            g_finished = false;
            g_want.clear();
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
            UIState::Close();
        }
    }

    // The box lost the input (Escape, a menu): the ask counts as No, a scan in its window stops.
    void OnBoxClosed()
    {
        if (g_asked) {
            g_asked = false;
            g_want.clear();
            logger::info("Studio: the ask window was closed; no scan");
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
        }
        if (g_mode == Mode::Scanner && g_shown) Stop();
        if (g_shown) {
            g_shown = false;
            g_finished = false;
            g_want.clear();
            if (auto* host = Hosts::Get()) host->Call("cbScan", Util::Dump(json{ { "state", "hide" } }));
        }
    }

    // The box got the input: the window waiting for it.
    void OnBoxOpened()
    {
        if (!g_want.empty() && !g_shown && !g_asked) ShowWindow(g_want.c_str());
    }

    // Game thread, once a second (World chat's tick): the ask after a load or rest, the background trickle, and the
    // scanner window when the menu that started a scan closes.
    void Tick()
    {
        Bury();
        if (!g_graves.empty()) EnsureLoop();
        const auto now = Clock::now();
        if (g_settledAt != Clock::time_point{} && now - g_settledAt >= kSettle && !g_swept && Quiet()) {
            g_swept = true;
            ReadBases();
            SweepLeftovers();
            UnhushLeftover();
        }
        if (g_hush != Hush::Off && g_mode == Mode::Off && g_graves.empty()) EnsureLoop();   // the loop puts SkyrimNet back
        if (!Pictures::StudioReady() || !Flag("wcAvatars", true)) return;
        TryShow();   // a window waiting for the box (a message box or a menu was up)
        if (g_mode != Mode::Off || g_asked || g_shown || !g_want.empty()) return;
        // The ask waits for a quiet moment after the load (the load's message boxes pause the game; 1.17.0-style
        // startup notices often do), up to a minute and a half, instead of being dropped when the first check fails.
        // 2.1.5: the base records are read on a worker started in the very tick the ask falls due (15 s after the load), so
        // the ask found them not read yet and was dropped without a word: no ask after a load, ever. It waits for them now
        // (up to two minutes), and says in the log why it does not ask.
        const bool basesReady = g_swept && g_basesRead.load();
        if (g_askAt != Clock::time_point{} && now >= g_askAt && !basesReady && now - g_askAt < 120s) {
            // waiting for the records
        } else if (g_askAt != Clock::time_point{} && now >= g_askAt && (Quiet() || now - g_askAt > 90s)) {
            g_askAt = {};
            const int over = std::clamp(Setting("stAskOver", 10), 1, 500);
            if (!Flag("stAsk", false)) logger::debug("Studio: no ask after the load (the ask is off)");
            else if (!Quiet()) logger::info("Studio: no ask after the load (not a quiet moment in time: a fight, a talk or a menu)");
            else if (!basesReady) logger::info("Studio: no ask after the load (the plugins' records could not be read in time)");
            else if (g_lastAsk != Clock::time_point{} && now - g_lastAsk <= 30min) logger::debug("Studio: no ask after the load (asked less than 30 minutes ago)");
            if (Flag("stAsk", false) && Quiet() && basesReady && (g_lastAsk == Clock::time_point{} || now - g_lastAsk > 30min)) {
                int skipped = 0;
                const auto missing = Missing(&skipped);
                if (static_cast<int>(missing.size()) <= over)
                    logger::info("Studio: {} portrait(s) can be taken ({} cannot); the window asks when more than {} can", missing.size(), skipped, over);
                if (static_cast<int>(missing.size()) > over) {
                    g_lastAsk = now;
                    {
                        std::scoped_lock lock(g_mx);
                        g_rows.clear();
                        g_total = static_cast<int>(missing.size());
                        g_okN = g_skipN = g_failN = 0;
                    }
                    logger::info("Studio: {} portrait(s) can be taken ({} cannot); asking", missing.size(), skipped);
                    ShowWindow("ask");
                    return;
                }
            }
        }
        if (Flag("stBackground", true) && now >= g_nextBackground && Ready() && g_hush == Hush::Off && !UIState::IsOpen()) {
            g_nextBackground = now + 90s;
            auto missing = Missing();
            {   // 2.1.1: someone whose portrait failed this session is not tried again in the background (one was placed and
                // shot every round, the first of the list each time: the same failure five times in twelve minutes)
                std::scoped_lock lock(g_mx);
                std::erase_if(missing, [](const Target& t) {
                    const auto it = g_last.find(Util::Lower(t.name));
                    return it != g_last.end() && it->second.state == "fail";
                });
            }
            if (!missing.empty()) {
                static std::mt19937 rng{ std::random_device{}() };
                std::shuffle(missing.begin(), missing.end(), rng);
                g_queue.assign(missing.begin(), missing.begin() + 1);
                g_mode = Mode::Background;
                EnsureLoop();
            }
        }
    }

    // Oculory_avatars.txt beside the SKSE logs: everyone of the network, where their portrait came from, and the last
    // attempt this session.
    std::string WriteReport()
    {
        auto dir = SKSE::log::log_directory();
        if (!dir) return {};
        const auto path = *dir / "Oculory_avatars.txt";
        std::ostringstream o;
        o << "Oculory " << PLUGIN_VERSION_MAJOR << '.' << PLUGIN_VERSION_MINOR << '.' << PLUGIN_VERSION_PATCH << " avatar report\n";
        const auto pv = Pictures::PhantasmVersion();
        o << "Phantasm: " << (pv ? std::format("{}.{}.{}", pv / 10000, pv / 100 % 100, pv % 100) : std::string("not found")) << "\n";
        o << "Columns: name | group | base form | plugin | race | portrait (real: taken near them; studio: from a copy; sigil: drawn god; emblem: drawn creature; none) | last attempt this session\n\n";
        int counts[5] = {};
        for (const auto& p : WorldChat::Network()) {
            RE::TESNPC* npc = nullptr;
            const auto refusal = Refusal(p, npc);
            auto* base = p.base ? RE::TESForm::LookupByID<RE::TESNPC>(p.base) : nullptr;
            const auto* file = base ? base->GetFile(0) : nullptr;
            std::string race = "?";
            if (base && base->race) race = base->race->GetFormEditorID() && *base->race->GetFormEditorID() ? base->race->GetFormEditorID() : base->race->GetName();
            const auto source = Pictures::AvatarSource(p.name, p.role);
            counts[source == "real" ? 0 : source == "studio" ? 1 : source == "sigil" ? 2 : source == "emblem" ? 3 : 4]++;
            std::string last = "-";
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_last.find(Util::Lower(p.name)); it != g_last.end())
                    last = it->second.state + (it->second.why.empty() ? "" : " (" + it->second.why + ")") + (it->second.ms ? std::format(" {} ms", it->second.ms) : "");
            }
            if (last == "-" && !refusal.empty() && source == "none") last = "cannot: " + refusal;
            o << p.name << " | " << p.group << " | " << (p.base ? Hex(p.base) : std::string("-")) << " | " << (file ? file->GetFilename() : "-") << " | " << race << " | " << source
              << " | " << last << "\n";
        }
        o << "\nTotals: " << counts[0] << " real, " << counts[1] << " studio, " << counts[2] << " sigil, " << counts[3] << " emblem, " << counts[4] << " none\n";
        try {
            std::ofstream(path, std::ios::trunc) << o.str();
        } catch (...) {
            return {};
        }
        logger::info("Studio: avatar report written ({})", path.filename().string());
        return path.string();
    }
}
