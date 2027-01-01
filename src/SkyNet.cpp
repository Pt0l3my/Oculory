#include "Oculory.h"

// SNC:SN-PUBLICAPI-HEADER SNC:SN-EVENT-API: vendored dev-kit headers; the Public* calls this file makes.
#include "PublicAPI.h"

#include <random>
#include <regex>
#include <set>

// SkyrimNet side.
//  - Lines: SN's public event callbacks (its own dialogue, the player's lines, narration, thoughts). Vanilla dialogue
//    events (dialogue_npc / dialogue_background) are left to GameCapture, which reads the game's subtitles directly.
//  - Sending: SkyrimNetApi's Papyrus natives, the same route the old ChatBox took through SN's MinAI bridge:
//    RegisterDialogueToListener (or RegisterDialogue with no one to address) plus TriggerPlayerTTS for the voice.
//    SN exposes no call that runs a line through its own chat overlay, so its @/^/&/slash handling is not
//    available; @Name, /transform and ! (narration) are handled here.

namespace
{
    std::atomic<bool> g_available{ false };
    std::atomic<std::uint32_t> g_lastNpcSpeaker{ 0 };
    std::atomic<std::int64_t> g_lastNpcAt{ 0 };
    std::atomic<bool> g_firstEventLogged{ false };
    std::mutex g_heardMx;
    std::deque<std::pair<std::int64_t, std::string>> g_heard;   // 2.6.5: the last spoken lines around the player, "Lydia: ..."

    constexpr std::uint32_t kPlayerFormId = 0x14;
    constexpr auto kLastSpeakerWindow = 180s;

    // SNC:SN-EVENT-TYPES: SkyrimNet event types the chatbox subscribes to.
    constexpr const char* kTypes[] = {
        "dialogue", "dialogue_player", "dialogue_player_text", "dialogue_player_stt", "dialogue_player_monologue",
        "dialogue_player_telepathy", "dialogue_npc_telepathy", "direct_narration", "narration", "npc_thoughts",
        "player_thoughts",
    };

    // 2.8.4: Official SkyrimNet standard event types (fallback when Data/SKSE/Plugins/SkyrimNet/config/Events.yaml is not present yet).
    constexpr std::tuple<const char*, const char*, const char*> kKnownSnEvents[] = {
        { "active_effect", "Active Effect", "Other" },
        { "activation", "Activation", "Core Actions" },
        { "book_read", "Book Read", "Player Actions" },
        { "cell_attach_detach", "Cell Attach/Detach", "World State" },
        { "combat", "Combat", "Core Actions" },
        { "container_changed", "Container Changed", "World State" },
        { "container_visit", "Container Visit", "Player Actions" },
        { "crime", "Crime", "Core Actions" },
        { "death", "Death", "Core Actions" },
        { "dialogue", "Dialogue", "Dialogue" },
        { "dialogue_player", "Player Dialogue", "Dialogue" },
        { "dialogue_player_text", "Player Dialogue (Text)", "Dialogue" },
        { "dialogue_player_stt", "Player Dialogue (STT)", "Dialogue" },
        { "diary_entry_created", "Diary Entry Created", "Special" },
        { "direct_narration", "Direct Narration", "Special" },
        { "dragon_soul", "Dragon Soul Absorbed", "World State" },
        { "enter_bleedout", "Enter Bleedout", "Core Actions" },
        { "equip", "Equipment Change", "Core Actions" },
        { "hit", "Combat Hit", "Core Actions" },
        { "location_change", "Location Change", "World State" },
        { "lock_changed", "Lock Changed", "Player Actions" },
        { "loot", "Loot Body", "Player Actions" },
        { "mod_event", "Mod Event", "Other" },
        { "notification", "Notification", "Special" },
        { "npc_thoughts", "NPC Thoughts", "Special" },
        { "package_apply", "Package Applied", "AI Packages" },
        { "package_remove", "Package Removed", "AI Packages" },
        { "persistent_generic", "Persistent Generic", "Special" },
        { "pickpocket", "Pickpocket", "Player Actions" },
        { "player_thoughts", "Player Thoughts", "Special" },
        { "quest_objective_state", "Quest Objective State", "World State" },
        { "quest_stage", "Quest Stage", "World State" },
        { "quest_start_stop", "Quest Start/Stop", "World State" },
        { "scene", "Scene", "Scene System" },
        { "scene_action", "Scene Action", "Scene System" },
        { "scene_phase", "Scene Phase", "Scene System" },
        { "sleep_start", "Sleep Start", "Player Actions" },
        { "sleep_stop", "Sleep Stop", "Player Actions" },
        { "spell_cast", "Spell Cast", "Core Actions" },
        { "trade_complete", "Trade Complete", "Player Actions" },
        { "trade_start", "Trade Start", "Player Actions" },
    };

