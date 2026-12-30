#include "Oculory.h"
#include "PublicAPI.h"
#include "RecallCore.h"

#include <deque>
#include <map>
#include <unordered_set>

// SkyrimNet events for what people do on Oculory (2.1.4). Each is an event of Oculory's own type, "oculory_activity",
// stored in SkyrimNet's history and memories of those near it (and the player's), so a talk afterwards knows that
// Lydia just posted in World chat, that Serana took a selfie on the steps, that Mjoll filmed a short: posting (World
// chat, whispers with the player, party and faction chat), using the device (reading the channel, looking through
// SkyBook, the Flare shop), pictures (selfies and photos kept), SkyTube shorts, and SkyBook friends.
//  - Only for someone in the loaded world (SkyrimNet ignores the rest), and the player.
//  - Nobody reacts to them on their own (the type's allowReaction is off): they are what people know, not cues to
//    speak (World chat's "Posts come up in talk" is that).
//  - Using the device at most once in three minutes per person, posts once in twenty seconds, so the history isn't
//    full of them. A whisper is heard only by the two.
//  - 2.1.7: why someone stopped: "interrupted" (something or someone made them: a fight and with whom, being asked
//    to for a talk, a telling-off, a fall, an alarm) and "putaway" (their own choice: sleep, work, a swim, a ride, sneaking, a
//    weapon in hand, seeing another told off). Written by Sandbox::NoteStop. The same reason for the same person at most
//    once in two minutes.
//  - Settings: snEvents, and one per kind (snEventsPosts, snEventsDevice, snEventsPictures, snEventsShorts,
//    snEventsFriends, snEventsInterrupted, snEventsPutAway).
//  - 2.6.5 (snSmart): scrolling and browsing leave no event (prompts get what people do on the device live), nor does putting
//    it away for no reason that has to do with anybody.

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr auto kType = "oculory_activity";
    std::atomic<bool> g_ready{ false };
    std::mutex g_mx;
    std::map<std::pair<RE::FormID, std::string>, Clock::time_point> g_last;

    // 2.6.5: which post went into whose history, and how many events have come since: what is told there is not told again
    // in the recall of a talk.
    struct Told
    {
        std::uint64_t post = 0;
        std::vector<std::uint32_t> who;
        std::uint32_t at = 0;            // SkyNet::Passed then
        Clock::time_point when{};
    };
    std::mutex g_toldMx;
    std::deque<Told> g_told;
    constexpr std::uint32_t kLately = 25, kWhile = 150;   // a talk's prompt holds some forty of them, a memory's up to a few hundred; other mods' events are not counted here
    void Tell(std::uint64_t a_post, std::vector<std::uint32_t> a_who, std::uint32_t a_at)
    {
        if (!a_post || a_who.empty()) return;
        std::scoped_lock lock(g_toldMx);
        g_told.push_back({ a_post, std::move(a_who), a_at, Clock::now() });
        while (g_told.size() > 400) g_told.pop_front();
    }

    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    const char* KindKey(const std::string& a_kind)
    {
        if (a_kind == "post" || a_kind == "whisper") return "snEventsPosts";
        if (a_kind == "device") return "snEventsDevice";
        if (a_kind == "curse") return "snEventsCurses";
        if (a_kind == "picture") return "snEventsPictures";
        if (a_kind == "short") return "snEventsShorts";
        if (a_kind == "friends") return "snEventsFriends";
        if (a_kind == "interrupted" || a_kind == "refused") return "snEventsInterrupted";
        if (a_kind == "putaway") return "snEventsPutAway";
        return nullptr;
    }
    std::chrono::seconds Gap(const std::string& a_kind)
    {
        if (a_kind == "device") return std::chrono::seconds(180);
        if (a_kind == "post") return std::chrono::seconds(20);
        return std::chrono::seconds(0);
    }
}

