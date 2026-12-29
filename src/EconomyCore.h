#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <random>
#include <string>
#include <vector>

// The economy of the channel's people (2.3.0): what those with a trade make, buy and sell from hour to hour, wherever
// they are, by arithmetic alone. Goods go from those who make them to a town's market, to its craftsmen, merchants and
// inns, to its people; prices follow what there is. It keeps its own books: no shop, chest or purse of the game is
// touched. No game types (tests/live/economy.cpp runs years of it); Economy.cpp feeds it people and tells what happened.
namespace EconomyCore
{
    using json = nlohmann::json;

    enum Good : int { Ore, Wood, Hides, Meat, Crops, Herbs, Arms, Potions, Charms, Meals, Cloth, Books, kGoods };
    constexpr const char* kGoodName[kGoods] = { "ore", "firewood", "hides", "meat", "grain and vegetables", "herbs", "arms and armour", "potions", "enchanted goods", "hot meals", "clothes", "books" };
    constexpr float kPrice[kGoods] = { 8, 3, 14, 6, 3, 7, 70, 40, 160, 6, 45, 25 };

    struct TradeKind
    {
        const char* id;          // "blacksmith"
        const char* stat;        // what the ledger counts
        float rate;              // pieces of work a day, for someone ordinary
        int makes;               // the good, or -1: a service paid for directly
        float fee;               // a service's price
        int needs, needsToo;     // goods each piece takes one of (-1 none)
    };
    constexpr std::array<TradeKind, 17> kTrades{ {
        { "blacksmith", "forged", 1.6f, Arms, 0, Ore, Wood },
        { "alchemist", "brewed", 2.4f, Potions, 0, Herbs, -1 },
        { "enchanter", "enchanted", 0.5f, Charms, 0, Arms, -1 },
        { "hunter", "hunted", 1.8f, Hides, 0, -1, -1 },        // meat too
        { "farmer", "harvested", 9.0f, Crops, 0, -1, -1 },
        { "miner", "mined", 5.0f, Ore, 0, -1, -1 },
        { "lumberjack", "felled", 6.0f, Wood, 0, -1, -1 },
        { "herbalist", "gathered", 4.0f, Herbs, 0, -1, -1 },
        { "tailor", "sewn", 1.0f, Cloth, 0, Hides, -1 },
        { "innkeeper", "guests", 6.0f, -1, 12, Meat, Crops },
        { "merchant", "sold", 5.0f, -1, 0, -1, -1 },           // sells what the market has
        { "bard", "songs", 1.8f, -1, 9, -1, -1 },
        { "priest", "blessings", 1.2f, -1, 14, -1, -1 },
        { "guard", "arrests", 0.10f, -1, 12, -1, -1 },         // on a wage
        { "thief", "thefts", 0.7f, -1, 34, -1, -1 },
        { "mercenary", "errands", 0.25f, -1, 90, -1, -1 },
        { "courtesan", "company", 1.4f, -1, 25, -1, -1 },      // only with NSFW on, and only grown-ups (Economy.cpp)
    } };
    inline int TradeIndex(const std::string& a_id)
    {
        for (std::size_t i = 0; i < kTrades.size(); ++i) {
            if (a_id == kTrades[i].id) return static_cast<int>(i);
        }
        return -1;
    }

    struct Person
    {
        std::string name, town;   // small letters; the town's name
        int trade = -1;
        float skill = 1.0f;       // 0.6 to 1.5, their own for good
        float luck = 1.0f;        // drifts from week to week
        double gold = 0;
        double low = 1e9, high = 0;   // the least and the most they ever had
        double earned = 0, told = 0;  // all they ever earned; how much of it the ledger was told
        float left = 0;           // part of a piece of work under way
        int lost = 0;             // days hurt or away: no work
    };
    struct Market
    {
        std::array<double, kGoods> stock{}, want{};   // what there is, and what the town is used to
        float people = 1.0f;                          // how big the town is
        double Price(int a_g) const { return kPrice[a_g] * std::clamp(std::sqrt((want[a_g] + 1.0) / (stock[a_g] + 1.0)), 0.6, 2.5); }
    };
    struct Shock
    {
        std::string town;
        int good = 0;
        float factor = 0;   // what still gets there (0 none)
        double days = 0;
        std::string why;
    };
    struct Tally
    {
        std::string who;
        const char* stat;
        long n;
    };
    struct News   // a price that left its usual range, or came back
    {
        std::string town;
        int good;
        double times;   // of the usual price
        std::string why;
    };