    std::string UnquoteYaml(std::string s)
    {
        s = Util::Trim(s);
        if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
            s = s.substr(1, s.size() - 2);
        }
        return Util::Trim(s);
    }

    std::string PrettyEventName(const std::string& a_type)
    {
        std::string out;
        bool cap = true;
        for (const char c : a_type) {
            if (c == '_' || c == '-') { out += ' '; cap = true; }
            else { out += cap ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c; cap = false; }
        }
        return out;
    }

    std::mutex g_evMx;
    std::map<std::string, SkyNet::EventTypeInfo> g_evCatalog;              // lower-case type -> info (g_evMx)
    std::map<std::string, std::uint64_t> g_triggerSubs;                    // non-core event type -> callbackId (g_evMx)
    std::map<std::string, std::int64_t> g_npcTriggerAt;                    // "fid|type|action" -> steady ms of last trigger (g_evMx)

    bool ActionOn(const json& a_rule, const char* a_key)
    {
        if (!a_rule.is_object() || !a_rule.contains(a_key)) return false;
        const auto& v = a_rule[a_key];
        if (v.is_boolean()) return v.get<bool>();
        if (v.is_object()) return v.value("on", false);
        return false;
    }

    int ActionCooldownSec(const json& a_rule, const char* a_key, int a_defaultSec)
    {
        if (a_rule.is_object() && a_rule.contains(a_key) && a_rule[a_key].is_object()) {
            const auto& v = a_rule[a_key];
            if (v.contains("cd") && v["cd"].is_number()) return std::clamp(static_cast<int>(v["cd"].get<double>()), 0, 600);
        }
        return std::clamp(a_defaultSec, 0, 600);
    }

    bool IsCoreType(const std::string& a_type)
    {
        for (const char* t : kTypes) if (a_type == t) return true;
        return false;
    }

    bool ValidEventType(const std::string& a_type)
    {
        if (a_type.empty() || a_type.size() > 64) return false;
        if (a_type.starts_with("oculory_") || a_type == "*" || a_type == "all" || a_type == "none") return false;
        for (const unsigned char c : a_type) {
            if (!std::isalnum(c) && c != '_' && c != '-' && c != ':' && c != '.') return false;
        }
        return std::isalpha(static_cast<unsigned char>(a_type.front())) != 0;
    }

    void RememberEventType(const std::string& a_raw, const char* a_source, bool a_fired = false,
        const std::string& a_display = {}, const std::string& a_category = {}, std::optional<bool> a_snEnabled = std::nullopt)
    {
        const auto t = Util::Lower(Util::Trim(a_raw));
        if (!ValidEventType(t)) return;
        std::scoped_lock lock(g_evMx);
        auto& info = g_evCatalog[t];
        if (info.type.empty()) {
            info.type = t;
            info.source = a_source;
            info.displayName = a_display.empty() ? PrettyEventName(t) : a_display;
            info.category = a_category.empty() ? "Other" : a_category;
            if (a_snEnabled.has_value()) info.snEnabled = *a_snEnabled;
        } else {
            if (!a_display.empty() && (info.source != "sn" || std::string_view(a_source) == "sn")) info.displayName = a_display;
            if (!a_category.empty() && (info.category == "Other" || info.category.empty() || std::string_view(a_source) == "sn")) info.category = a_category;
            if (a_snEnabled.has_value()) info.snEnabled = *a_snEnabled;
            if (std::string_view(a_source) == "sn") info.source = "sn";
            else if (std::string_view(a_source) == "live" && info.source != "sn") info.source = "live";
        }
        if (a_fired) ++info.seen;
    }

    // Parse SkyrimNet's own Per-Event Settings table (Data/SKSE/Plugins/SkyrimNet/config/Events.yaml), which holds
    // every standard SkyrimNet event and every plugin-registered event schema (with display_name, category, enabled).
    int ParseSkyrimNetEventsYaml(const std::filesystem::path& a_path)
    {
        std::ifstream in(a_path, std::ios::binary);
        if (!in) return 0;
        int added = 0;
        bool inEvents = false;
        std::string curType, curDisp, curCat;
        bool curEn = true;
        const auto flush = [&]() {
            if (curType.empty()) return;
            RememberEventType(curType, "sn", false, curDisp, curCat, curEn);
            ++added;
            curType.clear(); curDisp.clear(); curCat.clear(); curEn = true;
        };
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto trimmed = Util::Trim(line);
            if (trimmed.empty() || trimmed.front() == '#') continue;
            if (!line.empty() && !std::isspace(static_cast<unsigned char>(line.front()))) {
                flush();
                inEvents = trimmed == "events:";
                continue;
            }
            if (!inEvents) continue;
            if (trimmed.starts_with("- event_type:")) {
                flush();
                curType = UnquoteYaml(trimmed.substr(13));
            } else if (trimmed.starts_with("event_type:")) {
                curType = UnquoteYaml(trimmed.substr(11));
            } else if (trimmed.starts_with("display_name:")) {
                curDisp = UnquoteYaml(trimmed.substr(13));
            } else if (trimmed.starts_with("category:")) {
                curCat = UnquoteYaml(trimmed.substr(9));
            } else if (trimmed.starts_with("enabled:")) {
                curEn = Util::Lower(UnquoteYaml(trimmed.substr(8))) != "false";
            }
        }
        flush();
        return added;
    }

    void MaybeTriggerSnEvent(const json& ev);

    std::int64_t SteadyMs()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }

    std::uint64_t U64(const json& j, const char* key)
    {
        if (!j.contains(key)) return 0;
        const auto& v = j[key];
        if (v.is_number_unsigned()) return v.get<std::uint64_t>();
        if (v.is_number_integer()) return static_cast<std::uint64_t>(v.get<std::int64_t>());
        if (v.is_string()) {
            try {
                return std::stoull(v.get<std::string>());
            } catch (...) {}
        }
        return 0;
    }

    std::string Str(const json& j, const char* key)
    {
        if (j.is_object() && j.contains(key) && j[key].is_string()) return j[key].get<std::string>();
        return {};
    }

    // The callback hands "data" over as JSON text, PublicGetRecentEvents as a parsed object; plain text is a line.
    json DataOf(const json& ev)
    {
        if (!ev.contains("data")) return json::object();
        const auto& d = ev["data"];
        if (d.is_object()) return d;
        if (d.is_string()) {
            const auto s = d.get<std::string>();
            try {
                auto parsed = json::parse(s);
                if (parsed.is_object()) return parsed;
            } catch (...) {}
            return { { "text", s } };
        }
        return json::object();
    }

    std::string TextOf(const json& data)
    {
        for (const char* key : { "dialogue", "text", "line", "narration", "message", "thoughts", "thought", "content", "description" }) {
            if (auto s = Str(data, key); !s.empty()) return s;
        }
        return {};
    }

    std::string NameByUuid(std::uint64_t uuid)
    {
        if (!uuid || !PublicGetActorNameByUUID) return {};
        try {
            return PublicGetActorNameByUUID(uuid);
        } catch (...) {
            return {};
        }
    }

    const char* CategoryOf(const std::string& type, bool fromPlayer)
    {
        if (type == "direct_narration" || type == "narration") return Chat::kSnNarration;
        if (type == "npc_thoughts" || type == "player_thoughts") return Chat::kSnThought;
        return fromPlayer ? Chat::kSnPlayer : Chat::kSnNpc;
    }

    // 2.6.5: what you type in the box is known at once, and again when SkyrimNet tells of it: once is enough
    void Hear(const std::string& a_who, const std::string& a_text)
    {
        auto line = a_who + ": " + Util::Utf8Prefix(a_text, 400);
        for (char& c : line) if (c == '\n' || c == '\r') c = ' ';
        std::scoped_lock lock(g_heardMx);
        for (std::size_t i = g_heard.size() > 3 ? g_heard.size() - 3 : 0; i < g_heard.size(); ++i) if (g_heard[i].second == line) return;
        g_heard.emplace_back(SteadyMs(), std::move(line));
        while (g_heard.size() > 12) g_heard.pop_front();
    }

    void Handle(const json& ev, bool old)
    {
        const auto type = Str(ev, "type");
        const auto data = DataOf(ev);
        const auto text = TextOf(data);
        if (text.empty()) return;
        if (!old) SkyNet::Passed(1);

        const std::uint64_t originUuid = std::max(U64(ev, "originatingActorUUID"), U64(ev, "originatingActor"));
        const std::uint64_t targetUuid = std::max(U64(ev, "targetActorUUID"), U64(ev, "targetActor"));
        std::uint32_t origin = static_cast<std::uint32_t>(U64(ev, "originatingActorFormId"));
        if (!origin && originUuid && PublicUUIDToFormID) origin = PublicUUIDToFormID(originUuid);

        const bool fromPlayer = origin == kPlayerFormId || type.starts_with("dialogue_player") || type == "player_thoughts";

        std::string speaker = Str(data, "speaker");
        if (speaker.empty()) speaker = Str(ev, "originatingActorName");
        if (speaker.empty()) speaker = NameByUuid(originUuid);

        std::string target = Str(data, "listener");
        if (target.empty()) target = Str(ev, "targetActorName");
        if (target.empty()) target = NameByUuid(targetUuid);

        const char* cat = CategoryOf(type, fromPlayer);
        if (!old && !g_firstEventLogged.exchange(true)) {
            logger::info("SkyrimNet events are arriving (first: '{}')", type);
        }
        logger::debug("SN {}{}: [{}] {} -> {}: {} chars", old ? "history " : "", type, cat, speaker.empty() ? "-" : speaker,
            target.empty() ? "-" : target, text.size());
        if (!old && origin && (type == "dialogue" || type.starts_with("dialogue_player"))) {   // 2.1.7: who is in a talk now
            const auto listenerFid = targetUuid && PublicUUIDToFormID ? PublicUUIDToFormID(targetUuid) : 0;
            Sandbox::Spoke(origin, listenerFid, text);
            ShowPhone::Spoke(origin, listenerFid, text);
        }
        if (!old && type.starts_with("dialogue")) Hear(fromPlayer ? Util::PlayerName() : speaker, text);
        if (!old && origin && !fromPlayer && type == "dialogue") Shorts::Heard(origin, text);   // 2.1.0: a short's words
        if (std::string_view(cat) == Chat::kSnNpc && origin && !old) {
            g_lastNpcSpeaker = origin;
            g_lastNpcAt = SteadyMs();
        }
        // 2.1.4 (Who knows whom): two NPCs talking have met in person (a talk read back on load counts once); only people
        // Oculory knows by name (unique NPCs), not "Whiterun Guard"
        if (std::string_view(cat) == Chat::kSnNpc && !speaker.empty() && !target.empty()) {
            if (const auto on = Config::Get("wcFamiliarity"); on.is_boolean() && on.get<bool>() && WorldChat::Who(speaker).base && WorldChat::Who(target).base) {
                Familiarity::NoteTalk(speaker, target, old);
            }
        }
        Chat::Add(cat, speaker, text, target, old);
        if (!old) MaybeTriggerSnEvent(ev);
    }

    void MaybeTriggerSnEvent(const json& ev)
    {
        const auto type = Util::Lower(Util::Trim(Str(ev, "type")));
        if (!ValidEventType(type)) return;
        RememberEventType(type, "live", true);

        const auto masterOn = Config::Get("snEventTriggers");
        if (masterOn.is_boolean() && !masterOn.get<bool>()) return;
        if (!WorldChat::Enabled()) return;

        const auto actionsCfg = Config::Get("snEventActions");
        if (!actionsCfg.is_object() || !actionsCfg.contains(type) || !actionsCfg[type].is_object()) return;
        const auto& rule = actionsCfg[type];
        std::vector<std::string> enabled;
        for (const char* k : { "photo", "selfie", "short", "meme", "chat" }) {
            if (ActionOn(rule, k)) enabled.emplace_back(k);
        }
        if (enabled.empty()) return;

        const auto chanceVal = Config::Get("snEventChance");
        const int chance = chanceVal.is_number() ? std::clamp(static_cast<int>(chanceVal.get<double>()), 1, 100) : 100;
        static thread_local std::mt19937 rng{ std::random_device{}() };
        if (chance < 100 && std::uniform_int_distribution<int>(1, 100)(rng) > chance) return;

        const std::string chosen = enabled[std::uniform_int_distribution<std::size_t>(0, enabled.size() - 1)(rng)];
        const auto data = DataOf(ev);
        const auto snippet = Util::Utf8Prefix(TextOf(data), 180);

        const std::uint64_t originUuid = std::max(U64(ev, "originatingActorUUID"), U64(ev, "originatingActor"));
        const std::uint64_t targetUuid = std::max(U64(ev, "targetActorUUID"), U64(ev, "targetActor"));
        std::uint32_t originFid = static_cast<std::uint32_t>(U64(ev, "originatingActorFormId"));
        if (!originFid && originUuid && PublicUUIDToFormID) originFid = PublicUUIDToFormID(originUuid);
        std::uint32_t targetFid = static_cast<std::uint32_t>(U64(ev, "targetActorFormId"));
        if (!targetFid && targetUuid && PublicUUIDToFormID) targetFid = PublicUUIDToFormID(targetUuid);

        const auto cdVal = Config::Get("snEventCooldown");
        const int defaultCd = cdVal.is_number() ? std::clamp(static_cast<int>(cdVal.get<double>()), 0, 600) : 45;
        const std::int64_t cooldownMs = static_cast<std::int64_t>(ActionCooldownSec(rule, chosen.c_str(), defaultCd)) * 1000;

        Util::RunOnGameThread([type, chosen, snippet, originFid, targetFid, cooldownMs]() {
            const auto usableNpc = [](RE::Actor* a) {
                return a && !Util::Gone(a) && !a->IsPlayerRef() && !a->IsDead() && a->Is3DLoaded() && !a->IsChild() && !a->IsInCombat();
            };
            RE::Actor* actor = originFid ? RE::TESForm::LookupByID<RE::Actor>(originFid) : nullptr;
            if (!usableNpc(actor)) {
                actor = targetFid ? RE::TESForm::LookupByID<RE::Actor>(targetFid) : nullptr;
            }
            if (!usableNpc(actor)) {
                // Player-originated event: pick the nearest free loaded NPC of the World chat channel who witnessed it.
                const auto wanted = WorldChat::Wanted();
                auto* player = RE::PlayerCharacter::GetSingleton();
                auto* lists = RE::ProcessLists::GetSingleton();
                float bestD = 2200.0f;
                if (player && lists) {
                    for (auto& h : lists->highActorHandles) {
                        auto ptr = h.get();
                        auto* cand = ptr.get();
                        if (!usableNpc(cand)) continue;
                        const char* raw = cand->GetDisplayFullName();
                        if (!raw || !*raw) continue;
                        if (!wanted.contains(Util::Lower(Util::GameText(raw)))) continue;
                        const float d = cand->GetPosition().GetDistance(player->GetPosition());
                        if (d < bestD) { bestD = d; actor = cand; }
                    }
                }
            }
            if (!usableNpc(actor)) return;

            const auto nowMs = SteadyMs();
            const std::string cdKey = std::format("{:08X}|{}|{}", actor->GetFormID(), type, chosen);
            {
                std::scoped_lock lock(g_evMx);
                auto& last = g_npcTriggerAt[cdKey];
                if (cooldownMs > 0 && last > 0 && nowMs - last < cooldownMs) return;
                last = nowMs;
            }

            const char* rawName = actor->GetDisplayFullName();
            const std::string npcName = rawName && *rawName ? Util::GameText(rawName) : std::string{};
            if (npcName.empty()) return;

            std::string subjectHint;
            if (targetFid && targetFid != actor->GetFormID()) {
                if (auto* t = RE::TESForm::LookupByID<RE::Actor>(targetFid); t && t->Is3DLoaded()) {
                    const char* tn = t->GetDisplayFullName();
                    if (tn && *tn) subjectHint = Util::GameText(tn);
                }
            }
            const std::string place = Eyes::Place(actor);
            const std::string summary = snippet.empty()
                ? std::format("{} just had a '{}' event{}", npcName, type, place.empty() ? "" : " at " + place)
                : std::format("{} ({}{}): {}", npcName, type, place.empty() ? "" : " at " + place, snippet);

            logger::info("SN Event Trigger: '{}' -> {} performs '{}' ({})", type, npcName, chosen, snippet.empty() ? place : snippet.substr(0, 80));
            if (chosen == "photo") {
                WorldChat::NoteSnEvent(summary);
                Selfies::Ask(actor, true, subjectHint, true, "");
            } else if (chosen == "selfie") {
                WorldChat::NoteSnEvent(summary);
                Selfies::Ask(actor, false, subjectHint, true, "");
            } else if (chosen == "short") {
                WorldChat::NoteSnEvent(summary);
                if (!Shorts::Film(actor)) WorldChat::TriggerSnEvent(npcName, "chat", type, summary);
            } else if (chosen == "meme") {
                WorldChat::TriggerSnEvent(npcName, "meme", type, summary);
            } else {
                WorldChat::TriggerSnEvent(npcName, "chat", type, summary);
            }
        });
    }

    std::string TypesCsv()
    {
        std::string csv;
        for (const char* t : kTypes) {
            if (!csv.empty()) csv += ',';
            csv += t;
        }
        return csv;
    }

    // Receives a SkyrimNetApi function's int result (0 = success, 1 = failure) when the Papyrus call finishes.
    class ResultLogger final : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit ResultLogger(std::string fn) : _fn(std::move(fn)) {}

        void operator()(RE::BSScript::Variable a_result) override
        {
            if (a_result.IsInt() && a_result.GetSInt() == 0) {
                logger::debug("SkyrimNetApi.{} -> accepted", _fn);
                return;
            }
            const int code = a_result.IsInt() ? a_result.GetSInt() : -1;
            logger::warn("SkyrimNetApi.{} -> refused (returned {})", _fn, code);
            Chat::System("SkyrimNet did not accept that (" + _fn + ").");
        }

        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

    private:
        std::string _fn;
    };

    // Calls a global native on SkyrimNetApi. Arguments must be prvalues (Actor* / BSFixedString). The VM copies them
    // into the call while queueing it; the small argument object is left to the VM, as CommonLib code usually does.
    template <class... Args>
    void CallApi(const char* fn, Args&&... args)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) {
            logger::warn("SkyrimNetApi.{}: Papyrus VM not available", fn);
            return;
        }
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new ResultLogger(fn));
        auto* fnArgs = RE::MakeFunctionArguments(std::forward<Args>(args)...);
        if (!vm->DispatchStaticCall("SkyrimNetApi", fn, fnArgs, callback)) {
            logger::warn("SkyrimNetApi.{} could not be dispatched (is SkyrimNetApi.pex installed?)", fn);
            Chat::System(std::string("Could not reach SkyrimNet (") + fn + ").");
        } else {
            logger::debug("SkyrimNetApi.{} dispatched", fn);
        }
    }

    std::string Describe(RE::Actor* actor)
    {
        if (!actor) return "nobody";
        const char* n = actor->GetDisplayFullName();
        return fmt::format("{} ({:08X})", n ? n : "?", actor->GetFormID());
    }

    bool Usable(RE::Actor* actor, float maxDist)
    {
        return !Util::Gone(actor) && !actor->IsPlayerRef() && actor->Is3DLoaded() && !actor->IsDead() &&
               Util::DistanceToPlayer(actor) <= maxDist;
    }

    std::vector<RE::Actor*> NearbyActors(float maxDist)
    {
        std::vector<std::pair<float, RE::Actor*>> found;
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& handle : lists->highActorHandles) {
                auto ptr = handle.get();
                auto* actor = ptr.get();
                if (!Usable(actor, maxDist)) continue;
                const char* name = actor->GetDisplayFullName();
                if (!name || !*name) continue;
                found.emplace_back(Util::DistanceToPlayer(actor), actor);
            }
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<RE::Actor*> out;
        for (auto& [d, a] : found) out.push_back(a);
        return out;
    }

    // "@Ulfric Stormcloak hello": the longest nearby name the text starts with; else a nearby name that starts with
    // the first word ("@ulf hello"). Returns the actor and the rest of the line.
    std::pair<RE::Actor*, std::string> ResolveAt(const std::string& afterAt)
    {
        const auto actors = NearbyActors(Config::TargetMaxDistance());
        const auto lower = Util::Lower(afterAt);
        RE::Actor* best = nullptr;
        std::size_t bestLen = 0;
        for (auto* a : actors) {
            const auto name = Util::Lower(a->GetDisplayFullName());
            if (name.size() > bestLen && lower.starts_with(name) && (lower.size() == name.size() || lower[name.size()] == ' ')) {
                best = a;
                bestLen = name.size();
            }
        }
        if (best) return { best, Util::Trim(std::string_view(afterAt).substr(bestLen)) };

        const auto space = lower.find(' ');
        const auto word = lower.substr(0, space);
        if (word.empty()) return { nullptr, {} };
        for (auto* a : actors) {   // nearest first
            if (Util::Lower(a->GetDisplayFullName()).starts_with(word)) {
                return { a, space == std::string::npos ? std::string() : Util::Trim(std::string_view(afterAt).substr(space)) };
            }
        }
        return { nullptr, {} };
    }

    RE::Actor* CrosshairActor()
    {
        auto* pick = RE::CrosshairPickData::GetSingleton();
        if (!pick) return nullptr;
        auto ref = pick->GetActiveTarget().get();
        auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
        return Usable(actor, Config::TargetMaxDistance()) ? actor : nullptr;
    }

    RE::Actor* LastSpeaker()
    {
        const auto id = g_lastNpcSpeaker.load();
        if (!id || SteadyMs() - g_lastNpcAt.load() > std::chrono::duration_cast<std::chrono::milliseconds>(kLastSpeakerWindow).count()) {
            return nullptr;
        }
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
        return Usable(actor, Config::TargetMaxDistance()) ? actor : nullptr;
    }

    std::string After(const std::string& text, std::size_t n) { return Util::Trim(std::string_view(text).substr(std::min(n, text.size()))); }
}

