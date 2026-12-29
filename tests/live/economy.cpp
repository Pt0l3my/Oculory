// EconomyCore.h on its own: a year of nine towns: nobody and nothing runs away, trades live, a shortage bites and heals.
// g++ -std=c++20 -O2 -Isrc -I<nlohmann include> tests/live/economy.cpp -o economy && ./economy
#include "EconomyCore.h"

#include <iostream>

using namespace EconomyCore;
static int bad = 0;
static void Check(bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; }

int main()
{
    World w(7);
    const std::vector<std::pair<std::string, float>> towns = { { "Whiterun", 2 }, { "Solitude", 2.5f }, { "Windhelm", 2 }, { "Riften", 2 }, { "Markarth", 2 }, { "Falkreath", 1 }, { "Morthal", .7f },
        { "Dawnstar", .8f }, { "Riverwood", .5f } };
    int n = 0;
    for (const auto& [t, size] : towns) {
        w.AddTown(t, size);
        for (std::size_t k = 0; k + 1 < kTrades.size(); ++k) {
            for (int i = 0; i < (size >= 2 ? 2 : 1); ++i) w.Put("p" + std::to_string(n++), t, static_cast<int>(k));
        }
    }
    std::map<std::string, long> sum;
    std::map<std::string, std::map<std::string, long>> each;
    double worst = 1, best = 1;
    long odd = 0, seen = 0;
    for (int d = 0; d < 365; ++d) {
        for (const auto& t : w.Run(24)) sum[t.stat] += t.n, each[t.stat][t.who] += t.n;
        for (const auto& [name, m] : w.Towns()) {
            for (int g = 0; g < kGoods; ++g) {
                Check(std::isfinite(m.stock[g]) && m.stock[g] >= 0 && m.stock[g] < 5000, name + "'s " + kGoodName[g] + ": " + std::to_string(m.stock[g]));
                if (d > 30 && m.want[g] >= 1) worst = std::max(worst, m.Price(g) / kPrice[g]), best = std::min(best, m.Price(g) / kPrice[g]), ++seen, odd += m.Price(g) / kPrice[g] > 1.7;
            }
        }
    }
    double low = 1e9, high = 0, all = 0;
    for (const auto& [name, p] : w.People()) Check(std::isfinite(p.gold) && p.gold >= 0, name + "'s purse"), low = std::min(low, p.gold), high = std::max(high, p.gold), all += p.gold;
    std::cout << w.People().size() << " people, a year: purses " << static_cast<long>(low) << " to " << static_cast<long>(high) << ", " << static_cast<long>(all / w.People().size()) << " on average; prices "
              << best << " to " << worst << " of the usual\n";
    for (const auto& t : kTrades) {
        if (std::string(t.id) == "courtesan") continue;
        long least = 1 << 30, most = 0;
        for (const auto& [name, k] : each[t.stat]) least = std::min(least, k), most = std::max(most, k);
        std::cout << "  " << t.id << ": " << t.stat << " " << least << " to " << most << " a year\n";
        Check(sum[t.stat] > 0 && most < 6000, std::string(t.id) + " works");
        Check(each[t.stat].size() >= 9, std::string("every ") + t.id + " has some work");
        Check(most > least * 1.15, std::string("some do better than others: ") + t.id);
    }
    Check(high > 4 * std::max(50.0, all / w.People().size() / 4) && high < 100000, "some are rich, nobody owns Tamriel");
    std::cout << "dear goods: " << 100.0 * odd / seen << " % of the time\n";
    Check(odd * 100 < seen * 2, "ordinary times are ordinary");
    // a shortage: no ore into Whiterun for ten days
    w.Prices();
    const double before = w.Towns().at("Whiterun").Price(Ore), arms = [&] { long k = 0; for (const auto& t : w.Run(240)) if (std::string(t.stat) == "forged" && w.Find(t.who)->town == "Whiterun") k += t.n; return k; }();
    w.Hit({ "Whiterun", Ore, 0.0f, 10, "a dragon over the mine" });
    long forged = 0;
    for (const auto& t : w.Run(240)) if (std::string(t.stat) == "forged" && w.Find(t.who)->town == "Whiterun") forged += t.n;
    const double dear = w.Towns().at("Whiterun").Price(Ore);
    std::cout << "no ore in Whiterun for ten days: its price " << before << " to " << dear << ", arms made " << arms << " to " << forged << "\n";
    Check(dear > before * 1.4 && forged < arms, "a shortage bites");
    bool said = false;
    for (const auto& x : w.Prices()) said = said || (x.town == "Whiterun" && x.good == Ore && x.times > 1.6);
    Check(said, "and it is news");
    w.Run(24 * 25);
    Check(w.Towns().at("Whiterun").Price(Ore) < before * 1.35, "and it heals: " + std::to_string(w.Towns().at("Whiterun").Price(Ore)));
    // someone hurt does not work; a removed one is gone; saved and read back the same
    w.Find("p0")->lost = 400;
    for (const auto& t : w.Run(24 * 5)) Check(t.who != "p0", "someone in bed works");
    w.Remove("p1");
    const auto j = w.Save();
    World v(9);
    v.Load(json::parse(j.dump()));
    Check(v.Save() == j, "saved and read back");
    v.Load(json::parse(R"({"people":[1,["a"],["b","c","nonsense",1,1,1,1,1]],"towns":{"x":3},"shocks":[7]})"));
    v.Run(100000);
    std::cout << (bad ? "" : "all right\n");
    return bad ? 1 : 0;
}
