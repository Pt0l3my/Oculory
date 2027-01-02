#include "Oculory.h"

#include "LedgerCore.h"

// Achievements (2.3.0): the ledger of what everyone on Oculory has done, NPCs and you alike. LedgerCore.h has the rules
// (ladders of up to ten steps in four tiers, secrets, bonuses), SKSE/Plugins/Oculory/achievements.json the catalogue;
// here the rest of Oculory counts into it and what is reached is rewarded and told:
//  - A step earns Flare points and a little renown, and for good a small bonus (0.1 to 1 %, a secret 1 to 3 %) on the
//    points or the renown its owner earns from then on (lgBonusMax, lgRenownBonusMax at most in all).
//  - Renown for taking part (friends, replies, pictures, parties) and for steps is the same small amount for everyone,
//    and at most lgRenownDaily a day each, so nobody grinds past those whose posts people like.
//  - Gold and Aetherium steps, secrets and whatever nobody in Skyrim had before are news; their owner may bring it up
//    in World (lgBrag), and writers know what they are close to (lgGoals), which has them ask for friends, post
//    pictures or advertise a little more.
// Counting is allowed from anywhere, also under other locks: nothing here calls out while holding g_mx; rewards and
// news wait for Tick.

namespace
{
    using Clock = std::chrono::steady_clock;
    using LedgerCore::Unlock;

    std::atomic<bool> g_catchUp{ false };   // 2.5.0
    std::mutex g_mx;
    LedgerCore::Book g_book;
    std::map<std::string, std::string> g_names;            // small letters -> as shown
    std::set<std::string> g_gods;                          // they have no ledger
    std::map<std::string, std::pair<int, int>> g_streak;   // who -> the last day they posted, days in a row
    std::map<std::string, std::pair<long, long>> g_slots;  // "who|stat" -> the slot (a day, an hour), how many in it
    struct Grant
    {
        std::string who;
        int renown = 0, points = 0;
        std::string why;
    };
    std::deque<Grant> g_grants;
    std::deque<Unlock> g_unlocked;
    struct Told
    {
        std::vector<std::string> who;
        std::string text;
        bool talk = false;
    };
    std::deque<Told> g_news;
    struct Brag
    {
        std::string who, name, what, tier;
        bool first = false;
        Clock::time_point until;
    };
    std::deque<Brag> g_brags;
    std::map<std::string, int> g_todayPoints;   // "" the player: points earned today, for the card
    int g_pointsDay = -1;
    Clock::time_point g_nextNews{}, g_nextLook{};
    std::atomic<bool> g_dirty{ false };
    // 2.8.8: Universal spell-learning detector (tracks SeverActions, SkyrimNet, Oculory Trade lessons, and any AddSpell mod)
    std::unordered_set<RE::FormID> g_knownSpells;
    bool g_spellsSeeded = false;
    int g_vanillaSpellCredits = 0;   // credits already accounted for by TESTrackedStatsEvent("Spells Learned")
    long g_lastVanillaSpells = -1;
    Clock::time_point g_nextSpellCheck{};

    bool IsLearnableSpell(const RE::SpellItem* a_sp)
    {
        if (!a_sp || a_sp->GetSpellType() != RE::MagicSystem::SpellType::kSpell) return false;
        const char* n = a_sp->GetName();
        return n && *n;
    }