namespace SkyNet
{
    void Init()
    {
        if (!FindFunctions() || !PublicGetVersion) {
            logger::info("SkyrimNet not found: SN lines and sending are off");
            return;
        }
        const int version = PublicGetVersion();
        logger::info("SkyrimNet API v{}", version);
        if (version < 5 || !PublicRegisterEventCallback) {
            logger::warn("SkyrimNet API v{} has no event callbacks (needs 5+)", version);
        } else {
            for (const char* type : kTypes) {
                const auto id = PublicRegisterEventCallback(type, [](const char* text) {
                    if (!text) return;
                    try {
                        Handle(json::parse(text), false);
                    } catch (const std::exception& e) {
                        logger::warn("SN event not readable: {}", e.what());
                    }
                });
                if (!id) logger::warn("SN refused a callback for '{}'", type);
            }
        }
        g_available = true;
        ScanEventTypes();
        SyncEventTriggers();
    }

    void ScanEventTypes()
    {
        if (const auto cfg = Config::Get("snEventActions"); cfg.is_object()) {
            for (const auto& [k, v] : cfg.items()) RememberEventType(k, "custom");
        }
        Util::Spawn("SkyNet: scan event types", []() {
            const int fromYaml = ParseSkyrimNetEventsYaml("Data/SKSE/Plugins/SkyrimNet/config/Events.yaml");
            if (fromYaml > 0) {
                logger::info("SN Events: loaded {} registered event type(s) from SkyrimNet config/Events.yaml", fromYaml);
            } else {
                // Fallback when SkyrimNet hasn't written Events.yaml yet
                for (const auto& [t, disp, cat] : kKnownSnEvents) RememberEventType(t, "builtin", false, disp, cat);
            }
            if (g_available.load() && PublicGetRecentEvents) {
                try {
                    const auto raw = PublicGetRecentEvents(0, 300, "");
                    const auto arr = json::parse(raw, nullptr, false);
                    if (arr.is_array()) {
                        for (const auto& ev : arr) {
                            if (const auto t = Str(ev, "type"); !t.empty()) RememberEventType(t, "live");
                        }
                    }
                } catch (...) {}
            }
            SyncEventTriggers();
        });
    }

