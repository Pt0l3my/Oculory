// Flare, the points shop (2.0.0): a site in Oculory where the network's people spend Flare points on embellishments:
// name and chat effects, avatar frames, adornments and gestures, filters, badges, emoji packs and backgrounds.
//
// - Points: earned with renown (pointsPerRenown for each point of renown gained) and for each World post
//   (pointsPerPost); the player starts with startPoints, an NPC with what their renown so far would have earned.
//   Spending never touches renown or the flare tier.
// - The catalogue is SKSE/Plugins/Oculory/flare_shop.json (tools/flare/make_catalog.py writes it): each item's kind,
//   price, the flare tier it needs, a faction (its wares: members pay memberDiscount % less, and every sale raises the
//   faction's fame) and a season (a Tamriel holiday: sold from 7 days before it to 3 days after, by the game's date).
// - NPCs shop too, with the same prices: each decides for themselves what to buy, save for or wear (Minds.cpp, 2.7.0).
// - What each person wears goes to the pages with the roster (cos: kind -> item id); cosmetics.js draws it.

#include "Oculory.h"

#include <cmath>
#include <random>

namespace Shop
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;

        struct Item
        {
            std::string id, kind, name, faction, season, unlock;   // unlock (2.5.0): not for sale: what earns it
            int price = 0, tier = 0;
            bool members = false;   // a secret guild's wares: its members only
        };
        std::mutex g_mx;   // never held while calling into WorldChat or Flare
        json g_catalog = json::object();
        std::vector<Item> g_items;
        std::map<std::string, json> g_look;   // item id -> how the pages draw it: [style, color 1, color 2, name]
        int g_times = 1, g_off = 0;         // 2.5.0: a special event: points count so often, so much % off everything...
        double g_special = 0;               // ...until this game day
        int g_perRenown = 25, g_perPost = 5, g_start = 1000, g_discount = 20;
        // 2.10.0: Secondary Flare Market (same-category swaps & undercut Flare-point resale; zero gold)
        struct MarketListing
        {
            std::uint32_t id = 0;
            std::string seller;      // "" = player, else NPC display name
            std::string itemId;
            std::string kind;
            std::string mode;        // "resale" or "swap"
            int retailPrice = 0;
            int askPoints = 0;       // strictly < retailPrice for resale; 0 for swap
            std::string wantItemId;  // optional specific same-category item id for swap ("" = any in same category)
            std::int64_t at = 0;
        };
        std::vector<MarketListing> g_market;
        std::uint32_t g_nextMarketId = 1;
        std::chrono::steady_clock::time_point g_nextMarketTick{};
        bool Transferable(const Item& a_i) { return a_i.unlock.empty() && !a_i.members && a_i.price > 0; }
        std::int64_t UnixNow() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
        std::map<std::string, int> g_points;                                   // lower-case name ("" the player)
        std::map<std::string, std::set<std::string>> g_owned;                  // name -> item ids
        std::map<std::string, std::map<std::string, std::string>> g_worn;      // name -> kind -> item id
        std::map<std::string, int> g_fame;                                     // faction badge -> fame
        std::deque<json> g_history;                                            // the player's points, newest last

        std::string Key(const std::string& a_name)
        {
            const auto k = Util::Lower(Util::Trim(a_name));
            return k == Util::Lower(Util::PlayerName()) ? std::string{} : k;
        }
        const Item* Find(const std::string& a_id)
        {
            for (const auto& i : g_items) {
                if (i.id == a_id) return &i;
            }
            return nullptr;
        }
        int& Points(const std::string& a_key)   // g_mx held
        {
            auto it = g_points.find(a_key);
            if (it == g_points.end()) {
                const int start = a_key.empty() ? g_start : 0;   // an NPC's start is set by Seed (outside the lock)
                it = g_points.emplace(a_key, start).first;
            }
            return it->second;
        }
        void Note(int a_amount, const std::string& a_why)   // g_mx held: the player's points history
        {
            g_history.push_back({ { "amount", a_amount }, { "why", a_why } });
            while (g_history.size() > 60) g_history.pop_front();
        }
        // The season now, by the game's date: the holiday whose day is 7 days ahead to 3 days behind.
        std::string SeasonNow()
        {
            auto* cal = RE::Calendar::GetSingleton();
            if (!cal) return {};
            static constexpr int kMonth[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
            const auto doy = [](int m, int d) {
                int n = 0;
                for (int i = 0; i < m && i < 12; ++i) n += kMonth[i];
                return n + d;
            };
            const int today = doy(static_cast<int>(cal->GetMonth()), static_cast<int>(cal->GetDay()));
            std::scoped_lock lock(g_mx);
            for (const auto all = g_catalog.value("seasons", json::object()); const auto& [id, s] : all.items()) {
                const int day = doy(s.value("month", 0), s.value("day", 1));
                int diff = day - today;
                if (diff < -200) diff += 365;
                if (diff > 200) diff -= 365;
                if (diff <= 7 && diff >= -3) return id;
            }
            return {};
        }
        bool OnSale(const Item& a_i, const std::string& a_season) { return a_i.season.empty() || a_i.season == a_season; }
        bool Special()   // g_mx held
        {
            auto* cal = RE::Calendar::GetSingleton();
            const double now = cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
            return now < g_special && g_special - now < 10;
        }
        int PriceOf(const Item& a_i, const std::vector<std::string>& a_badges);
        int PriceFor(const Item& a_i, const std::vector<std::string>& a_badges)
        {
            const int p = PriceOf(a_i, a_badges);
            return Special() && g_off > 0 ? std::max(1, p * (100 - g_off) / 100) : p;
        }
        int PriceOf(const Item& a_i, const std::vector<std::string>& a_badges)
        {
            if (!a_i.faction.empty() && std::find(a_badges.begin(), a_badges.end(), a_i.faction) != a_badges.end())
                return a_i.price * (100 - g_discount) / 100;
            return a_i.price;
        }
        void Bought(const std::string& a_name, const Item& a_i, int a_price)   // g_mx held: for the ledger
        {
            Ledger::Count(a_name, "spent", a_price);
            Ledger::Reach(a_name, "items", static_cast<long>(g_owned[Key(a_name)].size()));
            if (!a_i.season.empty()) Ledger::Count(a_name, "season");
        }
        void PushPages()
        {
            if (auto* host = Hosts::Get()) host->CallBrowser("obFlareState", Util::Dump(State()));
            WorldChat::PushPage();
        }
    }

    void Init()
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        const auto path = std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"flare_shop.json";
        json doc;
        try {
            std::ifstream in(path);
            if (in) doc = json::parse(in);
        } catch (const std::exception& e) {
            logger::warn("Flare shop: the catalogue could not be read: {}", e.what());
        }
        std::scoped_lock lock(g_mx);
        g_catalog = doc.is_object() ? doc : json::object();
        g_items.clear();
        g_look.clear();
        for (const auto& j : g_catalog.value("items", json::array())) {
            Item i{ j.value("id", std::string{}), j.value("kind", std::string{}), j.value("name", std::string{}), j.value("faction", std::string{}),
                j.value("season", std::string{}), j.value("unlock", std::string{}), j.value("price", 0), j.value("tier", 0), j.value("members", false) };
            if (i.id.empty() || i.kind.empty() || (i.price <= 0 && i.unlock.empty())) continue;
            const auto colors = j.value("colors", json::array());
            g_look[i.id] = json::array({ j.value("style", std::string{}), colors.size() > 0 ? colors[0] : json(""), colors.size() > 1 ? colors[1] : json(""), i.name, i.id });
            g_items.push_back(std::move(i));
        }
        g_perRenown = g_catalog.value("pointsPerRenown", 25);
        g_perPost = g_catalog.value("pointsPerPost", 5);
        g_start = g_catalog.value("startPoints", 1000);
        g_discount = std::clamp(g_catalog.value("memberDiscount", 20), 0, 90);
        logger::info("Flare shop: {} item(s) in the catalogue", g_items.size());
    }

    json Catalog()
    {
        std::scoped_lock lock(g_mx);
        return g_catalog;
    }

    void Earn(const std::string& a_name, int a_points, const std::string& a_why)
    {
        if (a_points <= 0) return;
        a_points = Ledger::WithBonus(a_name, false, a_points);   // 2.3.0
        std::scoped_lock lock(g_mx);
        const auto key = Key(a_name);
        if (Special()) a_points *= std::max(1, g_times);   // 2.5.0: the hum pays twice
        Points(key) += a_points;
        if (key.empty()) Note(a_points, a_why);
    }
    void OnRenown(const std::string& a_name, int a_delta)
    {
        if (a_delta > 0) Earn(a_name, a_delta * g_perRenown, std::format("+{} renown", a_delta));
    }
    void OnPost(const std::string& a_name) { Earn(a_name, g_perPost, "a post in World chat"); }

    json Cos(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_worn.find(Key(a_name));
        if (it == g_worn.end() || it->second.empty()) return json(nullptr);
        json out = json::object();
        for (const auto& [kind, id] : it->second) {
            if (const auto look = g_look.find(id); look != g_look.end()) out[kind] = look->second;
        }
        return out.empty() ? json(nullptr) : out;
    }

    int Fame(const std::string& a_badge)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_fame.find(a_badge);
        return it != g_fame.end() ? it->second : 0;
    }

    std::string Season() { return SeasonNow(); }

    json State()
    {
        const auto season = SeasonNow();
        std::scoped_lock lock(g_mx);
        json owned = json::array(), worn = json::object(), fame = json::object();
        for (const auto& id : g_owned[""]) owned.push_back(id);
        for (const auto& [k, id] : g_worn[""]) worn[k] = id;
        for (const auto& [b, f] : g_fame) fame[b] = f;
        json history = json::array();
        for (const auto& h : g_history) history.push_back(h);
        json seasonInfo = nullptr;
        if (!season.empty()) {
            const auto s = g_catalog.value("seasons", json::object()).value(season, json::object());
            seasonInfo = { { "id", season }, { "name", s.value("name", season) } };
        }
        json market = json::array();
        for (const auto& m : g_market) {
            const auto* it = Find(m.itemId);
            if (!it) continue;
            const auto* want = m.wantItemId.empty() ? nullptr : Find(m.wantItemId);
            market.push_back({
                { "id", m.id },
                { "seller", m.seller.empty() ? Util::PlayerName() : m.seller },
                { "mine", m.seller.empty() },
                { "itemId", m.itemId },
                { "itemName", it->name },
                { "kind", m.kind },
                { "mode", m.mode },
                { "retail", m.retailPrice },
                { "askPoints", m.askPoints },
                { "wantItemId", m.wantItemId },
                { "wantItemName", want ? want->name : std::string{} },
                { "at", m.at }
            });
        }
        return { { "points", Points("") }, { "owned", owned }, { "worn", worn }, { "fame", fame }, { "history", history }, { "season", seasonInfo },
            { "perRenown", g_perRenown }, { "perPost", g_perPost }, { "discount", g_discount }, { "times", Special() ? g_times : 1 }, { "off", Special() ? g_off : 0 },
            { "market", market } };
    }

    // The player buys: the price (less for a member of the item's faction), the tier, the season.
    bool Buy(const std::string& a_id, std::string& a_why)
    {
        const auto badges = Flare::PlayerBadges();
        const auto season = SeasonNow();
        const int tier = WorldChat::FlareStatus().value("tier", 0);
        std::string faction;
        int price = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto* i = Find(a_id);
            if (!i) {
                a_why = "That is not sold here.";
                return false;
            }
            if (g_owned[""].contains(a_id)) {
                a_why = "You already have it.";
                return false;
            }
            if (!i->unlock.empty()) {
                a_why = "It can't be bought, only earned.";
                return false;
            }
            if (!OnSale(*i, season)) {
                a_why = "It is sold only around its holiday.";
                return false;
            }
            if (tier < i->tier) {
                a_why = std::format("It needs a {} flare.", Flare::TierName(i->tier));
                return false;
            }
            if (i->members && std::find(badges.begin(), badges.end(), i->faction) == badges.end()) {
                a_why = "Only its members can buy it.";
                return false;
            }
            price = PriceFor(*i, badges);
            auto& pts = Points("");
            if (pts < price) {
                a_why = std::format("Not enough Flare points ({} of {}).", pts, price);
                return false;
            }
            pts -= price;
            g_owned[""].insert(a_id);
            g_worn[""][i->kind] = a_id;   // worn at once
            Note(-price, "bought " + i->name);
            faction = i->faction;
            if (!faction.empty()) g_fame[faction] += std::max(1, price / 50);
            Bought({}, *i, price);
            a_why = i->name;
        }
        logger::info("Flare shop: you bought {} for {} points", a_why, price);
        PushPages();
        return true;
    }

    // 2.5.0: what cannot be bought: every ware with this mark on it is theirs from now on. An NPC wears it, you decide
    // (unless you wear nothing of its kind). Returns the names of what is new, "" nothing. Any thread.
    std::string Unlock(const std::string& a_name, const std::string& a_mark)
    {
        std::string got;
        {
            std::scoped_lock lock(g_mx);
            const auto key = Key(a_name);
            for (const auto& i : g_items) {
                if (i.unlock != a_mark || !g_owned[key].insert(i.id).second) continue;
                got += (got.empty() ? "" : ", ") + i.name;
                if (!key.empty() || !g_worn[key].contains(i.kind)) g_worn[key][i.kind] = i.id;
            }
        }
        if (got.empty()) return got;
        logger::info("Flare shop: {} earned {} ({})", a_name.empty() ? "you" : a_name, got, a_mark);
        Util::RunOnGameThread([]() { PushPages(); });
        return got;
    }
    void Special(int a_times, int a_off, double a_until)
    {
        {
            std::scoped_lock lock(g_mx);
            g_times = a_times, g_off = a_off, g_special = a_until;
        }
        PushPages();
    }

    void Equip(const std::string& a_kind, const std::string& a_id)
    {
        {
            std::scoped_lock lock(g_mx);
            if (a_id.empty()) {
                g_worn[""].erase(a_kind);
            } else {
                const auto* i = Find(a_id);
                if (!i || !g_owned[""].contains(a_id)) return;
                g_worn[""][i->kind] = a_id;
            }
        }
        PushPages();
    }

    // 2.7.0: NPCs no longer buy by chance: each decides what to buy or save for (Minds.cpp); here is what they could have, and
    // the purchase itself, with the same prices, tiers and memberships as yours.
    // g_mx held: their points (an NPC's first look: what their renown so far earned), and whether this can be theirs at all.
    int& PointsNow(const std::string& a_key, int a_renown)
    {
        return g_points.try_emplace(a_key, a_renown * g_perRenown).first->second;
    }
    bool Suits(const Item& a_i, const WorldChat::RosterRow& r, const std::string& a_season)
    {
        return a_i.kind != "emoji" && a_i.unlock.empty() && OnSale(a_i, a_season) && r.flare >= a_i.tier && !(a_i.members && a_i.faction != r.badgeId);
    }
    const char* KindWord(const std::string& a_kind)
    {
        return a_kind == "name" ? "name effect" : a_kind == "frame" ? "portrait frame" : a_kind == "adorn" ? "portrait ornament" : a_kind == "filter" ? "portrait filter" :
               a_kind == "chat" ? "chat effect" : a_kind == "bg" ? "page background" : a_kind == "badge" ? "badge" : "thing";
    }

    std::vector<Ware> ForMind(const WorldChat::RosterRow& r, const std::string& a_wish, std::size_t a_max)
    {
        const auto key = Key(r.name);
        const auto season = SeasonNow();
        const int renown = Flare::Renown(r.name);
        const std::vector<std::string> badges = r.badgeId.empty() ? std::vector<std::string>{} : std::vector<std::string>{ r.badgeId };
        static std::mt19937 rng{ std::random_device{}() };
        std::vector<Ware> out;
        std::scoped_lock lock(g_mx);
        const int pts = PointsNow(key, renown);
        const auto& owned = g_owned[key];
        const auto& worn = g_worn[key];
        std::vector<std::pair<double, const Item*>> can, later;
        const Item* wish = nullptr;
        for (const auto& i : g_items) {
            if (owned.contains(i.id) || !Suits(i, r, season)) continue;
            if (i.id == a_wish) {
                wish = &i;
                continue;
            }
            double w = i.faction.empty() ? 1.0 : i.faction == r.badgeId ? 6.0 : 0.15;
            if (!i.season.empty()) w *= 4.0;
            // a weighted draw: the smallest of -ln(u)/w first
            const double at = -std::log(std::uniform_real_distribution<double>(1e-9, 1.0)(rng)) / w;
            const int price = PriceFor(i, badges);
            if (price <= pts) can.emplace_back(at, &i);
            else if (price <= std::max(600, pts * 4)) later.emplace_back(at, &i);   // within reach some day
        }
        const auto add = [&](const Item& i) { out.push_back({ i.id, i.name, KindWord(i.kind), PriceFor(i, badges) <= pts ? "can" : "later", PriceFor(i, badges) }); };
        if (wish) add(*wish);
        std::sort(can.begin(), can.end()), std::sort(later.begin(), later.end());
        for (std::size_t c = 0, l = 0; out.size() < a_max && (c < can.size() || l < later.size());) {
            if (c < can.size()) add(*can[c++].second);
            if (l < later.size() && out.size() < a_max) add(*later[l++].second);
        }
        for (const auto& id : owned) {   // something of theirs in the drawer: one, now and then
            const auto* i = Find(id);
            if (!i || i->kind == "emoji") continue;
            if (const auto w = worn.find(i->kind); w != worn.end() && w->second == id) continue;
            out.push_back({ i->id, i->name, KindWord(i->kind), "own", 0 });
            break;
        }
        return out;
    }
    std::vector<std::string> Wears(const std::string& a_name)
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_mx);
        if (const auto it = g_worn.find(Key(a_name)); it != g_worn.end()) {
            for (const auto& [kind, id] : it->second) if (const auto* i = Find(id)) out.push_back(i->name);
        }
        return out;
    }
    std::string TitleOf(const std::string& a_id)
    {
        std::scoped_lock lock(g_mx);
        const auto* i = Find(a_id);
        return i ? i->name : std::string{};
    }
    // What an NPC still lacks for something: 0 they can pay it now; nothing when it can't be theirs (any more).
    std::optional<int> Lacks(const WorldChat::RosterRow& r, const std::string& a_id)
    {
        const auto season = SeasonNow();
        const int renown = Flare::Renown(r.name);
        const std::vector<std::string> badges = r.badgeId.empty() ? std::vector<std::string>{} : std::vector<std::string>{ r.badgeId };
        std::scoped_lock lock(g_mx);
        const auto* i = Find(a_id);
        const auto key = Key(r.name);
        if (!i || !Suits(*i, r, season) || g_owned[key].contains(a_id)) return std::nullopt;
        return std::max(0, PriceFor(*i, badges) - PointsNow(key, renown));
    }
    // They buy it and wear it: its name, or "" with why not. Game thread.
    std::string BuyNow(const WorldChat::RosterRow& r, const std::string& a_id, std::string& a_why)
    {
        const auto season = SeasonNow();
        const int renown = Flare::Renown(r.name);
        const std::vector<std::string> badges = r.badgeId.empty() ? std::vector<std::string>{} : std::vector<std::string>{ r.badgeId };
        const auto key = Key(r.name);
        std::string name;
        int price = 0, tier = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto* i = Find(a_id);
            if (!i || !Suits(*i, r, season) || g_owned[key].contains(a_id)) {
                a_why = "it is not for sale to them";
                return {};
            }
            int& pts = PointsNow(key, renown);
            price = PriceFor(*i, badges);
            if (price > pts) {
                a_why = std::format("they have {} of {} points", pts, price);
                return {};
            }
            pts -= price;
            g_owned[key].insert(i->id);
            g_worn[key][i->kind] = i->id;
            if (!i->faction.empty()) g_fame[i->faction] += std::max(1, price / 50);
            Bought(r.name, *i, price);
            name = i->name, tier = i->tier;
        }
        logger::info("Flare shop: {} bought {} for {} points", r.name, name, price);
        Activity::Note(r.name, std::format("bought {} in the Flare shop for {} points", name, price));
        LiveScreens::Shops(r.name, name, 12.0f);   // (nothing without a live screen of theirs)
        Slate::Browses(r.name, tier);              // 2.0.3: they browse on the device (seen only when they are near)
        WorldChat::PushPage();
        return name;
    }
    bool Wear(const std::string& a_name, const std::string& a_id)
    {
        {
            std::scoped_lock lock(g_mx);
            const auto key = Key(a_name);
            const auto* i = Find(a_id);
            if (key.empty() || !i || !g_owned[key].contains(a_id)) return false;
            g_worn[key][i->kind] = a_id;
            logger::info("Flare shop: {} puts {} on again", a_name, i->name);
        }
        WorldChat::PushPage();
        return true;
    }

    // 2.0.9 (Oculory Sandbox): someone browsing the shop on their device: the item's name if they buy something, else "". Since
    // 2.7.0 what they have made up their mind for, once they can pay it. Game thread.
    std::string Visit(const std::string& a_name)
    {
        const auto wish = Minds::WishOf(a_name);
        if (wish.empty()) return {};
        for (const auto& r : WorldChat::Roster()) {
            if (Util::Lower(r.name) != Util::Lower(a_name) || r.group == "divine") continue;
            std::string why;
            auto got = BuyNow(r, wish, why);
            if (!got.empty()) Minds::Got(r.name, wish);
            return got;
        }
        return {};
    }

    int PointsOf(const std::string& a_name)
    {
        const auto key = Key(a_name);
        std::scoped_lock lock(g_mx);
        const auto it = g_points.find(key);
        return it == g_points.end() ? 0 : it->second;
    }

    // 2.10.0: Flare Cosmetic Swaps & Undercut Flare-Point Resale Market (NO gold conversion!)
    bool ListMarket(const std::string& a_seller, const std::string& a_itemId, const std::string& a_mode, int a_askPoints, const std::string& a_wantItemId, std::string& a_why)
    {
        const auto sellerKey = Key(a_seller);
        const std::string sellerDisp = sellerKey.empty() ? std::string{} : a_seller;
        const std::string mode = Util::Lower(a_mode) == "swap" ? "swap" : "resale";
        std::string itemName;
        int finalAsk = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto* it = Find(a_itemId);
            if (!it) { a_why = "Item not found."; return false; }
            if (!Transferable(*it)) { a_why = "Earned or faction-locked items cannot be swapped or resold."; return false; }
            if (!g_owned[sellerKey].contains(a_itemId)) { a_why = "You do not own this item."; return false; }
            for (const auto& m : g_market) {
                if (Key(m.seller) == sellerKey && m.itemId == a_itemId) { a_why = "This item is already listed."; return false; }
            }
            if (mode == "resale") {
                const int maxAsk = std::max(1, static_cast<int>(std::floor(it->price * 0.95)));
                const int minAsk = std::max(1, static_cast<int>(std::floor(it->price * 0.25)));
                finalAsk = std::clamp(a_askPoints > 0 ? a_askPoints : static_cast<int>(std::lround(it->price * 0.75)), minAsk, maxAsk);
                if (finalAsk >= it->price) { a_why = "Resale price must undercut the Flare shop price."; return false; }
            } else {
                if (!a_wantItemId.empty()) {
                    const auto* w = Find(a_wantItemId);
                    if (!w || !Transferable(*w) || w->kind != it->kind || w->id == it->id) {
                        a_why = "Swap target must be a transferable item of the exact same category.";
                        return false;
                    }
                }
            }
            MarketListing ml;
            ml.id = g_nextMarketId++;
            ml.seller = sellerDisp;
            ml.itemId = it->id;
            ml.kind = it->kind;
            ml.mode = mode;
            ml.retailPrice = it->price;
            ml.askPoints = finalAsk;
            ml.wantItemId = mode == "swap" ? a_wantItemId : std::string{};
            ml.at = UnixNow();
            g_market.push_back(std::move(ml));
            while (g_market.size() > 60) g_market.erase(g_market.begin());
            itemName = it->name;
            a_why = itemName;
        }
        logger::info("Flare market: {} listed '{}' for {}", sellerDisp.empty() ? "player" : sellerDisp, itemName,
            mode == "resale" ? std::format("{} Flare pts (undercut)", finalAsk) : "same-category swap");
        PushPages();
        return true;
    }

    bool CancelListing(std::uint32_t a_listingId, const std::string& a_seller, std::string& a_why)
    {
        const auto sellerKey = Key(a_seller);
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_market.begin(), g_market.end(), [&](const MarketListing& m) { return m.id == a_listingId; });
            if (it == g_market.end()) { a_why = "Listing not found."; return false; }
            if (Key(it->seller) != sellerKey) { a_why = "Only the seller can cancel this listing."; return false; }
            a_why = it->itemId;
            g_market.erase(it);
        }
        PushPages();
        return true;
    }

    bool BuyResale(std::uint32_t a_listingId, const std::string& a_buyer, std::string& a_why)
    {
        const auto buyerKey = Key(a_buyer);
        std::string sellerDisp, itemName;
        int ask = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_market.begin(), g_market.end(), [&](const MarketListing& m) { return m.id == a_listingId; });
            if (it == g_market.end() || it->mode != "resale") { a_why = "Resale listing is no longer available."; return false; }
            const auto sellerKey = Key(it->seller);
            if (sellerKey == buyerKey) { a_why = "You cannot buy your own listing."; return false; }
            const auto* item = Find(it->itemId);
            if (!item || !g_owned[sellerKey].contains(it->itemId)) {
                g_market.erase(it);
                a_why = "Seller no longer owns this item.";
                return false;
            }
            if (g_owned[buyerKey].contains(it->itemId)) { a_why = "You already own this item."; return false; }
            const int bRenown = buyerKey.empty() ? 0 : Flare::Renown(a_buyer);
            int& bPts = buyerKey.empty() ? Points("") : PointsNow(buyerKey, bRenown);
            if (bPts < it->askPoints) {
                a_why = std::format("Not enough Flare points ({} of {}).", bPts, it->askPoints);
                return false;
            }
            ask = it->askPoints;
            sellerDisp = it->seller.empty() ? Util::PlayerName() : it->seller;
            itemName = item->name;
            bPts -= ask;
            if (sellerKey.empty()) {
                Points("") += ask;
                Note(ask, std::format("sold {} to {} (resale)", itemName, buyerKey.empty() ? Util::PlayerName() : a_buyer));
            } else {
                PointsNow(sellerKey, Flare::Renown(it->seller)) += ask;
            }
            if (buyerKey.empty()) Note(-ask, std::format("bought {} from {} (resale)", itemName, sellerDisp));
            g_owned[sellerKey].erase(it->itemId);
            if (auto w = g_worn[sellerKey].find(item->kind); w != g_worn[sellerKey].end() && w->second == it->itemId) g_worn[sellerKey].erase(w);
            g_owned[buyerKey].insert(it->itemId);
            g_worn[buyerKey][item->kind] = it->itemId;
            g_market.erase(it);
            a_why = itemName;
        }
        logger::info("Flare market: {} bought '{}' from {} for {} Flare pts", buyerKey.empty() ? "player" : a_buyer, itemName, sellerDisp, ask);
        PushPages();
        return true;
    }

    bool AcceptSwap(std::uint32_t a_listingId, const std::string& a_buyer, const std::string& a_offeredItemId, std::string& a_why)
    {
        const auto buyerKey = Key(a_buyer);
        std::string sellerDisp, gotName, gaveName;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_market.begin(), g_market.end(), [&](const MarketListing& m) { return m.id == a_listingId; });
            if (it == g_market.end() || it->mode != "swap") { a_why = "Swap listing is no longer available."; return false; }
            const auto sellerKey = Key(it->seller);
            if (sellerKey == buyerKey) { a_why = "You cannot swap with yourself."; return false; }
            const auto* sellerItem = Find(it->itemId);
            const auto* buyerItem = Find(a_offeredItemId);
            if (!sellerItem || !g_owned[sellerKey].contains(it->itemId)) {
                g_market.erase(it);
                a_why = "Seller no longer owns that item.";
                return false;
            }
            if (!buyerItem || !Transferable(*buyerItem) || !g_owned[buyerKey].contains(a_offeredItemId)) {
                a_why = "You must offer a transferable Flare item you own.";
                return false;
            }
            if (buyerItem->kind != sellerItem->kind) { a_why = "Swaps must be between items of the same category."; return false; }
            if (!it->wantItemId.empty() && it->wantItemId != buyerItem->id) { a_why = "Seller requested a different item."; return false; }
            if (g_owned[buyerKey].contains(sellerItem->id) || g_owned[sellerKey].contains(buyerItem->id)) {
                a_why = "One side already owns the other item.";
                return false;
            }
            sellerDisp = it->seller.empty() ? Util::PlayerName() : it->seller;
            gotName = sellerItem->name;
            gaveName = buyerItem->name;
            g_owned[sellerKey].erase(sellerItem->id);
            g_owned[buyerKey].erase(buyerItem->id);
            if (auto w = g_worn[sellerKey].find(sellerItem->kind); w != g_worn[sellerKey].end() && w->second == sellerItem->id) g_worn[sellerKey].erase(w);
            if (auto w = g_worn[buyerKey].find(buyerItem->kind); w != g_worn[buyerKey].end() && w->second == buyerItem->id) g_worn[buyerKey].erase(w);
            g_owned[buyerKey].insert(sellerItem->id);
            g_owned[sellerKey].insert(buyerItem->id);
            g_worn[buyerKey][sellerItem->kind] = sellerItem->id;
            g_worn[sellerKey][buyerItem->kind] = buyerItem->id;
            if (buyerKey.empty()) Note(0, std::format("swapped {} for {} with {}", gaveName, gotName, sellerDisp));
            else if (sellerKey.empty()) Note(0, std::format("swapped {} for {} with {}", gotName, gaveName, a_buyer));
            std::erase_if(g_market, [&](const MarketListing& m) { return m.id == a_listingId || (Key(m.seller) == buyerKey && m.itemId == buyerItem->id); });
            a_why = gotName;
        }
        logger::info("Flare market: {} swapped '{}' for {}'s '{}'", buyerKey.empty() ? "player" : a_buyer, gaveName, sellerDisp, gotName);
        PushPages();
        return true;
    }

    void TickMarket()
    {
        const auto now = std::chrono::steady_clock::now();
        if (g_nextMarketTick != std::chrono::steady_clock::time_point{} && now < g_nextMarketTick) return;
        g_nextMarketTick = now + std::chrono::seconds(95);
        const auto roster = WorldChat::Roster();
        if (roster.empty()) return;
        static std::mt19937 rng{ std::random_device{}() };

        std::vector<MarketListing> snap;
        {
            std::scoped_lock lock(g_mx);
            snap = g_market;
        }
        for (const auto& m : snap) {
            if (!m.seller.empty()) continue;
            if (UnixNow() - m.at < 90) continue;
            std::vector<WorldChat::RosterRow> buyers;
            for (const auto& r : roster) {
                if (r.group == "divine") continue;
                buyers.push_back(r);
            }
            std::shuffle(buyers.begin(), buyers.end(), rng);
            for (std::size_t k = 0; k < std::min<std::size_t>(buyers.size(), 12); ++k) {
                const auto& b = buyers[k];
                std::string why;
                if (m.mode == "resale") {
                    if (BuyResale(m.id, b.name, why)) return;
                } else {
                    std::string offerId;
                    {
                        std::scoped_lock lock(g_mx);
                        const auto bKey = Key(b.name);
                        for (const auto& oid : g_owned[bKey]) {
                            const auto* oi = Find(oid);
                            if (oi && Transferable(*oi) && oi->kind == m.kind && oid != m.itemId &&
                                (m.wantItemId.empty() || m.wantItemId == oid) && !g_owned[""].contains(oid)) {
                                offerId = oid;
                                break;
                            }
                        }
                    }
                    if (!offerId.empty() && AcceptSwap(m.id, b.name, offerId, why)) return;
                }
            }
        }

        if (snap.size() < 8) {
            std::vector<std::tuple<std::string, std::string, int, std::string>> cands;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& r : roster) {
                    if (r.group == "divine") continue;
                    const auto k = Key(r.name);
                    auto it = g_owned.find(k);
                    if (it == g_owned.end() || it->second.size() < 2) continue;
                    for (const auto& iid : it->second) {
                        const auto* item = Find(iid);
                        if (!item || !Transferable(*item)) continue;
                        if (auto w = g_worn[k].find(item->kind); w != g_worn[k].end() && w->second == iid) continue;
                        bool dup = false;
                        for (const auto& m : g_market) if (Key(m.seller) == k && m.itemId == iid) dup = true;
                        if (!dup) cands.emplace_back(r.name, iid, item->price, item->kind);
                    }
                }
            }
            if (!cands.empty()) {
                const auto& [who, iid, retail, kind] = cands[std::uniform_int_distribution<std::size_t>(0, cands.size() - 1)(rng)];
                const bool doSwap = std::uniform_int_distribution<int>(0, 99)(rng) < 40;
                const int pct = std::uniform_int_distribution<int>(60, 88)(rng);
                std::string why;
                ListMarket(who, iid, doSwap ? "swap" : "resale", std::max(1, retail * pct / 100), {}, why);
            }
        }
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json points = json::object(), owned = json::object(), worn = json::object(), fame = json::object(), history = json::array(), market = json::array();
        for (const auto& [k, v] : g_points) points[k] = v;
        for (const auto& [k, v] : g_owned) owned[k] = json(v);
        for (const auto& [k, v] : g_worn) worn[k] = json(v);
        for (const auto& [k, v] : g_fame) fame[k] = v;
        for (const auto& h : g_history) history.push_back(h);
        for (const auto& m : g_market) {
            market.push_back({ { "id", m.id }, { "seller", m.seller }, { "itemId", m.itemId }, { "kind", m.kind },
                { "mode", m.mode }, { "retail", m.retailPrice }, { "ask", m.askPoints }, { "want", m.wantItemId }, { "at", m.at } });
        }
        return { { "points", points }, { "owned", owned }, { "worn", worn }, { "fame", fame }, { "history", history },
            { "special", { g_times, g_off, g_special } }, { "market", market }, { "nextMarketId", g_nextMarketId } };
    }

    void Load(const json& a_j)
    {
        std::scoped_lock lock(g_mx);
        g_points.clear();
        g_owned.clear();
        g_worn.clear();
        g_fame.clear();
        g_history.clear();
        g_market.clear();
        g_nextMarketId = 1;
        g_times = 1, g_off = 0, g_special = 0;
        if (!a_j.is_object()) return;
        if (const auto s = a_j.value("special", json::array()); s.is_array() && s.size() == 3) g_times = std::clamp(s[0].get<int>(), 1, 5), g_off = std::clamp(s[1].get<int>(), 0, 90), g_special = s[2].get<double>();
        for (const auto all = a_j.value("points", json::object()); const auto& [k, v] : all.items()) {
            if (v.is_number_integer()) g_points[k] = v.get<int>();
        }
        for (const auto all = a_j.value("owned", json::object()); const auto& [k, v] : all.items()) {
            for (const auto& id : v) {
                if (id.is_string() && Find(id.get<std::string>())) g_owned[k].insert(id.get<std::string>());
            }
        }
        for (const auto all = a_j.value("worn", json::object()); const auto& [k, v] : all.items()) {
            for (const auto& [kind, id] : v.items()) {
                if (id.is_string() && g_owned[k].contains(id.get<std::string>())) g_worn[k][kind] = id.get<std::string>();
            }
        }
        for (const auto all = a_j.value("fame", json::object()); const auto& [k, v] : all.items()) {
            if (v.is_number_integer()) g_fame[k] = v.get<int>();
        }
        for (const auto& h : a_j.value("history", json::array())) g_history.push_back(h);
        g_nextMarketId = std::max(1u, a_j.value("nextMarketId", 1u));
        for (const auto& mj : a_j.value("market", json::array())) {
            if (!mj.is_object()) continue;
            MarketListing m;
            m.id = mj.value("id", 0u);
            m.seller = Util::JStr(mj, "seller");
            m.itemId = Util::JStr(mj, "itemId");
            m.kind = Util::JStr(mj, "kind");
            m.mode = Util::JStr(mj, "mode");
            m.retailPrice = mj.value("retail", 0);
            m.askPoints = mj.value("ask", 0);
            m.wantItemId = Util::JStr(mj, "want");
            m.at = mj.value("at", std::int64_t{ 0 });
            if (m.id && Find(m.itemId) && g_owned[Key(m.seller)].contains(m.itemId)) {
                g_market.push_back(std::move(m));
                g_nextMarketId = std::max(g_nextMarketId, m.id + 1);
            }
        }
    }

    void Clear() { Load(json::object()); }
}
