#include "Oculory.h"

#include <random>

// WoW-style Faction Guild System (2.8.4):
//  - Persistent guild overlay per Skyrim faction badge (Companions, College of Winterhold, Thieves Guild, Dark Brotherhood,
//    Bards College, Imperial Legion, Stormcloaks, Dawnguard, Volkihar Court, Blades, Vigilants, Courts, etc.).
//  - Roster & 5-tier rank hierarchy (0 Initiate, 1 Member, 2 Veteran, 3 Officer, 4 Guild Master) with permission-checked
//    Promote, Demote, Kick, Invite, Apply, Accept/Decline, and Leave actions for both the player and NPCs.
//  - Shared Guild Bank: real gold treasury (real septims 0xF transferred to/from player inventory, NPC member dues)
//    and real Item Vault (real TESBoundObject items deposited from and withdrawn into player inventory).
//  - Editable MOTD, Pinned Announcements, Recruitment status/pitch, one-click [Recruit] ad posting, and Activity Log.
//  - Co-saved with the playthrough (Load/Save/Clear) with FormID resolution for vaulted items.
// Lock order: g_mx is a leaf lock — never call WorldChat, Flare, Offers, Chat, or RE inventory mutations while holding g_mx.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    struct MemberRow
    {
        std::string name;         // "" = player
        int rank = 1;             // 0..4
        std::string note;
        int contributed = 0;      // gold contributed to bank
        int joinedDay = 0;
        bool custom = false;      // added through Oculory guild recruitment
    };
    struct AppRow
    {
        std::string name;         // "" = player
        std::string message;
        int day = 0;
    };
    struct VaultItem
    {
        std::uint32_t id = 0;
        RE::FormID form = 0;
        std::string name;
        int count = 1;
        std::string by;
        int day = 0;
    };
    struct NoticeRow
    {
        std::string by;
        std::string text;
        int day = 0;
    };
    struct LogRow
    {
        std::string kind;   // join, leave, rank, kick, bank, recruit, motd, tier, meeting
        std::string text;
        int day = 0;
    };
    struct MeetingRow
    {
        std::uint32_t id = 0;
        std::string by;
        std::string where;
        std::string when;
        std::string agenda;
        int day = 0;
    };
    struct Guild
    {
        std::string id;
        bool init = false;
        bool openRecruit = true;
        std::string motd;
        std::string pitch;
        int gold = 500;
        int tier = 0;           // 2.9.9: 0..5 long-term guild progression
        int boosts = 0;         // 2.9.9: member Flare/gold boosts toward next tier
        int lastBoostDay = -1;
        int withdrawnToday = 0;
        int withdrawnDay = -1;
        std::map<std::string, MemberRow> overrides;   // lower-case name ("" = player)
        std::set<std::string> kicked;                 // lower-case names kicked/left via Oculory
        std::vector<AppRow> apps;
        std::vector<VaultItem> vault;
        std::deque<NoticeRow> notices;
        std::deque<LogRow> log;
        std::deque<MeetingRow> meetings;              // 2.9.9: scheduled Faction Meetings at Guild HQ
    };

    std::mutex g_mx;
    std::map<std::string, Guild> g_guilds;
    std::uint32_t g_nextVaultId = 1;
    std::uint32_t g_nextMeetingId = 1;
    std::map<RE::ActorValue, float> g_appliedBuffs;   // game thread: exact delta-tracked permanent AV modifiers (reversible)
    Clock::time_point g_nextTick{};
    std::mt19937 g_rng{ std::random_device{}() };

    constexpr int kMaxTier = 5;
    constexpr int kTierGold[6]   = { 0, 2500, 7500, 18000, 40000, 85000 };
    constexpr int kTierBoosts[6] = { 0, 3,    8,    16,    28,    50    };
    constexpr int kVaultCap[6]   = { 12, 24,  40,   60,    90,    9999  };
    constexpr const char* kTierNames[6] = {
        "Fledgling Circle", "Established Hall", "Recognized Order", "Renowned Chapter", "Grand Order", "Sovereign Order"
    };
    int TierBuffPct(int a_tier)
    {
        const int t = std::clamp(a_tier, 0, kMaxTier);
        return (t * (t + 1)) / 2;   // 0, 1, 3, 6, 10, 15%
    }

    struct PatronInfo { std::string patron, title, rival, buffDesc; };
    PatronInfo PatronFor(const std::string& a_id)
    {
        if (a_id == "college") return { "Julianos", "God of Wisdom & Logic", "", "Magicka capacity, Magicka regen & Arcane school power" };
        if (a_id == "volkihar") return { "Molag Bal", "Lord of Domination", "Meridia", "Destruction/Blood magic, Health, Magicka regen & Frost ward" };
        if (a_id == "dawnguard") return { "Stendarr & Meridia", "Mercy & Undying Light", "Molag Bal", "Health, Stamina, Restoration/Sun magic & Magic resist" };
        if (a_id == "vigilants") return { "Stendarr", "God of Mercy", "Mehrunes Dagon", "Restoration power, Magic resistance & Disease resistance" };
        if (a_id == "companions") return { "Talos", "Hero-God of Mankind (Hircine for the Circle)", "", "One-Handed & Two-Handed power & Stamina regen" };
        if (a_id == "thieves") return { "Nocturnal", "Lady of Night & Shadows", "", "Sneak, Lockpicking, Pickpocket & Speech/Barter" };
        if (a_id == "brotherhood") return { "Sithis", "The Dread Father", "", "Sneak lethality, One-Handed, Archery & Movement speed" };
        if (a_id == "legion") return { "Akatosh", "Dragon God of Time & Empire", "", "Heavy Armor, Block & Stamina capacity" };
        if (a_id == "stormcloaks") return { "Talos", "Hero-God of Mankind", "", "Two-Handed power, Frost resistance & Shout recovery" };
        if (a_id == "bards") return { "Dibella", "Goddess of Beauty & Song", "", "Speech/Barter prices, Magicka regen & Stamina regen" };
        if (a_id == "greybeards") return { "Kynareth & Paarthurnax", "Sky Goddess & Master of the Throat", "", "Shout cooldown reduction & Magic resistance" };
        if (a_id == "blades") return { "", "", "", "One-Handed, Block, Fire & Frost resistance" };
        return { "", "", "", "Carry weight, Speech/Barter & Stamina regeneration" };
    }

    const char* RankName(const std::string& a_guildId, int a_rank);
    std::string PlayerInWorldRole(const std::string& a_guildId, const std::string& a_label, int a_rank)
    {
        if (a_rank >= 4) return RankName(a_guildId, 4);
        if (a_rank == 3) return std::string(RankName(a_guildId, 3)) + " of " + a_label;
        if (a_rank == 2) return "Veteran of " + a_label;
        if (a_rank == 1) return "Member of " + a_label;
        return "Initiate of " + a_label;
    }

    void ApplyPlayerBuffs(const std::vector<std::pair<std::string, int>>& a_memberTiers)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* avo = player ? player->AsActorValueOwner() : nullptr;
        if (!avo) return;
        const auto cfg = Config::Get("gcBuffsOn");
        const bool on = !cfg.is_boolean() || cfg.get<bool>();
        std::map<RE::ActorValue, float> want;
        if (on) {
            for (const auto& [gid, tier] : a_memberTiers) {
                const float pct = static_cast<float>(TierBuffPct(tier));
                if (pct <= 0.0f) continue;
                if (gid == "college") {
                    want[RE::ActorValue::kMagicka] += pct * 2.5f;
                    want[RE::ActorValue::kMagickaRate] += pct;
                    want[RE::ActorValue::kDestructionModifier] += pct;
                    want[RE::ActorValue::kRestorationModifier] += pct;
                    want[RE::ActorValue::kConjurationModifier] += pct;
                    want[RE::ActorValue::kAlterationModifier] += pct;
                    want[RE::ActorValue::kIllusionModifier] += pct;
                } else if (gid == "volkihar") {
                    want[RE::ActorValue::kDestructionModifier] += pct;
                    want[RE::ActorValue::kHealth] += pct * 2.0f;
                    want[RE::ActorValue::kMagickaRate] += pct;
                    want[RE::ActorValue::kResistFrost] += pct;
                } else if (gid == "dawnguard") {
                    want[RE::ActorValue::kHealth] += pct * 2.0f;
                    want[RE::ActorValue::kStamina] += pct * 2.0f;
                    want[RE::ActorValue::kRestorationModifier] += pct;
                    want[RE::ActorValue::kResistMagic] += pct * 0.5f;
                } else if (gid == "vigilants") {
                    want[RE::ActorValue::kRestorationModifier] += pct;
                    want[RE::ActorValue::kResistMagic] += pct * 0.6f;
                    want[RE::ActorValue::kResistDisease] += pct * 2.0f;
                } else if (gid == "companions") {
                    want[RE::ActorValue::kOneHandedModifier] += pct;
                    want[RE::ActorValue::kTwoHandedModifier] += pct;
                    want[RE::ActorValue::kStaminaRate] += pct;
                } else if (gid == "thieves") {
                    want[RE::ActorValue::kSneakingModifier] += pct;
                    want[RE::ActorValue::kLockpickingModifier] += pct;
                    want[RE::ActorValue::kPickpocketModifier] += pct;
                    want[RE::ActorValue::kSpeechcraftModifier] += pct;
                } else if (gid == "brotherhood") {
                    want[RE::ActorValue::kSneakingModifier] += pct;
                    want[RE::ActorValue::kOneHandedModifier] += pct;
                    want[RE::ActorValue::kMarksmanModifier] += pct;
                    want[RE::ActorValue::kSpeedMult] += pct * 0.4f;
                } else if (gid == "legion") {
                    want[RE::ActorValue::kHeavyArmorModifier] += pct;
                    want[RE::ActorValue::kBlockModifier] += pct;
                    want[RE::ActorValue::kStamina] += pct * 2.0f;
                } else if (gid == "stormcloaks") {
                    want[RE::ActorValue::kTwoHandedModifier] += pct;
                    want[RE::ActorValue::kResistFrost] += pct;
                    want[RE::ActorValue::kShoutRecoveryMult] -= pct * 0.01f;
                } else if (gid == "bards") {
                    want[RE::ActorValue::kSpeechcraftModifier] += pct;
                    want[RE::ActorValue::kMagickaRate] += pct;
                    want[RE::ActorValue::kStaminaRate] += pct;
                } else if (gid == "greybeards") {
                    want[RE::ActorValue::kShoutRecoveryMult] -= pct * 0.012f;
                    want[RE::ActorValue::kResistMagic] += pct * 0.5f;
                } else if (gid == "blades") {
                    want[RE::ActorValue::kOneHandedModifier] += pct;
                    want[RE::ActorValue::kBlockModifier] += pct;
                    want[RE::ActorValue::kResistFire] += pct * 0.7f;
                    want[RE::ActorValue::kResistFrost] += pct * 0.7f;
                } else {
                    want[RE::ActorValue::kCarryWeight] += pct * 2.0f;
                    want[RE::ActorValue::kSpeechcraftModifier] += pct * 0.6f;
                    want[RE::ActorValue::kStaminaRate] += pct * 0.5f;
                }
            }
        }
        // Apply exact delta vs g_appliedBuffs (fully reversible!)
        std::set<RE::ActorValue> allAvs;
        for (const auto& [av, _] : want) allAvs.insert(av);
        for (const auto& [av, _] : g_appliedBuffs) allAvs.insert(av);
        for (const auto av : allAvs) {
            const float cur = g_appliedBuffs.contains(av) ? g_appliedBuffs[av] : 0.0f;
            const float nxt = want.contains(av) ? want[av] : 0.0f;
            const float delta = nxt - cur;
            if (std::abs(delta) > 1e-4f) {
                avo->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, av, delta);
                if (std::abs(nxt) < 1e-4f) g_appliedBuffs.erase(av);
                else g_appliedBuffs[av] = nxt;
            }
        }
    }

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

    std::string Display(const std::string& a_key)
    {
        return a_key.empty() ? Util::PlayerName() : a_key;
    }

    const char* RankName(const std::string& a_guildId, int a_rank)
    {
        if (a_rank >= 4) {
            const char* lt = Flare::LeaderTitle(a_guildId);
            return (lt && *lt) ? lt : "Guild Master";
        }
        if (a_rank == 3) {
            if (a_guildId == "companions") return "The Circle";
            if (a_guildId == "college") return "Master Wizard";
            if (a_guildId == "legion") return "Legate";
            if (a_guildId == "stormcloaks") return "General";
            if (a_guildId == "dawnguard") return "Captain";
            if (a_guildId == "brotherhood") return "Speaker";
            if (a_guildId == "thieves") return "Guild Officer";
            return "Officer";
        }
        if (a_rank == 2) return "Veteran";
        if (a_rank == 1) return "Member";
        return "Initiate";
    }

    void DefaultsFor(const std::string& a_id, bool a_secret, Guild& g)
    {
        if (g.init) return;
        g.id = a_id;
        g.init = true;
        g.openRecruit = !a_secret;
        if (a_id == "companions") {
            g.motd = "Keep your blades sharp and your honour sharper. Check the contract board at Jorrvaskr.";
            g.pitch = "Seeking shield-brothers and shield-sisters of all weapon styles. Glory, contracts, and a seat in the mead hall.";
            g.gold = 1400;
        } else if (a_id == "college") {
            g.motd = "Respect the Arcanaeum, contain your conjurations, and report any anomalies to the Arch-Mage or Mirabelle.";
            g.pitch = "Open to mages and scholars of every school. Full access to the Arcanaeum, training, and safe arcane study.";
            g.gold = 1800;
        } else if (a_id == "thieves") {
            g.motd = "Keep your head down, watch the fences, and never kill on a Guild job.";
            g.pitch = "Quiet hands and sharp eyes only. Ask around the Ragged Flagon if you think you have what it takes.";
            g.gold = 2200;
        } else if (a_id == "brotherhood") {
            g.motd = "Hail Sithis. Honour the Five Tenets and report completed contracts to the Sanctuary.";
            g.pitch = "We do not advertise. Those meant for the family find us.";
            g.gold = 1600;
        } else if (a_id == "bards") {
            g.motd = "Rehearsals at dusk in Solitude. Keep the verses fresh and the tavern crowds generous.";
            g.pitch = "Welcoming bards, poets, and travellers with a quick tongue and steady lute.";
            g.gold = 950;
        } else if (a_id == "legion") {
            g.motd = "Stand ready at your posts. Discipline holds the Empire together.";
            g.pitch = "Recruiting soldiers and scouts for the Imperial Legion. Steady pay, steel kit, and advancement through service.";
            g.gold = 2400;
        } else if (a_id == "stormcloaks") {
            g.motd = "For Skyrim! Report Imperial movements in Defense and keep your axes ready.";
            g.pitch = "Calling all sons and daughters of Skyrim willing to fight for freedom under Ulfric Stormcloak.";
            g.gold = 1900;
        } else if (a_id == "dawnguard") {
            g.motd = "Check your bolts, keep silver on hand, and watch the roads after sundown.";
            g.pitch = "Vampire hunters, archers, and warriors needed at Fort Dawnguard. Gear and crossbow training supplied.";
            g.gold = 1500;
        } else if (a_id == "volkihar") {
            g.motd = "Feed discreetly, serve the Court, and remember our blood above mortals.";
            g.pitch = "By invitation of the Court alone.";
            g.gold = 2100;
        } else if (a_id == "blades") {
            g.motd = "Track every wyrm sighting and keep Sky Haven Temple provisioned.";
            g.pitch = "Seeking seasoned dragonslayers sworn to protect Tamriel.";
            g.gold = 1100;
        } else if (a_id == "vigilants") {
            g.motd = "Walk always in the light of Stendarr. Show no mercy to Daedra or the undead.";
            g.pitch = "Healers and fighters dedicated to hunting Daedra and witches across the holds.";
            g.gold = 850;
        } else {
            g.motd = "Welcome to the hall. Check the roster and keep in touch on Faction chat (/f).";
            g.pitch = "Open to capable new members who stand by the group.";
            g.gold = 750;
        }
        g.log.push_back({ "motd", "Guild hall opened on SkyBook.", Today() });
    }

    struct GuildLoreInfo { std::string hq, creed, desc; };
    GuildLoreInfo GuildLore(const std::string& a_id, const std::string& a_label)
    {
        if (a_id == "companions") return { "Jorrvaskr, Whiterun", "Honour, Steel & Brotherhood", "Founded by Ysgramor's Five Hundred, the Companions are Skyrim's oldest brotherhood of warriors, taking honourable contracts across all nine holds without kneeling to politics." };
        if (a_id == "college") return { "College of Winterhold", "Arcane Inquiry Above All", "Skyrim's ancient bastion of magical study perched above the Sea of Ghosts. Home to the Arcanaeum library and masters of Destruction, Conjuration, Restoration, Illusion, and Alteration." };
        if (a_id == "thieves") return { "The Ragged Flagon, Riften", "Quiet Hands, Sharp Eyes", "A shadowy syndicate operating beneath Riften's canals. Specializing in burglary, smuggling, fencing, and influence — preferring cleverness and coin over needless bloodshed." };
        if (a_id == "brotherhood") return { "The Sanctuary", "Sithis Wills It", "The dreaded guild of assassins bound by the Five Tenets and the voice of the Night Mother. Known only through whispered contracts and the Black Sacrament." };
        if (a_id == "bards") return { "Bards College, Solitude", "Verse, Memory & Patronage", "Skyrim's storied conservatory of music, history, and rhetoric in Solitude. Graduates carry ballads, chronicle deeds, and command the halls of Jarls and taverns alike." };
        if (a_id == "legion") return { "Castle Dour, Solitude", "Strength Through Unity", "The disciplined military arm of the Third Empire stationed across Skyrim to uphold Imperial law, safeguard trade roads, and preserve unity under General Tullius." };
        if (a_id == "stormcloaks") return { "Palace of the Kings, Windhelm", "Skyrim Belongs to the Nords", "Ulfric Stormcloak's nationalist army fighting for Skyrim's sovereignty, traditional Nord faith in Talos, and self-rule across the holds." };
        if (a_id == "dawnguard") return { "Fort Dawnguard, The Rift", "Vigilance Against the Night", "Reformed by Isran in the canyons east of Riften, the Dawnguard trains hardened hunters, crossbowmen, and sun-magic adepts to stem the vampire menace." };
        if (a_id == "volkihar") return { "Castle Volkihar, Sea of Ghosts", "Blood Is Eternal", "An ancient aristocratic coven of pure-blooded vampires ruling from an island fortress north of Haafingar, weaving dark courtly schemes across the province." };
        if (a_id == "blades") return { "Sky Haven Temple, The Reach", "Sworn to the Dragonborn", "Remnants of the ancient Akaviri dragon-hunters rebuilding at Alduin's Wall to stand beside the Dragonborn against the returning dov." };
        if (a_id == "vigilants") return { "Hall of the Vigilant, The Pale", "Walk Always in the Light", "Devout martial clerics of Stendarr patrolling Skyrim's roads to purge Daedric cults, necromancers, witches, and the restless dead." };
        if (a_id == "greybeards") return { "High Hrothgar, Throat of the World", "The Way of the Voice", "Monastic masters of the Thu'um dwelling in silent meditation atop Skyrim's highest peak, speaking only to guide the Dragonborn." };
        if (a_id == "whiterun") return { "Dragonsreach, Whiterun", "Heart of Skyrim's Trade", "The governing court and guard of Whiterun Hold — central crossroads of Skyrim's caravans, farms, and ancient Nord traditions." };
        if (a_id == "solitude") return { "Blue Palace, Solitude", "Crown of Haafingar", "The royal court of Solitude and Haafingar Hold, seat of High Queen candidate Jarl Elisif the Fair and Skyrim's foremost maritime port." };
        if (a_id == "windhelm") return { "Palace of the Kings, Windhelm", "First City of Men", "The ancient stone court of Eastmarch Hold — oldest human city on Tamriel and stronghold of Nord heritage." };
        if (a_id == "riften") return { "Mistveil Keep, Riften", "Gateway of the Rift", "The governing court of Riften and the autumn woods of the Rift, balancing bustling lake trade, meaderies, and canal-side intrigue." };
        if (a_id == "markarth") return { "Understone Keep, Markarth", "Blood and Silver", "The stone-carved Dwemer court of the Reach, guarding Skyrim's richest silver mines and rugged mountain passes." };
        if (a_id == "falkreath") return { "Jarl's Longhouse, Falkreath", "Watchers of the Pinewood", "The hold court of forested Falkreath along Skyrim's southern border, stewarding timber trade and ancient warrior resting grounds." };
        if (a_id == "morthal") return { "Highmoon Hall, Morthal", "Eyes in the Mist", "The hold court of Hjaalmarch, keeping quiet watch over the misty swamps and arcane mysteries of the north." };
        if (a_id == "dawnstar") return { "The White Hall, Dawnstar", "Harbor of the Pale", "The coastal court of the Pale, overseeing northern sea trade, iron & quicksilver mines, and frontier patrols." };
        if (a_id == "winterhold") return { "Jarl's Longhouse, Winterhold", "Endurance in the Frost", "The resilient hold court of Winterhold, preserving the legacy of Skyrim's former capital beside the Sea of Ghosts." };
        if (a_id == "ravenrock") return { "Morvayn Manor, Raven Rock", "House Redoran of Solstheim", "The Redoran council and guard defending Raven Rock's ebony trade and ash-bound settlements on Solstheim." };
        return { "Skyrim", "United Under One Banner", "Official SkyBook Guild Hall for " + a_label + " — coordinating members, ranks, shared treasury, and open recruitment across Skyrim." };
    }

    void AddLog(Guild& g, const std::string& a_kind, const std::string& a_text)
    {
        g.log.push_front({ a_kind, a_text, Today() });
        while (g.log.size() > 60) g.log.pop_back();
    }

    // Default lore rank for a vanilla faction member (used when no override exists yet)
    int DefaultRankFor(const std::string& a_guildId, const std::string& a_name, const std::string& a_role)
    {
        const auto succ = Flare::Successors(a_guildId);
        if (!succ.empty() && Util::Lower(succ.front()) == Util::Lower(a_name)) return 4;
        for (std::size_t i = 1; i < succ.size() && i < 4; ++i) {
            if (Util::Lower(succ[i]) == Util::Lower(a_name)) return 3;
        }
        const auto low = Util::Lower(a_role);
        if (low.find("jarl") != std::string::npos || low.find("arch-mage") != std::string::npos || low.find("harbinger") != std::string::npos ||
            low.find("general") != std::string::npos || low.find("guild master") != std::string::npos || low.find("leader") != std::string::npos) return 4;
        if (low.find("steward") != std::string::npos || low.find("legate") != std::string::npos || low.find("commander") != std::string::npos ||
            low.find("captain") != std::string::npos || low.find("master") != std::string::npos || low.find("officer") != std::string::npos ||
            low.find("housecarl") != std::string::npos) return 3;
        if (low.find("apprentice") != std::string::npos || low.find("initiate") != std::string::npos || low.find("novice") != std::string::npos ||
            low.find("recruit") != std::string::npos || low.find("whelp") != std::string::npos) return 0;
        return 1;
    }

    // Compute player's rank in a_guildId (-1 if not a member). Game thread safe when called from game thread.
    int PlayerRankIn(const std::string& a_guildId, const Guild* a_g, const std::vector<std::string>& a_vanillaBadges)
    {
        if (a_g && a_g->kicked.contains("")) return -1;
        if (a_g) {
            if (const auto it = a_g->overrides.find(""); it != a_g->overrides.end()) return it->second.rank;
        }
        const bool inVanilla = std::find(a_vanillaBadges.begin(), a_vanillaBadges.end(), a_guildId) != a_vanillaBadges.end();
        if (!inVanilla) return -1;
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            const auto fr = Flare::RankIn(player, a_guildId);
            if (fr.top) return 4;
            if (fr.rank >= 4) return 3;
            if (fr.rank >= 2) return 2;
            if (fr.rank >= 1) return 1;
        }
        return 1;
    }

    json BuildGuildJson(const std::string& a_id, const json& a_catalog, const json& a_people, const std::vector<std::string>& a_vanillaPlayerBadges)
    {
        const bool valid = a_catalog.is_object() && a_catalog.contains(a_id);
        const auto info = valid ? a_catalog[a_id] : json::object();
        const std::string label = Util::JStr(info, "label", a_id);
        const std::string tag = Util::JStr(info, "tag");
        const std::string color = Util::JStr(info, "color", "#c9a35a");
        const bool secret = info.value("secret", false);

        Guild g;
        {
            std::scoped_lock lock(g_mx);
            auto& ref = g_guilds[a_id];
            DefaultsFor(a_id, secret, ref);
            g = ref;
        }

        const int myRank = PlayerRankIn(a_id, &g, a_vanillaPlayerBadges);
        const bool isMember = myRank >= 0;

        // Merge vanilla roster members + Oculory overrides
        std::map<std::string, json> merged;   // key -> row
        std::set<std::string> knownNames;
        if (a_people.is_array()) {
            for (const auto& p : a_people) {
                const auto nm = Util::JStr(p, "name");
                if (nm.empty()) continue;
                const auto k = Util::Lower(nm);
                knownNames.insert(k);
                const bool inVanilla = Util::JStr(p, "badge") == a_id;
                const auto ovIt = g.overrides.find(k);
                if (g.kicked.contains(k)) continue;
                if (!inVanilla && ovIt == g.overrides.end()) continue;
                const std::string role = Util::JStr(p, "title").empty() ? Util::JStr(p, "role") : Util::JStr(p, "title");
                const int rank = ovIt != g.overrides.end() ? ovIt->second.rank : DefaultRankFor(a_id, nm, role);
                merged[k] = {
                    { "name", nm },
                    { "you", false },
                    { "rank", rank },
                    { "rankName", RankName(a_id, rank) },
                    { "role", role },
                    { "renown", p.value("renown", 0) },
                    { "flare", p.value("flare", 0) },
                    { "dead", p.value("dead", false) },
                    { "contributed", ovIt != g.overrides.end() ? ovIt->second.contributed : 0 },
                    { "note", ovIt != g.overrides.end() ? ovIt->second.note : std::string{} },
                    { "custom", ovIt != g.overrides.end() && ovIt->second.custom }
                };
            }
        }
        // Any custom NPC overrides not currently in People()
        for (const auto& [k, ov] : g.overrides) {
            if (k.empty() || merged.contains(k) || g.kicked.contains(k)) continue;
            merged[k] = {
                { "name", ov.name.empty() ? k : ov.name },
                { "you", false },
                { "rank", ov.rank },
                { "rankName", RankName(a_id, ov.rank) },
                { "role", "Recruited member" },
                { "renown", Flare::Renown(ov.name) },
                { "flare", 0 },
                { "dead", false },
                { "contributed", ov.contributed },
                { "note", ov.note },
                { "custom", true }
            };
        }
        // 2.9.9: Treat player identically to any other citizen/NPC — derive authentic in-world role, never "The player"!
        if (isMember) {
            const auto ovIt = g.overrides.find("");
            merged[""] = {
                { "name", Util::PlayerName() },
                { "you", true },
                { "rank", myRank },
                { "rankName", RankName(a_id, myRank) },
                { "role", PlayerInWorldRole(a_id, label, myRank) },
                { "renown", Flare::Renown("") },
                { "flare", 0 },
                { "dead", false },
                { "contributed", ovIt != g.overrides.end() ? ovIt->second.contributed : 0 },
                { "note", ovIt != g.overrides.end() ? ovIt->second.note : std::string{} },
                { "custom", ovIt != g.overrides.end() && ovIt->second.custom }
            };
        }

        // Sort roster: highest rank first, then renown desc, then name
        std::vector<json> roster;
        roster.reserve(merged.size());
        for (auto& [k, row] : merged) roster.push_back(std::move(row));
        std::sort(roster.begin(), roster.end(), [](const json& a, const json& b) {
            const int ra = a.value("rank", 0), rb = b.value("rank", 0);
            if (ra != rb) return ra > rb;
            const int rena = a.value("renown", 0), renb = b.value("renown", 0);
            if (rena != renb) return rena > renb;
            return Util::Lower(Util::JStr(a, "name")) < Util::Lower(Util::JStr(b, "name"));
        });

        std::string leader;
        for (const auto& r : roster) {
            if (r.value("rank", 0) >= 4 && !r.value("dead", false)) { leader = Util::JStr(r, "name"); break; }
        }
        if (leader.empty() && !roster.empty()) leader = Util::JStr(roster.front(), "name");

        json apps = json::array();
        bool playerApplied = false;
        for (const auto& a : g.apps) {
            if (a.name.empty()) playerApplied = true;
            apps.push_back({ { "name", Display(a.name) }, { "you", a.name.empty() }, { "message", a.message }, { "ago", std::max(0, Today() - a.day) } });
        }

        // 2.9.9: Strict member-only Guild Bank privacy — hide vault, bank balance, and bank log entries from non-members!
        json vault = json::array();
        if (isMember) {
            for (const auto& v : g.vault) {
                vault.push_back({ { "id", v.id }, { "form", v.form }, { "name", v.name }, { "count", v.count }, { "by", Display(v.by) }, { "ago", std::max(0, Today() - v.day) } });
            }
        }

        json notices = json::array();
        for (const auto& n : g.notices) {
            notices.push_back({ { "by", Display(n.by) }, { "text", n.text }, { "ago", std::max(0, Today() - n.day) } });
        }

        json logArr = json::array();
        for (const auto& l : g.log) {
            if (!isMember && l.kind == "bank") continue;
            logArr.push_back({ { "kind", l.kind }, { "text", l.text }, { "ago", std::max(0, Today() - l.day) } });
        }

        json meetingsArr = json::array();
        if (isMember) {
            for (const auto& m : g.meetings) {
                meetingsArr.push_back({ { "id", m.id }, { "by", Display(m.by) }, { "where", m.where }, { "when", m.when }, { "agenda", m.agenda }, { "ago", std::max(0, Today() - m.day) } });
            }
        }

        // Candidate NPCs who can be invited (not in this guild, non-divine, alive)
        json inviteCands = json::array();
        if (myRank >= 3 && a_people.is_array()) {
            for (const auto& p : a_people) {
                if (inviteCands.size() >= 60) break;
                const auto nm = Util::JStr(p, "name");
                const auto grp = Util::JStr(p, "group");
                if (nm.empty() || grp == "divine" || p.value("dead", false)) continue;
                const auto k = Util::Lower(nm);
                if (merged.contains(k)) continue;
                inviteCands.push_back({ { "name", nm }, { "role", Util::JStr(p, "role") } });
            }
        }

        const int today = Today();
        const int dailyLimit = myRank >= 4 ? -1 : myRank == 3 ? 500 : myRank == 2 ? 100 : 0;
        const int usedToday = g.withdrawnDay == today ? g.withdrawnToday : 0;
        const int canWithdraw = isMember ? (dailyLimit < 0 ? g.gold : std::max(0, std::min(g.gold, dailyLimit - usedToday))) : 0;
        const int tier = std::clamp(g.tier, 0, kMaxTier);
        const int nextTier = std::min(kMaxTier, tier + 1);
        const auto patron = PatronFor(a_id);
        const bool canUpgrade = isMember && myRank >= 3 && tier < kMaxTier && g.gold >= kTierGold[nextTier] && g.boosts >= kTierBoosts[nextTier];

        const auto lore = GuildLore(a_id, label);
        return {
            { "id", a_id },
            { "url", "http://skyrim.net/skybook/group/" + a_id },
            { "label", label },
            { "tag", tag },
            { "color", color },
            { "secret", secret },
            { "hq", lore.hq },
            { "creed", lore.creed },
            { "desc", lore.desc },
            { "leader", leader },
            { "motd", g.motd },
            { "pitch", g.pitch },
            { "openRecruit", g.openRecruit },
            { "bankPrivate", !isMember },
            { "gold", isMember ? g.gold : 0 },
            { "tier", tier },
            { "tierName", kTierNames[tier] },
            { "boosts", g.boosts },
            { "nextTierGold", tier < kMaxTier ? kTierGold[nextTier] : 0 },
            { "nextTierBoosts", tier < kMaxTier ? kTierBoosts[nextTier] : 0 },
            { "vaultCap", kVaultCap[tier] },
            { "canUpgrade", canUpgrade },
            { "patron", patron.patron },
            { "patronTitle", patron.title },
            { "patronRival", patron.rival },
            { "buffPct", TierBuffPct(tier) },
            { "buffDesc", patron.buffDesc },
            { "buffsOn", Config::Get("gcBuffsOn") != json(false) },
            { "memberCount", static_cast<int>(roster.size()) },
            { "isMember", isMember },
            { "myRank", myRank },
            { "myRankName", isMember ? RankName(a_id, myRank) : "" },
            { "canManage", myRank >= 3 },
            { "canWithdraw", canWithdraw },
            { "dailyLimit", isMember ? dailyLimit : 0 },
            { "playerApplied", playerApplied },
            { "roster", roster },
            { "apps", apps },
            { "vault", vault },
            { "notices", notices },
            { "meetings", meetingsArr },
            { "log", logArr },
            { "inviteCands", inviteCands },
            { "playerGold", RE::PlayerCharacter::GetSingleton() ? RE::PlayerCharacter::GetSingleton()->GetGoldAmount() : 0 }
        };
    }

    // List player's depositable real Skyrim items (non-quest, non-key, non-equipped, playable)
    json PlayerDepositableItems()
    {
        json out = json::array();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return out;
        auto inv = player->GetInventory([](RE::TESBoundObject& a_obj) {
            const char* n = a_obj.GetName();
            return n && *n && a_obj.GetFormID() != 0xF && !a_obj.Is(RE::FormType::KeyMaster) && !a_obj.Is(RE::FormType::LeveledItem) && a_obj.GetPlayable();
        });
        struct Row { RE::FormID form; std::string name; int count; int value; };
        std::vector<Row> rows;
        for (auto& [obj, data] : inv) {
            const auto& [count, entry] = data;
            if (count <= 0 || !entry || entry->IsQuestObject() || entry->IsWorn()) continue;
            const auto nm = Util::GameText(entry->GetDisplayName() ? entry->GetDisplayName() : obj->GetName());
            if (nm.empty()) continue;
            rows.push_back({ obj->GetFormID(), nm, count, std::max(0, entry->GetValue()) });
        }
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.value != b.value ? a.value > b.value : a.name < b.name; });
        for (std::size_t i = 0; i < rows.size() && i < 60; ++i) {
            out.push_back({ { "form", rows[i].form }, { "name", rows[i].name }, { "count", rows[i].count }, { "value", rows[i].value } });
        }
        return out;
    }

    std::vector<std::string> VanillaPlayerBadges()
    {
        // Note: Flare::PlayerBadges merges Factions::PlayerGuilds, so read raw vanilla badges safely via Flare::PlayerBadges
        // (Factions::PlayerGuilds is called inside Flare::PlayerBadges without holding g_mx).
        return Flare::PlayerBadges();
    }
}