    std::vector<EventTypeInfo> EventTypes()
    {
        std::vector<EventTypeInfo> out;
        {
            std::scoped_lock lock(g_evMx);
            if (g_evCatalog.empty()) {
                for (const auto& [t, disp, cat] : kKnownSnEvents) {
                    g_evCatalog[t] = { t, disp, cat, "builtin", true, 0 };
                }
            }
            out.reserve(g_evCatalog.size());
            for (const auto& [k, info] : g_evCatalog) out.push_back(info);
        }
        return out;
    }

    void AddCustomEventType(const std::string& a_type)
    {
        RememberEventType(a_type, "custom");
        SyncEventTriggers();
    }

    void SyncEventTriggers()
    {
        if (!g_available.load() || !PublicRegisterEventCallback) return;
        const auto cfg = Config::Get("snEventActions");
        std::set<std::string> want;
        if (cfg.is_object()) {
            for (const auto& [k, rule] : cfg.items()) {
                if (!rule.is_object()) continue;
                const bool any = ActionOn(rule, "photo") || ActionOn(rule, "selfie") || ActionOn(rule, "short") ||
                                 ActionOn(rule, "meme") || ActionOn(rule, "chat");
                const auto low = Util::Lower(Util::Trim(k));
                if (any && ValidEventType(low) && !IsCoreType(low)) want.insert(low);
            }
        }
        std::vector<std::string> toAdd;
        std::vector<std::pair<std::string, std::uint64_t>> toRemove;
        {
            std::scoped_lock lock(g_evMx);
            for (const auto& t : want) {
                if (!g_triggerSubs.contains(t)) toAdd.push_back(t);
            }
            for (const auto& [t, id] : g_triggerSubs) {
                if (!want.contains(t)) toRemove.emplace_back(t, id);
            }
        }
        for (const auto& [t, id] : toRemove) {
            if (PublicUnregisterEventCallback && id) PublicUnregisterEventCallback(id);
            std::scoped_lock lock(g_evMx);
            g_triggerSubs.erase(t);
        }
        for (const auto& t : toAdd) {
            const auto id = PublicRegisterEventCallback(t.c_str(), [](const char* text) {
                if (!text) return;
                try {
                    MaybeTriggerSnEvent(json::parse(text));
                } catch (const std::exception& e) {
                    logger::warn("SN event trigger not readable: {}", e.what());
                }
            });
            if (id) {
                std::scoped_lock lock(g_evMx);
                g_triggerSubs[t] = id;
                logger::info("SN Event Trigger: subscribed to '{}'", t);
            } else {
                logger::warn("SN Event Trigger: SkyrimNet refused callback for '{}'", t);
            }
        }
    }

