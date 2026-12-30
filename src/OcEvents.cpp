#include "Oculory.h"
#include "PublicAPI.h"

#include <map>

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

    void NoteNamed(const std::string& a_who, const std::string& a_kind, const std::string& a_text, const std::string& a_with)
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
            if (who) Note(who, a_kind, a_text, a_with.empty() && a_kind != "whisper" ? 0 : resolve(a_with));
        });
    }

    void Note(RE::FormID a_who, const std::string& a_kind, const std::string& a_text, RE::FormID a_with)
    {
        if (!a_who || a_text.empty() || !On()) return;
        if (const char* key = KindKey(a_kind); key && !Flag(key, true)) return;
        // 2.6.5: what somebody does on the device right now is told live (oculory_device); a history of scrolling isn't worth its place
        if (a_kind == "device" && Flag("snSmart", true)) return;
        Util::RunOnGameThread([a_who, a_kind, a_text, a_with]() {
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
            Util::Spawn("Oculory: a SkyrimNet event", [a_who, with, privateLine, readers, text = a_text]() {
                const auto content = Util::Dump(json{ { "data", text } });
                if (!readers.empty()) {
                    PublicRegisterEvent(kType, content.c_str(), a_who, with, readers.data(), static_cast<unsigned>(readers.size()));
                    logger::debug("SkyrimNet events: {:08X}, read by {}: {}", a_who, readers.size(), text.substr(0, 160));
                    return;
                }
                if (privateLine) {   // a whisper: the two alone
                    std::uint32_t audience[2] = { a_who, with ? with : 0x14u };
                    PublicRegisterEvent(kType, content.c_str(), a_who, with, audience, audience[0] == audience[1] ? 1u : 2u);
                } else {
                    PublicRegisterEvent(kType, content.c_str(), a_who, with, nullptr, 0);
                }
                logger::debug("SkyrimNet events: {:08X}: {}", a_who, text.substr(0, 160));
            });
        });
    }
}
