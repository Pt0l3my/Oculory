#include "Oculory.h"

#include <format>
#include <map>

// Who knows whom (2.1.4): Oculory's own record of how the people of Skyrim know each other, kept with the save and
// updated as it happens, so every feature tells it the same way: World chat's writers (Who knows whom), SkyBook's
// profile pages (Knows), what an NPC recalls of the network in a talk (SkyrimNet's character bio), whom NPCs whisper
// to, whose SkyBook page they look through in the Oculory Sandbox.
//  - Each pair of people has one record, built from what happens between them: replies, @mentions, reactions and
//    whispers in World chat (online); SkyrimNet's dialogue between the two, and the events SkyrimNet remembers them in
//    together (in person); travelling together in the player's party (in person); a party of their own on the network
//    (online); and the game's own tie (its relationship and association: family, lovers, friends, rivals, enemies;
//    the same guild or order; the same town), looked at on the game thread and looked at again as it may change.
//  - Its level is the strongest of these (a stranger, online, in person, close). The first of each kind of happening is
//    written down with the game day ("day 212: first met in person (they talked)"), and a change in the game's own tie
//    (a marriage); six notes at most per pair. "Since" is the day of their first happening (the game's ties go back
//    further than anyone can say).
//  - Thread safety: one mutex of its own, and nothing else is called while it is held (World chat calls in with its
//    own lock held; the game-thread look at the game's tie asks World chat first, then takes this one).

namespace
{
    using Level = Familiarity::Level;

    struct Pair
    {
        std::string a, b;               // the names as written (a's key sorts first)
        int game = -1;                  // the game's tie (Level); -1 not looked at yet
        std::string gameHow[2];         // what b is to a ("brother"), what a is to b ("sister")
        int gameDay = -1;               // when the game's tie was last looked at
        int online = 0, talks = 0, shared = 0;
        bool travelled = false;
        std::string party;              // a party of their own they were in together
        bool friends = false;           // 2.1.4: friends on SkyBook
        int declined = 0;               // 2.1.4: friend requests turned down between them
        int since = -1, last = -1;      // game days of their first and latest happening (-1 none: the game's tie only)
        std::deque<std::string> notes;  // "day N: ...", oldest first
    };
    using Key = std::pair<std::string, std::string>;

    std::mutex g_mx;
    std::map<Key, Pair> g_pairs;
    std::deque<Key> g_gameQueue;   // pairs whose game tie is due a look (game thread)

