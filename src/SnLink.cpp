#include "Oculory.h"

#include <set>
#include "PublicAPI.h"

#include <map>

// SNC:SN-SYNC SkyrimNet, detected and followed (2.1.4).
//  - At start (kDataLoaded, after SkyNet::Init) Oculory looks at what SkyrimNet there is: its version and API, which of
//    its calls Oculory uses are there (the menu's SkyrimNet tab lists them), and logs it.
//  - SkyrimNet's own settings page for Oculory (Settings > Plugins > Oculory, from settings/Oculory.yaml) has the
//    SkyrimNet-facing switches too: events, recall, who knows whom in talks, keeping in step with its history... A
//    value changed there is applied to Oculory's own setting (snApplyPlugin): on the first look only noted, so an older
//    choice made in Oculory's menu stands; after that, whenever it changes there (in the game, or between games).
//  - Oculory's LLM row: SkyrimNet refuses requests on a row with no model ("Model name is required"), and every turn
//    failed. With snRowFallback on, the first such failure makes Oculory send on SkyrimNet's default model instead for
//    the rest of the game, and the menu says so (choose a model for oculory_network to use the row again).

namespace
{
    struct Link
    {
        const char* path;      // in SkyrimNet's plugin config (Oculory.yaml's schema)
        const char* key;       // Oculory's setting
        char type;             // 'b' a switch, 'i' a whole number
    };
    constexpr Link kLinks[] = {
        { "oculory.events", "snEvents", 'b' },
        { "oculory.eventsPosts", "snEventsPosts", 'b' },
        { "oculory.eventsDevice", "snEventsDevice", 'b' },
        { "oculory.eventsPictures", "snEventsPictures", 'b' },
        { "oculory.eventsShorts", "snEventsShorts", 'b' },
        { "oculory.eventsFriends", "snEventsFriends", 'b' },
        { "oculory.sync", "snSync", 'b' },
        { "oculory.recall", "wcRecall", 'b' },
        { "oculory.smart", "snSmart", 'b' },
        { "oculory.smartBack", "snSmartBack", 'i' },
        { "oculory.ties", "wcTiesInTalks", 'b' },
        { "oculory.page", "wcPageInTalks", 'b' },
        { "oculory.familiarity", "wcFamiliarity", 'b' },
        { "oculory.talkChance", "wcTalkChance", 'i' },
        { "oculory.askedToPost", "wcAsked", 'b' },
        { "oculory.friends", "sbFriends", 'b' },
    };

    std::mutex g_mx;
    std::atomic<bool> g_fallback{ false };
    std::string g_fallbackWhy, g_applied;   // under g_mx
    int g_version = 0;
    bool g_detected = false;

    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }

    // One pass over SkyrimNet's plugin settings for Oculory. Game thread or worker (Config is thread-safe).
    void Follow(bool a_first)
    {
        if (!PublicGetPluginConfigValue || !Flag("snApplyPlugin", true)) return;
        auto seen = Config::Get("snPluginSeen");
        if (!seen.is_object()) seen = json::object();
        bool changedSeen = false;
        std::vector<std::string> applied;
        for (const auto& l : kLinks) {
            std::string raw;
            try {
                raw = Util::Trim(PublicGetPluginConfigValue("Oculory", l.path, ""));
            } catch (...) {
                continue;
            }
            if (raw.empty()) continue;   // not set there
            const auto low = Util::Lower(raw);
            json value;
            if (l.type == 'b') {
                if (low == "true" || low == "1" || low == "yes" || low == "on") value = true;
                else if (low == "false" || low == "0" || low == "no" || low == "off") value = false;
                else continue;
            } else {
                try {
                    value = std::stoi(raw);
                } catch (...) {
                    continue;
                }
            }
            const auto before = seen.find(l.path);
            if (before != seen.end() && *before == value) continue;   // unchanged there since last looked
            seen[l.path] = value;
            changedSeen = true;
            if (a_first && before == seen.end()) continue;            // the first look only notes it
            if (Config::Get(l.key) != value) {
                Config::Set(l.key, value);
                applied.push_back(std::string(l.key) + " = " + value.dump());
            }
        }
        if (changedSeen) Config::Set("snPluginSeen", seen);
        if (!applied.empty()) {
            std::string list;
            for (const auto& a : applied) list += (list.empty() ? "" : ", ") + a;
            logger::info("SkyrimNet: Oculory's settings changed on SkyrimNet's page, applied: {}", list);
            std::scoped_lock lock(g_mx);
            g_applied = list;
        }
    }
}