    class World
    {
    public:
        explicit World(std::uint32_t a_seed = 1) : m_rng(a_seed) {}

        void AddTown(const std::string& a_name, float a_people)
        {
            auto& m = m_towns[a_name];
            m.people = a_people;
        }
        // Someone with a trade (again: their town or trade may have changed; their purse stays).
        void Put(const std::string& a_name, const std::string& a_town, int a_trade)
        {
            if (a_trade < 0 || a_trade >= static_cast<int>(kTrades.size())) return;
            if (!m_towns.contains(a_town)) AddTown(a_town, 1.0f);
            auto [it, fresh] = m_people.try_emplace(a_name);
            auto& p = it->second;
            p.name = a_name, p.town = a_town, p.trade = a_trade;
            if (fresh) {
                std::mt19937 own(static_cast<std::uint32_t>(std::hash<std::string>{}(a_name)));
                p.skill = std::uniform_real_distribution<float>(0.6f, 1.5f)(own);
                p.gold = std::uniform_real_distribution<double>(30, 400)(own) * p.skill;
                p.low = p.gold;
            }
            m_ready = false;
        }
        void Remove(const std::string& a_name) { m_people.erase(a_name), m_ready = false; }
        const std::map<std::string, Person>& People() const { return m_people; }
        const std::map<std::string, Market>& Towns() const { return m_towns; }
        const Person* Find(const std::string& a_name) const
        {
            const auto it = m_people.find(a_name);
            return it == m_people.end() ? nullptr : &it->second;
        }
        Person* Find(const std::string& a_name)
        {
            const auto it = m_people.find(a_name);
            return it == m_people.end() ? nullptr : &it->second;
        }

        void Hit(Shock a_s) { m_shocks.push_back(std::move(a_s)); }
        const std::vector<Shock>& Shocks() const { return m_shocks; }
        // What was really bought or sold there, by you or in front of you: it is gone from the market, or more in it.
        void Trade(const std::string& a_town, int a_good, double a_n)
        {
            if (const auto it = m_towns.find(a_town); it != m_towns.end() && a_good >= 0 && a_good < kGoods) it->second.stock[a_good] = std::max(0.0, it->second.stock[a_good] + a_n);
        }

        // A stretch of time, a_hours of the game's: everyone's work, the markets, prices. What each did, summed up.
        std::vector<Tally> Run(double a_hours)
        {
            if (!m_ready) Settle();
            std::map<std::pair<std::string, const char*>, long> done;
            for (double left = std::min(a_hours, 24.0 * 30); left > 1e-6;) {   // a month at most in one go
                const double h = std::min(left, 6.0);
                Quarter(h / 24.0, done);
                left -= h;
            }
            std::vector<Tally> out;
            for (const auto& [k, n] : done) {
                if (n > 0) out.push_back({ k.first, k.second, n });
            }
            for (auto& [n, p] : m_people) {   // and the gold it brought
                if (const auto whole = std::floor(p.earned - p.told); whole >= 1) p.told += whole, out.push_back({ n, "gold", static_cast<long>(whole) });
            }
            return out;
        }
        // Prices that crossed half again or two thirds of the usual since the last call.
        std::vector<News> Prices()
        {
            std::vector<News> out;
            for (auto& [town, m] : m_towns) {
                for (int g = 0; g < kGoods; ++g) {
                    if (m.want[g] < 1.0) continue;
                    const double t = m.Price(g) / kPrice[g];
                    const int now = t > 1.7 ? 1 : t < 0.68 ? -1 : t > 0.85 && t < 1.35 ? 0 : 9;   // 9: in between, no news
                    int& was = m_said[{ town, g }];
                    if (now == 9 || now == was) continue;
                    std::string why;
                    for (const auto& s : m_shocks) {
                        if (s.town == town && s.good == g) why = s.why;
                    }
                    was = now;
                    out.push_back({ town, g, t, why });
                }
            }
            return out;
        }

