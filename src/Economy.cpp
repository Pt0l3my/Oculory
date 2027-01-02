#include "Oculory.h"

// SNC:SN-PUBLICAPI-HEADER
#include "PublicAPI.h"

#include "EconomyCore.h"

// Work and trade (2.3.0): what everyone does for a living, since when, for whom, and how business goes.
//  - Who does what: read once after a load (and now and then) from the game: a unique person's class, their part in the
//    channel, the shop or inn they stand in. How long they have done it is made up once, the same in every game.
//  - EconomyCore.h then runs their trade by the game's clock: goods, markets, prices, purses, what it took from a
//    dragon or a flooded mine. Its own books only: no shop, chest or purse of the game is touched. What people make and
//    sell counts in their achievements (Ledger), their ads and what they talk about.
//  - SeverActions' Enterprises (when that mod is there): whoever works for you or for another NPC has that job here too,
//    from its published employment decorator (sever_employment, read inside World chat's own prompts: no request more),
//    with the date Oculory saw them hired. They get a page for the business on SkyBook, and sell its goods in Trade.
// Game thread, but for Report (SkyrimNet's workers) and the pages; g_mx, never held while calling out.

namespace
{
    using Clock = std::chrono::steady_clock;
    namespace Core = EconomyCore;

    struct Post   // a job held once
    {
        std::string role, place, for_;
        int from = 0, to = 0;   // the game's days
    };
    struct Life
    {
        std::string name, town, place;   // place: the shop, inn, mill or mine
        std::string own, role;           // their trade of old, as a title ("Blacksmith"); what they do now
        int since = 0;                   // the day the present job began (below 0: before this game)
        bool seen = false;               // Oculory was there when it began
        std::string kind, employer;      // "" their own; "retainer" (works for you), "labor" (for the employer)
        std::vector<Post> before;
        bool child = false, known = false;   // known: of the channel (the ledger counts their work)
        RE::FormID ref = 0;
        std::uint64_t uuid = 0;
        int asked = -1;                  // the day SeverActions was last asked about them
    };

    std::mutex g_mx;
    Core::World g_world{ std::random_device{}() };
    std::map<std::string, Life> g_lives;       // small letters
    std::map<std::uint64_t, std::string> g_byUuid;
    std::set<RE::FormID> g_retainers;          // SeverActions' roster, as last read
    std::vector<RE::FormID> g_reading;
    std::map<std::string, int> g_since;        // from the save: the day each one's job began
    std::string g_severName;                   // what SeverActions calls your business, once it tells (ReadSeverName)
    std::uint32_t g_severStamp = 0;
    bool g_severRead = false;
    std::map<std::string, std::string> g_brands;   // a business ("e:you" yours) -> its name, given by you or made up
    std::vector<std::string> g_turnedDown;     // names made up that you did not want
    std::string g_naming;                      // the business a name is being made up for now
    Clock::time_point g_nextName{};
    double g_ran = -1;                         // the game's days the economy has run to
    double g_nextShock = 0;
    int g_scannedDay = -100;
    bool g_scanned = false;
    Clock::time_point g_nextLook{}, g_nextPrice{}, g_nextRoster{};