    int Today()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<int>(cal->GetDaysPassed()) : 0;
    }
    Key KeyOf(const std::string& a_a, const std::string& a_b)
    {
        auto x = Util::Lower(a_a), y = Util::Lower(a_b);
        return x < y ? Key{ x, y } : Key{ y, x };
    }
    bool Usable(const std::string& a_a, const std::string& a_b)
    {
        if (a_a.empty() || a_b.empty()) return false;
        const auto x = Util::Lower(a_a), y = Util::Lower(a_b), player = Util::Lower(Util::PlayerName());
        return x != y && x != player && y != player && x != "the network" && y != "the network";
    }

    int LevelOf(const Pair& a_p)
    {
        int l = std::max(a_p.game, 0);
        if (a_p.talks > 0 || a_p.shared > 0 || a_p.travelled) l = std::max(l, static_cast<int>(Level::kInPerson));
        if (a_p.online > 0 || !a_p.party.empty() || a_p.friends) l = std::max(l, static_cast<int>(Level::kOnline));
        return l;
    }
    // how the other knows a_from: the game's word from a_from's side ("her brother": "brother")
    std::string HowOf(const Pair& a_p, const std::string& a_from)
    {
        const int l = LevelOf(a_p);
        if (a_p.game == l) {
            const bool fromA = Util::Lower(a_from) == Util::Lower(a_p.a);
            const auto& how = a_p.gameHow[fromA ? 0 : 1];
            if (!how.empty()) return how;
            if (!a_p.gameHow[fromA ? 1 : 0].empty()) return a_p.gameHow[fromA ? 1 : 0];
        }
        if (l >= Level::kInPerson) {
            if (a_p.talks > 0 || a_p.shared > 0) return "met in person";
            if (a_p.travelled) return "travelled together";
        }
        if (l == Level::kOnline) {
            if (a_p.friends && a_p.online == 0 && a_p.party.empty()) return "SkyBook friends only";
            if (a_p.party.empty() || a_p.online > 0) return "World chat only";
            return a_p.party == "-" ? std::string("party chat only") : "party chat only (" + a_p.party + ")";
        }
        return {};
    }
    // g_mx held: the pair, made if new (a new one is queued for a look at the game's tie)
    Pair& Touch(const std::string& a_a, const std::string& a_b)
    {
        const auto key = KeyOf(a_a, a_b);
        auto [it, made] = g_pairs.try_emplace(key);
        auto& p = it->second;
        if (made) {
            const bool aFirst = Util::Lower(a_a) == key.first;
            p.a = aFirst ? a_a : a_b;
            p.b = aFirst ? a_b : a_a;
            g_gameQueue.push_back(key);
        }
        return p;
    }
    std::atomic<int> g_grown{ 0 };
    // g_mx held: something happened between them; the first of its kind is written down (what: "" none)
    void Happened(Pair& a_p, bool a_first, const std::string& a_what)
    {
        const int today = Today();
        if (a_p.since < 0) a_p.since = today;
        a_p.last = today;
        if (!a_first || a_what.empty()) return;
        ++g_grown;
        a_p.notes.push_back(std::format("day {}: {}", today, a_what));
        while (a_p.notes.size() > 6) a_p.notes.pop_front();
    }
    // g_mx held: the game's tie as looked at now; a closer one than before is written down (not the first look)
    void GameIs(Pair& a_p, int a_level, const std::string& a_how, const std::string& a_back)
    {
        // only the game's relationships (a marriage, a new friend), not the guild or town, which two looks may see differently
        if (a_p.game >= 0 && a_level > a_p.game && !a_how.empty() && !a_how.starts_with("fellow ") && !a_how.starts_with("both of ")) {
            ++g_grown;
            a_p.notes.push_back(std::format("day {}: now {} ({}{})", Today(), a_level >= Level::kClose ? "close" : "known in person", a_how,
                a_back.empty() || a_back == a_how ? std::string{} : " and " + a_back));
            while (a_p.notes.size() > 6) a_p.notes.pop_front();
        }
        a_p.game = a_level;
        a_p.gameHow[0] = a_how;
        a_p.gameHow[1] = a_back;
        a_p.gameDay = Today();
    }
    // g_mx held: the oldest of the weakest go when there are too many
    void Trim()
    {
        if (g_pairs.size() <= 5000) return;
        std::vector<std::pair<std::pair<int, int>, Key>> order;
        for (const auto& [k, p] : g_pairs) order.push_back({ { LevelOf(p), p.last }, k });
        std::sort(order.begin(), order.end());
        for (std::size_t i = 0; i < order.size() && g_pairs.size() > 4500; ++i) g_pairs.erase(order[i].second);
    }

    Familiarity::Tie TieOf(const Pair& a_p, const std::string& a_from)
    {
        Familiarity::Tie t;
        t.other = Util::Lower(a_p.a) == Util::Lower(a_from) ? a_p.b : a_p.a;
        t.level = LevelOf(a_p);
        t.how = HowOf(a_p, a_from);
        t.game = a_p.game == t.level && t.level >= Level::kInPerson && !t.how.starts_with("fellow ") && !t.how.starts_with("both of ");
        t.friends = a_p.friends;
        if (a_p.friends && t.how.find("SkyBook") == std::string::npos) t.how += std::string(t.how.empty() ? "" : ", ") + "friends on SkyBook";
        t.since = a_p.since;
        t.last = a_p.last;
        t.notes.assign(a_p.notes.begin(), a_p.notes.end());
        return t;
    }
}

namespace Familiarity
{
    RE::BGSLocation* TownOf(RE::BGSLocation* a_loc)
    {
        for (int i = 0; a_loc && i < 8; ++i, a_loc = a_loc->parentLoc) {
            if (a_loc->HasKeywordString("LocTypeCity") || a_loc->HasKeywordString("LocTypeTown") || a_loc->HasKeywordString("LocTypeSettlement")) return a_loc;
        }
        return nullptr;
    }