        json Save() const
        {
            json people = json::array(), towns = json::object(), shocks = json::array(), said = json::array();
            const auto r = [](double v) { return std::round(v * 100) / 100; };
            for (const auto& [n, p] : m_people) people.push_back({ n, p.town, kTrades[static_cast<std::size_t>(p.trade)].id, r(p.gold), r(p.luck), r(p.left), p.lost, r(p.low), r(p.high), r(p.earned), r(p.told) });
            for (const auto& [n, m] : m_towns) {
                json stock = json::array();
                for (const auto v : m.stock) stock.push_back(r(v));
                towns[n] = { { "people", m.people }, { "stock", stock } };
            }
            for (const auto& s : m_shocks) shocks.push_back({ s.town, s.good, s.factor, r(s.days), s.why });
            for (const auto& [k, v] : m_said) {
                if (v) said.push_back({ k.first, k.second, v });
            }
            return { { "people", people }, { "towns", towns }, { "shocks", shocks }, { "said", said } };
        }
        void Load(const json& a_j)
        {
            m_people.clear(), m_towns.clear(), m_shocks.clear(), m_said.clear();
            m_ready = false;
            if (!a_j.is_object()) return;
            const auto towns = a_j.value("towns", json::object());
            for (const auto& [n, t] : towns.items()) {
                if (t.is_object()) AddTown(n, t.value("people", 1.0f));
            }
            for (const auto& p : a_j.value("people", json::array())) {
                if (!p.is_array() || p.size() < 8 || !p[0].is_string() || !p[1].is_string() || !p[2].is_string()) continue;
                const auto n = p[0].get<std::string>();
                Put(n, p[1].get<std::string>(), TradeIndex(p[2].get<std::string>()));
                if (auto* q = Find(n)) q->gold = p[3].get<double>(), q->luck = p[4].get<float>(), q->left = p[5].get<float>(), q->lost = p[6].get<int>(), q->low = p[7].get<double>();
                if (auto* q = Find(n); q && p.size() >= 11) q->high = p[8].get<double>(), q->earned = p[9].get<double>(), q->told = p[10].get<double>();
            }
            for (const auto& s : a_j.value("shocks", json::array())) {
                if (s.is_array() && s.size() == 5) m_shocks.push_back({ s[0].get<std::string>(), std::clamp(s[1].get<int>(), 0, kGoods - 1), s[2].get<float>(), s[3].get<double>(), s[4].get<std::string>() });
            }
            for (const auto& s : a_j.value("said", json::array())) {
                if (s.is_array() && s.size() == 3) m_said[{ s[0].get<std::string>(), s[1].get<int>() }] = s[2].get<int>();
            }
            Settle();
            for (const auto& [n, t] : towns.items()) {
                const auto stock = t.is_object() ? t.value("stock", json::array()) : json::array();
                for (std::size_t g = 0; g < stock.size() && g < kGoods; ++g) m_towns[n].stock[g] = std::max(0.0, stock[g].get<double>());
            }
        }

    private:
        // What a town is used to of each good: what its people eat and wear and what its trades take, whoever brings it.
        void Settle()
        {
            for (auto& [n, m] : m_towns) {
                m.want.fill(0);
                m.want[Meat] = 6 * m.people, m.want[Crops] = 20 * m.people, m.want[Wood] = 10 * m.people, m.want[Potions] = 5 * m.people, m.want[Arms] = 4 * m.people, m.want[Cloth] = 3 * m.people,
                m.want[Books] = 2 * m.people, m.want[Charms] = 1.2 * m.people, m.want[Hides] = 2 * m.people, m.want[Herbs] = 3 * m.people, m.want[Ore] = 3 * m.people;
            }
            for (const auto& [n, p] : m_people) {
                const auto& t = kTrades[static_cast<std::size_t>(p.trade)];
                for (const int g : { t.needs, t.needsToo }) {
                    if (g >= 0) m_towns[p.town].want[g] += t.rate * 3;
                }
            }
            for (auto& [n, m] : m_towns) {
                for (int g = 0; g < kGoods; ++g) {
                    if (m.stock[g] <= 0) m.stock[g] = m.want[g];
                }
            }
            m_ready = true;
        }
        double Unit(double a = 0, double b = 1) { return std::uniform_real_distribution<double>(a, b)(m_rng); }