    bool Flag(const char* a_key)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() && v.get<bool>();
    }
    float Rand(float a, float b)
    {
        thread_local std::mt19937 rng{ std::random_device{}() };
        return std::uniform_real_distribution<float>(a, b)(rng);
    }
    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    int Today() { return static_cast<int>(Days()); }

    // "12th of Frostfall, 4E 201" for a day of the game's count, also one before the game began; a_year: only the year.
    std::string DateText(int a_day, bool a_year)
    {
        auto* cal = RE::Calendar::GetSingleton();
        if (!cal) return {};
        static constexpr int kDays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        static constexpr const char* kMonths[] = { "Morning Star", "Sun's Dawn", "First Seed", "Rain's Hand", "Second Seed", "Midyear", "Sun's Height", "Last Seed", "Hearthfire", "Frostfall", "Sun's Dusk",
            "Evening Star" };
        int year = static_cast<int>(cal->GetYear()), month = std::clamp(static_cast<int>(cal->GetMonth()), 0, 11), day = static_cast<int>(cal->GetDay());
        int back = Today() - a_day;
        year -= back / 365, back %= 365;
        for (day -= back; day < 1;) {
            if (--month < 0) month = 11, --year;
            day += kDays[month];
        }
        if (a_year) return std::format("4E {}", year);
        const char* th = day % 10 == 1 && day != 11 ? "st" : day % 10 == 2 && day != 12 ? "nd" : day % 10 == 3 && day != 13 ? "rd" : "th";
        return std::format("{}{} of {}, 4E {}", day, th, kMonths[month], year);
    }
    std::string SpanText(int a_days)
    {
        const auto of = [](int n, const char* a_what) { return std::format("{} {}{}", n, a_what, n == 1 ? "" : "s"); };
        if (a_days < 1) return "since today";
        if (a_days < 14) return of(a_days, "day");
        if (a_days < 60) return of(a_days / 7, "week");
        if (a_days < 730) return of(a_days / 30, "month");
        return of(a_days / 365, "year");
    }

    struct Word
    {
        const char* word;
        const char* trade;   // of EconomyCore, "" none
        const char* title;
    };
    constexpr Word kWords[] = { { "courtesan", "courtesan", "Courtesan" }, { "blacksmith", "blacksmith", "Blacksmith" }, { "smith", "blacksmith", "Blacksmith" }, { "armorer", "blacksmith", "Armourer" },
        { "apothecary", "alchemist", "Apothecary" }, { "alchemi", "alchemist", "Alchemist" }, { "innkeep", "innkeeper", "Innkeeper" }, { "brewer", "innkeeper", "Brewer" }, { "tailor", "tailor", "Tailor" },
        { "tanner", "tailor", "Tanner" }, { "clothier", "tailor", "Clothier" }, { "hunter", "hunter", "Hunter" }, { "huntress", "hunter", "Huntress" }, { "fisher", "hunter", "Fisher" },
        { "lumberjack", "lumberjack", "Lumberjack" }, { "firewood", "lumberjack", "Mill owner" }, { "farmer", "farmer", "Farmer" }, { "farmhand", "farmer", "Farmhand" }, { "miner", "miner", "Miner" },
        { "herbalist", "herbalist", "Herbalist" }, { "court wizard", "enchanter", "Court wizard" }, { "enchanter", "enchanter", "Enchanter" }, { "bard", "bard", "Bard" }, { "priest", "priest", "Priest" },
        { "healer", "priest", "Healer" }, { "fence", "thief", "Dealer in odds and ends" }, { "sellsword", "mercenary", "Sellsword" }, { "mercenary", "mercenary", "Mercenary" }, { "for hire", "mercenary", "Sellsword" },
        { "guard", "guard", "Guard" }, { "thief", "thief", "Freelancer" }, { "merchant", "merchant", "Merchant" }, { "trader", "merchant", "Trader" }, { "pawnbroker", "merchant", "Pawnbroker" },
        { "spell vendor", "merchant", "Seller of spells" }, { "vendor", "merchant", "Shopkeeper" }, { "steward", "", "Steward" }, { "housecarl", "", "Housecarl" }, { "jarl", "", "Jarl" }, { "thane", "", "Thane" },
        { "carriage", "", "Carriage driver" }, { "stablemaster", "", "Stablemaster" }, { "ferry", "", "Ferryman" }, { "servant", "", "Servant" }, { "scholar", "", "Scholar" }, { "wizard", "", "Wizard" },
        { "mage", "", "Mage" }, { "soldier", "", "Soldier" }, { "legate", "", "Legate" }, { "companion", "", "Companion" } };
    const Word* WordOf(const std::string& a_text)   // small letters
    {
        for (const auto& w : kWords) {
            if (const auto at = a_text.find(w.word); at != std::string::npos && (at == 0 || !std::isalpha(static_cast<unsigned char>(a_text[at - 1])))) return &w;
        }
        return nullptr;
    }
    // The years someone has been at it: theirs for good, the same in every game.
    int YearsOf(const std::string& a_key, bool a_elf)
    {
        std::uint32_t h = 2166136261u;
        for (const char c : a_key) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        return 2 + static_cast<int>(h % (a_elf ? 90u : 24u));
    }
    bool WorksInMarket(const Life& a_l, const Word* a_w)
    {
        if (!a_w || !*a_w->trade || a_l.child) return false;
        return std::string_view(a_w->trade) != "courtesan" || (Flag("wcNsfw") && Flag("ecNsfw"));
    }
    void ToMarket(const std::string& a_key, Life& a_l)   // g_mx held: their trade now
    {
        const auto* w = WordOf(Util::Lower(a_l.role));
        if (WorksInMarket(a_l, w)) g_world.Put(a_key, a_l.town.empty() ? "the road" : a_l.town, Core::TradeIndex(w->trade));
        else g_world.Remove(a_key);
    }
    std::string LifeTrade(const Life& a_l)
    {
        const auto* w = WordOf(Util::Lower(a_l.role));
        return w ? w->trade : "";
    }
    // Someone begins another job today: the old one goes in what they did before. g_mx held.
    void Change(const std::string& a_key, Life& a_l, const std::string& a_role, const std::string& a_place, const std::string& a_kind, const std::string& a_employer, bool a_seen)
    {
        if (!a_l.role.empty()) a_l.before.push_back({ a_l.role, a_l.place.empty() ? a_l.town : a_l.place, a_l.kind == "retainer" ? "you" : a_l.employer, a_l.since, Today() });
        while (a_l.before.size() > 6) a_l.before.erase(a_l.before.begin());
        a_l.role = a_role, a_l.place = a_place, a_l.kind = a_kind, a_l.employer = a_employer, a_l.since = Today(), a_l.seen = a_seen;
        ToMarket(a_key, a_l);
        logger::info("Work: {} is now {}{}{}", a_l.name, a_role, a_place.empty() ? "" : " at " + a_place, a_kind == "retainer" ? ", for you" : a_employer.empty() ? "" : ", for " + a_employer);
    }
    std::string Title(std::string a_text)
    {
        a_text = Util::Trim(a_text);
        if (!a_text.empty()) a_text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(a_text[0])));
        return a_text;
    }

    // ---- SeverActions' roster (SeverActionsNativeExt2: Venture_Count, Venture_GetAssigneeAt; SNC:SA-ENTERPRISES) -----------------------------
    bool HasEnterprises()
    {
        static const bool there = [] {
            auto* dh = RE::TESDataHandler::GetSingleton();
            return dh && dh->LookupModByName("SeverActions.esp");
        }();
        return there && Flag("ecEnterprises");
    }
    class RosterBack : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit RosterBack(int a_of) : _of(a_of) {}   // -1: the count
        void operator()(RE::BSScript::Variable a_result) override
        {
            if (_of < 0) {
                const int n = a_result.IsInt() ? std::clamp(static_cast<int>(a_result.GetSInt()), 0, 200) : 0;
                {
                    std::scoped_lock lock(g_mx);
                    g_reading.clear();
                    if (!n) g_retainers.clear();
                }
                for (int i = 0; i < n; ++i) Ask(i, n);
                return;
            }
            RE::FormID fid = 0;
            if (a_result.IsObject()) {
                if (auto* actor = RE::BSScript::UnpackValue<RE::Actor*>(&a_result)) fid = actor->GetFormID();
            }
            std::scoped_lock lock(g_mx);
            g_reading.push_back(fid);
            if (static_cast<int>(g_reading.size()) < _of) return;
            g_retainers.clear();
            for (const auto f : g_reading) {
                if (f) g_retainers.insert(f);
            }
            g_reading.clear();
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        static void Ask(int a_index, int a_of)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) return;
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> back(new RosterBack(a_index < 0 ? -1 : a_of));
            if (a_index < 0) {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_Count", RE::MakeFunctionArguments(), back);
            } else {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_GetAssigneeAt", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_index)), back);
            }
        }

    private:
        int _of;
    };

    // SNC:SA-ENTERPRISES. The name the player gave their enterprise in SeverActions, once its native API offers it (asked for on 29 Dec 2026:
    // int SAAPI_GetEnterpriseName(char* out, int cap), like its SAAPI_GetPortraitPath: the length, 0 for none, nothing
    // written when it does not fit; std::uint32_t SAAPI_GetEnterpriseStamp(): another number when it changed). An older
    // SeverActions has neither, and this finds nothing. When there is one it is the business's name here, whatever it was
    // called before. Game thread; true when the name changed.
    bool ReadSeverName()
    {
        using NameFn = int (*)(char*, int);
        using StampFn = std::uint32_t (*)();
        static HMODULE dll = ::GetModuleHandleW(L"SeverActionsNative.dll");
        static const auto nameFn = dll ? reinterpret_cast<NameFn>(::GetProcAddress(dll, "SAAPI_GetEnterpriseName")) : nullptr;
        static const auto stampFn = dll ? reinterpret_cast<StampFn>(::GetProcAddress(dll, "SAAPI_GetEnterpriseStamp")) : nullptr;
        if (!nameFn) return false;
        if (stampFn) {
            const auto stamp = stampFn();
            std::scoped_lock lock(g_mx);
            if (g_severRead && stamp == g_severStamp) return false;
            g_severStamp = stamp;
        }
        std::string name(256, '\0');
        const int n = nameFn(name.data(), static_cast<int>(name.size()));
        name.resize(n > 0 && n < 256 ? static_cast<std::size_t>(n) : 0);
        name = Util::Utf8Prefix(Util::Trim(name), 64);
        std::scoped_lock lock(g_mx);
        const bool first = !g_severRead;
        g_severRead = true;
        if (name == g_severName) return false;
        logger::info("Work: {}", name.empty() ? "SeverActions has no name for your business any more" : "SeverActions calls your business '" + name + "': so does Oculory" + (first ? "" : " from now on"));
        g_severName = name;
        return true;
    }

    // ---- who does what ------------------------------------------------------------------------------------------------
    // Everyone unique with a trade: their class, their part in the channel, the merchant's faction. Game thread.
    void Scan()
    {
        const auto began = Clock::now();
        std::unordered_map<RE::FormID, WorldChat::Person> people;
        for (auto& p : WorldChat::Network()) {
            if (p.base && p.group != "divine") people.emplace(p.base, p);
        }
        const auto vendors = WorldChat::VendorRoles();
        std::set<std::string> night;   // with NSFW on: who keeps company for coin, as named in the menu
        if (Flag("wcNsfw") && Flag("ecNsfw")) {
            const auto names = Config::Get("ecCourtesans");
            for (const auto& n : names.is_array() ? names : json::array()) {
                if (n.is_string()) night.insert(Util::Lower(n.get<std::string>()));
            }
        }
        std::set<RE::FormID> retainers;
        {
            std::scoped_lock lock(g_mx);
            retainers = g_retainers;
        }
        struct Seen
        {
            std::string name, town, place, title;
            bool elf = false, child = false, known = false;
            RE::FormID ref = 0;
        };
        std::vector<Seen> seen;
        {
            const auto [map, formLock] = RE::TESForm::GetAllForms();
            const RE::BSReadLockGuard guard(formLock);
            std::unordered_set<RE::FormID> done;
            for (const auto& [id, form] : *map) {
                auto* actor = form ? form->As<RE::Actor>() : nullptr;
                auto* base = actor && !actor->IsPlayerRef() ? actor->GetActorBase() : nullptr;
                if (!base || !base->IsUnique() || !base->GetName() || !*base->GetName() || actor->IsDead() || done.contains(base->GetFormID())) continue;
                const auto person = people.find(base->GetFormID());
                const auto vendor = vendors.find(base->GetFormID());
                std::string text = person != people.end() ? person->second.role : std::string{};
                if (vendor != vendors.end()) text += " " + vendor->second;
                if (base->npcClass && base->npcClass->GetName()) text = Util::GameText(base->npcClass->GetName()) + " " + text;
                const auto* w = WordOf(Util::Lower(text));
                const bool retainer = retainers.contains(actor->GetFormID());
                if (!w && person == people.end() && !retainer && !night.contains(Util::Lower(Util::GameText(base->GetName())))) continue;
                done.insert(base->GetFormID());
                Seen s;
                s.child = base->race && base->race->IsChildRace();
                s.name = person != people.end() ? person->second.name : Util::GameText(base->GetName());
                s.title = w ? w->title : "";
                if (!s.child && night.contains(Util::Lower(s.name))) s.title = "Courtesan";
                else if (w && std::string_view(w->title) == "Merchant" && text.find(" Inn") != std::string::npos) s.title = "Innkeeper";
                auto* loc = actor->GetEditorLocation1() ? actor->GetEditorLocation1() : actor->GetCurrentLocation();
                auto* town = Familiarity::TownOf(loc);
                if (town && town->GetName()) s.town = Util::GameText(town->GetName());
                if (loc && loc != town && loc->GetName() && *loc->GetName()) s.place = Util::GameText(loc->GetName());
                auto* race = base->race;
                const std::string raceName = race && race->GetName() ? Util::Lower(Util::GameText(race->GetName())) : "";
                s.elf = raceName.find("elf") != std::string::npos;
                s.known = person != people.end();
                s.ref = actor->GetFormID();
                seen.push_back(std::move(s));
            }
        }
        const int today = Today();
        std::size_t traders = 0;
        std::vector<std::pair<std::string, std::string>> trades;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& s : seen) {
                const auto key = Util::Lower(s.name);
                auto [it, fresh] = g_lives.try_emplace(key);
                auto& l = it->second;
                l.name = s.name, l.child = s.child, l.known = s.known, l.ref = s.ref;
                if (!s.town.empty()) l.town = s.town;
                if (!s.title.empty() && l.own != s.title && l.kind.empty() && (l.own == "Courtesan" || s.title == "Courtesan")) l.role.clear(), l.own.clear();   // the switch was turned
                if (l.own.empty()) l.own = s.title;
                if (l.role.empty() && !l.own.empty() && !s.child) {
                    const int years = YearsOf(key, s.elf);
                    const auto kept = g_since.find(key);
                    l.role = l.own, l.place = s.place, l.since = kept != g_since.end() ? kept->second : today - years * 365 - (years * 37 + static_cast<int>(key.size()) * 11) % 365;
                }
                if (!l.uuid && l.ref && PublicFormIDToUUID) {
                    l.uuid = PublicFormIDToUUID(l.ref);
                    if (l.uuid) g_byUuid[l.uuid] = key;
                }
                ToMarket(key, l);
                traders += g_world.Find(key) != nullptr;
                if (l.known) trades.emplace_back(l.name, LifeTrade(l));
            }
            std::map<std::string, float> size;   // a town is as big as its people here
            for (const auto& [k, l] : g_lives) size[l.town.empty() ? "the road" : l.town] += 1.0f;
            for (const auto& [t, n] : size) g_world.AddTown(t, std::clamp(n / 14.0f, 0.4f, 3.0f));
            g_scannedDay = today, g_scanned = true;
        }
        for (const auto& [n, t] : trades) Ledger::SetTrade(n, t);
        logger::info("Work: {} people looked at, {} with a trade ({} ms)", seen.size(), traders,
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - began).count());
    }

    struct Trouble
    {
        int good;
        const char* why;
        const char* news;   // {town}
    };
    constexpr Trouble kTroubles[] = { { Core::Ore, "the mine is flooded", "The mine that feeds {town} has flooded. Smiths, count your ingots." },
        { Core::Ore, "spiders in the mine", "Frostbite spiders have taken the lower mine near {town}. No ore comes up until somebody goes down." },
        { Core::Crops, "a blight on the fields", "A blight is on the fields around {town}. Bread will cost you." }, { Core::Crops, "a mammoth walked through the fields", "A mammoth walked through the fields outside {town}, twice." },
        { Core::Wood, "the mill's blade broke", "The mill blade near {town} has snapped. Firewood is short." }, { Core::Hides, "wolves drove the game off", "Wolves have driven the game away from {town}. Hunters come home with nothing." },
        { Core::Meat, "wolves drove the game off", "No game within a day of {town}: the wolves were there first. Meat is short." }, { Core::Herbs, "a frost killed the herbs", "A hard frost took the herbs around {town}. Potions will be dear." },
        { Core::Arms, "bandits took a cart of arms", "Bandits took a whole cart of arms on the road to {town}." }, { Core::Potions, "a cart of potions went off the road", "A cart of potions went off a cliff on the way to {town}. The river is very healthy now." },
        { Core::Cloth, "moths in the warehouse", "Moths have been through the cloth warehouse in {town}." }, { Core::Books, "a cart of books got soaked", "A cart of books for {town} spent the night in the rain." } };

    std::string Fortune(const Core::Person& a_p, const Core::Market* a_m)
    {
        std::string out = a_p.lost > 0 ? "laid up and earning nothing" : a_p.gold < 15 ? "broke" : a_p.gold < 150 ? "getting by" : a_p.gold < 900 ? "doing well" : a_p.gold < 2500 ? "well off" : "rich";
        out += a_p.lost > 0 ? "" : a_p.luck > 1.3f ? ", busier than ever" : a_p.luck < 0.7f ? ", in a slow spell" : "";
        if (a_m) {
            const auto& t = Core::kTrades[static_cast<std::size_t>(a_p.trade)];
            for (const int g : { t.needs, t.needsToo }) {
                if (g < 0) continue;
                const double times = a_m->Price(g) / Core::kPrice[g];
                if (a_m->stock[g] < 1) out += std::format(", out of {}", Core::kGoodName[g]);
                else if (times > 1.4) out += std::format(", short of {} ({:.1f} times its usual price)", Core::kGoodName[g], times);
            }
        }
        return out;
    }
    // What makers sell: the game's own thing (its name and worth are the form's), how many at a time, and how many pieces of
    // the market's good one of them stands for. A form that is not there is left out.
    struct Lot
    {
        int good;
        RE::FormID form;
        int least, most;
    };
    constexpr Lot kLots[] = { { Core::Ore, 0x00071CF3, 4, 20 }, { Core::Ore, 0x0005ACDB, 3, 12 }, { Core::Wood, 0x0006F993, 5, 30 }, { Core::Hides, 0x0003AD74, 2, 8 }, { Core::Hides, 0x0003AD90, 1, 5 }, { Core::Hides, 0x0003AD52, 1, 2 },
        { Core::Meat, 0x000669A2, 2, 8 }, { Core::Crops, 0x0004B0BA, 5, 25 }, { Core::Crops, 0x00064B3F, 4, 20 }, { Core::Crops, 0x00064B41, 4, 20 }, { Core::Crops, 0x000669A4, 4, 16 }, { Core::Herbs, 0x0004DA25, 2, 10 },
        { Core::Herbs, 0x00077E1C, 3, 12 }, { Core::Arms, 0x00013989, 1, 3 }, { Core::Arms, 0x00013911, 1, 2 }, { Core::Arms, 0x00013985, 1, 3 }, { Core::Arms, 0x00012EB6, 1, 3 }, { Core::Potions, 0x0003EADD, 1, 6 },
        { Core::Potions, 0x000AE723, 1, 3 }, { Core::Charms, 0x0002E4E2, 1, 4 }, { Core::Cloth, 0x0001BE1A, 1, 3 } };
}