namespace Factions
{
    std::vector<std::string> PlayerGuilds()
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_mx);
        for (const auto& [id, g] : g_guilds) {
            if (!g.kicked.contains("") && g.overrides.contains("")) out.push_back(id);
        }
        return out;
    }

    bool PlayerLeft(const std::string& a_guildId)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_guilds.find(a_guildId);
        return it != g_guilds.end() && it->second.kicked.contains("");
    }

    std::string MemberGuild(const std::string& a_name)
    {
        const auto k = Key(a_name);
        if (k.empty()) return {};
        std::scoped_lock lock(g_mx);
        for (const auto& [id, g] : g_guilds) {
            if (!g.kicked.contains(k) && g.overrides.contains(k)) return id;
        }
        return {};
    }

    bool MemberKicked(const std::string& a_guildId, const std::string& a_name)
    {
        const auto k = Key(a_name);
        std::scoped_lock lock(g_mx);
        const auto it = g_guilds.find(a_guildId);
        return it != g_guilds.end() && it->second.kicked.contains(k);
    }

    json Directory()
    {
        const auto catalog = Flare::BadgeCatalog();
        const auto people = WorldChat::People();
        const auto myBadges = VanillaPlayerBadges();
        json list = json::array();
        if (!catalog.is_object()) return list;
        for (const auto& [id, info] : catalog.items()) {
            if (id == "daedra" || id == "aedra") continue;   // divine badges aren't joinable mortal guilds
            const bool secret = info.value("secret", false);
            const bool myIn = std::find(myBadges.begin(), myBadges.end(), id) != myBadges.end();
            if (secret && !myIn) continue;
            auto g = BuildGuildJson(id, catalog, people, myBadges);
            // Compact summary for the Groups directory
            list.push_back({
                { "id", id },
                { "url", g["url"] },
                { "label", g["label"] },
                { "tag", g["tag"] },
                { "color", g["color"] },
                { "secret", secret },
                { "hq", g["hq"] },
                { "creed", g["creed"] },
                { "desc", g["desc"] },
                { "leader", g["leader"] },
                { "motd", g["motd"] },
                { "openRecruit", g["openRecruit"] },
                { "gold", g["isMember"].get<bool>() ? g["gold"] : json(0) },
                { "bankPrivate", !g["isMember"].get<bool>() },
                { "tier", g["tier"] },
                { "tierName", g["tierName"] },
                { "patron", g["patron"] },
                { "buffPct", g["buffPct"] },
                { "memberCount", g["memberCount"] },
                { "isMember", g["isMember"] },
                { "myRankName", g["myRankName"] },
                { "appCount", static_cast<int>(g["apps"].size()) }
            });
        }
        std::sort(list.begin(), list.end(), [](const json& a, const json& b) {
            if (a.value("isMember", false) != b.value("isMember", false)) return a.value("isMember", false);
            return a.value("memberCount", 0) > b.value("memberCount", 0);
        });
        return list;
    }

    json Page(const std::string& a_guildId)
    {
        const auto catalog = Flare::BadgeCatalog();
        if (!catalog.is_object() || !catalog.contains(a_guildId)) return json::object();
        const auto people = WorldChat::People();
        const auto myBadges = VanillaPlayerBadges();
        auto out = BuildGuildJson(a_guildId, catalog, people, myBadges);
        out["playerItems"] = PlayerDepositableItems();
        return out;
    }

    std::string Act(const json& a_req)   // game thread
    {
        const auto id = Util::Lower(Util::JStr(a_req, "id"));
        const auto act = Util::Lower(Util::JStr(a_req, "act"));
        const auto catalog = Flare::BadgeCatalog();
        if (id.empty() || !catalog.is_object() || !catalog.contains(id) || id == "daedra" || id == "aedra") return "Unknown faction.";
        const auto label = Util::JStr(catalog[id], "label", id);
        const bool secret = catalog[id].value("secret", false);
        const auto myBadges = VanillaPlayerBadges();
        const int today = Today();

        auto ensureGuild = [&](Guild& g) { DefaultsFor(id, secret, g); };

        if (act == "join" || act == "apply") {
            std::string note;
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                ensureGuild(g);
                if (PlayerRankIn(id, &g, myBadges) >= 0) return "You are already a member of " + label + ".";
                if (g.openRecruit && !secret) {
                    g.kicked.erase("");
                    g.overrides[""] = { "", 1, "Joined via SkyBook", 0, today, true };
                    std::erase_if(g.apps, [](const AppRow& a) { return a.name.empty(); });
                    AddLog(g, "join", Util::PlayerName() + " joined " + label + ".");
                    note = "Joined " + label + "! You now have access to their Guild Hall and /f Faction chat.";
                } else {
                    if (std::any_of(g.apps.begin(), g.apps.end(), [](const AppRow& a) { return a.name.empty(); })) return "Your application to " + label + " is already pending.";
                    const auto msg = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "text")), 200);
                    g.apps.push_back({ "", msg.empty() ? "Requesting to join the ranks." : msg, today });
                    AddLog(g, "recruit", Util::PlayerName() + " applied to join " + label + ".");
                    note = "Application sent to " + label + ".";
                }
            }
            WorldChat::PushPage();
            SyncBuffs();
            return note;
        }

        if (act == "leave") {
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                ensureGuild(g);
                if (PlayerRankIn(id, &g, myBadges) < 0) return "You are not a member of " + label + ".";
                g.overrides.erase("");
                g.kicked.insert("");
                AddLog(g, "leave", Util::PlayerName() + " left " + label + ".");
            }
            WorldChat::PushPage();
            SyncBuffs();
            return "You left " + label + ".";
        }

        // Member actions (bank deposit, etc.)
        int myRank = -1;
        {
            std::scoped_lock lock(g_mx);
            auto& g = g_guilds[id];
            ensureGuild(g);
            myRank = PlayerRankIn(id, &g, myBadges);
        }
        if (myRank < 0) return "Join " + label + " first.";

        if (act == "depositgold") {
            const int amt = std::clamp(a_req.value("amount", 0), 0, 500000);
            if (amt <= 0) return "Enter a gold amount to deposit.";
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
            if (!player || !coin || player->GetGoldAmount() < amt) return "You don't have " + std::to_string(amt) + " gold.";
            player->RemoveItem(coin, amt, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                g.gold += amt;
                auto& row = g.overrides[""];
                if (row.name.empty() && !row.custom && row.joinedDay == 0) row.rank = myRank, row.joinedDay = today;
                row.contributed += amt;
                AddLog(g, "bank", std::format("{} deposited {} gold into the guild bank.", Util::PlayerName(), amt));
            }
            if (amt >= 50) WorldChat::Give("", std::clamp(amt / 100, 1, 5));
            Ledger::Count("", "guild_contrib");
            // 2.9.9: Visible member notification in Faction Chat (/f), Activity, and SkyrimNet memory!
            const auto notice = std::format("{} donated {} gold to {}'s Guild Bank.", Util::PlayerName(), amt, label);
            Party::Say("faction", notice, id);
            Activity::Note(Util::PlayerName(), notice);
            OcEvents::NoteNamed("", "guild_bank", notice);
            return std::format("Deposited {} gold into {}'s guild bank.", amt, label);
        }

        if (act == "boost") {
            constexpr int kBoostCost = 200;
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
            if (!player || !coin || player->GetGoldAmount() < kBoostCost) return std::format("Boosting the guild requires {} gold.", kBoostCost);
            player->RemoveItem(coin, kBoostCost, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            int totalBoosts = 0;
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                g.boosts += 1;
                g.gold += kBoostCost / 2;   // half goes straight into the guild treasury too
                totalBoosts = g.boosts;
                auto& row = g.overrides[""];
                if (row.name.empty() && !row.custom && row.joinedDay == 0) row.rank = myRank, row.joinedDay = today;
                row.contributed += kBoostCost;
                AddLog(g, "tier", std::format("{} boosted {} ({} total boosts).", Util::PlayerName(), label, totalBoosts));
            }
            Ledger::Count("", "guild_contrib");
            const auto msg = std::format("{} boosted {}'s Guild Hall! ({} boosts toward the next tier.)", Util::PlayerName(), label, totalBoosts);
            Party::Say("faction", msg, id);
            Activity::Note(Util::PlayerName(), msg);
            OcEvents::NoteNamed("", "guild_boost", msg);
            return std::format("Boosted {} ({} total boosts)!", label, totalBoosts);
        }

        if (act == "upgrade") {
            if (myRank < 3) return "Only Officers and the Guild Master can advance the guild tier.";
            int newTier = 0;
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                const int cur = std::clamp(g.tier, 0, kMaxTier);
                if (cur >= kMaxTier) return label + " has already reached Tier 5 (Sovereign Order).";
                const int nxt = cur + 1;
                if (g.gold < kTierGold[nxt]) return std::format("Need {} gold in the guild bank (currently {}g).", kTierGold[nxt], g.gold);
                if (g.boosts < kTierBoosts[nxt]) return std::format("Need {} member boosts (currently {}).", kTierBoosts[nxt], g.boosts);
                g.gold -= kTierGold[nxt];
                g.tier = nxt;
                newTier = nxt;
                AddLog(g, "tier", std::format("{} advanced {} to Tier {} ({})!", Util::PlayerName(), label, newTier, kTierNames[newTier]));
            }
            SyncBuffs();
            const auto pat = PatronFor(id);
            const auto announce = std::format("{} has ascended to Tier {} — {}! (+{}% guild member blessing: {}.)",
                label, newTier, kTierNames[newTier], TierBuffPct(newTier), pat.buffDesc);
            Party::Say("faction", announce, id);
            Activity::Note(label, announce);
            if (!pat.patron.empty() && newTier >= 3) {
                Chat::System(std::format("{} acknowledges {}'s rise to Tier {} ({}).", pat.patron, label, newTier, kTierNames[newTier]));
            }
            return announce;
        }

        if (act == "callmeeting") {
            if (myRank < 3) return "Only Officers and the Guild Master can call a Faction Meeting.";
            const auto agenda = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "agenda", "Guild council & orders")), 220);
            const auto when = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "when", "in 2 hours")), 60);
            const auto lore = GuildLore(id, label);
            const auto where = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "where", lore.hq)), 120);
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                g.meetings.push_front({ g_nextMeetingId++, "", where, when, agenda, today });
                while (g.meetings.size() > 10) g.meetings.pop_back();
                g.notices.push_front({ "", std::format("Faction Meeting called at {} ({}): {}", where, when, agenda), today });
                while (g.notices.size() > 15) g.notices.pop_back();
                AddLog(g, "meeting", std::format("{} called a faction meeting at {} ({}): {}", Util::PlayerName(), where, when, agenda));
            }
            const auto fmsg = std::format("Faction Meeting called at {} ({}) — Agenda: {}", where, when, agenda);
            Party::Say("faction", fmsg, id);
            // Invite available high-rank officers/members via Meetings::Schedule so they actually gather at Guild HQ!
            const auto officers = HighRankOfficers(id, 3);
            for (const auto& off : officers) {
                if (!off.empty() && Util::Lower(off) != Util::Lower(Util::PlayerName())) {
                    Meetings::Schedule(off, where, when, false);
                }
            }
            Ledger::Count("", "guild_contrib");
            return std::format("Faction Meeting scheduled at {} ({}) — notified {} officer(s) & Faction chat.", where, when, officers.size());
        }

        if (act == "withdrawgold") {
            const int amt = std::clamp(a_req.value("amount", 0), 0, 500000);
            if (amt <= 0) return "Enter a gold amount to withdraw.";
            const int dailyLimit = myRank >= 4 ? -1 : myRank == 3 ? 500 : myRank == 2 ? 100 : 0;
            if (dailyLimit == 0) return "Only Veterans, Officers, and the Guild Master may withdraw gold.";
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                if (g.withdrawnDay != today) g.withdrawnDay = today, g.withdrawnToday = 0;
                if (amt > g.gold) return "The guild bank only has " + std::to_string(g.gold) + " gold.";
                if (dailyLimit > 0 && g.withdrawnToday + amt > dailyLimit) {
                    return std::format("Your rank's daily withdrawal limit is {} gold ({} remaining today).", dailyLimit, std::max(0, dailyLimit - g.withdrawnToday));
                }
                g.gold -= amt;
                g.withdrawnToday += amt;
                AddLog(g, "bank", std::format("{} withdrew {} gold from the guild bank.", Util::PlayerName(), amt));
            }
            if (auto* player = RE::PlayerCharacter::GetSingleton(); auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF)) {
                player->AddObjectToContainer(coin, nullptr, amt, nullptr);
            }
            return std::format("Withdrew {} gold from {}'s guild bank.", amt, label);
        }

        if (act == "deposititem") {
            const auto formId = static_cast<RE::FormID>(a_req.value("form", 0u));
            const int want = std::clamp(a_req.value("count", 1), 1, 100);
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* obj = formId ? RE::TESForm::LookupByID<RE::TESBoundObject>(formId) : nullptr;
            if (!player || !obj || obj->Is(RE::FormType::KeyMaster) || formId == 0xF) return "That item cannot be deposited.";
            int have = 0;
            std::string itemName = Util::GameText(obj->GetName());
            auto inv = player->GetInventory([formId](RE::TESBoundObject& a_o) { return a_o.GetFormID() == formId; });
            for (auto& [o, d] : inv) {
                if (d.second && !d.second->IsQuestObject() && !d.second->IsWorn()) {
                    have += d.first;
                    if (d.second->GetDisplayName()) itemName = Util::GameText(d.second->GetDisplayName());
                }
            }
            const int take = std::min(want, have);
            if (take <= 0) return "You don't have a spare " + itemName + " to deposit.";
            player->RemoveItem(obj, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            int cap = 12;
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                cap = kVaultCap[std::clamp(g.tier, 0, kMaxTier)];
                bool stacked = false;
                for (auto& v : g.vault) {
                    if (v.form == formId) { v.count += take; v.by = ""; v.day = today; stacked = true; break; }
                }
                if (!stacked) {
                    if (static_cast<int>(g.vault.size()) >= cap) {
                        // return item if vault full
                        if (auto* p = RE::PlayerCharacter::GetSingleton()) p->AddObjectToContainer(obj, nullptr, take, nullptr);
                        return std::format("Guild Vault is full ({}/{} slots at Tier {}). Upgrade the guild tier to expand vault capacity.", g.vault.size(), cap, g.tier);
                    }
                    g.vault.push_back({ g_nextVaultId++, formId, itemName, take, "", today });
                }
                AddLog(g, "bank", std::format("{} deposited {}x {} into the guild vault.", Util::PlayerName(), take, itemName));
            }
            Party::Say("faction", std::format("{} stored {}x {} in {}'s Guild Vault.", Util::PlayerName(), take, itemName, label), id);
            Ledger::Count("", "guild_contrib");
            return std::format("Deposited {}x {} into {}'s vault.", take, itemName, label);
        }

        if (act == "withdrawitem") {
            if (myRank < 1) return "Initiates cannot withdraw items from the guild vault.";
            const auto vid = a_req.value("vaultId", 0u);
            RE::FormID formId = 0;
            std::string itemName;
            int count = 0;
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                const auto it = std::find_if(g.vault.begin(), g.vault.end(), [&](const VaultItem& v) { return v.id == vid; });
                if (it == g.vault.end()) return "That item is no longer in the vault.";
                formId = it->form, itemName = it->name;
                count = std::clamp(a_req.value("count", 1), 1, it->count);
                it->count -= count;
                if (it->count <= 0) g.vault.erase(it);
                AddLog(g, "bank", std::format("{} withdrew {}x {} from the guild vault.", Util::PlayerName(), count, itemName));
            }
            if (auto* player = RE::PlayerCharacter::GetSingleton(); auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(formId)) {
                player->AddObjectToContainer(obj, nullptr, count, nullptr);
            }
            return std::format("Withdrew {}x {} from {}'s vault.", count, itemName, label);
        }

        // Officer+ management actions
        if (myRank < 3) return "Only Officers and the Guild Master can manage " + label + ".";

        if (act == "motd") {
            const auto txt = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "text")), 240);
            if (txt.empty()) return "Enter a Message of the Day first.";
            std::scoped_lock lock(g_mx);
            auto& g = g_guilds[id];
            g.motd = txt;
            AddLog(g, "motd", Util::PlayerName() + " updated the Message of the Day.");
            return "Updated " + label + "'s Message of the Day.";
        }

        if (act == "notice") {
            const auto txt = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "text")), 300);
            if (txt.empty()) return "Write an announcement first.";
            std::scoped_lock lock(g_mx);
            auto& g = g_guilds[id];
            g.notices.push_front({ "", txt, today });
            while (g.notices.size() > 15) g.notices.pop_back();
            AddLog(g, "motd", Util::PlayerName() + " posted a guild announcement.");
            return "Posted announcement to " + label + ".";
        }

        if (act == "openrecruit") {
            const bool on = a_req.value("open", true);
            std::scoped_lock lock(g_mx);
            auto& g = g_guilds[id];
            g.openRecruit = on;
            AddLog(g, "recruit", Util::PlayerName() + (on ? " opened recruitment." : " closed recruitment (invite only)."));
            return on ? "Recruitment is now open." : "Recruitment is now invite-only.";
        }

        if (act == "pitch") {
            const auto txt = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "text")), 240);
            if (txt.empty()) return "Enter a recruitment pitch first.";
            std::scoped_lock lock(g_mx);
            auto& g = g_guilds[id];
            g.pitch = txt;
            AddLog(g, "recruit", Util::PlayerName() + " updated the recruitment pitch.");
            return "Updated recruitment pitch.";
        }

        if (act == "postad") {
            std::string pitch;
            {
                std::scoped_lock lock(g_mx);
                pitch = g_guilds[id].pitch;
                AddLog(g_guilds[id], "recruit", Util::PlayerName() + " posted a recruitment ad in [Recruit].");
            }
            const std::string msg = std::format("<{}> is recruiting! {} Apply on SkyBook: http://skyrim.net/skybook/group/{}", label, pitch, id);
            WorldChat::PlayerSays(msg, "guild", {}, 0);
            return "Posted recruitment ad to [Recruit] chat.";
        }

        if (act == "invite") {
            const auto target = Util::Trim(Util::JStr(a_req, "name"));
            if (target.empty()) return "Choose someone to invite.";
            const auto tk = Key(target);
            if (tk.empty()) return "You are already here.";
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                g.kicked.erase(tk);
                g.overrides[tk] = { target, 0, "Recruited by " + Util::PlayerName(), 0, today, true };
                std::erase_if(g.apps, [&](const AppRow& a) { return Util::Lower(a.name) == tk; });
                AddLog(g, "join", Util::PlayerName() + " recruited " + target + " into " + label + ".");
            }
            WorldChat::PushPage();
            return target + " accepted your invitation and joined " + label + "!";
        }

        if (act == "appaccept" || act == "appdecline") {
            const auto target = Util::Trim(Util::JStr(a_req, "name"));
            const auto tk = Key(target);
            const bool acc = act == "appaccept";
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                const auto it = std::find_if(g.apps.begin(), g.apps.end(), [&](const AppRow& a) { return Util::Lower(a.name) == tk; });
                if (it == g.apps.end()) return "No pending application from " + target + ".";
                g.apps.erase(it);
                if (acc) {
                    g.kicked.erase(tk);
                    g.overrides[tk] = { tk.empty() ? std::string{} : target, 0, "Accepted by " + Util::PlayerName(), 0, today, true };
                    AddLog(g, "join", Util::PlayerName() + " accepted " + Display(tk) + "'s application.");
                } else {
                    AddLog(g, "recruit", Util::PlayerName() + " declined " + Display(tk) + "'s application.");
                }
            }
            WorldChat::PushPage();
            return acc ? (Display(tk) + " is now a member of " + label + ".") : ("Declined " + Display(tk) + "'s application.");
        }

        if (act == "promote" || act == "demote" || act == "kick") {
            const auto target = Util::Trim(Util::JStr(a_req, "name"));
            const auto tk = Key(target);
            if (tk.empty()) return "You cannot " + act + " yourself.";
            const int curRank = a_req.value("rank", 1);
            if (curRank >= myRank) return "You cannot " + act + " someone of equal or higher rank.";
            if (act == "promote" && curRank + 1 >= myRank) return "You can only promote members below your own rank.";
            std::string res;
            {
                std::scoped_lock lock(g_mx);
                auto& g = g_guilds[id];
                if (act == "kick") {
                    g.overrides.erase(tk);
                    g.kicked.insert(tk);
                    AddLog(g, "kick", Util::PlayerName() + " removed " + target + " from " + label + ".");
                    res = "Removed " + target + " from " + label + ".";
                } else {
                    const int nextRank = std::clamp(curRank + (act == "promote" ? 1 : -1), 0, 3);
                    auto& row = g.overrides[tk];
                    if (row.name.empty()) row.name = target;
                    row.rank = nextRank;
                    AddLog(g, "rank", std::format("{} {} {} to {}.", Util::PlayerName(), act == "promote" ? "promoted" : "demoted", target, RankName(id, nextRank)));
                    res = std::format("{} is now {} in {}.", target, RankName(id, nextRank), label);
                }
            }
            WorldChat::PushPage();
            return res;
        }

        return "Unknown guild action.";
    }

    void SyncBuffs()
    {
        const auto myBadges = VanillaPlayerBadges();
        std::vector<std::pair<std::string, int>> tiers;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [id, g] : g_guilds) {
                if (PlayerRankIn(id, &g, myBadges) >= 0 && g.tier > 0) {
                    tiers.emplace_back(id, g.tier);
                }
            }
        }
        ApplyPlayerBuffs(tiers);
    }

    int GuildTier(const std::string& a_guildId)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_guilds.find(Util::Lower(a_guildId));
        return it != g_guilds.end() ? std::clamp(it->second.tier, 0, kMaxTier) : 0;
    }

    std::vector<std::string> HighRankOfficers(const std::string& a_guildId, int a_minCount)
    {
        const auto people = WorldChat::People();
        const auto gid = Util::Lower(a_guildId);
        std::vector<std::pair<int, std::string>> ranked;
        Guild snap;
        {
            std::scoped_lock lock(g_mx);
            if (const auto it = g_guilds.find(gid); it != g_guilds.end()) snap = it->second;
        }
        if (people.is_array()) {
            for (const auto& p : people) {
                const auto nm = Util::JStr(p, "name");
                if (nm.empty() || p.value("dead", false) || Util::JStr(p, "group") == "divine") continue;
                const auto k = Util::Lower(nm);
                if (snap.kicked.contains(k)) continue;
                const bool inVanilla = Util::JStr(p, "badge") == gid;
                const auto ovIt = snap.overrides.find(k);
                if (!inVanilla && ovIt == snap.overrides.end()) continue;
                const std::string role = Util::JStr(p, "title").empty() ? Util::JStr(p, "role") : Util::JStr(p, "title");
                const int rank = ovIt != snap.overrides.end() ? ovIt->second.rank : DefaultRankFor(gid, nm, role);
                if (rank >= 2) ranked.emplace_back(rank, nm);
            }
        }
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::vector<std::string> out;
        for (const auto& [r, nm] : ranked) {
            out.push_back(nm);
            if (static_cast<int>(out.size()) >= std::max(1, a_minCount)) break;
        }
        return out;
    }

    void Tick()   // game thread
    {
        const auto now = Clock::now();
        if (now < g_nextTick) return;
        g_nextTick = now + 180s;   // gentle background guild life every 3 minutes

        const auto catalog = Flare::BadgeCatalog();
        const auto people = WorldChat::People();
        if (!catalog.is_object() || !people.is_array() || people.empty()) return;
        const int today = Today();

        // 1. Periodic NPC dues contribution to a random guild bank
        std::vector<std::string> guildIds;
        for (const auto& [id, info] : catalog.items()) {
            if (id != "daedra" && id != "aedra") guildIds.push_back(id);
        }
        if (guildIds.empty()) return;
        const auto& gid = guildIds[g_rng() % guildIds.size()];
        const bool secret = catalog[gid].value("secret", false);

        // Pick a member of gid for dues or an unaffiliated NPC to apply
        std::vector<std::string> members, unaffiliated;
        for (const auto& p : people) {
            const auto nm = Util::JStr(p, "name");
            const auto grp = Util::JStr(p, "group");
            if (nm.empty() || grp == "divine" || p.value("dead", false)) continue;
            const auto b = Util::JStr(p, "badge");
            if (b == gid) members.push_back(nm);
            else if (b.empty()) unaffiliated.push_back(nm);
        }

        std::string duesNotice, duesGid;
        {
            std::scoped_lock lock(g_mx);
            auto& g = g_guilds[gid];
            DefaultsFor(gid, secret, g);

            if (!members.empty() && (g_rng() % 100) < 60) {
                const auto& m = members[g_rng() % members.size()];
                const int dues = 15 + static_cast<int>(g_rng() % 65);
                g.gold += dues;
                auto& ov = g.overrides[Util::Lower(m)];
                if (ov.name.empty()) ov.name = m, ov.rank = 1, ov.joinedDay = today;
                ov.contributed += dues;
                const bool alsoBoost = (g_rng() % 100) < 25;
                if (alsoBoost) {
                    g.boosts += 1;
                    AddLog(g, "tier", std::format("{} contributed {}g dues & boosted the Guild Hall ({} boosts).", m, dues, g.boosts));
                    duesNotice = std::format("{} contributed {} gold and boosted the Guild Hall!", m, dues);
                } else {
                    AddLog(g, "bank", std::format("{} contributed {} gold in guild dues.", m, dues));
                    duesNotice = std::format("{} contributed {} gold in guild dues.", m, dues);
                }
                duesGid = gid;
            } else if (!secret && g.openRecruit && !unaffiliated.empty() && g.apps.size() < 4 && (g_rng() % 100) < 40) {
                const auto& cand = unaffiliated[g_rng() % unaffiliated.size()];
                const auto ck = Util::Lower(cand);
                if (!g.kicked.contains(ck) && !g.overrides.contains(ck) &&
                    std::none_of(g.apps.begin(), g.apps.end(), [&](const AppRow& a) { return Util::Lower(a.name) == ck; })) {
                    static constexpr const char* kNotes[] = {
                        "Looking to join and pull my weight.",
                        "Saw your recruitment post — ready to sign on.",
                        "Heard good things about the hall. Count me in if there's room.",
                        "Ready to put my skills to work for the guild."
                    };
                    g.apps.push_back({ cand, kNotes[g_rng() % std::size(kNotes)], today });
                    AddLog(g, "recruit", cand + " applied to join the guild.");
                }
            }
        }
        if (!duesNotice.empty()) {
            Ledger::Count(duesNotice.substr(0, duesNotice.find(' ')), "guild_contrib");
            // Notify Faction chat if player is a member of this guild (outside g_mx!)
            const auto myBadges = VanillaPlayerBadges();
            if (std::find(myBadges.begin(), myBadges.end(), duesGid) != myBadges.end()) {
                Party::Say("faction", duesNotice, duesGid);
            }
        }
        SyncBuffs();
    }

    json Save()
    {
        json out = json::object();
        std::scoped_lock lock(g_mx);
        for (const auto& [id, g] : g_guilds) {
            if (!g.init) continue;
            json ov = json::array();
            for (const auto& [k, m] : g.overrides) {
                ov.push_back({ { "k", k }, { "n", m.name }, { "r", m.rank }, { "nt", m.note }, { "c", m.contributed }, { "d", m.joinedDay }, { "cu", m.custom } });
            }
            json apps = json::array();
            for (const auto& a : g.apps) apps.push_back({ { "n", a.name }, { "m", a.message }, { "d", a.day } });
            json vault = json::array();
            for (const auto& v : g.vault) vault.push_back({ { "id", v.id }, { "f", v.form }, { "n", v.name }, { "c", v.count }, { "b", v.by }, { "d", v.day } });
            json notices = json::array();
            for (const auto& n : g.notices) notices.push_back({ { "b", n.by }, { "t", n.text }, { "d", n.day } });
            json logArr = json::array();
            for (const auto& l : g.log) logArr.push_back({ { "k", l.kind }, { "t", l.text }, { "d", l.day } });
            json kicked = json::array();
            for (const auto& k : g.kicked) kicked.push_back(k);
            json meetings = json::array();
            for (const auto& m : g.meetings) meetings.push_back({ { "id", m.id }, { "b", m.by }, { "w", m.where }, { "t", m.when }, { "a", m.agenda }, { "d", m.day } });
            out[id] = {
                { "open", g.openRecruit }, { "motd", g.motd }, { "pitch", g.pitch }, { "gold", g.gold },
                { "tier", g.tier }, { "boosts", g.boosts }, { "wd", g.withdrawnDay }, { "wt", g.withdrawnToday },
                { "ov", ov }, { "kicked", kicked }, { "apps", apps }, { "vault", vault }, { "notices", notices }, { "meetings", meetings }, { "log", logArr }
            };
        }
        return { { "guilds", out }, { "nextVault", g_nextVaultId }, { "nextMeeting", g_nextMeetingId } };
    }

    void Load(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        Clear();
        if (!a_j.is_object()) return;
        {
            std::scoped_lock lock(g_mx);
            g_nextVaultId = std::max(1u, a_j.value("nextVault", 1u));
            g_nextMeetingId = std::max(1u, a_j.value("nextMeeting", 1u));
            const auto guilds = a_j.value("guilds", json::object());
            if (!guilds.is_object()) return;
            for (const auto& [id, j] : guilds.items()) {
                if (!j.is_object()) continue;
                Guild g;
                g.id = id;
                g.init = true;
                g.openRecruit = j.value("open", true);
                g.motd = Util::JStr(j, "motd");
                g.pitch = Util::JStr(j, "pitch");
                g.gold = std::max(0, j.value("gold", 500));
                g.tier = std::clamp(j.value("tier", 0), 0, kMaxTier);
                g.boosts = std::max(0, j.value("boosts", 0));
                g.withdrawnDay = j.value("wd", -1);
                g.withdrawnToday = j.value("wt", 0);
                for (const auto& o : j.value("ov", json::array())) {
                    g.overrides[Util::JStr(o, "k")] = { Util::JStr(o, "n"), std::clamp(o.value("r", 1), 0, 4), Util::JStr(o, "nt"), o.value("c", 0), o.value("d", 0), o.value("cu", false) };
                }
                for (const auto& k : j.value("kicked", json::array())) if (k.is_string()) g.kicked.insert(k.get<std::string>());
                for (const auto& a : j.value("apps", json::array())) g.apps.push_back({ Util::JStr(a, "n"), Util::JStr(a, "m"), a.value("d", 0) });
                for (const auto& v : j.value("vault", json::array())) {
                    RE::FormID f = v.value("f", 0u), resolved = f;
                    if (a_intfc && f && !a_intfc->ResolveFormID(f, resolved)) resolved = 0;
                    if (resolved) g.vault.push_back({ v.value("id", g_nextVaultId++), resolved, Util::JStr(v, "n"), std::max(1, v.value("c", 1)), Util::JStr(v, "b"), v.value("d", 0) });
                }
                for (const auto& n : j.value("notices", json::array())) g.notices.push_back({ Util::JStr(n, "b"), Util::JStr(n, "t"), n.value("d", 0) });
                for (const auto& m : j.value("meetings", json::array())) g.meetings.push_back({ m.value("id", g_nextMeetingId++), Util::JStr(m, "b"), Util::JStr(m, "w"), Util::JStr(m, "t"), Util::JStr(m, "a"), m.value("d", 0) });
                for (const auto& l : j.value("log", json::array())) g.log.push_back({ Util::JStr(l, "k"), Util::JStr(l, "t"), l.value("d", 0) });
                g_guilds[id] = std::move(g);
            }
        }
        SyncBuffs();
    }

    void Clear()
    {
        ApplyPlayerBuffs({});   // cleanly revert any applied permanent guild tier buffs on load/reset
        std::scoped_lock lock(g_mx);
        g_guilds.clear();
        g_nextVaultId = 1;
        g_nextMeetingId = 1;
        g_nextTick = {};
    }
}