namespace SnLink
{
    void Init()
    {
        g_detected = SkyNet::Available();
        g_version = g_detected && PublicGetVersion ? PublicGetVersion() : 0;
        if (!g_detected) {
            logger::info("SkyrimNet: not found; Oculory's SkyrimNet parts (World chat's turns, events, recall, talks) wait for it");
            return;
        }
        logger::info("SkyrimNet: API {} found; events {}, timeline {}, save ID {}, plugin settings {}, decorators {}", g_version,
            PublicRegisterEventSchema ? "yes" : "no", PublicGetTimelineState ? "yes" : "no", PublicGetSaveUniqueID ? "yes" : "no",
            PublicGetPluginConfigValue ? "yes" : "no", PublicRegisterDecoratorArgs ? "yes" : "no");
        Follow(true);
    }

    void Tick()
    {
        static auto s_next = std::chrono::steady_clock::time_point{};
        const auto now = std::chrono::steady_clock::now();
        if (now < s_next) return;
        if (!g_detected) {   // SkyrimNet is optional: found later (its API ready after the game started), it is taken up then
            s_next = now + std::chrono::seconds(30);
            if (SkyNet::Available()) {
                Init();
                OcEvents::Init();
            }
            return;
        }
        s_next = now + std::chrono::seconds(10);
        Util::Spawn("SkyrimNet: its plugin settings for Oculory", []() { Follow(false); });
    }

    std::string Row()
    {
        const auto v = Config::Get("wcVariant");
        auto row = v.is_string() ? Util::Trim(v.get<std::string>()) : std::string{};
        if (!row.empty()) return row;                                   // the row chosen in the menu
        if (g_fallback.load() && Flag("snRowFallback", true)) return {};   // SkyrimNet's default model
        return "oculory_network";
    }

    // 2.1.5: a row of its own for one kind of turn (wcReactVariant: the reactions), else Oculory's row. A row of its own
    // that turns out to have no model is left for the rest of the game.
    std::set<std::string> g_ownDead;   // g_mx
    std::string Row(const char* a_own)
    {
        const auto v = a_own ? Config::Get(a_own) : json{};
        auto row = v.is_string() ? Util::Trim(v.get<std::string>()) : std::string{};
        if (!row.empty()) {
            std::scoped_lock lock(g_mx);
            if (!g_ownDead.contains(row)) return row;
        }
        return Row();
    }

    void RowFailed(const std::string& a_error, const char* a_own)
    {
        const auto v = a_own ? Config::Get(a_own) : json{};
        const auto row = v.is_string() ? Util::Trim(v.get<std::string>()) : std::string{};
        const auto low = Util::Lower(a_error);
        if (!row.empty() && (low.find("model name is required") != std::string::npos || low.find("no model") != std::string::npos)) {
            {
                std::scoped_lock lock(g_mx);
                if (!g_ownDead.insert(row).second) return;
            }
            logger::warn("SkyrimNet: the row '{}' ({}) has no model; those turns go on Oculory's row for the rest of the game", row, a_own);
            Chat::System("The LLM row '" + row + "' set for Oculory's reactions has no model in SkyrimNet, so they go on Oculory's own row for now.");
            return;
        }
        RowFailed(a_error);
    }

    void RowFailed(const std::string& a_error)
    {
        const auto low = Util::Lower(a_error);
        if (low.find("model name is required") == std::string::npos && low.find("no model") == std::string::npos) return;
        if (!Flag("snRowFallback", true) || !Util::Trim(Config::Get("wcVariant").is_string() ? Config::Get("wcVariant").get<std::string>() : std::string{}).empty()) return;
        if (g_fallback.exchange(true)) return;
        logger::warn("SkyrimNet: Oculory's row (oculory_network) has no model; Oculory sends on SkyrimNet's default model for the rest of the game");
        {
            std::scoped_lock lock(g_mx);
            g_fallbackWhy = Util::Utf8Prefix(a_error, 160);
        }
        Chat::System("Oculory's LLM row (oculory_network) has no model in SkyrimNet, so Oculory uses SkyrimNet's default model for now. Choose a model for oculory_network on SkyrimNet's AI > LLMs page to give Oculory its own.");
    }

    bool Fallback() { return g_fallback.load(); }

    json Status()
    {
        json out = { { "detected", g_detected }, { "version", g_version }, { "row", Row().empty() ? std::string("SkyrimNet's default model") : Row() },
            { "fallback", g_fallback.load() } };
        if (g_detected) {
            out["memory"] = PublicIsMemorySystemReady ? PublicIsMemorySystemReady() : false;
            out["timeline"] = PublicGetTimelineState ? PublicGetTimelineState() : -1;
            out["calls"] = { { "events", PublicRegisterEventSchema != nullptr }, { "timeline", PublicGetTimelineState != nullptr },
                { "saveId", PublicGetSaveUniqueID != nullptr }, { "plugin", PublicGetPluginConfigValue != nullptr },
                { "decorators", PublicRegisterDecoratorArgs != nullptr }, { "pairs", PublicGetEventPairCounts != nullptr },
                { "actions", PublicRegisterNativeActionHandler != nullptr } };
        }
        std::scoped_lock lock(g_mx);
        out["fallbackWhy"] = g_fallbackWhy;
        out["applied"] = g_applied;
        return out;
    }
}