    std::pair<int, std::string> GameTie(RE::TESNPC* a_npc, RE::TESNPC* b_npc)
    {
        if (!a_npc || !b_npc || a_npc == b_npc) return { kStranger, {} };
        auto* rel = RE::BGSRelationship::GetRelationship(a_npc, b_npc);
        if (!rel) rel = RE::BGSRelationship::GetRelationship(b_npc, a_npc);
        if (!rel) return { kStranger, {} };
        using L = RE::BGSRelationship::RELATIONSHIP_LEVEL;
        const auto level = rel->level.get();
        std::string label;
        bool family = false;
        if (auto* at = rel->assocType) {
            const int member = rel->npc1 == b_npc ? RE::BGSAssociationType::Members::kParent : RE::BGSAssociationType::Members::kChild;
            const int sex = b_npc->GetSex() == RE::SEX::kFemale ? RE::BGSAssociationType::Sexes::kFemale : RE::BGSAssociationType::Sexes::kMale;
            if (const char* l = at->associationLabels[member][sex].c_str(); l && *l) label = Util::Lower(Util::GameText(l));
            family = at->flags.all(RE::BGSAssociationType::FLAGS::kFamily);
        }
        if (family || level == L::kLover) return { kClose, label.empty() ? std::string(level == L::kLover ? "lover" : "family") : label };
        switch (level) {
        case L::kAlly:
        case L::kConfidant: return { kClose, label.empty() ? std::string("close friend") : label };
        case L::kFriend: return { kInPerson, label.empty() ? std::string("friend") : label };
        case L::kAcquaintance: return { kInPerson, label.empty() ? std::string("acquaintance") : label };
        case L::kRival: return { kInPerson, "rival" };
        default: return { kInPerson, "enemy" };
        }
    }

    std::pair<int, std::string> GameTieOf(const WorldChat::WhoInfo& a_a, const WorldChat::WhoInfo& b_b)
    {
        auto* an = a_a.base ? RE::TESForm::LookupByID<RE::TESNPC>(a_a.base) : nullptr;
        auto* bn = b_b.base ? RE::TESForm::LookupByID<RE::TESNPC>(b_b.base) : nullptr;
        auto tie = GameTie(an, bn);
        const auto upgrade = [&](int a_l, const std::string& a_how) {
            if (a_l > tie.first) tie = { a_l, a_how };
        };
        if (!a_a.badge.empty() && a_a.badge == b_b.badge) upgrade(kInPerson, "fellow " + (a_a.badgeLabel.empty() ? a_a.badge : a_a.badgeLabel));
        const auto townOf = [](const WorldChat::WhoInfo& w, RE::TESNPC* npc) -> RE::BGSLocation* {
            RE::Actor* actor = w.ref ? RE::TESForm::LookupByID<RE::Actor>(w.ref) : nullptr;
            if (!actor && npc && npc->IsUnique()) actor = npc->GetUniqueActor();
            return actor ? TownOf(actor->GetEditorLocation()) : nullptr;
        };
        if (auto* ta = townOf(a_a, an); ta && ta == townOf(b_b, bn)) {
            const char* n = ta->GetName();
            upgrade(kInPerson, std::string("both of ") + (n && *n ? Util::GameText(n) : std::string("the same town")));
        }
        return tie;
    }

    void SetGame(const std::string& a_a, const std::string& a_b, int a_level, const std::string& a_how, const std::string& a_back)
    {
        if (!Usable(a_a, a_b)) return;
        std::scoped_lock lock(g_mx);
        auto& p = Touch(a_a, a_b);
        const bool fromA = Util::Lower(a_a) == Util::Lower(p.a);
        GameIs(p, a_level, fromA ? a_how : a_back, fromA ? a_back : a_how);
    }

    int Grown() { return g_grown.load(); }

    void NoteOnline(const std::string& a_a, const std::string& a_b, const char* a_what, bool a_history)
    {
        if (!Usable(a_a, a_b)) return;
        std::scoped_lock lock(g_mx);
        auto& p = Touch(a_a, a_b);
        const bool first = p.online++ == 0;
        Happened(p, first && !a_history, std::string("first in touch in World chat (") + (a_what && *a_what ? a_what : "a post") + ")");
        Trim();
    }

    void NoteTalk(const std::string& a_a, const std::string& a_b, bool a_history)
    {
        if (!Usable(a_a, a_b)) return;
        std::scoped_lock lock(g_mx);
        auto& p = Touch(a_a, a_b);
        const bool first = p.talks == 0;
        if (a_history) p.talks = std::max(p.talks, 1);   // a talk read back on load is counted once, whatever it was
        else ++p.talks;
        Happened(p, first, a_history ? "met in person (they talked)" : "first met in person (they talked)");
        Trim();
    }

    void NoteShared(const std::string& a_a, const std::string& a_b, int a_count)
    {
        if (!Usable(a_a, a_b) || a_count <= 0) return;
        std::scoped_lock lock(g_mx);
        auto& p = Touch(a_a, a_b);
        const bool first = p.shared == 0;
        if (!first && a_count <= p.shared) return;   // nothing new
        p.shared = std::max(p.shared, a_count);
        Happened(p, first, "met in person (SkyrimNet remembers them together)");
        Trim();
    }