    void ScanPlayerSpells()   // game thread
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return;
        std::vector<std::pair<RE::FormID, std::string>> newlyLearned;
        const auto inspect = [&](RE::SpellItem* a_sp) {
            if (!IsLearnableSpell(a_sp)) return;
            const auto fid = a_sp->GetFormID();
            if (!g_spellsSeeded) {
                g_knownSpells.insert(fid);
            } else if (g_knownSpells.insert(fid).second) {
                newlyLearned.emplace_back(fid, Util::GameText(a_sp->GetName()));
            }
        };
        for (auto* sp : player->GetActorRuntimeData().addedSpells) inspect(sp);
        if (const auto* base = player->GetActorBase(); base && base->actorEffects) {
            const auto* list = base->actorEffects;
            for (std::uint32_t i = 0; i < list->numSpells; ++i) inspect(list->spells[i]);
        }
        if (!g_spellsSeeded) {
            g_spellsSeeded = true;
            return;
        }
        for (const auto& [fid, name] : newlyLearned) {
            bool coveredByVanilla = false;
            {
                std::scoped_lock lock(g_mx);
                if (g_vanillaSpellCredits > 0) {
                    --g_vanillaSpellCredits;
                    coveredByVanilla = true;
                }
            }
            if (!coveredByVanilla) {
                logger::info("Ledger: detected spell learned '{}' ({:08X}) via non-tome source", name, fid);
                Ledger::Count("", "spells", 1);
            }
        }
    }

    bool Flag(const char* a_key)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() && v.get<bool>();
    }
    int Num(const char* a_key, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_lo, a_lo, a_hi);
    }
    int Day()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<int>(cal->GetDaysPassed()) : 0;
    }
    long Hour()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<long>(cal->GetDaysPassed() * 24.0f) : 0;
    }
    std::string Key(const std::string& a_name)
    {
        const auto low = Util::Lower(Util::Trim(a_name));
        return low == Util::Lower(Util::PlayerName()) ? std::string{} : low;
    }
    std::string Shown(const std::string& a_key)   // g_mx held
    {
        if (a_key.empty()) return Util::PlayerName();
        const auto it = g_names.find(a_key);
        return it == g_names.end() ? a_key : it->second;
    }
    // g_mx held; false for a god, or with the ledger off
    bool Enter(const std::string& a_name, std::string& a_key)
    {
        a_key = Key(a_name);
        if (g_gods.contains(a_key) || (a_key.empty() && !Flag("lgPlayer"))) return false;
        if (!a_key.empty()) g_names[a_key] = Util::Trim(a_name);
        return true;
    }
    void Take(std::vector<Unlock> a_got)   // g_mx held
    {
        for (auto& u : a_got) g_unlocked.push_back(std::move(u));
        g_dirty = true;
    }
    constexpr int kPoints[4] = { 50, 150, 400, 1000 }, kRenown[4] = { 1, 2, 4, 8 };

    // ---- your own deeds, as the game counts them ---------------------------------------------------------------------
    struct GameStat
    {
        const char* name;
        const char* stat;
        bool sum;   // several of the game's counters in one of ours
    };
    constexpr GameStat kStats[] = { { "Dungeons Cleared", "dungeons", false }, { "Quests Completed", "quests", false }, { "Locations Discovered", "places", false },
        { "Words Of Power Learned", "words", false }, { "Undead Killed", "undead", false }, { "Automatons Killed", "machines", false }, { "Locks Picked", "locks", false },
        { "Books Read", "books", false }, { "Animals Killed", "hunted", false }, { "Weapons Made", "forged", true }, { "Armor Made", "forged", true }, { "Potions Mixed", "brewed", true },
        { "Poisons Mixed", "brewed", true }, { "Magic Items Made", "enchanted", false }, { "Items Stolen", "thefts", true }, { "Pockets Picked", "thefts", true },
        { "Gold Found", "gold", false }, { "Dragon Souls Collected", "dragons", false },
        // 2.8.0: for more kinds of quests
        { "Standing Stones Found", "stones", false }, { "Chests Looted", "chests", false }, { "Food Eaten", "eaten", false }, { "Training Sessions", "trained", false }, { "Barters", "barters", false }, { "Persuasions", "persuaded", false },
        { "Creatures Killed", "creatures", false }, { "Daedra Killed", "daedra", false }, { "Brawls Won", "brawls", false }, { "Times Shouted", "shouted", false }, { "Souls Trapped", "souls", false }, { "Weapons Improved", "improved", true },
        { "Armor Improved", "improved", true }, { "Ingredients Harvested", "picked", false }, { "Nirnroots Found", "nirnroots", false }, { "Wings Plucked", "wings", false }, { "Misc Objectives Completed", "favours", false },
        { "Spells Learned", "spells", false }, { "Skill Increases", "skills", false }, { "Skill Books Read", "lore", false }, { "Sneak Attacks", "sneaks", false }, { "Hours Slept", "slept", false } };

    // 2.6.4: gold that comes to you, whatever for: found, paid to you, for what you sold (the game's "Gold Found" need not have
    // what you sold in it). What you put into a chest and take out again is not earned.
    void Gold(const RE::TESContainerChangedEvent& a_ev, bool a_barter)
    {
        static std::mutex s_mx;
        static std::map<RE::FormID, long> s_put;
        long n = a_ev.itemCount;
        if (a_ev.oldContainer == a_ev.newContainer) return;
        if (!a_barter) {
            std::scoped_lock lock(s_mx);
            if (a_ev.oldContainer == 0x14) {
                if (a_ev.newContainer) s_put[a_ev.newContainer] += n;
                return;
            }
            if (const auto it = s_put.find(a_ev.oldContainer); it != s_put.end()) {
                const long back = std::min(it->second, n);
                n -= back;
                if ((it->second -= back) <= 0) s_put.erase(it);
            }
        }
        if (a_ev.newContainer == 0x14 && n > 0) Ledger::Count("", "gold", n);
    }

    class StatSink : public RE::BSTEventSink<RE::TESTrackedStatsEvent>, public RE::BSTEventSink<RE::ItemCrafted::Event>, public RE::BSTEventSink<RE::TESContainerChangedEvent>
    {
    public:
        static StatSink* Get()
        {
            static StatSink sink;
            return &sink;
        }
        // The game's own statistics, each with its new total: what you did before Oculory knew of it counts, quietly.
        RE::BSEventNotifyControl ProcessEvent(const RE::TESTrackedStatsEvent* a_ev, RE::BSTEventSource<RE::TESTrackedStatsEvent>*) override
        {
            if (!a_ev || a_ev->value <= 0 || !a_ev->stat.c_str() || !Ledger::On()) return RE::BSEventNotifyControl::kContinue;
            Ledger::GameStat(a_ev->stat.c_str(), a_ev->value);
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::ItemCrafted::Event* a_ev, RE::BSTEventSource<RE::ItemCrafted::Event>*) override
        {
            if (const auto* food = a_ev && a_ev->item ? a_ev->item->As<RE::AlchemyItem>() : nullptr; food && food->IsFood()) Ledger::Count("", "cooked");
            return RE::BSEventNotifyControl::kContinue;
        }
        // What you sell while the barter menu is open: counted for you, and it is in that town's market now.
        RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_ev, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
        {
            if (!a_ev || a_ev->itemCount <= 0 || (a_ev->oldContainer != 0x14 && a_ev->newContainer != 0x14)) return RE::BSEventNotifyControl::kContinue;
            auto* ui = RE::UI::GetSingleton();
            if (a_ev->baseObj == 0xF) {
                Gold(*a_ev, ui && ui->IsMenuOpen(RE::BarterMenu::MENU_NAME));
                return RE::BSEventNotifyControl::kContinue;
            }
            if (!ui || !ui->IsMenuOpen(RE::BarterMenu::MENU_NAME)) return RE::BSEventNotifyControl::kContinue;
            const bool sold = a_ev->oldContainer == 0x14;
            if (sold) Ledger::Count("", "sold", a_ev->itemCount);
            Economy::Traded(a_ev->baseObj, sold ? a_ev->itemCount : -a_ev->itemCount);
            return RE::BSEventNotifyControl::kContinue;
        }
    };
}

