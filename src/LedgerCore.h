#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

// Achievements (2.3.0): what each person has done, counted, and the ladders and secrets it climbs. The catalogue is
// SKSE/Plugins/Oculory/achievements.json. This part knows nothing of the game (tests/live/ledger.cpp runs it on its own);
// Ledger.cpp feeds it and tells people. Names come in small letters, "" the player.
namespace LedgerCore
{
    using json = nlohmann::json;

    enum class Who { All, Npc, Player };
    struct Ladder
    {
        std::string id, name, what, group, stat, trade, unlock;   // what: "{n} likes received"; trade: only people of that trade
        Who who = Who::All;
        std::vector<long> steps;
        bool renown = false;   // its bonus: renown gain, else Flare points
    };
    struct Secret
    {
        std::string id, name, what, hint, stat;
        Who who = Who::All;
        long need = 1;
        double pct = 2.0;
        bool renown = false;
    };
    constexpr double kTierPct[4] = { 0.1, 0.25, 0.5, 1.0 };
    constexpr const char* kTierName[4] = { "Bronze", "Silver", "Gold", "Aetherium" };

    struct Unlock
    {
        std::string who, id, name, what;
        int tier = 0;            // 0 to 3; a secret 3
        long need = 0;
        double pct = 0;
        bool renown = false, secret = false, first = false, top = false;   // first: nobody had it before; top: the ladder's last step
    };

    // How the steps of a ladder spread over the four tiers: the first Bronze, the last Aetherium.
    inline int TierOf(std::size_t a_step, std::size_t a_steps)
    {
        if (a_steps <= 1) return 2;
        return static_cast<int>(std::lround(3.0 * static_cast<double>(a_step) / static_cast<double>(a_steps - 1)));
    }

    class Book
    {
    public:
        std::string Read(const json& a_doc)   // the catalogue; what is wrong with it, "" fine
        {
            m_ladders.clear();
            m_secrets.clear();
            m_byStat.clear();
            m_secretByStat.clear();
            std::set<std::string> ids;
            const auto who = [](const json& a_j) { const auto w = a_j.value("who", std::string("all")); return w == "npc" ? Who::Npc : w == "player" ? Who::Player : Who::All; };
            for (const auto& j : a_doc.value("ladders", json::array())) {
                Ladder l{ j.value("id", ""), j.value("name", ""), j.value("what", ""), j.value("group", ""), j.value("stat", ""), j.value("trade", ""), j.value("unlock", ""), who(j), {},
                    j.value("bonus", std::string("points")) == "renown" };
                for (const auto& s : j.value("steps", json::array())) l.steps.push_back(s.get<long>());
                if (l.id.empty() || l.stat.empty() || l.steps.empty() || !std::is_sorted(l.steps.begin(), l.steps.end()) || !ids.insert(l.id).second) return "ladder " + l.id;
                m_byStat[l.stat].push_back(m_ladders.size());
                m_ladders.push_back(std::move(l));
            }
            for (const auto& j : a_doc.value("secrets", json::array())) {
                Secret s{ j.value("id", ""), j.value("name", ""), j.value("what", ""), j.value("hint", ""), j.value("stat", j.value("id", std::string{})), who(j), j.value("need", 1L),
                    j.value("pct", 2.0), j.value("bonus", std::string("points")) == "renown" };
                if (s.id.empty() || s.need < 1 || !ids.insert(s.id).second) return "secret " + s.id;
                m_secretByStat[s.stat].push_back(m_secrets.size());
                m_secrets.push_back(std::move(s));
            }
            return {};
        }
        const std::vector<Ladder>& Ladders() const { return m_ladders; }
        const std::vector<Secret>& Secrets() const { return m_secrets; }