    void NoteTogether(const std::vector<std::string>& a_names)
    {
        std::scoped_lock lock(g_mx);
        for (std::size_t i = 0; i < a_names.size(); ++i) {
            for (std::size_t j = i + 1; j < a_names.size(); ++j) {
                if (!Usable(a_names[i], a_names[j])) continue;
                auto& p = Touch(a_names[i], a_names[j]);
                const bool first = !p.travelled;
                p.travelled = true;
                Happened(p, first, "travelled together with " + Util::PlayerName());
            }
        }
        Trim();
    }

    void NoteParty(const std::vector<std::string>& a_names, const std::string& a_party)
    {
        std::scoped_lock lock(g_mx);
        for (std::size_t i = 0; i < a_names.size(); ++i) {
            for (std::size_t j = i + 1; j < a_names.size(); ++j) {
                if (!Usable(a_names[i], a_names[j])) continue;
                auto& p = Touch(a_names[i], a_names[j]);
                const bool first = p.party.empty();
                if (first || p.party == "-") p.party = a_party.empty() ? std::string("-") : a_party;
                Happened(p, first, "in a party together" + (a_party.empty() ? std::string{} : " (" + a_party + ")"));
            }
        }
        Trim();
    }

    void NoteFriends(const std::string& a_a, const std::string& a_b, bool a_friends)
    {
        if (!Usable(a_a, a_b)) return;
        std::scoped_lock lock(g_mx);
        auto& p = Touch(a_a, a_b);
        const bool first = a_friends && !p.friends;
        p.friends = a_friends;
        Happened(p, first, "became friends on SkyBook");
    }

    void NoteDeclined(const std::string& a_from, const std::string& a_to)
    {
        if (!Usable(a_from, a_to)) return;
        std::scoped_lock lock(g_mx);
        auto& p = Touch(a_from, a_to);
        ++p.declined;
        p.notes.push_back(std::format("day {}: {} declined {}'s friend request on SkyBook", Today(), a_to, a_from));
        while (p.notes.size() > 6) p.notes.pop_front();
    }

    Tie Get(const std::string& a_a, const std::string& a_b)
    {
        Tie t;
        t.other = a_b;
        std::scoped_lock lock(g_mx);
        if (const auto it = g_pairs.find(KeyOf(a_a, a_b)); it != g_pairs.end()) t = TieOf(it->second, a_a);
        return t;
    }