namespace OcEvents
{
    void Init()
    {
        if (g_ready.load() || !PublicRegisterEventSchema) return;
        g_ready = PublicRegisterEventSchema(kType, "Oculory activity",
            "Something a character did on their resonator (Oculory): posted in World chat, read the channel, took a selfie or a photo, filmed a "
            "SkyTube short, made friends on SkyBook, was interrupted on it and by whom, chose to put it away and why, or refused to",
            R"json([{"name":"data","type":0,"required":true,"description":"What they did"}])json",
            R"json({"recent_events":"{{data}} ({{time_desc}})","raw":"{{data}}","compact":"{{data}}","verbose":"{{data}}"})json",
            R"json({"allowReaction":false})json");
        logger::info("SkyrimNet events: the '{}' type {}", kType, g_ready.load() ? "is registered (what people do on Oculory goes in its history)" : "was not registered");
    }

    bool On() { return g_ready.load() && Flag("snEvents", true) && PublicRegisterEvent && SkyNet::Available(); }

    void NoteNamed(const std::string& a_who, const std::string& a_kind, const std::string& a_text, const std::string& a_with, std::uint64_t a_post)
    {
        if (!On()) return;
        const auto resolve = [](const std::string& a_name) -> RE::FormID {   // game thread
            if (a_name.empty() || Util::Lower(a_name) == Util::Lower(Util::PlayerName())) return 0x14;
            const auto w = WorldChat::Who(a_name);
            if (w.ref) return w.ref;
            auto* npc = w.base ? RE::TESForm::LookupByID<RE::TESNPC>(w.base) : nullptr;
            auto* actor = npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
            return actor ? actor->GetFormID() : 0;
        };
        Util::RunOnGameThread([=]() {
            const auto who = resolve(a_who);
            if (who) Note(who, a_kind, a_text, a_with.empty() && a_kind != "whisper" ? 0 : resolve(a_with), a_post);
        });
    }