namespace Ledger
{
    bool On() { return Flag("lgOn"); }

    void Init()   // kDataLoaded
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        const auto path = std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"achievements.json";
        json doc;
        try {
            std::ifstream in(path);
            if (in) doc = json::parse(in);
        } catch (const std::exception& e) {
            logger::warn("Ledger: the catalogue could not be read: {}", e.what());
        }
        {
            std::scoped_lock lock(g_mx);
            std::string wrong;
            try {
                wrong = g_book.Read(doc.is_object() ? doc : json::object());
            } catch (const std::exception& e) {
                wrong = e.what();
            }
            if (!wrong.empty()) logger::warn("Ledger: something is wrong with the catalogue: {}", wrong);
            logger::info("Ledger: {} ladders and {} secrets", g_book.Ladders().size(), g_book.Secrets().size());
        }
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESTrackedStatsEvent>(StatSink::Get());
            holder->AddEventSink<RE::TESContainerChangedEvent>(StatSink::Get());
        }
        if (auto* src = RE::ItemCrafted::GetEventSource()) src->AddEventSink(StatSink::Get());
    }

    void Count(const std::string& a_who, const std::string& a_stat, long a_n)
    {
        if (!On() || a_n <= 0) return;
        std::scoped_lock lock(g_mx);
        std::string key;
        if (Enter(a_who, key)) Take(g_book.Add(key, a_stat, a_n));
    }
    void Reach(const std::string& a_who, const std::string& a_stat, long a_total, bool a_quiet)
    {
        if (!On() || a_total <= 0) return;
        std::scoped_lock lock(g_mx);
        std::string key;
        if (Enter(a_who, key)) Take(g_book.Reach(key, a_stat, a_total, a_quiet));
    }
    void CountIn(const std::string& a_who, const std::string& a_stat, bool a_hour)
    {
        if (!On()) return;
        const long slot = a_hour ? Hour() : Day();
        std::scoped_lock lock(g_mx);
        std::string key;
        if (!Enter(a_who, key)) return;
        auto& s = g_slots[key + "|" + a_stat];
        if (s.first != slot) s = { slot, 0 };
        Take(g_book.Reach(key, a_stat, ++s.second));
    }
    bool Once(const std::string& a_who, const std::string& a_what)
    {
        std::scoped_lock lock(g_mx);
        std::string key;
        if (!On() || !Enter(a_who, key) || g_book.Get(key, "once:" + a_what)) return false;
        g_book.Add(key, "once:" + a_what, 1, true);
        return true;
    }
    long Get(const std::string& a_who, const std::string& a_stat)
    {
        std::scoped_lock lock(g_mx);
        return g_book.Get(Key(a_who), a_stat);
    }
    // 2.5.0: for quests: what is counted from now on, everyone's; and what one of them is paid with.
    std::map<std::string, long> All(const std::string& a_stat)
    {
        std::scoped_lock lock(g_mx);
        auto out = g_book.All(a_stat);
        std::erase_if(out, [](const auto& p) { return g_gods.contains(p.first); });
        return out;
    }
    long Fresh(const std::string& a_who, const std::string& a_stat)
    {
        std::scoped_lock lock(g_mx);
        return g_book.Fresh(Key(a_who), a_stat);
    }
    std::string NameOf(const std::string& a_key)
    {
        std::scoped_lock lock(g_mx);
        return Shown(a_key);
    }
    void Reward(const std::string& a_who, int a_renown, int a_points, const std::string& a_why)   // game thread, or Tick gives it
    {
        if (!On()) {
            if (a_renown) WorldChat::Give(a_who, a_renown);
            if (a_points > 0) Shop::Earn(a_who, a_points, a_why);
            return;
        }
        std::scoped_lock lock(g_mx);
        g_grants.push_back({ a_who.empty() ? Util::PlayerName() : a_who, a_renown, a_points, a_why });
    }

    void SetTrade(const std::string& a_who, const std::string& a_trade)
    {
        std::scoped_lock lock(g_mx);
        std::string key;
        if (!a_who.empty() && Enter(a_who, key)) g_book.SetTrade(key, a_trade);
    }

    // One of the game's counters, by its name: several may make one of ours (weapons and armour made), the secrets have
    // the game's own names. The first time one is seen, all but the last step of it is counted quietly.
    void GameStat(const std::string& a_name, long a_value)
    {
        if (!On() || !Flag("lgPlayer")) return;
        const auto low = Util::Lower(a_name);
        std::scoped_lock lock(g_mx);
        const auto put = [&](const std::string& a_stat, long a_total) {
            if (g_book.Get({}, a_stat) == 0 && a_total > 1) Take(g_book.Reach({}, a_stat, a_total - 1, true));
            Take(g_book.Reach({}, a_stat, a_total));
        };
        for (const auto& s : kStats) {
            if (Util::Lower(s.name) != low) continue;
            if (std::string_view(s.stat) == "gold") return Take(g_book.Reach({}, "gold", a_value, true));   // 2.6.4: only what was there before: Gold counts it as it comes
            if (std::string_view(s.stat) == "spells") {   // 2.8.8: delta-based + credit so vanilla tomes and SeverActions/AddSpell never double-count or mask each other
                if (g_lastVanillaSpells < 0) {
                    g_lastVanillaSpells = a_value;
                    return put("spells", a_value);
                }
                if (a_value > g_lastVanillaSpells) {
                    const long delta = a_value - g_lastVanillaSpells;
                    g_lastVanillaSpells = a_value;
                    g_vanillaSpellCredits += static_cast<int>(delta);
                    Take(g_book.Add({}, "spells", delta));
                }
                return;
            }
            if (!s.sum) return put(s.stat, a_value);
            const auto part = "part:" + low;   // its share of ours
            const long had = g_book.Get({}, part);
            if (a_value <= had) return;
            g_book.Reach({}, part, a_value, true);
            const long total = g_book.Get({}, s.stat) + (a_value - had);
            return put(s.stat, total);
        }
        for (const auto& s : g_book.Secrets()) {
            if (Util::Lower(s.stat) == low) return put(s.stat, a_value);
        }
    }

    // Something of theirs went out in World or Trade. Any thread, any lock but this one's.
    void Posted(const std::string& a_who, const Post& a_p)
    {
        if (!On()) return;
        const int day = Day();
        const auto hourOfDay = Hour() % 24;
        {
            std::scoped_lock lock(g_mx);
            std::string key;
            if (!Enter(a_who, key)) return;
            const auto count = [&](const char* a_stat, long a_n = 1) { if (a_n > 0) Take(g_book.Add(key, a_stat, a_n)); };
            const long before = g_book.Get(key, "posts");
            count("posts");
            if (a_p.reply) count("replies");
            if (a_p.emojiOnly && a_p.reply) count("emojis");
            count("crabs", static_cast<long>(a_p.crabs.size()));
            if (a_p.crabPhotos > 0) count("crab_photos", a_p.crabPhotos);
            if (a_p.crabEmojis > 0) count("crab_emojis", a_p.crabEmojis);
            for (const auto& c : a_p.crabs) {   // which of them they have posted
                if (g_book.Get(key, "crab:" + c) == 0) g_book.Add(key, "crab:" + c, 1, true), count("crab_kinds");
            }
            if (a_p.meme) count("memes");
            if (a_p.memeVip) count("meme_vip");
            if (a_p.fitnessShot) count("fitness_shot");
            if (a_p.craftShowcase) count("craft_showcase");
            if (a_p.groupPhoto) count("group_photo");
            if (a_p.skyShot) count("sky_shot");
            if (a_p.linkShare) count("link_shares");
            count("selfies", a_p.selfies), count("photos", a_p.photos);
            if (a_p.wanted) count("wanted");
            if (a_p.self) count("self_replies");
            if (a_p.dungeon) count("sworn");
            if (hourOfDay == 3) count("insomniac");
            const auto low = Util::Lower(a_p.text);
            if (low.find("cloud district") != std::string::npos) count("cloud_said");
            for (const char* w : { "lighting", "bad light", "the light in", "this light" }) {
                if (low.find(w) != std::string::npos) {
                    count("light_said");
                    break;
                }
            }
            auto& hour = g_slots[key + "|hour_posts"];
            if (hour.first != Hour()) hour = { Hour(), 0 };
            Take(g_book.Reach(key, "hour_posts", ++hour.second));
            // days in a row, and what the first post of a day is worth: 25 points, 100 from a week on
            auto [it, fresh] = g_streak.try_emplace(key, std::pair{ day, 0 });
            auto& s = it->second;
            if (fresh || s.first != day) {
                if (!fresh && day - s.first >= 4 && before >= 20) count("touch_grass");
                s.second = !fresh && day == s.first + 1 ? s.second + 1 : 1;
                s.first = day;
                Take(g_book.Reach(key, "streak", s.second));
                if (Flag("lgActive")) g_grants.push_back({ Shown(key), 0, std::min(100, 25 + 12 * (s.second - 1)), "the day's first post" });
            }
        }
        if (Flag("lgActive")) {
            if (a_p.reply && !a_p.self) Took(a_who, 1, 0, "a reply");
            if (a_p.selfies + a_p.photos > 0) Took(a_who, 0, 10 * (a_p.selfies + a_p.photos), "a picture of their own");
        }
    }

    void Took(const std::string& a_who, int a_renown, int a_points, const std::string& a_why)
    {
        if (!On() || !Flag("lgActive")) return;
        std::scoped_lock lock(g_mx);
        std::string key;
        if (!Enter(a_who, key)) return;
        g_grants.push_back({ Shown(key), a_renown, a_points, a_why });
        while (g_grants.size() > 200) g_grants.pop_front();
    }

    int WithBonus(const std::string& a_who, bool a_renown, int a_amount)
    {
        if (!On() || a_amount <= 0) return a_amount;
        const double cap = Num(a_renown ? "lgRenownBonusMax" : "lgBonusMax", 0, 200);
        std::scoped_lock lock(g_mx);
        const auto key = Key(a_who);
        const int n = g_book.WithBonus(key, a_renown, cap, a_amount);
        if (!a_renown) {
            const int day = Day();
            if (day != g_pointsDay) g_pointsDay = day, g_todayPoints.clear();
            g_todayPoints[key] += n;
        }
        return n;
    }

    // What writers are close to, for the prompt: "Crowd favourite (Silver): 42 of 50 likes received".
    std::vector<std::string> Goals(const std::string& a_who, std::size_t a_max)
    {
        std::vector<std::string> out;
        if (!On() || !Flag("lgGoals")) return out;
        std::scoped_lock lock(g_mx);
        const auto key = Key(a_who);
        if (g_gods.contains(key) || !g_book.Known(key)) return out;
        for (const auto& g : g_book.Goals(key, a_max * 3)) {
            if (out.size() >= a_max) break;
            if (g.have <= 0 || g.way < 0.5) continue;   // near, not merely next
            auto what = g.ladder->what;
            if (const auto at = what.find("{n}"); at != std::string::npos) what.replace(at, 3, std::format("{} of {}", g.have, g.need));
            out.push_back(std::format("{} ({}): {}", g.ladder->name, LedgerCore::kTierName[g.tier], what));
        }
        return out;
    }

    // Something one of these people has just reached and may mention now. Once each.
    json TakeBrag(const std::vector<std::string>& a_can)
    {
        if (!On() || !Flag("lgBrag")) return nullptr;
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        std::erase_if(g_brags, [&](const Brag& b) { return b.until < now; });
        for (auto it = g_brags.begin(); it != g_brags.end(); ++it) {
            const auto key = Util::Lower(it->who);
            if (std::none_of(a_can.begin(), a_can.end(), [&](const std::string& n) { return Util::Lower(n) == key; })) continue;
            json out = { { "who", it->who }, { "name", it->name }, { "what", it->what }, { "tier", it->tier }, { "first", it->first } };
            g_brags.erase(it);
            return out;
        }
        return nullptr;
    }
    std::vector<std::string> Bragging()
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_mx);
        for (const auto& b : g_brags) out.push_back(b.who);
        return out;
    }

    void Tick()   // game thread, about once a second
    {
        const auto now = Clock::now();
        if (!On()) return;
        if (now >= g_nextSpellCheck) {   // 2.8.8: universal spell-learning check (SeverActions / SkyrimNet / Trade lessons)
            g_nextSpellCheck = now + 1s;
            ScanPlayerSpells();
        }
        if (now >= g_nextLook) {   // who is a god; everyone's friends, flare and wares as they are
            g_nextLook = now + 60s;
            const auto people = WorldChat::Roster();
            std::set<std::string> gods;
            for (const auto& p : people) {
                if (p.group == "divine") gods.insert(Util::Lower(p.name));
            }
            {
                std::scoped_lock lock(g_mx);
                g_gods = gods;
            }
            for (const auto& p : people) {
                if (p.group != "divine" && p.flare > 0) Reach(p.name, "flare", p.flare, false);
            }
            Shorts::CountViews();
            Reach("", "flare", WorldChat::FlareStatus().value("tier", 0), false);
            if (auto* player = RE::PlayerCharacter::GetSingleton(); player && player->GetGoldAmount() == 67) Count("", "sixseven");
        }
        if (g_catchUp.exchange(false)) {   // 2.5.0: what was reached before the wares for it existed
            std::vector<std::pair<std::string, std::string>> marks;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& [who, ladder] : g_book.Tops()) marks.emplace_back(who.empty() ? std::string{} : Shown(who), "ladder:" + ladder);
                for (const auto& [who, n] : g_book.Ranking()) for (const int at : { 15, 40, 90, 160 }) if (n >= at) marks.emplace_back(who.empty() ? std::string{} : Shown(who), std::format("steps:{}", at));
            }
            for (const auto& [who, mark] : marks) Shop::Unlock(who, mark);
        }
        std::deque<Grant> grants;
        std::deque<Unlock> got;
        {
            std::scoped_lock lock(g_mx);
            grants.swap(g_grants);
            for (int i = 0; i < 12 && !g_unlocked.empty(); ++i) got.push_back(std::move(g_unlocked.front())), g_unlocked.pop_front();
        }
        const int limit = Num("lgRenownDaily", 0, 500), day = Day();
        const auto give = [&](const std::string& a_who, int a_renown, int a_points, const std::string& a_why) {
            int renown = a_renown;
            if (renown > 0) {
                std::scoped_lock lock(g_mx);
                renown = g_book.Allow(Key(a_who), day, renown, limit);
            }
            const bool me = Key(a_who).empty();
            if (renown) WorldChat::Give(me ? std::string{} : a_who, renown);
            if (a_points > 0) Shop::Earn(me ? std::string{} : a_who, a_points, a_why);
        };
        for (const auto& g : grants) give(g.who, g.renown, g.points, g.why);
        for (const auto& u : got) {
            std::string who;
            {
                std::scoped_lock lock(g_mx);
                who = Shown(u.who);
            }
            const bool me = u.who.empty();
            const std::string tier = u.secret ? "a secret" : LedgerCore::kTierName[u.tier];
            const std::string bonus = std::format("+{:g} % {} for good", u.pct, u.renown ? "renown" : "Flare points");
            if (const auto item = u.secret || !u.top ? std::string{} : Shop::Unlock(me ? std::string{} : who, "ladder:" + u.id); !item.empty() && me) Chat::System("Yours alone, for the last step of " + u.name + ": " + item + ".");   // 2.5.0
            int steps = 0;
            {
                std::scoped_lock lock(g_mx);
                steps = g_book.Steps(u.who);
            }
            for (const int n : { 15, 40, 90, 160 }) {
                if (steps < n) break;
                if (const auto item = Shop::Unlock(me ? std::string{} : who, std::format("steps:{}", n)); !item.empty() && me) Chat::System(std::format("Yours alone, for {} steps in all: {}.", n, item));
            }
            give(who, u.secret ? 4 : kRenown[u.tier], u.secret ? 500 : kPoints[u.tier], "achievement: " + u.name);
            logger::info("Ledger: {} reached '{}' ({}, {}){}", me ? "you" : who, u.name, tier, u.what, u.first ? ", the first in Skyrim" : "");
            Activity::Note(who, std::format("earned the achievement {} ({}): {}", u.name, tier, u.what));
            if (me) {
                Chat::System(std::format("Achievement: {} ({}): {}. {}{}", u.name, u.secret ? "secret" : tier, u.what, bonus, u.first ? "; the first in Skyrim" : ""));
                Notices::Add("achievement", Util::PlayerName(), std::format("{} ({}): {}", u.name, u.secret ? "secret" : tier, u.what));
            }
            // 2.6.0: their flare is what it is when a game begins (a jarl's burns at five): no news in it, dozens at a time, unless nobody had it before
            const bool big = (u.tier >= 2 || u.secret || (u.first && u.tier >= 1)) && (me || u.first || u.id != "flare");
            std::scoped_lock lock(g_mx);
            if (big && Flag("lgNews")) {
                g_news.push_back({ { me ? Util::PlayerName() : who }, std::format("{} has earned {}: {} ({}{}).", who, u.secret ? "a secret achievement" : tier, u.name, u.what,
                                                                         u.first ? ", the first in all of Skyrim" : ""), me || u.first });
                while (g_news.size() > 8) g_news.pop_front();
            }
            static std::mt19937 rng{ std::random_device{}() };
            const int chance = big ? 80 : u.tier == 1 ? 25 : 8;
            if (!me && std::uniform_int_distribution<int>(0, 99)(rng) < chance && std::none_of(g_brags.begin(), g_brags.end(), [&](const Brag& b) { return b.who == who; })) {
                g_brags.push_back({ who, u.name, u.what, tier, u.first, now + 40min });
                while (g_brags.size() > 6) g_brags.pop_front();
            }
        }
        if (now >= g_nextNews) {
            Told t;
            {
                std::scoped_lock lock(g_mx);
                if (!g_news.empty()) t = std::move(g_news.front()), g_news.pop_front();
            }
            if (!t.text.empty()) {
                g_nextNews = now + std::chrono::seconds(150);
                WorldChat::Announce(t.who, t.text, t.talk);
            }
        }
    }

    // One person's achievements for a page, their place among everyone, and what today brought them.
    json Page(const std::string& a_who)
    {
        const int day = Day();
        std::scoped_lock lock(g_mx);
        const auto key = Key(a_who);
        json out = g_book.Page(key);
        out["who"] = Shown(key);
        out["on"] = On();
        out["bonusMax"] = Num("lgBonusMax", 0, 200), out["renownMax"] = Num("lgRenownBonusMax", 0, 200);
        const auto ranking = g_book.Ranking();
        json top = json::array();
        int place = 0;
        for (std::size_t i = 0; i < ranking.size(); ++i) {
            if (ranking[i].first == key) place = static_cast<int>(i) + 1, out["count"] = ranking[i].second;
            if (i < 15) top.push_back({ Shown(ranking[i].first), ranking[i].second });
        }
        out["top"] = top, out["place"] = place, out["of"] = ranking.size();
        json firsts = json::array();
        for (const auto& [id, who] : g_book.Firsts()) {
            if (who == key) firsts.push_back(id);
        }
        out["firsts"] = firsts;
        out["today"] = { { "renown", g_book.Today(key, day) }, { "limit", Num("lgRenownDaily", 0, 500) }, { "points", g_pointsDay == day && g_todayPoints.contains(key) ? g_todayPoints[key] : 0 } };
        if (const auto s = g_streak.find(key); s != g_streak.end() && day - s->second.first <= 1) out["streak"] = s->second.second;
        return out;
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json j = g_book.Save();
        json names = json::object(), streak = json::object();
        for (const auto& [k, n] : g_names) {
            if (g_book.Known(k)) names[k] = n;
        }
        for (const auto& [k, s] : g_streak) streak[k] = { s.first, s.second };
        j["names"] = names, j["streak"] = streak;
        return j;
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_book.Load(a_j);
        for (const auto all = a_j.value("names", json::object()); const auto& [k, n] : all.items()) {
            if (n.is_string()) g_names[k] = n.get<std::string>();
        }
        for (const auto all = a_j.value("streak", json::object()); const auto& [k, s] : all.items()) {
            if (s.is_array() && s.size() == 2) g_streak[k] = { s[0].get<int>(), s[1].get<int>() };
        }
        logger::info("Ledger: {} people read from the save", g_book.Count());
        g_catchUp = true;
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_book.Clear();
        g_names.clear(), g_streak.clear(), g_slots.clear(), g_grants.clear(), g_unlocked.clear(), g_news.clear(), g_brags.clear(), g_todayPoints.clear();
        g_pointsDay = -1;
        g_nextNews = {}, g_nextLook = {};
        g_knownSpells.clear();
        g_spellsSeeded = false;
        g_vanillaSpellCredits = 0;
        g_lastVanillaSpells = -1;
        g_nextSpellCheck = {};
    }
}
