#pragma once
// Settings profiles (2.6.6): named sets of settings, some ready made, others the player's own. The part without the game:
// tested on its own (tests/live/profiles.cpp).
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ProfileCore
{
    using json = nlohmann::json;
    struct Profile
    {
        std::string name, note;
        json set = json::object();
        bool own = false;   // the player's: may be changed, renamed, deleted
    };
    // The ready made ones touch only how much of Oculory goes into SkyrimNet's prompts and Oculory's own turns.
    inline const std::vector<Profile>& Ready()
    {
        static const std::vector<Profile> all = {
            { "Smart lookback (default)",
                "The recommended one: people are given what a talk needs, found in the last 500 posts, each with its day and time and never twice, and one World chat turn writes a stretch of talk with news and ads along.",
                { { "snSmart", true }, { "snSmartBack", 500 }, { "wcRecall", true }, { "wcRecallOwn", 20 }, { "wcRecallChannel", 15 }, { "wcPageInTalks", true }, { "wcTiesInTalks", true },
                    { "wcAware", true }, { "wcLore", true }, { "wcPromptLines", 20 }, { "wcPromptRoster", 80 }, { "wcTalkChance", 20 }, { "snEvents", true }, { "snEventsPosts", true }, { "snEventsDevice", true },
                    { "snEventsPictures", true }, { "snEventsShorts", true }, { "snEventsFriends", true }, { "snEventsInterrupted", true }, { "snEventsPutAway", true }, { "snEventsCurses", true }, { "cmBios", true }, { "cmMinutes", 8 }, { "cmPeople", 16 }, { "wcMerge", "full" }, { "wcThreadLines", 5 } } },
            { "Smart lookback, separate turns",
                "To compare: the same as the first, but every piece of news, ad, god and short talk is a request of its own, as before 2.7.0. About half as many tokens again.",
                { { "snSmart", true }, { "snSmartBack", 500 }, { "wcRecall", true }, { "wcRecallOwn", 20 }, { "wcRecallChannel", 15 }, { "wcPageInTalks", true }, { "wcTiesInTalks", true },
                    { "wcAware", true }, { "wcLore", true }, { "wcPromptLines", 20 }, { "wcPromptRoster", 80 }, { "wcTalkChance", 20 }, { "snEvents", true }, { "snEventsPosts", true }, { "snEventsDevice", true },
                    { "snEventsPictures", true }, { "snEventsShorts", true }, { "snEventsFriends", true }, { "snEventsInterrupted", true }, { "snEventsPutAway", true }, { "snEventsCurses", true }, { "cmBios", true }, { "cmMinutes", 8 }, { "cmPeople", 16 }, { "wcMerge", "off" }, { "wcThreadLines", 5 } } },
            { "Fewest tokens",
                "For small models and short contexts: the same choice from the last 250 posts, a few lines less of each, shorter World chat turns, only posts, pictures and curses in SkyrimNet's history, no biographies for World chat's writers, and fewer people deciding for themselves at a time.",
                { { "snSmart", true }, { "snSmartBack", 250 }, { "wcRecall", true }, { "wcRecallOwn", 5 }, { "wcRecallChannel", 3 }, { "wcPageInTalks", true }, { "wcTiesInTalks", false },
                    { "wcAware", true }, { "wcLore", false }, { "wcPromptLines", 12 }, { "wcPromptRoster", 20 }, { "wcTalkChance", 10 }, { "snEvents", true }, { "snEventsPosts", true }, { "snEventsDevice", false },
                    { "snEventsPictures", true }, { "snEventsShorts", false }, { "snEventsFriends", false }, { "snEventsInterrupted", false }, { "snEventsPutAway", false }, { "snEventsCurses", true }, { "cmBios", false }, { "cmMinutes", 15 }, { "cmPeople", 10 }, { "wcMerge", "full" }, { "wcThreadLines", 6 } } },
            { "Everything, every time",
                "As before 2.6.5, to compare: the last 50 posts, everybody's name and all of the lore in every prompt, whatever the talk is about. Costs about twice the tokens.",
                { { "snSmart", false }, { "snSmartBack", 500 }, { "wcRecall", true }, { "wcRecallOwn", 25 }, { "wcRecallChannel", 50 }, { "wcPageInTalks", true }, { "wcTiesInTalks", true },
                    { "wcAware", true }, { "wcLore", true }, { "wcPromptLines", 30 }, { "wcPromptRoster", 400 }, { "wcTalkChance", 20 }, { "snEvents", true }, { "snEventsPosts", true }, { "snEventsDevice", true },
                    { "snEventsPictures", true }, { "snEventsShorts", true }, { "snEventsFriends", true }, { "snEventsInterrupted", true }, { "snEventsPutAway", true }, { "snEventsCurses", true }, { "cmBios", true }, { "cmMinutes", 8 }, { "cmPeople", 16 }, { "wcMerge", "off" }, { "wcThreadLines", 5 } } },
        };
        return all;
    }
    // What stays as it is whatever profile is used: keys, places on the screen, names typed in, and Oculory's own notes.
    inline bool Personal(std::string_view a_key)
    {
        static const std::set<std::string_view> own{ "typed", "openKey", "obKey", "obKeyMod", "obPage", "dcPos", "wcPanelPos", "uiHost", "wcAdded", "wcRemoved", "ecCourtesans", "logLevel", "logActivity", "probe",
            "hcCrashed", "stSkyrimNetPaused", "wcSandboxAlways", "wcRowNoticeShown", "page", "lgActive" };
        return own.contains(a_key) || a_key.ends_with("Set") || a_key.ends_with("Reset");
    }
    inline json Take(const json& a_values)
    {
        json out = json::object();
        for (const auto& [k, v] : a_values.items()) if (!Personal(k)) out[k] = v;
        return out;
    }
    inline bool Alike(const json& a, const json& b)   // 20 and 20.0 are one
    {
        if (a.is_number() && b.is_number()) return std::abs(a.get<double>() - b.get<double>()) < 1e-6;
        return a == b;
    }
    // What using a profile would change: only settings there are, of their own kind.
    inline json Changes(const json& a_values, const json& a_set)
    {
        json out = json::object();
        for (const auto& [k, v] : a_set.items()) {
            const auto it = a_values.find(k);
            if (Personal(k) || it == a_values.end() || Alike(*it, v)) continue;
            const bool same = (it->is_boolean() && v.is_boolean()) || (it->is_number() && v.is_number()) || (it->is_string() && v.is_string()) || (it->is_array() && v.is_array()) || (it->is_object() && v.is_object());
            if (same) out[k] = v;
        }
        return out;
    }
    inline std::string Show(const json& a_v)
    {
        if (a_v.is_boolean()) return a_v.get<bool>() ? "on" : "off";
        if (a_v.is_number_float() && a_v.get<double>() == static_cast<double>(static_cast<long long>(a_v.get<double>()))) return std::to_string(static_cast<long long>(a_v.get<double>()));
        if (a_v.is_string()) return a_v.get<std::string>().empty() ? "none" : a_v.get<std::string>();
        if (a_v.is_array() || a_v.is_object()) return std::to_string(a_v.size()) + (a_v.size() == 1 ? " entry" : " entries");
        return a_v.dump();
    }
    // A name for a new one: trimmed, 40 letters at most, not one that is taken.
    inline std::string Fit(std::string a_name, const std::vector<Profile>& a_all)
    {
        std::erase_if(a_name, [](char c) { return static_cast<unsigned char>(c) < 0x20; });
        while (!a_name.empty() && a_name.front() == ' ') a_name.erase(0, 1);
        while (!a_name.empty() && a_name.back() == ' ') a_name.pop_back();
        std::size_t n = std::min<std::size_t>(a_name.size(), 40);
        while (n > 0 && n < a_name.size() && (static_cast<unsigned char>(a_name[n]) & 0xC0) == 0x80) --n;
        a_name.resize(n);
        const auto taken = [&](const std::string& s) { return std::any_of(a_all.begin(), a_all.end(), [&](const Profile& p) { return p.name == s; }); };
        if (a_name.empty() || !taken(a_name)) return a_name;
        for (int i = 2;; ++i) if (const auto s = a_name + " (" + std::to_string(i) + ")"; !taken(s)) return s;
    }
}