    void Note(RE::FormID a_who, const std::string& a_kind, const std::string& a_text, RE::FormID a_with, std::uint64_t a_post)
    {
        if (!a_who || a_text.empty() || !On()) return;
        if (const char* key = KindKey(a_kind); key && !Flag(key, true)) return;
        // 2.6.5: what somebody does on the device right now is told live (oculory_device); a history of scrolling isn't worth its place
        if (a_kind == "device" && Flag("snSmart", true)) return;
        Util::RunOnGameThread([a_who, a_kind, a_text, a_with, a_post]() {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_who);
            if (!actor || !actor->Is3DLoaded() || actor->IsDisabled()) return;   // only the loaded world hears it
            // (2.1.7: a fight or a fall is just what interrupts them, so those two are told whatever state they are in)
            if (!actor->IsPlayerRef() && a_kind != "interrupted" && a_kind != "putaway" && Util::Unavailable(actor)) return;
            {
                std::scoped_lock lock(g_mx);
                const auto now = Clock::now();
                auto& last = g_last[{ a_who, a_kind }];
                if (const auto gap = Gap(a_kind); gap.count() && last != Clock::time_point{} && now - last < gap) return;
                last = now;
            }
            RE::FormID with = 0;
            if (a_with) {
                if (auto* w = RE::TESForm::LookupByID<RE::Actor>(a_with); w && w->Is3DLoaded()) with = a_with;
            }
            const bool privateLine = a_kind == "whisper";
            // 2.1.6 (wcPhysical): a post is read by those with their device out, not by everyone within earshot
            std::vector<std::uint32_t> readers;
            if (a_kind == "post" && Slate::Physical()) {
                readers = { 0x14u };
                if (a_who != 0x14) readers.push_back(a_who);
                for (const auto fid : Sandbox::Lookers()) {
                    if (fid != a_who && readers.size() < 48) readers.push_back(fid);
                }
            }
            std::vector<std::uint32_t> hears;   // for what is told twice: everybody near when SkyrimNet picks them itself
            if (a_post && readers.empty() && !privateLine) {
                hears = { 0x14u, a_who };
                if (auto* lists = RE::ProcessLists::GetSingleton()) {
                    for (auto& handle : lists->highActorHandles) {
                        const auto other = handle.get();
                        if (other && other->Is3DLoaded() && other->GetPosition().GetDistance(actor->GetPosition()) < 1500.0f && hears.size() < 64) hears.push_back(other->GetFormID());
                    }
                }
            }
            Util::Spawn("Oculory: a SkyrimNet event", [a_who, with, privateLine, readers, hears, a_post, text = a_text]() {
                const auto content = Util::Dump(json{ { "data", text } });
                if (!readers.empty()) {
                    if (PublicRegisterEvent(kType, content.c_str(), a_who, with, readers.data(), static_cast<unsigned>(readers.size())) > 0) Tell(a_post, readers, SkyNet::Passed(1));
                    logger::debug("SkyrimNet events: {:08X}, read by {}: {}", a_who, readers.size(), text.substr(0, 160));
                    return;
                }
                if (privateLine) {   // a whisper: the two alone
                    std::uint32_t audience[2] = { a_who, with ? with : 0x14u };
                    if (PublicRegisterEvent(kType, content.c_str(), a_who, with, audience, audience[0] == audience[1] ? 1u : 2u) > 0) Tell(a_post, { audience[0], audience[1] }, SkyNet::Passed(1));
                } else {
                    if (PublicRegisterEvent(kType, content.c_str(), a_who, with, nullptr, 0) > 0) Tell(a_post, hears, SkyNet::Passed(1));
                }
                logger::debug("SkyrimNet events: {:08X}: {}", a_who, text.substr(0, 160));
            });
        });
    }

    std::unordered_set<std::uint64_t> Known(RE::FormID a_who, bool a_lately)
    {
        std::unordered_set<std::uint64_t> out;
        const auto now = Clock::now();
        const auto passed = SkyNet::Passed();
        std::scoped_lock lock(g_toldMx);
        for (const auto& t : g_told) {
            if (passed - t.at >= (a_lately ? kLately : kWhile) || now - t.when > std::chrono::minutes(a_lately ? 20 : 120)) continue;
            if (std::find(t.who.begin(), t.who.end(), a_who) != t.who.end()) out.insert(t.post);
        }
        return out;
    }

    // SkyrimNet's history comes back with a save: the posts among its last events are known to have been told.
    void Reread()
    {
        if (!PublicGetRecentEvents || !PublicUUIDToFormID) return;
        try {
            auto all = json::parse(PublicGetRecentEvents(0, 60, ""));
            if (!all.is_array()) return;
            std::vector<json> events(all.begin(), all.end());
            const auto id = [](const json& e) { const auto it = e.find("id"); return it != e.end() && it->is_number() ? it->get<double>() : 0.0; };
            std::sort(events.begin(), events.end(), [&](const json& a, const json& b) { return id(a) < id(b); });
            const auto passed = SkyNet::Passed();
            int found = 0;
            for (std::size_t i = 0; i < events.size(); ++i) {
                const auto& e = events[i];
                if (Util::JStr(e, "type") != kType || !e.contains("data")) continue;
                const auto& d = e["data"];
                const auto words = RecallCore::Quoted(d.is_string() ? d.get<std::string>() : Util::JStr(d, "data"));
                if (words.empty()) continue;
                std::vector<std::uint32_t> who;
                const auto add = [&](const json& u) { if (u.is_number_integer()) if (const auto f = PublicUUIDToFormID(u.get<std::uint64_t>())) who.push_back(f); };
                for (const auto& u : e.value("actors", json::array())) add(u);
                if (e.contains("originatingActor")) add(e["originatingActor"]);
                Tell(RecallCore::KeyOf(Util::JStr(e, "originatingActorName"), words), who, passed - static_cast<std::uint32_t>(events.size() - i));
                ++found;
            }
            logger::info("SkyrimNet events: {} posts stand in its last {} events (not told twice in a talk)", found, events.size());
        } catch (const std::exception& ex) {
            logger::warn("SkyrimNet events: the history could not be read back: {}", ex.what());
        }
    }
    void Forget()
    {
        std::scoped_lock lock(g_toldMx);
        g_told.clear();
    }
}
