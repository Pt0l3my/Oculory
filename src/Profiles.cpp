#include "Oculory.h"
#include "ProfileCore.h"

// Settings profiles (2.6.6): ProfileCore's ready made ones and the player's own, in Data/SKSE/Plugins/Oculory_Profiles.json
// beside the settings. Using one changes the settings it holds and leaves the rest; what was before can be had back.

namespace
{
    using namespace ProfileCore;
    const std::filesystem::path kFile = "Data/SKSE/Plugins/Oculory_Profiles.json";
    std::mutex g_mx;
    std::vector<Profile> g_own;
    bool g_read = false;
    json g_before;           // what the last one used changed, as it was
    std::string g_last;      // its name

    void ReadLocked()
    {
        if (std::exchange(g_read, true)) return;
        try {
            std::ifstream in(kFile, std::ios::binary);
            if (!in) return;
            const auto j = json::parse(in, nullptr, true, true);
            for (const auto& p : j.value("profiles", json::array())) {
                Profile x{ Util::JStr(p, "name"), Util::JStr(p, "note"), p.value("settings", json::object()), true };
                if (!x.name.empty() && x.set.is_object()) g_own.push_back(std::move(x));
            }
            logger::info("Settings profiles: {} of your own", g_own.size());
        } catch (const std::exception& e) {
            logger::warn("Settings profiles: {} could not be read ({})", kFile.string(), e.what());
        }
    }
    void WriteLocked()
    {
        json all = json::array();
        for (const auto& p : g_own) all.push_back({ { "name", p.name }, { "note", p.note }, { "settings", p.set } });
        try {
            std::ofstream out(kFile, std::ios::binary | std::ios::trunc);
            out << Util::Dump(json{ { "version", 1 }, { "profiles", all } }, 2);
        } catch (const std::exception& e) {
            logger::warn("Settings profiles: {} could not be written ({})", kFile.string(), e.what());
        }
    }
    std::vector<Profile> AllLocked()
    {
        ReadLocked();
        auto all = Ready();
        all.insert(all.end(), g_own.begin(), g_own.end());
        return all;
    }
    std::optional<Profile> Find(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        for (auto& p : AllLocked()) if (p.name == a_name) return p;
        return std::nullopt;
    }
    void Use(const json& a_changes)
    {
        for (const auto& key : Config::SetMany(a_changes)) Menu::Follow(key);
    }
}

namespace Profiles
{
    json List()
    {
        std::vector<Profile> all;
        std::string last;
        bool back;
        {
            std::scoped_lock lock(g_mx);
            all = AllLocked(), last = g_last, back = g_before.is_object() && !g_before.empty();
        }
        const auto now = Config::Values();
        json out = json::array();
        std::string used;
        for (const auto& p : all) {
            const auto changes = Changes(now, p.set);
            json what = json::array();
            for (const auto& [k, v] : changes.items()) what.push_back({ k, Show(now[k]), Show(v) });
            if (what.empty() && (used.empty() || p.name == last)) used = p.name;
            out.push_back({ { "name", p.name }, { "note", p.note }, { "own", p.own }, { "changes", what }, { "holds", p.set.size() } });
        }
        return { { "list", out }, { "now", used }, { "last", last }, { "undo", back } };
    }
    bool Apply(const std::string& a_name)
    {
        const auto p = Find(a_name);
        if (!p) return false;
        const auto now = Config::Values();
        const auto changes = Changes(now, p->set);
        json before = json::object();
        for (const auto& [k, v] : changes.items()) before[k] = now[k];
        {
            std::scoped_lock lock(g_mx);
            g_last = a_name;
            if (!before.empty()) g_before = std::move(before);
        }
        Use(changes);
        logger::info("Settings profiles: '{}' is used ({} settings changed)", a_name, changes.size());
        Push();
        return true;
    }
    bool Undo()
    {
        json before;
        {
            std::scoped_lock lock(g_mx);
            before = std::exchange(g_before, json());
            g_last.clear();
        }
        if (!before.is_object() || before.empty()) return false;
        Use(before);
        logger::info("Settings profiles: {} settings as they were before", before.size());
        Push();
        return true;
    }
    std::string Keep(const std::string& a_name)
    {
        std::string name;
        {
            std::scoped_lock lock(g_mx);
            name = Fit(a_name, AllLocked());
            if (name.empty()) return {};
            g_own.push_back({ name, "", Take(Config::Values()), true });
            g_last = name;
            WriteLocked();
        }
        Push();
        return name;
    }
    bool Update(const std::string& a_name)
    {
        {
            std::scoped_lock lock(g_mx);
            ReadLocked();
            const auto it = std::find_if(g_own.begin(), g_own.end(), [&](const Profile& p) { return p.name == a_name; });
            if (it == g_own.end()) return false;
            it->set = Take(Config::Values());
            g_last = a_name;
            WriteLocked();
        }
        Push();
        return true;
    }
    std::string Rename(const std::string& a_name, const std::string& a_to)
    {
        std::string name;
        {
            std::scoped_lock lock(g_mx);
            name = a_to == a_name ? a_name : Fit(a_to, AllLocked());
            const auto it = std::find_if(g_own.begin(), g_own.end(), [&](const Profile& p) { return p.name == a_name; });
            if (it == g_own.end() || name.empty()) return {};
            it->name = name;
            if (g_last == a_name) g_last = name;
            WriteLocked();
        }
        Push();
        return name;
    }
    bool Remove(const std::string& a_name)
    {
        {
            std::scoped_lock lock(g_mx);
            ReadLocked();
            if (!std::erase_if(g_own, [&](const Profile& p) { return p.name == a_name; })) return false;
            if (g_last == a_name) g_last.clear();
            WriteLocked();
        }
        Push();
        return true;
    }
    void Push()   // the chatbox's gear page
    {
        Util::RunOnGameThread([] {
            if (auto* host = Hosts::Get()) host->Call("cbProfiles", Util::Dump(List()));
        });
    }
}