        std::vector<Unlock> Add(const std::string& a_who, const std::string& a_stat, long a_n, bool a_quiet = false)
        {
            if (a_n <= 0) return {};
            auto& v = m_people[a_who].stats[a_stat];
            v += a_n;
            if (a_quiet) m_people[a_who].quiet[a_stat] += a_n;
            return Look(a_who, a_stat, v, a_quiet);
        }
        // A total known from elsewhere (friends now, the game's own counters): never goes back down.
        std::vector<Unlock> Reach(const std::string& a_who, const std::string& a_stat, long a_total, bool a_quiet = false)
        {
            if (a_total <= 0) return {};
            auto& v = m_people[a_who].stats[a_stat];
            if (a_total <= v) return {};
            if (a_quiet) m_people[a_who].quiet[a_stat] += a_total - v;
            v = a_total;
            return Look(a_who, a_stat, v, a_quiet);
        }
        long Get(const std::string& a_who, const std::string& a_stat) const
        {
            const auto p = m_people.find(a_who);
            if (p == m_people.end()) return 0;
            const auto s = p->second.stats.find(a_stat);
            return s == p->second.stats.end() ? 0 : s->second;
        }
        // What they have done since Oculory counts it (2.5.0): without what was taken over quietly, as if it had always been
        // there, so a quest does not take years of it for a day's work.
        long Fresh(const std::string& a_who, const std::string& a_stat) const
        {
            const auto p = m_people.find(a_who);
            return p == m_people.end() ? 0 : Fresh(p->second, a_stat);
        }
        std::map<std::string, long> All(const std::string& a_stat) const
        {
            std::map<std::string, long> out;
            for (const auto& [who, p] : m_people) if (const long n = Fresh(p, a_stat); n > 0) out[who] = n;
            return out;
        }
        std::vector<std::pair<std::string, std::string>> Tops() const   // 2.5.0: { who, ladder } wherever the last step is reached
        {
            std::vector<std::pair<std::string, std::string>> out;
            for (const auto& [who, p] : m_people)
                for (const auto& l : m_ladders)
                    if (const auto it = p.steps.find(l.id); it != p.steps.end() && !l.steps.empty() && it->second >= static_cast<int>(l.steps.size())) out.emplace_back(who, l.id);
            return out;
        }
        int Steps(const std::string& a_who) const   // steps and secrets reached, all told
        {
            const auto p = m_people.find(a_who);
            if (p == m_people.end()) return 0;
            int n = static_cast<int>(p->second.secrets.size());
            for (const auto& [id, steps] : p->second.steps) n += steps;
            return n;
        }
        void SetTrade(const std::string& a_who, const std::string& a_trade) { m_people[a_who].trade = a_trade; }
        bool Known(const std::string& a_who) const { return m_people.contains(a_who); }

        // The permanent bonus a_who has earned, in percent, a_cap at most.
        double Bonus(const std::string& a_who, bool a_renown, double a_cap) const
        {
            const auto p = m_people.find(a_who);
            return p == m_people.end() ? 0.0 : std::min(a_cap, a_renown ? p->second.renownPct : p->second.pointsPct);
        }
        // a_amount with the bonus on it: the part of a point left over is kept for the next time.
        int WithBonus(const std::string& a_who, bool a_renown, double a_cap, int a_amount)
        {
            if (a_amount <= 0) return a_amount;
            const double pct = Bonus(a_who, a_renown, a_cap);
            if (pct <= 0) return a_amount;
            auto& left = a_renown ? m_people[a_who].renownLeft : m_people[a_who].pointsLeft;
            left += a_amount * pct / 100.0;
            const int extra = static_cast<int>(std::floor(left + 1e-9));
            left -= extra;
            return a_amount + extra;
        }
        // Renown from taking part, deeds of the ledger and quests: at most a_limit a day for everyone alike. How much of
        // a_want is given today.
        int Allow(const std::string& a_who, int a_day, int a_want, int a_limit)
        {
            if (a_want <= 0) return a_want;
            auto& p = m_people[a_who];
            if (p.day != a_day) p.day = a_day, p.today = 0;
            const int give = std::clamp(a_limit - p.today, 0, a_want);
            p.today += give;
            return give;
        }
        int Today(const std::string& a_who, int a_day) const
        {
            const auto p = m_people.find(a_who);
            return p == m_people.end() || p->second.day != a_day ? 0 : p->second.today;
        }