namespace Economy
{
    struct Firm
    {
        std::string name, town, kind, owner;
        bool named = false;   // by its place, by you or by the model: not only "X's business"
        std::vector<const Life*> staff;
    };
    // The one place with a name of its own that everybody with a place works at (an inn somebody took over), or "": not a
    // town and not a hold. g_mx held.
    std::string PlaceOfAll(const std::vector<const Life*>& a_staff)
    {
        static const std::set<std::string> kHolds = { "whiterun hold", "the rift", "the reach", "haafingar", "hjaalmarch", "the pale", "winterhold", "eastmarch", "falkreath hold", "skyrim", "solstheim" };
        std::string place;
        for (const auto* l : a_staff) {
            if (l->place.empty() || l->place == l->town || kHolds.contains(Util::Lower(l->place)) || g_world.Towns().contains(l->place)) continue;
            if (!place.empty() && place != l->place) return {};
            place = l->place;
        }
        return place;
    }
    // Every business and what it is called: yours by the name SeverActions gives (ReadSeverName), else the one you gave it
    // here (or had made up), any other by its place in the game, then by a name made up for it once.
    // g_mx held.
    std::map<std::string, Firm> Firms()
    {
        std::map<std::string, Firm> firms;
        for (const auto& [k, l] : g_lives) {
            if (l.role.empty() || l.child) continue;
            const auto id = l.kind == "retainer" ? std::string("e:you") : !l.employer.empty() ? "e:" + Util::Lower(l.employer) : !l.place.empty() && !LifeTrade(l).empty() ? "w:" + Util::Lower(l.place) : std::string{};
            if (id.empty()) continue;
            auto& f = firms[id];
            f.kind = id == "e:you" ? "yours" : id[0] == 'e' ? "employer" : "place";
            f.owner = id == "e:you" ? Util::PlayerName() : l.employer;
            if (f.kind != "yours") f.town = l.town;
            if (f.kind == "place") f.name = l.place, f.named = true;
            f.staff.push_back(&l);
        }
        for (auto& [id, f] : firms) {
            std::sort(f.staff.begin(), f.staff.end(), [](const Life* a, const Life* b) { return a->since < b->since; });
            if (f.named) continue;
            const auto given = g_brands.find(id);
            const auto place = PlaceOfAll(f.staff);
            if (f.kind == "yours" && !g_severName.empty()) f.name = g_severName;
            else if (f.kind == "yours" && given != g_brands.end()) f.name = given->second;
            else if (!place.empty()) f.name = place;
            else if (given != g_brands.end()) f.name = given->second;
            f.named = !f.name.empty();
            if (!f.named) f.name = f.kind == "yours" ? f.owner + "'s Enterprises" : f.owner + "'s business";
        }
        return firms;
    }
    // A name made up by the model for a business that has none (yours: when you ask). One at a time. Any thread.
    void NameIt(const std::string& a_id)
    {
        if (!SkyNet::Available() || !PublicSendCustomPromptToLLM || !PublicGetVersion || PublicGetVersion() < 8) return;
        json ctx;
        {
            std::scoped_lock lock(g_mx);
            if (!g_naming.empty()) return;
            const auto firms = Firms();
            const auto it = firms.find(a_id);
            if (it == firms.end()) return;
            const auto& f = it->second;
            json staff = json::array(), names = json::array();
            std::set<std::string> trades;
            for (const auto* l : f.staff) {
                if (staff.size() < 12) staff.push_back({ { "name", l->name }, { "role", Util::Lower(l->role) }, { "place", l->place.empty() ? l->town : l->place } });
                trades.insert(Util::Lower(l->role));
            }
            for (const auto& [id, o] : firms) {
                if (o.named && names.size() < 40) names.push_back(o.name);
            }
            for (const auto& n : g_turnedDown) names.push_back(n);
            ctx = { { "owner", f.owner }, { "town", f.town }, { "trades", json(trades) }, { "staff", staff }, { "not_these", names } };
            g_naming = a_id;
        }
        const bool queued = PublicSendCustomPromptToLLM("oculory_firm_name", SnLink::Row().c_str(), Util::Dump(ctx).c_str(), [a_id](const char* a_response, int a_success) {
            std::string text = a_response ? a_response : "";
            if (!a_success) SnLink::RowFailed(text), text.clear();
            text = Util::Trim(text);
            if (const auto end = text.find('\n'); end != std::string::npos) text.resize(end);
            for (const char* q : { "\"", "*", "\xE2\x80\x9C", "\xE2\x80\x9D" }) {
                for (std::size_t at; (at = text.find(q)) != std::string::npos;) text.erase(at, std::strlen(q));
            }
            text = Util::Trim(text);
            if (text.ends_with(".") && !text.ends_with("..")) text.pop_back();
            if (text.size() > 48) text.clear();   // a sentence, not a name
            {
                std::scoped_lock lock(g_mx);
                g_naming.clear();
                if (!text.empty()) {
                    if (const auto old = g_brands.find(a_id); old != g_brands.end()) g_turnedDown.push_back(old->second);
                    while (g_turnedDown.size() > 8) g_turnedDown.erase(g_turnedDown.begin());
                    g_brands[a_id] = text;
                }
            }
            logger::info("Work: {}", text.empty() ? "no name came for " + a_id : "'" + a_id + "' is called " + text);
            if (a_id == "e:you") Browser::PushFirms();
        });
        if (!queued) {
            std::scoped_lock lock(g_mx);
            g_naming.clear();
        }
    }
    bool On() { return Flag("ecOn"); }