    bool Available() { return g_available.load(); }

    std::uint32_t Passed(std::uint32_t a_add)
    {
        static std::atomic<std::uint32_t> s_n{ 0 };
        return s_n.fetch_add(a_add) + a_add;
    }
    void ForgetHeard()
    {
        std::scoped_lock lock(g_heardMx);
        g_heard.clear();
    }
    std::string Heard(std::size_t a_lines)
    {
        std::scoped_lock lock(g_heardMx);
        std::string out;
        const auto now = SteadyMs();
        for (std::size_t i = g_heard.size() > a_lines ? g_heard.size() - a_lines : 0; i < g_heard.size(); ++i) {
            if (now - g_heard[i].first < 10 * 60 * 1000) out += g_heard[i].second + "\n";
        }
        return out;
    }

    void Prefill()
    {
        if (!g_available.load() || !Config::PrefillHistory() || !PublicGetRecentEvents) return;
        Util::Spawn("SkyNet.cpp:302 worker", []() {
            for (int i = 0; i < 40; ++i) {
                if (!PublicIsMemorySystemReady || PublicIsMemorySystemReady()) break;
                std::this_thread::sleep_for(500ms);
            }
            try {
                const auto text = PublicGetRecentEvents(0, Config::PrefillCount(), TypesCsv().c_str());
                auto arr = json::parse(text);
                if (!arr.is_array()) return;
                std::vector<json> events(arr.begin(), arr.end());
                std::sort(events.begin(), events.end(), [](const json& a, const json& b) { return U64(a, "id") < U64(b, "id"); });
                for (const auto& ev : events) Handle(ev, true);
            } catch (const std::exception& e) {
                logger::warn("SN history not readable: {}", e.what());
            }
            ScanEventTypes();
        });
    }