    std::vector<Tie> Of(const std::string& a_name, std::size_t a_max)
    {
        std::vector<Tie> out;
        const auto key = Util::Lower(a_name);
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [k, p] : g_pairs) {
                if (k.first != key && k.second != key) continue;
                if (LevelOf(p) <= kStranger) continue;
                out.push_back(TieOf(p, a_name));
            }
        }
        std::sort(out.begin(), out.end(), [](const Tie& x, const Tie& y) { return x.level != y.level ? x.level > y.level : x.last > y.last; });
        if (out.size() > a_max) out.resize(a_max);
        return out;
    }

    json Json(const std::string& a_name, std::size_t a_max)
    {
        json out = json::array();
        for (const auto& t : Of(a_name, a_max)) {
            out.push_back({ { "name", t.other }, { "level", t.level }, { "how", t.how }, { "since", t.since }, { "last", t.last }, { "notes", t.notes }, { "friends", t.friends } });
        }
        return out;
    }

    static std::string Tell(const std::vector<Tie>& a_ties);
    std::string Text(const std::string& a_name, std::size_t a_max)
    {
        return Tell(Of(a_name, a_max));
    }
    std::string TextFor(const std::string& a_name, const std::string& a_heard, std::size_t a_others)
    {
        const auto low = Util::Lower(a_heard);
        std::vector<Tie> out, all = Of(a_name, 400);
        std::size_t close = 0, more = 0;
        for (auto& t : all) {
            const auto name = Util::Lower(t.other);
            const auto first = name.substr(0, name.find(' '));
            const bool named = !name.empty() && (low.find(name) != std::string::npos || (first.size() > 3 && low.find(first) != std::string::npos));
            if (named || (t.level >= kClose && close < 5) || more < a_others) {
                if (!named) ++(t.level >= kClose ? close : more);
                out.push_back(std::move(t));
            }
            if (out.size() >= 16) break;
        }
        return Tell(out);
    }
    static std::string Tell(const std::vector<Tie>& ties)
    {
        if (ties.empty()) return {};
        std::string close, person, online;
        const auto add = [](std::string& a_list, const std::string& a_item) { a_list += (a_list.empty() ? "" : "; ") + a_item; };
        for (const auto& t : ties) {
            const auto item = t.how.empty() || t.level == kOnline ? t.other : t.other + " (" + t.how + ")";
            if (t.level >= kClose) add(close, item);
            else if (t.level >= kInPerson) add(person, item);
            else add(online, item);
        }
        std::string out;
        if (!close.empty()) out += "- Close to: " + close + "\n";
        if (!person.empty()) out += "- Knows in person: " + person + "\n";
        if (!online.empty()) out += "- Knows only from the resonance network (World, party or faction chat), never met in person: " + online + "\n";
        return out;
    }

    void Tick()
    {
        // the game's tie for pairs met lately (a dozen each time), and again for those not looked at in seven days
        std::vector<Key> due;
        {
            std::scoped_lock lock(g_mx);
            while (!g_gameQueue.empty() && due.size() < 12) {
                due.push_back(g_gameQueue.front());
                g_gameQueue.pop_front();
            }
            if (due.empty()) {
                static std::size_t s_cursor = 0;
                const int today = Today();
                std::size_t i = 0;
                for (const auto& [k, p] : g_pairs) {
                    if (i++ < s_cursor) continue;
                    if (p.gameDay < 0 || today - p.gameDay >= 7) due.push_back(k);
                    if (due.size() >= 4) break;
                }
                s_cursor = due.size() < 4 ? 0 : i;   // from the start again once the end is reached
            }
        }
        for (const auto& k : due) {
            std::string a, b;
            {
                std::scoped_lock lock(g_mx);
                const auto it = g_pairs.find(k);
                if (it == g_pairs.end()) continue;
                a = it->second.a, b = it->second.b;
            }
            const auto wa = WorldChat::Who(a), wb = WorldChat::Who(b);   // World chat's lock, not ours
            const auto [level, how] = GameTieOf(wa, wb);
            const auto back = GameTieOf(wb, wa);
            std::scoped_lock lock(g_mx);
            const auto it = g_pairs.find(k);
            if (it == g_pairs.end()) continue;
            GameIs(it->second, std::max(level, back.first), how, back.second);
        }
    }

    json Save()
    {
        json out = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& [k, p] : g_pairs) {
            out.push_back({ { "a", p.a }, { "b", p.b }, { "g", p.game }, { "gh", p.gameHow[0] }, { "gb", p.gameHow[1] }, { "gd", p.gameDay }, { "o", p.online }, { "t", p.talks },
                { "s", p.shared }, { "tr", p.travelled }, { "p", p.party }, { "fr", p.friends }, { "dec", p.declined }, { "since", p.since }, { "last", p.last },
                { "notes", json(std::vector<std::string>(p.notes.begin(), p.notes.end())) } });
        }
        return out;
    }

    void Load(const json& a_j)
    {
        std::scoped_lock lock(g_mx);
        g_pairs.clear();
        g_gameQueue.clear();
        if (!a_j.is_array()) return;
        for (const auto& e : a_j) {
            Pair p;
            p.a = e.value("a", std::string{});
            p.b = e.value("b", std::string{});
            if (p.a.empty() || p.b.empty()) continue;
            p.game = e.value("g", -1);
            p.gameHow[0] = e.value("gh", std::string{});
            p.gameHow[1] = e.value("gb", std::string{});
            p.gameDay = e.value("gd", -1);
            p.online = e.value("o", 0);
            p.talks = e.value("t", 0);
            p.shared = e.value("s", 0);
            p.travelled = e.value("tr", false);
            p.party = e.value("p", std::string{});
            p.friends = e.value("fr", false);
            p.declined = e.value("dec", 0);
            p.since = e.value("since", -1);
            p.last = e.value("last", -1);
            for (const auto& n : e.value("notes", json::array())) {
                if (n.is_string()) p.notes.push_back(n.get<std::string>());
            }
            g_pairs[KeyOf(p.a, p.b)] = std::move(p);
        }
        logger::info("Who knows whom: {} pair(s) read from the save", g_pairs.size());
    }

    void Revert()
    {
        std::scoped_lock lock(g_mx);
        g_pairs.clear();
        g_gameQueue.clear();
    }

    std::size_t Count()
    {
        std::scoped_lock lock(g_mx);
        return g_pairs.size();
    }
}