    // Something was bought from or sold to a shop in front of the counter: that town's market has more or less of it.
    void Traded(std::uint32_t a_form, int a_count)
    {
        if (!On()) return;
        auto* form = RE::TESForm::LookupByID(a_form);
        if (!form) return;
        int good = -1;
        switch (form->GetFormType()) {
        case RE::FormType::Weapon: case RE::FormType::Armor: {
            const auto* ench = form->As<RE::TESEnchantableForm>();
            const auto* arm = form->As<RE::TESObjectARMO>();
            good = ench && ench->formEnchanting ? Core::Charms : arm && arm->IsClothing() ? Core::Cloth : Core::Arms;
            break;
        }
        case RE::FormType::Ammo: good = Core::Arms, a_count /= 20; break;
        case RE::FormType::AlchemyItem: good = form->As<RE::AlchemyItem>()->IsFood() ? Core::Meat : Core::Potions; break;
        case RE::FormType::Ingredient: good = Core::Herbs; break;
        case RE::FormType::Book: good = Core::Books; break;
        case RE::FormType::Misc: {
            const auto name = Util::Lower(form->GetName() ? form->GetName() : "");
            good = name.find(" ore") != std::string::npos || name.find("ingot") != std::string::npos ? Core::Ore : name.find("hide") != std::string::npos || name.find("pelt") != std::string::npos || name.find("leather") != std::string::npos ? Core::Hides
                 : name.find("firewood") != std::string::npos ? Core::Wood : -1;
            break;
        }
        default: break;
        }
        if (good < 0 || !a_count) return;
        Util::RunOnGameThread([good, a_count]() {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* town = player ? Familiarity::TownOf(player->GetCurrentLocation()) : nullptr;
            if (!town || !town->GetName()) return;
            std::scoped_lock lock(g_mx);
            g_world.Trade(Util::GameText(town->GetName()), good, a_count);
        });
    }