        bool For(const Ladder& a_l, const std::string& a_who) const
        {
            if ((a_l.who == Who::Npc && a_who.empty()) || (a_l.who == Who::Player && !a_who.empty() && !m_deeds)) return false;
            if (a_l.trade.empty()) return true;
            const auto p = m_people.find(a_who);
            return a_who.empty() ? true : p != m_people.end() && p->second.trade == a_l.trade;
        }
        // The steps nearest to being reached, as a share of the way from the last one: { ladder, need, have }.
        struct Goal
        {
            const Ladder* ladder;
            long need, have;
            int tier;
            double way;
        };
        std::vector<Goal> Goals(const std::string& a_who, std::size_t a_max) const
        {
            std::vector<Goal> out;
            for (const auto& l : m_ladders) {
                if (!For(l, a_who)) continue;
                const long have = Get(a_who, l.stat);
                for (std::size_t i = 0; i < l.steps.size(); ++i) {
                    if (l.steps[i] <= have) continue;
                    const long from = i ? l.steps[i - 1] : 0;
                    out.push_back({ &l, l.steps[i], have, TierOf(i, l.steps.size()), static_cast<double>(have - from) / static_cast<double>(l.steps[i] - from) });
                    break;
                }
            }
            std::stable_sort(out.begin(), out.end(), [](const Goal& a, const Goal& b) { return a.way > b.way; });
            if (out.size() > a_max) out.resize(a_max);
            return out;
        }
        // Everything for a page: ladders with how far they are, secrets found (the others only as hints).
        json Page(const std::string& a_who) const
        {
            json ladders = json::array(), secrets = json::array();
            const auto p = m_people.find(a_who);
            for (const auto& l : m_ladders) {
                if (!For(l, a_who)) continue;
                const long have = Get(a_who, l.stat);
                std::size_t done = 0;
                while (done < l.steps.size() && l.steps[done] <= have) ++done;
                ladders.push_back({ { "id", l.id }, { "name", l.name }, { "what", l.what }, { "group", l.group }, { "steps", l.steps }, { "have", have }, { "done", done }, { "renown", l.renown },
                    { "tier", done ? TierOf(done - 1, l.steps.size()) : -1 }, { "unlock", l.unlock } });
            }
            for (const auto& s : m_secrets) {
                if ((s.who == Who::Npc && a_who.empty()) || (s.who == Who::Player && !a_who.empty())) continue;
                const bool found = p != m_people.end() && p->second.secrets.contains(s.id);
                secrets.push_back(found ? json{ { "id", s.id }, { "name", s.name }, { "what", s.what }, { "pct", s.pct }, { "renown", s.renown } } : json{ { "hint", s.hint } });
            }
            return { { "ladders", ladders }, { "secrets", secrets }, { "points", p == m_people.end() ? 0.0 : p->second.pointsPct }, { "renown", p == m_people.end() ? 0.0 : p->second.renownPct } };
        }
        // Steps and secrets reached, for a ranking: { who, how many }.
        std::vector<std::pair<std::string, int>> Ranking() const
        {
            std::vector<std::pair<std::string, int>> out;
            for (const auto& [who, p] : m_people) {
                int n = static_cast<int>(p.secrets.size());
                for (const auto& [id, steps] : p.steps) n += steps;
                if (n) out.emplace_back(who, n);
            }
            std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
            return out;
        }
        const std::map<std::string, std::string>& Firsts() const { return m_firsts; }

        json Save() const
        {
            json people = json::object();
            for (const auto& [who, p] : m_people) {
                if (p.stats.empty()) continue;
                json j = { { "s", p.stats } };
                if (!p.steps.empty()) j["l"] = p.steps;
                if (!p.secrets.empty()) j["x"] = p.secrets;
                if (!p.trade.empty()) j["t"] = p.trade;
                if (!p.quiet.empty()) j["q"] = p.quiet;
                if (p.day >= 0) j["d"] = { p.day, p.today };
                people[who] = std::move(j);
            }
            return { { "v", 1 }, { "people", people }, { "firsts", m_firsts } };
        }
        void Load(const json& a_j)
        {
            Clear();
            if (!a_j.is_object()) return;
            for (const auto all = a_j.value("people", json::object()); const auto& [who, j] : all.items()) {
                if (!j.is_object()) continue;
                Person p;
                if (j.contains("s") && j["s"].is_object()) p.stats = j["s"].get<std::map<std::string, long>>();
                if (j.contains("l") && j["l"].is_object()) p.steps = j["l"].get<std::map<std::string, int>>();
                if (j.contains("x") && j["x"].is_array()) p.secrets = j["x"].get<std::set<std::string>>();
                p.trade = j.value("t", std::string{});
                if (j.contains("q") && j["q"].is_object()) p.quiet = j["q"].get<std::map<std::string, long>>();
                if (j.contains("d") && j["d"].is_array() && j["d"].size() == 2) p.day = j["d"][0].get<int>(), p.today = j["d"][1].get<int>();
                m_people[who] = std::move(p);
            }
            if (a_j.contains("firsts") && a_j["firsts"].is_object()) m_firsts = a_j["firsts"].get<std::map<std::string, std::string>>();
            for (auto& [who, p] : m_people) Weigh(p);
        }
        void Clear() { m_people.clear(), m_firsts.clear(); }
        std::size_t Count() const { return m_people.size(); }
        // The player's ladders (dragons, dungeons...) count for followers who were there too.
        void DeedsForAll(bool a_on) { m_deeds = a_on; }

