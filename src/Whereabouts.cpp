#include "Oculory.h"
#include "WhereCore.h"

#include <random>

// Whereabouts (2.3.0): where people are, and who may know it. Everyone on SkyBook shows their place to everybody, to their
// friends, or to nobody: a shop wants to be found and a thief does not (WhereCore::Choice, the same for a person every
// time); now and then somebody changes it, and whoever was beaten up or given away keeps it to themselves for a while.
// Yours is plShare. World chat's prompt tells its writers only what they may know (WorldChat, KnowsWhom), so nobody knows
// by magic where someone is; the pages show what you may know. Saying in public where somebody is who keeps it back counts
// as doxxing (WorldChat::Post asks GivenAway).
// The places are read on the game thread and kept; everything else is any thread. A mutex of its own, a leaf: nothing of
// World chat is called while it is held.

namespace
{
    struct Spot
    {
        std::string name, place, town, homePlace, homeTown;   // homePlace, homeTown in small letters: where all know them to be
        std::string role, group;                              // role in small letters
        bool withYou = false;
    };
    struct Own
    {
        int share = -1;       // chosen since (-1: as their role has it)
        int until = -1;       // private until this day (-1 none)
    };
    std::mutex g_mx;
    std::unordered_map<std::string, Spot> g_spots;   // small letters; "" you
    std::unordered_map<std::string, Own> g_own;
    int g_day = -1;                                  // the day changes of mind were last thought of
    std::chrono::steady_clock::time_point g_next{}, g_told{};
    bool g_moved = false;                            // somebody is elsewhere since the pages heard last
    std::mt19937 g_rng{ std::random_device{}() };

    int Today()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<int>(cal->GetDaysPassed()) : 0;
    }
    std::string Key(const std::string& a_name)
    {
        const auto k = Util::Lower(Util::Trim(a_name));
        return k == Util::Lower(Util::PlayerName()) ? std::string{} : k;
    }
    bool Flag(const char* a_key)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : true;
    }
    int Yours()
    {
        const auto v = Config::Get("plShare");
        return WhereCore::FromName(v.is_string() ? Util::Lower(v.get<std::string>()) : std::string{}, WhereCore::kFriends);
    }
    std::string NameOf(RE::BGSLocation* a_loc)
    {
        const char* n = a_loc ? a_loc->GetName() : nullptr;
        return n && *n ? Util::GameText(n) : std::string{};
    }
    int ShareLocked(const std::string& a_key)   // g_mx held
    {
        if (a_key.empty()) return Yours();
        int share = WhereCore::kPublic;
        const auto spot = g_spots.find(a_key);
        if (const auto own = g_own.find(a_key); own != g_own.end() && own->second.until >= g_day && own->second.until >= 0) share = WhereCore::kPrivate;
        else if (own != g_own.end() && own->second.share >= 0) share = own->second.share;
        else if (spot != g_spots.end()) share = WhereCore::Choice(spot->second.role, spot->second.group, WhereCore::Hash(a_key));
        if (spot != g_spots.end() && spot->second.withYou) share = std::min(share, Yours());   // whoever travels with you gives you away: never more than you do
        return share;
    }
    std::string PlaceLocked(const Spot& a_s) { return a_s.place.empty() || a_s.town.empty() || a_s.place == a_s.town ? a_s.place + (a_s.place.empty() ? a_s.town : std::string{}) : a_s.place + ", " + a_s.town; }
}

namespace Whereabouts
{
    bool On() { return Flag("plOn"); }

    // Game thread. True when the pages should hear of it: you are somewhere else, or (at most every 45 s) somebody is.
    bool Tick()
    {
        const auto now = std::chrono::steady_clock::now();
        if (!On() || now < g_next) return false;
        g_next = now + std::chrono::seconds(8);
        const auto day = Today();
        std::unordered_map<std::string, Spot> spots;
        const auto put = [&](const std::string& a_name, RE::Actor* a_actor, const std::string& a_role, const std::string& a_group, bool a_with) {
            Spot s{ a_name };
            s.role = Util::Lower(a_role), s.group = a_group, s.withYou = a_with;
            if (a_actor) {
                auto* home = a_actor->GetEditorLocation();
                auto* loc = a_actor->GetCurrentLocation();
                if (!loc && !a_actor->IsPlayerRef()) loc = home;
                s.place = NameOf(loc), s.town = NameOf(Familiarity::TownOf(loc));
                s.homePlace = Util::Lower(NameOf(home)), s.homeTown = Util::Lower(NameOf(Familiarity::TownOf(home)));
                if (a_actor->IsPlayerRef()) s.homePlace.clear(), s.homeTown.clear();
            }
            spots[Key(a_name)] = std::move(s);
        };
        for (const auto& w : WorldChat::Walkers()) {
            auto* actor = w.ref ? RE::TESForm::LookupByID<RE::Actor>(w.ref) : nullptr;
            auto* npc = !actor && w.base ? RE::TESForm::LookupByID<RE::TESNPC>(w.base) : nullptr;
            if (npc && npc->IsUnique()) actor = npc->GetUniqueActor();
            put(w.name, actor, w.role, w.group, w.group == "follower");
        }
        put(Util::PlayerName(), RE::PlayerCharacter::GetSingleton(), "", "", true);
        std::scoped_lock lock(g_mx);
        bool others = false, you = false;
        for (const auto& [k, s] : spots) {
            const auto old = g_spots.find(k);
            if (old == g_spots.end() || PlaceLocked(old->second) != PlaceLocked(s)) (k.empty() ? you : others) = true;
        }
        g_moved = g_moved || others;
        g_spots = std::move(spots);
        if (g_day >= 0 && day > g_day) {   // a new day: a few change their minds
            for (const auto& [k, s] : g_spots) {
                if (k.empty() || g_rng() % 1000 >= 12) continue;
                g_own[k].share = WhereCore::Choice(s.role, s.group, static_cast<std::uint32_t>(g_rng()));
            }
            std::erase_if(g_own, [&](const auto& o) { return o.second.share < 0 && o.second.until < day; });
        }
        g_day = day;
        if (!you && (!g_moved || now - g_told < std::chrono::seconds(45))) return false;
        g_moved = false, g_told = now;
        return true;
    }