        void Quarter(double a_days, std::map<std::pair<std::string, const char*>, long>& a_done)
        {
            const auto reach = [&](const std::string& a_town, int a_g) {
                double f = 1;
                for (const auto& s : m_shocks) {
                    if (s.town == a_town && s.good == a_g) f = std::min(f, static_cast<double>(s.factor));
                }
                return f;
            };
            for (auto& [name, p] : m_people) {
                if (p.lost > 0) {
                    if (Unit() < a_days) --p.lost;
                    continue;
                }
                const auto& t = kTrades[static_cast<std::size_t>(p.trade)];
                auto& m = m_towns[p.town];
                p.luck = static_cast<float>(std::clamp(p.luck + Unit(-0.25, 0.25) * std::sqrt(a_days) + (1.0 - p.luck) * 0.08 * a_days, 0.45, 1.7));
                p.left += static_cast<float>(t.rate * a_days * p.skill * p.luck * Unit(0.4, 1.6));
                while (p.left >= 1.0f) {
                    p.left -= 1.0f;
                    if (p.trade == TradeIndex("merchant")) {   // sells a piece of whatever the town has, dearer than it came
                        const int g = Pick(m);
                        if (g < 0) break;
                        const double price = m.Price(g);
                        m.stock[g] -= 1;
                        p.gold += std::min(price, 220.0) * 0.18, p.earned += std::min(price, 220.0) * 0.18;
                        ++a_done[{ name, t.stat }];
                        continue;
                    }
                    double cost = 0;
                    bool can = true;
                    for (const int g : { t.needs, t.needsToo }) can = can && (g < 0 || m.stock[g] >= 1.0);
                    if (!can) {   // nothing to work with: the day is lost
                        p.left = 0;
                        break;
                    }
                    for (const int g : { t.needs, t.needsToo }) {
                        if (g >= 0) cost += m.Price(g), m.stock[g] -= 1;
                    }
                    if (t.makes >= 0) {
                        p.gold += m.Price(t.makes) * 0.45 - cost, p.earned += std::max(0.0, m.Price(t.makes) * 0.45 - cost);
                        m.stock[t.makes] += reach(p.town, t.makes);
                        if (p.trade == TradeIndex("hunter")) m.stock[Meat] += 5 * reach(p.town, Meat);
                    } else {
                        const double fee = t.fee * Unit(0.6, 1.4);
                        p.gold += fee - cost, p.earned += std::max(0.0, fee - cost);
                    }
                    ++a_done[{ name, t.stat }];
                }
                p.gold = std::max(0.0, p.gold - (3.0 + p.gold * 0.012) * a_days);   // bread, rent, and the more there is the more goes
                p.low = std::min(p.low, p.gold), p.high = std::max(p.high, p.gold);
            }
            for (auto& [n, m] : m_towns) {   // the town itself eats, burns and wears; carts even things out from the rest of Skyrim
                for (int g = 0; g < kGoods; ++g) {
                    const double use = m.want[g] * 0.16 * a_days * Unit(0.7, 1.3);
                    m.stock[g] = std::max(0.0, m.stock[g] - use);
                    const double f = reach(n, g);
                    m.stock[g] += (m.want[g] * 0.17 + std::max(-m.stock[g] * 0.6, (m.want[g] - m.stock[g]) * (m.stock[g] > m.want[g] ? 0.5 : 0.35))) * a_days * f;
                    if (f < 1) m.stock[g] *= 1.0 - 0.10 * (1 - f) * a_days;
                }
            }
            for (auto& s : m_shocks) s.days -= a_days;
            std::erase_if(m_shocks, [](const Shock& s) { return s.days <= 0; });
        }
        int Pick(const Market& a_m)
        {
            static constexpr int kSold[] = { Arms, Potions, Charms, Cloth, Books, Meat, Crops, Herbs, Hides };
            double all = 0;
            for (const int g : kSold) all += a_m.stock[g] >= 1 ? std::sqrt(a_m.stock[g]) : 0;
            double at = Unit(0, all);
            for (const int g : kSold) {
                if (a_m.stock[g] < 1) continue;
                at -= std::sqrt(a_m.stock[g]);
                if (at <= 0) return g;
            }
            return -1;
        }

        std::mt19937 m_rng;
        std::map<std::string, Person> m_people;
        std::map<std::string, Market> m_towns;
        std::vector<Shock> m_shocks;
        std::map<std::pair<std::string, int>, int> m_said;
        bool m_ready = false;
    };
}