    private:
        struct Person
        {
            std::map<std::string, long> stats, quiet;
            std::map<std::string, int> steps;   // ladder -> steps reached
            std::set<std::string> secrets;
            std::string trade;
            double pointsPct = 0, renownPct = 0, pointsLeft = 0, renownLeft = 0;
            int day = -1, today = 0;
        };
        static long Fresh(const Person& a_p, const std::string& a_stat)
        {
            const auto s = a_p.stats.find(a_stat), q = a_p.quiet.find(a_stat);
            return s == a_p.stats.end() ? 0 : s->second - (q == a_p.quiet.end() ? 0 : q->second);
        }
        void Weigh(Person& a_p) const
        {
            a_p.pointsPct = a_p.renownPct = 0;
            for (const auto& l : m_ladders) {
                const auto it = a_p.steps.find(l.id);
                if (it == a_p.steps.end()) continue;
                for (int i = 0; i < it->second && i < static_cast<int>(l.steps.size()); ++i) (l.renown ? a_p.renownPct : a_p.pointsPct) += kTierPct[TierOf(static_cast<std::size_t>(i), l.steps.size())];
            }
            for (const auto& s : m_secrets) {
                if (a_p.secrets.contains(s.id)) (s.renown ? a_p.renownPct : a_p.pointsPct) += s.pct;
            }
        }
        std::vector<Unlock> Look(const std::string& a_who, const std::string& a_stat, long a_have, bool a_quiet)
        {
            std::vector<Unlock> out;
            auto& p = m_people[a_who];
            if (const auto it = m_byStat.find(a_stat); it != m_byStat.end()) {
                for (const auto i : it->second) {
                    const auto& l = m_ladders[i];
                    if (!For(l, a_who)) continue;
                    int& done = p.steps[l.id];
                    while (done < static_cast<int>(l.steps.size()) && l.steps[static_cast<std::size_t>(done)] <= a_have) {
                        const auto step = static_cast<std::size_t>(done++);
                        const int tier = TierOf(step, l.steps.size());
                        const bool top = done == static_cast<int>(l.steps.size());
                        const bool first = m_firsts.emplace(l.id + "#" + std::to_string(done), a_who).second;
                        (l.renown ? p.renownPct : p.pointsPct) += kTierPct[tier];
                        if (!a_quiet) out.push_back({ a_who, l.id, l.name, Fill(l.what, l.steps[step]), tier, l.steps[step], kTierPct[tier], l.renown, false, first, top });
                    }
                    if (!done) p.steps.erase(l.id);
                }
            }
            if (const auto it = m_secretByStat.find(a_stat); it != m_secretByStat.end()) {
                for (const auto i : it->second) {
                    const auto& s = m_secrets[i];
                    if (a_have < s.need || (s.who == Who::Npc && a_who.empty()) || (s.who == Who::Player && !a_who.empty()) || !p.secrets.insert(s.id).second) continue;
                    (s.renown ? p.renownPct : p.pointsPct) += s.pct;
                    const bool first = m_firsts.emplace(s.id, a_who).second;
                    if (!a_quiet) out.push_back({ a_who, s.id, s.name, s.what, 3, s.need, s.pct, s.renown, true, first, true });
                }
            }
            return out;
        }
        static std::string Fill(std::string a_what, long a_n)
        {
            if (const auto at = a_what.find("{n}"); at != std::string::npos) a_what.replace(at, 3, std::to_string(a_n));
            return a_what;
        }
        std::vector<Ladder> m_ladders;
        std::vector<Secret> m_secrets;
        std::map<std::string, std::vector<std::size_t>> m_byStat, m_secretByStat;
        std::map<std::string, Person> m_people;
        std::map<std::string, std::string> m_firsts;   // "likes_got#3" or a secret's id -> who had it first
        bool m_deeds = true;
    };
}