    std::string ShareOf(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        return WhereCore::NameOf(ShareLocked(Key(a_name)));
    }

    std::string PlaceOf(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_spots.find(Key(a_name));
        return it == g_spots.end() ? std::string{} : PlaceLocked(it->second);
    }

    bool Shown(const std::string& a_name, const std::string& a_to)
    {
        const auto who = Key(a_name), to = Key(a_to);
        if (who == to) return true;
        int share = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto a = g_spots.find(who), b = g_spots.find(to);
            if (a != g_spots.end() && b != g_spots.end() && a->second.withYou && b->second.withYou) return true;   // side by side
            share = ShareLocked(who);
        }
        return share == WhereCore::kPublic || (share == WhereCore::kFriends && Friends::On() && Friends::Are(who.empty() ? std::string{} : a_name, to.empty() ? std::string{} : a_to));
    }

    json For(const std::string& a_name)   // what you see on somebody's page: {share, place ("" when it is kept from you)}
    {
        return { { "share", ShareOf(a_name) }, { "place", Shown(a_name, {}) ? PlaceOf(a_name) : std::string{} } };
    }

    void SetYours(const std::string& a_share)
    {
        if (WhereCore::FromName(a_share, -1) >= 0) Config::Set("plShare", a_share);
    }

    void Hide(const std::string& a_name, int a_days)
    {
        const auto k = Key(a_name);
        if (k.empty()) return;
        std::scoped_lock lock(g_mx);
        g_own[k].until = std::max(g_own[k].until, std::max(0, g_day) + a_days);
    }

    void Unhide(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        if (const auto it = g_own.find(Key(a_name)); it != g_own.end()) it->second.until = -1;
    }

    Given GivenAway(const std::string& a_by, const std::string& a_text, const std::function<bool(const std::string&)>& a_named)
    {
        const auto low = Util::Lower(a_text), by = Key(a_by);
        std::vector<std::pair<std::string, int>> could;
        {
            std::scoped_lock lock(g_mx);
            const auto own = g_spots.find(by);
            for (const auto& [k, s] : g_spots) {
                if (k == by || s.group == "divine" || (s.place.empty() && s.town.empty()) || ShareLocked(k) == WhereCore::kPublic) continue;
                // 2.7.2: said of them, not merely in the same post; whoever is there as well may say where they are themselves
                const bool there = own != g_spots.end() && ((own->second.withYou && s.withYou) || (!s.place.empty() && own->second.place == s.place) || (s.place.empty() && own->second.town == s.town));
                const auto full = Util::Lower(s.name);
                std::vector<std::string> names{ full };
                if (const auto first = full.substr(0, full.find(' ')); first.size() > 3 && first != full) names.push_back(first);
                if (const int told = WhereCore::GivesAway(low, names, Util::Lower(s.place), Util::Lower(s.town), s.homePlace, s.homeTown, there); told > 0) could.emplace_back(s.name, told);
            }
        }
        std::stable_sort(could.begin(), could.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
        for (const auto& [n, told] : could) {
            if (a_named(n)) return { n, told == WhereCore::kPlain };
        }
        return {};
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json own = json::object();
        for (const auto& [k, o] : g_own) own[k] = { { "s", o.share }, { "u", o.until } };
        return { { "own", own }, { "day", g_day } };
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_own.clear(), g_spots.clear();
        g_day = -1;
        g_next = {};
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_day = a_j.value("day", -1);
        for (const auto all = a_j.value("own", json::object()); const auto& [k, o] : all.items()) {
            if (o.is_object()) g_own[k] = { std::clamp(o.value("s", -1), -1, 2), o.value("u", -1) };
        }
    }
}