    void HandleInput(const std::string& raw)
    {
        const auto text = Util::Trim(raw);
        if (text.empty()) return;
        if (!g_available.load()) {
            Chat::System("SkyrimNet was not found, so nothing was sent.");
            return;
        }
        const auto lower = Util::Lower(text);

        if (lower.starts_with("/transform ")) {
            logger::debug("Send: /transform, {} chars", After(text, 11).size());
            CallApi("TransformDialogue", RE::BSFixedString(After(text, 11)));
            return;
        }
        if (lower.starts_with("/narrate ") || text.starts_with('!')) {
            const auto line = text.starts_with('!') ? After(text, 1) : After(text, 9);
            if (line.empty()) return;
            logger::debug("Send: narration, {} chars", line.size());
            CallApi("DirectNarration", RE::BSFixedString(line), static_cast<RE::Actor*>(nullptr), static_cast<RE::Actor*>(nullptr));
            return;
        }

        std::string line = text;
        RE::Actor* target = nullptr;
        const char* how = "none: SkyrimNet picks";
        if (text.starts_with('@')) {
            auto [actor, rest] = ResolveAt(text.substr(1));
            if (!actor) {
                logger::debug("Send: '@' name not found nearby");
                Chat::System("No one by that name is close enough to hear you.");
                return;
            }
            target = actor;
            how = "@name";
            line = rest;
            if (line.empty()) return;
        }
        if (!target) {
            target = CrosshairActor();
            if (target) how = "crosshair";
        }
        if (!target) {
            target = LastSpeaker();
            if (target) how = "last speaker";
        }
        logger::debug("Send: say, {} chars, target {} [{}], playerTTS {}", line.size(), Describe(target), how, Config::PlayerTTS());

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return;
        Hear(Util::PlayerName(), line);

        if (Config::PlayerTTS()) {
            CallApi("TriggerPlayerTTS", RE::BSFixedString(line));
        }
        if (target) {
            CallApi("RegisterDialogueToListener", static_cast<RE::Actor*>(player), static_cast<RE::Actor*>(target), RE::BSFixedString(line));
        } else {
            CallApi("RegisterDialogue", static_cast<RE::Actor*>(player), RE::BSFixedString(line));
        }
        Chat::Add(Chat::kSnPlayer, Util::PlayerName(), line, target ? target->GetDisplayFullName() : "");
    }

    std::vector<std::string> NearbyNames()
    {
        std::vector<std::string> names;
        std::unordered_set<std::string> seen;
        for (auto* a : NearbyActors(Config::TargetMaxDistance())) {
            std::string n = a->GetDisplayFullName();
            if (seen.insert(n).second) names.push_back(std::move(n));
            if (names.size() >= 24) break;
        }
        return names;
    }
}