    // From SkyrimNet's workers, out of World chat's own prompt ({{ oculory_job(uuid, role, place, kind, employer) }}): what
    // SeverActions says someone does. An empty role: no job there (any more). a_since: the day it began, when SeverActions
    // says so (below 0: it does not; its API is asked for that field).
    void Report(std::uint64_t a_uuid, const std::string& a_role, const std::string& a_place, const std::string& a_kind, const std::string& a_employer, int a_since)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_byUuid.find(a_uuid);
        if (it == g_byUuid.end()) return;
        auto& l = g_lives[it->second];
        l.asked = Today();
        const auto role = Title(a_role);
        if (role.empty()) {
            if (!l.kind.empty()) Change(it->second, l, l.own, {}, {}, {}, true);
            return;
        }
        const auto began = [&] {
            if (a_since >= 0 && a_since <= Today()) l.since = a_since, l.seen = true;   // the real date
        };
        if (l.kind == a_kind && l.role == role && l.employer == a_employer) {
            if (!a_place.empty()) l.place = a_place;
            return began();
        }
        const bool same = l.kind.empty() && l.role == role && a_kind == "labor";   // the trade they have always had, now with an employer's name
        if (same) l.kind = a_kind, l.employer = a_employer, l.place = a_place.empty() ? l.place : a_place;
        else Change(it->second, l, role, a_place, a_kind, a_employer, g_scannedDay >= 0 && l.asked > 0);
        began();
    }
    // Whom a prompt should ask SeverActions about: those who work for you, then these, each once a game day.
    json AskAbout(const std::vector<std::string>& a_names)
    {
        json out = json::array();
        if (!On() || !HasEnterprises() || !PublicHasDecorator || !PublicHasDecorator("sever_employment")) return out;
        const int today = Today();
        std::scoped_lock lock(g_mx);
        const auto add = [&](Life& a_l) {
            if (a_l.uuid && a_l.asked != today && out.size() < 12) out.push_back(a_l.uuid);
        };
        for (auto& [k, l] : g_lives) {
            if (g_retainers.contains(l.ref) || l.kind == "retainer") add(l);
        }
        for (const auto& n : a_names) {
            if (const auto it = g_lives.find(Util::Lower(n)); it != g_lives.end()) add(it->second);
        }
        return out;
    }
    // People who work for you: they belong in the channel, wherever they came from.
    std::vector<std::pair<std::string, std::string>> Retainers()
    {
        std::vector<std::pair<std::string, std::string>> out;
        if (!On() || !HasEnterprises()) return out;
        std::scoped_lock lock(g_mx);
        for (const auto& [k, l] : g_lives) {
            if (l.kind == "retainer" && !l.child) out.emplace_back(l.name, Util::Lower(l.role) + (l.place.empty() ? "" : " at " + l.place) + ", works for " + Util::PlayerName());
        }
        return out;
    }

    void Tick()   // game thread, about once a second
    {
        if (!On()) return;
        const auto now = Clock::now();
        if (now < g_nextLook) return;
        g_nextLook = now + 5s;
        if (HasEnterprises() && now >= g_nextRoster) {
            g_nextRoster = now + 2min;
            RosterBack::Ask(-1, 0);
        }
        if (HasEnterprises() && ReadSeverName()) Browser::PushFirms();
        const double days = Days();
        bool scan = false;
        {
            std::scoped_lock lock(g_mx);
            scan = !g_scanned || Today() - g_scannedDay >= 3 || Today() < g_scannedDay;
        }
        if (scan) return Scan();
        if (Flag("ecNames") && now >= g_nextName) {   // an NPC's business without a place of its own gets a name, once
            g_nextName = now + 4min;
            std::string id;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& [k, f] : Firms()) {
                    if (id.empty() && f.kind == "employer" && !f.named) id = k;
                }
            }
            if (!id.empty()) NameIt(id);
        }
        std::vector<Core::Tally> did;
        std::vector<std::pair<std::string, Core::Tally>> known;
        std::string trouble;
        std::vector<std::string> prices;
        {
            std::scoped_lock lock(g_mx);
            if (g_ran < 0 || g_ran > days) {   // a market with a past: a month of it before Oculory looks
                if (g_ran < 0) g_world.Run(24 * 30), g_world.Prices();
                g_ran = days;
                if (g_nextShock <= 0) g_nextShock = days + Rand(2, 6);
                return;
            }
            if (days - g_ran < 1.0 / 24) return;   // by the hour; after a sleep or a journey all of it at once
            did = g_world.Run((days - g_ran) * 24);
            g_ran = days;
            for (auto& t : did) {
                if (const auto it = g_lives.find(t.who); it != g_lives.end() && it->second.known) known.emplace_back(it->second.name, t);
            }
            for (const auto& [k, p] : g_world.People()) {
                const auto it = g_lives.find(k);
                if (it == g_lives.end() || !it->second.known) continue;
                if (p.gold <= 0 && p.high > 500) known.emplace_back(it->second.name, Core::Tally{ k, "ruined", -1 });
                if (p.earned >= 10000 && p.low < 50) known.emplace_back(it->second.name, Core::Tally{ k, "self_made", -1 });
            }
            if (Flag("ecTroubles") && days >= g_nextShock && !g_world.Towns().empty()) {
                g_nextShock = days + Rand(3, 9);
                auto town = std::next(g_world.Towns().begin(), static_cast<std::ptrdiff_t>(Rand(0, static_cast<float>(g_world.Towns().size()) - 0.01f)));
                if (town->second.people >= 0.6f && town->first != "the road") {
                    const auto& t = kTroubles[static_cast<std::size_t>(Rand(0, static_cast<float>(std::size(kTroubles)) - 0.01f))];
                    g_world.Hit({ town->first, t.good, Rand(0.0f, 0.3f), Rand(3, 9), t.why });
                    trouble = t.news;
                    if (const auto at = trouble.find("{town}"); at != std::string::npos) trouble.replace(at, 6, town->first);
                }
            }
            for (const auto& n : g_world.Prices()) {
                if (n.town == "the road" || g_world.Towns().at(n.town).people < 1.0f) continue;
                prices.push_back(n.times > 1.5 ? std::format("{} costs {:.1f} times the usual in {}{}.", Title(Core::kGoodName[n.good]), n.times, n.town, n.why.empty() ? "" : ": " + n.why)
                                 : n.times < 0.7 ? std::format("There is more {} in {} than anyone can use; it goes for {:.0f} % of its price.", Core::kGoodName[n.good], n.town, n.times * 100)
                                                 : std::format("{} is back at its usual price in {}.", Title(Core::kGoodName[n.good]), n.town));
            }
        }
        for (const auto& [name, t] : known) {
            if (t.n < 0) Ledger::Reach(name, t.stat, 1, false);
            else {
                Ledger::Count(name, t.stat, t.n);
                // 2.9.8: When artisans/cooks/alchemists craft during an active Craft Showcase quest, credit craft_showcase
                if ((t.stat == "forged" || t.stat == "brewed" || t.stat == "cooked") && Contests::ActiveStat("craft_showcase")) {
                    Ledger::Count(name, "craft_showcase", 1);
                }
            }
        }
        if (!trouble.empty()) {
            logger::info("Economy: {}", trouble);
            if (Flag("ecNews")) WorldChat::Announce({}, trouble, true);
        } else if (!prices.empty() && Flag("ecNews") && now >= g_nextPrice) {
            g_nextPrice = now + 12min;
            WorldChat::Announce({}, prices[static_cast<std::size_t>(Rand(0, static_cast<float>(prices.size()) - 0.01f))], false);
        }
    }

    // A dragon, a fire, a closed road: a town's goods run short for some days.
    void Hit(const std::string& a_town, const std::string& a_why)
    {
        if (!On()) return;
        std::scoped_lock lock(g_mx);
        if (!g_world.Towns().contains(a_town)) return;
        for (const int g : { static_cast<int>(Core::Crops), static_cast<int>(Core::Wood) }) g_world.Hit({ a_town, g, 0.3f, 4, a_why });
    }

    // ---- told to prompts and pages --------------------------------------------------------------------------------------
    // "a blacksmith in Whiterun for 12 years; business: doing well, short of ore": for the writers of a turn.
    std::string Line(const std::string& a_name)
    {
        if (!On()) return {};
        std::scoped_lock lock(g_mx);
        const auto key = Util::Lower(a_name);
        const auto it = g_lives.find(key);
        if (it == g_lives.end() || it->second.role.empty() || it->second.child) return {};
        const auto& l = it->second;
        std::string out = Util::Lower(l.role) + (l.place.empty() ? l.town.empty() ? "" : " in " + l.town : " at " + l.place);
        if (l.kind == "retainer") out += ", working for " + Util::PlayerName();
        else if (!l.employer.empty()) out += ", working for " + l.employer;
        const int span = Today() - l.since;
        out += span < 1 ? ", as of today" : (l.seen || l.kind.empty() ? ", for " : ", for at least ") + SpanText(span);
        if (const auto* p = g_world.Find(key); p && p->trade >= 0) {
            const auto m = g_world.Towns().find(p->town);
            out += "; " + Fortune(*p, m == g_world.Towns().end() ? nullptr : &m->second);
        }
        return out;
    }
    // The work card of a profile: what, where, since when, for whom, and what they did before.
    json WorkOf(const std::string& a_name)
    {
        if (!On()) return nullptr;
        std::scoped_lock lock(g_mx);
        const auto key = Util::Lower(a_name);
        const auto it = g_lives.find(key);
        if (it == g_lives.end() || it->second.role.empty()) return nullptr;
        const auto& l = it->second;
        const int today = Today();
        json out = { { "role", l.role }, { "place", l.place }, { "town", l.town }, { "kind", l.kind }, { "employer", l.kind == "retainer" ? Util::PlayerName() : l.employer }, { "time", SpanText(today - l.since) },
            { "since", DateText(l.since, l.since < 0) }, { "atLeast", !l.seen && !l.kind.empty() } };
        json before = json::array();
        for (auto b = l.before.rbegin(); b != l.before.rend(); ++b) {
            before.push_back({ { "role", b->role }, { "place", b->place }, { "for", b->for_ == "you" ? Util::PlayerName() : b->for_ }, { "from", DateText(b->from, b->from < 0) }, { "to", DateText(b->to, false) }, { "time", SpanText(b->to - b->from) } });
        }
        out["before"] = before;
        if (const auto* p = g_world.Find(key); p && p->trade >= 0) {
            const auto m = g_world.Towns().find(p->town);
            out["fortune"] = Fortune(*p, m == g_world.Towns().end() ? nullptr : &m->second);
        }
        if (l.kind == "retainer") out["page"] = "e:you";
        else if (!l.employer.empty()) out["page"] = "e:" + Util::Lower(l.employer);
        else if (!l.place.empty()) out["page"] = "w:" + Util::Lower(l.place);
        return out;
    }
    // 2.9.3: Categorize and enrich every SkyBook business with an illustrated sign category, slug, URL, and lore description.
    std::string FirmSlug(std::string_view a_s)
    {
        std::string out;
        bool dash = false;
        for (unsigned char c : a_s) {
            if (std::isalnum(c)) {
                out.push_back(static_cast<char>(std::tolower(c)));
                dash = false;
            } else if (!out.empty() && !dash) {
                out.push_back('-');
                dash = true;
            }
        }
        while (!out.empty() && out.back() == '-') out.pop_back();
        return out;
    }

    struct FirmMeta { std::string category, desc, tagline; };
    FirmMeta ClassifyFirm(const std::string& a_name, const std::string& a_town, const std::string& a_kind, const std::vector<std::string>& a_sells)
    {
        const auto l = Util::Lower(a_name);
        const std::string where = a_town.empty() ? "Skyrim" : a_town;
        if (a_kind == "yours") {
            return { "yours", "Your own growing enterprise on the resonance network — manage staff, post job openings, and expand your holdings across " + where + ".", "Player Enterprise" };
        }
        // Curated lore descriptions for Skyrim's iconic establishments
        if (l.find("bannered mare") != std::string::npos) return { "inn", "Whiterun's beloved central tavern and hearth. Warm spiced mead, live bard music, fresh stew, and the liveliest rumour mill in central Skyrim.", "Tavern & Hearth" };
        if (l.find("warmaiden") != std::string::npos) return { "forge", "Whiterun's front-gate smithy forged by Adrianne Avenicci and Ulfberth War-Bear. Dependable iron, steel, and custom battle arms straight off the anvil.", "Blacksmith & Armory" };
        if (l.find("skyforge") != std::string::npos) return { "forge", "Ancient Nord forge older than Whiterun itself, tended by Master Smith Eorlund Gray-Mane. Renowned across Tamriel for razor-keen Skyforge steel.", "Master Forge" };
        if (l.find("belethor") != std::string::npos) return { "market", "Belethor's eccentric Whiterun general store dealing in trinkets, odds and ends, surplus gear, and hard-driven bargains of every conceivable stripe.", "General Goods" };
        if (l.find("arcadia") != std::string::npos) return { "alchemy", "Whiterun's premier apothecary on the Plains District market. Stocked with restorative potions, rare alchemical reagents, and custom herbal brews.", "Apothecary & Alchemy" };
        if (l.find("drunken huntsman") != std::string::npos) return { "market", "Elrindir's archery outfitter and hunter's watering hole just inside Whiterun's gate. Bows, fletched arrows, pelts, and quiet evening ale.", "Fletcher & Tavern" };
        if (l.find("candlehearth") != std::string::npos) return { "inn", "Windhelm's historic stone tavern glowing against the Eastmarch frost. Hearty Nord fare, roaring hearth fire, and warm beds for travellers.", "Historic Inn" };
        if (l.find("new gnisis") != std::string::npos) return { "inn", "The heart of Windhelm's Gray Quarter — Dunmer cornerclub serving sujamma, flin, ash yams, and sharp conversation late into the night.", "Dunmer Cornerclub" };
        if (l.find("winking skeever") != std::string::npos) return { "inn", "Solitude's bustling flagship tavern by the main gate. Imperial wines, roasted pheasant, bard songs, and news from every corner of the Empire.", "Capital Tavern" };
        if (l.find("black-briar") != std::string::npos) return { "inn", "Maven Black-Briar's famed Riften brewing empire. Dominant producer of Skyrim's richest honeyed mead, shipped by barrel to every hold.", "Meadery & Hospitality" };
        if (l.find("ragged flagon") != std::string::npos) return { "inn", "Riften's subterranean Ratway watering hole tucked beneath the canals. Dim lantern light, strong drink, and discreet deals for those in the know.", "Ratway Cistern Bar" };
        if (l.find("bee and barb") != std::string::npos || l.find("keerava") != std::string::npos) return { "inn", "Riften's lakeside Argonian-run inn known for Velvet LeChance, White-Gold Tower cocktails, warm rooms, and steady canal-side trade.", "Lakeside Tavern" };
        if (l.find("sleeping giant") != std::string::npos) return { "inn", "Riverwood's cosy timber-framed riverside inn welcoming travellers between Helgen and Whiterun with fresh bread, mead, and quiet rooms.", "Riverside Inn" };
        if (l.find("silver-blood") != std::string::npos) return { "inn", "Markarth's Dwemer-carved stone inn in the shadow of Understone Keep. Popular with Reach merchants, prospectors, and weary caravan guards.", "Stone-Hall Inn" };
        if (l.find("frozen hearth") != std::string::npos) return { "inn", "Winterhold's sole refuge against the Sea of Ghosts. Warmed by a roaring fire and frequented by College mages and hardy northern travellers.", "Northern Hearth" };
        if (l.find("dead man") != std::string::npos) return { "inn", "Falkreath's famously grim-named yet welcoming tavern serving timbermen, hunters, and mourners visiting the hold's sprawling pine cemeteries.", "Forest Tavern" };
        if (l.find("moorside") != std::string::npos) return { "inn", "Morthal's quiet marsh-edge inn offering dry boots, hot broth, and refuge from the mists of Hjaalmarch.", "Marshside Inn" };
        if (l.find("frostfruit") != std::string::npos) return { "inn", "Rorikstead's thriving farming-village tavern known for crisp produce, fresh-baked pies, and honest plains hospitality.", "Village Inn" };
        if (l.find("four shields") != std::string::npos) return { "inn", "Dragon Bridge's roadside inn perched beside the ancient carved stone crossing on the road to Solitude.", "Roadside Tavern" };
        if (l.find("windpeak") != std::string::npos) return { "inn", "Dawnstar's harbor-front tavern keeping sailors, miners, and Pale guards warm against the arctic wind.", "Harbor Tavern" };
        if (l.find("retching netch") != std::string::npos) return { "inn", "Raven Rock's ash-weathered cornerclub on Solstheim, pouring genuine Sujamma and Mazte for Redoran settlers and Dunmer travellers.", "Solstheim Cornerclub" };
        if (l.find("elgrim") != std::string::npos) return { "alchemy", "Riften's canal-side apothecary blending rare Rift flora into potent philters, poisons, and restorative tinctures.", "Apothecary & Alchemy" };
        if (l.find("angeline") != std::string::npos) return { "alchemy", "Solitude's refined apothecary shop stocking Imperial-grade elixirs, aromatics, and carefully distilled potions.", "Apothecary & Aromatics" };
        if (l.find("white phial") != std::string::npos) return { "alchemy", "Windhelm's storied alchemy house named after the legendary self-refilling phial of Curalmil.", "Ancient Apothecary" };
        if (l.find("radiant raiment") != std::string::npos) return { "market", "Solitude's haute-couture clothier supplying fine silks, noble robes, enchanted circlets, and sharp sartorial opinions.", "Fine Clothier" };
        if (l.find("dragonsreach") != std::string::npos) return { "court", "The ancient timber palace of Whiterun atop the hill — seat of the Jarl, steward's hall, and court wizard's arcane chambers.", "Jarl's Hold Palace" };
        if (l.find("blue palace") != std::string::npos) return { "court", "Solitude's grand imperial-styled palace overlooking the Sea of Ghosts — seat of Haafingar's court and royal patronage.", "Royal Court" };
        if (l.find("understone") != std::string::npos) return { "court", "Markarth's monumental Dwemer-built fortress palace housing the Jarl of the Reach, royal smithy, and Calcelmo's museum.", "Dwemer Fortress Court" };
        if (l.find("palace of the kings") != std::string::npos) return { "court", "Windhelm's ancient stone hall built by Ysgramor's heirs — seat of Eastmarch and the Stormcloak war council.", "Ancient Seat of Kings" };
        if (l.find("mistveil") != std::string::npos) return { "court", "Riften's fortified stone keep overlooking Lake Honrich — seat of the Rift's court, guard barracks, and court mage.", "Hold Fortress" };
        if (l.find("highmoon") != std::string::npos || l.find("longhouse") != std::string::npos) return { "court", "The Jarl's timber longhouse and governing hall of " + where + ", managing hold decrees, bounties, and civic patronage.", "Jarl's Longhouse" };

        // Contextual category fallback
        std::string cat = "market", tag = "Local Business";
        if (l.find("inn") != std::string::npos || l.find("tavern") != std::string::npos || l.find("mead") != std::string::npos || l.find("pub") != std::string::npos || l.find("hearth") != std::string::npos || l.find("ale") != std::string::npos || l.find("club") != std::string::npos || l.find("hospitality") != std::string::npos) {
            cat = "inn"; tag = "Inn & Tavern";
        } else if (l.find("smith") != std::string::npos || l.find("forge") != std::string::npos || l.find("anvil") != std::string::npos || l.find("armour") != std::string::npos || l.find("armor") != std::string::npos) {
            cat = "forge"; tag = "Blacksmith & Forge";
        } else if (l.find("alchem") != std::string::npos || l.find("elixir") != std::string::npos || l.find("cauldron") != std::string::npos || l.find("potion") != std::string::npos || l.find("apothecar") != std::string::npos || l.find("aromatic") != std::string::npos) {
            cat = "alchemy"; tag = "Apothecary & Alchemy";
        } else if (l.find("mill") != std::string::npos || l.find("lumber") != std::string::npos || l.find("saw") != std::string::npos || l.find("timber") != std::string::npos) {
            cat = "mill"; tag = "Lumber & Mill";
        } else if (l.find("mine") != std::string::npos || l.find("vein") != std::string::npos || l.find("ore") != std::string::npos || l.find("smelt") != std::string::npos || l.find("quarry") != std::string::npos) {
            cat = "mine"; tag = "Mine & Smelter";
        } else if (l.find("farm") != std::string::npos || l.find("stable") != std::string::npos || l.find("grain") != std::string::npos || l.find("orchard") != std::string::npos || l.find("ranch") != std::string::npos) {
            cat = "farm"; tag = "Farm & Stables";
        } else if (l.find("keep") != std::string::npos || l.find("palace") != std::string::npos || l.find("jarl") != std::string::npos || l.find("hall") != std::string::npos) {
            cat = "court"; tag = "Civic Hall & Court";
        } else if (l.find("temple") != std::string::npos || l.find("shrine") != std::string::npos || l.find("chapel") != std::string::npos || l.find("sanctuary") != std::string::npos) {
            cat = "temple"; tag = "Temple & Sanctuary";
        } else if (l.find("mage") != std::string::npos || l.find("arcane") != std::string::npos || l.find("enchant") != std::string::npos || l.find("spell") != std::string::npos) {
            cat = "arcane"; tag = "Arcane & Enchanting";
        } else if (!a_sells.empty()) {
            const auto first = Util::Lower(a_sells.front());
            if (first.find("arms") != std::string::npos || first.find("armour") != std::string::npos) { cat = "forge"; tag = "Arms & Smithy"; }
            else if (first.find("potion") != std::string::npos) { cat = "alchemy"; tag = "Apothecary"; }
            else if (first.find("enchant") != std::string::npos) { cat = "arcane"; tag = "Enchanted Goods"; }
            else if (first.find("ore") != std::string::npos) { cat = "mine"; tag = "Mining & Ore"; }
            else if (first.find("timber") != std::string::npos) { cat = "mill"; tag = "Timber & Mill"; }
            else if (first.find("grain") != std::string::npos || first.find("food") != std::string::npos) { cat = "farm"; tag = "Provisions & Produce"; }
        }
        std::string goodsLine;
        for (std::size_t i = 0; i < a_sells.size() && i < 3; ++i) {
            if (i) goodsLine += ", ";
            goodsLine += a_sells[i];
        }
        std::string desc = goodsLine.empty()
            ? std::format("Established {} operating in {}, connected to Skyrim's trade and recruitment network.", Util::Lower(tag), where)
            : std::format("{} in {} specializing in {}. Open for trade, local work, and custom orders.", tag, where, goodsLine);
        return { cat, desc, tag };
    }

    // Businesses for SkyBook: yours, other NPCs' and every shop, inn, mill and mine with somebody at work.
    json Businesses()
    {
        json out = json::array();
        if (!On()) return out;
        std::scoped_lock lock(g_mx);
        const int today = Today();
        for (const auto& [id, f] : Firms()) {
            json staff = json::array();
            std::set<int> goods;
            for (const auto* l : f.staff) {
                staff.push_back({ { "name", l->name }, { "role", l->role }, { "place", l->place }, { "town", l->town }, { "time", SpanText(today - l->since) }, { "since", DateText(l->since, l->since < 0) }, { "atLeast", !l->seen && !l->kind.empty() } });
                if (const int t = Core::TradeIndex(LifeTrade(*l)); t >= 0 && Core::kTrades[static_cast<std::size_t>(t)].makes >= 0) goods.insert(Core::kTrades[static_cast<std::size_t>(t)].makes);
            }
            json sells = json::array();
            std::vector<std::string> sellsVec;
            for (const int g : goods) {
                sells.push_back(Core::kGoodName[g]);
                sellsVec.emplace_back(Core::kGoodName[g]);
            }
            const auto slug = FirmSlug(f.name);
            const auto meta = ClassifyFirm(f.name, f.town, f.kind, sellsVec);
            out.push_back({ { "id", id }, { "slug", slug }, { "url", "http://skyrim.net/skybook/business/" + slug }, { "name", f.name }, { "town", f.town }, { "kind", f.kind }, { "category", meta.category }, { "tagline", meta.tagline }, { "desc", meta.desc }, { "owner", f.owner }, { "staff", staff }, { "sells", sells }, { "suggest", f.kind == "yours" && g_severName.empty() && SkyNet::Available() }, { "sever", f.kind == "yours" && !g_severName.empty() }, { "naming", g_naming == id } });
        }
        return out;
    }
    void LookAgain()   // a setting of ours changed: the people are looked at again
    {
        std::scoped_lock lock(g_mx);
        g_scannedDay = -100;
    }
    void SetBrand(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto name = Util::Utf8Prefix(Util::Trim(a_name), 48);
        if (name.empty()) g_brands.erase("e:you");   // back to its place's name, or none
        else g_brands["e:you"] = name;
    }

    // Everyone with a trade whom a_can lets through. It takes World chat's lock, and World chat asks here while holding that
    // one: so it is never called under g_mx.
    std::set<std::string> Allowed(const std::function<bool(const std::string&)>& a_can)
    {
        std::vector<std::string> names;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [k, l] : g_lives) {
                if (!l.child && g_world.Find(k) && (l.known || l.kind == "retainer")) names.push_back(l.name);
            }
        }
        std::set<std::string> out;
        for (auto& n : names) {
            if (a_can(n)) out.insert(std::move(n));
        }
        return out;
    }
    // Wares from those who make them, your workers' first (WTS): who, what, for how much, where. Prices are the market's.
    std::optional<Ware> PickWare(const std::function<bool(const std::string&)>& a_can)
    {
        if (!On() || !Flag("ecAds")) return std::nullopt;
        const auto can = Allowed(a_can);
        std::scoped_lock lock(g_mx);
        auto firms = Firms();
        std::vector<const Life*> own, others;
        for (const auto& [k, l] : g_lives) {
            const int t = Core::TradeIndex(LifeTrade(l));
            if (l.child || t < 0 || Core::kTrades[static_cast<std::size_t>(t)].makes < 0 || !g_world.Find(k) || (!l.known && l.kind != "retainer")) continue;
            (l.kind == "retainer" ? own : others).push_back(&l);
        }
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::shuffle(own.begin(), own.end(), rng);
        std::shuffle(others.begin(), others.end(), rng);
        std::vector<const Life*> all;
        if (Rand(0, 1) < 0.6f) all.insert(all.end(), own.begin(), own.end());
        all.insert(all.end(), others.begin(), others.end());
        for (const auto* l : all) {
            if (!can.contains(l->name)) continue;
            const auto* p = g_world.Find(Util::Lower(l->name));
            const auto m = g_world.Towns().find(p->town);
            const int good = Core::kTrades[static_cast<std::size_t>(p->trade)].makes;
            if (m == g_world.Towns().end() || m->second.stock[good] < 2) continue;
            std::vector<const Lot*> lots;
            for (const auto& i : kLots) {
                if (i.good != good && !(good == Core::Hides && i.good == Core::Meat)) continue;
                const auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(i.form);
                if (form && form->GetName() && *form->GetName() && form->GetGoldValue() > 0) lots.push_back(&i);
            }
            if (lots.empty()) continue;
            const auto* lot = lots[static_cast<std::size_t>(Rand(0, static_cast<float>(lots.size()) - 0.01f))];
            const auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(lot->form);
            const int count = std::clamp(static_cast<int>(Rand(static_cast<float>(lot->least), static_cast<float>(lot->most) + 0.99f)), 1, std::max(1, static_cast<int>(m->second.stock[lot->good])));
            const int each = std::max(1, static_cast<int>(std::lround(form->GetGoldValue() * m->second.Price(lot->good) / Core::kPrice[lot->good] * Rand(0.9f, 1.15f))));
            const auto name = Util::GameText(form->GetName());
            Ware w{ l->name, l->role, count > 1 ? std::to_string(count) + " " + name : name, count * each, l->place, l->town,
                l->kind == "retainer" ? Util::PlayerName() : l->employer, l->kind == "retainer" ? firms["e:you"].name : std::string{}, lot->form, name, count, each };
            return w;
        }
        return std::nullopt;
    }
    // Who runs short of what their trade takes: a request with a reason (WTB): name, what.
    std::optional<std::pair<std::string, std::string>> PickNeed(const std::function<bool(const std::string&)>& a_can)
    {
        if (!On() || !Flag("ecAds")) return std::nullopt;
        const auto can = Allowed(a_can);
        std::scoped_lock lock(g_mx);
        std::vector<std::pair<std::string, std::string>> all;
        for (const auto& [k, p] : g_world.People()) {
            const auto it = g_lives.find(k);
            const auto m = g_world.Towns().find(p.town);
            if (it == g_lives.end() || !it->second.known || m == g_world.Towns().end() || !can.contains(it->second.name)) continue;
            const auto& t = Core::kTrades[static_cast<std::size_t>(p.trade)];
            for (const int g : { t.needs, t.needsToo }) {
                if (g < 0 || m->second.Price(g) < Core::kPrice[g] * 1.35) continue;
                std::string why;
                for (const auto& s : g_world.Shocks()) {
                    if (s.town == p.town && s.good == g) why = s.why;
                }
                all.emplace_back(it->second.name, std::format("{} for their work as {} in {}: there is hardly any to be had there{}, and they will pay about {} gold a piece", Core::kGoodName[g], Util::Lower(it->second.role), p.town,
                                                      why.empty() ? "" : " (" + why + ")", std::max(1, static_cast<int>(std::lround(m->second.Price(g))))));
            }
        }
        if (all.empty()) return std::nullopt;
        return all[static_cast<std::size_t>(Rand(0, static_cast<float>(all.size()) - 0.01f))];
    }
    // Gold between two people for something agreed in a whisper; hurt people do not work for a while.
    void Pay(const std::string& a_from, const std::string& a_to, int a_gold)
    {
        std::scoped_lock lock(g_mx);
        if (auto* p = g_world.Find(Util::Lower(a_from))) p->gold = std::max(0.0, p->gold - a_gold);
        if (auto* p = g_world.Find(Util::Lower(a_to))) p->gold += a_gold, p->earned += a_gold;
    }
    void LaidUp(const std::string& a_who, int a_days)
    {
        std::scoped_lock lock(g_mx);
        if (auto* p = g_world.Find(Util::Lower(a_who))) p->lost = std::max(p->lost, a_days);
    }
    std::string TradeOf(const std::string& a_who)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_lives.find(Util::Lower(a_who));
        return it == g_lives.end() ? std::string{} : LifeTrade(it->second);
    }
    std::vector<std::string> Known(const std::vector<std::string>& a_trades)
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_mx);
        for (const auto& [k, l] : g_lives) {
            if (!l.known || l.child || std::find(a_trades.begin(), a_trades.end(), LifeTrade(l)) == a_trades.end()) continue;
            const auto* p = g_world.Find(k);
            if (p && p->lost <= 0) out.push_back(l.name);
        }
        return out;
    }
    int GoldOf(const std::string& a_who)
    {
        std::scoped_lock lock(g_mx);
        const auto* p = g_world.Find(Util::Lower(a_who));
        return p ? static_cast<int>(p->gold) : -1;
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json lives = json::object();
        for (const auto& [k, l] : g_lives) {
            // only what the next scan could not tell again: a job that changed, and those Oculory saw begin
            if (l.before.empty() && l.kind.empty() && !l.seen) continue;
            json before = json::array();
            for (const auto& b : l.before) before.push_back({ b.role, b.place, b.for_, b.from, b.to });
            lives[k] = { { "n", l.name }, { "own", l.own }, { "role", l.role }, { "place", l.place }, { "town", l.town }, { "since", l.since }, { "seen", l.seen }, { "kind", l.kind }, { "for", l.employer }, { "before", before } };
        }
        json since = json::object();   // the day each other job began, so it stays the same date as the game goes on
        for (const auto& [k, l] : g_lives) {
            if (!lives.contains(k) && !l.role.empty()) since[k] = l.since;
        }
        return { { "world", g_world.Save() }, { "lives", lives }, { "since", since }, { "ran", g_ran }, { "shock", g_nextShock }, { "brands", json(g_brands) } };
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_world.Load(a_j.value("world", json::object()));
        g_ran = a_j.value("ran", -1.0), g_nextShock = a_j.value("shock", 0.0);
        for (const auto all = a_j.value("brands", json::object()); const auto& [k, n] : all.items()) {
            if (n.is_string()) g_brands[k] = n.get<std::string>();
        }
        for (const auto all = a_j.value("lives", json::object()); const auto& [k, j] : all.items()) {
            if (!j.is_object()) continue;
            Life l;
            l.name = j.value("n", k), l.own = j.value("own", ""), l.role = j.value("role", ""), l.place = j.value("place", ""), l.town = j.value("town", ""), l.since = j.value("since", 0), l.seen = j.value("seen", false),
            l.kind = j.value("kind", ""), l.employer = j.value("for", "");
            for (const auto& b : j.value("before", json::array())) {
                if (b.is_array() && b.size() == 5) l.before.push_back({ b[0].get<std::string>(), b[1].get<std::string>(), b[2].get<std::string>(), b[3].get<int>(), b[4].get<int>() });
            }
            g_lives[k] = std::move(l);
        }
        for (const auto all = a_j.value("since", json::object()); const auto& [k, d] : all.items()) {
            if (d.is_number_integer()) g_since[k] = d.get<int>();
        }
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_world = Core::World{ std::random_device{}() };
        g_lives.clear(), g_byUuid.clear(), g_retainers.clear(), g_reading.clear(), g_since.clear(), g_brands.clear(), g_turnedDown.clear();
        g_severName.clear(), g_severRead = false;   // another save, another name: read again
        g_ran = -1, g_nextShock = 0, g_scannedDay = -100, g_scanned = false;
        g_nextLook = Clock::now() + 12s, g_nextRoster = Clock::now() + 20s, g_nextPrice = Clock::now() + 5min, g_nextName = Clock::now() + 3min;
    }
}
