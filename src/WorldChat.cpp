#include "PageCore.h"
#include "MarkCore.h"
#include "RecallCore.h"
#include "ThreadCore.h"
#include "Oculory.h"
#include "Requests.h"

#include "PublicAPI.h"

#include <iterator>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <sstream>

// SNC:SN-WORLD-API: the World channel. The notable people of Skyrim (and whoever the player adds) talk in it like a
// World of Warcraft world chat; the player joins with /w (or the World tab). One LLM call per turn, through
// SkyrimNet's custom prompts (PublicSendCustomPromptToLLM, the template prompts/oculory_world_chat.prompt in this
// mod's SkyrimNet plugin folder), writes the next few messages as "Name: message" lines; they are posted one by one,
// a few seconds apart, as people type. A turn starts when the player writes, when something happens in the world
// that SkyrimNet reports (a quest starts, moves on or ends, a notable person dies, a dragon soul), now and then on
// its own, and as a follow-up to keep a conversation going. Everything here is off without SkyrimNet's API v8.

namespace
{
    // 2.6.0: the Network's notices, each with its own switch: the menu's Notices in World, and the same on the box's gear
    // page, where a line already there comes and goes with it (index.html's NOTICE_KINDS knows them by these names).
    constexpr std::array<std::pair<const char*, const char*>, 10> kShows{ { { "blocks", "sbFriendShowBlocks" }, { "motd", "mdMotdSay" }, { "friends", "sbFriendShowRequests" }, { "answers", "sbFriendShowAnswers" }, { "invites", "ptSeeInvites" },
        { "left", "wcShowLeft" }, { "flares", "wcFlareNotices" }, { "feats", "lgNews" }, { "whispers", "wcNpcWhispersBetween" }, { "cards", "dcInWorld" } } };
}

namespace WorldChat
{
    void KeepSessions(std::chrono::steady_clock::time_point a_now);   // 2.1.4: defined with the journal, below
}

namespace
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    constexpr std::uint32_t kPlayer = 0x14;

    // ---- who is in it ------------------------------------------------------------------------------------------
    // group: court (jarls and their courts), faction (guild and faction leaders), legend (main quest, the DLCs,
    // bosses and other famous people), divine (Daedric Princes and the Divines: always present, never an actor).
    struct Seed
    {
        const char* name;
        const char* role;
        const char* group;
    };

    constexpr Seed kSeeds[] = {
        // Whiterun
        { "Balgruuf the Greater", "Jarl of Whiterun", "court" },
        { "Proventus Avenicci", "steward of Whiterun", "court" },
        { "Irileth", "housecarl to Jarl Balgruuf", "court" },
        { "Farengar Secret-Fire", "court wizard of Whiterun", "court" },
        { "Hrongar", "the Jarl of Whiterun's brother", "court" },
        { "Vignar Gray-Mane", "elder of the Gray-Mane clan of Whiterun", "court" },
        // Solitude
        { "Elisif the Fair", "Jarl of Solitude, widow of High King Torygg", "court" },
        { "Falk Firebeard", "steward of Solitude", "court" },
        { "Bryling", "thane of Solitude", "court" },
        { "Sybille Stentor", "court wizard of Solitude", "court" },
        // Windhelm
        { "Ulfric Stormcloak", "Jarl of Windhelm, leader of the Stormcloak rebellion", "court" },
        { "Jorleif", "steward of Windhelm", "court" },
        { "Galmar Stone-Fist", "Ulfric's housecarl and Stormcloak general", "court" },
        { "Wuunferth the Unliving", "court wizard of Windhelm", "court" },
        { "Brunwulf Free-Winter", "Windhelm war veteran", "court" },
        // Markarth
        { "Igmund", "Jarl of Markarth", "court" },
        { "Raerek", "steward of Markarth", "court" },
        { "Faleen", "housecarl to Jarl Igmund", "court" },
        { "Calcelmo", "court wizard of Markarth, scholar of the Dwemer", "court" },
        { "Thongvor Silver-Blood", "of the Silver-Blood family of Markarth", "court" },
        // Riften
        { "Laila Law-Giver", "Jarl of Riften", "court" },
        { "Anuriel", "steward of Riften", "court" },
        { "Unmid Snow-Shod", "housecarl to Jarl Laila", "court" },
        { "Wylandriah", "court wizard of Riften", "court" },
        { "Maven Black-Briar", "head of the Black-Briar family of Riften", "court" },
        // Dawnstar, Falkreath, Morthal, Winterhold
        { "Skald the Elder", "Jarl of Dawnstar", "court" },
        { "Jod", "steward of Dawnstar", "court" },
        { "Madena", "court wizard of Dawnstar", "court" },
        { "Brina Merilis", "Imperial soldier of Dawnstar", "court" },
        { "Siddgeir", "Jarl of Falkreath", "court" },
        { "Nenya", "steward of Falkreath", "court" },
        { "Dengeir of Stuhn", "former Jarl of Falkreath, Siddgeir's uncle", "court" },
        { "Idgrod Ravencrest", "Jarl of Morthal, a seer", "court" },
        { "Aslfur", "steward of Morthal", "court" },
        { "Sorli the Builder", "of Stonehills in Hjaalmarch", "court" },
        { "Korir", "Jarl of Winterhold", "court" },
        { "Malur Seloth", "steward of Winterhold", "court" },
        { "Kraldar", "citizen of Winterhold", "court" },

        // Guilds and factions
        { "Kodlak Whitemane", "Harbinger of the Companions", "faction" },
        { "Aela the Huntress", "of the Companions' Circle", "faction" },
        { "Vilkas", "of the Companions' Circle", "faction" },
        { "Farkas", "of the Companions' Circle", "faction" },
        { "Skjor", "of the Companions' Circle", "faction" },
        { "Savos Aren", "Arch-Mage of the College of Winterhold", "faction" },
        { "Mirabelle Ervine", "Master Wizard of the College of Winterhold", "faction" },
        { "Tolfdir", "Master of Alteration at the College of Winterhold", "faction" },
        { "Ancano", "Thalmor adviser to the College of Winterhold", "faction" },
        { "Mercer Frey", "Guild Master of the Thieves Guild", "faction" },
        { "Brynjolf", "of the Thieves Guild", "faction" },
        { "Delvin Mallory", "of the Thieves Guild", "faction" },
        { "Vex", "of the Thieves Guild", "faction" },
        { "Karliah", "Nightingale", "faction" },
        { "Astrid", "Speaker of the Dark Brotherhood's Falkreath Sanctuary", "faction" },
        { "Nazir", "assassin of the Dark Brotherhood", "faction" },
        { "Babette", "Dark Brotherhood vampire, centuries old in a child's body", "faction" },
        { "Cicero", "Keeper of the Night Mother", "faction" },
        { "Festus Krex", "Dark Brotherhood mage", "faction" },
        { "Viarmo", "headmaster of the Bards College", "faction" },
        { "General Tullius", "military governor of Skyrim, Imperial Legion", "faction" },
        { "Legate Rikke", "Imperial Legion legate", "faction" },
        { "Elenwen", "First Emissary of the Thalmor", "faction" },
        { "Ondolemar", "Thalmor Justiciar in Markarth", "faction" },
        { "Arngeir", "Greybeard of High Hrothgar", "faction" },
        { "Delphine", "one of the last Blades", "faction" },
        { "Esbern", "one of the last Blades, keeper of their lore", "faction" },
        { "Isran", "leader of the Dawnguard", "faction" },
        { "Krev the Skinner", "leader of the Silver Hand", "faction" },

        // Main quest, the DLCs, bosses and other famous people
        { "Alduin", "the World-Eater, firstborn of Akatosh", "legend" },
        { "Paarthurnax", "ancient dragon, master of the Greybeards", "legend" },
        { "Odahviing", "dragon", "legend" },
        { "Durnehviir", "undead dragon of the Soul Cairn", "legend" },
        { "Miraak", "the First Dragonborn, servant of Hermaeus Mora", "legend" },
        { "Harkon", "Lord of the Volkihar vampires", "legend" },
        { "Valerica", "Volkihar vampire, Serana's mother", "legend" },
        { "Serana", "Volkihar vampire, Harkon's daughter", "legend" },
        { "Neloth", "Telvanni wizard of Solstheim", "legend" },
        { "Frea", "Skaal shaman of Solstheim", "legend" },
        { "Storn Crag-Strider", "elder of the Skaal", "legend" },
        { "Ebony Warrior", "legendary warrior seeking a worthy death", "legend" },
        { "Karstaag", "frost giant of Solstheim", "legend" },
        { "Tsun", "shield-thane of Shor, guardian of Sovngarde", "legend" },
        { "Gormlaith Golden-Hilt", "ancient Nord hero", "legend" },
        { "Felldir the Old", "ancient Nord hero", "legend" },
        { "Hakon One-Eye", "ancient Nord hero", "legend" },
        { "Lucien Lachance", "spectral assassin of the Dark Brotherhood", "legend" },
        { "Night Mother", "Unholy Matron of the Dark Brotherhood", "legend" },
        // Notable townsfolk (wcNotables): the people Skyrim's stories keep coming back to
        { "Lydia", "housecarl of Whiterun", "notable" },
        { "Iona", "housecarl of Riften", "notable" },
        { "Jordis the Sword-Maiden", "housecarl of Solitude", "notable" },
        { "Argis the Bulwark", "housecarl of Markarth", "notable" },
        { "Calder", "housecarl of Windhelm", "notable" },
        { "Olfrid Battle-Born", "head of the Battle-Born clan of Whiterun", "notable" },
        { "Idolaf Battle-Born", "of the Battle-Born clan of Whiterun", "notable" },
        { "Jon Battle-Born", "a Battle-Born who wants to be a bard", "notable" },
        { "Avulstein Gray-Mane", "of the Gray-Mane clan of Whiterun", "notable" },
        { "Fralia Gray-Mane", "matriarch of the Gray-Mane clan of Whiterun", "notable" },
        { "Eorlund Gray-Mane", "smith of the Skyforge", "notable" },
        { "Heimskr", "preacher of Talos in Whiterun", "notable" },
        { "Nazeem", "a Whiterun snob who asks if you get to the Cloud District very often", "notable" },
        { "Adrianne Avenicci", "blacksmith of Whiterun", "notable" },
        { "Belethor", "general goods merchant of Whiterun", "notable" },
        { "Arcadia", "alchemist of Whiterun", "notable" },
        { "Ysolda", "a Whiterun trader who dreams of running caravans", "notable" },
        { "Carlotta Valentia", "a Whiterun market trader", "notable" },
        { "Uthgerd the Unbroken", "a Whiterun brawler", "notable" },
        { "Saadia", "a Redguard woman hiding in Whiterun", "notable" },
        { "Kematu", "leader of the Alik'r warriors", "notable" },
        { "Mikael", "bard of the Bannered Mare", "notable" },
        { "Hulda", "innkeeper of the Bannered Mare", "notable" },
        { "Alvor", "blacksmith of Riverwood", "notable" },
        { "Gerdur", "owner of the Riverwood mill", "notable" },
        { "Hod", "Gerdur's husband, of Riverwood", "notable" },
        { "Lucan Valerius", "owner of the Riverwood Trader", "notable" },
        { "Camilla Valerius", "Lucan's sister, of Riverwood", "notable" },
        { "Sven", "bard of Riverwood", "notable" },
        { "Faendal", "a Bosmer archer of Riverwood", "notable" },
        { "Orgnar", "innkeeper of the Sleeping Giant", "notable" },
        { "Ralof", "a Stormcloak soldier from Riverwood", "notable" },
        { "Hadvar", "an Imperial soldier from Riverwood", "notable" },
        { "Erikur", "thane of Solitude", "notable" },
        { "Vittoria Vici", "the Emperor's cousin, East Empire Company in Solitude", "notable" },
        { "Jaree-Ra", "an Argonian schemer at the Solitude docks", "notable" },
        { "Gulum-Ei", "an Argonian smuggler of Solitude", "notable" },
        { "Lisette", "bard of the Winking Skeever", "notable" },
        { "Ahtar", "the headsman of Solitude", "notable" },
        { "Thonar Silver-Blood", "of the Silver-Blood family of Markarth", "notable" },
        { "Betrid Silver-Blood", "Thonar's wife, of Markarth", "notable" },
        { "Eltrys", "a Markarth man looking into the Forsworn", "notable" },
        { "Madanach", "the King in Rags, leader of the Forsworn", "notable" },
        { "Mulush gro-Shugurz", "foreman of Cidhna Mine", "notable" },
        { "Torbjorn Shatter-Shield", "of the Shatter-Shield clan of Windhelm", "notable" },
        { "Tova Shatter-Shield", "of the Shatter-Shield clan of Windhelm", "notable" },
        { "Viola Giordano", "a busybody of Windhelm", "notable" },
        { "Rolff Stone-Fist", "Galmar's brother, a Windhelm drunk", "notable" },
        { "Revyn Sadri", "a Dunmer trader of Windhelm's Gray Quarter", "notable" },
        { "Calixto Corrium", "keeper of the House of Curiosities in Windhelm", "notable" },
        { "Hemming Black-Briar", "son of Maven Black-Briar", "notable" },
        { "Ingun Black-Briar", "Maven's daughter, an alchemist", "notable" },
        { "Sibbi Black-Briar", "Maven's son", "notable" },
        { "Mjoll the Lioness", "a warrior of Riften who fights its corruption", "notable" },
        { "Aerin", "Mjoll's companion in Riften", "notable" },
        { "Bersi Honey-Hand", "owner of the Pawned Prawn in Riften", "notable" },
        { "Madesi", "an Argonian jeweller in Riften", "notable" },
        { "Keerava", "innkeeper of the Bee and Barb", "notable" },
        { "Maramal", "priest of Mara in Riften", "notable" },
        { "Lami", "an alchemist of Morthal", "notable" },
        { "Falion", "court wizard of Morthal", "notable" },
        { "Jonna", "innkeeper of Morthal", "notable" },
        { "Lurbuk", "a tone-deaf bard of Morthal", "notable" },
        { "Silus Vesuius", "a Dawnstar collector of Mythic Dawn relics", "notable" },
        { "Erandur", "a priest of Mara in Dawnstar", "notable" },
        { "Karita", "bard of Dawnstar", "notable" },
        { "Beitild", "a mine owner of Dawnstar", "notable" },
        { "Lod", "blacksmith of Falkreath", "notable" },
        { "Runil", "priest of Arkay in Falkreath", "notable" },
        { "Ranmir", "a heartbroken drunk of Winterhold", "notable" },
        { "Birna", "a trader of Winterhold", "notable" },
        { "Wilhelm", "innkeeper of Ivarstead", "notable" },
        { "Klimmek", "of Ivarstead, who carries supplies to the Greybeards", "notable" },
        { "Mralki", "innkeeper of Rorikstead", "notable" },
        { "Erik the Slayer", "a farmer's son of Rorikstead who wants adventure", "notable" },
        { "Talsgar the Wanderer", "a wandering bard", "notable" },
        // more guild and faction members
        { "Athis", "a Companion", "faction" },
        { "Njada Stonearm", "a Companion", "faction" },
        { "Ria", "a Companion", "faction" },
        { "Torvar", "a Companion", "faction" },
        { "Faralda", "master of Destruction at the College", "faction" },
        { "Phinis Gestor", "master of Conjuration at the College", "faction" },
        { "Drevis Neloren", "master of Illusion at the College", "faction" },
        { "Colette Marence", "master of Restoration at the College", "faction" },
        { "Sergius Turrianus", "master enchanter at the College", "faction" },
        { "Urag gro-Shub", "keeper of the Arcanaeum", "faction" },
        { "Enthir", "a College mage who deals in rare goods", "faction" },
        { "Arniel Gane", "a Dwemer scholar at the College", "faction" },
        { "Brelyna Maryon", "an apprentice at the College", "faction" },
        { "J'zargo", "an ambitious apprentice at the College", "faction" },
        { "Onmund", "an apprentice at the College", "faction" },
        { "Tonilia", "fence of the Thieves Guild", "faction" },
        { "Vekel the Man", "barkeep of the Ragged Flagon", "faction" },
        { "Dirge", "bouncer of the Ragged Flagon", "faction" },
        { "Sapphire", "a thief of the Thieves Guild", "faction" },
        { "Niruin", "a thief of the Thieves Guild", "faction" },
        { "Rune", "a thief of the Thieves Guild", "faction" },
        { "Cynric Endell", "a thief of the Thieves Guild", "faction" },
        { "Vipir the Fleet", "a thief of the Thieves Guild", "faction" },
        { "Thrynn", "a thief of the Thieves Guild", "faction" },
        { "Arnbjorn", "Astrid's husband, of the Dark Brotherhood", "faction" },
        { "Gabriella", "an assassin of the Dark Brotherhood", "faction" },
        { "Veezara", "an assassin of the Dark Brotherhood", "faction" },
        { "Inge Six Fingers", "lute teacher at the Bards College", "faction" },
        { "Aia Arria", "teacher at the Bards College", "faction" },
        { "Jorn", "drum teacher at the Bards College", "faction" },
        { "Pantea Ateia", "flute teacher at the Bards College", "faction" },
        { "Giraud Gemane", "lore teacher at the Bards College", "faction" },
        { "Rulindil", "a Thalmor agent of the Embassy", "faction" },
        { "Borri", "a Greybeard", "faction" },
        { "Einarth", "a Greybeard", "faction" },
        { "Wulfgar", "a Greybeard", "faction" },
        { "Agmaer", "a Dawnguard recruit", "faction" },
        { "Celann", "a Dawnguard veteran", "faction" },
        { "Beleval", "a Dawnguard scout", "faction" },
        { "Durak", "an Orc of the Dawnguard", "faction" },
        { "Florentius Baenius", "a priest of Arkay in the Dawnguard", "faction" },
        { "Gunmar", "beast tamer of the Dawnguard", "faction" },
        { "Sorine Jurard", "inventor of the Dawnguard", "faction" },
        { "Ingjard", "a Dawnguard warrior", "faction" },
        { "Vingalmo", "a Volkihar vampire", "faction" },
        { "Orthjolf", "a Volkihar vampire", "faction" },
        { "Fura Bloodmouth", "a Volkihar vampire", "faction" },
        { "Garan Marethi", "a Volkihar vampire", "faction" },
        { "Rargal Thrall-Master", "a Volkihar vampire", "faction" },
        { "Feran Sadri", "a Volkihar vampire", "faction" },
        { "Lleril Morvayn", "councilor of Raven Rock", "faction" },
        { "Adril Arano", "Lleril's fixer in Raven Rock", "faction" },
        { "Mogrul", "a moneylender of Raven Rock", "faction" },
        { "Glover Mallory", "a smith of Raven Rock, Delvin's brother", "faction" },
        { "Teldryn Sero", "a Dunmer sellsword of Raven Rock", "faction" },
        { "Talvas Fathryon", "Neloth's apprentice", "faction" },
        { "Quaranir", "a monk of the Psijic Order", "legend" },
        { "Mirmulnir", "a dragon", "legend" },
        { "Sahloknir", "a dragon", "legend" },
        { "Vulthuryol", "a dragon of Blackreach", "legend" },
        { "Nahagliiv", "ancient dragon of Rorikstead", "legend" },
        { "Viinturuth", "ancient dragon of Lake Yorgrim", "legend" },
        { "Vuljotnaak", "ancient dragon of the Reach", "legend" },
        { "Naaslaarum", "revered dragon of the Forgotten Vale", "legend" },
        { "Voslaarum", "revered dragon of the Forgotten Vale", "legend" },
        { "Sahrotaar", "serpentine dragon of Apocrypha", "legend" },
        { "Krosulhah", "dragon of Solstheim", "legend" },
        { "Kruziikrel", "dragon of Solstheim", "legend" },
        { "Relonikiv", "dragon of Solstheim", "legend" },
        { "Barbas", "Clavicus Vile's talking dog", "legend" },
        { "M'aiq the Liar", "wandering Khajiit", "legend" },

        // Daedric Princes and the Divines
        { "Azura", "Daedric Prince of dusk and dawn", "divine" },
        { "Boethiah", "Daedric Prince of plots and betrayal", "divine" },
        { "Clavicus Vile", "Daedric Prince of wishes and bargains", "divine" },
        { "Hermaeus Mora", "Daedric Prince of forbidden knowledge", "divine" },
        { "Hircine", "Daedric Prince of the hunt", "divine" },
        { "Jyggalag", "Daedric Prince of order", "divine" },
        { "Malacath", "Daedric Prince of the spurned, god of the Orcs", "divine" },
        { "Mehrunes Dagon", "Daedric Prince of destruction", "divine" },
        { "Mephala", "Daedric Prince of lies and secrets", "divine" },
        { "Meridia", "Daedric Prince of life, foe of the undead", "divine" },
        { "Molag Bal", "Daedric Prince of domination", "divine" },
        { "Namira", "Daedric Prince of decay", "divine" },
        { "Nocturnal", "Daedric Prince of night and luck", "divine" },
        { "Peryite", "Daedric Prince of pestilence", "divine" },
        { "Sanguine", "Daedric Prince of debauchery", "divine" },
        { "Sheogorath", "Daedric Prince of madness", "divine" },
        { "Vaermina", "Daedric Prince of dreams and nightmares", "divine" },
        { "Akatosh", "dragon god of time, chief of the Divines", "divine" },
        { "Arkay", "god of birth and death", "divine" },
        { "Dibella", "goddess of beauty", "divine" },
        { "Julianos", "god of wisdom and logic", "divine" },
        { "Kynareth", "goddess of the sky", "divine" },
        { "Mara", "goddess of love", "divine" },
        { "Stendarr", "god of mercy", "divine" },
        { "Talos", "Tiber Septim ascended, banned by the White-Gold Concordat", "divine" },
        { "Zenithar", "god of work and commerce", "divine" },
        { "Shor", "Nordic god of Sovngarde and mankind", "divine" },
        { "Sithis", "Dread Father, the Void", "divine" },
        { "Magnus", "god of magic, Architect of Mundus", "divine" },
        { "Auri-El", "Elven Dragon God of Time and the Sun", "divine" },
        { "Y'ffre", "Bosmer god of song, forest and the Green Pact", "divine" },
        { "Phynaster", "Altmer hero-god of travel and longevity", "divine" },
        { "Ithelia", "Daedric Prince of Paths, the Unseen", "divine" },
    };

    // Skyrim emojis: the page draws each code (":sweetroll:") as a small picture; the prompt lists them.
    constexpr std::pair<const char*, const char*> kSkyrimEmojis[] = {
        { "sweetroll", "a sweetroll" }, { "cheese", "a wheel of cheese" }, { "fusrodah", "a Thu'um shout" },
        { "dragon", "a dragon" }, { "skooma", "a bottle of skooma" }, { "septim", "gold septims" },
        { "arrowknee", "an arrow in the knee" }, { "mudcrab", "a mudcrab" }, { "horker", "a horker" },
        { "dwemer", "a Dwemer gear" }, { "mead", "a tankard of mead" }, { "nordhelm", "a horned Nord helmet" },
        { "elderscroll", "an Elder Scroll" }, { "soulgem", "a soul gem" }, { "daedra", "a Daedric eye" },
        { "nirnroot", "a glowing nirnroot" },
        { "chicken", "a chicken (never hit one)" }, { "bucket", "a bucket on the head" }, { "cabbage", "a cabbage" },
        { "lute", "a lute" }, { "crown", "a jarl's crown" }, { "wabbajack", "the Wabbajack" },
        { "mammoth", "a mammoth" }, { "giant", "a giant" }, { "draugr", "a draugr" },
        { "wolf", "a wolf" }, { "fang", "vampire fangs" }, { "moons", "Masser and Secunda" },
        { "potion", "a health potion" }, { "lockpick", "a broken lockpick" }, { "sword", "a steel sword" },
        { "bow", "a bow and arrow" },
        // 2.2.1: the mudcrab's moods (tools/emoji/crabs.py)
        { "crabhappy", "a happy mudcrab" }, { "crablol", "a mudcrab crying with laughter" },
        { "crabsad", "a sad mudcrab" }, { "crabcry", "a mudcrab in floods of tears" },
        { "crabrage", "a mudcrab in a rage" }, { "crabsmug", "a smug mudcrab" },
        { "crabthink", "a mudcrab thinking it over" }, { "crablove", "a mudcrab in love" },
        { "crabshock", "a shocked mudcrab" }, { "crabdead", "a mudcrab that has died of it" },
        { "crabcozy", "a cosy mudcrab with a blanket and a hot drink" }, { "crabclap", "a clapping mudcrab" },
        { "crabparty", "a partying mudcrab" }, { "crabyes", "a mudcrab with a claw up: agreed, well done" },
        { "crabno", "a mudcrab with crossed claws: no" }, { "crabgold", "a mudcrab that sees gold" },
        { "crabsleep", "a sleeping mudcrab" }, { "crabsweat", "a nervous mudcrab" },
    };

    // wcLore: why the network exists, in Elder Scrolls terms (the prompt, and the world knowledge entry). It is
    // already there in a new game: nothing the player does wakes it.
    constexpr auto kLore =
        "The world chat runs on Dwemer machinery beneath Skyrim. Their tonal architects built it over some two thousand years, "
        "from the Merethic Era until the whole people vanished in the year 700 of the First Era, and not quite alone: the Dwemer "
        "knelt to nobody, but they argued, wagered and traded with Daedra and Aedra as they would with any clever neighbour, now "
        "with one, now with another, for a secret, a stretch of time or a voice that carries, and built the answers in. When they "
        "were gone within the hour the machines went on, and the gods who had a hand in them became the keepers of the lattice; "
        "that was some thirty-seven centuries ago. They keep it in tune, go on writing in the guide the Dwemer began (the Lexicon), "
        "and speak in the hum when they please, as they reach mortals through shrines and dreams. None of them has ever said why "
        "they go to the trouble. Some priests and scholars remark that the network carries the gods' deeds to every hearth in "
        "Skyrim, and that shrines are fuller for it; it is thought unwise to say so too loudly. "
        "Blackreach and the tonal works between the old Dwemer cities hum with a resonance that carries sound "
        "across the whole province. Dwemer resonators, small brass slates with a glowing glass face, found in the ruins, catch that hum and "
        "send words through it: what is spoken or written into one reaches every other at once, and a resonator can "
        "also be tuned to a single other for a private whisper. Resonators are common now: salvaged from the ruins and "
        "copied by smiths and tinkerers, sold by merchants, and kept in homes, shops, inns and courts all over Skyrim, "
        "so anyone who wants one can join. Scholars such as Calcelmo of Markarth and the mages of the College of "
        "Winterhold study them without fully understanding them. Few have ever seen Blackreach "
        "itself. Guilds, courts and orders tune their sigil into their members' resonators, so a badge shows beside a "
        "member's name: the Companions, the College, a jarl's court, the Legion or the Stormcloaks, the Bards, even the "
        "Thieves Guild for those who know how to read it; a badge cannot be claimed, only given. The lattice also tunes "
        "itself to how the hum answers a voice: whoever hears a post can resonate with it or strike it with dissonance; "
        "each day the lattice lends every resonator a measure of hype, more to the brighter, to amplify the posts its "
        "owner favours, from a single spark to a full Thu'um; and when the Network tells of a deed, the doer's voice rings "
        "louder. That is renown, and renown makes a name burn brighter in every resonator. Tinkerers call this flare and "
        "count ten degrees: "
        "Kindled, Burnished, Resonant, Harmonic, Crowned, Aetherium, Heartsung, Mythic, Ascendant and Et'Ada. Jarls burn "
        "Crowned from the day they take the throne, the Emperor and living legends Heartsung, demigods such as Alduin "
        "Mythic, and no mortal voice has ever burned brighter; the Divines and the Princes burn Ascendant, and the "
        "mightiest of them, Akatosh, Hermaeus Mora, Molag Bal, Mehrunes Dagon and Sheogorath, Et'Ada, as the spirits that "
        "were before the world. A resonator must burn at least Burnished to ring an announcement in the hum's blue "
        "broadcast tone, and from Resonant on old Dwemer glyphs wake in it that only its owner can send. "
        "Flare cannot be bought, though many have tried: only renown raises it. "
        "A resonator also opens Oculory, a window onto the network's sites: Skyrim.net, where the Network's news and the "
        "posts everyone talks about are gathered; SkyBook, where everyone has a page with their posts, the pictures "
        "they and others took of them, their standing and, for merchants, a shop of their best wares; SkyTube, for the "
        "short films people make with their resonators; and Flare, a market where Flare points, earned with renown "
        "and with every post, buy embellishments (a glow or effect on one's name and messages, sigils, frames, "
        "adornments and tints for one's portrait, backgrounds, new glyphs), never the flare itself, with wares of the season and wares sold by the guilds and orders, whose fame grows "
        "with each sale. People band into parties: a party has its own private chat, its members travel together when "
        "they band with a traveller, and a party may take a name and show it publicly beside its members' names. "
        "Invitations go out over the resonator and may be accepted or declined. Each guild, court and order also has "
        "a faction chat that only its members read, where everyone's rank is known and the leader is the one the "
        "faction's own ranks or tradition name (the Arch-Mage of the College, the Harbinger of the Companions, a jarl "
        "of their court) until they die or step down.";
    // 2.6.5: the same for whoever writes a turn: what bears on how people write.
    constexpr auto kLoreShort =
        "The world chat runs on Dwemer tonal machinery beneath Skyrim, abandoned thirty-seven centuries ago and kept in tune since by the Divines and the Daedric Princes, "
        "who built some of it, write in its guide (the Lexicon) and speak in it when they please. Blackreach hums, and resonators, small brass slates with a glowing face, catch the hum: what is written into "
        "one reaches every other at once, or a single one as a private whisper. They are common now, in homes, shops, inns and courts. Scholars such as Calcelmo study them without fully understanding them. "
        "Posts people favour, and deeds the Network tells of, bring renown, and renown makes a name burn brighter (flare, ten degrees from Kindled to Et'Ada); it cannot be bought. "
        "A resonator also opens Oculory: Skyrim.net for the news, SkyBook for everyone's page and shops, SkyTube for short films, and Flare, a market for adornments bought with Flare points. "
        "Parties have a private chat; guilds, courts and orders have one for members and a badge beside the name.";
    // wcAware: that the network exists, in every NPC's prompts (SkyrimNet world knowledge, always injected), so it is
    // kept short; the lore (wcLore) is a second entry that only comes up when a talk touches on it.
    constexpr auto kAware =
        "Skyrim has a world chat that everyone knows and anyone can join: what is written in it is read at once by "
        "everyone in it, wherever they are, and two can also whisper privately. It is widely used, from jarls and guild "
        "leaders to merchants, adventurers and townsfolk. The Dwemer built what carries it; since they vanished the Divines and "
        "the Daedric Princes keep it, and speak in it now and then. "
        "Through it people also use Oculory's sites: Skyrim.net for news, SkyBook for everyone's page, posts, pictures "
        "and shops, SkyTube for short films, and Flare, a market of embellishments bought with Flare points. People form "
        "parties with a private party chat (some with a public name), and every guild, court and order has a "
        "members-only faction chat where ranks and the leader are known.";
    constexpr auto kAwareShort =   // 2.6.5: in every prompt, so as short as it can be; the rest comes up when a talk touches on it
        "Skyrim has a world chat that everyone knows and anyone can join with a resonator, a small Dwemer slate: what is written there is read at once by everyone in it, "
        "wherever they are, and two can whisper privately. The Divines and Daedric Princes keep it and speak in it now and then. The same device opens Skyrim.net (news), "
        "SkyBook (everyone's page, friends and shops), SkyTube (short films) and Flare (a market for adornments). Parties and factions have a chat of their own.";
    constexpr auto kAwareName = "Oculory: World chat";
    constexpr auto kLoreName = "Oculory: World chat lore";
    constexpr auto kHabitsName = "Oculory: how people use it";   // 2.2.1: a third entry, HabitsText below
    constexpr auto kPrompt = "oculory_world_chat";
    constexpr auto kSelfiePrompt = "oculory_selfie_post";   // 2.7.0
    // SNC:SN-WORLD-VARIANT: Oculory's own LLM row on SkyrimNet's AI > LLMs page, declared in the bundle's
    // settings/Oculory.yaml, so its model, provider and samplers can be set apart from everything else. Every text
    // request of Oculory goes on it: World chat, reactions, party and faction chat, invites, undress decisions. 2.0.8:
    // oculory_network (oculory_world_chat before, when it carried World chat alone). A SkyrimNet that does not know the
    // row ("Specified variant ... not found") uses its default config.
    constexpr auto kVariant = "oculory_network";

    struct Member
    {
        std::string name;
        std::string role;
        std::string group;   // court, faction, legend, notable, divine, follower, met, added, local, questgiver
        RE::FormID base = 0;
        RE::FormID ref = 0;  // followers only
        bool modDragon = false;   // 2.10.2: auto-detected from a non-base plugin (gated by wcModDragons)
    };

    // 2.10.2: reject placeholder, punctuation-only, or debug/test NPC names from entering World Chat
    bool IsJunkNpcName(const std::string& a_name)
    {
        const auto t = Util::Trim(a_name);
        if (t.size() < 2) return true;
        const auto c0 = static_cast<unsigned char>(t[0]);
        if (c0 < 0x80 && !std::isalpha(c0)) return true;   // rejects "???", "[Test]", "(Debug)", etc.
        int letters = 0;
        for (unsigned char c : t) {
            if (c >= 0x80 || std::isalpha(c)) ++letters;
        }
        if (letters < 2) return true;
        const auto low = Util::Lower(t);
        if (low.find("???") != std::string::npos || low.starts_with("test ") || low.starts_with("debug ") ||
            low.starts_with("dummy ") || low == "dummy" || low == "test" || low == "debug" || low == "placeholder")
            return true;
        return false;
    }

    struct Line
    {
        std::string who;      // empty: the Network's own line (type news, system or hardcore)
        std::string text;
        bool player = false;
        std::string group;
        std::string with;     // whispers only: the other person (the player's whisper and the answer both carry it)
        std::string type;     // World lines: the chat type (chat, trade, lfm, lfg, defense, guild), or news, system,
                              // hardcore for the Network's own lines; empty = chat
        std::string pic;      // a meme picture posted with the message (its file under the page's pictures/)
        std::string cap;      // the picture's caption, in meme letters on it ("" none); the text goes beside it (since
                              // 1.12.0: before, the text was the caption, or kNoCaption for none)
        std::vector<std::string> more;   // more of the writer's own pictures in the same post, after pic (1.15.0)
        // Reactions (World posts only): the post's number, whom a deed's news is about (reactions credit them, not
        // the Network), likes and dislikes with who gave them, and the boosts (by kind, Flare::BoostCount of them).
        std::uint32_t id = 0;
        std::vector<std::string> subjects;
        int likes = 0, dislikes = 0;
        std::array<int, 6> boosts{};
        struct React
        {
            std::string name;    // "" the player
            int value = 0;       // 1 a like, -1 a dislike, 0 neither (a 😮 or 😢: no renown either way)
            std::string emoji;   // the reaction as shown (1.13.0; before, 👍 or 👎)
        };
        std::vector<React> reacts;
        std::vector<std::pair<std::string, int>> boostedBy;  // name ("" the player) -> boost kind
        // A comment on another post (1.13.0), mostly a picture: its number, writer, what it showed or said, its picture.
        // Kept with the comment, so it still reads right once the post itself has left the log.
        std::uint32_t re = 0;
        std::string reWho, reText, rePic;
        std::string reWords;   // 2.0.4: the post's own words (or its caption), for the quote on the page
        std::string reHint;    // 2.0.4: a model's line that copied the log's "(replying to Name: ...)": whom (not kept)
        std::uint32_t deal = 0;   // 2.3.0: the offer card on it (Offers), 0 none
        std::string lex;          // 2.3.0: the Lexicon's entries it quotes ("id~words;...", Lexicon::Cite)
        std::int64_t ms = 0;   // 2.0.4: when it was posted (unix ms, kept with the save), for the box after a load
        double at = -1;        // 2.6.5: and in the game (days since it began, the hour in the fraction); -1 not known
        bool ready = false;    // 2.4.0: its writer's curse has been at it (Ready)
        bool edited = false;   // 2.6.6: yours, changed after it was posted
        std::string tag;       // 2.5.0: a host's post or an entry, for Contests (not kept)
        // 2.7.0 (wcMerge): a message of a stretch of talk written in one turn: which of its messages it is, and which of them it
        // answers; and the same for the whole session, for when they are posted (not kept)
        int order = 0, own = 0;
        std::uint32_t key = 0, keyRe = 0;
    };
    std::int64_t WallMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

    // The reactions (1.13.0): the page's picker, the NPCs' answers. Value: 1 counts as a like, -1 as a dislike, 0 as
    // neither. ❤️ is a love when an NPC gives it (it may bring hype).
    constexpr std::pair<std::string_view, int> kReactEmojis[] = { { "\U0001F44D", 1 }, { "\u2764\uFE0F", 1 }, { "\U0001F602", 1 },
        { "\U0001F525", 1 }, { "\U0001FAE1", 1 }, { "\U0001F44F", 1 }, { "\U0001F62E", 0 }, { "\U0001F622", 0 }, { "\U0001F914", 0 }, { "\U0001F37F", 0 },
        { "\U0001F44E", -1 }, { "\U0001F621", -1 }, { "\U0001F921", -1 }, { "\U0001F9E2", -1 }, { "\U0001F9C2", -1 } };
    constexpr std::string_view kLikeEmoji = "\U0001F44D", kDislikeEmoji = "\U0001F44E", kLoveEmoji = "\u2764\uFE0F";
    // An emoji's value, or nothing for one that is not a reaction. "❤" without its variation selector counts as ❤️.
    std::optional<int> EmojiValue(std::string_view a_emoji)
    {
        for (const auto& [e, v] : kReactEmojis) {
            if (e == a_emoji) return v;
        }
        if (a_emoji == "\u2764") return 1;
        if (a_emoji.starts_with(":")) {   // 2.7.1: one of yours
            if (const auto own = Emojis::Of(std::string(a_emoji))) return own->react;
        }
        return std::nullopt;
    }
    std::string CanonEmoji(std::string_view a_emoji)
    {
        if (a_emoji.starts_with(":")) {
            if (const auto own = Emojis::Of(std::string(a_emoji))) return own->emoji;
        }
        return a_emoji == "\u2764" ? std::string(kLoveEmoji) : std::string(a_emoji);
    }

    // '%' and '|' escaped, for a value inside the page's target string.
    std::string EncTarget(const std::string& a_text)
    {
        std::string out;
        for (const char c : a_text) out += c == '%' ? std::string("%25") : c == '|' ? std::string("%7C") : std::string(1, c);
        return out;
    }
    constexpr auto kNoCaption = "\xF0\x9F\x93\xB7";   // a picture posted without words (the page shows no caption)

    // The message as the model and the memories read it: a picture as what it shows, its caption, then the words.
    // The picture's description: an NPC's meme or eye picture, or one the player took.
    std::string PictureText(const std::string& a_pic)
    {
        if (a_pic.empty()) return {};
        auto what = Pictures::Describe(a_pic);
        if (what.empty()) what = Snap::Describe(a_pic);
        return what;
    }
    // A comment's context as the model reads it: "(on Nazeem's picture: a smug ...) " or "(replying to Lydia: ...) ".
    // 2.1.1: see WorldChat::CleanText
    std::string CleanTextImpl(const std::string& a_text)
    {
        // the signs (UTF-8 sequences), each run of the same one kept to three
        std::string out;
        out.reserve(std::min<std::size_t>(a_text.size(), 1200));
        std::string last;
        int run = 0;
        for (std::size_t i = 0; i < a_text.size();) {
            const auto c = static_cast<unsigned char>(a_text[i]);
            std::size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
            if (i + n > a_text.size()) n = a_text.size() - i;
            const auto sign = a_text.substr(i, n);
            i += n;
            run = sign == last ? run + 1 : 1;
            last = sign;
            if (run > 3) continue;
            out += sign;
            if (out.size() > 1200) break;   // nothing longer is a chat message
        }
        out = Util::Trim(out);
        // what is left of "Name’s looking at..." once the name is taken as the speaker: "’s looking at..." (2.1.2, seen in a log)
        for (const char* q : { "\u2019s ", "'s " }) {
            const std::size_t qn = std::strlen(q);
            if (out.size() > qn && out.compare(0, qn, q) == 0) out = Util::Trim(out.substr(qn));
        }
        // a stray quote mark in front ("Joric:’not again"), one with no partner after it
        for (int pass = 0; pass < 2 && !out.empty(); ++pass) {
            for (const char* q : { "\u2019", "\u2018", "'", "`" }) {
                const std::size_t qn = std::strlen(q);
                if (out.compare(0, qn, q) == 0 && out.find(q, qn) == std::string::npos) out = Util::Trim(out.substr(qn));
            }
        }
        out = Util::Utf8Prefix(out, 400);
        // no word left (only quote marks, dashes, dots): nothing to post. A letter or digit counts, in any script, and so does
        // an emoji or a symbol like ✌ or ❤ (a post of emojis alone says something)
        bool word = false;
        for (std::size_t i = 0; i < out.size() && !word; ++i) {
            const auto c = static_cast<unsigned char>(out[i]);
            const auto c1 = i + 1 < out.size() ? static_cast<unsigned char>(out[i + 1]) : 0;
            if (c < 0x80) word = std::isalnum(c) != 0;
            else if (c >= 0xC3 && c <= 0xDF) word = true;               // Latin, Greek, Cyrillic... letters
            else if (c >= 0xE3 && c <= 0xED) word = true;               // CJK and the rest of the BMP's scripts
            else if (c == 0xE2 && c1 >= 0x98 && c1 <= 0x9E) word = true;   // U+2600..27BF: ☀ ✌ ❤
            else if (c >= 0xF0) word = true;                            // emojis
        }
        return word ? out : std::string{};
    }

    std::string CommentContext(const Line& a_line, std::size_t a_quote = 140)
    {
        if (!a_line.re) return {};
        auto text = CleanTextImpl(a_line.reText);   // 2.1.1: an old post that looped is not quoted as it was
        if (text.size() > a_quote) text = Util::Utf8Prefix(text, a_quote) + "...";
        return "(" + std::string(a_line.rePic.empty() ? "replying to " : "on ") + (a_line.reWho.empty() ? std::string("the Network") : a_line.reWho) +
               (a_line.rePic.empty() ? "" : "'s picture") + (text.empty() ? "" : ": " + text) + ") ";
    }
    bool Flag(const char* a_key);
    bool OwnEmojis() { return Flag("wcEmoji") && Flag("wcOwnEmojis"); }   // 2.7.1: the people of the channel use yours
    std::string ReadableAs(const Line& a_line, std::size_t a_quote, bool a_marks)
    {
        const auto context = a_marks ? CommentContext(a_line, a_quote) : MarkCore::Strip(CommentContext(a_line, a_quote));
        const auto clean = a_marks ? CleanTextImpl(a_line.text) : MarkCore::Strip(CleanTextImpl(a_line.text));   // 2.1.1: posts already in the log go into prompts cleaned as new ones are
        if (a_line.pic.empty()) return context + clean + (a_line.deal ? Offers::Told(a_line.deal) : !a_line.player && a_line.with.empty() ? Contests::Told(a_line.id) : std::string{});
        const auto what = PictureText(a_line.pic);
        std::string out = context + (a_line.more.empty() ? "[picture: " : "[" + std::to_string(a_line.more.size() + 1) + " pictures: 1) ") +
                          (what.empty() ? std::string("a picture") : what);
        for (std::size_t i = 0; i < a_line.more.size(); ++i) {
            const auto next = PictureText(a_line.more[i]);
            out += "; " + std::to_string(i + 2) + ") " + (next.empty() ? std::string("a picture") : next);
        }
        if (!a_line.cap.empty()) out += ", captioned \"" + a_line.cap + "\"";
        out += "]";
        if (!clean.empty() && a_line.text != kNoCaption) out += " " + clean;
        return out;
    }
    // a_marks: with the marks in it (2.6.6) and the emojis of yours by their codes (2.7.1), for whoever writes in the channel
    std::string Readable(const Line& a_line, std::size_t a_quote = 140, bool a_marks = false)
    {
        const auto text = ReadableAs(a_line, a_quote, a_marks);
        return a_marks && OwnEmojis() ? text : Emojis::InWords(text);
    }

    // The chat types inside World, as WoW's channels: each message goes in the one that fits its subject.
    constexpr std::pair<const char*, const char*> kTypes[] = { { "chat", "Chat" }, { "trade", "Trade" }, { "lfm", "LFM" },
        { "lfg", "LFG" }, { "defense", "Defense" }, { "guild", "Recruit" } };

    // A tag as the model or the player writes it ("Trade", "WTS", "General", "LocalDefense"...) to a type key, or "".
    std::string TypeOf(std::string a_tag)
    {
        std::string key;
        for (const char c : a_tag) {
            if (std::isalnum(static_cast<unsigned char>(c))) key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        while (!key.empty() && std::isdigit(static_cast<unsigned char>(key.front()))) key.erase(0, 1);   // "2. Trade"
        static const std::unordered_map<std::string, std::string> kAlias = { { "chat", "chat" }, { "general", "chat" },
            { "world", "chat" }, { "say", "chat" }, { "trade", "trade" }, { "wts", "trade" }, { "wtb", "trade" },
            { "lfm", "lfm" }, { "lookingformore", "lfm" }, { "help", "lfm" },
            { "lfg", "lfg" }, { "lookingforgroup", "lfg" }, { "defense", "defense" }, { "localdefense", "defense" },
            { "worlddefense", "defense" }, { "defence", "defense" }, { "guild", "guild" }, { "guildrecruitment", "guild" },
            { "recruit", "guild" }, { "recruiting", "guild" }, { "recruitment", "guild" },
            { "whisper", "chat" }, { "whispers", "chat" }, { "news", "news" }, { "network", "news" } };   // a "[Whisper]" in front of a whisper answer (seen from Gemma 4 26B)
        const auto it = kAlias.find(key);
        return it == kAlias.end() ? std::string{} : it->second;
    }

    const char* TypeTag(const std::string& a_type)
    {
        for (const auto& [key, tag] : kTypes) {
            if (a_type == key) return tag;
        }
        if (a_type == "news") return "News";            // the Network's own lines
        if (a_type == "system") return "Channel";
        if (a_type == "hardcore") return "Hardcore";
        return "Chat";
    }

    // Takes chat-type tags ("[Trade] ") off the front of a_text; the last one found wins. Other bracketed text stays.
    std::string TakeType(std::string& a_text)
    {
        std::string type;
        while (a_text.size() > 2 && a_text.front() == '[') {
            const auto close = a_text.find(']');
            if (close == std::string::npos || close > 24) break;
            const auto inner = a_text.substr(1, close - 1);
            const auto t = TypeOf(inner);
            if (t.empty()) break;
            type = t;
            a_text = Util::Trim(a_text.substr(close + 1));
        }
        return type;
    }

    // The type a message's own words give it, for one the model tagged [Chat] or left untagged: "WTS ..." is Trade,
    // "LFM ..." looking for more, "LFG ..." looking for a group (models sometimes post an ad in [Chat]). "" when
    // nothing says.
    std::string TypeFromText(const std::string& a_text)
    {
        std::size_t i = 0;   // past emojis, stars and other marks in front
        while (i < a_text.size() && !std::isalnum(static_cast<unsigned char>(a_text[i]))) ++i;
        std::string first;
        for (; i < a_text.size() && std::isalnum(static_cast<unsigned char>(a_text[i])); ++i) first += static_cast<char>(std::tolower(static_cast<unsigned char>(a_text[i])));
        if (first == "wts" || first == "wtb" || first == "wtt") return "trade";   // not "selling": "Selling us out, Ulfric?"
        if (first == "lfm" || (first.size() == 4 && first.starts_with("lf") && std::isdigit(static_cast<unsigned char>(first[2])) && first[3] == 'm')) return "lfm";
        if (first == "lfg") return "lfg";
        for (const char* word : { "WTS", "WTB" }) {   // "Fresh from the forge! WTS steel ingots"
            for (auto at = a_text.find(word); at != std::string::npos; at = a_text.find(word, at + 1)) {
                const bool start = at == 0 || !std::isalnum(static_cast<unsigned char>(a_text[at - 1]));
                const bool end = at + 3 >= a_text.size() || !std::isalnum(static_cast<unsigned char>(a_text[at + 3]));
                if (start && end) return "trade";
            }
        }
        return {};
    }

    // A title in front of a name, as WoW shows one ("Jarl Balgruuf the Greater"): the well-known ones by name, the
    // rest from the person's role (a jarl, steward, housecarl, court wizard or thane). "" when none, or when the name
    // already starts with it (General Tullius).
    std::string TitleFor(const std::string& a_name, const std::string& a_role)
    {
        static const std::unordered_map<std::string, std::string> kByName = { { "kodlak whitemane", "Harbinger" },
            { "savos aren", "Arch-Mage" }, { "mirabelle ervine", "Master Wizard" }, { "mercer frey", "Guild Master" },
            { "karliah", "Nightingale" }, { "cicero", "Keeper" }, { "viarmo", "Headmaster" }, { "elenwen", "First Emissary" },
            { "ondolemar", "Justiciar" }, { "arngeir", "Master" }, { "borri", "Master" }, { "einarth", "Master" },
            { "wulfgar", "Master" }, { "harkon", "Lord" }, { "madanach", "King" }, { "lleril morvayn", "Councilor" },
            { "galmar stone-fist", "" }, { "dengeir of stuhn", "" }, { "hrongar", "" } };
        const auto name = Util::Lower(a_name);
        std::string title;
        if (const auto it = kByName.find(name); it != kByName.end()) {
            title = it->second;
        } else {
            const auto role = Util::Lower(a_role);
            static constexpr std::pair<const char*, const char*> kByRole[] = { { "jarl of ", "Jarl" }, { "steward of ", "Steward" },
                { "steward to ", "Steward" }, { "housecarl", "Housecarl" }, { "court wizard", "Court Wizard" }, { "thane of ", "Thane" } };
            for (const auto& [start, t] : kByRole) {
                if (role.starts_with(start)) { title = t; break; }
            }
        }
        if (title.empty() || name.starts_with(Util::Lower(title) + " ")) return {};
        return title;
    }

    std::mutex g_lock;
    std::vector<Member> g_seeded;                       // kSeeds found in the game (divines always)
    std::unordered_map<std::string, RE::FormID> g_uniqueByName;   // lowercase name -> unique TESNPC
    std::unordered_map<std::string, RE::FormID> g_anyByName;      // lowercase name -> a TESNPC not flagged unique
    std::vector<Member> g_followers;
    std::vector<std::string> g_nearby;   // named people near the player right now (not followers), nearest first
    // 2.0.9 (Oculory Sandbox): the channel's people on their device near the player: name -> (doing, until); g_onDeviceLock
    std::mutex g_onDeviceLock;
    std::map<std::string, std::pair<std::string, std::chrono::steady_clock::time_point>> g_onDevice;
    std::vector<std::pair<std::string, RE::FormID>> g_nearbyRefs;   // the same, with their references
    // Names of the people near the player by reference, for the picture decorator (SkyrimNet calls it on its own
    // workers, where no game call is allowed); kept by RefreshFollowers on the game thread.
    std::mutex g_refNamesMx;
    std::unordered_map<RE::FormID, std::string> g_refNames;
    std::vector<Member> g_met;                          // unique NPCs the player has talked to (saved)
    std::set<std::string> g_dead;                       // lowercase names (saved)
    std::deque<Line> g_log;                             // the last World lines (saved)
    std::deque<std::string> g_events;                   // recent world events (saved)
    std::deque<std::string> g_newEvents;                // not talked about yet
    std::vector<Member> g_roster;                       // as of the last rebuild
    std::unordered_map<std::string, std::size_t> g_rosterAt;   // 2.6.1: by name in lower case (they were searched one by one, by hundreds of callers)
    std::deque<json> g_snEvents;                        // SkyrimNet callbacks, handled on the game thread

    std::atomic_bool g_init{ false };
    std::atomic_bool g_worldReady{ false };
    std::atomic_bool g_busy{ false };
    std::atomic_bool g_paused{ false };

    std::optional<Clock::time_point> g_playerTurnAt;
    std::string g_playerText;
    bool g_playerDirect = false;   // 2.8.7: player quoted a post or used @<name> -> respond immediately without random stagger

    bool HasAtMention(const std::string& a_s)
    {
        for (std::size_t i = 0; i + 1 < a_s.size(); ++i) {
            if (a_s[i] != '@') continue;
            if (i > 0 && std::isalnum(static_cast<unsigned char>(a_s[i - 1]))) continue;   // skip email-like addresses
            const unsigned char nxt = static_cast<unsigned char>(a_s[i + 1]);
            if (std::isalnum(nxt) || nxt >= 0x80) return true;
        }
        return false;
    }
    std::optional<Clock::time_point> g_followupAt;
    int g_followups = 0;
    struct HostAsk { std::string who, text; Clock::time_point at; };
    std::optional<HostAsk> g_hostAsk;   // 2.7.1: an NPC asked about the hosts or what they have set, and no host has answered yet
    std::string g_lastKind;
    Clock::time_point g_nextAmbient{};
    Clock::time_point g_lastEventTurn{};
    Clock::time_point g_lastFollowers{};
    std::mutex g_wantedLock;                  // g_wanted (the menu reads it)
    std::unordered_set<std::string> g_wanted;  // who of the channel may have pictures taken, as of the last refresh
    // Selfie sessions' posts waiting for their turn (1.15.0): who, their new selfies (file, description), where they
    // were taken if the resonance did not reach there. g_lock.
    struct SelfieQueued
    {
        std::string who;
        std::vector<std::pair<std::string, std::string>> pictures;
        std::string takenIn;
        Clock::time_point at;
    };
    std::deque<SelfieQueued> g_selfiePosts;
    struct SnEventPost
    {
        std::string who, summary;
        Clock::time_point at;
    };
    std::deque<SnEventPost> g_snEventPosts;   // 2.8.4: SkyrimNet-event-triggered NPC chat posts (g_lock)

    // Lines waiting to be posted. Each turn's lines come at random intervals that add up to the time until the next
    // turn of their kind: an idle turn's ("initial", new topics) over the conversation timer, and they hold nothing up;
    // answers (to you, to a subject, to someone called out) over the answers' own timer (wcReplyCooldown), and the
    // next automatic turn waits for them.
    struct Pending
    {
        Clock::time_point at;
        Line line;
        std::string kind;       // the turn it came from
        bool initial = false;   // a new topic, not an answer
        bool last = false;      // the last line of its turn
        Clock::duration tail{}; // last line of answers: the rest of the answers' time, before more answers may come
        bool waited = false;    // 2.0.3: held once for its writer to finish typing on the device (Slate::BeginPost)
        bool typed = false;     // 2.1.6 (wcPhysical): being typed on the device in their hand
        bool instant = false;   // 2.8.7: direct reply to player whisper / quote / @<name> (post immediately)
        Clock::time_point held{};   // 2.1.6: waiting for them to have it in hand since then
    };
    std::deque<Pending> g_posting;   // in time order
    // 2.7.0 (wcMerge): what rides along with the next stretch of talk: news, an ad, a god's word, picked and waiting
    struct Rider
    {
        std::string kind, to;
        json ad = json::object();
        std::vector<std::string> about, labels;   // news: whom it is about, and who they are
        Clock::time_point since{};
    };
    std::deque<Rider> g_riders;
    std::uint32_t g_nextThread = 1;
    std::unordered_map<std::uint32_t, std::uint32_t> g_threadIds;   // a talk's message -> its post's number, once posted
    struct Lanes { int you = 0, alone = 0, talks = 0, lines = 0, along = 0, reactions = 0; };
    Lanes g_lanes;   // this session's requests, for the menu
    Clock::time_point g_lastTick{};
    Clock::time_point g_lastAnswerAt{};   // when SkyrimNet last answered a turn
    std::optional<Clock::time_point> g_knowledgeRecheck;   // a second look at the world knowledge after a load

    // Whispers: private, never in g_log or the World chat memories. One pending whisper turn per person.
    std::deque<Line> g_whispers;                        // both ways, as many as the box keeps (saved)
    struct PendingWhisper
    {
        std::string to;
        std::string text;
        Clock::time_point at;
        bool noted = false;   // 2.1.4: "X is asleep" said once while it waits for them
        Clock::time_point since{};
    };
    std::vector<PendingWhisper> g_whisperQueue;
    std::string g_lastWhisperFrom;                      // for /r
    std::string g_rosterSig;                            // what the page last got (roster, ignored, dead)

    // Merchants and trainers who advertise in World (wcAds): every unique NPC with a vendor faction that has a merchant
    // chest, or whose class trains a skill. Found once at data load; their references once per game load.
    // Services the game offers by dialogue rather than barter, by the vanilla NPC who offers them. kind: bard,
    // carriage, horse, ferry, hireling, house, wedding, job. detail: the house, the ferry's goal or what a job buys.
    // Innkeepers (a merchant in an inn) and fences (a vendor faction that buys stolen goods) are found from game data.
    struct ServiceSeed
    {
        const char* name;
        const char* kind;
        const char* detail;
        int price;
    };
    constexpr ServiceSeed kServices[] = {
        { "Sven", "bard", "", 0 }, { "Mikael", "bard", "", 0 }, { "Lisette", "bard", "", 0 }, { "Karita", "bard", "", 0 },
        { "Lurbuk", "bard", "", 0 }, { "Talsgar the Wanderer", "bard", "", 0 },
        { "Bjorlam", "carriage", "", 0 }, { "Thaer", "carriage", "", 0 }, { "Alfarinn", "carriage", "", 0 },
        { "Sigaar", "carriage", "", 0 }, { "Kibell", "carriage", "", 0 },
        { "Skulvar Sable-Hilt", "horse", "", 1000 }, { "Geimund", "horse", "", 1000 }, { "Hofgrir Horse-Crusher", "horse", "", 1000 },
        { "Ulundil", "horse", "", 1000 }, { "Cedran", "horse", "", 1000 },
        { "Gjalund Salt-Sage", "ferry", "Raven Rock on Solstheim", 250 },
        { "Jenassa", "hireling", "", 500 }, { "Marcurio", "hireling", "", 500 }, { "Belrand", "hireling", "", 500 },
        { "Vorstag", "hireling", "", 500 }, { "Stenvar", "hireling", "", 500 },
        { "Proventus Avenicci", "house", "Breezehome", 5000 }, { "Anuriel", "house", "Honeyside", 8000 },
        { "Raerek", "house", "Vlindrel Hall", 8000 }, { "Jorleif", "house", "Hjerim", 12000 },
        { "Falk Firebeard", "house", "Proudspire Manor", 25000 },
        { "Maramal", "wedding", "", 200 },
        { "Hod", "job", "firewood", 5 }, { "Hert", "job", "firewood", 5 }, { "Grosta", "job", "firewood", 5 }, { "Gilfre", "job", "firewood", 5 },
    };

    struct Vendor
    {
        std::string name;
        RE::FormID base = 0;
        RE::TESFaction* faction = nullptr;   // the first vendor faction with a merchant chest (as SeverActions does)
        int skill = -1;                      // RE::CLASS_DATA::Skill the class teaches
        int maxLevel = 0;                    // the class's maximum training level
        const ServiceSeed* service = nullptr;
        bool fence = false;                  // a vendor faction that buys stolen goods
    };
    std::unordered_map<std::string, RE::TESObjectCELL*> g_houseCells;   // house name -> its interior cell
    struct QuestAd
    {
        int count = 0;
        Clock::time_point last{};
    };
    std::unordered_map<RE::FormID, QuestAd> g_questAds;   // quests announced (counts saved)
    Clock::time_point g_lastLeadsPoll{};
    std::vector<Vendor> g_vendors;
    std::unordered_map<RE::FormID, RE::FormID> g_vendorRefs;   // base -> actor reference
    bool g_vendorRefsBuilt = false;
    std::deque<std::string> g_recentAds;                // lowercase names, the last few advertisers
    struct Trader
    {
        std::string name;
        std::string role;
    };
    std::deque<Trader> g_traders;                       // who advertised lately: valid speakers, and in the page's list
    Clock::time_point g_nextAd{};
    Clock::time_point g_nextNews{ Clock::time_point::max() };     // the Network's own gossip (wcNews)
    Clock::time_point g_nextEntry{};   // 2.5.0: when somebody may next send something in for a contest
    Clock::time_point g_nextDivine{ Clock::time_point::max() };   // a Prince or a Divine on a mortal (wcDivineComments)
    Clock::time_point g_nextNpcWhisper{ Clock::time_point::max() };   // an NPC whispers to the player or to another NPC
    // Someone asked in a talk to whisper another NPC (the Oculory_WorldChat action) gets an answer: who answers whom, when.
    struct AskedAnswer
    {
        std::string from, to;
        Clock::time_point at;
    };
    std::deque<AskedAnswer> g_askedAnswers;
    struct VendorInfo
    {
        std::string name;
        std::string role;
        RE::FormID hold = 0;    // the hold the vendor was placed in
    };
    std::unordered_map<RE::FormID, VendorInfo> g_vendorInfo;   // base -> who and where, per game load
    std::vector<Member> g_questGivers;                        // the player's hold's quest givers (quest leads)
    std::atomic<RE::FormID> g_playerHold{ 0 };                // the hold the player was last in (game thread sets it)

    // 2.8.4: Grounded, verifiable [LFM] tasks (real non-quest items, Oculory photo/evidence/short/meme commissions, hunts, SkyBook favors).
    struct LfmTask
    {
        std::uint32_t id = 0;
        std::uint32_t postId = 0;
        std::string who;
        std::string kind;      // item_fetch | photo_person | photo_place | short_film | meme_roast | hunt_bounty | skybook_wall
        std::string target;    // exact item name / NPC name / place name / creature category
        std::string matchKey;  // lower-case match token
        RE::FormID form = 0;
        int count = 1;
        int progress = 0;
        int reward = 100;
        int renown = 4;
        std::uint32_t dealCard = 0;
        bool done = false;
        std::int64_t createdMs = 0;
    };
    std::deque<LfmTask> g_lfmTasks;      // active grounded [LFM] tasks (g_lock)
    std::uint32_t g_nextLfmId = 1;       // g_lock
    void CheckLfmPlayerPost(const Line& a_line);
    void CheckLfmKill(RE::Actor* a_victim, RE::Actor* a_killer);

    // The hold a location lies in: itself or the first parent with the LocTypeHold keyword (keywords keep their EDIDs).
    RE::FormID HoldOf(RE::BGSLocation* a_loc)
    {
        for (int i = 0; a_loc && i < 16; ++i, a_loc = a_loc->parentLoc) {
            if (a_loc->HasKeywordString("LocTypeHold")) return a_loc->GetFormID();
        }
        return 0;
    }

    RE::FormID PlayerHold() { return g_playerHold.load(); }

    // Game thread: the player's hold now; the last one is kept in the wilderness, where some cells have no location.
    void RefreshPlayerHold()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return;
        if (const auto hold = HoldOf(player->GetCurrentLocation())) g_playerHold = hold;
    }

    std::vector<Line> g_burst;    // lines since the last memory write
    Clock::time_point g_burstLast{};

    std::string g_menuNote;       // what the last add from the menu did

    float Rand(float a_lo, float a_hi)
    {
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::uniform_real_distribution<float> d(a_lo, a_hi);
        return d(rng);
    }

    Clock::duration Seconds(float a_s) { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(a_s)); }

    bool Has(const json& j, const char* k) { return j.is_object() && j.contains(k); }

    std::string Str(const json& j, const char* k)
    {
        return Has(j, k) && j[k].is_string() ? j[k].get<std::string>() : std::string{};
    }

    std::uint64_t U64(const json& j, const char* k)
    {
        if (!Has(j, k)) return 0;
        const auto& v = j[k];
        if (v.is_number_unsigned()) return v.get<std::uint64_t>();
        if (v.is_number_integer()) return static_cast<std::uint64_t>(v.get<std::int64_t>());
        return 0;
    }

    json DataOf(const json& a_ev)
    {
        if (!Has(a_ev, "data")) return json::object();
        const auto& d = a_ev["data"];
        if (d.is_object()) return d;
        if (d.is_string()) {
            try {
                auto parsed = json::parse(d.get<std::string>());
                if (parsed.is_object()) return parsed;
            } catch (...) {}
        }
        return json::object();
    }

    bool Available()
    {
        return SkyNet::Available() && PublicSendCustomPromptToLLM && PublicGetVersion && PublicGetVersion() >= 8;
    }

    bool Flag(const char* a_key) { const auto v = Config::Get(a_key); return v.is_boolean() && v.get<bool>(); }
    bool On() { return Flag("worldChat"); }
    float Num(const char* a_key) { const auto v = Config::Get(a_key); return v.is_number() ? v.get<float>() : 0.0f; }

    std::set<std::string> NameSet(const char* a_key)
    {
        std::set<std::string> out;
        const auto v = Config::Get(a_key);
        if (v.is_array()) {
            for (const auto& s : v) {
                if (s.is_string()) out.insert(Util::Lower(Util::Trim(s.get<std::string>())));
            }
        }
        return out;
    }

    // ---- roster ---------------------------------------------------------------------------------------------
    // Game thread (followers come from loaded actors). Category switches, removals, the dead and duplicates
    // applied; g_roster is replaced.
    void PushPageNow(bool a_all = false);

    // ---- Names in a text ---------------------------------------------------------------------------------------------
    // Whether a message names someone: their full name as whole words ("delicious" and "Destruction" do not name Io,
    // "Old Hroldan Inn" does not name Olda), not inside a longer known name that holds it ("Fathis Indaryn was seen"
    // names Fathis Indaryn, not Indaryn), or their first name alone, as a whole word in what is left once every known
    // full name is taken out, when nobody else's name starts with it or is it ("Niklas" names nobody while Niklas and
    // Niklas Peryval are both in the channel). Known names: the channel, the traders and the player (SetKnownNames, at
    // each roster rebuild).
    std::mutex g_namesMx;
    std::string g_namesSig;
    std::unordered_map<std::string, std::vector<std::string>> g_longerNames;   // name -> longer known names holding it
    std::unordered_map<std::string, int> g_firstNames;                          // first word (or one-word name) -> how many
    std::vector<std::string> g_knownNames;                                      // lowercase, longest first

    bool WordAt(const std::string& a_text, std::size_t a_at, std::size_t a_len)
    {
        const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
        return (a_at == 0 || !word(a_text[a_at - 1])) && (a_at + a_len >= a_text.size() || !word(a_text[a_at + a_len]));
    }
    bool HasWord(const std::string& a_text, const std::string& a_word)
    {
        if (a_word.empty()) return false;
        for (auto at = a_text.find(a_word); at != std::string::npos; at = a_text.find(a_word, at + 1)) {
            if (WordAt(a_text, at, a_word.size())) return true;
        }
        return false;
    }
    void BlankWord(std::string& a_text, const std::string& a_word)
    {
        if (a_word.empty()) return;
        for (auto at = a_text.find(a_word); at != std::string::npos; at = a_text.find(a_word, at + a_word.size())) {
            if (WordAt(a_text, at, a_word.size())) std::fill_n(a_text.begin() + static_cast<std::ptrdiff_t>(at), a_word.size(), ' ');
        }
    }
    std::string FirstWord(const std::string& a_lowerName)
    {
        const auto sp = a_lowerName.find(' ');
        return sp == std::string::npos ? a_lowerName : a_lowerName.substr(0, sp);
    }

    // g_lock held (it reads the roster and the traders). 2.6.1: compared on a thread of its own: every name with every other
    // one, a quarter of a million pairs, whenever somebody joined the channel.
    void SetKnownNames()
    {
        std::vector<std::string> names;
        names.reserve(g_roster.size() + g_traders.size() + 1);
        for (const auto& m : g_roster) names.push_back(Util::Lower(m.name));
        for (const auto& t : g_traders) names.push_back(Util::Lower(t.name));
        names.push_back(Util::Lower(Util::PlayerName()));
        std::erase(names, std::string{});
        std::sort(names.begin(), names.end());
        names.erase(std::unique(names.begin(), names.end()), names.end());
        std::string sig;
        for (const auto& n : names) sig += n + "\x1e";
        {
            std::scoped_lock lock(g_namesMx);
            if (sig == g_namesSig) return;
            g_namesSig = sig;
        }
        Util::Spawn("World chat: the channel's names", [names = std::move(names), sig = std::move(sig)]() mutable {
            std::stable_sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
            decltype(g_longerNames) longerNames;
            decltype(g_firstNames) firstNames;
            for (std::size_t i = 0; i < names.size(); ++i) {
                for (std::size_t j = 0; j < i && names[j].size() > names[i].size(); ++j) {   // only longer ones come before
                    if (HasWord(names[j], names[i])) longerNames[names[i]].push_back(names[j]);
                }
                ++firstNames[FirstWord(names[i])];
            }
            std::scoped_lock lock(g_namesMx);
            if (sig != g_namesSig) return;   // somebody else joined meanwhile
            g_longerNames = std::move(longerNames);
            g_firstNames = std::move(firstNames);
            g_knownNames = std::move(names);
        });
    }

    bool Names(const std::string& a_lowerText, const std::string& a_name)
    {
        if (a_lowerText.empty() || a_name.empty()) return false;
        const auto key = Util::Lower(a_name);
        const auto first = FirstWord(key);
        if (a_lowerText.find(first) == std::string::npos) return false;   // 2.6.1: nearly always; it blanked every name of the channel out of the text first
        std::scoped_lock lock(g_namesMx);
        std::string text = a_lowerText;
        if (const auto it = g_longerNames.find(key); it != g_longerNames.end()) {
            for (const auto& longer : it->second) BlankWord(text, longer);   // "fathis indaryn" before "indaryn"
        }
        if (HasWord(text, key)) return true;
        if (!HasWord(text, first)) return false;
        if (first == key || first.size() <= 3) return false;
        if (const auto it = g_firstNames.find(first); it != g_firstNames.end() && it->second > 1) return false;   // shared
        for (const auto& n : g_knownNames) BlankWord(text, n);   // the full names out, theirs included (it was not there)
        return HasWord(text, first);
    }

    void RebuildRoster()
    {
        const auto removed = NameSet("wcRemoved");
        const auto added = Config::Get("wcAdded");
        const auto workers = Economy::Retainers();
        const bool courts = Flag("wcCourts"), factions = Flag("wcFactions"), legends = Flag("wcLegends"),
                   modDragons = Flag("wcModDragons"), divines = Flag("wcDivines"), followers = Flag("wcFollowers"),
                   met = Flag("wcMet"), notables = Flag("wcNotables"), questGivers = Flag("wcQuestGivers");
        const auto localsValue = Config::Get("wcLocals");
        const int locals = localsValue.is_number() ? localsValue.get<int>() : 1;   // 0 none, 1 the player's hold, 2 everywhere
        const RE::FormID hold = PlayerHold();
        std::vector<Member> out;
        std::set<std::string> seen;
        bool changed = false;
        {
        std::scoped_lock lock(g_lock);
        // With NSFW on (adult talk), children are not in the channel at all (a child race, or Babette, who has one).
        const bool adultsOnly = Flag("wcNsfw");
        const auto child = [&](const Member& m) {
            RE::FormID base = m.base;
            if (!base) {
                if (const auto it = g_uniqueByName.find(Util::Lower(m.name)); it != g_uniqueByName.end()) base = it->second;
            }
            auto* npc = base ? RE::TESForm::LookupByID<RE::TESNPC>(base) : nullptr;
            return (npc && npc->race && npc->race->IsChildRace()) || Util::Lower(m.name) == "babette";
        };
        const auto take = [&](const Member& m) {
            const auto key = Util::Lower(m.name);
            if (m.name.empty() || seen.contains(key) || removed.contains(key) || g_dead.contains(key)) return;
            if (adultsOnly && child(m)) return;
            seen.insert(key);
            out.push_back(m);
        };
        if (followers) {
            for (const auto& m : g_followers) take(m);
        }
        if (added.is_array()) {
            for (const auto& a : added) {
                if (!a.is_string()) continue;
                Member m{ a.get<std::string>(), "", "added" };
                if (const auto it = g_uniqueByName.find(Util::Lower(m.name)); it != g_uniqueByName.end()) m.base = it->second;
                take(m);
            }
        }
        for (const auto& [name, role] : workers) {   // 2.3.0: those who work for you (SeverActions Enterprises)
            Member m{ name, role, "worker" };
            if (const auto it = g_uniqueByName.find(Util::Lower(name)); it != g_uniqueByName.end()) m.base = it->second;
            take(m);
        }
        for (const auto& m : g_seeded) {
            if (m.modDragon && !modDragons) continue;
            if ((m.group == "court" && courts) || (m.group == "faction" && factions) || (m.group == "legend" && legends) ||
                (m.group == "divine" && divines) || (m.group == "notable" && notables)) {
                take(m);
            }
        }
        if (met) {
            for (const auto& m : g_met) if (!IsJunkNpcName(m.name)) take(m);
        }
        if (questGivers) {
            for (const auto& m : g_questGivers) if (!IsJunkNpcName(m.name)) take(m);
        }
        if (locals) {   // merchants, trainers and services: of the player's hold, or of all Skyrim
            static const std::unordered_set<std::string> kJobNames = { "barkeep", "bartender", "innkeeper", "merchant", "shopkeeper",
                "trader", "vendor", "blacksmith", "guard", "priest", "farmer", "miner", "servant", "beggar", "hunter", "courier", "cook" };
            for (const auto& [base, info] : g_vendorInfo) {
                if (locals == 1 && (!hold || info.hold != hold)) continue;
                if (IsJunkNpcName(info.name) || kJobNames.contains(Util::Lower(info.name))) continue;   // a "Barkeep" or "???" from a mod is no one to chat as
                take(Member{ info.name, info.role, "local", base });
            }
        }
        g_roster = std::move(out);
        g_rosterAt.clear();
        for (std::size_t i = 0; i < g_roster.size(); ++i) g_rosterAt.emplace(Util::Lower(g_roster[i].name), i);
        SetKnownNames();
        std::string sig;
        for (const auto& m : g_roster) sig += m.name + "\x1f" + m.role + "\x1e";
        sig += "\x1d";
        for (const auto& r : removed) sig += r + "\x1e";
        sig += "\x1d";
        for (const auto& d : g_dead) sig += d + "\x1e";
        changed = sig != g_rosterSig;
        g_rosterSig = std::move(sig);
        }
        if (changed) PushPageNow();
    }

    // Game thread: who travels with the player (followers) and the named people close by. A follower keeps the role
    // they are known by (Lydia: "housecarl of Whiterun") after "travels with <player>".
    void RefreshFollowers()
    {
        std::vector<Member> found;
        std::vector<std::pair<float, std::string>> closeBy;   // ("near" is a Windows macro)
        std::unordered_map<std::string, RE::FormID> refOf;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (auto* lists = RE::ProcessLists::GetSingleton(); lists && player) {
            const auto here = player->GetPosition();
            for (auto& handle : lists->highActorHandles) {
                auto actor = handle.get();
                if (Util::Gone(actor.get()) || actor.get() == player || actor->IsDead()) continue;
                const char* raw = actor->GetName();
                if (!raw || !*raw) continue;
                const auto name = Util::GameText(raw);
                auto* base = actor->GetActorBase();
                if (actor->IsPlayerTeammate()) {
                    found.push_back({ name, "travels with " + Util::PlayerName() + " as a follower", "follower", base ? base->GetFormID() : 0, actor->GetFormID() });
                    continue;
                }
                const float d = here.GetDistance(actor->GetPosition());
                if (d < 2500.0f && base && base->IsUnique()) {
                    closeBy.emplace_back(d, name);
                    refOf.emplace(name, actor->GetFormID());
                }
            }
        }
        std::sort(closeBy.begin(), closeBy.end());
        std::vector<std::string> nearby;
        for (const auto& [d, n] : closeBy) {
            if (nearby.size() >= 8) break;
            if (std::find(nearby.begin(), nearby.end(), n) == nearby.end()) nearby.push_back(n);
        }
        std::scoped_lock lock(g_lock);
        for (auto& f : found) {
            const auto key = Util::Lower(f.name);
            for (const auto& s : g_seeded) {
                if (Util::Lower(s.name) == key && !s.role.empty()) { f.role += "; " + s.role; break; }
            }
        }
        g_followers = std::move(found);
        g_nearbyRefs.clear();
        for (const auto& n : nearby) g_nearbyRefs.emplace_back(n, refOf[n]);
        {
            std::scoped_lock names(g_refNamesMx);
            g_refNames.clear();
            for (const auto& f : g_followers) if (f.ref) g_refNames[f.ref] = f.name;
            for (const auto& [n, ref] : g_nearbyRefs) if (ref) g_refNames[ref] = n;
        }
        g_nearby = std::move(nearby);
    }

    std::string GroupOf(const std::string& a_name)
    {
        const auto key = Util::Lower(a_name);
        std::scoped_lock lock(g_lock);
        const auto it = g_rosterAt.find(key);
        return it != g_rosterAt.end() ? g_roster[it->second].group : std::string{};
    }

    // ---- posting ------------------------------------------------------------------------------------------------
    std::uint32_t g_nextPostId = 1;   // World posts' numbers, kept with the save
    // What each NPC wrote in World themselves, their last 50 posts (1.13.0): kept in the save, beyond the 80 lines of the
    // log, and given back to them in a talk (RecallText), so whoever posted a request knows it when asked about it.
    struct Archived
    {
        int day = 0;   // days passed
        std::string type, text;
        double at = -1;             // 2.6.5: with the hour
        std::uint64_t post = 0;     // 2.6.5: RecallCore::KeyOf
    };
    std::unordered_map<std::string, std::deque<Archived>> g_own;   // lower-case name -> their posts, oldest first
    int GameDay();
    double GameTime()   // days since the game began, the hour in the fraction
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : -1.0;
    }
    std::uint64_t PostKey(const Line& a_l)   // as its event tells it (PostNow)
    {
        const auto& words = a_l.text.empty() ? a_l.cap : a_l.text;
        return words.empty() ? 0 : RecallCore::KeyOf(a_l.player ? Util::PlayerName() : a_l.who, words);
    }
    // 2.3.0: up to 250 of each one's own posts are kept with the save (100 before), and as many lines of World and of Trade
    // as the box keeps (historyLines, 250 at least; 120 before), so an NPC can be reminded of up to 250 of each in a talk
    // (wcRecallOwn, wcRecallChannel) and your feed comes back as long as it was.
    constexpr std::size_t kOwnKept = 250;
    void TrimLog()   // g_lock held: World and Trade each keep their own (one channel: twice as many together)
    {
        const auto keep = static_cast<std::size_t>(std::max(250, Config::HistoryLines()));
        const auto split = Config::Get("wcTradeChannel");
        std::size_t trade = 0;
        for (const auto& l : g_log) trade += l.type == "trade";
        std::size_t talk = g_log.size() - trade;
        if (split.is_boolean() && !split.get<bool>()) {
            while (g_log.size() > keep * 2) g_log.pop_front();
            return;
        }
        for (auto it = g_log.begin(); (trade > keep || talk > keep) && it != g_log.end();) {
            auto& n = it->type == "trade" ? trade : talk;
            if (n > keep) --n, it = g_log.erase(it);
            else ++it;
        }
    }
    void Archive(const Line& a_line)   // g_lock held
    {
        if (a_line.who.empty() || a_line.player || !a_line.with.empty()) return;
        auto text = Readable(a_line);
        if (text.size() > 260) text = text.substr(0, 260) + "...";
        auto& own = g_own[Util::Lower(a_line.who)];
        own.push_back({ GameDay(), a_line.type.empty() ? std::string("chat") : a_line.type, std::move(text), a_line.at, PostKey(a_line) });
        while (own.size() > kOwnKept) own.pop_front();
    }

    const Member* MemberOf(const std::string& a_name);   // g_lock held

    // 2.1.4 (Who knows whom): a reply to someone, or their name in a post, puts the two in touch in World chat (the gods
    // and the Network's own lines aside). g_lock held.
    void NoteTouch(const Line& a_line)
    {
        if (a_line.player || a_line.who.empty() || a_line.type == "news" || a_line.type == "system" || a_line.type == "hardcore") return;
        if (const auto* w = MemberOf(a_line.who); w && w->group == "divine") return;
        const auto writer = Util::Lower(a_line.who);
        if (!a_line.reWho.empty() && Util::Lower(a_line.reWho) != writer) Familiarity::NoteOnline(a_line.who, a_line.reWho, "a reply");
        const auto low = Util::Lower(a_line.text + " " + a_line.cap);
        int named = 0;
        for (const auto& m : g_roster) {
            if (named >= 4) break;
            if (m.group == "divine" || Util::Lower(m.name) == writer || Util::Lower(m.name) == Util::Lower(a_line.reWho)) continue;
            if (Names(low, m.name)) Familiarity::NoteOnline(a_line.who, m.name, "named in a post"), ++named;
        }
    }

    void Remember(const Line& a_line)
    {
        if (Flag("wcFamiliarity")) NoteTouch(a_line);
        if ((!a_line.who.empty() || a_line.player) && a_line.with.empty()) Shop::OnPost(a_line.player ? std::string{} : a_line.who);   // Flare points
        g_log.push_back(a_line);
        TrimLog();
        g_burst.push_back(a_line);
        g_burstLast = Clock::now();
        Archive(a_line);
    }

    // The page's target for a World line: the chat type, then ":you" (the player's), ":divine" (a Prince or a Divine) or
    // ":ad" (an ad or request from the ads timer); "|id=" the post's number (for reactions), "|pic=" its picture and
    // "|cap=" the picture's caption ('%' and '|' written %25 and %7C), the message's text going beside the picture.
    std::string WorldTarget(const Line& a_line)
    {
        auto desc = a_line.pic.empty() ? std::string{} : PictureText(a_line.pic);   // shown when the pointer rests on it
        if (desc.size() > 400) desc = desc.substr(0, 400) + "...";
        std::string re;
        if (a_line.re) {
            auto text = a_line.reText;
            if (text.size() > 200) text = text.substr(0, 200) + "...";
            auto words = a_line.reWords;
            if (words.size() > 360) words = words.substr(0, 360) + "...";
            re = "|re=" + std::to_string(a_line.re) + "|rew=" + EncTarget(a_line.reWho) + "|ret=" + EncTarget(text) + "|rep=" + a_line.rePic +
                 "|rwd=" + EncTarget(words);   // 2.0.4: the post's own words, for the quote above the reply
        }
        // More pictures in the post (1.15.0): "|more=" their files (a-z, 0-9, '_' and '.': no ',' in them), "|mpd=" what
        // each shows, split by U+001E.
        std::string more;
        if (!a_line.more.empty()) {
            std::string files, descs;
            for (std::size_t i = 0; i < a_line.more.size(); ++i) {
                auto d = PictureText(a_line.more[i]);
                if (d.size() > 300) d = d.substr(0, 300) + "...";
                files += (i ? "," : "") + a_line.more[i];
                descs += (i ? "\x1E" : "") + d;
            }
            more = "|more=" + files + "|mpd=" + EncTarget(descs);
        }
        return (a_line.type.empty() ? std::string("chat") : a_line.type) +
               (a_line.player ? ":you" : a_line.group == "divine" ? ":divine" : a_line.group == "ad" ? ":ad" : "") +
               (a_line.id ? "|id=" + std::to_string(a_line.id) : std::string{}) + (a_line.edited ? "|ed=1" : "") +
               (a_line.deal ? "|deal=" + std::to_string(a_line.deal) : std::string{}) + (a_line.lex.empty() ? std::string{} : "|lex=" + EncTarget(a_line.lex)) +
               (a_line.pic.empty() ? std::string{} : "|pic=" + a_line.pic + "|cap=" + EncTarget(a_line.cap) + "|pd=" + EncTarget(desc)) + more + re;   // "|cap=" even when empty
    }

    // The page's target for a whisper: "to" (yours), "from" (to you), or "npc:<name>" for one NPC whispering to
    // another (type "npc", shown faded, only with wcNpcWhispersBetween).
    std::string WhisperTarget(const Line& a_line)
    {
        const auto deal = (a_line.deal ? "|deal=" + std::to_string(a_line.deal) : std::string{}) + (a_line.lex.empty() ? std::string{} : "|lex=" + EncTarget(a_line.lex));
        if (a_line.type == "npc") return (a_line.group == "asked" ? "npcs:" : "npc:") + a_line.with + deal;   // "npcs": asked for, always shown
        return std::string(a_line.player ? "to" : "from") + (a_line.group == "divine" ? ":divine" : "") + deal;
    }

    // The name a whisper line shows: the other person's for yours and those to you, the writer's between NPCs.
    const std::string& WhisperSpeaker(const Line& a_line) { return a_line.type == "npc" ? a_line.who : a_line.with; }

    Line* LineById(std::uint32_t a_id);   // g_lock held

    // g_lock held: a comment's context from the post it answers (still in the log), or none.
    void FillComment(Line& a_line)
    {
        if (!a_line.re || !a_line.reWho.empty() || !a_line.reText.empty()) return;
        const auto* target = LineById(a_line.re);
        if (!target || target->id == a_line.id) {
            a_line.re = 0;
            return;
        }
        a_line.reWho = target->player ? Util::PlayerName() : target->who;
        a_line.rePic = target->pic;
        a_line.reWords = !target->text.empty() ? target->text : target->cap;
        if (!target->more.empty()) a_line.reWords += std::string(a_line.reWords.empty() ? "" : " ") + "(+" + std::to_string(target->more.size()) + " more)";
        if (!target->pic.empty()) {
            a_line.reText = PictureText(target->pic);
            if (!target->more.empty()) a_line.reText += " (and " + std::to_string(target->more.size()) + " more picture" + (target->more.size() > 1 ? "s" : "") + ")";
            if (!target->cap.empty()) a_line.reText += (a_line.reText.empty() ? "" : ", ") + std::string("captioned \"") + target->cap + "\"";
        } else {
            a_line.reText = target->text;
        }
    }

    // 2.3.0: a post as the ledger counts it (and news, for whom it is about). g_lock held.
    std::string StripEmojis(std::string a_text);
    bool GodSpoke(const Line& a_line)
    {
        const auto* m = a_line.who.empty() ? nullptr : MemberOf(a_line.who);
        return a_line.group == "divine" || (m && m->group == "divine");
    }
    void TellLedger(const Line& a_line)
    {
        const auto me = Util::PlayerName();
        if (a_line.type == "news") {
            for (const auto& s : a_line.subjects) Ledger::Count(s, "news"), Ledger::CountIn(s, "news_day");
            return;
        }
        if (a_line.type == "system" || a_line.type == "hardcore" || (a_line.who.empty() && !a_line.player)) return;
        Ledger::Post p;
        p.text = a_line.text + (a_line.cap.empty() ? "" : " " + a_line.cap);
        p.reply = a_line.re != 0;
        const auto writer = a_line.player ? me : a_line.who;
        p.self = p.reply && Util::Lower(a_line.reWho) == Util::Lower(writer);
        p.emojiOnly = !a_line.text.empty() && Util::Trim(StripEmojis(a_line.text)).empty();
        p.wanted = !Requests::Wanted(a_line.text).empty();
        std::vector<std::string> pics = a_line.more;
        if (!a_line.pic.empty()) pics.push_back(a_line.pic);
        for (const auto& f : pics) {
            // 2.6.4: yours are player_snap_..., whatever they are: each counted as a meme, never as a selfie or a photo
            const auto kind = Snap::KindOf(f);
            if (a_line.player && kind.empty() && Eyes::Has(f)) continue;   // 2.6.6: another's, passed on
            if (f.starts_with("selfie") || f.starts_with("me_") || kind == "selfie") ++p.selfies;
            else if (kind == "photo") ++p.photos;
            else if (!kind.empty()) continue;   // a short's still, 2.6.6: or a picture from your PC
            else if (f.starts_with("photo") || f.starts_with("eye") || f.starts_with("snap")) ++p.photos;
            else if (!f.starts_with("short")) p.meme = true;
        }
        for (std::size_t at = 0; (at = a_line.text.find(":crab", at)) != std::string::npos;) {
            const auto end = a_line.text.find(':', at + 1);
            if (end == std::string::npos) break;
            if (end - at < 14) p.crabs.push_back(a_line.text.substr(at + 1, end - at - 1)), ++p.crabEmojis;
            at = end + 1;
        }
        // 2.9.4 / 2.9.8: Split mudcrab emojis vs mudcrab photos (dead or alive) cleanly
        for (std::size_t at = 0; (at = a_line.text.find(":mudcrab:", at)) != std::string::npos; at += 9) p.crabs.push_back("mudcrab"), ++p.crabEmojis;
        for (std::size_t at = 0; (at = a_line.text.find("\xF0\x9F\xA6\x80", at)) != std::string::npos; at += 4) p.crabs.push_back("crab_emoji"), ++p.crabEmojis;
        const auto txtLow = Util::Lower(p.text);
        if (txtLow.find("skyrim.net/") != std::string::npos) p.linkShare = true;
        if (!pics.empty()) {
            const auto hasAny = [](const std::string& s, std::initializer_list<const char*> ws) {
                for (const char* w : ws) if (s.find(w) != std::string::npos) return true;
                return false;
            };
            const auto hasCrabWord = [&](const std::string& a_s) {
                return hasAny(a_s, { "mudcrab", "mudrab", "crab" });
            };
            const bool textMentionsCrab = hasCrabWord(txtLow);
            for (const auto& f : pics) {
                const auto descLow = Util::Lower(PictureText(f));
                const auto allLow = descLow + " " + txtLow;
                if (hasCrabWord(descLow) || textMentionsCrab) {
                    p.crabs.push_back("photo_mudcrab");
                    ++p.crabPhotos;
                }
                // 2.9.8: Celebrity Meme (meme/photo with Jarl, guild leader, or legend where both poster & VIP are visible)
                const bool hasVip = hasAny(allLow, { "jarl", "balgruuf", "ulfric", "elisif", "tullius", "maven", "brynjolf", "astrid", "kodlak", "savos", "tolfdir", "vignar", "idgrod", "siddgeir", "laila", "skald", "korir", "igmund", "paarthurnax", "serana", "arch-mage", "harbinger", "guild master", "general tullius", "high king", "emperor" });
                const bool bothVisible = p.selfies > 0 || hasAny(descLow, { "beside", "together", "with ", "two ", "both ", "standing next to", "posing with", "selfie" }) || (p.meme && hasVip);
                if (hasVip && bothVisible && (p.meme || !a_line.cap.empty() || hasAny(txtLow, { "meme", "jarl", "celebrity", "famous" }))) {
                    p.memeVip = true;
                }
                // 2.9.8: Workout / Training Results Photo (bare torso / abs / legs / glutes / training physique shot)
                if (hasAny(allLow, { "abs", "abdominals", "midriff", "glutes", "butt", "legs", "thighs", "physique", "workout", "training", "gains", "flexing", "bare chest", "bare torso", "topless", "shirtless", "underwear", "bikini", "armor off", "cuirass off" })) {
                    p.fitnessShot = true;
                }
                // 2.9.8: Craft, Cook, Distill/Brew Showcase (forged/cooked/brewed/Phantasm item picture)
                if (f.starts_with("item_") || hasAny(allLow, { "forged", "smithed", "smithing", "anvil", "grindstone", "cooked", "baked", "roasted", "stew", "soup", "meal", "sweetroll", "pie", "brewed", "distilled", "potion", "elixir", "poison", "mead", "ale", "wine", "alchemy", "enchanted", "freshly made", "fresh from the" })) {
                    p.craftShowcase = true;
                }
                // 2.9.8: Squad / Group Shot (2+ people in frame)
                if (hasAny(descLow, { "group", "crowd", "two people", "three people", "several people", "friends", "party", "together", "beside ", "next to ", "standing with", "posing with" })) {
                    p.groupPhoto = true;
                }
                // 2.9.8: Skywatcher (aurora, moons, sunrise, sunset)
                if (hasAny(allLow, { "aurora", "northern lights", "masser", "secunda", "twin moons", "moonlight", "full moon", "sunrise", "sunset", "dawn", "dusk", "starry sky", "night sky" })) {
                    p.skyShot = true;
                }
            }
        }
        Ledger::Posted(a_line.player ? std::string{} : a_line.who, p);
        // 2.6.4: you, answering somebody who asks for something (people's own answers count with the deal)
        if (a_line.player && p.reply && !p.self) if (const auto* asked = LineById(a_line.re); asked && !Requests::Wanted(asked->text).empty()) Ledger::Count({}, "answers");
        if (GodSpoke(a_line)) {   // a god spoke of a mortal
            const auto low = Util::Lower(a_line.text);
            if (Names(low, me)) Ledger::Count({}, "god_said");
            int named = 0;
            for (const auto& m : g_roster) {
                if (named < 3 && m.group != "divine" && Names(low, m.name)) Ledger::Count(m.name, "god_said"), ++named;
            }
        }
        if (p.reply && !p.self && !a_line.reWho.empty()) Ledger::Took(Util::Lower(a_line.reWho) == Util::Lower(me) ? std::string{} : a_line.reWho, 1, 0, "an answer to a post");
    }

    // 2.3.0: somebody told World where a person is who keeps that back: it costs renown, whoever it was about hides and holds
    // it against them, and the next god to speak has something to say about it.
    void GiveRenown(const std::string& a_name, int a_points);
    void Doxxed(const Line& a_line, const std::string& a_whom, bool a_plain)
    {
        const auto by = a_line.player ? Util::PlayerName() : a_line.who;
        if (!a_plain) {   // 2.7.2: it can be read either way: one of the day's moderators reads it, and it costs nothing so far
            logger::info("World chat: {} may have told everyone where {} is", by, a_whom);
            Moderators::GaveAway(a_line.player ? std::string{} : a_line.who, a_whom, Whereabouts::ShareOf(a_whom), a_line.text, false, a_line.id);
            return;
        }
        const bool you = Util::Lower(a_whom) == Util::Lower(Util::PlayerName());
        Moderators::GaveAway(a_line.player ? std::string{} : a_line.who, a_whom, Whereabouts::ShareOf(a_whom), a_line.text, true, a_line.id);   // 2.4.0
        logger::info("World chat: {} told everyone where {} is, who shows it to {}", by, a_whom, Whereabouts::ShareOf(a_whom) == "friends" ? "friends only" : "nobody");
        Whereabouts::Hide(a_whom, 10);
        Deals::Wronged(a_whom, by, "told all of World where they were hiding their head");
        Activity::Note(by, "told World where " + a_whom + " is, who keeps it back");
        if (you) Notices::Add("post", by, "told everyone in World where you are", a_line.id);
        std::scoped_lock lock(g_lock);
        const auto* m = a_line.player ? nullptr : MemberOf(a_line.who);
        if (m && m->group == "divine") return;   // who would tell them off?
        GiveRenown(a_line.player ? std::string{} : a_line.who, -12);
    }

    // 2.4.0: a post on its way out. Whoever is silenced posts nothing; what is written is read by the moderators as it was
    // meant; then the curse on its writer does its work: held back for a time, or other words. False: not now.
    struct Held { double day = 0; Clock::time_point at{}; Line line; };
    std::vector<Held> g_heldPosts;   // g_lock: by the game's day (day > 0) or soon (at)
    void SayLater(const std::string& a_who, const std::string& a_text, float a_seconds, const std::string& a_group = {});
    // Everyone called in it (@ and a name of the channel, anywhere), the longest name that fits. g_lock held.
    std::vector<std::string> CalledIn(const std::string& a_text)
    {
        std::vector<std::string> out;
        const auto low = Util::Lower(a_text);
        for (auto at = low.find('@'); at != std::string::npos; at = low.find('@', at + 1)) {
            if (at && MarkCore::Wordy(low[at - 1])) continue;
            const std::string_view rest = std::string_view(low).substr(at + 1);
            std::string best;
            const auto look = [&](const std::string& a_name) {
                const auto n = Util::Lower(a_name);
                if (n.empty() || n.size() <= best.size() || !rest.starts_with(n) || (rest.size() > n.size() && std::isalnum(static_cast<unsigned char>(rest[n.size()])))) return;
                best = a_name;
            };
            for (const auto& m : g_roster) look(m.name);
            look(Util::PlayerName());
            if (!best.empty() && std::find(out.begin(), out.end(), best) == out.end()) out.push_back(best);
        }
        return out;
    }
    // 2.6.6: whoever is called or answered gets it on their device.
    void TellCalled(const Line& a_line)
    {
        if (!a_line.with.empty() || (!a_line.player && a_line.who.empty())) return;
        const auto writer = a_line.player ? Util::PlayerName() : a_line.who;
        std::vector<std::string> called;
        {
            std::scoped_lock lock(g_lock);
            called = CalledIn(a_line.text);
        }
        auto sounds = called;   // among themselves only a call rings, not every answer
        if (a_line.re && !a_line.reWho.empty() && std::find(called.begin(), called.end(), a_line.reWho) == called.end()) called.push_back(a_line.reWho);
        std::erase_if(called, [&](const std::string& n) { return Util::Lower(n) == Util::Lower(writer) || Util::Lower(n) == Util::Lower(Util::PlayerName()); });
        const auto text = a_line.text.empty() ? std::string("posted a picture") : Emojis::InWords(MarkCore::Strip(a_line.text));
        for (const auto& name : called) LiveScreens::Notify(name, writer, text, "World");
        Slate::Pinged(a_line.player ? called : sounds);
    }

    bool Ready(Line& a_line, bool a_changed = false)   // a_changed: an edit (2.6.6), which is not one more message to the gods on duty
    {
        a_line.ready = true;
        if (a_line.group == "divine" && a_line.re && Moderators::LooksAgain(a_line.who)) {   // 2.7.2: they answer once they have looked at it again
            logger::debug("World chat: {}'s answer is left out: a verdict of theirs is looked at again first", a_line.who);
            return false;
        }
        const auto name = a_line.player ? std::string{} : a_line.who;
        if ((!a_line.player && a_line.who.empty()) || a_line.type == "news" || a_line.type == "system" || a_line.type == "hardcore" || a_line.group == "divine") return true;
        if (Moderators::Silenced(name)) {
            if (a_line.player) Chat::System("You are silenced in World: nobody hears you until it is over.");
            else logger::debug("World chat: {} is silenced: not posted", name);
            return false;
        }
        // 2.9.0: enforce channel & media posting restrictions from expanded moderation actions
        if (a_line.type == "trade" || a_line.type == "lfm" || a_line.type == "guild") {
            if (const auto why = Moderators::Restricted(name, a_line.type); !why.empty()) {
                if (a_line.player) Chat::System(why);
                else logger::debug("World chat: {} restricted from {}: not posted", name, a_line.type);
                return false;
            }
        }
        if (!a_line.pic.empty()) {
            if (const auto why = Moderators::Restricted(name, "media"); !why.empty()) {
                if (a_line.player) Chat::System(why);
                else logger::debug("World chat: {} restricted from posting pictures: not posted", name);
                return false;
            }
        }
        std::string to;
        if (a_line.re) {
            std::scoped_lock lock(g_lock);
            FillComment(a_line);
            to = a_line.reWho;
        } else if (a_line.text.find('@') != std::string::npos) {   // 2.6.6: wherever it stands
            std::scoped_lock lock(g_lock);
            if (const auto called = CalledIn(a_line.text); !called.empty()) to = called.front();
        }
        // 2.6.6: a post passed on has to be one that is there: nobody is quoted with words they never wrote
        if (!a_line.player) {
            if (const auto f = MarkCore::Forwarded(a_line.text)) {
                const auto say = Util::Lower(Util::Utf8Prefix(MarkCore::Strip(f->text), 24));
                std::scoped_lock lock(g_lock);
                const bool real = std::any_of(g_log.begin(), g_log.end(), [&](const Line& l) {
                    return Util::Lower(l.player ? Util::PlayerName() : l.who) == Util::Lower(f->who) && !say.empty() && Util::Lower(MarkCore::Strip(l.text)).find(say) != std::string::npos;
                });
                if (!real) {
                    logger::debug("World chat: {} passes on words {} never wrote: left out", a_line.who, f->who);
                    a_line.text = f->before;
                    if (a_line.text.empty() && a_line.pic.empty()) return false;
                }
            }
        }
        if (!a_changed) Moderators::Read(name, a_line.text, to, a_line.type, a_line.re != 0, a_line.id);
        if (!Curses::On()) return true;
        const auto id = Curses::Id(name);
        if (const auto mercy = id.empty() ? std::string{} : Curses::Sorry(name, a_line.text); !mercy.empty()) {   // an apology
            const auto god = Util::JStr(Curses::Mark(name), "god", Moderators::Duty().first);
            Moderators::Pardoned(name, god, mercy == "over");
            const auto who = a_line.player ? Util::PlayerName() : a_line.who;
            SayLater(god, mercy == "over" ? "I heard that, " + who + ". It will do. The curse is lifted." : "I heard that, " + who + ". Half of it is forgiven. The other half you may keep a while.", Rand(9.0f, 20.0f), "divine");
            if (mercy == "over") return true;
        }
        if (const auto wait = a_line.deal ? 0.0 : Curses::HoldFor(name); wait > 0) {
            if (a_line.player) Chat::System(id == "late" ? "Akatosh lets your post through in an hour." : "Azura keeps your post until the sun has moved.");
            std::scoped_lock lock(g_lock);
            if (g_heldPosts.size() < 60) g_heldPosts.push_back({ static_cast<double>(RE::Calendar::GetSingleton() ? RE::Calendar::GetSingleton()->GetDaysPassed() : 0.0f) + wait, {}, a_line });
            return false;
        }
        const auto said = Curses::Speak(name, a_line.text, a_line.re != 0);
        if (said != a_line.text) a_line.lex.clear();
        if (id == "swear-jar" && a_line.player && said.size() > a_line.text.size()) {   // the jar is real
            const int n = std::max(1, std::atoi(said.substr(said.rfind('[') + 1).c_str()));
            Util::RunOnGameThread([n]() {
                auto* player = RE::PlayerCharacter::GetSingleton();
                auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
                if (const int have = player ? player->GetGoldAmount() : 0; coin && have > 0) player->RemoveItem(coin, std::min(n, have), RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            });
        }
        a_line.text = said;
        return true;
    }
    void PostNow(const Line& a_line);
    // 2.7.0: a post is news to whoever it answers, calls or speaks of (Minds: it may be a reason to whisper, to befriend or to
    // block somebody); and to those close to you when it is about you. g_lock held.
    void TellMinds(const Line& a_line)
    {
        if (a_line.type == "system" || a_line.type == "news" || a_line.type == "hardcore" || (!a_line.player && a_line.who.empty()) || !a_line.with.empty()) return;
        const auto me = Util::PlayerName();
        const auto who = a_line.player ? me : a_line.who;
        const auto low = Util::Lower(a_line.text + " " + a_line.cap), re = Util::Lower(a_line.reWho);
        const auto said = Util::Utf8Prefix(Emojis::InWords(MarkCore::Strip(a_line.text.empty() ? a_line.cap : a_line.text)), 150);
        if (said.empty()) return;
        if (!a_line.player && a_line.group != "divine") Minds::Stir(a_line.who, 0.7);
        int told = 0;
        for (const auto& m : g_roster) {
            if (m.group == "divine" || Util::Lower(m.name) == Util::Lower(who) || told >= 6) continue;
            const bool answers = !re.empty() && re == Util::Lower(m.name);
            if (!answers && !Names(low, m.name)) continue;
            ++told;
            Minds::Note(m.name, who + (answers ? " answered their post in World chat: \"" : " wrote about them in World chat: \"") + said + "\"", a_line.player ? 3.0 : 1.5);
        }
        if (!a_line.player && a_line.group != "divine" && (re == Util::Lower(me) || Names(low, me))) {
            told = 0;
            const auto close = [&](const std::string& a_name) {
                if (told >= 3 || Util::Lower(a_name) == Util::Lower(who)) return;
                ++told;
                Minds::Note(a_name, who + " wrote about " + me + " in World chat: \"" + said + "\"", 1.0);
            };
            for (const auto& f : g_followers) close(f.name);
            if (Friends::On()) for (const auto& f : Friends::Of({})) close(f);
        }
    }
    void Post(const Line& a_line)
    {
        Line line = a_line;
        const auto name = line.player ? std::string{} : line.who;
        const auto id = (line.player || !line.who.empty()) && line.group != "divine" ? Curses::Id(name) : std::string{};
        if (!line.with.empty()) {   // a whisper
            if (id == "wrong-recipient" && line.type == "npc" && line.group != "asked") {
                std::scoped_lock lock(g_lock);
                if (g_roster.size() > 3) {
                    for (int i = 0; i < 12; ++i) {
                        const auto& m = g_roster[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(g_roster.size()) - 0.01f))];
                        if (m.group == "divine" || Util::Lower(m.name) == Util::Lower(line.who) || Util::Lower(m.name) == Util::Lower(line.with)) continue;
                        line.with = m.name;
                        break;
                    }
                }
            }
            PostNow(line);
            if (id == "open-conspiracy" && !line.text.empty()) {
                Line open{ line.player ? Util::PlayerName() : line.who, "SECRET, to " + (line.type == "npc" || line.player ? line.with : Util::PlayerName()) + " only: " + line.text, line.player, "", "", "chat" };
                open.ready = true;
                PostNow(open);
            }
            return;
        }
        if (!line.ready && !Ready(line)) return;
        PostNow(line);
        if (id.empty() && !Curses::On()) return;
        if ((!line.player && line.who.empty()) || line.type == "news" || line.type == "system" || line.type == "hardcore" || line.group == "divine") return;
        const auto [who, text] = Curses::Posted(name, line.text, line.reWho);
        if (!who.empty()) SayLater(who, text, Rand(4.0f, 11.0f));
        CurseShow::OnPost(name, line.text);
    }
    // 2.8.9 (Item 46): When someone posts or uploads a naked picture of another person, nude images are allowed ONLY if
    // consensual. The pictured NPC may decide in character whether to report it, or a moderator may proactively ask the
    // poster whether the subject consented.
    std::mutex g_nudeMx;
    std::deque<std::string> g_nudeChecked;

    void CheckNudePost(const std::string& a_poster, bool a_isPlayer, std::uint32_t a_postId, const std::string& a_file, const std::string& a_caption)
    {
        if (a_file.empty() || !Moderators::On() || !Flag("mdNudeConsent") || !Flag("wcNsfw")) return;
        auto info = Eyes::BareSubjects(a_file);
        if (info.subjects.empty() && a_isPlayer) info.subjects = Snap::BareSubjects(a_file);
        if (info.subjects.empty()) return;
        const auto posterName = a_isPlayer ? Util::PlayerName() : a_poster;
        if (posterName.empty()) return;
        std::string subject;
        for (const auto& s : info.subjects) {
            if (!s.empty() && Util::Lower(s) != Util::Lower(posterName)) { subject = s; break; }
        }
        if (subject.empty()) return;
        {
            std::scoped_lock lock(g_nudeMx);
            if (std::find(g_nudeChecked.begin(), g_nudeChecked.end(), a_file) != g_nudeChecked.end()) return;
            g_nudeChecked.push_back(a_file);
            while (g_nudeChecked.size() > 200) g_nudeChecked.pop_front();
        }
        const auto desc = PictureText(a_file);
        const bool subjectIsPlayer = Util::Lower(subject) == Util::Lower(Util::PlayerName());
        const bool fromScene = info.fromScene;
        std::string subjectRole, posterRole;
        {
            std::scoped_lock lock(g_lock);
            if (const auto* sm = MemberOf(subject)) subjectRole = sm->role;
            if (const auto* pm = MemberOf(posterName)) posterRole = pm->role;
        }
        Util::Spawn("WorldChat: nude consent check", [posterName, subject, subjectRole, posterRole, a_file, a_postId, a_caption, desc, subjectIsPlayer, fromScene]() {
            static thread_local std::mt19937 rng{ std::random_device{}() };
            const int waitMs = subjectIsPlayer ? std::uniform_int_distribution<int>(5000, 10000)(rng) : std::uniform_int_distribution<int>(8000, 18000)(rng);
            std::this_thread::sleep_for(std::chrono::milliseconds(waitMs));
            if (!Moderators::On() || !Flag("mdNudeConsent")) return;
            // If the pictured subject is the player, or ~35% of the time for NPCs, a moderator proactively asks about consent
            if (subjectIsPlayer || (rng() % 100) < 35) {
                Moderators::AskNudeConsent(posterName, subject, a_file, a_postId, a_caption);
                return;
            }
            const auto tie = Familiarity::Get(subject, posterName);
            const bool areFriends = Friends::Are(subject, posterName);
            const bool blocked = Friends::BlockedBetween(subject, posterName);
            std::string rel = blocked ? "blocked each other (hostile)"
                              : areFriends ? (tie.how.empty() ? "SkyBook friends" : "SkyBook friends (" + tie.how + ")")
                              : !tie.how.empty() ? tie.how
                              : tie.level >= Familiarity::kClose ? "close acquaintances"
                              : tie.level >= Familiarity::kInPerson ? "met in person"
                              : tie.level >= Familiarity::kOnline ? "know each other online"
                              : "strangers";
            auto applyDecision = [posterName, subject, a_file, a_postId, a_caption](bool a_report, const std::string& a_why) {
                if (!a_report) {
                    logger::info("NudeConsent: {} allowed naked picture {} posted by {} ({})", subject, a_file, posterName, a_why);
                    return;
                }
                const auto why = a_why.empty() ? (subject + " did not consent to a naked picture of them being posted.") : a_why;
                logger::info("NudeConsent: {} reported {} for non-consensual naked picture {} ({})", subject, posterName, a_file, why);
                Deals::Wronged(subject, posterName, "posted a naked picture of them without consent");
                Minds::Note(subject, posterName + " posted a naked picture of them without consent, and they reported it to the moderators.", 3.5);
                Moderators::ReportNude(posterName, subject, a_file, a_postId, a_caption, why);
            };
            const bool fallbackReport = blocked || (!fromScene && !areFriends && tie.level < Familiarity::kClose);
            if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) {
                applyDecision(fallbackReport, fallbackReport ? "Never gave permission for that picture to be shared." : "Allowed it.");
                return;
            }
            const json ctx = {
                { "subject", subject }, { "subject_role", subjectRole },
                { "poster", posterName }, { "poster_role", posterRole },
                { "relationship", rel }, { "from_scene", fromScene },
                { "caption", Util::Utf8Prefix(a_caption, 200) },
                { "description", Util::Utf8Prefix(desc, 260) }
            };
            const bool queued = PublicSendCustomPromptToLLM("oculory_nude_consent", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
                [applyDecision, fallbackReport](const char* a_resp, int a_ok) {
                    if (!a_ok || !a_resp || !*a_resp) {
                        applyDecision(fallbackReport, fallbackReport ? "Did not consent to that picture being posted." : "Allowed it.");
                        return;
                    }
                    bool report = fallbackReport;
                    std::string reason;
                    std::istringstream iss(a_resp);
                    std::string ln;
                    while (std::getline(iss, ln)) {
                        const auto t = Util::Trim(ln);
                        const auto low = Util::Lower(t);
                        if (low.starts_with("decision:")) {
                            const auto val = Util::Lower(Util::Trim(t.substr(9)));
                            if (val.find("report") != std::string::npos || val.find("deny") != std::string::npos || val.find("remove") != std::string::npos) report = true;
                            else if (val.find("allow") != std::string::npos || val.find("consent") != std::string::npos) report = false;
                        } else if (low.starts_with("reason:")) {
                            reason = Util::Utf8Prefix(Util::Trim(t.substr(7)), 180);
                        }
                    }
                    applyDecision(report, reason);
                });
            if (!queued) applyDecision(fallbackReport, fallbackReport ? "Did not consent to that picture being posted." : "Allowed it.");
        });
    }

    void PostNow(const Line& a_line)
    {
        if (!a_line.with.empty()) {
            // 2.0.4; 2.0.7: a whisper to you keeps the NPC's name in 'with' (the conversation it belongs to), so it read
            // "Serana: whispered to Serana"
            if (!a_line.player) Activity::Note(a_line.who, std::format("whispered to {}: \"{}\"", a_line.type != "npc" ? Util::PlayerName() + " (you)" : a_line.with, a_line.text));
            Chat::Add(Chat::kWhisper, WhisperSpeaker(a_line), a_line.text, WhisperTarget(a_line));
            if (a_line.player || !a_line.who.empty()) Ledger::Count(a_line.player ? std::string{} : a_line.who, "whispers");   // 2.3.0
            if (a_line.type == "npc" && Flag("wcFamiliarity")) Familiarity::NoteOnline(a_line.who, a_line.with, "a whisper");   // 2.1.4
            // 2.1.5: a whisper to an NPC comes in as a banner on a live screen of theirs (yours, and between NPCs)
            if (!a_line.player && a_line.type != "npc") Notices::Add("whisper", a_line.with, a_line.text), Notices::Ping("whisper", a_line.with, a_line.text, "whispers to you");   // 2.1.6, 2.6.6
            if (a_line.player) LiveScreens::Notify(a_line.with, Util::PlayerName(), a_line.text, "whisper");
            else if (a_line.type == "npc") LiveScreens::Notify(a_line.with, a_line.who, a_line.text, "whisper");
            if (a_line.type != "npc") {   // 2.1.4: SkyrimNet events: a whisper between you and someone, heard by the two
                const auto other = a_line.with.empty() ? a_line.who : a_line.with;
                const auto text = Util::Utf8Prefix(Emojis::InWords(a_line.text), 240);
                if (a_line.player) OcEvents::NoteNamed({}, "whisper", Util::PlayerName() + " whispered to " + other + " through World chat: \"" + text + "\"", other, RecallCore::KeyOf(Util::PlayerName(), a_line.text));
                else OcEvents::NoteNamed(other, "whisper", other + " whispered to " + Util::PlayerName() + " through World chat: \"" + text + "\"", {}, RecallCore::KeyOf(other, a_line.text));
            }
            std::scoped_lock lock(g_lock);
            g_whispers.push_back(a_line);
            if (!g_whispers.back().ms) g_whispers.back().ms = WallMs();
            if (g_whispers.back().at < 0) g_whispers.back().at = GameTime();
            while (g_whispers.size() > static_cast<std::size_t>(std::max(250, Config::HistoryLines()))) g_whispers.pop_front();   // 2.3.0 (60 before)
            if (!a_line.player && a_line.type != "npc") g_lastWhisperFrom = a_line.with;
            return;
        }
        Line line = a_line;
        if (!line.ms) line.ms = WallMs();
        if (line.at < 0) line.at = GameTime();   // 2.6.5
        {
            std::scoped_lock lock(g_lock);
            if (!line.id && line.type != "system" && line.type != "hardcore") line.id = g_nextPostId++;   // a post people can react to
            if (line.key && line.id) {   // 2.7.0: whoever answers it in the same talk needs its number
                if (g_threadIds.size() > 400) g_threadIds.clear();
                g_threadIds[line.key] = line.id;
            }
            if (line.id && line.tag.starts_with("lfm:")) {   // 2.8.4: bind posted message id to its grounded LFM task
                const auto lid = static_cast<std::uint32_t>(std::strtoul(line.tag.c_str() + 4, nullptr, 10));
                for (auto& t : g_lfmTasks) if (t.id == lid) { t.postId = line.id; break; }
            }
            FillComment(line);
        }
        if (!line.player && line.type != "system") {   // 2.0.4: the activity log (the Network's own news too)
            std::string pics;
            if (!line.pic.empty()) {
                pics = " [picture " + line.pic;
                for (const auto& m : line.more) pics += ", " + m;
                pics += "]";
            }
            Activity::Note(line.who, std::format("posted #{}{}: \"{}\"{}", line.id, line.type.empty() || line.type == "chat" ? std::string{} : " [" + line.type + "]", line.text, pics));
            // 2.1.3: their meme pictures in it are kept in pictures/posted, for the menu's library
            if (!line.who.empty() && line.id) {
                if (!line.pic.empty()) Pictures::NotePosted(line.who, line.pic, line.id, GameDay(), line.text, line.cap);
                for (const auto& m : line.more) Pictures::NotePosted(line.who, m, line.id, GameDay(), line.text, std::string{});
            }
        }
        if (line.type != "system" && line.type != "news" && line.type != "hardcore") TellCalled(line);   // 2.6.6
        if (!line.player && !line.who.empty() && line.type != "system") {   // 2.1.6: an answer to you, or your name called
            const auto me = Util::Lower(Util::PlayerName());
            if (Util::Lower(line.reWho) == me || (!me.empty() && Util::Lower(line.text).find("@" + me) != std::string::npos)) {
                Notices::Add("post", line.who, line.text.empty() ? std::string("posted a picture") : line.text, static_cast<std::uint32_t>(line.id));
                Notices::Ping("post", line.who, line.text.empty() ? std::string("posted a picture") : line.text, std::string("World [") + TypeTag(line.type) + "]");   // 2.6.6
            }
        }
        // A picture without words: the page reads kNoCaption as none (an empty line would be dropped as nothing).
        Chat::Add(Chat::kWorld, line.who, line.text.empty() && !line.pic.empty() ? std::string(kNoCaption) : line.text, WorldTarget(line));
        // 2.1.4: SkyrimNet events: a post by you or someone in the loaded world goes in the history of those near
        if (line.type != "system" && line.type != "news" && line.type != "hardcore" && (line.player || !line.who.empty())) {
            const auto who = line.player ? Util::PlayerName() : line.who;
            std::string what = who + (line.reWho.empty() ? " posted in World chat on their resonator: " : " answered " + line.reWho + "'s post in World chat: ");
            what += "[" + std::string(TypeTag(line.type)) + "] \"" + Util::Utf8Prefix(Emojis::InWords(MarkCore::Strip(line.text.empty() ? line.cap : line.text)), 240) + "\"";
            if (!line.pic.empty()) what += line.more.empty() ? ", with a picture" : ", with " + std::to_string(line.more.size() + 1) + " pictures";
            if (const auto seen = !line.pic.empty() ? PictureText(line.pic) : std::string{}; !seen.empty()) what += " (" + Util::Utf8Prefix(seen, 160) + ")";
            OcEvents::NoteNamed(line.player ? std::string{} : line.who, "post", what, {}, PostKey(line));
        }
        if (line.type != "system" && line.type != "news" && line.type != "hardcore" && (line.player || !line.who.empty())) {   // 2.5.0
            const auto who = line.player ? std::string{} : line.who;
            Contests::Posted(line.tag, line.id, who, line.text, line.cap, line.pic, line.re);
            if (line.tag.empty()) Hall::Cited(who, line.text);
            if (line.with.empty() && line.type != "trade" && Contests::On()) {   // 2.7.1
                const bool host = Contests::Hosting(line.who);
                const bool asks = !host && !line.player && line.tag.empty() && Contests::AskedOf(line.text, line.who, {}).is_object();
                std::scoped_lock lock(g_lock);
                if (host) g_hostAsk.reset();
                else if (asks) g_hostAsk = HostAsk{ line.who, line.text, Clock::now() };
            }
        }
        Whereabouts::Given given;   // 2.3.0: whose hidden place this gives away
        if (line.tag.empty() && Whereabouts::On() && Flag("plDox") && !line.text.empty() && (line.player || !line.who.empty()) && line.type != "system" && line.type != "news" && line.type != "hardcore") {
            const auto low = Util::Lower(line.text);
            given = Whereabouts::GivenAway(line.player ? std::string{} : line.who, line.text, [&](const std::string& n) { return Names(low, n); });
        }
        if (!given.who.empty()) Doxxed(line, given.who, given.plain);
        if (line.type != "system" && line.type != "news" && line.type != "hardcore" && (line.player || !line.who.empty())) {
            if (!line.pic.empty()) CheckNudePost(line.who, line.player, line.id, line.pic, line.text.empty() ? line.cap : line.text);
            for (const auto& mf : line.more) CheckNudePost(line.who, line.player, line.id, mf, line.text);
        }
        if (line.player && line.type != "system") {
            Util::RunOnGameThread([line]() { CheckLfmPlayerPost(line); });
        }
        std::scoped_lock lock(g_lock);
        Remember(line);
        TellLedger(line);   // 2.3.0
        TellMinds(line);    // 2.7.0
    }

    // 2.0.4 (wcReplies): replies, not @Name. A reply ("re #N") needs no "@Name" of the one it answers (the quote shows
    // them): it is taken off. A message that starts with "@Name" right after one of that person's posts (among the last
    // eight) answers it: it becomes a reply to their latest post, without the @. Any other @Name stays: talking to someone
    // in public. g_lock held.
    bool Possessive(std::string_view a_text, std::size_t a_at)   // an apostrophe at a_at: ' or the curly one
    {
        return a_at < a_text.size() && (a_text[a_at] == '\'' || a_text.substr(a_at).starts_with("\xE2\x80\x99"));
    }
    void TidyReply(Line& a_l)
    {
        if (!a_l.with.empty() || a_l.player) return;
        const auto lead = [&](const std::string& a_name) -> std::size_t {   // the length of "@Name" at the front, or 0
            if (a_name.empty() || a_l.text.size() < a_name.size() + 1 || a_l.text[0] != '@') return 0;
            const auto low = Util::Lower(a_l.text.substr(1, a_name.size()));
            const auto end = 1 + a_name.size();
            const bool cut = end >= a_l.text.size() || !(std::isalnum(static_cast<unsigned char>(a_l.text[end])) || Possessive(a_l.text, end));
            if (low == Util::Lower(a_name) && cut) return end;
            const auto first = a_name.substr(0, a_name.find(' '));   // "@Elisif" for Elisif the Fair
            if (first.size() >= 4 && first.size() < a_name.size()) {
                const auto fend = 1 + first.size();
                const bool fcut = fend >= a_l.text.size() || !(std::isalnum(static_cast<unsigned char>(a_l.text[fend])) || Possessive(a_l.text, fend));
                if (Util::Lower(a_l.text.substr(1, first.size())) == Util::Lower(first) && fcut) return fend;
            }
            return 0;
        };
        const auto drop = [&](std::size_t a_n) {
            auto rest = a_l.text.substr(a_n);
            std::size_t i = 0;
            while (i < rest.size() && (rest[i] == ' ' || rest[i] == ',' || rest[i] == ':' || rest[i] == '-')) ++i;
            rest = rest.substr(i);
            if (!rest.empty()) a_l.text = rest;
        };
        if (a_l.re) {
            if (const auto* t = LineById(a_l.re)) {
                if (const auto n = lead(t->player ? Util::PlayerName() : t->who)) drop(n);
            }
            return;
        }
        if (!a_l.reHint.empty()) {   // copied "(replying to Name: ...)": their latest post among the last twelve
            int n = 0;
            for (auto it = g_log.rbegin(); it != g_log.rend() && n < 12; ++it) {
                if (!it->id || !it->with.empty() || it->type == "system" || it->type == "hardcore") continue;
                ++n;
                const auto author = it->player ? Util::PlayerName() : it->who.empty() ? std::string("the Network") : it->who;
                if (Util::Lower(author) == Util::Lower(a_l.reHint) && Util::Lower(author) != Util::Lower(a_l.who)) {
                    a_l.re = it->id;
                    if (const auto k = lead(author)) drop(k);
                    return;
                }
            }
        }
        if (a_l.text.empty() || a_l.text[0] != '@') return;
        int seen = 0;
        for (auto it = g_log.rbegin(); it != g_log.rend() && seen < 8; ++it) {
            if (!it->id || !it->with.empty() || it->type == "system" || it->type == "hardcore") continue;
            ++seen;
            const auto author = it->player ? Util::PlayerName() : it->who;
            if (author.empty() || Util::Lower(author) == Util::Lower(a_l.who)) continue;
            if (const auto n = lead(author)) {
                a_l.re = it->id;
                drop(n);
                return;
            }
        }
    }

    // 2.0.4: the log shows a comment as "(replying to Name: their words) the comment" or "(on Name's picture: ...)", and
    // the model now and then copies that note into its own message (it showed in the chat). Taken off; whom it named is
    // kept to make the message a reply to their post (TidyReply).
    void TakeEchoedContext(Line& a_l)
    {
        auto& t = a_l.text;
        std::size_t start = 0;
        while (start < t.size() && t[start] == ' ') ++start;
        const auto low = Util::Lower(t.substr(start, 20));
        const bool replying = low.starts_with("(replying to "), on = low.starts_with("(on ");
        if (!replying && !on) return;
        int depth = 0;
        std::size_t close = std::string::npos;
        for (std::size_t i = start; i < t.size() && i < start + 600; ++i) {
            if (t[i] == '(') ++depth;
            else if (t[i] == ')' && --depth == 0) { close = i; break; }
        }
        if (close == std::string::npos) return;
        auto inner = t.substr(start + (replying ? 13 : 4), close - start - (replying ? 13 : 4));
        auto name = inner.substr(0, inner.find(':'));
        if (const auto pic = Util::Lower(name).find("'s picture"); pic != std::string::npos) name = name.substr(0, pic);
        auto rest = Util::Trim(t.substr(close + 1));
        if (rest.empty()) return;
        a_l.reHint = Util::Trim(name);
        t = rest;
    }

    // "re #3 lol", "re#3:", "(re #3)", "↪ #3": a comment on line 3 of the log as the prompt numbers it, taken off the
    // front of the message. 0 for none.
    std::uint32_t TakeCommentRefFront(std::string& a_text)
    {
        std::size_t i = 0;
        const bool paren = !a_text.empty() && a_text[0] == '(';
        if (paren) ++i;
        if (a_text.compare(i, 3, "\u21AA") == 0) i += 3;
        else if (i + 1 < a_text.size() && (a_text[i] == 'r' || a_text[i] == 'R') && (a_text[i + 1] == 'e' || a_text[i + 1] == 'E')) i += 2;
        else return 0;
        while (i < a_text.size() && a_text[i] == ' ') ++i;
        if (i >= a_text.size() || a_text[i] != '#') return 0;
        ++i;
        std::uint32_t n = 0;
        const auto start = i;
        while (i < a_text.size() && std::isdigit(static_cast<unsigned char>(a_text[i])) && i - start < 9) n = n * 10 + static_cast<std::uint32_t>(a_text[i++] - '0');
        if (i == start) return 0;
        if (paren && i < a_text.size() && a_text[i] == ')') ++i;
        while (i < a_text.size() && (a_text[i] == ':' || a_text[i] == ',' || a_text[i] == ' ' || a_text[i] == '-')) ++i;
        if (i >= a_text.size()) return 0;   // nothing but the reference: keep it as written
        a_text = a_text.substr(i);
        return n;
    }
    std::uint32_t TakeCommentRef(std::string& a_text)
    {
        if (const auto n = TakeCommentRefFront(a_text)) return n;
        // 2.1.1: behind the name it answers, "@Joric (re #4) not again" (10 of 19 numbers left in posts): the name and the
        // number both go, the post answered shows above it
        if (!a_text.empty() && a_text[0] == '@') {
            const auto low = Util::Lower(a_text.substr(0, std::min<std::size_t>(a_text.size(), 72)));
            for (const char* mark : { "(re #", "re #", "re#", "\u21AA" }) {
                const auto at = low.find(mark);
                if (at == std::string::npos || at < 2) continue;
                const auto between = a_text.substr(1, at - 1);
                if (between.find('#') != std::string::npos || between.find(':') != std::string::npos) continue;
                auto rest = a_text.substr(at);
                if (const auto n = TakeCommentRefFront(rest)) {
                    a_text = rest;
                    return n;
                }
            }
        }
        // 2.0.5: behind an emoji or two, an :emoji: code or a picture tag ("🙄 re #9 oh please", "[pic:sure_buddy] re #30
        // you're lucky": posted as written, not as replies): taken out from there, what was in front kept
        std::size_t i = 0;
        int tags = 0;
        while (i < a_text.size()) {
            const auto c = a_text[i];
            const auto u = static_cast<unsigned char>(c);
            if (c == '[' && tags < 3) {
                const auto e = a_text.find(']', i);
                if (e == std::string::npos || e - i > 300) break;
                i = e + 1;
                ++tags;
                continue;
            }
            if (c == ':') {   // ":resonator:"
                std::size_t k = i + 1;
                while (k < a_text.size() && k - i <= 24 && (std::isalnum(static_cast<unsigned char>(a_text[k])) || a_text[k] == '_')) ++k;
                if (k < a_text.size() && a_text[k] == ':' && k > i + 1) {
                    i = k + 1;
                    continue;
                }
            }
            if (u >= 0x80 || c == ' ' || (std::ispunct(u) && c != '(' && c != '#' && c != '[')) {
                ++i;
                continue;
            }
            break;
        }
        if (i == 0 || i >= a_text.size() || i > 400) return 0;
        auto rest = a_text.substr(i);
        if (const auto n = TakeCommentRefFront(rest)) {
            a_text = Util::Trim(a_text.substr(0, i)) + " " + rest;
            return n;
        }
        return 0;
    }

    // "Name: message" lines from the model; only names in the roster, never the player's. a_only (a whisper's
    // answer): only that person, in the channel or not.
    // a_writers: the turn's writers. A line written as "[Chat] Chat: ..." (the type where the name goes, four times in
    // one 1.12.0 turn) goes to the next of them who has not written yet.
    std::vector<Line> Parse(const std::string& a_text, int a_max, const std::string& a_only = {}, const std::vector<std::string>& a_writers = {})
    {
        std::vector<Line> out;
        std::vector<Member> roster;
        {
            std::scoped_lock lock(g_lock);
            roster = g_roster;
            for (const auto& t : g_traders) roster.push_back({ t.name, t.role, "trader" });   // who advertised may answer
        }
        const auto player = Util::Lower(Util::PlayerName());
        std::istringstream in(a_text);
        std::string raw;
        int order = 0;   // 2.7.0: as the model counts its messages
        while (std::getline(in, raw) && static_cast<int>(out.size()) < a_max) {
            auto line = Util::Trim(raw);
            while (!line.empty() && (line.front() == '-' || line.front() == '*' || line.front() == '>')) line = Util::Trim(line.substr(1));
            if (line.size() > 1 && line.front() == '#' && std::isdigit(static_cast<unsigned char>(line[1]))) {   // "#12 " as the log is numbered
                std::size_t i = 1;
                while (i < line.size() && (std::isdigit(static_cast<unsigned char>(line[i])) || line[i] == '.' || line[i] == ':')) ++i;
                line = Util::Trim(line.substr(i));
            }
            auto type = TakeType(line);   // "[Trade] Name: message"
            const auto colon = line.find(':');
            if (colon == std::string::npos || colon == 0 || colon > 60) continue;
            ++order;
            auto who = Util::Trim(line.substr(0, colon));
            auto text = Util::Trim(line.substr(colon + 1));
            const auto lex = Lexicon::Cite(text);   // 2.3.0
            for (const char* strip : { "[World]", "[2. World]", "[1. General]" }) {
                if (who.starts_with(strip)) who = Util::Trim(who.substr(std::strlen(strip)));
            }
            std::erase(who, '*');   // **Name**: and **Name:** (markdown bold)
            who = Util::Trim(who);
            MarkCore::Unlead(text);   // 2.6.6: a mark that closes stays
            if (who.size() > 2 && who.front() == '[' && who.back() == ']') who = Util::Trim(who.substr(1, who.size() - 2));
            if (const auto t = TakeType(text); !t.empty()) type = t;   // "Name: [Trade] message"
            if (type == "news") type = "chat";                         // only the Network posts news
            if (type.empty() || type == "chat") {
                if (const auto t = TypeFromText(text); !t.empty()) type = t;   // "[Chat] Vanik: WTS masterwork heavy armor"
            }
            if (text.size() > 1 && text.front() == '"' && text.back() == '"') text = Util::Trim(text.substr(1, text.size() - 2));
            if (who.empty() || text.empty() || Util::Lower(who) == player) continue;
            if (a_only.empty() && !a_writers.empty()) {
                static const std::set<std::string> kTypeWords = { "chat", "trade", "lfm", "lfg", "defense", "guild", "world", "general", "news" };
                if (kTypeWords.contains(Util::Lower(who))) {
                    std::string next;
                    for (const auto& w : a_writers) {
                        if (std::none_of(out.begin(), out.end(), [&](const Line& l) { return Util::Lower(l.who) == Util::Lower(w); })) {
                            next = w;
                            break;
                        }
                    }
                    if (next.empty()) continue;
                    logger::debug("World chat: a line without a name ('{}:') goes to {}", who, next);
                    who = next;
                }
            }
            const Member* match = nullptr;
            const auto key = Util::Lower(who);
            if (!a_only.empty()) {
                const auto only = Util::Lower(a_only);
                if (key != only && !key.starts_with(only + " ") && !only.starts_with(key + " ")) {
                    logger::debug("World chat: dropped a whisper answer from '{}', not {}", who, a_only);
                    continue;
                }
                std::string group;
                for (const auto& m : roster) {
                    if (Util::Lower(m.name) == only) group = m.group;
                }
                text = CleanTextImpl(text);   // 2.1.1
                if (text.empty()) continue;
                out.push_back({ a_only, text, false, group, "", type });
                out.back().lex = lex;
                continue;
            }
            for (const auto& m : roster) {
                if (Util::Lower(m.name) == key) { match = &m; break; }
            }
            if (!match) {   // "Jarl Balgruuf the Greater": the title as the page shows it, in front of the name
                for (const auto& m : roster) {
                    const auto title = TitleFor(m.name, m.role);
                    if (!title.empty() && key == Util::Lower(title + " " + m.name)) { match = &m; who = m.name; break; }
                }
            }
            if (!match) {
                for (const auto& m : roster) {
                    const auto mk = Util::Lower(m.name);
                    if (mk.starts_with(key + " ") || key.starts_with(mk + " ")) { match = &m; break; }
                }
            }
            if (!match) {   // 2.0.0: "[Chat] Chat Torolf": the chat type written again in front of the name
                for (const char* t : { "chat ", "trade ", "lfm ", "lfg ", "defense ", "guild " }) {
                    if (!key.starts_with(t)) continue;
                    const auto rest = key.substr(std::strlen(t));
                    for (const auto& m : roster) {
                        if (Util::Lower(m.name) == rest) { match = &m; who = m.name; break; }
                    }
                    if (match) break;
                }
            }
            if (!match) {
                logger::debug("World chat: dropped a line from '{}', who is not in the channel", who);
                continue;
            }
            text = CleanTextImpl(text);   // 2.1.1: runs of one sign shortened, whole signs at 400 bytes, none without a word
            if (text.empty()) {
                logger::debug("World chat: dropped a line from {} with no words in it", who);
                continue;
            }
            Line parsed{ match->name, text, false, match->group, "", type };
            parsed.order = order;
            parsed.lex = lex;
            parsed.re = TakeCommentRef(parsed.text);   // "re #3 ...": a comment on the prompt's line #3 (mapped to its post later)
            TakeEchoedContext(parsed);   // 2.0.4: "(replying to Cereth: ...) words": the log's own note, copied
            if (!parsed.re) parsed.re = TakeCommentRef(parsed.text);   // 2.1.1: and a number behind that note
            out.push_back(std::move(parsed));
        }
        return out;
    }

    // A news turn's answer: one line of the Network's own gossip, "[News] text" (the tag and a "The Network:" in front
    // are taken off).
    std::vector<Line> ParseNews(const std::string& a_text)
    {
        std::istringstream in(a_text);
        std::string raw;
        while (std::getline(in, raw)) {
            auto line = Util::Trim(raw);
            while (!line.empty() && (line.front() == '-' || line.front() == '*' || line.front() == '>')) line = Util::Trim(line.substr(1));
            TakeType(line);
            for (const char* prefix : { "the network:", "network:", "[the network]", "news:", "breaking news:", "breaking:" }) {
                if (Util::Lower(line).starts_with(prefix)) line = Util::Trim(line.substr(std::strlen(prefix)));
            }
            line = MarkCore::Strip(line);   // 2.6.6: the Network writes plainly
            while (!line.empty() && line.back() == '*') line.pop_back();
            if (line.size() > 1 && line.front() == '"' && line.back() == '"') line = Util::Trim(line.substr(1, line.size() - 2));
            if (line.size() < 12) continue;
            if (line.size() > 300) line = line.substr(0, 300);
            return { Line{ "", line, false, "", "", "news" } };
        }
        return {};
    }

    // ---- repeats ------------------------------------------------------------------------------------------------
    // Models in a long chat like to post an earlier message again, word for word or nearly. Such lines are dropped
    // before they are posted: the same text as any of the last 80 lines, or most of the same words as one (the same
    // speaker: 60%, anyone: 75%). Short lines ("lol", "gg") may come again from someone else, not from the same person
    // within their last few messages.
    std::vector<std::string> Words(const std::string& a_text)
    {
        std::vector<std::string> out;
        std::string word;
        const auto flush = [&]() {
            if (word.size() >= 2) out.push_back(word);
            word.clear();
        };
        for (const char c : a_text) {
            const auto u = static_cast<unsigned char>(c);
            if (u >= 0x80 || std::isalnum(u)) {
                word += static_cast<char>(u < 0x80 ? std::tolower(u) : u);
            } else {
                flush();
            }
        }
        flush();
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }

    float Overlap(const std::vector<std::string>& a_a, const std::vector<std::string>& a_b)
    {
        if (a_a.empty() || a_b.empty()) return 0.0f;
        std::vector<std::string> both;
        std::set_intersection(a_a.begin(), a_a.end(), a_b.begin(), a_b.end(), std::back_inserter(both));
        const auto fewer = std::min(a_a.size(), a_b.size());   // not "small": a macro in the Windows headers
        const auto more = std::max(a_a.size(), a_b.size());
        // of the shorter message, but a two-word line inside a long one is not a repeat
        return static_cast<float>(both.size()) / static_cast<float>(std::max(fewer, (more + 1) / 2));
    }

    std::string Loose(const std::string& a_text);

    // Caller holds g_lock. a_lines in order; each is also checked against the ones before it in the same answer.
    // 2.0.5: the first a_n words in order, lowercase, without a leading WTS/WTB ("master one handed training").
    std::string Opening(const std::string& a_text, std::size_t a_n)
    {
        std::vector<std::string> out;
        std::string word;
        const auto flush = [&]() {
            if (!word.empty() && !(out.empty() && (word == "wts" || word == "wtb" || word == "selling" || word == "buying"))) out.push_back(word);
            word.clear();
        };
        for (const char c : a_text) {
            if (out.size() >= a_n) break;
            const auto u = static_cast<unsigned char>(c);
            if (u >= 0x80 || std::isalnum(u)) word += static_cast<char>(u < 0x80 ? std::tolower(u) : u);
            else flush();
        }
        if (out.size() < a_n) flush();
        if (out.size() < a_n) return {};
        std::string joined;
        for (std::size_t i = 0; i < a_n; ++i) joined += (i ? " " : "") + out[i];
        return joined;
    }

    std::size_t DropRepeats(std::vector<Line>& a_lines, const std::deque<Line>& a_log, const std::vector<Line>& a_queued, bool a_sameOffer = true)
    {
        struct Seen
        {
            std::string who, loose;
            std::vector<std::string> words;
        };
        std::vector<Seen> seen;
        // 2.0.5: the same offer from another seller within the last 40 lines ("WTS Master One-handed training. 1000g"
        // five times in ten minutes): trade lines whose first four words match a recent trade line
        std::set<std::string> offers;
        const auto offerOf = [](const Line& l) { return l.type == "trade" ? Opening(l.text, 4) : std::string{}; };
        for (std::size_t i = a_log.size() > 40 ? a_log.size() - 40 : 0; i < a_log.size(); ++i) {
            if (auto o = offerOf(a_log[i]); !o.empty()) offers.insert(o);
        }
        for (const auto& l : a_queued) {
            if (auto o = offerOf(l); !o.empty()) offers.insert(o);
        }
        const auto add = [&](const Line& l) { seen.push_back({ Util::Lower(l.who), Loose(l.text), Words(l.text) }); };
        const auto start = a_log.size() > 80 ? a_log.size() - 80 : 0;
        for (std::size_t i = start; i < a_log.size(); ++i) add(a_log[i]);
        for (const auto& l : a_queued) add(l);
        std::size_t dropped = 0;
        std::vector<Line> kept;
        for (auto& l : a_lines) {
            const auto who = Util::Lower(l.who);
            const auto loose = Loose(l.text);
            const auto words = Words(l.text);
            bool repeat = loose.empty();
            int ownRecent = 0;
            for (auto it = seen.rbegin(); it != seen.rend() && !repeat; ++it) {
                const bool same = it->who == who;
                if (same) ++ownRecent;
                if (words.size() < 4) {   // a short line: only the same person's last few
                    repeat = same && ownRecent <= 4 && it->loose == loose;
                    continue;
                }
                if (it->loose == loose) repeat = true;
                else if (it->words.size() >= 4) repeat = Overlap(words, it->words) >= (same ? 0.6f : 0.75f);
            }
            const auto offer = offerOf(l);
            if (!repeat && a_sameOffer && !offer.empty() && offers.contains(offer)) {
                ++dropped;
                logger::debug("World chat: dropped the same offer again from {}: {}", l.who, l.text.substr(0, 120));
                continue;
            }
            if (repeat) {
                ++dropped;
                logger::debug("World chat: dropped a repeat from {}: {}", l.who, l.text.substr(0, 120));
                continue;
            }
            if (!offer.empty()) offers.insert(offer);
            seen.push_back({ who, loose, words });
            kept.push_back(std::move(l));
        }
        a_lines = std::move(kept);
        return dropped;
    }

    // The name a message's "@Name" in front stands for, lowercase ("" when none): the longest of a_names after the @.
    // "@Lydia's", with either apostrophe: a word about her, not a call to her. Taken off, it left "'s" at the front.
    std::string LeadMention(const std::string& a_text, const std::vector<std::string>& a_names)
    {
        if (a_text.size() < 2 || a_text.front() != '@') return {};
        const auto rest = Util::Lower(a_text.substr(1));
        std::string best;
        for (const auto& n : a_names) {
            const auto ln = Util::Lower(n);
            if (ln.size() > best.size() && rest.starts_with(ln) &&
                (rest.size() == ln.size() || (!std::isalnum(static_cast<unsigned char>(rest[ln.size()])) && !Possessive(rest, ln.size())))) best = ln;
        }
        return best;
    }

    // Answers in a row that all start "@Balgruuf the Greater" (seen when the Dragonborn joked about him, and the
    // answers to the Dragonborn @'d the one joked about): only the first keeps it, and nobody @'s themselves. The
    // others lose the @Name in front. g_lock held.
    std::size_t TrimMentions(std::vector<Line>& a_lines, const std::deque<Line>& a_log, const std::vector<Line>& a_queued)
    {
        std::vector<std::string> names;
        names.reserve(g_roster.size() + 1);
        for (const auto& m : g_roster) names.push_back(m.name);
        names.push_back(Util::PlayerName());
        std::string prev;
        if (!a_queued.empty()) prev = LeadMention(a_queued.back().text, names);
        else if (!a_log.empty()) prev = LeadMention(a_log.back().text, names);
        std::size_t trimmed = 0;
        for (auto& l : a_lines) {
            const auto lead = LeadMention(l.text, names);
            if (!lead.empty() && (lead == prev || lead == Util::Lower(l.who))) {
                auto rest = l.text.substr(1 + lead.size());
                while (!rest.empty() && (rest.front() == ',' || rest.front() == ':' || rest.front() == '-' || rest.front() == ' ')) rest.erase(0, 1);
                if (!rest.empty()) {
                    logger::debug("World chat: took the repeated @ off {}'s message", l.who);
                    l.text = std::move(rest);
                    ++trimmed;
                    continue;
                }
            }
            prev = lead;
        }
        return trimmed;
    }

    // Lines that drag the player in for no reason. In a turn that is not an answer to the player (new topics, the talk
    // going on, a happening), a message may name or @ the player only when they wrote in World lately (one of the last
    // 12 posts is theirs) or took part in a happening people heard of (one of the last 4 names them); a follower, who
    // travels with them, always may. Otherwise the line goes: nobody far away knows where the player is or what they
    // are doing ("@Dragonborn be careful in Bleak Falls Barrow"). g_lock held.
    bool Names(const std::string& a_lowerText, const std::string& a_name);
    std::size_t DropSpotlight(std::vector<Line>& a_lines, const std::string& a_kind)
    {
        if (a_kind != "ambient" && a_kind != "followup" && a_kind != "event") return 0;
        for (std::size_t i = g_log.size() > 12 ? g_log.size() - 12 : 0; i < g_log.size(); ++i) {
            if (g_log[i].player) return 0;
        }
        for (const auto& l : g_posting) {
            if (l.line.player) return 0;
        }
        const auto player = Util::PlayerName();
        std::size_t seen = 0;
        for (auto it = g_events.rbegin(); it != g_events.rend() && seen < 4; ++it, ++seen) {
            if (Names(Util::Lower(*it), player)) return 0;
        }
        std::unordered_set<std::string> party;
        for (const auto& f : g_followers) party.insert(Util::Lower(f.name));
        const auto dropped = std::erase_if(a_lines, [&](const Line& l) {
            if (l.who.empty() || party.contains(Util::Lower(l.who))) return false;
            const auto low = Util::Lower(l.text);
            const bool about = Names(low, player) || Names(low, "dragonborn");
            if (about) logger::info("World chat: {}'s message left out: it brings you up for no reason", l.who);
            return about;
        });
        return dropped;
    }

    // Emojis at the end of a message: where the run of emojis (and Skyrim :codes:, spaces, joiners) at the end starts,
    // and how many emojis it holds; {text.size(), 0} when it ends in words.
    struct Tail
    {
        std::size_t at = 0;
        int count = 0;
        bool mixed = false;              // two or more different emojis
        std::size_t firstEnd = 0;        // where the first emoji of the run ends
    };
    bool EmojiPoint(std::uint32_t a_cp)
    {
        return (a_cp >= 0x1F000 && a_cp <= 0x1FAFF) || (a_cp >= 0x2600 && a_cp <= 0x27BF) || (a_cp >= 0x2300 && a_cp <= 0x23FF) ||
               (a_cp >= 0x2B00 && a_cp <= 0x2BFF) || a_cp == 0x2122 || a_cp == 0x2139 || a_cp == 0x203C || a_cp == 0x2049;
    }
    Tail EmojiTail(const std::string& a_text)
    {
        // Split into code points with their byte offsets.
        std::vector<std::pair<std::size_t, std::uint32_t>> cps;
        for (std::size_t i = 0; i < a_text.size();) {
            const auto c = static_cast<unsigned char>(a_text[i]);
            const int n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
            std::uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
            for (int k = 1; k < n && i + k < a_text.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(a_text[i + k]) & 0x3F);
            cps.emplace_back(i, cp);
            i += n;
        }
        Tail t{ a_text.size(), 0, false, a_text.size() };
        std::vector<std::string> seen;   // the emojis of the run, from the end
        std::size_t j = cps.size();
        while (j > 0) {
            const auto cp = cps[j - 1].second;
            if (cp == ' ' || cp == 0xFE0F || cp == 0x200D || cp == 0x20E3 || (cp >= 0x1F3FB && cp <= 0x1F3FF)) { --j; continue; }
            if (cp == ':') {   // a Skyrim emoji, :code:
                std::size_t k = j - 1;
                while (k > 0 && (std::isalnum(static_cast<int>(cps[k - 1].second < 0x80 ? cps[k - 1].second : 0)) || cps[k - 1].second == '_')) --k;
                if (k > 0 && k < j - 1 && cps[k - 1].second == ':') {
                    seen.push_back(a_text.substr(cps[k - 1].first, cps[j - 1].first + 1 - cps[k - 1].first));
                    t.firstEnd = cps[j - 1].first + 1;
                    j = k - 1;
                    t.at = cps[j].first;
                    continue;
                }
                break;
            }
            if (!EmojiPoint(cp)) break;
            const auto end = j < cps.size() ? cps[j].first : a_text.size();
            seen.push_back(a_text.substr(cps[j - 1].first, end - cps[j - 1].first));
            t.firstEnd = end;
            --j;
            t.at = cps[j].first;
        }
        if (seen.empty()) return { a_text.size(), 0, false, a_text.size() };
        t.count = static_cast<int>(seen.size());
        for (const auto& e : seen) {
            if (e != seen.front()) t.mixed = true;
        }
        return t;
    }

    constexpr int kGlyphTier = 3;   // Resonant: the glyphs wake
    // Flare emojis: Dwemer glyphs only a Resonant or Aetherium flare carries (the page draws them; others lose them).
    constexpr const char* kFlareEmojis[] = { "aetherium", "resonator", "cog", "tonal", "centurion", "lexicon", "aetherflame",
        "blackreach", "glyph", "flaregem" };
    constexpr const char* kFlareMeanings[] = { "an Aetherium shard: pride, triumph", "a resonator: listen up, broadcasting",
        "a Dwemer cog: work, cleverness", "a tonal wave: loud, it rings out", "a Dwemer centurion: unstoppable, power",
        "a Dwemer lexicon: knowledge, a secret", "Aetherium fire: rage or glory", "a Blackreach mushroom glow: eerie, deep",
        "a Dwemer glyph: mystery, a sign", "a flaring gem: shine, showing off" };
    // ---- Where emojis go --------------------------------------------------------------------------------------------
    // Models hang one or two emojis on the end of most messages however they are asked. People use one in a minority of
    // messages, where the feeling or the thing is: before a reaction, right after the word it stresses, now and then at
    // the end of a punchline. So the model's emojis are only taken as a hint of which emoji and where the feeling is,
    // and placed here.
    struct Emo
    {
        std::size_t at = 0, end = 0;   // bytes
        std::string text;
    };
    // Every emoji in a text (with its joiners, variation selectors and skin tones), and :codes: of the box's drawings.
    std::vector<Emo> FindEmojis(const std::string& a_text)
    {
        std::vector<std::pair<std::size_t, std::uint32_t>> cps;
        for (std::size_t i = 0; i < a_text.size();) {
            const auto c = static_cast<unsigned char>(a_text[i]);
            const int n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
            std::uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
            for (int k = 1; k < n && i + k < a_text.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(a_text[i + k]) & 0x3F);
            cps.emplace_back(i, cp);
            i += n;
        }
        const auto offset = [&](std::size_t k) { return k < cps.size() ? cps[k].first : a_text.size(); };
        const auto modifier = [](std::uint32_t cp) { return cp == 0xFE0F || cp == 0x20E3 || (cp >= 0x1F3FB && cp <= 0x1F3FF); };
        std::vector<Emo> out;
        for (std::size_t k = 0; k < cps.size();) {
            const auto cp = cps[k].second;
            if (cp == ':') {   // :code: of a Skyrim emoji or a flare glyph
                std::size_t e = k + 1;
                while (e < cps.size() && e - k <= 26 && cps[e].second < 0x80 && (std::isalnum(static_cast<int>(cps[e].second)) || cps[e].second == '_' || cps[e].second == '-')) ++e;
                if (e < cps.size() && cps[e].second == ':' && e - k >= 4) {
                    auto code = Util::Lower(a_text.substr(offset(k + 1), offset(e) - offset(k + 1)));
                    std::erase_if(code, [](char c) { return c == '_' || c == '-'; });
                    bool known = false;
                    for (const auto& [c, meaning] : kSkyrimEmojis) known = known || code == c;
                    for (const char* c : kFlareEmojis) known = known || code == c;
                    if (known || Emojis::Knows(code)) {   // 2.7.1: or one of yours
                        out.push_back({ offset(k), offset(e + 1), a_text.substr(offset(k), offset(e + 1) - offset(k)) });
                        k = e + 1;
                        continue;
                    }
                }
                ++k;
                continue;
            }
            if (!EmojiPoint(cp) || (cp >= 0x2300 && cp <= 0x23FF && cp != 0x231B && cp != 0x23F3)) { ++k; continue; }
            std::size_t e = k + 1;
            while (e < cps.size()) {
                if (modifier(cps[e].second)) { ++e; continue; }
                if (cps[e].second == 0x200D && e + 1 < cps.size()) { e += 2; continue; }
                break;
            }
            out.push_back({ offset(k), offset(e), a_text.substr(offset(k), offset(e) - offset(k)) });
            k = e;
        }
        return out;
    }
    std::string StripEmojis(std::string a_text)
    {
        const auto emos = FindEmojis(a_text);
        for (auto it = emos.rbegin(); it != emos.rend(); ++it) a_text.erase(it->at, it->end - it->at);
        return a_text;
    }
    std::vector<std::string> Words(const char* a_list)
    {
        std::vector<std::string> out;
        std::string cur;
        for (const char* c = a_list; *c; ++c) {
            if (*c == ' ') { if (!cur.empty()) out.push_back(std::move(cur)); cur.clear(); }
            else cur += *c;
        }
        if (!cur.empty()) out.push_back(std::move(cur));
        return out;
    }
    std::string Squeeze(std::string a_text)   // no double spaces, none before , . ! ?
    {
        std::string out;
        for (std::size_t i = 0; i < a_text.size(); ++i) {
            const char c = a_text[i];
            if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
            if ((c == ',' || c == '.' || c == '!' || c == '?') && !out.empty() && out.back() == ' ') out.pop_back();
            out += c;
        }
        return Util::Trim(out);
    }

    // What an emoji stands for, to put it beside the word: the words start with these (lower case).
    struct EmojiWords
    {
        const char* emojis;   // space separated
        const char* words;    // space separated word starts
    };
    constexpr EmojiWords kEmojiWords[] = {
        { "\xF0\x9F\x92\xB0 :septim: \xF0\x9F\xAA\x99", "gold coin septim price premium fee reward money purse" },
        { "\xF0\x9F\x9B\xA1\xEF\xB8\x8F \xF0\x9F\x9B\xA1", "shield block armor armour guard" },
        { "\xE2\x9A\x94\xEF\xB8\x8F \xE2\x9A\x94 \xF0\x9F\x97\xA1\xEF\xB8\x8F \xF0\x9F\x97\xA1 :sword:", "steel sword blade war battle duel dagger axe" },
        { "\xF0\x9F\x94\xA5", "fire forge flame fury" },
        { "\xE2\x9D\x84\xEF\xB8\x8F \xE2\x9D\x84", "cold snow frost winter ice" },
        { "\xF0\x9F\x8D\xBA \xF0\x9F\x8D\xBB :mead:", "drink mead ale beer tavern inn round" },
        { "\xF0\x9F\x8D\xB7", "wine vintage bloodwine drink" },
        { "\xF0\x9F\x94\xAE \xE2\x9C\xA8", "enchant magic spell conjur mage arcane residue rune" },
        { "\xF0\x9F\x8C\x91 \xF0\x9F\x8C\x99", "shadow dark night moon" },
        { "\xF0\x9F\x92\x80 \xE2\x98\xA0\xEF\xB8\x8F", "dead death skeever corpse grave doom" },
        { "\xF0\x9F\x8E\xB5 \xF0\x9F\x8E\xB6 :lute:", "lute song music bard" },
        { "\xF0\x9F\x93\x9C :elderscroll:", "scroll treaty letter history book ink" },
        { "\xF0\x9F\x8F\x94\xEF\xB8\x8F \xF0\x9F\x8F\x94 \xE2\x9B\xB0\xEF\xB8\x8F", "mountain stone peak reach rock" },
        { "\xF0\x9F\x92\x8E", "ebony gem jewel diamond ruby sapphire rare" },
        { "\xE2\x9A\x92\xEF\xB8\x8F \xE2\x9A\x92 \xF0\x9F\x94\xA8", "smith hammer whetstone anvil forge" },
        { "\xF0\x9F\x90\x89 :dragon:", "dragon" },
        { "\xF0\x9F\xA7\x80 :cheese:", "cheese" },
        { ":sweetroll:", "sweetroll" },
        { ":skooma:", "skooma moon sugar" },
        { "\xF0\x9F\x90\xBA :wolf:", "wolf wolves werewolf" },
        { "\xF0\x9F\x91\x91 :crown:", "jarl king queen throne crown high king" },
        { "\xF0\x9F\x8C\xBE", "farm wheat crop harvest field" },
        { "\xF0\x9F\xAA\xB5", "wood lumber log timber" },
        { "\xF0\x9F\xA7\xAA :potion:", "potion vial alchem brew" },
        { "\xF0\x9F\x90\x8E", "horse carriage" },
        { ":nordhelm:", "nord skyrim" },
        { ":dwemer: :cog:", "dwemer dwarven machine" },
        { ":soulgem:", "soul gem soulgem" },
        { "\xF0\x9F\xA4\x9D", "deal bargain" },
    };
    // A face or a gesture: a reaction, which goes before what it reacts to or after the sentence it is about.
    bool Reaction(const std::string& a_emoji)
    {
        static const std::set<std::string> kFaces = {
            "\xF0\x9F\x98\x82", "\xF0\x9F\xA4\xA3", "\xF0\x9F\x98\xAD", "\xF0\x9F\x99\x84", "\xF0\x9F\x98\xA4", "\xF0\x9F\xA4\x94",
            "\xF0\x9F\x98\xB3", "\xF0\x9F\xA5\xBA", "\xF0\x9F\x98\x88", "\xF0\x9F\xA4\xA1", "\xF0\x9F\x98\x8E", "\xF0\x9F\x98\x8F",
            "\xF0\x9F\x98\x92", "\xF0\x9F\x98\x85", "\xF0\x9F\x98\xAC", "\xF0\x9F\xAB\xA1", "\xF0\x9F\x91\x80", "\xF0\x9F\x99\x8F",
            "\xF0\x9F\x91\x8D", "\xF0\x9F\x91\x8E", "\xF0\x9F\x91\x8F", "\xF0\x9F\x92\xAF", "\xF0\x9F\x98\xA1", "\xF0\x9F\x98\xA0",
            "\xF0\x9F\xA4\xAC", "\xF0\x9F\x98\xB1", "\xF0\x9F\x98\xA2", "\xF0\x9F\x98\x8A", "\xF0\x9F\x98\x89", "\xF0\x9F\x98\x8D",
            "\xF0\x9F\x92\xAA", "\xF0\x9F\x92\x94", "\xE2\x9D\xA4\xEF\xB8\x8F", "\xF0\x9F\xA4\xB7", "\xF0\x9F\xA4\xA6", "\xF0\x9F\x99\x83",
            "\xF0\x9F\x98\x90", "\xF0\x9F\x98\x91", "\xF0\x9F\xA5\xB1", "\xF0\x9F\x98\xB4", "\xF0\x9F\xA4\xAE", "\xF0\x9F\xA4\xA2" };
        if (a_emoji.starts_with(":")) {
            if (const auto own = Emojis::Of(a_emoji)) return own->feeling;   // 2.7.1: one of yours
        }
        if (a_emoji.starts_with(":crab")) return true;   // 2.2.1: the mudcrab's moods
        std::string base = a_emoji;
        for (const std::string_view mark : { std::string_view("\xEF\xB8\x8F") }) {
            if (base.size() > mark.size() && std::string_view(base).ends_with(mark) && !kFaces.contains(base)) base.resize(base.size() - mark.size());
        }
        return kFaces.contains(base) || kFaces.contains(a_emoji);
    }
    // Where the word the emoji stands for ends, if the message has it and it is not already its last word.
    std::optional<std::size_t> WordFor(const std::string& a_emoji, const std::string& a_words)
    {
        const auto low = Util::Lower(a_words);
        std::vector<std::vector<std::string>> all;
        if (const auto own = a_emoji.starts_with(":") ? Emojis::Of(a_emoji) : std::nullopt) {   // 2.7.1: yours, by what it means
            if (!own->names.empty()) all.push_back(own->names);
        } else {
            for (const auto& ew : kEmojiWords) {
                const auto mine = Words(ew.emojis);
                if (std::find(mine.begin(), mine.end(), a_emoji) != mine.end()) all.push_back(Words(ew.words));
            }
        }
        for (const auto& words : all) {
            std::optional<std::size_t> best, bestStart;
            for (const auto& w : words) {
                for (auto at = low.find(w); at != std::string::npos; at = low.find(w, at + 1)) {
                    if (at > 0 && (std::isalnum(static_cast<unsigned char>(low[at - 1])) || low[at - 1] == '@' || low[at - 1] == '#')) continue;
                    auto end = at + w.size();
                    while (end < low.size() && (std::isalnum(static_cast<unsigned char>(low[end])) || low[end] == '\'' || low[end] == '-')) ++end;
                    if (!bestStart || at < *bestStart) { bestStart = at; best = end; }   // the first time it comes up
                    break;
                }
            }
            if (!best) return std::nullopt;
            auto rest = low.substr(*best);
            std::erase_if(rest, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); });
            if (rest.empty()) return std::nullopt;   // already the last word: the end is beside it
            return best;
        }
        return std::nullopt;
    }
    std::size_t AfterMentions(const std::string& a_text)   // past the leading "@Name " (names can have spaces)
    {
        if (!a_text.starts_with("@")) return 0;
        const auto low = Util::Lower(a_text);
        std::size_t best = 0;
        for (const auto& m : g_roster) {
            const auto n = "@" + Util::Lower(m.name);
            if (n.size() > best && low.starts_with(n) && (low.size() == n.size() || !std::isalnum(static_cast<unsigned char>(low[n.size()])))) best = n.size();
        }
        if (const auto me = "@" + Util::Lower(Util::PlayerName());
            me.size() > best && low.starts_with(me) && (low.size() == me.size() || !std::isalnum(static_cast<unsigned char>(low[me.size()]))))
            best = me.size();
        if (!best) return 0;   // a name the channel does not know: before the @, not inside the name
        while (best < a_text.size() && (a_text[best] == ',' || a_text[best] == ':')) ++best;
        return best;
    }
    std::string InsertAt(const std::string& a_text, std::size_t a_at, const std::string& a_emoji)
    {
        return Squeeze(a_text.substr(0, a_at) + " " + a_emoji + " " + a_text.substr(a_at));
    }

    // g_lock held. About one message in three of a turn keeps one emoji (or three of the same for a big moment, once
    // a turn); a model's run of emojis is cut to its first. Placed by what it is: beside the word it stands for, a
    // reaction before the message or after its first sentence, and at the end only now and then and never at the end
    // of two posts in a row. Short messages ("bring :sweetroll:", "lmao 💀") keep theirs where it is.
    void PlaceEmojis(std::vector<Line>& a_lines, const std::deque<Line>& a_log, const std::vector<Line>& a_queued)
    {
        const Line* last = !a_queued.empty() ? &a_queued.back() : !a_log.empty() ? &a_log.back() : nullptr;
        bool prevEnds = last && EmojiTail(last->text).count > 0;
        // Which lines keep one: those whose emoji is inside the text or that are short, then the rest at random.
        struct Cand { std::size_t i; int priority; };
        std::vector<Cand> cands;
        std::size_t talk = 0;
        std::set<std::size_t> done;   // settled already
        bool big = false;
        for (std::size_t i = 0; i < a_lines.size(); ++i) {
            auto& l = a_lines[i];
            if (l.type == "news" || l.type == "system" || l.type == "hardcore") {   // the Network writes plainly
                l.text = Squeeze(StripEmojis(l.text));
                continue;
            }
            ++talk;
            const auto emos = FindEmojis(l.text);
            if (emos.empty()) continue;
            if (l.re && Util::Trim(StripEmojis(l.text)).empty()) {   // 2.2.1: a reply of an emoji alone (shown big): one now and then, up to three emojis
                const auto alone = [](const Line& a_l) { return !a_l.text.empty() && Util::Trim(StripEmojis(a_l.text)).empty(); };
                bool lately = big;
                for (std::size_t k = a_log.size(), n = 0; k > 0 && n < 6 && !lately; --k, ++n) lately = alone(a_log[k - 1]);
                if (lately) l.text.clear();   // (an empty message goes out of the turn)
                else l.text = emos[0].text + (emos.size() > 1 ? emos[1].text : "") + (emos.size() > 2 ? emos[2].text : "");
                big = true;
                done.insert(i);
                --talk;
                continue;
            }
            const auto t = EmojiTail(l.text);
            const auto words = std::count(l.text.begin(), l.text.end(), ' ');
            const bool inside = static_cast<int>(emos.size()) > t.count;
            cands.push_back({ i, (words < 4 ? 2 : 0) + (inside ? 1 : 0) });
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::shuffle(cands.begin(), cands.end(), rng);
        std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.priority > b.priority; });
        const auto budget = static_cast<std::size_t>(static_cast<float>(talk) * 0.34f + Rand(0.0f, 1.0f));
        std::set<std::size_t> keep;
        for (std::size_t k = 0; k < cands.size() && keep.size() < budget; ++k) keep.insert(cands[k].i);
        bool bigMoment = false;
        for (std::size_t i = 0; i < a_lines.size(); ++i) {
            auto& l = a_lines[i];
            if (l.type == "news" || l.type == "system" || l.type == "hardcore" || done.contains(i)) continue;
            auto emos = FindEmojis(l.text);
            if (emos.empty() || !keep.contains(i)) {
                if (!emos.empty()) l.text = Squeeze(StripEmojis(l.text));
                prevEnds = false;
                continue;
            }
            // One emoji: the first the model wrote (three of the same stay, once a turn, for a laugh in a short message).
            const auto first = emos.front().text;
            const bool same = std::all_of(emos.begin(), emos.end(), [&](const Emo& e) { return e.text == first; });
            const auto words = static_cast<int>(std::count(l.text.begin(), l.text.end(), ' '));
            const bool triple = same && emos.size() >= 2 && words <= 8 && !bigMoment && Reaction(first);
            const auto plain = Squeeze(StripEmojis(l.text));
            const auto emoji = triple ? first + first + first : first;
            if (triple) bigMoment = true;
            const auto plainWords = std::count(plain.begin(), plain.end(), ' ') + (plain.empty() ? 0 : 1);
            const auto tailAt = EmojiTail(l.text).at;
            if (plainWords <= 3 || emos.front().end < tailAt) {
                // A short message (the emoji is the point), or one the model put inside the text, beside something:
                // it stays where it is, the others go.
                l.text = Squeeze(l.text.substr(0, emos.front().at) + " " + emoji + " " + StripEmojis(l.text.substr(emos.front().end)));
                prevEnds = EmojiTail(l.text).count > 0;
                continue;
            }
            // A tail: beside the word it stands for, else a reaction before the message or after its first sentence,
            // else at the end (now and then, never twice in a row), else before the message.
            if (const auto at = WordFor(first, plain); at) {
                // At the end of the sentence that names it ("WTS Block training 🛡️ 500 gold."), right after the word
                // when punctuation follows it ("keep your gold 💰, I'll..."); the last sentence's end only if the
                // last post did not end with one.
                std::size_t k = *at;
                if (k < plain.size() && std::string_view(",.!?;:").find(plain[k]) != std::string_view::npos) {
                    l.text = InsertAt(plain, k, emoji);
                    if (k + 1 < plain.size() && plain[k] == '.' && plain[k + 1] == ' ') l.text = Squeeze(plain.substr(0, k) + " " + emoji + plain.substr(k + 1));
                    prevEnds = false;
                    continue;
                }
                std::size_t end = std::string::npos;
                for (std::size_t q = k; q + 1 < plain.size(); ++q) {
                    if ((plain[q] == '.' || plain[q] == '!' || plain[q] == '?') && plain[q + 1] == ' ') { end = q; break; }
                }
                const auto wordsAfter = std::count(plain.begin() + static_cast<std::ptrdiff_t>(k), plain.end(), ' ');
                if (end != std::string::npos) {   // "...training 🛡️ 500 gold" (the stop gives way), "...cheap! 💰 Next"
                    l.text = plain[end] == '.' ? Squeeze(plain.substr(0, end) + " " + emoji + plain.substr(end + 1)) : InsertAt(plain, end + 1, emoji);
                    prevEnds = false;
                } else if (!prevEnds && wordsAfter <= 3) {   // the word is near the end anyway
                    l.text = Squeeze(plain + " " + emoji);
                    prevEnds = true;
                } else {   // "I'll pay a premium 💰 for ebony in this condition."
                    l.text = InsertAt(plain, k, emoji);
                    prevEnds = false;
                }
                continue;
            }
            const auto lead = AfterMentions(plain);
            std::size_t sentence = std::string::npos;
            for (std::size_t k = lead; k + 2 < plain.size(); ++k) {
                if ((plain[k] == '.' || plain[k] == '!' || plain[k] == '?') && plain[k + 1] == ' ') { sentence = k + 1; break; }
            }
            if (!Reaction(first)) {   // a thing the message never names: decoration, so none
                l.text = plain;
                prevEnds = false;
                continue;
            }
            const float roll = Rand(0.0f, 1.0f);
            if (roll < 0.45f) {
                l.text = lead ? InsertAt(plain, lead, emoji) : Squeeze(emoji + " " + plain);
                prevEnds = false;
            } else if (sentence != std::string::npos && roll < 0.75f) {
                // after the sentence it reacts to: "keep your apron on 🙄 You're scaring..." / "...on! 😂 You're..."
                l.text = plain[sentence - 1] == '.' ? Squeeze(plain.substr(0, sentence - 1) + " " + emoji + plain.substr(sentence))
                                                    : InsertAt(plain, sentence, emoji);
                prevEnds = false;
            } else if (!prevEnds) {   // the end of the punchline
                l.text = Squeeze(plain + " " + emoji);
                prevEnds = true;
            } else {
                l.text = lead ? InsertAt(plain, lead, emoji) : Squeeze(emoji + " " + plain);
                prevEnds = false;
            }
        }
    }

    // ---- Flare: standing and renown ------------------------------------------------------------------------------
    bool Names(const std::string& a_lowerText, const std::string& a_name);
    std::unordered_map<std::string, std::string> g_badgeOf;   // lower-case name -> badge id ("" none), found once
    std::vector<std::string> g_playerBadges;                  // the player's, refreshed from the clock
    std::string BadgeFor(const Member& a_m)   // g_lock held
    {
        const auto key = Util::Lower(a_m.name);
        if (const auto it = g_badgeOf.find(key); it != g_badgeOf.end()) return it->second;
        auto b = Flare::BadgeOf(a_m.name, a_m.role, a_m.group, a_m.base);
        g_badgeOf.emplace(key, b);
        return b;
    }

    // Standing: the tier a person starts at before any renown, by lore for gods, Princes, demigods and legends, else by
    // station: an emperor or king 7, a jarl 5 (Crowned), a general 5, a guild's or order's head 4, a court's steward,
    // housecarl, wizard or thane 3, the legends 5, guild members 2, notable townsfolk 1. g_lock held.
    int BaseTierOf(const Member& a_m)
    {
        if (const int lore = Flare::LoreTier(a_m.name); lore >= 0) return lore;
        if (a_m.group == "divine") return 9;
        const auto title = TitleFor(a_m.name, a_m.role);
        if (title == "King" || title == "Queen" || title == "Emperor" || title == "High King" || title == "High Queen") return 7;
        if (title == "Jarl") return 5;
        if (a_m.name.starts_with("General ")) return 5;
        if (title == "Steward" || title == "Housecarl" || title == "Court Wizard" || title == "Thane") return 3;
        if (!title.empty() || a_m.name.starts_with("Legate ")) return 4;
        if (a_m.group == "legend") return 5;
        if (a_m.group == "court") return 3;
        if (a_m.group == "faction") return 2;
        if (a_m.group == "notable") return 1;
        return 0;
    }
    int StandingOf(const Member& a_m) { return Flare::StandingFor(BaseTierOf(a_m)); }
    // A member's tier now: gods keep theirs; mortals climb from their standing by renown, up to Mythic.
    int TierOfMember(const Member& a_m)
    {
        const int base = BaseTierOf(a_m);
        if (a_m.group == "divine" || base > Flare::kMortalCap) return base;
        return std::max(base, std::min(Flare::Tier(Flare::Renown(a_m.name) + Flare::StandingFor(base)), Flare::kMortalCap));
    }
    // The player's standing: what their level has made of them (level 10 Kindled, 25 Burnished, 50 Resonant); the rest
    // comes as it does for anyone, from reactions, hype and deeds, so the player climbs no faster than the NPCs.
    int PlayerStanding()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        return player ? static_cast<int>(player->GetLevel()) * 2 : 0;
    }
    int PlayerTier() { return std::min(Flare::Tier(Flare::Renown("") + PlayerStanding()), Flare::kMortalCap); }
    const Member* MemberOf(const std::string& a_name)   // g_lock held
    {
        const auto it = g_rosterAt.find(Util::Lower(a_name));
        return it != g_rosterAt.end() ? &g_roster[it->second] : nullptr;
    }
    // 2.1.4: why a person of the channel can't write or react now (asleep, unconscious, in a fight...), or nullptr. The
    // Princes and the Divines never sleep. Game thread, g_lock held.
    const char* AwayWhy(const Member& a_m)
    {
        if (a_m.group == "divine" || Contests::Hosting(a_m.name)) return nullptr;   // 2.7.1: a dragon who hosts is there for it, wherever they are
        if (Moderators::Silenced(a_m.name)) return "silenced by the gods";   // 2.4.0
        if (const char* why = Sandbox::Away(a_m.name)) return why;   // 2.1.6: near you, and the device can't be in their hand
        RE::FormID base = a_m.base;
        if (!base) {
            if (const auto it = g_uniqueByName.find(Util::Lower(a_m.name)); it != g_uniqueByName.end()) base = it->second;
        }
        if (a_m.ref) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(a_m.ref)) return Util::Unavailable(a);
        }
        return Util::UnavailableBase(base);
    }
    const char* AwayWhy(const std::string& a_name)   // g_lock held
    {
        if (const auto* m = MemberOf(a_name)) return AwayWhy(*m);
        if (const char* why = Sandbox::Away(a_name)) return why;
        if (const auto it = g_uniqueByName.find(Util::Lower(a_name)); it != g_uniqueByName.end()) return Util::UnavailableBase(it->second);
        return nullptr;
    }
    int FlareTierOf(const std::string& a_name)   // g_lock held; "" or the player's name = the player
    {
        if (a_name.empty() || Util::Lower(a_name) == Util::Lower(Util::PlayerName())) return PlayerTier();
        const auto* m = MemberOf(a_name);
        return m ? TierOfMember(*m) : std::min(Flare::Tier(Flare::Renown(a_name)), Flare::kMortalCap);   // a trader: renown alone
    }

    void AddEvent(std::string a_text);
    // ---- Reactions, hype and renown -------------------------------------------------------------------------------
    // Renown no longer comes from posting: it comes from what others make of a post. A like (resonance) is +1 for its
    // writer, a dislike (dissonance) -1, a boost its hype / 10. News of a deed credits whom it is about.
    int GameDay()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<int>(cal->GetDaysPassed()) : 0;
    }
    Line* LineById(std::uint32_t a_id)   // g_lock held
    {
        if (!a_id) return nullptr;
        for (auto& l : g_log) {
            if (l.id == a_id) return &l;
        }
        return nullptr;
    }
    void SayLater(const std::string& a_who, const std::string& a_text, float a_seconds, const std::string& a_group)
    {
        Held h{ 0, Clock::now() + Seconds(a_seconds), Line{ a_who, a_text, false, a_group, "", "chat" } };
        h.line.ready = true;
        std::scoped_lock lock(g_lock);
        if (g_heldPosts.size() < 60) g_heldPosts.push_back(std::move(h));
    }
    // Game thread: what was held back goes out when its time has come; Again says it again; Haggles gets cheaper.
    void CursedPosts()
    {
        std::vector<Line> out;
        const double day = RE::Calendar::GetSingleton() ? RE::Calendar::GetSingleton()->GetDaysPassed() : 0.0;
        {
            std::scoped_lock lock(g_lock);
            std::erase_if(g_heldPosts, [&](Held& h) {
                if (h.day > 0 ? h.day > day && h.day < day + 2 : h.at > Clock::now()) return false;
                out.push_back(std::move(h.line));
                return true;
            });
        }
        for (auto& l : out) {
            l.ready = true, l.ms = 0;
            Post(l);
        }
        for (const auto& [who, text] : Curses::Again()) {
            Line l{ who, text, Util::Lower(who) == Util::Lower(Util::PlayerName()), "", "", "chat" };
            l.ready = true;
            Post(l);
        }
        static Clock::time_point s_cheaper{};
        if (Clock::now() < s_cheaper) return;
        s_cheaper = Clock::now() + 60s;
        for (const auto& c : Curses::All()) {
            if (c.id == "haggles-against-themselves") Offers::Cheaper(c.you ? Util::PlayerName() : c.name);
        }
    }
    // Renown to one person: the player (""), a member at their standing, a god never (theirs is fixed), anyone else
    // (a trader) by name. g_lock held.
    void GiveRenown(const std::string& a_name, int a_points)
    {
        if (!Flag("wcFlare") || a_points == 0) return;
        if (a_name.empty() || Util::Lower(a_name) == Util::Lower(Util::PlayerName())) {
            Flare::AddRenown("", a_points, PlayerStanding());
            return;
        }
        if (const auto* m = MemberOf(a_name)) {
            if (m->group != "divine" && BaseTierOf(*m) <= Flare::kMortalCap) Flare::AddRenown(m->name, a_points, StandingOf(*m));
            return;
        }
        Flare::AddRenown(a_name, a_points, 0);
    }
    // Whom a post's reactions go to: the player (""), whom news is about, or the writer.
    std::vector<std::string> Recipients(const Line& a_line)
    {
        if (a_line.player) return { "" };
        if (!a_line.subjects.empty()) {
            std::vector<std::string> out;
            for (const auto& s : a_line.subjects) out.push_back(Util::Lower(s) == Util::Lower(Util::PlayerName()) ? std::string{} : s);
            return out;
        }
        if (!a_line.who.empty()) return { a_line.who };
        return {};
    }
    void NoteReceived(const Line& a_line, int a_likes, int a_dislikes, int a_hype)
    {
        const int day = GameDay();
        for (const auto& r : Recipients(a_line)) Flare::NoteReceived(r, a_likes, a_dislikes, a_hype, day);
    }
    void Credit(const Line& a_line, int a_points)   // g_lock held
    {
        if (a_line.player) GiveRenown("", a_points);
        else if (!a_line.subjects.empty()) {
            for (const auto& s : a_line.subjects) GiveRenown(s, a_points);
        } else if (!a_line.who.empty()) GiveRenown(a_line.who, a_points);
    }
    // Whether the post is a_name's own (or about them): nobody reacts to that. "" = the player.
    bool OwnPost(const Line& a_line, const std::string& a_name)
    {
        const auto key = Util::Lower(a_name.empty() ? Util::PlayerName() : a_name);
        if (a_name.empty() && a_line.player) return true;
        if (!a_line.player && !a_line.who.empty() && Util::Lower(a_line.who) == key) return true;
        for (const auto& s : a_line.subjects) {
            if (Util::Lower(s) == key) return true;
        }
        return false;
    }
    // 2.3.0: a new reaction, for whom it goes to and who gave it. g_lock held.
    void CountReaction(const Line& a_line, const std::string& a_by, int a_value, const std::string& a_emoji)
    {
        if (a_value > 0) Ledger::Count(a_by, "likes_given");
        const bool mine = a_line.type != "news";
        const auto to = Recipients(a_line);
        for (const auto& r : to) {
            Minds::Stir(r, 0.35);   // 2.7.0
            if (a_value > 0) Ledger::Count(r, "likes_got");
            else if (a_value < 0) Ledger::Count(r, "dislikes_got");
            if (!mine) continue;
            if (a_value > 0 && !a_line.pic.empty()) Ledger::Count(r, "pic_likes");
            if (a_emoji.starts_with("\U0001F9C2")) Ledger::Count(r, "salt_got");
            if (a_emoji.starts_with("\u2764")) Ledger::Count(r, "hearts_got");
            if (a_emoji.starts_with("\U0001F921")) Ledger::Count(r, "clowns_got");
            if (a_line.reacts.size() == 5) Ledger::Count(r, "crowds");
            if (a_line.reacts.size() == 10) Ledger::Count(r, "crowds10");
            if (a_line.dislikes == 5) Ledger::Count(r, "ratioed");
            if (a_line.ms && WallMs() - a_line.ms > std::int64_t{ 1000 } * 3600 * 3) Ledger::Count(r, "necro");
            if (a_value < 0 && !r.empty() && (a_line.dislikes >= 3 || a_emoji.starts_with("\U0001F921"))) Deals::Wronged(r, a_by, "mocked in front of all of World over \"" + Util::Utf8Prefix(a_line.text, 80) + "\"");
            if (a_value > 0 && r.empty() && Util::Lower(a_by) == "nazeem") Ledger::Count({}, "cloud");
            if (a_value > 0 && a_line.re) {
                if (const auto* post = LineById(a_line.re); post && post->likes >= 1 && a_line.likes == post->likes + 1 && !OwnPost(*post, r)) Ledger::Count(r, "ratio");
            }
        }
    }
    const Line::React* ReactOf(const Line& a_line, const std::string& a_name)
    {
        const auto key = Util::Lower(a_name);
        for (const auto& r : a_line.reacts) {
            if (Util::Lower(r.name) == key) return &r;
        }
        return nullptr;
    }
    int ReactionOf(const Line& a_line, const std::string& a_name)
    {
        const auto* r = ReactOf(a_line, a_name);
        return r ? r->value : 0;
    }
    // ---- attention (1.16.0) -----------------------------------------------------------------------------------------
    // A post that people react to gets noticed, as on any real feed: each reaction (a dislike too: a row draws a crowd),
    // and more so a boost or the player's own, adds to its heat, which fades by half every ten minutes. A post with heat
    // is shown again in the next reactions passes as "drawing attention" to readers who have not reacted yet, more
    // likely the hotter it is, and a post that heats up brings that pass on sooner. Being shown spends some of it.
    struct Heat
    {
        float value = 0.0f;
        Clock::time_point at{};
        int shown = 0;   // 2.2.1: second looks it has had: four at most, so a chain of them ends
    };
    std::map<std::uint32_t, Heat> g_heat;   // g_lock; not saved (it is about the minutes just gone)
    float HeatOf(std::uint32_t a_id)   // g_lock held
    {
        const auto it = g_heat.find(a_id);
        if (it == g_heat.end()) return 0.0f;
        const float secs = std::chrono::duration<float>(Clock::now() - it->second.at).count();
        return it->second.value * std::exp2(-secs / 600.0f);
    }
    void SetHeat(std::uint32_t a_id, float a_value)   // g_lock held
    {
        if (a_value < 0.2f) {
            g_heat.erase(a_id);
            return;
        }
        auto& heat = g_heat[a_id];
        heat.value = a_value;
        heat.at = Clock::now();
        if (g_heat.size() > 200) {   // the coldest go
            auto coldest = g_heat.begin();
            for (auto it = g_heat.begin(); it != g_heat.end(); ++it) {
                if (HeatOf(it->first) < HeatOf(coldest->first)) coldest = it;
            }
            g_heat.erase(coldest);
        }
    }
    // 2.2.1: a post is worth a second look from its first reaction on (one adds 1). It was 1.2, so a post with a single
    // reaction, as nearly all had, never came back to anyone and nothing ever gathered under it.
    constexpr float kNoticed = 0.7f;
    void ScheduleReactions(float a_seconds);
    void AddHeat(const Line& a_line, float a_amount)   // g_lock held
    {
        if (!a_line.id || !Flag("wcReactAttention")) return;
        const float before = HeatOf(a_line.id), after = before + a_amount;
        SetHeat(a_line.id, after);
        // it is taking off: people notice sooner. 2.2.1: the first reaction gets it a second look too
        if (before < 3.0f && after >= 3.0f) ScheduleReactions(Rand(30.0f, 70.0f));
        else if (before < kNoticed && after >= kNoticed) ScheduleReactions(Rand(60.0f, 120.0f));
    }

    // a_name's reaction on a post: a_emoji (its value from kReactEmojis), or "" to take theirs back; the writer's
    // renown follows the value. g_lock held.
    bool SetReaction(Line& a_line, const std::string& a_name, const std::string& a_emoji)
    {
        const auto* had = ReactOf(a_line, a_name);
        const int old = had ? had->value : 0;
        if ((had ? had->emoji : std::string{}) == a_emoji) return false;
        const int value = a_emoji.empty() ? 0 : EmojiValue(a_emoji).value_or(0);
        const auto key = Util::Lower(a_name);
        std::erase_if(a_line.reacts, [&](const Line::React& r) { return Util::Lower(r.name) == key; });
        if (old > 0) --a_line.likes;
        else if (old < 0) --a_line.dislikes;
        if (!a_emoji.empty()) {
            a_line.reacts.push_back({ a_name, value, a_emoji });
            if (value > 0) ++a_line.likes;
            else if (value < 0) ++a_line.dislikes;
        }
        NoteReceived(a_line, (value > 0) - (old > 0), (value < 0) - (old < 0), 0);
        Credit(a_line, value - old);
        if (!a_emoji.empty() && !had) CountReaction(a_line, a_name, value, a_emoji);   // 2.3.0
        if (!a_emoji.empty() && !had) AddHeat(a_line, a_name.empty() ? 1.5f : 1.0f);
        return true;
    }
    // a_name spends a boost of a_kind from today's hype on the post. g_lock held.
    bool BoostPost(Line& a_line, const std::string& a_name, int a_tier, int a_kind)
    {
        a_kind = std::clamp(a_kind, 0, Flare::BoostCount() - 1);
        const int cost = Flare::BoostCost(a_kind);
        if (!Flare::SpendHype(a_name, a_tier, GameDay(), cost)) return false;
        ++a_line.boosts[a_kind];
        a_line.boostedBy.emplace_back(a_name, a_kind);
        NoteReceived(a_line, 0, 0, cost);
        Credit(a_line, cost / 10);
        Ledger::Count(a_name, "hype_given", cost);   // 2.3.0
        for (const auto& r : Recipients(a_line)) {
            Ledger::Count(r, "hype_got", cost), Ledger::Count(r, "boosts_got");   // (boosts_got, 2.6.4: how often, for quests; hype_got is what it was worth)
            if (a_line.type == "news") continue;
            if (a_kind == Flare::BoostCount() - 1) Ledger::Count(r, "thuum");
            if (std::all_of(std::begin(a_line.boosts), std::begin(a_line.boosts) + Flare::BoostCount(), [](const auto& n) { return n > 0; })) Ledger::Count(r, "full_house");
        }
        AddHeat(a_line, 2.0f + static_cast<float>(a_kind));
        return true;
    }
    json HypeState()   // the player's; g_lock held
    {
        const int tier = PlayerTier();
        return { { "left", Flare::HypeLeft("", tier, GameDay()) }, { "daily", Flare::HypeDaily(tier) } };
    }
    json BoostCatalog()
    {
        json out = json::array();
        for (int k = 0; k < Flare::BoostCount(); ++k) out.push_back({ { "id", Flare::BoostId(k) }, { "name", Flare::BoostName(k) }, { "cost", Flare::BoostCost(k) } });
        return out;
    }
    // The player's panel and card: flare and its effect, renown and standing, the next tier, badges, hype left, what
    // their posts received (today and in all) and their avatar. g_lock held.
    json YouState()
    {
        json you = { { "flare", 0 }, { "badges", json::array() } };
        const int tier = PlayerTier(), renown = Flare::Renown(""), standing = PlayerStanding();
        if (Flag("wcFlare")) {
            you["flare"] = tier;
            const int count = static_cast<int>(std::max<std::size_t>(1, Flare::FxNames(tier).size()));
            you["fx"] = std::clamp(static_cast<int>(Num("wcFlareFx")) - 1, 0, count - 1);
        }
        for (const auto& b : g_playerBadges) you["badges"].push_back(b);
        you["hype"] = HypeState();
        you["renown"] = renown;
        you["score"] = renown + standing;
        you["next"] = Flare::NextNeed(renown + standing);
        you["from"] = tier ? Flare::StandingFor(tier) : 0;
        you["received"] = Flare::ReceivedOf("", GameDay());
        you["avatar"] = Pictures::AvatarOf(Util::PlayerName());
        you["name"] = Util::PlayerName();
        if (const auto mind = Minds::PageOf({}); mind.is_object()) you["status"] = Util::JStr(mind, "status"), you["about"] = Util::JStr(mind, "about");   // 2.7.0
        if (Whereabouts::On()) you["at"] = Whereabouts::For({});   // 2.3.0
        if (auto c = Curses::Mark({}); c.is_object()) you["curse"] = std::move(c);   // 2.4.0
        if (const auto tag = Party::PublicTagOf(Util::PlayerName()); !tag.empty()) you["party"] = tag;   // 2.0.0
        you["ranks"] = Party::PlayerRanks();
        if (auto cos = Shop::Cos(""); !cos.is_null()) you["cos"] = std::move(cos);
        return you;
    }

    // What the page shows under a post: who liked and disliked it ("" = you), the boosts and who gave them. g_lock held.
    json ReactState(const Line& a_line)
    {
        json likes = json::array(), dislikes = json::array(), boosts = json::array(), by = json::array(), myBoosts = json::array();
        int mine = 0;
        std::string myEmoji;
        std::vector<std::pair<std::string, std::vector<std::string>>> emojis;   // in the order first given
        for (const auto& r : a_line.reacts) {
            if (r.value > 0) likes.push_back(r.name);
            else if (r.value < 0) dislikes.push_back(r.name);
            if (r.name.empty()) {
                mine = r.value;
                myEmoji = r.emoji;
            }
            auto it = std::find_if(emojis.begin(), emojis.end(), [&](const auto& e) { return e.first == r.emoji; });
            if (it == emojis.end()) emojis.push_back({ r.emoji, { r.name } });
            else it->second.push_back(r.name);
        }
        json jemojis = json::array();
        for (const auto& [e, who] : emojis) jemojis.push_back({ { "e", e }, { "who", who } });
        for (int k = 0; k < Flare::BoostCount(); ++k) {
            json who = json::array();
            int my = 0;
            for (const auto& [n, kind] : a_line.boostedBy) {
                if (kind != k) continue;
                who.push_back(n);
                if (n.empty()) ++my;
            }
            boosts.push_back(a_line.boosts[k]);
            by.push_back(who);
            myBoosts.push_back(my);
        }
        return { { "id", a_line.id }, { "likes", likes }, { "dislikes", dislikes }, { "boosts", boosts }, { "boostedBy", by }, { "mine", mine },
            { "myEmoji", myEmoji }, { "emojis", jemojis }, { "myBoosts", myBoosts }, { "own", OwnPost(a_line, "") }, { "yours", a_line.player } };
    }
    void PushReacts(const std::vector<json>& a_states)
    {
        auto* host = Hosts::Get();
        if (!host || a_states.empty()) return;
        if (a_states.size() == 1) return host->Call("cbReact", Util::Dump(a_states.front()));
        host->Call("cbReact", Util::Dump(json{ { "all", a_states } }));   // 2.6.1: together: a call each was hundreds as a save loaded
    }

    // ---- Deeds ---------------------------------------------------------------------------------------------------
    // What the player, followers and the channel's people do near the player earns renown, and the Network tells it,
    // with how much: notable foes slain (gathered for a minute, one piece of news per person), quests finished and
    // places cleared (the party shares them), dragon souls (the Dragonborn's alone). Reactions to that news credit
    // whom it is about.
    struct KillDeed
    {
        std::string who;
        std::vector<std::string> foes;
        int renown = 0;
        std::string place;
        Clock::time_point first;
    };
    std::vector<KillDeed> g_kills;
    std::set<RE::FormID> g_clearedSeen;
    std::set<std::string> g_questsDone;

    std::string PlaceName()   // game thread
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* loc = player ? player->GetCurrentLocation() : nullptr;
        return loc && loc->GetName() && *loc->GetName() ? Util::GameText(loc->GetName()) : std::string{};
    }
    std::vector<std::string> PartyNames()   // g_lock held: the followers travelling with the player now
    {
        std::vector<std::string> out;
        for (const auto& m : g_roster) {
            if (m.group == "follower") out.push_back(m.name);
        }
        return out;
    }
    std::string JoinNames(const std::vector<std::string>& a_names)
    {
        std::string out;
        for (std::size_t i = 0; i < a_names.size(); ++i) out += (i == 0 ? "" : i + 1 == a_names.size() ? " and " : ", ") + a_names[i];
        return out;
    }
    std::string WithArticle(const std::string& a_name)
    {
        if (a_name.empty()) return a_name;
        const auto low = Util::Lower(a_name);
        return (std::string_view("aeiou").find(low[0]) != std::string_view::npos ? "an " : "a ") + low;
    }
    // A notable foe and the renown slaying it earns; 0 for anyone else. Dragons are the Dragonborn's (dragon souls);
    // people of the channel are not foes (Hardcore tells of their deaths). Game thread.
    std::pair<std::string, int> FoeOf(RE::Actor* a_victim)
    {
        static constexpr std::pair<const char*, int> kFoes[] = { { "dragon priest", 12 }, { "vampire lord", 8 }, { "centurion", 8 },
            { "werewolf", 6 }, { "giant", 6 }, { "deathlord", 6 }, { "frost troll", 5 }, { "lurker", 5 }, { "scourge", 5 },
            { "spriggan earth mother", 5 }, { "troll", 4 }, { "hagraven", 4 }, { "gargoyle", 4 }, { "spriggan matron", 4 },
            { "briarheart", 4 }, { "master vampire", 4 }, { "nightstalker", 4 }, { "wight lord", 4 }, { "draugr overlord", 4 },
            { "seeker", 3 }, { "bandit chief", 3 }, { "bandit leader", 3 }, { "forsworn shaman", 2 }, { "mammoth", 2 } };
        if (!a_victim || a_victim->IsPlayerRef()) return {};
        const auto name = Util::GameText(a_victim->GetName() ? a_victim->GetName() : "");
        if (name.empty()) return {};
        auto* race = a_victim->GetRace();
        const auto key = Util::Lower(name + " | " + (race && race->GetFullName() ? Util::GameText(race->GetFullName()) : std::string{}));
        if (key.find("dragon") != std::string::npos && key.find("dragon priest") == std::string::npos) return {};
        {
            std::scoped_lock lock(g_lock);
            if (MemberOf(name)) return {};
        }
        auto* base = a_victim->GetActorBase();
        auto* player = RE::PlayerCharacter::GetSingleton();
        for (const auto& [word, renown] : kFoes) {
            if (key.find(word) != std::string::npos) return { base && base->IsUnique() ? name : WithArticle(name), renown };
        }
        if (base && base->IsUnique() && player && a_victim->IsHostileToActor(player)) return { name, 5 };   // a named enemy
        return {};
    }
    // Game thread (TESDeathEvent): a notable foe slain by the player or someone of the channel near them.
    void OnKill(RE::Actor* a_victim, RE::Actor* a_killer)
    {
        if (!a_victim || !a_killer || a_victim == a_killer || !Flag("wcDeeds")) return;
        const auto [foe, renown] = FoeOf(a_victim);
        if (renown <= 0) return;
        const bool byPlayer = a_killer->IsPlayerRef();
        {   // 2.3.0
            const auto name = byPlayer ? std::string{} : Util::GameText(a_killer->GetName() ? a_killer->GetName() : "");
            auto* race = a_victim->GetRace();
            if (byPlayer || (!name.empty() && a_killer->IsPlayerTeammate())) {
                Ledger::Count(name, "foes");
                if (race && race->GetFullName() && Util::Lower(Util::GameText(race->GetFullName())).find("dragon priest") != std::string::npos) Ledger::Count(name, "priests");
            }
        }
        auto who = byPlayer ? Util::PlayerName() : Util::GameText(a_killer->GetName() ? a_killer->GetName() : "");
        if (who.empty()) return;
        const auto place = PlaceName();
        std::scoped_lock lock(g_lock);
        if (!byPlayer) {
            const auto* m = MemberOf(who);
            if (!m || m->group == "divine") return;
            who = m->name;
        }
        for (auto& k : g_kills) {
            if (Util::Lower(k.who) != Util::Lower(who)) continue;
            k.foes.push_back(foe);
            k.renown += renown;
            return;
        }
        g_kills.push_back({ who, { foe }, renown, place, Clock::now() });
        logger::info("World chat: deed: {} slew {} (+{} renown)", who, foe, renown);
    }
    // The Network's news of a deed; each subject gets their renown. Any thread.
    void TellDeed(const std::vector<std::string>& a_subjects, const std::vector<int>& a_renown, const std::string& a_text)
    {
        Line l{ "", a_text, false, "", "", "news" };
        l.subjects = a_subjects;
        {
            std::scoped_lock lock(g_lock);
            for (std::size_t i = 0; i < a_subjects.size() && i < a_renown.size(); ++i) GiveRenown(a_subjects[i], a_renown[i]);
        }
        Post(l);
        AddEvent(a_text);
    }
    // From the clock: slayings gathered for 45 seconds go out as one piece of news per person.
    void FlushKills()
    {
        std::vector<KillDeed> due;
        {
            std::scoped_lock lock(g_lock);
            const auto now = Clock::now();
            for (auto it = g_kills.begin(); it != g_kills.end();) {
                if (now - it->first < 45s) { ++it; continue; }
                due.push_back(std::move(*it));
                it = g_kills.erase(it);
            }
        }
        for (const auto& k : due) {
            std::vector<std::string> foes(k.foes.begin(), k.foes.begin() + std::min<std::size_t>(3, k.foes.size()));
            auto list = JoinNames(foes);
            if (k.foes.size() > 3) list = JoinNames({ foes[0], foes[1] }) + " and " + std::to_string(k.foes.size() - 2) + " more foes";
            TellDeed({ k.who }, { k.renown }, k.who + " slew " + list + (k.place.empty() ? "" : " in " + k.place) + " (+" + std::to_string(k.renown) +
                                                   " renown).");
        }
    }
    // A quest finished or a place cleared: the player and the party with them share it. Any thread.
    void TellPartyDeed(const std::string& a_did, int a_player, int a_party)
    {
        if (!Flag("wcDeeds")) return;
        std::vector<std::string> party;
        {
            std::scoped_lock lock(g_lock);
            party = PartyNames();
        }
        const auto player = Util::PlayerName();
        std::vector<std::string> subjects{ player };
        std::vector<int> renown{ a_player };
        for (const auto& p : party) {
            subjects.push_back(p);
            renown.push_back(a_party);
        }
        TellDeed(subjects, renown, player + " " + a_did + (party.empty() ? "" : " with " + JoinNames(party)) + " (+" + std::to_string(a_player) +
                                       " renown" + (party.empty() ? "" : ", +" + std::to_string(a_party) + " each for the party") + ").");
    }

    class DeedSink : public RE::BSTEventSink<RE::TESDeathEvent>, public RE::BSTEventSink<RE::LocationCleared::Event>
    {
    public:
        static DeedSink* Get()
        {
            static DeedSink sink;
            return &sink;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
        {
            if (a_event && a_event->dead && g_worldReady.load() && On() && a_event->actorDying && a_event->actorKiller) {
                auto* victim = a_event->actorDying->As<RE::Actor>();
                auto* killer = a_event->actorKiller->As<RE::Actor>();
                OnKill(victim, killer);
                CheckLfmKill(victim, killer);
                if (victim && victim->IsDragon()) {   // 2.3.0: for those who were there (yours: the souls you took)
                    std::scoped_lock lock(g_lock);
                    for (const auto& p : PartyNames()) Ledger::Count(p, "dragons");
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::LocationCleared::Event*, RE::BSTEventSource<RE::LocationCleared::Event>*) override
        {
            if (!g_worldReady.load() || !On() || !Flag("wcDeeds")) return RE::BSEventNotifyControl::kContinue;
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* loc = player ? player->GetCurrentLocation() : nullptr;
            if (!loc || !loc->GetName() || !*loc->GetName()) return RE::BSEventNotifyControl::kContinue;
            {
                std::scoped_lock lock(g_lock);
                if (!g_clearedSeen.insert(loc->GetFormID()).second) return RE::BSEventNotifyControl::kContinue;
            }
            const auto name = Util::GameText(loc->GetName());
            logger::info("World chat: deed: {} cleared", name);
            {
                std::scoped_lock lock(g_lock);
                for (const auto& p : PartyNames()) Ledger::Count(p, "dungeons");   // 2.3.0 (yours comes from the game's own count)
            }
            Util::Spawn("WorldChat.cpp:2219 worker", [name]() { TellPartyDeed("cleared " + name, 3, 2); });
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    void RegisterDeedSinks()   // game thread, once
    {
        static bool done = false;
        if (done) return;
        done = true;
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) holder->AddEventSink<RE::TESDeathEvent>(DeedSink::Get());
        if (auto* src = RE::LocationCleared::GetEventSource()) src->AddEventSink(DeedSink::Get());
        logger::info("World chat: deeds are watched (notable foes slain, places cleared)");
    }

    // g_lock held: takes flare emojis out of the messages of writers whose flare is below Resonant.
    void StripFlareEmojis(std::vector<Line>& a_lines)
    {
        for (auto& l : a_lines) {
            if (Flag("wcFlare") && FlareTierOf(l.who) >= kGlyphTier) continue;
            for (const char* code : kFlareEmojis) {
                const std::string tag = std::string(":") + code + ":";
                for (auto at = l.text.find(tag); at != std::string::npos; at = l.text.find(tag)) l.text.erase(at, tag.size());
            }
            l.text = Util::Trim(l.text);
        }
        std::erase_if(a_lines, [](const Line& l) { return l.text.empty() && l.pic.empty(); });
    }

    // ---- 2.2.1: what memes are about ------------------------------------------------------------------------------------
    // Left to itself the model captioned nearly every picture with its light: the descriptions spoke of it, and so did
    // the prompt's own samples ("me vs. this fort's lighting" came back word for word). Each turn it now gets another
    // handful of these to start from, and the last captions, not to be told again.
    std::vector<std::string> MemeIdeas()   // g_lock held
    {
        static const std::vector<std::string> kIdeas = {
            "what they said they would do today against what they are doing", "a petty grudge against a neighbour, told as a great war", "the look they give someone who still owes them gold",
            "their trade's most annoying customer", "an oath they have already broken", "bragging about something nobody asked about", "a complaint to a jarl nobody will read",
            "how others see them against how they see themselves", "waiting for an apology that will never come", "a guard's advice, taken far too seriously",
            "their expression on hearing the price of something", "a rumour about them they do not deny", "the family gathering they are trying to leave", "being the only competent person here",
            "a love letter to a food or a drink", "hearing their own name in the next room", "a very small victory celebrated far too much", "pretending to know what a mage just said",
            "a rival's name and one unkind comparison", "their plan, which has one flaw", "what being brave looked like against what it was", "a skill they claim to have",
            "someone they would not follow into a cave", "a rule of their household or guild and who keeps breaking it", "their face when the bard starts that song again",
            "an adventurer took everything that was not nailed down", "asking a god for one small favour", "the moment they knew they had been tricked", "a warning to whoever borrowed their things",
            "being asked to fetch something at the other end of Skyrim", "a job offer nobody sane would take", "their opinion of another hold and its people", "what they tell their mother they do for a living",
            "a chicken, a goat or a skeever that has it in for them", "a compliment that is really an insult", "their type, and why it is a mistake", "the season's fashion, judged harshly",
            "somebody else's bad decision seen from close by", "surviving a day that was not that hard", "a title they have just given themselves", "acting innocent about something specific",
            "how a dragon attack ruined a perfectly good plan", "what they would do with ten thousand gold", "a question everyone is too polite to ask", "a reply to someone in this chat, by name",
            "saying the quiet part of their faction's politics out loud", "an old joke of their people that outsiders do not get", "a review of an inn, a bed or a healer, in a few words",
            "one thing they will never admit in a tavern", "the last braincell of their party", "a threat so mild it is funny", "being far too old, or too young, for this",
        };
        static std::deque<std::size_t> lately;   // not again for a while
        std::vector<std::size_t> can;
        for (std::size_t i = 0; i < kIdeas.size(); ++i) {
            if (std::find(lately.begin(), lately.end(), i) == lately.end()) can.push_back(i);
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::shuffle(can.begin(), can.end(), rng);
        std::vector<std::string> out;
        for (std::size_t i = 0; i < can.size() && i < 5; ++i) {
            out.push_back(kIdeas[can[i]]);
            lately.push_back(can[i]);
        }
        while (lately.size() > 30) lately.pop_front();
        return out;
    }
    std::vector<std::string> RecentCaptions()   // g_lock held; newest first
    {
        std::vector<std::string> out;
        for (auto it = g_log.rbegin(); it != g_log.rend() && out.size() < 12; ++it) {
            if (!it->cap.empty()) out.push_back(it->cap);
        }
        return out;
    }
    bool AboutTheLight(const std::string& a_text)
    {
        const auto low = Util::Lower(a_text);
        for (const char* w : { "lighting", "light is", "light's", "that light", "this light", "too much shadow", "more light", "good light", "bad light", "the light ", "dim ", "too dark", "darkness", "candlelight", "candle light", "torchlight", "washed out", "overexposed", "blurry", "blurred",
                 "crooked", "camera angle", "bad angle", "the angle", "well-lit", "badly lit", "poorly lit", "half in shadow", "in shadow", "grainy", "exposure", "good side", "firelight", "glow behind", "underexposed" }) {
            if (low.find(w) != std::string::npos) return true;
        }
        return false;
    }
    // One joke about the light or the photo itself is fine, one after another was the trouble: again once none of the
    // last twelve posts with a picture had one. g_lock held.
    bool LightOk()
    {
        int seen = 0;
        for (auto it = g_log.rbegin(); it != g_log.rend() && seen < 12; ++it) {
            if (it->pic.empty()) continue;
            ++seen;
            if (AboutTheLight(it->cap + " " + it->text + " ")) return false;
        }
        return true;
    }
    // What a picture shows, without the sentences about its light and angle (pictures described before 2.2.1 all have them);
    // with a_light, as it was described.
    std::string WhatItShows(const std::string& a_description, bool a_light)
    {
        if (a_light) return a_description;
        std::string out;
        std::size_t from = 0;
        while (from < a_description.size()) {
            auto to = from;
            while (to < a_description.size() && !((a_description[to] == '.' || a_description[to] == '!' || a_description[to] == '?') && (to + 1 == a_description.size() || a_description[to + 1] == ' '))) ++to;
            const auto one = Util::Trim(a_description.substr(from, to + 1 - from));
            if (!one.empty() && !AboutTheLight(one + " ")) out += (out.empty() ? "" : " ") + one;
            from = to + 1;
        }
        return out.empty() ? a_description : out;   // (nothing else in it: as it is)
    }

    // "[pic:id|caption] words" in a message: the writer's own picture of that id becomes the line's picture (one post with
    // pictures a turn, and none its writer posted in the last 40 lines), the caption after "|" goes on it in meme letters
    // and the rest of the message beside it; an unknown id is taken out, and a message left empty dropped. Since 1.15.0
    // a post may carry several of the writer's own pictures (eye pictures and selfies; "[pic:selfie1,selfie3]", or one
    // tag after another): wcPostPicsMin to wcPostPicsMax of them, padded with their newest or trimmed. A meme stays one
    // picture. a_offer: a selfies turn's own list ({who, pictures: [{id, file}]}), whose ids are looked up first and which
    // pads the post. g_lock held.
    void ResolvePictures(std::vector<Line>& a_lines, const std::deque<Line>& a_log, const json& a_offer = json::object())
    {
        bool posted = false;
        const int maxPics = std::clamp(static_cast<int>(Num("wcPostPicsMax")), 1, 6);
        const int minPics = std::clamp(static_cast<int>(Num("wcPostPicsMin")), 1, maxPics);
        const auto offerWho = Util::Lower(Util::JStr(a_offer, "who"));
        std::set<std::string> recent;   // pictures posted in the last 40 lines
        for (std::size_t i = a_log.size() > 40 ? a_log.size() - 40 : 0; i < a_log.size(); ++i) {
            if (!a_log[i].pic.empty()) recent.insert(a_log[i].pic);
            for (const auto& m : a_log[i].more) recent.insert(m);
        }
        // Their own pictures (several may go in one post): eye pictures, selfies, and a selfies turn's "shotN".
        const auto own = [](const std::string& a_id) { return a_id.starts_with("eye") || a_id.starts_with("selfie") || a_id.starts_with("shot"); };
        for (auto& l : a_lines) {
            for (auto at = Util::Lower(l.text).find("[picture:"); at != std::string::npos; at = Util::Lower(l.text).find("[picture:")) {
                const auto end = l.text.find(']', at);   // the history's way of showing one, copied: not a picture
                l.text = Util::Trim(l.text.substr(0, at) + (end == std::string::npos ? std::string{} : l.text.substr(end + 1)));
            }
            for (auto at = Util::Lower(l.text).find("pictures: 1)"); at != std::string::npos; at = std::string::npos) {   // "[3 pictures: 1) ...]"
                const auto open = l.text.rfind('[', at), end = l.text.find(']', at);
                if (open != std::string::npos && end != std::string::npos) l.text = Util::Trim(l.text.substr(0, open) + l.text.substr(end + 1));
            }
            std::vector<std::string> ids;
            std::string caption;
            // "[caption: words]" written beside the tag instead of after its "|" (2.0.0): the caption all the same.
            for (auto at = Util::Lower(l.text).find("[caption"); at != std::string::npos; at = Util::Lower(l.text).find("[caption")) {
                const auto end = l.text.find(']', at);
                if (end == std::string::npos) break;
                auto inside = l.text.substr(at + 8, end - at - 8);
                while (!inside.empty() && (inside.front() == ':' || inside.front() == '=' || inside.front() == '-' || inside.front() == ' ')) inside.erase(0, 1);
                inside = Util::Trim(inside);
                if (inside.size() >= 2 && (inside.front() == '"' || inside.front() == '\'') && inside.back() == inside.front()) inside = Util::Trim(inside.substr(1, inside.size() - 2));
                if (caption.empty()) caption = inside;
                l.text = Util::Trim(Util::Trim(l.text.substr(0, at)) + " " + Util::Trim(l.text.substr(end + 1)));
            }
            for (auto at = Util::Lower(l.text).find("[pic:"); at != std::string::npos; at = Util::Lower(l.text).find("[pic:")) {
                const auto end = l.text.find(']', at);
                if (end == std::string::npos) break;
                auto inside = Util::Trim(l.text.substr(at + 5, end - at - 5));
                if (const auto bar = inside.find('|'); bar != std::string::npos) {
                    if (caption.empty()) {
                        caption = Util::Trim(inside.substr(bar + 1));
                        if (caption.size() >= 2 && (caption.front() == '"' || caption.front() == '\'') && caption.back() == caption.front())
                            caption = Util::Trim(caption.substr(1, caption.size() - 2));
                        // 2.0.0: picture ids written into the caption ("shot1, Florentius moment") come out of it
                        for (bool again = true; again;) {
                            again = false;
                            const auto lower = Util::Lower(caption);
                            for (const char* p : { "shot", "selfie", "eye" }) {
                                if (!lower.starts_with(p)) continue;
                                std::size_t k = std::strlen(p);
                                while (k < caption.size() && std::isdigit(static_cast<unsigned char>(caption[k]))) ++k;
                                if (k == std::strlen(p) || (k < caption.size() && caption[k] != ',' && caption[k] != ' ' && caption[k] != ';')) continue;
                                while (k < caption.size() && (caption[k] == ',' || caption[k] == ' ' || caption[k] == ';')) ++k;
                                caption = caption.substr(k);
                                again = true;
                                break;
                            }
                        }
                    }
                    inside = Util::Trim(inside.substr(0, bar));
                }
                for (auto& c : inside) {
                    if (c == ';' || c == ' ') c = ',';
                }
                std::size_t from = 0;
                while (from <= inside.size()) {
                    const auto comma = inside.find(',', from);
                    const auto id = Util::Lower(Util::Trim(inside.substr(from, comma == std::string::npos ? std::string::npos : comma - from)));
                    if (!id.empty()) ids.push_back(id);
                    if (comma == std::string::npos) break;
                    from = comma + 1;
                }
                l.text = Util::Trim(Util::Trim(l.text.substr(0, at)) + " " + Util::Trim(l.text.substr(end + 1)));
            }
            const bool offered = !offerWho.empty() && Util::Lower(l.who) == offerWho;
            if (ids.empty() && !(offered && !posted)) continue;
            const auto words = l.text;
            // Their pictures by id: the turn's own list first (a selfies turn), then all of theirs.
            std::vector<std::pair<std::string, std::string>> theirs;   // id, file, in the order to pad from
            if (offered) {
                for (const auto& p : a_offer.value("pictures", json::array())) theirs.emplace_back(Util::Lower(Util::JStr(p, "id")), Util::JStr(p, "file"));
            }
            if (Flag("wcPictures")) {
                for (const auto& p : Pictures::Of(l.who)) theirs.emplace_back(p.id, p.file);
            }
            std::vector<std::pair<std::string, std::string>> chosen;
            const auto taken = [&](const std::string& a_file) {
                return recent.contains(a_file) || std::any_of(chosen.begin(), chosen.end(), [&](const auto& c) { return c.second == a_file; });
            };
            if (!posted && Flag("wcPictures")) {
                for (const auto& id : ids) {
                    for (const auto& [pid, file] : theirs) {
                        if (pid == id && !file.empty() && !taken(file)) {
                            chosen.emplace_back(pid, file);
                            break;
                        }
                    }
                }
                const bool isOwn = chosen.empty() ? offered : own(chosen.front().first);
                if (!chosen.empty() && !isOwn) {
                    chosen.resize(1);   // a meme: one picture
                } else if (isOwn) {
                    std::erase_if(chosen, [&](const auto& c) { return !own(c.first); });
                    if (static_cast<int>(chosen.size()) > maxPics) chosen.resize(maxPics);
                    // Too few: the turn's own list first, then their newest of the same kind (selfies with selfies).
                    const bool eyes = !chosen.empty() && chosen.front().first.starts_with("eye");
                    for (const auto& [pid, file] : theirs) {
                        if (static_cast<int>(chosen.size()) >= minPics) break;
                        if (file.empty() || taken(file)) continue;
                        if (offered ? !pid.starts_with("shot") : !pid.starts_with(eyes ? "eye" : "selfie")) continue;
                        chosen.emplace_back(pid, file);
                    }
                }
            }
            if (chosen.empty()) {
                l.text = Util::Trim(words + (caption.empty() ? "" : " " + caption));   // no picture: its words stay
                continue;
            }
            l.pic = chosen.front().second;
            l.more.clear();
            for (std::size_t i = 1; i < chosen.size(); ++i) l.more.push_back(chosen[i].second);
            if (!caption.empty() && AboutTheLight(caption + " ") && !LightOk()) {   // 2.2.1: no caption rather than that joke again so soon
                logger::info("World chat: {}'s caption \"{}\" is about the light again: left out", l.who, caption);
                caption.clear();
            }
            // 2.8.9: NPC shares of SkyTube shorts and SkyBook uploads always carry their clickable canonical hyperlink
            const auto slugOf = [](const std::string& a_s) {
                std::string out;
                for (const unsigned char c : a_s) {
                    if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
                    else if (!out.empty() && out.back() != '-') out.push_back('-');
                }
                while (!out.empty() && out.back() == '-') out.pop_back();
                return out;
            };
            const auto lowWords = Util::Lower(words);
            const bool hasSkyLink = lowWords.find("skyrim.net/") != std::string::npos;
            if (l.pic.starts_with("short_") && l.pic.ends_with(".jpg") && l.pic.size() > 10) {
                const std::string sid = l.pic.substr(6, l.pic.size() - 10);
                const std::string link = "http://skyrim.net/skytube/" + sid;
                l.cap.clear();   // never slap a meme CAPTION bar on a SkyTube short share
                l.pic.clear();   // let the clickable SkyTube video preview card (thumb + play button) serve as the preview
                l.more.clear();
                l.text = hasSkyLink ? words : (words.empty() ? link : (words + " " + link));
            } else {
                l.cap = caption;
                const std::string leaf = [&] {
                    const auto sl = l.pic.rfind('/');
                    return sl == std::string::npos ? l.pic : l.pic.substr(sl + 1);
                }();
                const bool isUpload = leaf.starts_with("selfie_") || leaf.starts_with("photo_") || leaf.starts_with("eye_");
                if (isUpload && !hasSkyLink && !l.who.empty()) {
                    const std::string sl = slugOf(l.who);
                    if (!sl.empty()) {
                        const std::string link = "http://skyrim.net/skybook/" + sl + "/photo/" + leaf;
                        l.text = words.empty() ? link : (words + " " + link);
                    } else {
                        l.text = words;
                    }
                } else {
                    l.text = words;
                }
            }
            posted = true;
            logger::info("World chat: {} posts {} ({}){}", l.who, chosen.size() == 1 ? std::string("a picture") : std::to_string(chosen.size()) + " pictures",
                [&] { std::string idsText; for (const auto& c : chosen) idsText += (idsText.empty() ? "" : ", ") + c.first; return idsText; }(),
                words.empty() ? "" : " with words beside it");
        }
        std::erase_if(a_lines, [](const Line& l) { return l.text.empty() && l.pic.empty(); });
    }

    // ---- pacing ---------------------------------------------------------------------------------------------------
    bool Names(const std::string& a_lowerText, const std::string& a_name);

    // n lines over a_total seconds: n+1 random intervals (before each line, then after the last until the next turn),
    // each between a fifth and nearly twice the average, that add up to a_total. With a_quickFirst the first is short:
    // an answer to you starts soon.
    std::vector<float> RandomGaps(std::size_t a_lines, float a_total, bool a_quickFirst, float a_min)
    {
        std::vector<float> w;
        for (std::size_t i = 0; i <= a_lines; ++i) w.push_back(Rand(0.2f, 1.8f));
        if (a_quickFirst) w[0] = Rand(0.04f, 0.2f);
        float sum = 0.0f;
        for (const float x : w) sum += x;
        std::vector<float> gaps;
        for (const float x : w) gaps.push_back(std::max(a_min, a_total * x / sum));
        return gaps;
    }

    // 2.7.0 (wcMerge): how much one turn does at once. 0: a turn for everything, as before. 1: news, ads and the gods' words
    // ride along with the next talk. 2: and a talk is a stretch of wcThreadLines messages that answer each other.
    int Merge()
    {
        const auto v = Config::Get("wcMerge");
        const auto s = v.is_string() ? v.get<std::string>() : std::string("full");
        return s == "off" ? 0 : s == "jobs" ? 1 : 2;
    }
    bool Talk(const std::string& a_kind) { return a_kind == "ambient" || a_kind == "followup" || a_kind == "event"; }
    // What is left of the talk is not posted: you wrote, or something has happened. Whoever is typing theirs already posts it.
    // a_least: only when so many seconds of it are left. g_lock held. False: it goes on.
    bool CutTalk(float a_least)
    {
        Clock::time_point last{};
        for (const auto& p : g_posting) if (p.line.key) last = std::max(last, p.at);
        if (last == Clock::time_point{}) return true;
        if (last - Clock::now() < Seconds(a_least)) return false;
        const auto goes = [](const Pending& p) { return p.line.key && !p.typed && p.held == Clock::time_point{}; };
        for (const auto& p : g_posting) if (goes(p)) Slate::NotWritten(p.line.who);
        const auto cut = std::erase_if(g_posting, goes);
        if (cut) logger::info("World chat: {} message(s) of the talk are left out: there is something newer", cut);
        g_followupAt.reset();
        return true;
    }

    // The answers' timer (wcReplyCooldown): seconds an answer turn's lines are spread over, before more answers may come.
    float ReplyCooldown() { return std::max(0.0f, Num("wcReplyCooldown")); }

    // How soon a new topic gets its answer: a part of the answers' timer.
    Clock::duration AnswerDelay()
    {
        const float c = ReplyCooldown();
        return std::chrono::duration_cast<Clock::duration>(Seconds(c > 0.0f ? Rand(0.1f, 0.35f) * c + Rand(1.0f, 3.0f) : Rand(1.0f, 3.0f)));
    }

    bool InitialKind(const std::string& a_kind)
    {
        return a_kind == "ambient" || a_kind == "news" || a_kind == "divine" || a_kind == "ad" || a_kind == "npcwhisper" || a_kind == "asked" || a_kind == "selfies" || a_kind == "entry";
    }

    // Caller holds g_lock.
    void Enqueue(Pending a_p)
    {
        if (!a_p.line.who.empty() && a_p.line.type != "system") {   // the writer takes the slate out before (1.14.0; 2.0.3: as long as typing it takes them)
            Slate::Writes(a_p.line.who, a_p.at, a_p.line.text, a_p.line.pic.empty() ? 0 : 1 + static_cast<int>(a_p.line.more.size()));
        }
        const auto at = std::upper_bound(g_posting.begin(), g_posting.end(), a_p.at, [](const Clock::time_point& t, const Pending& p) { return t < p.at; });
        g_posting.insert(at, std::move(a_p));
    }

    // A turn's lines into the queue. Caller holds g_lock.
    void QueueLines(std::vector<Line>& a_lines, const std::string& a_kind, bool a_thread = false, bool a_rides = false, bool a_direct = false)
    {
        if (a_lines.empty()) return;
        const auto now = Clock::now();
        const auto secs = [](float s) { return std::chrono::duration_cast<Clock::duration>(Seconds(s)); };
        std::vector<Clock::time_point> times;
        Clock::duration tail{};
        const bool immediate = (a_kind == "whisper") || (a_kind == "player" && a_direct);
        const auto spread = [&](float a_total, bool a_quickFirst, float a_min) {
            const auto gaps = RandomGaps(a_lines.size(), a_total, a_quickFirst, a_min);
            auto at = now;
            for (std::size_t i = 0; i < a_lines.size(); ++i) {
                at += secs(gaps[i]);
                times.push_back(at);
            }
            tail = secs(gaps.back());
        };
        if (immediate) {
            // 2.8.7: direct player whisper, quote-reply, or @<name> mention -> respond immediately as soon as generated
            auto at = now;
            for (std::size_t i = 0; i < a_lines.size(); ++i) {
                times.push_back(at);
                at += 250ms;
            }
            tail = secs(Rand(1.0f, 2.5f));
        } else if (a_kind == "ambient") {
            // New topics: at random intervals that add up to the time until the next idle turn.
            float period = g_nextAmbient == Clock::time_point::max() ? 120.0f
                               : std::chrono::duration<float>(g_nextAmbient - now).count();
            if (a_thread) period = std::min(period, 35.0f * static_cast<float>(a_lines.size()));   // 2.7.0: people who answer each other don't take minutes for it
            spread(std::max(period, 20.0f + 10.0f * static_cast<float>(a_lines.size())), false, 3.0f);
        } else if (a_kind == "npcwhisper") {
            // An NPC-to-NPC or unsolicited NPC whisper, typed at natural pace.
            auto at = now + std::chrono::duration_cast<Clock::duration>(Seconds(Rand(1.0f, 3.0f)));
            for (const auto& l : a_lines) {
                times.push_back(at);
                at += std::chrono::duration_cast<Clock::duration>(Seconds(std::min(6.0f, 1.2f + 0.035f * static_cast<float>(l.text.size())) / Slate::TypeSpeed() + Rand(0.5f, 3.5f)));
            }
        } else if (a_rides && a_lines.size() == 1) {   // 2.7.0: somewhere among the talk's first messages
            times.push_back(now + secs(a_kind == "news" ? Rand(4.0f, 25.0f) : Rand(10.0f, 60.0f)));
        } else if (InitialKind(a_kind) && a_lines.size() == 1) {
            // News, a Prince, an ad: one line, soon.
            times.push_back(now + secs(Rand(1.0f, 3.0f)));
        } else if (const float c = ReplyCooldown() * (a_thread ? std::max(1.0f, static_cast<float>(a_lines.size()) / 3.0f) : 1.0f); c > 0.0f) {
            // Answers: at random intervals that add up to the answers' timer; an answer to you or to news starts soon.
            spread(c, a_kind == "player" || a_kind == "event", 2.5f);
        } else {
            // Answers as soon as written: a second or so apart.
            auto at = now;
            for (std::size_t i = 0; i < a_lines.size(); ++i) {
                at += secs(Rand(0.5f, 1.5f));
                times.push_back(at);
            }
            tail = secs(Rand(1.0f, 3.0f));
        }
        for (std::size_t i = 0; i < a_lines.size(); ++i) {
            const bool last = i + 1 == a_lines.size();
            Pending p{ times[i], std::move(a_lines[i]), a_kind, InitialKind(a_kind), last, last ? tail : Clock::duration{} };
            p.instant = immediate;
            Enqueue(std::move(p));
        }
    }

    // Whether a posted line calls someone of the channel out (by @name or by name), other than its writer and you.
    bool CallsOut(const Line& a_line)
    {
        const auto text = Util::Lower(a_line.text);
        const auto player = Util::Lower(Util::PlayerName());
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_roster) {
            const auto key = Util::Lower(m.name);
            if (key != Util::Lower(a_line.who) && key != player && !g_dead.contains(key) && Names(text, m.name)) return true;
        }
        return false;
    }

    // After a line is posted: whether someone answers. A new topic gets a chance of its own (most when it calls someone
    // out or is news or a Prince's word); an answer's last line lets the talk go on, less with each follow-up.
    void AfterPosted(const Pending& a_p, Clock::time_point a_now)
    {
        if (a_p.kind == "whisper" || a_p.kind == "npcwhisper" || (!a_p.initial && !a_p.last)) return;
        if (a_p.line.key && !a_p.last) return;   // 2.7.0: the answers to it are in the same talk
        const bool calledOut = CallsOut(a_p.line);
        std::scoped_lock lock(g_lock);
        if (g_hostAsk && a_now - g_hostAsk->at < 4min && a_p.last) {   // 2.7.1: somebody asked for the host: they do not wait for the dice
            g_followupAt = a_now + std::max(a_p.tail, Clock::duration(Seconds(Rand(4.0f, 12.0f))));
            g_followups = std::max(1, g_followups);
            return;
        }
        if (a_p.line.key) {   // the talk is over; now and then it goes on, most of all when its last words call somebody
            if (g_followupAt) return;
            if (a_p.initial) g_followups = 0;
            float chance = Num("wcMomentum") / 100.0f * std::pow(0.6f, static_cast<float>(g_followups + 1));
            if (calledOut) chance = std::max(chance, 0.5f);
            if (g_followups < 3 && Rand(0.0f, 1.0f) < chance) g_followupAt = a_now + std::max(a_p.initial ? AnswerDelay() : a_p.tail, AnswerDelay()), ++g_followups;
            return;
        }
        if (a_p.initial) {
            if (g_followupAt) return;   // an answer is already on its way
            g_followups = 0;
            float chance = Num("wcMomentum") / 100.0f;
            if (a_p.kind == "news" || a_p.kind == "divine") chance = std::max(chance, 0.7f);
            if (calledOut) chance = std::max(chance, 0.8f);
            if (Merge() == 2 && a_p.kind != "selfies") chance *= 0.45f;   // 2.7.0: the next talk sees it too, and takes it up when it is worth it
            if (Rand(0.0f, 1.0f) < chance) {
                g_followupAt = a_now + AnswerDelay();
                ++g_followups;
            }
            return;
        }
        if (a_p.kind != "followup") g_followups = 0;
        float chance = Num("wcMomentum") / 100.0f * std::pow(0.6f, static_cast<float>(g_followups));
        if (calledOut) chance = std::max(chance, 0.6f);
        if (g_followups < 4 && Rand(0.0f, 1.0f) < chance) {
            g_followupAt = a_now + a_p.tail;   // the rest of the answers' time
            ++g_followups;
        } else {
            g_followupAt.reset();
        }
    }

    // ---- a turn ------------------------------------------------------------------------------------------------
    void Finish(bool a_ok)
    {
        std::scoped_lock lock(g_lock);
        g_busy = false;
        g_lastAnswerAt = Clock::now();
        if (!a_ok) g_nextAmbient = Clock::now() + 2min;
    }

    // Game thread: what the template needs, from the game and the chat as they are now.
    // Whether a text names someone: the whole name, or a first name of four letters or more as a word of its own.
    // Who writes this turn. Left to itself the model keeps the same few people talking (the busiest of the last lines,
    // or the famous names with their catchphrases), so Oculory picks: whoever the player's line or the event names,
    // or whoever the last line addresses (else one of the last writers to answer it), then people who have not
    // written in the last 12 lines, from the whole channel, the Princes and the Divines seldom. Caller holds g_lock.
    std::vector<std::string> PickSpeakers(const std::string& a_kind, const std::string& a_text, std::size_t a_count)
    {
        std::vector<std::string> out;
        if (a_kind != "player" && a_kind != "event" && a_kind != "followup" && a_kind != "ambient" && a_kind != "news") return out;
        const auto player = Util::Lower(Util::PlayerName());
        // the dead are out at once: the roster drops them only at its next rebuild, and a death's own turn comes first
        const auto has = [&](const std::string& a_name) {
            return g_dead.contains(Util::Lower(a_name)) ||
                   std::any_of(out.begin(), out.end(), [&](const std::string& o) { return Util::Lower(o) == Util::Lower(a_name); });
        };
        // 2.1.4: nobody asleep or out of it writes (a name or a reply to them waits until they can)
        int awayCount = 0;
        const auto away = [&](const Member& a_m) {
            const char* why = AwayWhy(a_m);
            if (why && awayCount++ < 4) logger::debug("World chat: {} can't write now ({})", a_m.name, why);
            return why != nullptr;
        };
        std::vector<std::string> recent;   // lowercase, oldest first
        for (std::size_t i = g_log.size() > 12 ? g_log.size() - 12 : 0; i < g_log.size(); ++i) {
            if (!g_log[i].who.empty() && Util::Lower(g_log[i].who) != player) recent.push_back(Util::Lower(g_log[i].who));
        }
        if (a_kind == "news") {   // whom the news is about: people of flesh and blood not in the last news either
            for (std::size_t i = g_log.size() > 40 ? g_log.size() - 40 : 0; i < g_log.size(); ++i) {
                if (g_log[i].type != "news") continue;
                const auto text = Util::Lower(g_log[i].text);
                for (const auto& m : g_roster) {
                    if (Names(text, m.name)) recent.push_back(Util::Lower(m.name));
                }
            }
            a_count = 2;
        }
        if (a_kind == "player" || a_kind == "event") {
            const auto text = Util::Lower(a_text);
            for (const auto& m : g_roster) {
                if (out.size() >= 2) break;
                if (Names(text, m.name) && !has(m.name) && !away(m)) out.push_back(m.name);
            }
        } else if (a_kind == "followup" && !g_log.empty()) {
            const auto& last = g_log.back();
            const auto text = Util::Lower(last.text);
            for (const auto& m : g_roster) {   // whoever the last line names (news included), alive
                if (Util::Lower(m.name) != Util::Lower(last.who) && Names(text, m.name) && !has(m.name) && !away(m)) {
                    out.push_back(m.name);
                    break;
                }
            }
            if (out.empty() && !last.who.empty() && Util::Lower(last.who) != player) {   // one of the writers before it answers
                std::string best;
                long fewest = 1000;
                for (std::size_t i = g_log.size() > 4 ? g_log.size() - 4 : 0; i + 1 < g_log.size(); ++i) {
                    const auto who = Util::Lower(g_log[i].who);
                    if (who.empty() || who == player || who == Util::Lower(last.who)) continue;
                    const auto n = std::count(recent.begin(), recent.end(), who);
                    if (n < fewest) {
                        fewest = static_cast<long>(n);
                        best = g_log[i].who;
                    }
                }
                for (const auto& m : g_roster) {
                    if (!best.empty() && Util::Lower(m.name) == Util::Lower(best) && !has(m.name) && !away(m)) out.push_back(m.name);
                }
            }
        }
        std::vector<const Member*> pool;
        std::vector<double> weights;
        for (const auto& m : g_roster) {
            const auto key = Util::Lower(m.name);
            if (key == player || has(m.name) || std::find(recent.begin(), recent.end(), key) != recent.end()) continue;
            pool.push_back(&m);
            if (a_kind == "news") {   // 2.0.0: news is about people whose doings matter to others: courts and factions first
                const auto& g = m.group;
                weights.push_back(g == "court" ? 3.0 : g == "faction" || g == "legend" ? 2.5 : g == "notable" ? 2.0 : g == "questgiver" ? 1.5 : g == "follower" ? 1.0 : g == "divine" ? 0.5 : 0.6);   // the gods' deeds now and then
            } else {
                weights.push_back(m.group == "divine" ? 0.15 : Minds::Drive(m.name, "speak"));   // 2.7.0: whoever has something going writes more
            }
        }
        thread_local std::mt19937 rng{ std::random_device{}() };
        while (out.size() < a_count && !pool.empty()) {
            std::discrete_distribution<std::size_t> d(weights.begin(), weights.end());
            const auto i = d(rng);
            if (a_kind == "news" || !away(*pool[i])) out.push_back(pool[i]->name);   // news is about them, not by them
            pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(i));
            weights.erase(weights.begin() + static_cast<std::ptrdiff_t>(i));
        }
        return out;
    }

    // ---- 2.1.4: who knows whom -----------------------------------------------------------------------------------
    // The writers of a turn and how well each knows the people around the talk (the other writers, the player's party,
    // those near the player, the last writers, whoever the talk names). Before, every writer could be anyone's old
    // friend: someone far away wrote as if travelling with the player's companions, about one of them they had never
    // met. Ties, weakest first:
    //  - a stranger (never met; near each other right now is said, nothing more)
    //  - known by reputation: a jarl or someone of a court, a legend
    //  - known from World chat only: replied to, named, reacted to or whispered with in the channel
    //  - known in person: a relationship the game gives them (friends, acquaintances, rivals, enemies), the same guild or
    //    order (its badge), the same town, travelling together with the player, or met in SkyrimNet's own memory (shared
    //    events, added off the game thread: Familiarize)
    //  - close: family (the game's association: brother, wife...) or a lover
    enum Tie : int { kStranger = 0, kReputation = 1, kOnline = 2, kInPerson = 3, kClose = 4 };

    RE::BGSLocation* TownOf(RE::BGSLocation* a_loc) { return Familiarity::TownOf(a_loc); }
    std::string PlaceName(RE::BGSLocation* a_loc)
    {
        const char* n = a_loc ? a_loc->GetName() : nullptr;
        return n && *n ? Util::GameText(n) : std::string{};
    }

    // How a knows b by the game's own records: its relationship (and association) between their NPCs, the word for what
    // b is to a ("brother"). Game thread.
    std::pair<Tie, std::string> GameTie(RE::TESNPC* a_npc, RE::TESNPC* b_npc)
    {
        const auto [level, how] = Familiarity::GameTie(a_npc, b_npc);
        return { static_cast<Tie>(level), how };
    }

    // Game thread, g_lock held: the familiarity of a_writers with the others around this talk, for Familiarize to finish
    // off the game thread: { people: [{name, fid}], writers: [{name, where, with_player, ties: {name: [tie, how]}}] }.
    json KnowsWhom(const std::vector<std::string>& a_writers, const std::vector<std::string>& a_extra)
    {
        const auto player = Util::Lower(Util::PlayerName());
        std::vector<std::string> others;
        const auto addOther = [&](const std::string& a_name) {
            const auto key = Util::Lower(a_name);
            if (a_name.empty() || key == player || others.size() >= 16) return;
            if (std::any_of(others.begin(), others.end(), [&](const std::string& o) { return Util::Lower(o) == key; })) return;
            others.push_back(a_name);
        };
        for (const auto& w : a_writers) addOther(w);
        for (const auto& e : a_extra) addOther(e);
        for (const auto& f : g_followers) addOther(f.name);
        for (std::size_t i = 0; i < g_nearby.size() && i < 6; ++i) addOther(g_nearby[i]);
        for (std::size_t i = g_log.size(); i > 0 && i + 12 > g_log.size(); --i) {
            const auto& l = g_log[i - 1];
            if (!l.player && !l.who.empty()) addOther(l.who);
        }
        for (std::size_t i = g_log.size(); i > 0 && i + 3 > g_log.size(); --i) {   // whoever the last lines name
            const auto low = Util::Lower(g_log[i - 1].text + " " + g_log[i - 1].cap);
            for (const auto& m : g_roster) {
                if (m.group != "divine" && Names(low, m.name)) addOther(m.name);
            }
        }
        struct P
        {
            std::string name, group, badge;
            RE::TESNPC* npc = nullptr;
            RE::Actor* actor = nullptr;
            RE::BGSLocation* town = nullptr;
            bool withPlayer = false;
        };
        const auto lookup = [&](const std::string& a_name) {
            P p;
            p.name = a_name;
            const auto key = Util::Lower(a_name);
            RE::FormID base = 0, ref = 0;
            for (const auto& f : g_followers) {
                if (Util::Lower(f.name) == key) base = f.base, ref = f.ref, p.withPlayer = true, p.group = f.group;
            }
            if (const auto* m = MemberOf(a_name)) {
                if (!base) base = m->base;
                if (p.group.empty()) p.group = m->group;
                p.badge = BadgeFor(*m);
            }
            if (!base) {
                if (const auto it = g_uniqueByName.find(key); it != g_uniqueByName.end()) base = it->second;
            }
            p.npc = base ? RE::TESForm::LookupByID<RE::TESNPC>(base) : nullptr;
            if (ref) p.actor = RE::TESForm::LookupByID<RE::Actor>(ref);
            if (!p.actor && p.npc && p.npc->IsUnique()) p.actor = p.npc->GetUniqueActor();
            if (p.actor) p.town = TownOf(p.actor->GetEditorLocation());
            if (std::any_of(g_nearby.begin(), g_nearby.end(), [&](const std::string& n) { return Util::Lower(n) == key; })) p.withPlayer = true;
            return p;
        };
        std::vector<P> people;
        for (const auto& o : others) people.push_back(lookup(o));
        // the channel's own ties: replies, names, reactions and whispers between two of them (the last 60 lines)
        std::set<std::pair<std::string, std::string>> online;
        const auto pairKey = [](std::string a, std::string b) {
            a = Util::Lower(a), b = Util::Lower(b);
            return a < b ? std::make_pair(a, b) : std::make_pair(b, a);
        };
        for (std::size_t i = g_log.size() > 60 ? g_log.size() - 60 : 0; i < g_log.size(); ++i) {
            const auto& l = g_log[i];
            if (l.player || l.who.empty()) continue;
            const auto low = Util::Lower(l.text + " " + l.cap);
            for (const auto& p : people) {
                if (Util::Lower(p.name) == Util::Lower(l.who)) continue;
                if (Names(low, p.name) || Util::Lower(l.reWho) == Util::Lower(p.name)) online.insert(pairKey(l.who, p.name));
                for (const auto& r : l.reacts) {
                    if (!r.name.empty() && Util::Lower(r.name) == Util::Lower(p.name)) online.insert(pairKey(l.who, p.name));
                }
            }
        }
        for (const auto& w : g_whispers) {
            if (!w.player && !w.who.empty() && !w.with.empty()) online.insert(pairKey(w.who, w.with));
        }
        json out = { { "people", json::array() }, { "writers", json::array() } };
        for (const auto& p : people) {
            if (p.actor) out["people"].push_back({ { "name", p.name }, { "fid", p.actor->GetFormID() } });
        }
        if (Whereabouts::On()) {   // the others whose page tells everybody where they are
            json seen = json::array();
            for (const auto& p : people) {
                if (seen.size() >= 6 || p.group == "divine" || p.withPlayer || Whereabouts::ShareOf(p.name) != "public") continue;
                if (std::any_of(a_writers.begin(), a_writers.end(), [&](const std::string& n) { return Util::Lower(n) == Util::Lower(p.name); })) continue;
                if (const auto at = Whereabouts::PlaceOf(p.name); !at.empty()) seen.push_back(p.name + " (" + at + ")");
            }
            out["seen"] = seen;
        }
        const auto catalog = Flare::BadgeCatalog();
        for (const auto& wname : a_writers) {
            const auto it = std::find_if(people.begin(), people.end(), [&](const P& x) { return Util::Lower(x.name) == Util::Lower(wname); });
            if (it == people.end()) continue;
            const P& w = *it;
            std::string where;
            if (w.actor) {
                auto* loc = w.actor->GetCurrentLocation();
                if (!loc) loc = w.actor->GetEditorLocation();
                where = PlaceName(loc);
                if (const auto town = PlaceName(TownOf(loc)); !town.empty() && town != where) where += ", " + town;
            }
            // 2.3.0: one model writes for all of them, so what one's line says all of them know: a place that is kept to oneself
            // is not in it unless they are the only one who writes.
            std::string whereNote;
            if (Whereabouts::On() && w.group != "divine") {
                const auto share = Whereabouts::ShareOf(w.name);
                if (share == "private" && a_writers.size() > 1) where.clear();
                if (share == "public") {
                    whereNote = where.empty() ? "" : "their page shows it to everyone";
                } else if (share == "private") {
                    whereNote = "they show nobody where they are, and do not say";
                } else if (!where.empty()) {
                    std::string knows;
                    for (const auto& o : people) {
                        if (&o != &w && Whereabouts::Shown(w.name, o.name)) knows += (knows.empty() ? "" : ", ") + o.name;
                    }
                    whereNote = "their page shows it to friends only" + (knows.empty() ? std::string(": nobody else here knows") : ": here only " + knows + " may know");
                }
            }
            json ties = json::object();
            for (const auto& o : people) {
                if (&o == &w) continue;
                auto [tie, how] = GameTie(w.npc, o.npc);
                auto back = GameTie(o.npc, w.npc).second;
                const auto upgrade = [&](Tie a_tie, const std::string& a_how) {
                    if (a_tie > tie) tie = a_tie, how = a_how, back = a_how;
                };
                if (!w.badge.empty() && w.badge == o.badge) {
                    const auto label = catalog.contains(w.badge) ? catalog[w.badge].value("label", w.badge) : w.badge;
                    upgrade(kInPerson, "fellow " + label);
                }
                if (w.town && w.town == o.town) upgrade(kInPerson, "both of " + PlaceName(w.town));
                if (tie > kStranger) Familiarity::SetGame(w.name, o.name, tie, how, back);   // 2.1.4: kept (Who knows whom)
                if (w.withPlayer && o.withPlayer && w.group == "follower" && o.group == "follower") upgrade(kInPerson, "travelling together with " + Util::PlayerName());
                if (online.contains(pairKey(w.name, o.name))) upgrade(kOnline, "World chat only");
                if (const auto kept = Familiarity::Get(w.name, o.name); kept.level > kStranger && kept.level >= tie) tie = static_cast<Tie>(kept.level), how = kept.how;   // what has happened between them (and SkyBook friends)
                if (o.group == "court" || o.group == "legend") upgrade(kReputation, "by reputation");
                if (tie == kStranger && w.withPlayer && o.withPlayer) how = "near them right now";
                ties[o.name] = json::array({ static_cast<int>(tie), how });
            }
            out["writers"].push_back({ { "name", w.name }, { "where", where }, { "where_note", whereNote }, { "with_player", w.withPlayer }, { "ties", ties },
                { "friend_of_player", Friends::On() && Friends::Are({}, w.name) } });   // 2.1.4
        }
        return out;
    }

    // Off the game thread: SkyrimNet's memory of who has been in the same events (they met in person), then the
    // familiarity grouped for the prompt (writers_info).
    void Familiarize(json& a_ctx)
    {
        if (!a_ctx.contains("familiarity")) return;
        json fam = std::move(a_ctx["familiarity"]);
        a_ctx.erase("familiarity");
        std::map<std::uint32_t, std::string> byFid;
        std::string csv;
        for (const auto& p : fam.value("people", json::array())) {
            const auto fid = p.value("fid", 0u);
            if (!fid) continue;
            byFid[fid] = p.value("name", std::string{});
            csv += (csv.empty() ? "" : ",") + std::to_string(fid);
        }
        std::map<std::pair<std::string, std::string>, int> met;
        if (PublicGetEventPairCounts && byFid.size() >= 2) {
            try {
                const auto res = json::parse(PublicGetEventPairCounts(csv.c_str(), 1));
                for (const auto& r : res) {
                    const auto a = byFid.find(r.value("formId1", 0u)), b = byFid.find(r.value("formId2", 0u));
                    if (a == byFid.end() || b == byFid.end()) continue;
                    const int n = r.value("sharedEvents", 0);
                    Familiarity::NoteShared(a->second, b->second, n);   // 2.1.4: kept
                    met[{ Util::Lower(a->second), Util::Lower(b->second) }] = n;
                    met[{ Util::Lower(b->second), Util::Lower(a->second) }] = n;
                }
            } catch (...) {}
        }
        json info = json::array();
        for (const auto& w : fam.value("writers", json::array())) {
            json close = json::array(), inPerson = json::array(), onlineOnly = json::array(), knowOf = json::array(), strangers = json::array();
            const auto wname = w.value("name", std::string{});
            for (const auto all = w.value("ties", json::object()); const auto& [name, t] : all.items()) {
                int tie = t.size() > 0 ? t[0].get<int>() : 0;
                std::string how = t.size() > 1 ? t[1].get<std::string>() : std::string{};
                if (const auto it = met.find({ Util::Lower(wname), Util::Lower(name) }); it != met.end() && it->second > 0 && tie < kInPerson) {
                    tie = kInPerson, how = "met in person";
                }
                const auto entry = how.empty() ? name : name + " (" + how + ")";
                switch (tie) {
                case kClose: close.push_back(entry); break;
                case kInPerson: inPerson.push_back(entry); break;
                case kOnline: onlineOnly.push_back(name); break;
                case kReputation: knowOf.push_back(name); break;
                default: strangers.push_back(entry); break;
                }
            }
            info.push_back({ { "name", wname }, { "where", w.value("where", std::string{}) }, { "where_note", w.value("where_note", std::string{}) }, { "with_player", w.value("with_player", false) },
                { "friend_of_player", w.value("friend_of_player", false) },
                { "close", close }, { "in_person", inPerson }, { "online", onlineOnly }, { "know_of", knowOf }, { "strangers", strangers } });
        }
        a_ctx["writers_info"] = info;
        a_ctx["places_seen"] = fam.value("seen", json::array());   // 2.3.0
    }

    RecallCore::Today CalendarNow();
    // World's older posts on what was said, five at most, oldest first: [{when, tag, who, text}]. a_shown: lines that are given
    // already. g_lock held.
    json EarlierPosts(const std::string& a_said, const std::string& a_to, const std::vector<std::size_t>& a_shown)
    {
        const auto v = Config::Get("snSmartBack");
        const auto back = static_cast<std::size_t>(std::clamp(v.is_number() ? v.get<int>() : 500, 50, 1000));
        const std::set<std::size_t> shown(a_shown.begin(), a_shown.end());
        std::vector<RecallCore::Line> lines;
        std::vector<std::size_t> at;
        for (std::size_t i = g_log.size() > back ? g_log.size() - back : 0; i < g_log.size(); ++i) {
            const auto& l = g_log[i];
            if (l.type == "system" || shown.contains(i)) continue;
            const auto who = l.player ? Util::PlayerName() : l.who.empty() ? std::string("The Network") : l.who;
            const auto* m = l.player || l.who.empty() ? nullptr : MemberOf(l.who);
            lines.push_back({ RecallCore::Part::Channel, who, who + ": " + Readable(l), l.type == "trade", m ? m->role : std::string{}, l.id, l.re });
            at.push_back(i);
        }
        auto found = RecallCore::Related(lines, a_said, { a_to, Util::PlayerName() }, std::vector<char>(lines.size(), 0), 5, 2.8);
        std::sort(found.begin(), found.end());
        json out = json::array();
        const auto now = CalendarNow();
        for (const auto k : found) {
            const auto& l = g_log[at[k]];
            out.push_back({ { "when", RecallCore::Stamp(l.at, now) }, { "tag", TypeTag(l.type.empty() ? "chat" : l.type) }, { "who", lines[k].who }, { "text", RecallCore::Tight(Readable(l), 110, 300) } });
        }
        return out;
    }
    json BuildContext(const std::string& a_kind, const std::string& a_text, const std::string& a_to, const json& a_ad)
    {
        json ctx;
        ctx["player_name"] = Util::PlayerName();
        std::string location;
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (auto* loc = player->GetCurrentLocation()) {
                if (const char* n = loc->GetName(); n && *n) location = Util::GameText(n);
            }
        }
        ctx["location"] = location;
        ctx["places"] = Whereabouts::On();   // 2.3.0: where people are is shown on SkyBook, as openly as each wants
        ctx["player_share"] = Whereabouts::On() ? Whereabouts::ShareOf({}) : std::string("private");
        {   // who is with the player: followers travel together, the others are close by
            std::scoped_lock lock(g_lock);
            json party = json::array(), nearby = json::array();
            for (const auto& f : g_followers) party.push_back(f.name);
            for (const auto& n : g_nearby) nearby.push_back(n);
            ctx["party"] = party;
            ctx["nearby"] = nearby;
        }
        {   // 2.0.9: who of them is on their device right now (Oculory Sandbox): the likeliest to write or answer
            json onDevice = json::array();
            const auto now = std::chrono::steady_clock::now();
            std::scoped_lock lock(g_onDeviceLock);
            std::erase_if(g_onDevice, [&](const auto& e) { return e.second.second <= now; });
            for (const auto& [name, e] : g_onDevice) onDevice.push_back(name + " (" + e.first + ")");
            ctx["on_device"] = onDevice;
        }
        const bool thread = Merge() == 2 && Talk(a_kind);   // 2.7.0
        ctx["thread"] = thread;
        ctx["max_lines"] = thread ? std::clamp(static_cast<int>(Num("wcThreadLines")), 3, 8) : std::clamp(static_cast<int>(Num("wcMaxLines")), 1, 6);
        ctx["replies"] = Flag("wcReplies");   // 2.0.4: answers to a message reply to it ("re #N"); @Name is for talking to someone
        ctx["styles"] = { { "wow", Flag("wcWow") }, { "brainrot", Flag("wcBrainrot") }, { "emoji", Flag("wcEmoji") }, { "ascii", Flag("wcAscii") },
                           { "hashtags", Flag("wcHashtags") }, { "nsfw", Flag("wcNsfw") }, { "memes", Flag("wcModernMemes") }, { "marks", Flag("wcMarks") } };
        ctx["network"] = { { "aware", Flag("wcAware") }, { "lore", Flag("wcLore") } };
        const bool smart = Flag("snSmart");   // 2.6.5: a turn gets what its writers need, not everything there is
        ctx["lore_text"] = smart ? kLoreShort : kLore;
        json emojis = json::array();
        for (const auto& [code, meaning] : kSkyrimEmojis) emojis.push_back({ { "code", code }, { "meaning", meaning } });
        if (constexpr std::size_t kSome = 18; smart && emojis.size() > kSome) {   // others every quarter of an hour, so all of them get used
            std::vector<json> all(emojis.begin(), emojis.end());
            std::mt19937 rng{ static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::minutes>(std::chrono::system_clock::now().time_since_epoch()).count() / 15) };
            std::shuffle(all.begin(), all.end(), rng);
            all.resize(kSome);
            emojis = all;
        }
        ctx["skyrim_emojis"] = emojis;
        ctx["trigger"] = { { "kind", a_kind }, { "text", a_text }, { "to", a_to }, { "ad", a_ad.is_object() ? a_ad : json::object() } };

        const auto capValue = Config::Get("wcPromptRoster");
        const std::size_t cap = std::min(static_cast<std::size_t>(std::clamp(capValue.is_number() ? capValue.get<int>() : 80, 20, 400)), smart ? std::size_t{ 20 } : std::size_t{ 400 });
        std::scoped_lock lock(g_lock);
        json roster = json::array(), more = json::array(), followers = json::array();
        const auto entry = [](const Member& m) {
            return json{ { "name", m.name }, { "role", m.role }, { "group", m.group },
                { "label", m.role.empty() ? m.name : m.name + " (" + m.role + ")" } };
        };
        // A big channel is listed by a sample in the system block, the same for a quarter of an hour (so a server's
        // prompt cache keeps it); whoever matters this turn and is not in it is named in the user block instead.
        std::vector<std::size_t> picked(g_roster.size());
        std::iota(picked.begin(), picked.end(), std::size_t{ 0 });
        if (g_roster.size() > cap) {
            const auto window = std::chrono::duration_cast<std::chrono::minutes>(std::chrono::system_clock::now().time_since_epoch()).count() / 15;
            std::mt19937 rng{ static_cast<std::uint32_t>(window) };
            std::shuffle(picked.begin(), picked.end(), rng);
            picked.resize(cap);
            std::sort(picked.begin(), picked.end());
        }
        std::set<std::string> listed;
        for (const auto i : picked) {
            roster.push_back(entry(g_roster[i]));
            listed.insert(Util::Lower(g_roster[i].name));
        }
        std::set<std::string> wanted;   // followers, the recent speakers, whoever the trigger names or is about
        const auto lowerText = Util::Lower(a_text);
        for (std::size_t i = g_log.size() > 30 ? g_log.size() - 30 : 0; i < g_log.size(); ++i) wanted.insert(Util::Lower(g_log[i].who));
        if (!a_to.empty()) wanted.insert(Util::Lower(a_to));
        auto speakers = PickSpeakers(a_kind, a_text, static_cast<std::size_t>(thread ? ThreadCore::Writers(ctx["max_lines"].get<int>()) : ctx["max_lines"].get<int>()));
        if (a_kind == "ambient") {   // 2.3.0: someone who has just earned something may bring it up, in place of a writer drawn by chance
            std::vector<std::string> can;
            for (const auto& n : Ledger::Bragging()) {
                const auto* m = MemberOf(n);
                if (m && !g_dead.contains(Util::Lower(n)) && !AwayWhy(*m)) can.push_back(m->name);
            }
            const auto first = [&](const std::string& who) {
                if (std::any_of(speakers.begin(), speakers.end(), [&](const std::string& s) { return Util::Lower(s) == Util::Lower(who); })) return;
                if (speakers.empty()) speakers.push_back(who);
                else speakers.back() = who;
            };
            std::vector<std::string> hurt;
            for (const auto& n : Deals::WithStories()) {
                const auto* m = MemberOf(n);
                if (m && !g_dead.contains(Util::Lower(n)) && !AwayWhy(*m)) hurt.push_back(m->name);
            }
            std::vector<std::string> contest;   // 2.5.0: who won, who lost, who was first
            for (const auto& n : Contests::WithStories()) {
                const auto* m = MemberOf(n);
                if (m && !g_dead.contains(Util::Lower(n)) && !AwayWhy(*m)) contest.push_back(m->name);
            }
            if (!contest.empty() && Rand(0.0f, 1.0f) < 0.7f) {
                if (const auto story = Contests::TakeStory(contest); story.is_object()) ctx["story"] = story, first(story.value("who", std::string{}));
            } else if (!hurt.empty() && Rand(0.0f, 1.0f) < 0.6f) {   // what became of a deal, or who was beaten up
                if (const auto story = Deals::TakeStory(hurt); story.is_object()) ctx["story"] = story, first(story.value("who", std::string{}));
            } else if (!can.empty() && Rand(0.0f, 1.0f) < 0.5f) {
                if (const auto brag = Ledger::TakeBrag(can); brag.is_object()) {
                    ctx["brag"] = brag;
                    first(brag.value("who", std::string{}));
                }
            }
        }
        // 2.7.1: somebody asks about the hosts or what they have set: a host answers, whoever else writes
        if (Contests::On() && (a_kind == "player" || a_kind == "whisper" || a_kind == "followup" || a_kind == "ambient" || a_kind == "event")) {
            json asked;
            if (a_kind == "player" || a_kind == "whisper") asked = Contests::AskedOf(a_text, {}, a_kind == "whisper" ? a_to : std::string{});
            else if (g_hostAsk && Clock::now() - g_hostAsk->at < 10min) asked = Contests::AskedOf(g_hostAsk->text, g_hostAsk->who, {});
            if (asked.is_object()) {
                const auto host = Util::JStr(asked, "host");
                if (a_kind != "whisper") {
                    // a god who was asked by name and hosts nothing says whose it is; the host comes right after
                    const auto low = Util::Lower(a_kind == "player" ? a_text : g_hostAsk->text);
                    std::string other;
                    for (const auto& n : speakers) if (const auto* m = MemberOf(n); m && m->group == "divine" && !Contests::Hosting(n) && Names(low, n)) other = n;
                    if (!other.empty()) asked["first"] = other;
                    std::erase_if(speakers, [&](const std::string& n) { return Util::Lower(n) == Util::Lower(host); });
                    if (speakers.size() >= 2 && static_cast<int>(speakers.size()) >= ctx.value("max_lines", 3)) speakers.pop_back();
                    speakers.insert(speakers.begin() + (other.empty() || speakers.empty() ? 0 : 1), host);
                    if (a_kind != "player") g_hostAsk.reset();
                }
                if (a_kind != "whisper") Contests::Answering(host, Util::JStr(asked, "key"));   // 2.8.0
                ctx["asked_host"] = std::move(asked);
            }
        }
        if (Moderators::On()) ctx["day_moderators"] = { Moderators::Duty().first, Moderators::Duty().second };
        {   // what the writers live from and how it goes, what they are close to, and whom SeverActions is asked about
            json work = json::array(), goals = json::array();
            std::vector<std::string> writers(speakers.begin(), speakers.end());
            if (!a_to.empty()) writers.push_back(a_to);
            if (a_kind == "npcwhisper" && a_ad.is_object()) {
                for (const char* k : { "from", "target" }) {
                    if (const auto n = a_ad.value(k, std::string{}); !n.empty()) writers.push_back(n);
                }
            }
            const bool talk = a_kind == "ambient" || a_kind == "followup" || a_kind == "player" || a_kind == "event";
            for (const auto& n : writers) {
                if (const auto line = Economy::Line(n); !line.empty()) work.push_back({ { "who", n }, { "line", line } });
                if (!talk || Rand(0.0f, 1.0f) > 0.25f) continue;
                if (const auto g = Ledger::Goals(n, 2); !g.empty()) goals.push_back({ { "who", n }, { "goals", g } });
            }
            std::string asked = a_text;   // what the newest lines ask about the network itself, looked up in the Lexicon
            for (std::size_t i = g_log.size() > 3 ? g_log.size() - 3 : 0; i < g_log.size(); ++i) asked += "\n" + g_log[i].text;
            if (a_kind != "ad" && a_kind != "news" && a_kind != "npcwhisper") {   // 2.5.0: what gods and dragons have set, and the Hall's entry somebody points at
                if (auto games = Contests::ForPrompt(writers); games.is_object()) ctx["games"] = std::move(games);
                std::string said = a_text;
                for (std::size_t i = g_log.size() > 4 ? g_log.size() - 4 : 0; i < g_log.size(); ++i) said += "\n" + g_log[i].text;
                if (auto entry = Hall::Mentioned(said); entry.is_object()) ctx["hall"] = std::move(entry);
                ctx["hall_recent"] = Hall::Recent(3);
            }
            ctx["lexicon"] = a_kind == "ad" || a_kind == "news" || a_kind == "divine" ? json::array() : Lexicon::Look(asked);
            if (Curses::On()) {   // 2.4.0: who of the writers, and of those who wrote lately, is cursed; who is on duty
                json cursed = json::array();
                std::set<std::string> seen;
                const auto add = [&](const std::string& n, bool a_writes) {
                    if (cursed.size() >= 8 || !seen.insert(Util::Lower(n)).second) return;
                    if (const auto m = Curses::Mark(n); m.is_object()) cursed.push_back({ { "name", n.empty() ? Util::PlayerName() : n }, { "god", Util::JStr(m, "god") }, { "what", Util::JStr(m, "what") }, { "why", Util::JStr(m, "why") }, { "chat", Util::JStr(m, "kind") == "Chat" }, { "writes", a_writes } });
                };
                for (const auto& n : writers) add(n, true);
                for (std::size_t i = g_log.size() > 14 ? g_log.size() - 14 : 0; i < g_log.size(); ++i) {
                    if (g_log[i].player || !g_log[i].who.empty()) add(g_log[i].player ? std::string{} : g_log[i].who, false);
                }
                ctx["cursed"] = cursed;
            }
            // A god among the writers may point at what is written about what just happened: the entries it touches, unless
            // one of the last lines quoted the Lexicon already.
            if (Flag("lxQuote")) {
                std::string god;
                for (const auto& n : writers) {
                    if (const auto* m = MemberOf(n); m && m->group == "divine") { god = n; break; }
                }
                bool lately = false;
                for (std::size_t i = g_log.size() > 8 ? g_log.size() - 8 : 0; i < g_log.size(); ++i) lately = lately || !g_log[i].lex.empty();
                const bool scolds = a_ad.is_object() && a_ad.value("reprimand", false);   // somebody was given away: the entry on that
                if (scolds) asked = Util::JStr(a_ad, "deed"), lately = false;
                if (!god.empty() && !lately && !(a_kind == "divine" && a_ad.is_object() && a_ad.value("self", false))) {
                    if (a_ad.is_object() && !scolds) asked += "\n" + Util::JStr(a_ad, "deed");
                    if (auto refs = Lexicon::About(asked, scolds ? 1 : 3); !refs.empty()) ctx["lexicon_god"] = { { "who", god }, { "entries", refs } };
                }
            }
            ctx["work"] = work, ctx["goals"] = goals, ctx["ask_jobs"] = Economy::AskAbout(writers);
            if (talk || a_kind == "npcwhisper" || a_kind == "whisper") {
                auto plans = Minds::ForPrompt(writers);   // 2.7.0: what they have made up their minds about
                if (const auto mt = Meetings::ForPrompt(writers); !mt.empty()) {
                    if (!plans.is_string()) plans = mt;
                    else {
                        auto s = plans.get<std::string>();
                        plans = s.empty() ? mt : s + "\n" + mt;
                    }
                }
                ctx["plans"] = plans;
            }
        }
        for (const auto& name : speakers) wanted.insert(Util::Lower(name));
        ctx["speakers"] = speakers;
        // 2.1.4: who of the writers knows whom (finished off the game thread with SkyrimNet's memory: Familiarize)
        if (Flag("wcFamiliarity")) {
            std::vector<std::string> writers(speakers.begin(), speakers.end()), extra;
            if (a_kind == "npcwhisper" && a_ad.is_object()) {
                writers = { a_ad.value("from", std::string{}) };
                extra.push_back(a_ad.value("target", std::string{}));
            }
            if (!a_to.empty() && a_kind != "npcwhisper") extra.push_back(a_to);
            std::erase_if(writers, [](const std::string& w) { return w.empty(); });
            if (!writers.empty() && a_kind != "news" && a_kind != "divine") ctx["familiarity"] = KnowsWhom(writers, extra);
        }
        if (a_kind == "news" || a_kind == "divine") {   // 2.0.5: who they are, beside their names ("Court wizard Mikael of Whiterun": a bard)
            json labels = json::array();
            for (const auto& name : speakers) {
                const auto it = std::find_if(g_roster.begin(), g_roster.end(), [&](const Member& m) { return Util::Lower(m.name) == Util::Lower(name); });
                labels.push_back(it == g_roster.end() || it->role.empty() ? name : name + " (" + it->role + ")");
            }
            ctx["speaker_labels"] = labels;
        }
        {   // in wcPictureChance of turns this turn's writers may post one of their meme pictures; a follower among them
            // doubles the chance (they travel with the player and love showing off), and is offered all of theirs
            json offer = json::array();
            const bool talk = a_kind == "player" || a_kind == "followup" || a_kind == "ambient" || a_kind == "event";
            std::set<std::string> party;
            for (const auto& f : g_followers) party.insert(Util::Lower(f.name));
            const bool followerWrites = std::any_of(speakers.begin(), speakers.end(), [&](const std::string& s) { return party.contains(Util::Lower(s)); });
            const float chance = std::min(100.0f, Num("wcPictureChance") * (followerWrites ? 2.0f : 1.0f));
            if (talk && Flag("wcPictures") && Rand(0.0f, 100.0f) < chance) {
                static std::mt19937 rng{ std::random_device{}() };
                for (const auto& name : speakers) {
                    auto pics = Pictures::Of(name);
                    if (pics.empty()) continue;
                    // Their meme pictures, shuffled, then up to three of the newest pictures of what they saw (1.13.0)
                    // and three of their newest selfies (1.14.0: two).
                    std::vector<Pictures::Pic> memes, eyes, selfies;
                    for (auto& p : pics) (p.id.starts_with("eye") ? eyes : p.id.starts_with("selfie") ? selfies : memes).push_back(std::move(p));
                    std::shuffle(memes.begin(), memes.end(), rng);
                    const bool follower = party.contains(Util::Lower(name)), light = LightOk();
                    json items = json::array();
                    for (std::size_t i = 0; i < memes.size() && i < (follower ? 12u : 8u); ++i) items.push_back({ { "id", memes[i].id }, { "description", WhatItShows(memes[i].description, light) } });
                    for (std::size_t i = 0; i < eyes.size() && i < 3u; ++i) items.push_back({ { "id", eyes[i].id }, { "description", WhatItShows(eyes[i].description, light) } });
                    for (std::size_t i = 0; i < selfies.size() && i < 3u; ++i) items.push_back({ { "id", selfies[i].id }, { "description", WhatItShows(selfies[i].description, light) } });
                    offer.push_back({ { "who", name }, { "items", items }, { "follower", follower } });
                }
            }
            ctx["pictures"] = offer;
            if (!offer.empty() || a_kind == "selfies") {   // 2.2.1
                ctx["meme_ideas"] = MemeIdeas();
                ctx["recent_captions"] = RecentCaptions();
                ctx["light_ok"] = LightOk();
            }
            // 2.2.1: a few memes of the day with how to use each, now and then, for people's own messages (not ads, news, gods)
            if (Flag("wcModernMemes") && a_kind != "news" && a_kind != "divine" && a_kind != "ad" &&
                Rand(0.0f, 100.0f) < std::clamp(static_cast<float>(Num("wcModernMemesChance")), 0.0f, 100.0f)) {
                std::string recent = a_text;
                int n = 0;
                for (auto it = g_log.rbegin(); it != g_log.rend() && n < 20; ++it, ++n) recent += "\n" + it->text + "\n" + it->cap;
                ctx["modern_memes"] = ModernMemes::Offer(false, 4, recent);
            }
            ctx["pics_max"] = std::clamp(static_cast<int>(Num("wcPostPicsMax")), 1, 6);   // their own photos in one post (1.15.0)
            ctx["pics_min"] = std::clamp(static_cast<int>(Num("wcPostPicsMin")), 1, ctx["pics_max"].get<int>());
            // Flare: whose names burn in the hum this turn (writers, and the player), and who of them have the glyphs.
            json flare = json::array(), flared = json::array(), codes = json::array();
            if (Flag("wcFlare")) {
                std::set<std::string> done;
                const auto me = Util::PlayerName();
                std::vector<std::string> names(speakers.begin(), speakers.end());
                names.push_back(me);
                for (const auto& name : names) {
                    if (name.empty() || !done.insert(Util::Lower(name)).second) continue;
                    const int tier = FlareTierOf(name);
                    if (tier <= 0) continue;
                    flare.push_back({ { "name", name }, { "tier", Flare::TierName(tier) } });
                    if (tier >= kGlyphTier && Util::Lower(name) != Util::Lower(me)) flared.push_back(name);
                }
                if (!flared.empty() && Flag("wcEmoji")) {
                    for (std::size_t i = 0; i < std::size(kFlareEmojis); ++i)
                        codes.push_back({ { "code", kFlareEmojis[i] }, { "meaning", kFlareMeanings[i] } });
                } else {
                    flared = json::array();
                }
            }
            ctx["flare"] = flare;
            ctx["flared"] = flared;
            ctx["flare_emojis"] = codes;
        }
        for (const auto& m : g_roster) {
            const auto key = Util::Lower(m.name);
            if (m.group == "follower") followers.push_back(m.name);
            if (listed.contains(key)) continue;
            const auto first = key.substr(0, key.find(' '));
            const bool named = !lowerText.empty() && (lowerText.find(key) != std::string::npos || (first.size() > 3 && lowerText.find(first) != std::string::npos));
            if (m.group == "follower" || named || wanted.contains(key)) more.push_back(entry(m));
        }
        ctx["roster"] = roster;
        ctx["roster_more"] = more;
        ctx["roster_total"] = g_roster.size();
        ctx["followers"] = followers;
        // How long the talk has run on one thing, and who has talked most lately: the prompt asks for new subjects
        // and new voices from these.
        ctx["followups"] = a_kind == "followup" ? g_followups : 0;
        std::map<std::string, int> counts;
        const auto player = Util::PlayerName();
        for (std::size_t i = g_log.size() > 12 ? g_log.size() - 12 : 0; i < g_log.size(); ++i) {
            if (!g_log[i].who.empty() && g_log[i].who != player) ++counts[g_log[i].who];
        }
        std::vector<std::pair<std::string, int>> busy(counts.begin(), counts.end());
        std::erase_if(busy, [](const auto& a_p) { return a_p.second < 2; });
        std::sort(busy.begin(), busy.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        if (busy.size() > 4) busy.resize(4);
        json talkative = json::array();
        for (const auto& [who, n] : busy) talkative.push_back({ { "name", who }, { "count", n } });
        ctx["talkative"] = talkative;
        json chat = json::array();
        // 2.3.0: with Trade a channel of its own, a turn reads mostly the channel it is for: an ad the last trade posts and a
        // little of World, any other turn World and the last few of Trade (all in the order they were written).
        const bool split = Flag("wcTradeChannel"), forTrade = a_kind == "ad" || a_text.starts_with("[Trade]");
        ctx["trade_channel"] = split;
        ctx["trade_cards"] = Offers::On() && Flag("dcPlain");   // 2.6.0
        ctx["for_trade"] = split && forTrade;
        std::vector<std::size_t> shown;
        {
            std::size_t all = static_cast<std::size_t>(std::clamp(static_cast<int>(Num("wcPromptLines")), 10, 250));
            std::size_t trade = !split ? all : forTrade ? all / 2 + 1 : all / 8 + 1, talk = !split ? all : forTrade ? all / 4 + 1 : all;
            std::size_t notes = smart ? 2 : all;   // who became friends, who left: the last two are enough
            for (std::size_t i = g_log.size(); i-- > 0 && all;) {
                if (g_log[i].type == "system") {
                    if (!notes) continue;
                    --notes;
                }
                auto& room = g_log[i].type == "trade" ? trade : talk;
                if (room) --room, --all, shown.push_back(i);
            }
            std::reverse(shown.begin(), shown.end());
        }
        for (const auto i : shown) {
            // 2.6.5: what an older picture shows is told in its first words; the last ones, which get comments, whole
            const bool late = i + 8 >= g_log.size();
            chat.push_back({ { "who", g_log[i].who }, { "text", smart && !late ? RecallCore::Tight(Readable(g_log[i], 90, true), 110, 420) : Readable(g_log[i], 140, true) }, { "tag", TypeTag(g_log[i].type) }, { "id", g_log[i].id } });
        }
        ctx["chat"] = chat;
        // 2.6.5: you bring something up: what the channel had on it before these lines
        if (smart && (a_kind == "player" || a_kind == "whisper") && !a_text.empty()) {
            std::string said = a_text;
            if (a_kind == "whisper") for (const auto& w : g_whispers) if (w.type != "npc" && Util::Lower(w.with) == Util::Lower(a_to)) said = w.text + "\n" + a_text;   // and the one before it
            ctx["earlier"] = EarlierPosts(said, a_to, shown);
        } else if (smart && thread) {   // 2.7.0: what the channel had, further back, on what is being talked about and on what its writers are after
            std::string said = a_text;
            for (std::size_t i = shown.size() > 3 ? shown.size() - 3 : 0; i < shown.size(); ++i) said += "\n" + Readable(g_log[shown[i]], 60);
            for (const auto& p : ctx.value("plans", json::array())) said += "\n" + Util::JStr(p, "text");
            auto found = EarlierPosts(said, {}, shown);
            while (found.size() > 3) found.erase(found.begin());
            ctx["earlier"] = found;
        }
        ctx["first"] = ctx["chat"].size() + 1;   // the number the talk's first message has
        json events = json::array();
        for (const auto& e : g_events) events.push_back(e);
        ctx["events"] = events;
        json whispers = json::array();
        if (!a_to.empty()) {
            // Yours with that person; for two NPCs whispering, theirs with each other.
            // A player's whisper has no ad (its recipient is a_to): reading ad.target on it crashed 1.12.0 and 1.13.0.
            const bool between = a_kind == "npcwhisper" && Util::JBool(a_ad, "between");
            const auto other = between ? Util::Lower(Util::JStr(a_ad, "target")) : std::string{};
            std::vector<const Line*> with;
            for (const auto& w : g_whispers) {
                if (between) {
                    const auto a = Util::Lower(w.who), b = Util::Lower(w.with);
                    if (w.type == "npc" && ((a == Util::Lower(a_to) && b == other) || (a == other && b == Util::Lower(a_to)))) with.push_back(&w);
                } else if (w.type != "npc" && Util::Lower(w.with) == Util::Lower(a_to)) {
                    with.push_back(&w);
                }
            }
            const auto first = with.size() > 12 ? with.size() - 12 : 0;
            for (std::size_t i = first; i < with.size(); ++i) whispers.push_back({ { "who", with[i]->who }, { "text", OwnEmojis() ? with[i]->text : Emojis::InWords(with[i]->text) } });
        }
        ctx["whispers"] = whispers;
        // 2.7.1: emojis of yours: those in what the writers read, then others in turn
        ctx["own_emojis"] = json::array();
        if (OwnEmojis() && Emojis::Count()) {
            std::string read = a_text;
            for (const auto* list : { &ctx["chat"], &ctx["whispers"] }) for (const auto& l : *list) read += " " + Util::JStr(l, "text");
            ctx["own_emojis"] = Emojis::ForPrompt(read, 14, false);
        }
        return ctx;
    }

    // Up to three people the turn is most about (named in the trigger, the last to speak), for their speech style.
    std::vector<std::string> FocusNames(const json& a_ctx)
    {
        std::vector<std::string> out;
        if (const auto k = a_ctx["trigger"].value("kind", std::string{}); k == "whisper" || k == "ad" || k == "divine" || k == "selfies" || k == "entry") return { a_ctx["trigger"].value("to", std::string{}) };
        if (a_ctx["trigger"].value("kind", std::string{}) == "npcwhisper") {   // the one who whispers, and the one whispered to if an NPC
            const json ad = a_ctx["trigger"].contains("ad") ? a_ctx["trigger"]["ad"] : json::object();
            std::vector<std::string> both{ Util::JStr(a_ctx["trigger"], "to") };
            if (Util::JBool(ad, "between")) both.push_back(Util::JStr(ad, "target"));
            return both;
        }
        const std::size_t most = a_ctx.value("thread", false) ? 4 : 3;
        if (const auto speakers = a_ctx.value("speakers", json::array()); !speakers.empty()) {   // those who write, not the Princes
            json people = a_ctx["roster"];
            for (const auto& m : a_ctx.value("roster_more", json::array())) people.push_back(m);
            for (const auto& s : speakers) {
                if (out.size() >= most || !s.is_string()) break;
                bool divine = false;
                for (const auto& m : people) {
                    if (m.value("name", std::string{}) == s.get<std::string>() && m.value("group", std::string{}) == "divine") divine = true;
                }
                if (!divine) out.push_back(s.get<std::string>());
            }
            return out;
        }
        const auto trigger = Util::Lower(a_ctx["trigger"].value("text", std::string{}));
        json everyone = a_ctx["roster"];
        for (const auto& m : a_ctx.value("roster_more", json::array())) everyone.push_back(m);
        for (const auto& m : everyone) {
            const auto name = m.value("name", std::string{});
            if (m.value("group", std::string{}) == "divine" || name.empty()) continue;
            const auto first = Util::Lower(name.substr(0, name.find(' ')));
            if (trigger.find(Util::Lower(name)) != std::string::npos || (first.size() > 3 && trigger.find(first) != std::string::npos)) {
                out.push_back(name);
            }
            if (out.size() >= 2) break;
        }
        const auto& chat = a_ctx["chat"];
        for (auto it = chat.rbegin(); it != chat.rend() && out.size() < 3; ++it) {
            const auto who = (*it).value("who", std::string{});
            if (who.empty() || who == a_ctx.value("player_name", std::string{})) continue;
            if (std::find(out.begin(), out.end(), who) == out.end()) {
                bool member = false;
                for (const auto& m : everyone) {
                    if (m.value("name", std::string{}) == who && m.value("group", std::string{}) != "divine") member = true;
                }
                if (member) out.push_back(who);
            }
        }
        return out;
    }

    // An actor SkyrimNet knows by this exact name: { uuid, formId }, or nothing. Off the game thread.
    std::optional<std::pair<std::uint64_t, std::uint32_t>> FindActor(const std::string& a_name)
    {
        if (!PublicSearchActors) return std::nullopt;
        // Names compared without case and with typographic apostrophes as plain ones ("Dro’marash" = "Dro'marash").
        const auto key = [](std::string n) {
            for (std::size_t p; (p = n.find("\xE2\x80\x99")) != std::string::npos;) n.replace(p, 3, "'");
            return Util::Lower(n);
        };
        try {
            const auto res = json::parse(PublicSearchActors(a_name.c_str(), 5));
            for (const auto& a : res) {
                if (!a.is_object() || a.value("isPlayer", false)) continue;
                if (key(Util::JStr(a, "name")) != key(a_name)) continue;
                return std::make_pair(U64(a, "uuid"), static_cast<std::uint32_t>(U64(a, "formId")));
            }
        } catch (...) {}
        return std::nullopt;
    }

    std::string CheckAd(const json& a_ad, const std::string& a_text);

    // A whisper exchange becomes a SkyrimNet memory for the person whispered to (wcRemember). Own thread.
    void RememberWhisper(const std::string& a_to, const std::string& a_asked, const std::vector<Line>& a_lines)
    {
        if (!Flag("wcRemember") || !PublicAddMemory) return;
        std::string answer;
        for (const auto& l : a_lines) answer += (answer.empty() ? "" : " ") + l.text;
        Util::Spawn("WorldChat.cpp:2760 worker", [to = a_to, asked = a_asked, answer = std::move(answer)]() {
            const auto found = FindActor(to);
            if (!found || !found->second) return;
            const auto text = Util::PlayerName() + " whispered to me through the world chat: \"" + asked +
                              "\"\nI whispered back: \"" + answer + "\"";
            const auto id = PublicAddMemory(found->second, text.c_str(), 0.35f, "EXPERIENCE", "", "", "[\"world_chat\",\"whisper\"]", "[]");
            logger::info("World chat: the whisper with {} {} ({} chars of answer)", to, id > 0 ? "is remembered" : "was not stored", answer.size());
        });
    }

    void ScheduleAmbient();
    void ScheduleAd();
    void ScheduleNews();
    void ScheduleDivine();
    void ScheduleNpcWhisper();

    // Twice now a turn got the previous turn's answer back word for word, in under a second (an ad's text handed to
    // the news turn after it): some cache between here and the model. That answer is not used, and the turn is tried
    // again in half a minute (twice in a row at most), so news and new topics are not lost to it.
    bool SameAnswerAgain(const std::string& a_text, const std::string& a_kind)
    {
        static std::mutex lock;
        static std::string last;
        static int again = 0;
        std::scoped_lock l(lock);
        const bool same = !a_text.empty() && a_text == last;
        last = a_text;
        if (!same) {
            again = 0;
            return false;
        }
        const bool retry = ++again <= 2;
        logger::info("World chat: the {} turn got the last turn's answer again, word for word{}", a_kind,
            retry ? "; trying it again shortly" : "; not trying again");
        if (!retry) return true;
        std::scoped_lock g(g_lock);
        const auto soon = Clock::now() + Seconds(Rand(20.0f, 40.0f));
        if (a_kind == "ambient") g_nextAmbient = soon;
        else if (a_kind == "ad") g_nextAd = soon;
        else if (a_kind == "news") g_nextNews = soon;
        else if (a_kind == "divine") g_nextDivine = soon;
        else if (a_kind == "npcwhisper") g_nextNpcWhisper = soon;
        else if (a_kind == "followup") g_followupAt = soon;
        return true;
    }

    // An NPC's whisper becomes a memory of who whispered (and, between two NPCs, of both). Own thread.
    void RememberNpcWhisper(const std::vector<Line>& a_lines)
    {
        if (!Flag("wcRemember") || !PublicAddMemory || a_lines.empty()) return;
        Util::Spawn("WorldChat.cpp:2810 worker", [lines = a_lines]() {
            const auto player = Util::PlayerName();
            std::string text;
            std::set<std::string> owners;
            for (const auto& l : lines) {
                const bool toYou = l.type != "npc";
                text += (text.empty() ? "" : "\n") + l.who + " whispered to " + (toYou ? player : l.with) + " through the world chat: \"" + l.text + "\"";
                owners.insert(l.who);
                if (!toYou) owners.insert(l.with);
            }
            int stored = 0;
            std::string who;
            for (const auto& name : owners) {
                const auto found = FindActor(name);
                std::string why;   // why a memory was not stored, for the log
                bool ok = false;
                if (!found) why = "SkyrimNet's actor search has no one of that exact name";
                else if (!found->second) why = "SkyrimNet gave no form id";
                else if (const int id = PublicAddMemory(found->second, text.c_str(), 0.3f, "EXPERIENCE", "", "", "[\"world_chat\",\"whisper\"]", "[]"); id > 0) ok = true;
                else why = std::format("SkyrimNet refused the memory (answer {})", id);
                if (ok) ++stored;
                who += (who.empty() ? "" : ", ") + name + (ok ? "" : " (not stored: " + why + ")");
            }
            logger::info("World chat: the whisper is remembered by {} of {}: {}", stored, owners.size(), who);
        });
    }

    // Signs that World chat's LLM row runs at temperature 0 (the same ad back word for word, a turn that repeats until
    // it times out): said once a session, in the log and at the top of the menu's World chat
    // section, since a saved row keeps its own settings whatever the plugin seeds a new one with.
    std::atomic_int g_adRepeats = 0;
    std::string g_rowNote;   // g_lock
    std::string RowName()
    {
        const auto v = Config::Get("wcVariant");
        const auto name = v.is_string() ? Util::Trim(v.get<std::string>()) : std::string{};
        if (!name.empty()) return name;
        const auto row = SnLink::Row();   // 2.1.4
        return row.empty() ? std::string("SkyrimNet's default (") + kVariant + " has no model)" : row;
    }
    void NoteRowTrouble(bool a_timeout)
    {
        if (!a_timeout && ++g_adRepeats < 3) return;
        if (a_timeout) {   // 1.13.0: a busy server is the usual cause (1.12.0 blamed temperature 0 for every timeout)
            logger::warn("World chat: a turn got no answer within SkyrimNet's request timeout. The server behind the '{}' row was "
                         "busy (vision or dialogue requests on the same server) or the answer ran long; it tries again later. "
                         "If it keeps happening, raise that row's timeout on SkyrimNet's AI > LLMs page or give it another server",
                RowName());
            return;
        }
        const std::string what = "the same ad came back word for word 3 times";
        {
            std::scoped_lock lock(g_lock);
            if (!g_rowNote.empty()) return;
            g_rowNote = what + ": the '" + RowName() + "' row on SkyrimNet's AI > LLMs page likely runs at temperature 0, where "
                        "the model repeats itself. Set its temperature to about 1.0.";
        }
        logger::warn("World chat: {}. That is what the '{}' row does at temperature 0 (the model repeats itself): on "
                     "SkyrimNet's AI > LLMs page set its temperature to about 1.0",
                     what, RowName());
    }

    // What a turn asked for, for reading its answer.
    struct Asked
    {
        std::string kind, to, asked;
        json ad = json::object();
        std::vector<std::string> about, writers;   // news: whom it is about (reactions to it credit them); who writes
        std::vector<std::uint32_t> chatIds;        // the log as numbered in the prompt (#1...): "re #3" comments on the third
        std::int64_t sentMs = 0;                   // 2.0.5: lines posted after this, the model did not see
        int maxLines = 3;
        bool thread = false;                       // 2.7.0 (wcMerge): a stretch of talk, whose messages may answer each other
        bool rides = false;                        // 2.7.0: a line that rode along with one
        bool direct = false;                       // 2.8.7: direct reply to player whisper / quote / @<name>
    };
    bool AboutDeal(const Asked& q) { return q.kind == "npcwhisper" && Util::JBool(q.ad, "between") && q.ad.contains("deal") && q.ad["deal"].is_object(); }

    // An answer (or the part of it that is one piece of business) read, checked and put in the queue. SkyrimNet's thread.
    void Use(const Asked& q, std::string text)
    {
        const auto& kind = q.kind;
        const auto& to = q.to;
        const auto& asked = q.asked;
        const auto& adInfo = q.ad;
        const auto& about = q.about;
        const auto& writers = q.writers;
        const auto& chatIds = q.chatIds;
        const auto sentMs = q.sentMs;
        const int maxLines = q.maxLines;
        const bool whisper = kind == "whisper", ad = kind == "ad", news = kind == "news", divine = kind == "divine", selfies = kind == "selfies", entry = kind == "entry";
        const bool npcWhisper = kind == "npcwhisper", between = npcWhisper && Util::JBool(adInfo, "between");
        const bool answer = between && Util::JBool(adInfo, "answer");   // answering a whisper someone was asked to send
        const bool deal = AboutDeal(q);                                 // 2.3.0: they settle something
        if (npcWhisper && !answer && Util::Lower(Util::Trim(text)).starts_with("none")) {   // 2.2.1: nothing worth a whisper
            logger::info("World chat: {} has nothing to whisper about it", to);
            return;
        }
        if (!q.rides && SameAnswerAgain(text, kind)) return;
        if (deal) {   // the seller's offer: the buyer is the other one
            auto who = adInfo;
            if (Util::JBool(adInfo["deal"], "sells")) std::swap(who["from"], who["target"]);
            text = Deals::Settled(who, text);
        }
        if (divine && Util::JBool(adInfo, "reprimand")) Moderators::Decide(adInfo, text);   // 2.4.0: the verdict, off the text
        if (whisper) Meetings::FromWhisper(to, asked, text);   // 2.8.5: strip MEET: line & schedule agreed meeting
        auto lines = news ? ParseNews(text) : Parse(text, maxLines, whisper || ad || divine || selfies || entry || (npcWhisper && (!between || answer)) ? to : std::string{}, writers);
        for (auto& l : lines) {   // "re #3": the prompt's third line of the log, as its post's number
            const auto ref = q.thread ? ThreadCore::Means(static_cast<int>(std::min<std::uint32_t>(l.re, 9999)), static_cast<int>(chatIds.size()), l.order) : ThreadCore::Ref{ l.re <= chatIds.size() ? static_cast<int>(l.re) : 0, 0 };
            l.re = ref.line ? chatIds[static_cast<std::size_t>(ref.line) - 1] : 0;
            l.own = ref.own;   // 2.7.0: or a message of this same talk, which has no number yet
        }
        if (q.thread) {   // answering oneself is only going on
            for (auto& l : lines) {
                const auto to = std::find_if(lines.begin(), lines.end(), [&](const Line& x) { return l.own && x.order == l.own; });
                if (to == lines.end()) continue;
                if (Util::Lower(to->who) == Util::Lower(l.who)) l.own = 0;
                else if (const auto at = "@" + Util::Lower(to->who); Util::Lower(l.text).starts_with(at) && l.text.size() > at.size() + 2) l.text = Util::Trim(l.text.substr(at.size()));   // the quote names them
                while (l.own && !l.text.empty() && (l.text.front() == ',' || l.text.front() == ':')) l.text = Util::Trim(l.text.substr(1));
            }
        }

        for (auto& l : lines) {
            if (!news) break;
            const auto low = Util::Lower(l.text);
            for (const auto& n : about) {
                if (Names(low, n)) l.subjects.push_back(n);
            }
        }
        if (whisper || (npcWhisper && !between)) {
            for (auto& l : lines) l.with = to;
        }
        if (between) {   // A to B, then B's answer: only those two, each to the other
            const auto target = Util::JStr(adInfo, "target");
            std::vector<Line> kept;
            for (auto& l : lines) {
                const auto w = Util::Lower(l.who);
                if (w != Util::Lower(to) && w != Util::Lower(target)) continue;
                l.with = w == Util::Lower(to) ? target : to;
                l.type = "npc";
                if (answer) l.group = "asked";   // shown like the whisper it answers
                kept.push_back(std::move(l));
            }
            lines = std::move(kept);
        }
        if (ad) {   // the item, price or skill as offered, else a plain ad
            const auto adKind = Util::JStr(adInfo, "type");
            const bool request = adKind == "buy", reply = adKind == "answer";   // 2.2.1: WTB, and who answers it
            auto checked = request || reply ? (lines.empty() ? std::string{} : lines.front().text) : CheckAd(adInfo, lines.empty() ? std::string{} : lines.front().text);
            if (request && Requests::Offers(checked) && Requests::Wanted(checked).empty()) checked.clear();   // an offer: not what was asked for
            if (reply && !Util::JStr(adInfo, "item").empty() && checked.find(std::to_string(adInfo.value("price", 0))) == std::string::npos) {
                checked = std::format("I have {} for {} gold{}.", Util::JStr(adInfo, "item"), adInfo.value("price", 0),
                    Util::JStr(adInfo, "where").empty() ? std::string{} : ", at " + Util::JStr(adInfo, "where"));
            }
            if (lines.empty() || checked != lines.front().text) logger::info("World chat: {}'s ad was rewritten plainly", to);
            // The type for the subject: trade for wares and services (a sword for hire looks for a group),
            // looking for more for a real quest or grounded LFM task, guild/Recruit for faction recruitment; a quest giver's own choice stays.
            const auto adType = adInfo.value("type", std::string{});
            std::string type = (adType == "quest" || adType == "lfm_task") ? "lfm" : adType == "recruit" ? "guild" : adInfo.value("service", std::string{}) == "hireling" ? "lfg" : "trade";
            const auto chosen = lines.empty() ? std::string{} : lines.front().type;
            if (adType == "quest" && (chosen == "lfm" || chosen == "guild" || chosen == "defense")) type = chosen;
            lines.clear();
            // "ad": a broadcast, shown in the announcement blue. It takes a flare (Burnished by default) to
            // ring across the whole hum; below it the same post goes out as an ordinary one.
            bool boosted = true;
            if (Flag("wcFlare")) {
                std::scoped_lock lock(g_lock);
                boosted = FlareTierOf(to) >= static_cast<int>(Num("wcAdFlare"));
            }
            if (!boosted) logger::debug("World chat: {}'s ad goes out as an ordinary post (flare below {})", to, Num("wcAdFlare"));
            if (!checked.empty()) {
                // 2.9.3: Auto-attach clickable SkyBook Guild Hall, Business, or Oculory Jobs link on recruitment & business ads
                const auto lowChk = Util::Lower(checked);
                if (lowChk.find("skyrim.net/") == std::string::npos) {
                    if (adType == "recruit") {
                        const auto url = Util::JStr(adInfo, "url");
                        const auto empUrl = Util::JStr(adInfo, "empUrl");
                        if (!url.empty()) checked += " " + url;
                        if (!empUrl.empty() && empUrl != url) checked += " " + empUrl;
                    } else if (type == "trade" && !request) {
                        if (const auto bslug = Jobs::BusinessSlugForNpc(to); !bslug.empty()) {
                            checked += " http://skyrim.net/skybook/business/" + bslug;
                        }
                    }
                }
                lines.push_back(Line{ to, checked, false, boosted && !request && !reply ? "ad" : "", "", type });
                if (adType == "lfm_task") {
                    if (const auto lid = adInfo.value("lfm_id", 0u)) lines.back().tag = "lfm:" + std::to_string(lid);
                }
            }
            if (!lines.empty() && reply && Flag("wcReplies")) {   // it answers the request, with its quote above
                std::scoped_lock lock(g_lock);
                lines.back().re = adInfo.value("re", 0u);
                FillComment(lines.back());
            }
            if (request && !lines.empty()) {   // whoever can help reads it soon
                std::scoped_lock lock(g_lock);
                g_nextAd = std::min(g_nextAd, Clock::now() + Seconds(Rand(45.0f, 110.0f)));
            }
        }
        std::size_t repeats = 0;
        if (!whisper && !npcWhisper) {
            std::scoped_lock lock(g_lock);
            std::vector<Line> queued;
            for (const auto& p : g_posting) queued.push_back(p.line);
            repeats = DropRepeats(lines, g_log, queued, !ad);
            if (!news && Flag("wcReplies")) {   // 2.0.4: replies, not @Name
                for (auto& l : lines) if (!l.own) TidyReply(l);
            }
            // 2.9.3: Organic faction & business linking — when an NPC posts in [Recruit]/[Trade] or explicitly refers
            // to their own faction or workplace by name in chat, attach its clickable SkyBook link if none is present yet.
            {
                const auto bcat = Flare::BadgeCatalog();
                for (auto& l : lines) {
                    if (l.who.empty() || l.text.empty() || l.type == "news" || l.type == "system") continue;
                    const auto lowTxt = Util::Lower(l.text);
                    if (lowTxt.find("skyrim.net/") != std::string::npos) continue;
                    const auto wk = Util::Lower(l.who);
                    if (const auto bit = g_badgeOf.find(wk); bit != g_badgeOf.end() && !bit->second.empty() && bcat.is_object() && bcat.contains(bit->second)) {
                        const auto& bi = bcat[bit->second];
                        if (!bi.value("secret", false)) {
                            const auto flabel = Util::Lower(Util::JStr(bi, "label"));
                            if (l.type == "guild" || (!flabel.empty() && flabel.size() >= 5 && lowTxt.find(flabel) != std::string::npos)) {
                                l.text += " http://skyrim.net/skybook/group/" + bit->second;
                                continue;
                            }
                        }
                    }
                    if (l.type == "trade" || l.type == "guild" || l.type == "chat") {
                        const auto bname = Jobs::BusinessNameForNpc(l.who);
                        const auto bslug = Jobs::BusinessSlugForNpc(l.who);
                        if (!bname.empty() && !bslug.empty()) {
                            const auto bl = Util::Lower(bname);
                            if (bl.size() >= 5 && lowTxt.find(bl) != std::string::npos) {
                                l.text += " http://skyrim.net/skybook/business/" + bslug;
                            }
                        }
                    }
                }
            }
            // 2.8.4: Anti-hallucination guard for [LFM]: ambient/followup/event NPC turns never invent new [LFM] jobs
            // (real NPC [LFM] posts only come from grounded quest leads or PickLfmTask ads). Replies to an existing [LFM]
            // thread or answers to a player's [LFM] message stay in [LFM].
            if (!ad) {
                const bool playerWasLfm = (kind == "player" && Util::Lower(asked).find("[lfm]") != std::string::npos);
                for (auto& l : lines) {
                    if (l.type != "lfm") continue;
                    const auto* parent = l.re ? LineById(l.re) : nullptr;
                    const bool repliesLfm = (parent && parent->type == "lfm") || (l.own != 0 && std::any_of(lines.begin(), lines.end(), [&](const Line& x) { return x.order == l.own && x.type == "lfm"; }));
                    if (!repliesLfm && !playerWasLfm) {
                        logger::debug("World chat: demoted ungrounded [LFM] from {} to [Chat]: {}", l.who, l.text.substr(0, 80));
                        l.type = "chat";
                    }
                }
            }
            // 2.0.5: one message from each person at a time: a second line from someone in the same answer,
            // or while one of theirs is still waiting to be posted, is the same answer again in other words
            // (Valerica answered an @ twice); and a second reply from someone to the same post goes too.
            // Not for a selfie post, an ad, news or a god's word: those are posts of their own.
            if (!selfies && !ad && !news && !divine && !entry) {
                std::set<std::string> waiting;
                // 2.6.1: what you said is answered whatever else of theirs is still on its way: only another
                // answer to you counts then (the one you spoke to was silent because of an old post in the queue)
                const bool toYou = kind == "player";
                const auto you = Util::Lower(Util::PlayerName());
                const auto counts = [&](const Line& a_l) { return !toYou || (a_l.re && Util::Lower(a_l.reWho) == you) || Names(Util::Lower(a_l.text), you); };
                for (const auto& q : queued) {
                    if (!q.who.empty() && counts(q)) waiting.insert(Util::Lower(q.who));
                }
                std::set<std::pair<std::string, std::uint32_t>> replied;
                int seen = 0;
                for (auto it = g_log.rbegin(); it != g_log.rend() && seen < 30; ++it, ++seen) {
                    if (it->re && !it->who.empty()) replied.insert({ Util::Lower(it->who), it->re });
                    // posted since this turn was sent (still waiting then): the model did not see it, so a
                    // second line from them answers the same thing again
                    if (!it->who.empty() && it->ms >= sentMs && it->with.empty() && counts(*it)) waiting.insert(Util::Lower(it->who));
                }
                const auto before = lines.size();
                std::map<std::string, int> mine;   // 2.7.0: in a stretch of talk each may say two things
                std::erase_if(lines, [&](const Line& l) {
                    if (l.who.empty() || !l.with.empty()) return false;
                    const auto k = Util::Lower(l.who);
                    if (waiting.contains(k) || (l.re && replied.contains({ k, l.re }))) {
                        logger::debug("World chat: dropped a second message from {} ({})", l.who, l.text.substr(0, 80));
                        return true;
                    }
                    if (!q.thread || ++mine[k] >= 2) waiting.insert(k);
                    if (l.re) replied.insert({ k, l.re });
                    return false;
                });
                repeats += before - lines.size();
            }
            // 2.6.1: a word on the light under a picture whose own description has none is about nothing there
            std::erase_if(lines, [](const Line& l) {
                const auto* at = l.re ? LineById(l.re) : nullptr;
                if (!at || at->pic.empty() || !AboutTheLight(l.text + " ") || AboutTheLight(PictureText(at->pic) + " " + at->text + " ")) return false;
                logger::debug("World chat: left out a remark on a picture's light by {} ({})", l.who, l.text.substr(0, 80));
                return true;
            });
            TrimMentions(lines, g_log, queued);
            DropSpotlight(lines, kind);
            PlaceEmojis(lines, g_log, queued);
            ResolvePictures(lines, g_log, selfies || entry ? json{ { "who", to }, { "pictures", adInfo.value("pictures", json::array()) } } : json::object());
            StripFlareEmojis(lines);
            if (q.thread) {   // 2.7.0: what answered a message that was left out is left out too; the others get their place in it
                std::vector<int> order, own;
                for (const auto& l : lines) order.push_back(l.order), own.push_back(l.own);
                const auto stand = ThreadCore::Stand(order, own);
                std::size_t n = 0;
                const auto gone = std::erase_if(lines, [&](const Line&) { return !stand[n++]; });
                if (gone) logger::debug("World chat: {} message(s) of the talk answered one that was left out", gone);
                repeats += gone;
                const auto talk = g_nextThread++ << 8;
                for (auto& l : lines) l.key = talk | static_cast<std::uint32_t>(std::min(l.order, 255)), l.keyRe = l.own ? talk | static_cast<std::uint32_t>(std::min(l.own, 255)) : 0;
            }
            // 2.2.1: nobody is whispered an ad they did not ask for
            if (npcWhisper && !answer && !deal && Util::JStr(adInfo, "item").empty()) {
                const auto ads = std::erase_if(lines, [](const Line& l) { return Requests::Offers(l.text) || TypeFromText(l.text) == "trade"; });
                if (ads) logger::info("World chat: {}'s whisper was an ad nobody asked for: dropped", to);
            }
        }
        if (selfies && std::none_of(lines.begin(), lines.end(), [](const Line& l) { return !l.pic.empty(); })) {
            // The pictures go out even when the words came without them (or not at all): the first ones as a post.
            std::vector<Line> one{ Line{ to, lines.empty() ? std::string{} : lines.front().text, false, "", "", lines.empty() ? std::string("chat") : lines.front().type } };
            std::scoped_lock lock(g_lock);
            ResolvePictures(one, g_log, json{ { "who", to }, { "pictures", adInfo.value("pictures", json::array()) } });
            if (!one.empty() && !one.front().pic.empty()) lines = std::move(one);
        }
        if (entry) {   // 2.5.0: an answer to the host's post, with the picture the contest asks for
            const auto medium = Util::JStr(adInfo, "medium");
            const bool pic = medium == "meme" || medium == "selfie" || medium == "photo";
            std::erase_if(lines, [&](const Line& l) { return Util::Lower(l.who) != Util::Lower(to) || (pic && l.pic.empty()) || (!pic && l.text.size() < 6); });
            if (lines.size() > 1) lines.resize(1);
            for (auto& l : lines) {
                l.tag = "entry:" + Util::JStr(adInfo, "contest");
                l.type = "chat", l.more.clear();
                if (!pic) l.pic.clear(), l.cap.clear();
                l.re = adInfo.value("re", 0u);
                std::scoped_lock lock(g_lock);
                FillComment(l);
            }
            Contests::EntryMade(Util::JStr(adInfo, "contest"), !lines.empty());
        }
        if (divine && Util::JBool(adInfo, "host") && !lines.empty()) lines.front().tag = "about:" + Util::JStr(adInfo, "key"), Contests::HostSaid(to, lines.front().text);   // 2.7.1; 2.8.0: its card under it
        if (ad && repeats) NoteRowTrouble(false);
        logger::info("World chat: {} {} answered, {} message(s){}", kind, q.rides ? "that rode along" : q.thread ? "talk" : "turn", lines.size(),
            repeats ? std::format(" ({} repeat(s) dropped)", repeats) : std::string{});
        if (lines.empty()) logger::debug("World chat: nothing usable in: {}", text.substr(0, 500));
        // Memories first: QueueLines moves the lines out (before 1.11.0 the memories were written from the
        // emptied lines: every NPC whisper was remembered by nobody, and yours read "I whispered back: """).
        if (whisper && !lines.empty()) RememberWhisper(to, asked, lines);
        if (npcWhisper && !lines.empty()) RememberNpcWhisper(lines);
        if (ad && !lines.empty() && Offers::On() && !Util::JStr(adInfo, "item").empty()) {   // the model's words on a card (dcWords)
            const auto t = Util::JStr(adInfo, "type");
            if (t == "sell" || t == "answer") lines.front().deal = Offers::FromAd(to, adInfo, t == "answer" ? Util::JStr(adInfo, "asker") : std::string{}, false);
        }
        if (ad && !lines.empty() && !lines.front().deal && Util::JStr(adInfo, "type") == "answer") Deals::Answered(Util::JStr(adInfo, "asker"), to, adInfo);   // 2.3.0
        if (npcWhisper && !between && !lines.empty() && !Util::JStr(adInfo, "item").empty()) Deals::Offered(to, Util::JStr(adInfo, "item"), adInfo.value("price", 0));
        {
            std::scoped_lock lock(g_lock);
            if (kind == "ambient" || kind == "followup" || kind == "event") g_lanes.lines += static_cast<int>(lines.size());
            QueueLines(lines, kind, q.thread, q.rides, q.direct);
            if (!whisper && !npcWhisper && !q.rides) g_lastKind = kind;
        }
    }

    // The whole answer: the talk, and each line that rode along read as the turn of its own it used to be.
    void ReadAnswer(const Asked& q, const std::vector<Asked>& a_riders, const std::string& a_text)
    {
        if (a_riders.empty()) {
            Use(q, a_text);
            return;
        }
        std::vector<ThreadCore::Want> wants;
        for (const auto& r : a_riders) wants.push_back({ r.kind == "news", r.to });
        const auto parts = ThreadCore::Take(a_text, wants, q.writers);
        if (!parts.talk.empty()) Use(q, parts.talk);
        for (std::size_t i = 0; i < a_riders.size(); ++i) {
            if (!parts.extra[i].empty()) Use(a_riders[i], parts.extra[i]);
            else logger::info("World chat: the {} that rode along was not written", a_riders[i].kind == "news" ? std::string("news") : a_riders[i].kind + " by " + a_riders[i].to);
        }
    }

    void Send(json a_ctx, std::string a_kind)
    {
        Util::Spawn("World chat turn", [ctx = std::move(a_ctx), kind = std::move(a_kind)]() mutable {
            try {
            json profiles = json::array();
            auto focus = FocusNames(ctx);
            for (const auto& r : ctx.value("riders", json::array())) {   // 2.7.0: and whoever's ad rides along
                if (const auto n = Util::JStr(r, "to"); Util::JStr(r, "kind") == "ad" && !n.empty() && std::find(focus.begin(), focus.end(), n) == focus.end()) focus.push_back(n);
            }
            for (const auto& name : focus) {
                if (const auto found = FindActor(name); found && found->first) {
                    profiles.push_back({ { "name", name }, { "uuid", found->first } });
                }
            }
            ctx["profiles"] = profiles;
            ctx["bios"] = Flag("cmBios");   // 2.7.0: who they are, from SkyrimNet's biography, beside how they speak
            Familiarize(ctx);   // 2.1.4
            const auto variant = SnLink::Row();   // 2.1.4: another row, Oculory's own, or SkyrimNet's default when Oculory's has no model
            Asked q;
            q.kind = kind;
            q.thread = ctx.value("thread", false);
            q.direct = ctx.value("direct_player", false);
            // 2.0.2: read without throwing whatever the trigger holds (a null "ad" made value() throw type_error.306)
            if (ctx.contains("trigger") && ctx["trigger"].is_object() && ctx["trigger"].contains("ad") && ctx["trigger"]["ad"].is_object()) q.ad = ctx["trigger"]["ad"];
            const bool one = kind == "ad" || kind == "news" || kind == "divine" || kind == "npcwhisper" || kind == "selfies" || kind == "entry";
            const bool two = kind == "whisper" || (kind == "npcwhisper" && Util::JBool(q.ad, "between") && !Util::JBool(q.ad, "answer"));
            q.maxLines = AboutDeal(q) ? 4 : two ? 2 : one ? 1 : ctx.value("max_lines", 3);
            q.to = ctx["trigger"].value("to", std::string{});
            q.asked = ctx["trigger"].value("text", std::string{});
            for (const auto& n : ctx.value("speakers", json::array())) {
                if (n.is_string()) q.writers.push_back(n.get<std::string>());
            }
            for (const auto& c : ctx.value("chat", json::array())) q.chatIds.push_back(c.value("id", 0u));
            if (kind == "news") q.about = q.writers;
            std::vector<Asked> riders;   // 2.7.0: what rides along
            for (const auto& r : ctx.value("riders", json::array())) {
                Asked x;
                x.kind = Util::JStr(r, "kind"), x.to = Util::JStr(r, "to"), x.rides = true, x.maxLines = 1;
                if (r.contains("ad") && r["ad"].is_object()) x.ad = r["ad"];
                for (const auto& n : r.value("about", json::array())) if (n.is_string()) x.about.push_back(n.get<std::string>());
                riders.push_back(std::move(x));
            }
            {
                std::scoped_lock lock(g_lock);
                ++(kind == "player" || kind == "whisper" ? g_lanes.you : Talk(kind) ? g_lanes.talks : g_lanes.alone);
                g_lanes.along += static_cast<int>(riders.size());
            }
            logger::info("World chat: {} turn{}{} ({} in the channel, {} line(s) of chat, {} event(s), LLM row '{}')", kind, q.thread ? std::format(", a talk of up to {}", q.maxLines) : std::string{},
                riders.empty() ? std::string{} : std::format(", {} riding along", riders.size()), ctx.value("roster_total", ctx["roster"].size()), ctx["chat"].size(), ctx["events"].size(), variant);
            if (const auto speakers = ctx.value("speakers", json::array()); !speakers.empty()) {
                std::string names;
                for (const auto& n : speakers) names += (names.empty() ? "" : ", ") + n.get<std::string>();
                logger::debug("World chat: this turn's writers: {}", names);
            }
            q.sentMs = WallMs();
            for (auto& r : riders) r.sentMs = q.sentMs;
            // 2.7.0: whoever posts their pictures stands there waiting for it: a prompt of its own with what that needs
            const auto* prompt = kind == "selfies" && Merge() ? kSelfiePrompt : kPrompt;
            const bool queued = PublicSendCustomPromptToLLM(prompt, variant.c_str(), Util::Dump(ctx).c_str(),
                [q, riders, kind](const char* a_response, int a_success) {
                    try {   // SkyrimNet's thread: an exception here would end the game, and the turn would never finish
                    std::string text = a_response ? a_response : "";
                    if (!a_success) {
                        logger::warn("World chat: the {} turn failed: {}", kind, text.substr(0, 300));
                        SnLink::RowFailed(text);   // 2.1.4: a row with no model: SkyrimNet's default model from now on
                        if (Util::Lower(text).find("timeout") != std::string::npos || Util::Lower(text).find("timed out") != std::string::npos) NoteRowTrouble(true);
                        Finish(false);
                        return;
                    }
                    ReadAnswer(q, riders, text);
                    Finish(true);
                    } catch (const std::exception& e) {
                        logger::error("World chat: the {} turn's answer could not be used: {}", kind, e.what());
                        Finish(false);
                    } catch (...) {
                        logger::error("World chat: the {} turn's answer could not be used", kind);
                        Finish(false);
                    }
                });
            if (!queued) {
                logger::warn("World chat: SkyrimNet did not take the {} turn (is the template '{}' installed?)", kind, prompt);
                Finish(false);
            }
            } catch (const std::exception& e) {   // the turn never reached SkyrimNet: free the channel for the next one
                logger::error("World chat: the {} turn could not be sent: {}", kind, e.what());
                Finish(false);
            } catch (...) {
                logger::error("World chat: the {} turn could not be sent", kind);
                Finish(false);
            }
        });
    }

    json PagesFor(const std::string& a_kind, const std::string& a_text, const std::string& a_to);   // 2.6.4
    // 2.7.0 (wcMerge): the next talk takes up to three pieces of other business with it, the longest waiting first:
    // [{k: "A", kind, to, ad, about [names], labels [who they are], past [the last news not among the lines shown]}].
    json GetOn()   // game thread
    {
        json out = json::array();
        std::scoped_lock lock(g_lock);
        while (!g_riders.empty() && out.size() < 3) {
            const auto r = std::move(g_riders.front());
            g_riders.pop_front();
            if (r.kind != "news" && (g_dead.contains(Util::Lower(r.to)) || (r.kind == "ad" && AwayWhy(r.to)))) continue;   // gone meanwhile
            json past = json::array();
            if (r.kind == "news") {   // so that it is not told twice, further back than the lines a turn reads
                const auto v = Config::Get("snSmartBack");
                const auto back = static_cast<std::size_t>(std::clamp(v.is_number() ? v.get<int>() : 500, 50, 1000));
                for (std::size_t i = g_log.size(), seen = 0; i-- > 0 && seen < back && past.size() < 6; ++seen) if (g_log[i].type == "news") past.push_back(Util::Utf8Prefix(g_log[i].text, 110));
            }
            out.push_back({ { "k", std::string(1, static_cast<char>('A' + out.size())) }, { "kind", r.kind }, { "to", r.to }, { "ad", r.ad }, { "about", r.about }, { "labels", r.labels }, { "past", past } });
        }
        return out;
    }
    void Ride(std::string a_kind, std::string a_to, json a_ad)   // game thread: it waits for the next talk
    {
        Rider r{ std::move(a_kind), std::move(a_to), a_ad.is_object() ? std::move(a_ad) : json::object(), {}, {}, Clock::now() };
        std::scoped_lock lock(g_lock);
        if (r.kind == "news") {
            r.about = PickSpeakers("news", "", 2);
            for (const auto& n : r.about) {
                const auto* m = MemberOf(n);
                r.labels.push_back(!m || m->role.empty() ? n : n + " (" + m->role + ")");
            }
            if (r.about.empty()) return;
        }
        logger::debug("World chat: {}{} rides along with the next talk", r.kind, r.to.empty() ? std::string{} : " by " + r.to);
        g_riders.push_back(std::move(r));
        while (g_riders.size() > 5) g_riders.pop_front();
    }
    void StartTurn(const std::string& a_kind, const std::string& a_text, const std::string& a_to = {}, const json& a_adIn = json::object(), bool a_direct = false)
    {
        const json a_ad = a_adIn.is_object() ? a_adIn : json::object();   // always an object: the prompt and the code read its fields
        RebuildRoster();
        {
            std::scoped_lock lock(g_lock);
            if (g_roster.empty()) {
                logger::debug("World chat: nobody is in the channel");
                return;
            }
        }
        json ctx;
        try {
            ctx = BuildContext(a_kind, a_text, a_to, a_ad);
            if (a_direct) ctx["direct_player"] = true;
            ctx["pages"] = PagesFor(a_kind, a_text, a_to);   // 2.6.4
            // 2.8.3: resolve Oculory links outside g_lock (Links::ForPrompt reads WorldChat::People/Profile)
            if (a_kind != "ad" && a_kind != "news" && a_kind != "npcwhisper") {
                std::string said = a_text;
                if (ctx.contains("chat") && ctx["chat"].is_array()) {
                    const auto& ch = ctx["chat"];
                    const std::size_t from = ch.size() > 6 ? ch.size() - 6 : 0;
                    for (std::size_t i = from; i < ch.size(); ++i) said += "\n" + Util::JStr(ch[i], "text");
                }
                if (auto lnks = Links::ForPrompt(said); lnks.is_array() && !lnks.empty()) ctx["links"] = std::move(lnks);
            }
            if (Merge() && Talk(a_kind)) ctx["riders"] = GetOn();   // 2.7.0
        } catch (const std::exception& ex) {   // 1.12.0 and 1.13.0 ended the game here on a player's whisper
            logger::error("World chat: the {} turn could not be prepared: {}", a_kind, ex.what());
            return;
        }
        g_busy = true;
        Send(std::move(ctx), a_kind);
    }

    // ---- memories and world knowledge --------------------------------------------------------------------------
    void FlushBurst(bool a_force)
    {
        std::vector<Line> burst;
        std::vector<std::uint32_t> followerRefs;
        {
            std::scoped_lock lock(g_lock);
            if (g_burst.empty()) return;
            if (!a_force && Clock::now() - g_burstLast < 60s && g_burst.size() < 12) return;
            burst.swap(g_burst);
            for (const auto& f : g_followers) followerRefs.push_back(f.ref);
        }
        if (!Flag("wcRemember") || !PublicAddMemory) return;
        Util::Spawn("WorldChat.cpp:3027 worker", [burst = std::move(burst), followerRefs = std::move(followerRefs)]() {
            std::string text = "In the world chat:";
            const auto start = burst.size() > 10 ? burst.size() - 10 : 0;
            std::set<std::string> speakers;
            for (std::size_t i = start; i < burst.size(); ++i) {
                text += "\n" + (burst[i].who.empty() ? "[" + std::string(TypeTag(burst[i].type)) + "] " : burst[i].who + ": ") + Readable(burst[i]);
                if (!burst[i].who.empty() && !burst[i].player && burst[i].group != "divine") speakers.insert(burst[i].who);
            }
            std::set<std::uint32_t> owners(followerRefs.begin(), followerRefs.end());
            for (const auto& name : speakers) {
                if (const auto found = FindActor(name); found && found->second) owners.insert(found->second);
            }
            int stored = 0;
            for (const auto id : owners) {
                if (id && PublicAddMemory(id, text.c_str(), 0.3f, "EXPERIENCE", "", "", "[\"world_chat\"]", "[]") > 0) ++stored;
            }
            logger::info("World chat: remembered by {} of {} ({} line(s))", stored, owners.size(), burst.size() - start);
        });
    }

    // 2.2.1: how people behave on the network, for a talk that touches on it (not always in the prompt), by what is
    // switched on: nobody knows of friends, memes or shorts that this game does not have.
    // 2.6.5: a_part 0 all of it, 1 to 4 one subject each, so a talk gets what it touches and not the whole.
    std::string HabitsText(int a_part = 0)
    {
        static constexpr const char* kStart[] = { "How people use their resonators and Oculory in Skyrim:", "How people react to each other in Skyrim's world chat:", "What people share on the resonance network, on SkyBook and in memes:",
            "How people buy, sell and find work through their resonators:", "What the gods, hosts, moderators and dragons do on the resonance network, quests and contests:" };
        std::string t = kStart[std::clamp(a_part, 0, 4)];
        const auto in = [a_part](int a_which) { return !a_part || a_part == a_which; };
        if (in(1)) {
            if (Flag("wcFlare") && Flag("wcReactions")) {
                t += " Whoever reads a post in the world chat can answer it with a small picture. A thumbs-up, a heart, laughter, fire, a salute or applause resonates with it and "
                     "raises its writer's renown; a thumbs-down, a red face, a clown, a cap (it is a lie) or a pouring salt shaker (the writer is salty: bitter, whining, a sore loser) strikes it "
                     "with dissonance and lowers it. People stack the same picture under a post or set another against it, so a good joke or a stupid boast gathers a crowd.";
                if (Flag("wcNpcHype")) t += " Once a day most people also hype a post they really favour, which pushes it up for everyone.";
            }
        }
        if (in(1)) {   // 2.6.6
            t += " Putting @ before a name calls that person: their device chimes and the post stands out for them; calling somebody for nothing is a nuisance. "
                 "Whoever wrote a post can change it afterwards, which everyone sees, or take it back, and a good one is passed on to another channel or a friend with its writer's name on it.";
            if (Flag("wcMarks")) t += " Words can be set bold, slanted, struck out for a joke, or hidden until one touches them, for a secret or an ending.";
        }
        if (in(2)) {
            if (Flag("sbFriends")) t += " On SkyBook people send each other friend requests, which may be accepted or declined; who can't stand somebody blocks them, which everyone sees.";
            if (Flag("wcPictures")) t += " They post pictures: selfies, photos of what they saw, and memes, a picture of a face or a pose with a few words on it.";
            if (Flag("wcModernMemes") || Flag("wcMemeTalk")) {
                t += " Sayings go round as memes too, such as \"six seven\" (it means nothing, which is the joke), \"let him cook\", or losing aura points for something embarrassing; "
                     "the young and the idle quote them, and the old often miss the joke.";
            }
            if (Walls::On()) t += " Friends write on each other's pages on SkyBook, where everyone can read it.";
            if (Minds::On() && Flag("cmPages")) t += " People keep a status on their page there, and a few words about themselves.";   // 2.7.0
            if (Whereabouts::On()) t += " A page on SkyBook shows where its owner is to everyone, to friends or to nobody, as they choose. Telling the channel where someone is who keeps it back is doxxing, and the gods who keep the network punish it.";
        }
        if (in(1) && Flag("wcSandboxCourt")) t += " Staring at a resonator at a jarl's court is bad manners, and people are told off for it.";
        if (in(3)) {
            t += " A whisper is private and people send one only with a reason. A merchant who whispers wares at strangers is thought a nuisance; whoever wants something asks in the world chat, "
                 "and a merchant who has it in stock may then whisper an offer.";
            if (Flag("wcTradeChannel")) t += " Buying and selling have a channel of their own, Trade: WTS offers a thing, WTB asks for one; World is for everything else.";   // 2.3.0
            if (Offers::On()) t += " Things for sale come with a card showing the thing, how many are left and the price; one buys, haggles or refuses right there, and it says when all are sold. Several things in one post have a small button each. Whoever has what somebody asks for sells it to them the same way.";
            if (Deals::On()) t += " What two people settle in a whisper is a deal: the gold is paid, the goods or the work follow, and most keep their word.";
            if (Economy::On()) t += " SkyBook shows what someone does for a living, where and since when, and shops and businesses have pages there; the Network tells of shortages and prices.";
        }
        if (in(4)) {
            if (Ledger::On()) t += " The network also counts what people do and gives achievements for it in Bronze, Silver, Gold and Aetherium, some of them secret; people collect them and brag, or pretend not to care.";
            t += " Whoever wants to know how any of it works looks it up in the Lexicon, a guide on Oculory that the Dwemer began and the gods keep adding to. The gods quote it in chat: blue words open the entry.";
            if (Moderators::On()) t += " All the gods and Daedric Princes keep order in World chat as its moderators, and each day two of them, a Divine and a Prince, are the day's moderators. They warn whoever spams, hounds somebody or gives them away, and curse those who go on: a day of speaking only in cheese, a cheese wheel for a head, a chicken that follows and pecks them. Everyone can see such a curse, laughs about it or keeps their distance, and knows it passes, sooner with an apology. Whoever thinks a god was wrong says so to them in World: they look at it again, and have been known to take it back.";
            if (Moderators::On() && Flag("mdMotd")) t += " Each morning the day's two moderators each have a message of the day for everybody, pinned on Skyrim.net's front page and read out in World.";   // 2.6.0
            if (Contests::On()) {   // 2.5.0, 2.7.1
                t += " Something else is a host: whichever gods, Princes and dragons have set the channel something that day are the day's hosts. They make up quests and challenges for everyone on the network, one or a few for the day, one or a few bigger ones for the week, as their mood has it, now and then a special event. "
                     "A host announces their own, tells whoever asks what is to be done, how and until when, helps, reminds and teases, judges, and pays out in Flare points and renown. Asked who hosts today or who the chat host is, people name those, not the day's moderators.";
                t += " Quests are worth doing: Flare points buy ornaments for one's name and portrait in the Flare market, renown is one's standing, and whoever pleases one host more than anybody becomes their champion. Some do every one of them, some only for a god they revere, some compare, brag, ask for help or complain, and some say they are above it.";
                if (Flag("chOn")) t += " A challenge is a contest, such as the meme of the day or the worst pickup line: one entry each, the channel likes or dislikes, and the host picks the winner, often rudely and not always the one the crowd wanted. "
                                       "Winners hang in the Hall of Echoes on Oculory, each with a code such as H27, and people cite those codes, brag about their own and feel robbed.";
            }
        }
        return t;
    }

    // wcAware / wcLore as SkyrimNet world knowledge, found again by display name. Worker thread.
    std::mutex g_knowledgeLock;   // one sync at a time: two at once would both add

    void EnsureKnowledge()
    {
        if (!PublicGetWorldKnowledge || !PublicAddWorldKnowledge || !PublicRemoveWorldKnowledge) return;
        Util::Spawn("WorldChat.cpp:3053 worker", []() {
            std::scoped_lock knowledge(g_knowledgeLock);
            for (int i = 0; i < 60 && PublicIsMemorySystemReady && !PublicIsMemorySystemReady(); ++i) std::this_thread::sleep_for(1s);
            const bool on = On() && Available();
            const bool aware = on && Flag("wcAware");
            const bool lore = aware && Flag("wcLore"), smart = Flag("snSmart");
            // All of it: SkyrimNet lists the first maxCount entries in its own order, and with a big knowledge pack
            // installed ours were past the first 1000, so they were never found and were added again on every load.
            json list;
            try {
                list = json::parse(PublicGetWorldKnowledge(1000000));
            } catch (...) {
                return;
            }
            if (!list.is_array()) list = list.value("entries", json::array());
            // What NPCs actually get, to check against when the list seems to lack ours (always-injected ones, and the
            // lore by a search for it).
            const auto present = [](const char* a_name) {
                int count = 0;
                if (!PublicGetWorldKnowledgeForActor) return count;
                std::set<std::string> seen;
                for (const char* query : { "", "world chat Dwemer resonators", "how people use their resonators and Oculory: reactions, friends, memes, whispers" }) {
                    try {
                        const auto got = json::parse(PublicGetWorldKnowledgeForActor(0x14, 500, query));
                        if (!got.is_array()) continue;
                        for (const auto& e : got) {
                            if (e.is_object() && e.value("display_name", std::string{}) == a_name &&
                                seen.insert(e.value("content", std::string{})).second) ++count;
                        }
                    } catch (...) {}
                }
                return count;
            };
            // Ours by name, or by the start of any text an earlier version wrote (entries added before the name was
            // read back, or by a version whose text differed), so no copy is left behind to repeat in every prompt.
            const auto ours = [](const json& a_e, const char* a_name, std::initializer_list<const char*> a_starts) {
                if (!a_e.is_object()) return false;
                if (a_e.value("display_name", std::string{}) == a_name || a_e.value("displayName", std::string{}) == a_name) return true;
                const auto content = a_e.value("content", std::string{});
                for (const char* start : a_starts) {
                    if (content.starts_with(start)) return true;
                }
                return false;
            };
            const auto sync = [&](const char* a_name, const char* a_content, bool a_always, bool a_want, std::initializer_list<const char*> a_starts) {
                bool have = false;
                int removed = 0;
                for (const auto& e : list) {
                    if (!ours(e, a_name, a_starts)) continue;
                    const bool same = e.value("content", std::string{}) == a_content && e.value("always_inject", a_always) == a_always;
                    if (a_want && !have && same) {
                        have = true;
                        continue;
                    }
                    if (PublicRemoveWorldKnowledge(e.value("id", 0))) ++removed;
                }
                if (removed) logger::info("World chat: {} old or extra world knowledge '{}' entr{} removed", removed, a_name, removed == 1 ? "y" : "ies");
                if (a_want && !have) {
                    if (const int there = removed ? 0 : present(a_name); there > 0) {   // there, but not in the list: add no more
                        logger::warn("World chat: SkyrimNet gives NPCs {} world knowledge '{}' entr{} but did not list {}, so none is added; "
                                     "remove extra copies on SkyrimNet's World Knowledge page", there, a_name, there == 1 ? "y" : "ies", there == 1 ? "it" : "them");
                        return;
                    }
                    const int id = PublicAddWorldKnowledge(a_content, "", a_always, 0.8f, a_name);
                    logger::info("World chat: world knowledge '{}' {}", a_name, id > 0 ? "added" : "refused");
                }
            };
            int ourCount = 0;
            for (const auto& e : list) {
                if (e.is_object() && (e.value("display_name", std::string{}) == kAwareName || e.value("display_name", std::string{}) == kLoreName ||
                                          e.value("display_name", std::string{}).starts_with("Oculory: "))) ++ourCount;
            }
            logger::debug("World chat: SkyrimNet lists {} world knowledge entries, {} of them World chat's", list.size(), ourCount);
            sync(kAwareName, smart ? kAwareShort : kAware, true, aware, { "Across Skyrim, its notable people", "Skyrim's notable people (jarls", "Skyrim has a world chat" });
            // 2.6.5 (snSmart): in subjects, so a talk that touches on one gets that one: about a fifth of the whole
            const std::string all = kLore;
            const auto flareAt = all.find("Guilds, courts and orders tune"), sitesAt = all.find("A resonator also opens Oculory");
            sync(kLoreName, smart ? all.substr(0, flareAt).c_str() : kLore, false, lore, { "The world chat runs" });
            sync("Oculory: badges, renown and flare", ("On the resonance network: " + all.substr(flareAt, sitesAt - flareAt)).c_str(), false, lore && smart, { "On the resonance network: Guilds" });
            sync("Oculory: its sites, parties and factions", ("On the resonance network: " + all.substr(sitesAt)).c_str(), false, lore && smart, { "On the resonance network: A resonator" });
            const auto habits = HabitsText();
            sync(kHabitsName, habits.c_str(), false, aware && !smart, { "How people use their resonators and Oculory in Skyrim:" });
            constexpr std::pair<const char*, const char*> kSubjects[] = { { "Oculory: reactions and manners", "How people react to each other in Skyrim's" }, { "Oculory: friends, pictures and memes", "What people share on the resonance network" },
                { "Oculory: trade, deals and work", "How people buy, sell and find work through" }, { "Oculory: gods, quests and contests", "What the gods, moderators and dragons do" } };
            for (int i = 0; i < 4; ++i) {
                const auto text = HabitsText(i + 1);
                sync(kSubjects[i].first, text.c_str(), false, aware && smart && !text.ends_with(':'), { kSubjects[i].second });
            }
        });
    }

    // After a load: members already dead in this game (killed before World chat was installed, or while it was off)
    // leave the channel. SkyrimNet knows where each actor is (PublicSearchActors); the game says whether it is dead.
    void CheckDead()
    {
        if (!PublicSearchActors) return;
        std::vector<std::string> names;
        {
            std::scoped_lock lock(g_lock);
            for (const auto& m : g_seeded) {
                if (m.group != "divine") names.push_back(m.name);
            }
            for (const auto& m : g_met) names.push_back(m.name);
        }
        Util::Spawn("WorldChat.cpp:3143 worker", [names = std::move(names)]() {
            for (int i = 0; i < 60 && PublicIsMemorySystemReady && !PublicIsMemorySystemReady(); ++i) std::this_thread::sleep_for(1s);
            std::vector<std::pair<std::string, std::uint32_t>> found;
            for (const auto& name : names) {
                if (!g_worldReady.load()) return;
                if (const auto a = FindActor(name); a && a->second) found.emplace_back(name, a->second);
            }
            Util::RunOnGameThread([found = std::move(found)]() {
                int dead = 0;
                for (const auto& [name, id] : found) {
                    auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
                    if (!actor || !actor->IsDead()) continue;
                    std::scoped_lock lock(g_lock);
                    if (g_dead.insert(Util::Lower(name)).second) ++dead;
                }
                if (dead) logger::info("World chat: {} member(s) already dead in this game left the channel", dead);
                RebuildRoster();
            });
        });
    }

    // ---- world events ------------------------------------------------------------------------------------------
    void AddEvent(std::string a_text)
    {
        std::scoped_lock lock(g_lock);
        if (!g_events.empty() && g_events.back() == a_text) return;
        g_events.push_back(a_text);
        while (g_events.size() > 12) g_events.pop_front();
        g_newEvents.push_back(std::move(a_text));
        while (g_newEvents.size() > 4) g_newEvents.pop_front();
    }

    std::unordered_map<std::string, Clock::time_point> g_questSeen;

    // An occupation for a Hardcore announcement, as WoW names a class: from the person's role in the channel, what
    // they sell or teach, or their class; "Citizen" when nothing says more.
    std::string Occupation(RE::TESNPC* a_base, const std::string& a_name)
    {
        std::string text;
        {
            std::scoped_lock lock(g_lock);
            for (const auto& m : g_roster) {
                if (Util::Lower(m.name) == Util::Lower(a_name)) text += " " + Util::Lower(m.role);
            }
            if (a_base) {
                if (const auto it = g_vendorInfo.find(a_base->GetFormID()); it != g_vendorInfo.end()) text += " " + Util::Lower(it->second.role);
            }
        }
        std::string cls = a_base && a_base->npcClass && a_base->npcClass->GetName() ? Util::GameText(a_base->npcClass->GetName()) : "";
        text += " " + Util::Lower(cls);
        static constexpr std::pair<const char*, const char*> kWords[] = { { "high king", "High King" }, { "jarl", "Jarl" },
            { "steward", "Steward" }, { "housecarl", "Housecarl" }, { "court wizard", "Court Wizard" }, { "thane", "Thane" },
            { "emissary", "Emissary" }, { "legate", "Legate" }, { "general", "General" }, { "daedric prince", "Daedric Prince" },
            { "bard", "Bard" }, { "blacksmith", "Blacksmith" }, { "smith", "Blacksmith" }, { "innkeeper", "Innkeeper" },
            { "alchemist", "Alchemist" }, { "priest", "Priest" }, { "carriage", "Carriage Driver" }, { "stablemaster", "Stablemaster" },
            { "sword for hire", "Sellsword" }, { "sellsword", "Sellsword" }, { "fence", "Fence" }, { "merchant", "Merchant" },
            { "trainer", "Trainer" }, { "vampire", "Vampire" }, { "assassin", "Assassin" }, { "thief", "Thief" },
            { "companion", "Companion" }, { "mage", "Mage" }, { "wizard", "Wizard" }, { "scholar", "Scholar" },
            { "hunter", "Hunter" }, { "farmer", "Farmer" }, { "miner", "Miner" }, { "guard", "Guard" }, { "soldier", "Soldier" },
            { "warrior", "Warrior" }, { "archer", "Archer" } };
        for (const auto& [word, title] : kWords) {
            if (text.find(word) != std::string::npos) return title;
        }
        return "Citizen";
    }

    // A WoW Hardcore style death announcement: "Nazeem the level 9 Redguard Merchant has been slain by Uthgerd the
    // Unbroken in Whiterun!" Game thread.
    std::string HardcoreLine(RE::Actor* a_victim, RE::TESNPC* a_base, const std::string& a_name, const std::string& a_killer)
    {
        std::string race;
        if (auto* r = a_victim->GetRace(); r && r->GetName() && *r->GetName()) race = Util::GameText(r->GetName());
        std::string place;
        auto* loc = a_victim->GetCurrentLocation();
        for (int i = 0; loc && place.empty() && i < 4; ++i, loc = loc->parentLoc) {
            if (loc->GetName() && *loc->GetName()) place = Util::GameText(loc->GetName());
        }
        std::string text = a_name + " the level " + std::to_string(a_victim->GetLevel()) + " " + (race.empty() ? "" : race + " ") +
                           Occupation(a_base, a_name) + (a_killer.empty() ? " has died" : " has been slain by " + a_killer);
        return text + (place.empty() ? "" : " in " + place) + "!";
    }

    void HandleSnEvent(const json& a_ev)
    {
        const auto type = Str(a_ev, "type");
        const auto data = DataOf(a_ev);
        const auto origin = static_cast<RE::FormID>(U64(a_ev, "originatingActorFormId"));
        const auto target = static_cast<RE::FormID>(U64(a_ev, "targetActorFormId"));
        const auto player = Util::PlayerName();

        if (type == "dialogue" || type == "dialogue_player_text" || type == "dialogue_player_stt") {
            const RE::FormID other = origin == kPlayer ? target : target == kPlayer ? origin : 0;
            auto* actor = other ? RE::TESForm::LookupByID<RE::Actor>(other) : nullptr;
            auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!base || !base->IsUnique() || actor->IsPlayerRef()) return;
            const char* raw = actor->GetName();
            if (!raw || !*raw) return;
            const auto name = Util::GameText(raw);
            std::scoped_lock lock(g_lock);
            const auto key = Util::Lower(name);
            for (const auto& m : g_seeded) {
                if (Util::Lower(m.name) == key) return;
            }
            std::erase_if(g_met, [&](const Member& m) { return Util::Lower(m.name) == key; });
            g_met.insert(g_met.begin(), { name, "someone " + player + " has met", "met", base->GetFormID() });
            if (g_met.size() > 40) g_met.resize(40);
            return;
        }
        if (type == "death") {
            auto* victim = origin ? RE::TESForm::LookupByID<RE::Actor>(origin) : nullptr;
            auto* base = victim ? victim->GetActorBase() : nullptr;
            if (!base || !base->IsUnique() || victim->IsPlayerRef()) return;
            const char* raw = victim->GetName();
            if (!raw || !*raw) return;
            const auto name = Util::GameText(raw);
            std::string killer;
            if (auto* k = target ? RE::TESForm::LookupByID<RE::Actor>(target) : nullptr) killer = k->IsPlayerRef() ? player : Util::GameText(k->GetName() ? k->GetName() : "");
            const bool member = !GroupOf(name).empty();
            if (member) {
                std::scoped_lock lock(g_lock);
                g_dead.insert(Util::Lower(name));
            }
            logger::info("World chat: {} died{}", name, member ? " (leaves the channel)" : "");
            // A death is a spoiler: unless wcEventDeaths is on, a member only "left the channel" and nobody talks of it.
            if (!Flag("wcEventDeaths")) {
                if (member && Flag("wcShowLeft")) Post(Line{ "", name + " left the channel.", false, "", "", "system" });
                return;
            }
            Post(Line{ "", HardcoreLine(victim, base, name, killer), false, "", "", "hardcore" });
            AddEvent(name + (killer.empty() ? " died." : " was killed by " + killer + "."));
            return;
        }
        // SNC:SN-WORLD-EVENTS: SkyrimNet event types (and data fields) World chat reacts to.
        if (type == "quest_start_stop" || type == "quest_stage") {
            const auto quest = Str(data, "quest");
            if (quest.empty() || Util::Lower(quest).starts_with("misc")) return;
            const bool started = Has(data, "started") && data["started"].is_boolean() && data["started"].get<bool>();
            if (type == "quest_start_stop" && !started) {   // a deed: the player and the party finished it
                bool fresh = false;
                {
                    std::scoped_lock lock(g_lock);
                    fresh = g_questsDone.insert(Util::Lower(quest)).second;
                }
                if (fresh) TellPartyDeed("finished \"" + quest + "\"", 5, 3);
            }
            // A quest taken up or moving on is the player's own business: nobody in the channel could know it. Only one
            // done is heard of (with wcDeeds, as the deed's news above).
            if (!Flag("wcEventQuests") || type == "quest_stage" || started || Flag("wcDeeds")) return;
            const auto now = Clock::now();
            if (auto it = g_questSeen.find(quest); it != g_questSeen.end() && now - it->second < 10min) return;
            g_questSeen[quest] = now;
            AddEvent(player + " finished the quest \"" + quest + "\".");
            return;
        }
        if (type == "dragon_soul") {
            auto dragon = Str(data, "dragon_name");
            if (dragon.empty()) dragon = "a dragon";
            if (Flag("wcDeeds")) {   // the Dragonborn's deed alone; TellDeed tells it to the prompt as well
                TellDeed({ player }, { 4 }, player + " absorbed the soul of " + dragon + " (+4 renown).");
                return;
            }
            if (!Flag("wcEventDragonSouls")) return;
            AddEvent(player + " absorbed the soul of " + dragon + ".");
        }
    }

    // An NPC asked in a talk ("tell your mother in the world chat...") posts in World or whispers someone, through
    // SkyrimNet's action system: the dialogue model picks the action and writes the message. Posted from the clock.
    std::string ResolveName(const std::string& a_typed);

    // ---- Whispers are private (2.0.0) ---------------------------------------------------------------------------
    // World chat is one channel that everyone with a resonator reads, the player one of them: any NPC brings up its
    // latest lines in a talk (RecallText), followers as much as anyone. 1.10.0 to 1.17.0 also put what the player wrote
    // and read there into their followers' recent events (wcFollowersSee, the 'oculory_world_seen' event type), whispers
    // either way included: a whisper is read by the two who whisper and no one else, so that is gone.

    // ---- Saying it out loud ------------------------------------------------------------------------------------------
    // Now and then (wcTalkChance, % of the posts that qualify, at most one in 90 s) a post is brought up out loud in
    // ordinary SkyrimNet dialogue: someone of the channel beside the player who just posted talks about their own post to
    // those around, or another person beside them (a follower, a named NPC close by) points out that they saw it; for
    // the player's own post, one of those beside the player brings it up with them. Through a SkyrimNet event type of
    // World chat's own that makes its originator speak at once (directed "speak", API v20+), never stored; the
    // submodule user_final_instructions/0170_oculory_world_cue.prompt prints it in that turn's prompt.
    constexpr auto kCueEvent = "oculory_world_cue";
    std::atomic_bool g_cueType = false;
    Clock::time_point g_lastCue{};

    void RegisterCueEvent()
    {
        if (!PublicRegisterEventSchema || !PublicGetVersion || PublicGetVersion() < 20) return;
        const auto flags = PublicGetVersion() >= 21 ? R"json({"ephemeral":true,"shortLived":false,"directed":"speak","staleOnPlayerSpeech":true})json"
                                                    : R"json({"ephemeral":true,"shortLived":false,"directed":"speak"})json";
        g_cueType = PublicRegisterEventSchema(kCueEvent, "World chat cue (Oculory)",
            "A private cue: the speaker brings up a world chat post out loud now (their own, or one they saw)",
            R"json([{"name":"data","type":0,"required":true,"description":"The post and who brings it up"}])json",
            R"json({"recent_events":"{{data}}","raw":"{{data}}","compact":"{{data}}","verbose":"{{data}}"})json", flags);
        logger::info("World chat: the '{}' event type {}", kCueEvent, g_cueType.load() ? "is registered (posts can come up in talk)" : "was not registered");
    }

    // A world post just went out. Game-thread or worker; takes g_lock.
    void MaybeTalkAbout(const Line& a_line)
    {
        if (!g_cueType.load() || !PublicRegisterEvent || !a_line.with.empty() || a_line.who.empty() || a_line.group == "divine") return;
        if (a_line.type == "system" || a_line.type == "hardcore" || a_line.type == "news") return;
        const float chance = Num("wcTalkChance");
        if (chance <= 0.0f) return;
        const auto player = Util::PlayerName();
        const auto said = "[" + std::string(TypeTag(a_line.type)) + "] \"" + Readable(a_line) + "\"";
        std::string text;
        std::uint32_t speaker = 0, target = 0;
        {
            std::scoped_lock lock(g_lock);
            const auto now = Clock::now();
            if (now - g_lastCue < 90s) return;
            std::vector<std::pair<std::string, RE::FormID>> beside;   // ("near" is a Windows macro) followers first, then the named people close by
            for (const auto& f : g_followers) {
                if (f.ref) beside.emplace_back(f.name, f.ref);
            }
            for (const auto& n : g_nearbyRefs) {
                if (n.second) beside.push_back(n);
            }
            if (beside.empty()) return;
            const auto poster = std::find_if(beside.begin(), beside.end(), [&](const auto& n) { return Util::Lower(n.first) == Util::Lower(a_line.who); });
            if (!a_line.player && poster == beside.end()) return;   // only posts by the player or someone beside them
            if (Rand(0.0f, 100.0f) >= chance) return;
            std::vector<std::pair<std::string, RE::FormID>> others;
            for (const auto& n : beside) {
                if (Util::Lower(n.first) != Util::Lower(a_line.who)) others.push_back(n);
            }
            if (a_line.player) {
                if (others.empty()) return;
                const auto& o = others[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(std::min<std::size_t>(others.size(), 3)) - 0.001f))];
                speaker = o.second;
                target = 0x14;
                text = player + ", right here with " + o.first + ", just posted in the world chat " + said + ". " + o.first +
                       " saw it on their own resonator and brings it up with " + player + " now, in a line or two of their own.";
            } else if (others.empty() || Rand(0.0f, 1.0f) < 0.5f) {
                speaker = poster->second;
                text = a_line.who + " just posted in the world chat " + said + ", and now mentions it out loud to those around, in a line "
                       "or two of their own (what they posted and why), as people bring up something they just wrote.";
            } else {
                const auto& o = others[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(others.size()) - 0.001f))];
                speaker = o.second;
                target = poster->second;
                text = a_line.who + ", right here with " + o.first + ", just posted in the world chat " + said + ". " + o.first +
                       " saw it on their own resonator and points it out to " + a_line.who + " now, in a line or two of their own.";
            }
            g_lastCue = now;
        }
        Util::Spawn("WorldChat.cpp:3473 worker", [text = std::move(text), speaker, target]() {
            const auto content = Util::Dump(json{ { "data", text } });
            const std::uint32_t audience[] = { speaker };
            PublicRegisterEvent(kCueEvent, content.c_str(), speaker, target, audience, 1);
            logger::info("World chat: a post comes up in talk ({:08X}{})", speaker, target ? std::format(" to {:08X}", target) : std::string{});
        });
    }

    // ---- The world chat action ---------------------------------------------------------------------------------------
    // An NPC asked in a talk messages the world chat: a post in World (with a picture of their own if they want, the
    // words beside it), or a whisper to one person anywhere. a_p: message, to, picture (an id of theirs, or words of
    // the feeling it shows). False when there is nothing to send.
    bool AskedPost(RE::Actor* a_actor, const json& a_p)
    {
        if (!a_actor || !g_worldReady.load()) return false;
        const char* raw = a_actor->GetName();
        if (!raw || !*raw) return false;
        const auto who = Util::GameText(raw);
        const auto str = [&](const char* a_key) { const auto it = a_p.find(a_key); return it != a_p.end() && it->is_string() ? Util::Trim(it->get<std::string>()) : std::string{}; };
        auto message = str("message");
        auto to = str("to");
        auto want = Util::Lower(str("picture"));
        if (want == "none" || want == "no" || want == "nothing") want.clear();
        if (message.size() > 400) message.resize(400);
        const auto player = Util::PlayerName();
        const auto low = Util::Lower(to);
        if (low == "none" || low == "nobody" || low == "everyone" || low == "world" || low == "all") to.clear();
        const bool toYou = !to.empty() && (Util::Lower(to) == Util::Lower(player) || Util::Lower(to) == "player" || Util::Lower(to) == "you" ||
                                           Util::Lower(to) == "dragonborn");
        if (!to.empty() && !toYou) to = ResolveName(to);
        if (Util::Lower(to) == Util::Lower(who)) to.clear();
        // A picture (World posts only): their picture of that id, or the one whose id or description best matches the
        // words given ("smug", "laughing"), else their first.
        std::string pic;
        if (!want.empty() && to.empty() && !toYou && Flag("wcPictures")) {
            const auto pics = Pictures::Of(who);
            int best = -1;
            for (const auto& p : pics) {
                if (Util::Lower(p.id) == want) { pic = p.file; break; }
                int score = 0;
                const auto text = Util::Lower(p.id + " " + p.description);
                for (const auto& w : Words(want)) if (w.size() > 2 && text.find(w) != std::string::npos) ++score;
                if (score > best) { best = score; pic = p.file; }
            }
            if (pic.empty()) logger::info("World chat: {} has no picture to post yet", who);
        }
        if (message.empty() && pic.empty()) return false;
        Line line{ who, message, false, "asked" };
        line.pic = pic;
        if (toYou) line.with = who;                    // to you: like any whisper to you
        else if (!to.empty()) { line.with = to; line.type = "npc"; }
        else line.type = TypeFromText(message).empty() ? "chat" : TypeFromText(message);
        logger::info("World chat: {}, asked in a talk, {} ({} chars{})", who,
            toYou ? "whispers to you" : to.empty() ? "posts in World" : "whispers to " + to, message.size(), pic.empty() ? "" : ", with a picture");
        std::scoped_lock lock(g_lock);
        const auto now = Clock::now();
        Enqueue(Pending{ now + std::chrono::duration_cast<Clock::duration>(Seconds(Rand(1.0f, 3.0f))), line, "asked", true, true });
        if (line.type == "npc") {
            g_askedAnswers.push_back({ to, who, now + std::chrono::duration_cast<Clock::duration>(Seconds(Rand(10.0f, 25.0f))) });
            while (g_askedAnswers.size() > 4) g_askedAnswers.pop_front();
        }
        return true;
    }

    // ---- What an NPC recalls of the world chat in a talk (1.13.0) ------------------------------------------------
    // SkyrimNet's character bio of the speaker gets a part, prompts/submodules/character_bio/7150_oculory_world_recall,
    // that calls oculory_world_recall(actorUUID, render_mode): their own posts (wcRecallOwn of the 250 kept), what was
    // written to or about them, whispers with the player, and the channel's latest lines (wcRecallChannel). In 1.12.0 an
    // NPC who had posted "women are being snatched, come to Bee and Barb" did not know it when asked there: only a
    // memory of mixed lines was stored, and SkyrimNet did not pick it.
    RecallCore::Today CalendarNow()
    {
        auto* cal = RE::Calendar::GetSingleton();
        if (!cal) return {};
        return { static_cast<double>(cal->GetDaysPassed()), static_cast<int>(cal->GetDayOfWeek()), static_cast<int>(cal->GetDay()), static_cast<int>(cal->GetMonth()) };
    }
    std::string WhenText(int a_day, int a_today)
    {
        const int d = a_today - a_day;
        return d <= 0 ? "today" : d == 1 ? "yesterday" : d < 7 ? std::to_string(d) + " days ago" : d < 30 ? "weeks ago" : "long ago";
    }
    // 2.6.5: "full" a talk, "memory" (a memory, a diary page, a letter, a plan) or "thoughts". With snSmart, RecallCore chooses
    // from everything kept: the newest few, and the older lines the talk touches; without it, the last of each as before.
    std::string RecallText(const std::string& a_name, const std::string& a_mode, const std::string& a_heard, RE::FormID a_fid)   // g_lock not held; any thread
    {
        if (!Flag("wcRecall")) return {};
        const auto known = Flag("snSmart") ? OcEvents::Known(a_fid, a_mode != "memory") : std::unordered_set<std::uint64_t>{};   // what SkyrimNet's history tells them anyway
        std::unique_lock lock(g_lock);
        const auto key = Util::Lower(a_name);
        const auto num = [](const char* k, int d, int lo, int hi) {
            const auto v = Config::Get(k);
            return std::clamp(v.is_number() ? v.get<int>() : d, lo, hi);
        };
        const bool smart = Flag("snSmart"), thoughts = a_mode == "thoughts";
        const int ownSet = num("wcRecallOwn", 20, 0, 250), chanSet = num("wcRecallChannel", 15, 0, 250);
        const int back = num("snSmartBack", 500, 50, 1000);   // how far back the older ones are looked for
        const int ownMax = smart ? (ownSet ? std::min(250, back) : 0) : thoughts ? std::min(6, ownSet) : ownSet;
        const int chanMax = smart ? (chanSet ? back : 0) : thoughts ? std::min(5, chanSet) : chanSet;
        const int aboutMax = smart ? 40 : thoughts ? 3 : 10, whisperMax = smart ? 24 : 6;
        // 2.1.6 (wcPhysical): someone near you knows the channel as it was when they last had the device in hand
        const auto until = Sandbox::SeenUntil(a_name);
        const auto unseen = [&](const Line& l) { return until && l.ms > *until; };
        int missed = 0;
        const int today = GameDay();
        const auto player = Util::PlayerName();
        const auto writer = [&](const Line& l) { return l.player ? player : l.who.empty() ? std::string("The Network") : l.who; };
        const auto stands = [](const std::string& t) { return t == "trade" || t == "lfm" || t == "lfg"; };
        using RecallCore::Part;
        const auto role = [&](const Line& l) { const auto* m = l.player || l.who.empty() || !smart ? nullptr : MemberOf(l.who); return m ? m->role : std::string{}; };
        std::vector<RecallCore::Line> lines;   // per part, oldest first
        const auto now = CalendarNow();
        const auto stamp = [&](double a_at) { const auto t = smart ? RecallCore::Stamp(a_at, now) : std::string{}; return t; };
        const auto told = [&](std::uint64_t a_post) { return a_post && known.contains(a_post); };
        if (const auto it = g_own.find(key); it != g_own.end() && ownMax > 0) {
            const auto& own = it->second;
            for (std::size_t i = own.size() > static_cast<std::size_t>(ownMax) ? own.size() - ownMax : 0; i < own.size(); ++i) {
                const auto when = stamp(own[i].at);
                RecallCore::Line l{ Part::Own, {}, "[" + (when.empty() ? WhenText(own[i].day, today) : when) + ", " + TypeTag(own[i].type) + "] " + own[i].text, stands(own[i].type) };
                l.told = told(own[i].post);
                lines.push_back(std::move(l));
            }
        }
        std::vector<const Line*> about;   // to or about them in the log, newest last
        std::set<const Line*> listed;
        int looked = 0;
        for (auto it = g_log.rbegin(); it != g_log.rend() && static_cast<int>(about.size()) < aboutMax; ++it) {
            if (smart && ++looked > back) break;
            if (Util::Lower(it->who) == key || unseen(*it)) continue;
            const auto low = Util::Lower(it->text + " " + it->cap);
            const bool named = Names(low, a_name) || low.find("@" + key) != std::string::npos;
            const bool answers = it->re && Util::Lower(it->reWho) == key;
            const bool news = std::any_of(it->subjects.begin(), it->subjects.end(), [&](const std::string& n) { return Util::Lower(n) == key; });
            if (named || answers || news) about.push_back(&*it);
        }
        for (auto it = about.rbegin(); it != about.rend(); ++it) {
            const auto when = stamp((*it)->at);
            lines.push_back({ Part::About, writer(**it), (when.empty() ? std::string{} : "[" + when + "] ") + writer(**it) + ": " + Readable(**it), false, role(**it), (*it)->id, (*it)->re, told(PostKey(**it)), (*it)->type == "system" });
            listed.insert(*it);
        }
        std::vector<const Line*> whispers;
        for (auto it = g_whispers.rbegin(); it != g_whispers.rend() && static_cast<int>(whispers.size()) < whisperMax; ++it) {
            if (it->type == "npc" || (it->player && unseen(*it))) continue;
            if (Util::Lower(it->with) == key) whispers.push_back(&*it);
        }
        for (auto it = whispers.rbegin(); it != whispers.rend(); ++it) {
            const auto when = stamp((*it)->at);
            const auto by = (*it)->player ? player : a_name;
            lines.push_back({ Part::Whisper, {}, (when.empty() ? std::string{} : "[" + when + "] ") + by + ": " + (*it)->text, false, {}, 0, 0, told(RecallCore::KeyOf(by, (*it)->text)) });
        }
        // 2.0.0: their party and its private chat, their faction rank: what they are in stays, the party's lines are chosen from
        std::string party;
        {
            std::istringstream in(Party::Recall(a_name, smart ? 24 : 6));
            for (std::string l; std::getline(in, l);) {
                if (l.starts_with("- ")) {
                    const auto colon = l.find(": ");
                    const auto by = colon == std::string::npos ? std::string{} : l.substr(2, colon - 2);
                    lines.push_back({ Part::Party, by, l.substr(2), false, {}, 0, 0, colon != std::string::npos && told(RecallCore::KeyOf(by, l.substr(colon + 2))) });
                }
                else if (!l.ends_with(':')) party += l + "\n";
            }
        }
        if (chanMax > 0) {
            std::vector<const Line*> latest;
            for (auto it = g_log.rbegin(); it != g_log.rend() && static_cast<int>(latest.size()) < chanMax; ++it) {
                if (it->type == "system" || listed.contains(&*it) || Util::Lower(it->who) == key) continue;
                if (unseen(*it)) {
                    ++missed;
                    continue;
                }
                latest.push_back(&*it);
            }
            for (auto it = latest.rbegin(); it != latest.rend(); ++it) {
                const auto* l = *it;
                const auto when = stamp(l->at);
                lines.push_back({ Part::Channel, writer(*l), "[" + (when.empty() ? std::string{} : when + ", ") + std::string(TypeTag(l->type.empty() ? "chat" : l->type)) + "] " + writer(*l) + ": " + Readable(*l), stands(l->type), role(*l), l->id, l->re, told(PostKey(*l)) });
            }
        }
        RecallCore::Pick pick;
        if (smart) {
            RecallCore::Ask ask{ thoughts ? RecallCore::For::Thought : a_mode == "memory" ? RecallCore::For::Memory : RecallCore::For::Talk, a_heard, { a_name, player }, ownSet, chanSet };
            for (const auto& n : g_nearby) ask.present.push_back(n);
            for (const auto& f : g_followers) ask.present.push_back(f.name);
            lock.unlock();   // a few milliseconds over all of it: nobody waits for that
            pick = RecallCore::Choose(lines, ask);
            // a post that stands here itself is not quoted again by its answers
            std::unordered_set<std::uint32_t> here;
            for (const auto i : pick.kept) if (lines[i].id) here.insert(lines[i].id);
            for (const auto i : pick.kept) if (lines[i].re && here.contains(lines[i].re)) lines[i].text = RecallCore::Unquote(lines[i].text);
        } else {
            pick.kept.resize(lines.size());
            std::iota(pick.kept.begin(), pick.kept.end(), std::size_t{ 0 });
        }
        std::string part[5];
        std::size_t given[5]{};
        for (const auto i : pick.kept) {
            const auto p = static_cast<std::size_t>(lines[i].part);
            part[p] += "- " + (smart ? RecallCore::Tight(lines[i].text, pick.picture, pick.all) : lines[i].text) + "\n";
            ++given[p];
        }
        const auto have = [&](std::size_t p) { return static_cast<std::size_t>(std::count_if(lines.begin(), lines.end(), [&](const RecallCore::Line& l) { return static_cast<std::size_t>(l.part) == p; })); };
        std::string out;
        if (!part[0].empty()) {
            out += "What " + a_name + " wrote in the world chat themselves, oldest first" + (given[0] < have(0) ? " (" + std::to_string(given[0]) + " of their " + std::to_string(have(0)) + " posts" : std::string(" (")) +
                   (given[0] < have(0) ? "; " : "") + "they remember writing it, and what they asked for or offered there still stands unless it was settled):\n" + part[0];
        }
        if (!part[1].empty()) out += "Written to or about " + a_name + " there lately:\n" + part[1];
        if (!part[2].empty()) out += "Private whispers between " + a_name + " and " + player + " (no one else read them):\n" + part[2];
        out += party;
        if (!part[3].empty()) out += "Their party chat lately (private to the party):\n" + part[3];
        if (!part[4].empty()) {
            out += missed ? "The latest in the world chat as " + a_name + " last saw it (oldest first); their resonator has been put away since, so they don't know what was posted after:\n" :
                   smart  ? std::string("From the world chat, which everyone with a resonator reads (oldest first; what fits this talk, and the newest):\n") :
                            std::string("The latest in the world chat, which everyone with a resonator reads (oldest first):\n");
            out += part[4];
        }
        return out;
    }
    // 2.6.4: their own SkyBook page in words (PageCore), "" for a god or with it off. g_lock not held; any thread.
    std::string OwnPage(const std::string& a_who, bool a_brief = false, bool a_self = true)   // a_self: told to themselves, with what only they know
    {
        if (!Flag("wcPageInTalks") || a_who.empty() || Util::Lower(a_who) == Util::Lower(Util::PlayerName())) return {};
        json p = { { "player", Util::PlayerName() } };
        auto name = a_who;
        {
            std::scoped_lock lock(g_lock);
            if (const auto* m = MemberOf(a_who)) {
                if (m->group == "divine") return {};
                name = m->name;
                const int tier = TierOfMember(*m);
                p["tier"] = tier, p["tierName"] = Flare::TierName(tier);
                p["score"] = Flare::Renown(m->name) + StandingOf(*m);
                if (const auto b = g_badgeOf.find(Util::Lower(m->name)); b != g_badgeOf.end() && !b->second.empty()) {
                    const auto all = Flare::BadgeCatalog();
                    if (all.contains(b->second)) p["badge"] = all[b->second].value("label", b->second);
                }
            }
        }
        p["received"] = Flare::ReceivedOf(name, GameDay());
        if (Friends::On()) p["friends"] = Friends::ProfileOf(name);
        if (Walls::On()) p["wall"] = Walls::Page(name);
        if (const auto mind = Minds::PageOf(name); mind.is_object()) p["status"] = Util::JStr(mind, "status"), p["about"] = Util::JStr(mind, "about");   // 2.7.0
        if (a_self) p["within"] = Minds::Within(name);
        if (auto of = Contests::ChampionOf(name); !of.empty()) p["champion"] = std::move(of);
        if (auto c = Curses::Mark(name); c.is_object()) p["curse"] = std::move(c);
        if (Whereabouts::On()) p["at"] = Whereabouts::For(name);
        if (auto work = Economy::WorkOf(name); work.is_object()) p["work"] = std::move(work);
        if (Ledger::On()) p["deeds"] = Ledger::Page(name);
        int selfies = 0, photos = 0;
        for (const auto& [who, pics] : Eyes::List()) {
            if (Util::Lower(who) != Util::Lower(name)) continue;
            for (const auto& e : pics) if (e.photo) ++photos; else if (e.id.starts_with("selfie")) ++selfies;
        }
        p["pictures"] = { { "portraits", Pictures::Of(name).size() }, { "selfies", selfies }, { "photos", photos } };
        json shorts = json::array();
        for (const auto& s : Shorts::PageList()) if (Util::Lower(Util::JStr(s, "who")) == Util::Lower(name)) shorts.push_back({ { "title", Util::JStr(s, "title") }, { "views", s.value("views", 0) }, { "likes", s.value("likes", 0) } });
        p["shorts"] = std::move(shorts);
        return a_brief ? PageCore::Brief(p) : PageCore::Tell(p);
    }
    // For a turn in which you write to them: the page of whoever you whisper to, or of up to two people you name in World when
    // you ask for something that stands on it: [{name, text}].
    json PagesFor(const std::string& a_kind, const std::string& a_text, const std::string& a_to)
    {
        std::vector<std::string> who;
        if (a_kind == "whisper") who.push_back(a_to);
        else if (a_kind == "player" && PageCore::Asks(a_text)) {
            const auto low = Util::Lower(a_text);
            std::scoped_lock lock(g_lock);
            for (const auto& m : g_roster) if (who.size() < 2 && m.group != "divine" && Names(low, m.name)) who.push_back(m.name);
        }
        json out = json::array();
        for (const auto& n : who) if (auto text = OwnPage(n); !text.empty()) out.push_back({ { "name", n }, { "text", std::move(text) } });
        return out;
    }
    // 2.6.5: what else the talk asks for from Oculory's sites: somebody else's SkyBook page (of up to two people named in the
    // last two lines), and what stands on Skyrim.net's front page. "" when it isn't about them. g_lock not held; any thread.
    std::string Sites(const std::string& a_name)
    {
        std::string said;   // the words alone: everybody's name stands before what they say
        std::istringstream in(SkyNet::Heard(2));
        for (std::string l; std::getline(in, l);) said += (l.find(": ") == std::string::npos ? l : l.substr(l.find(": ") + 2)) + "\n";
        if (said.empty()) return {};
        std::string out;
        const bool page = PageCore::Talked(said);
        if (page || RecallCore::Network(said)) {
            const auto low = Util::Lower(said);
            std::vector<std::string> who;
            {
                std::scoped_lock lock(g_lock);
                for (const auto& m : g_roster) if (who.size() < 2 && m.group != "divine" && Util::Lower(m.name) != Util::Lower(a_name) && Names(low, m.name)) who.push_back(m.name);
            }
            for (const auto& n : who) if (const auto text = OwnPage(n, !page, false); !text.empty()) out += n + "'s SkyBook page, which anyone can read there:\n" + text;
        }
        if (page || RecallCore::Network(said) || PageCore::FrontPage(said) || Util::Lower(said).find("lexicon") != std::string::npos) {   // how it works, as the guide has it
            for (const auto& e : Lexicon::Look(said)) out += "From the Lexicon, the network's guide, on " + Util::JStr(e, "title") + ": " + PageCore::Cut(Util::JStr(e, "brief"), 320) + "\n";
        }
        if (Contests::On()) {   // 2.7.1: who hosts today and what they have set, when the talk is about it
            const auto low = Util::Lower(said);
            const auto has = [&](const char* w) { return low.find(w) != std::string::npos; };
            const bool net = RecallCore::Network(said) || has("flare point") || has("renown") || has("chat");
            if (Contests::AskedOf(said, a_name, {}).is_object() || (net && (has("quest") || has("challenge") || has("contest") || has("host")))) {
                if (const auto text = Contests::HostsText(true); !text.empty()) {
                    out += text + " Everyone on the network knows it.\n";
                    if (Contests::Hosting(a_name)) out += a_name + " is one of these hosts: it was their own idea, they look after it, and they tell whoever asks what is to be done and what it is worth.\n";
                }
            }
        }
        if (const auto mt = Meetings::ForPrompt({ a_name }); !mt.empty()) out += mt + "\n";
        if (PageCore::FrontPage(said)) {
            json front = { { "today", Moderators::Today() } };
            if (Contests::On()) front["games"] = Contests::ForPrompt({ a_name }), front["hall"] = Hall::Recent(3);
            if (const auto text = PageCore::Front(front); !text.empty()) out += "On Skyrim.net's front page now, which everyone knows of:\n" + text;
        }
        return out;
    }
    void RegisterRecall()
    {
        if (!PublicRegisterDecoratorArgs || !PublicUUIDToFormID) return;
        const bool ok = PublicRegisterDecoratorArgs("oculory_world_recall",
            "Oculory: what this character wrote in the world chat, what was written to or about them, and the channel's latest lines",
            [](const char* a_args) -> std::string {
                try {
                    const auto args = json::parse(a_args ? a_args : "[]");
                    if (args.empty() || !args[0].is_number() || !On()) return {};
                    const auto fid = PublicUUIDToFormID(args[0].get<std::uint64_t>());
                    if (!fid || fid == 0x14) return {};
                    const auto mode = args.size() < 2 || !args[1].is_string() ? std::string("full") : args[1].get<std::string>();
                    std::string name;
                    {
                        std::scoped_lock lock(g_refNamesMx);
                        if (const auto it = g_refNames.find(fid); it != g_refNames.end()) name = it->second;
                    }
                    if (name.empty() && PublicGetActorNameByUUID) name = PublicGetActorNameByUUID(args[0].get<std::uint64_t>());   // beyond the eight nearest (SkyrimNet gives UTF-8)
                    if (name.empty()) return {};
                    const auto heard = mode == "full" ? SkyNet::Heard(6) : std::string{};
                    return RecallText(name, mode, heard, fid) + (mode == "full" && Flag("snSmart") && Flag("wcRecall") ? Sites(name) : std::string{});
                } catch (...) {
                    return {};
                }
            });
        // 2.6.5: what they recall follows what was just said, so it is looked up anew each time, never taken from a reply made ready before
        if (ok && PublicSetDecoratorVolatile) PublicSetDecoratorVolatile("oculory_world_recall");
        logger::info("World chat: {} (NPCs recall the world chat in a talk)", ok ? "the 'oculory_world_recall' decorator is registered" : "the recall decorator could not be registered");
        // 2.1.4 (Who knows whom): whom the speaker knows and how, as Oculory keeps it, for prompts/submodules/
        // character_bio/7160_oculory_ties (wcFamiliarity and wcTiesInTalks)
        const bool ties = PublicRegisterDecoratorArgs("oculory_ties",
            "Oculory: whom this character knows and how well (close, in person, only from the world chat), as Oculory keeps it",
            [](const char* a_args) -> std::string {
                try {
                    const auto args = json::parse(a_args ? a_args : "[]");
                    if (args.empty() || !args[0].is_number() || !On() || !Flag("wcFamiliarity") || !Flag("wcTiesInTalks")) return {};
                    const auto uuid = args[0].get<std::uint64_t>();
                    const auto fid = PublicUUIDToFormID(uuid);
                    if (!fid || fid == 0x14) return {};
                    std::string name;
                    {
                        std::scoped_lock lock(g_refNamesMx);
                        if (const auto it = g_refNames.find(fid); it != g_refNames.end()) name = it->second;
                    }
                    if (name.empty() && PublicGetActorNameByUUID) name = PublicGetActorNameByUUID(uuid);
                    if (name.empty()) return std::string{};
                    const auto mode = args.size() < 2 || !args[1].is_string() ? std::string("full") : args[1].get<std::string>();
                    auto text = !Flag("snSmart") ? Familiarity::Text(name, 16) : Familiarity::TextFor(name, mode == "full" ? SkyNet::Heard(6) : std::string{}, 4);
                    if (Friends::On() && Friends::Are({}, name)) text += "- Friends with " + Util::PlayerName() + " on SkyBook\n";   // 2.1.4
                    return text;
                } catch (...) {
                    return {};
                }
            });
        // 2.6.4: their own SkyBook page, for prompts/submodules/character_bio/7170_oculory_page
        const bool page = PublicRegisterDecoratorArgs("oculory_page",
            "Oculory: this character's own SkyBook page in words: friends, standing, likes, achievements, pictures, work",
            [](const char* a_args) -> std::string {
                try {
                    const auto args = json::parse(a_args ? a_args : "[]");
                    if (args.empty() || !args[0].is_number() || !On()) return {};
                    const auto uuid = args[0].get<std::uint64_t>();
                    const auto fid = PublicUUIDToFormID(uuid);
                    if (!fid || fid == 0x14) return {};
                    std::string name;
                    {
                        std::scoped_lock lock(g_refNamesMx);
                        if (const auto it = g_refNames.find(fid); it != g_refNames.end()) name = it->second;
                    }
                    if (name.empty() && PublicGetActorNameByUUID) name = PublicGetActorNameByUUID(uuid);
                    if (!Flag("snSmart")) return OwnPage(name);
                    const auto mode = args.size() < 2 || !args[1].is_string() ? std::string("full") : args[1].get<std::string>();
                    if (mode == "memory") return {};   // 2.6.5
                    return OwnPage(name, mode != "full" || !PageCore::Talked(SkyNet::Heard(4)));
                } catch (...) {
                    return {};
                }
            });
        if (PublicSetDecoratorVolatile) PublicSetDecoratorVolatile("oculory_page"), PublicSetDecoratorVolatile("oculory_ties");
        logger::info("World chat: {}", page ? "the 'oculory_page' decorator is registered (NPCs know their own SkyBook page)" : "the SkyBook page decorator could not be registered");
        // 2.4.0: what anybody near can see of a curse on somebody ("A dagger hilt sticks out of their back ..."), "" none:
        // user_final_instructions/0174_oculory_curses (snEvents and snEventsCurses)
        PublicRegisterDecoratorArgs("oculory_curses", "Oculory: the gods' curses that can be seen around this character, and their own", [](const char* a_args) -> std::string {
            try {
                const auto args = json::parse(a_args ? a_args : "[]");
                if (args.empty() || !args[0].is_number() || !Flag("snEvents") || !Flag("snEventsCurses") || !Curses::On()) return {};
                const auto fid = PublicUUIDToFormID(args[0].get<std::uint64_t>());
                auto* actor = fid ? RE::TESForm::LookupByID<RE::Actor>(fid) : nullptr;
                const char* name = actor && fid != 0x14 ? actor->GetName() : nullptr;
                if (fid != 0x14 && (!name || !*name)) return {};
                const auto j = CurseShow::Around(fid, name ? Util::GameText(name) : std::string{});
                return j.is_object() ? Util::Dump(j) : std::string{};
            } catch (...) {
                return {};
            }
        });
        if (PublicSetDecoratorVolatile) PublicSetDecoratorVolatile("oculory_curses");
        // 2.3.0: what SeverActions says someone does for a living, handed on by World chat's prompt (submodules/oculory_world/
        // 1260_work): {{ oculory_job(uuid, role, place, kind, employer, since) }} writes nothing
        PublicRegisterDecoratorArgs("oculory_job", "Oculory: takes note of a character's job as SeverActions gives it (writes nothing)", [](const char* a_args) -> std::string {
            try {
                const auto args = json::parse(a_args ? a_args : "[]");
                const auto text = [&](std::size_t i) { return args.size() > i && args[i].is_string() ? args[i].get<std::string>() : std::string{}; };
                if (!args.empty() && args[0].is_number()) Economy::Report(args[0].get<std::uint64_t>(), text(1), text(2), text(3), text(4), args.size() > 5 && args[5].is_number() ? static_cast<int>(args[5].get<double>()) : -1);
            } catch (...) {}
            return {};
        });
        if (PublicSetDecoratorVolatile) PublicSetDecoratorVolatile("oculory_job");
        // 2.2.1 (Modern memes, Also in talks): a few memes with how they are said, for user_final_instructions/0173_oculory_memes
        PublicRegisterDecoratorArgs("oculory_memes", "Oculory: a few modern memes this character might quote in a talk, with how each is used (empty most of the time)",
            [](const char* a_args) -> std::string {
                try {
                    const auto args = json::parse(a_args ? a_args : "[]");
                    if (args.empty() || !args[0].is_number() || !On() || !Flag("wcMemeTalk")) return {};
                    const auto fid = PublicUUIDToFormID(args[0].get<std::uint64_t>());
                    if (!fid || fid == 0x14) return {};
                    return ModernMemes::ForTalk(fid, std::clamp(static_cast<int>(Num("wcMemeTalkChance")), 0, 100));
                } catch (...) {
                    return {};
                }
            });
        logger::info("World chat: {}", ties ? "the 'oculory_ties' decorator is registered (whom NPCs know, in a talk)" : "the ties decorator could not be registered");
    }

    void RegisterAction()
    {
        // SkyrimNet's plugin API 22 (Actions v2): the action is the bundle's actions/messageworldchat.yaml, run by this
        // native handler; registering it as a CPP action too would replace the file's action of the same name. A v1 CPP
        // action is checked at medium risk, which "I'll do it" or "patience" never passed, and it could not post a picture.
        if (PublicRegisterNativeActionHandler && PublicUUIDToFormID && PublicGetVersion && PublicGetVersion() >= 22) {
            const bool ok = PublicRegisterNativeActionHandler("Oculory.MessageWorldChat",
                [](std::uint64_t a_uuid) { return PublicUUIDToFormID(a_uuid) != 0x14 && On() && Available() && Flag("wcAsked"); },
                [](std::uint64_t a_uuid, const char* a_params) {
                    const auto fid = PublicUUIDToFormID(a_uuid);
                    auto* actor = fid ? RE::TESForm::LookupByID<RE::Actor>(fid) : nullptr;
                    if (!actor || actor->IsPlayerRef()) return false;
                    json p;
                    try { p = json::parse(a_params ? a_params : "{}"); } catch (...) { return false; }
                    bool ok = false;
                    Util::Safely("The MessageWorldChat action", [&] { ok = AskedPost(actor, p); });
                    return ok;
                });
            // The speaker's own pictures as the action's picture choices: {{ oculory_pictures(npc.UUID) }}.
            const bool pics = PublicRegisterDecoratorArgs && PublicRegisterDecoratorArgs("oculory_pictures",
                "Oculory: the speaker's own meme pictures, as the world chat action's picture choices",
                [](const char* a_args) -> std::string {
                    json out = json::array();
                    try {
                        const auto args = json::parse(a_args ? a_args : "[]");
                        if (args.empty() || !args[0].is_number()) return out.dump();
                        const auto fid = PublicUUIDToFormID(args[0].get<std::uint64_t>());
                        std::string name;
                        {
                            std::scoped_lock lock(g_refNamesMx);
                            if (const auto it = g_refNames.find(fid); it != g_refNames.end()) name = it->second;
                        }
                        if (name.empty()) return out.dump();
                        for (const auto& p : Pictures::Of(name)) out.push_back({ { "value", p.id }, { "label", p.description } });
                    } catch (...) {}
                    return out.dump();
                });
            logger::info("World chat: the 'MessageWorldChat' action {} (Actions v2: actions/messageworldchat.yaml{})",
                ok ? "is handled" : "could not be handled", pics ? ", the speaker's pictures as its choices" : "");
            return;
        }
        if (!PublicRegisterCPPAction) return;
        const char* schema = R"({"type":"object","properties":{)"
                             R"("message":{"type":"string","description":"What to write, in your own voice, as short as a chat message."},)"
                             R"("to":{"type":"string","description":"The one person to whisper it to privately (a name), or empty to post it in World for everyone."}},)"
                             R"("required":["message"]})";
        const bool ok = PublicRegisterCPPAction("MessageWorldChat",
            "Send a message through the world chat right now: post it in World for everyone, or whisper it privately to one "
            "person, wherever they are (even far away). Use it when asked to message someone, or when you want to tell "
            "someone who is not here.",
            [](RE::Actor* a_actor) { return a_actor && !a_actor->IsPlayerRef() && On() && Available() && Flag("wcAsked"); },
            [](RE::Actor* a_actor, std::string a_params) {
                json p;
                try { p = json::parse(a_params); } catch (...) { return false; }
                bool ok = false;
                Util::Safely("The MessageWorldChat action", [&] { ok = AskedPost(a_actor, p); });
                return ok;
            },
            // No tags: SkyrimNet reads a tag as one of its own tag groups, and an unknown one ("world_chat" before 1.11.0)
            // made the action ineligible for everyone ("Tag 'world_chat' not found in ActionLibrary").
            "dialogue", "CPP", 50, schema, "", "", "");
        logger::info("World chat: the '{}' action {}", "MessageWorldChat", ok ? "is registered (NPCs can message the world chat when asked)" : "was not registered");
    }

    void RegisterCallbacks()
    {
        RegisterAction();
        RegisterRecall();
        Sandbox::RegisterTalk();   // 2.1.7: the device put away for a talk
        ShowPhone::RegisterActions();   // 2.8.5: NPCs showing their phone screen to others
        Selfies::RegisterActions();   // 2.6.1: a photo or a selfie when asked
        RegisterCueEvent();
        Shorts::RegisterCue();   // 2.1.0: a short's words, said out loud while it films
        if (!PublicRegisterEventCallback) return;
        for (const char* type : { "dialogue", "dialogue_player_text", "dialogue_player_stt", "death", "quest_start_stop",
                 "quest_stage", "dragon_soul" }) {
            PublicRegisterEventCallback(type, [](const char* a_json) {
                if (!a_json || !g_worldReady.load()) return;
                try {
                    auto ev = json::parse(a_json);
                    std::scoped_lock lock(g_lock);
                    g_snEvents.push_back(std::move(ev));
                    while (g_snEvents.size() > 200) g_snEvents.pop_front();
                } catch (...) {}
            });
        }
    }

    // ---- Reactions by the people of the channel ---------------------------------------------------------------------
    // Every few minutes (sooner after the player posts) the model reads the posts written since the last pass (with a
    // few before them for context) and a dozen people of the channel, and says who likes, loves or dislikes which,
    // each with a reason from who they are: most posts get nothing (1.12.0: before, every reader was pushed to react,
    // so ordinary posts drew likes and dislikes, and older posts were shown again each pass and kept collecting them).
    // The reactions then come in one by one over the next minutes, not all at once. Hype: a reader who loves a post
    // usually boosts it from their day's hype (one boost a day each); a plain like now and then, on a post many like.
    constexpr auto kReactPrompt = "oculory_world_reactions";
    std::atomic<bool> g_reacting{ false };
    Clock::time_point g_nextReactions = Clock::time_point::max();
    std::uint32_t g_reactedUpTo = 0;   // the newest post the last pass saw

    struct QueuedReaction
    {
        Clock::time_point due;
        std::string who;
        std::uint32_t id = 0;
        int value = 0;   // +1 like, -1 dislike, 0 neither, +2 love (a ❤️ that may bring hype), +3 hype (2.2.1)
        std::string emoji;
        bool device = false;   // 2.0.3: offered to the device once (someone in view reads it on theirs first)
        int hype = -2;         // 2.1.5: a boost decided ahead (for a live screen): -2 not yet, -1 none, else its kind
        Clock::time_point held{};   // 2.1.6 (wcPhysical): waiting for the device in their hand since then
        bool dropped = false;       // ...in vain
    };
    std::vector<QueuedReaction> g_reactQueue;   // g_lock
    std::unordered_map<std::string, Clock::time_point> g_reactedAt;   // 2.1.5: lower-case name -> their last reaction (g_lock)

    void ScheduleReactions(float a_seconds)   // g_lock held
    {
        const auto at = Clock::now() + std::chrono::duration_cast<Clock::duration>(Seconds(a_seconds));
        g_nextReactions = std::min(g_nextReactions, at);
    }

    // "Name: like 3 | reason", "Name: love 2 | ...", "Name: dislike 5 | ..." or "Name: 😂 4 | ..." lines (1.13.0: any
    // reaction emoji in the word's place); a_readers' spellings. Only the numbers right after it count (a reason's
    // "150 gold" is no post). Reader, post number (1-based), value (2 a love), emoji.
    std::vector<std::tuple<std::string, int, int, std::string>> ParseReactions(const std::string& a_text, const std::vector<std::string>& a_readers)
    {
        std::vector<std::tuple<std::string, int, int, std::string>> out;
        std::istringstream in(a_text);
        std::string raw;
        while (std::getline(in, raw)) {
            auto line = Util::Trim(raw);
            while (!line.empty() && (line.front() == '-' || line.front() == '*' || line.front() == '>')) line = Util::Trim(line.substr(1));
            if (const auto bar = line.find('|'); bar != std::string::npos) line = Util::Trim(line.substr(0, bar));
            const auto colon = line.find(':');
            if (colon == std::string::npos || colon == 0) continue;
            auto who = Util::Trim(line.substr(0, colon));
            std::erase(who, '*');
            const auto rest = Util::Lower(Util::Trim(line.substr(colon + 1)));
            int value = 0;
            bool found = false;
            std::string emoji;
            std::size_t i = 0;
            for (const auto& [word, v] : { std::pair{ "dislike", -1 }, std::pair{ "love", 2 }, std::pair{ "like", 1 }, std::pair{ "hype", 3 } }) {
                if (rest.starts_with(word)) {
                    value = v;
                    found = true;
                    i = std::strlen(word);
                    emoji = v == 3 ? std::string("🔥") : std::string(v < 0 ? kDislikeEmoji : v > 1 ? kLoveEmoji : kLikeEmoji);
                    break;
                }
            }
            if (!found) {
                for (const auto& [e, v] : kReactEmojis) {
                    if (rest.starts_with(e)) {
                        value = v;
                        found = true;
                        i = e.size();
                        emoji = std::string(e);
                        break;
                    }
                }
                if (!found && rest.starts_with("\u2764")) {   // ❤ without its variation selector
                    value = 1;
                    found = true;
                    i = std::string_view("\u2764").size();
                    emoji = std::string(kLoveEmoji);
                }
                if (found && emoji == kLoveEmoji) value = 2;
                if (!found && rest.starts_with(":")) {   // 2.7.1: one of yours: ":pepesad: 3"
                    if (const auto end = rest.find(':', 1); end != std::string::npos) {
                        if (const auto own = Emojis::Of(rest.substr(0, end + 1)); own && own->react) {
                            value = *own->react;
                            found = true;
                            i = end + 1;
                            emoji = own->emoji;
                        }
                    }
                }
            }
            if (!found) continue;   // "none", or anything else
            std::string name;
            const auto key = Util::Lower(who);
            for (const auto& r : a_readers) {
                if (Util::Lower(r) == key) name = r;
            }
            if (name.empty()) {
                for (const auto& r : a_readers) {
                    if (Util::Lower(r).starts_with(key + " ")) name = name.empty() ? r : "?";
                }
            }
            if (name.empty() || name == "?") continue;
            while (i < rest.size()) {   // "3", "#3", "3, 5", "3 and 5"
                const char c = rest[i];
                if (std::isdigit(static_cast<unsigned char>(c))) {
                    int n = 0;
                    while (i < rest.size() && std::isdigit(static_cast<unsigned char>(rest[i]))) n = n * 10 + (rest[i++] - '0');
                    out.emplace_back(name, n, value, emoji);
                } else if (c == ' ' || c == ',' || c == '#' || c == '&') {
                    ++i;
                } else if (rest.compare(i, 3, "and") == 0) {
                    i += 3;
                } else {
                    break;
                }
            }
        }
        return out;
    }

    // g_lock held. Whether a reaction comes with a boost, and which (-1 none): a love mostly does, a like on a post many
    // like or that is going around now and then. 2.1.5: decided once, ahead when a live screen shows it.
    int DecideHype(const Line& a_l, const QueuedReaction& a_r)
    {
        if (a_r.value <= 0 || !Flag("wcFlare") || !Flag("wcNpcHype")) return -1;
        const int day = GameDay();
        const auto* m = MemberOf(a_r.who);
        // 2.2.1: the reader said so, or for a love mostly, for a like the more people gather under the post (it was one in
        // fifty likes, and loves are rare: a session had one boost at best)
        const float chance = a_r.value > 2 ? 1.0f : a_r.value > 1 ? 0.7f : std::min(0.35f, 0.04f + 0.06f * static_cast<float>(std::max(0, a_l.likes)));
        if (!m || Flare::HypeSpent(a_r.who, day) != 0 || Rand(0.0f, 1.0f) >= chance) return -1;
        const int tier = TierOfMember(*m), left = Flare::HypeLeft(a_r.who, tier, day);
        std::vector<int> kinds, weights;
        for (int k = 0; k < Flare::BoostCount(); ++k) {
            if (Flare::BoostCost(k) > left) break;
            kinds.push_back(k);
            weights.push_back(Flare::BoostCount() - k);   // the plainer, the likelier
        }
        if (kinds.empty()) return -1;
        static std::mt19937 rng{ std::random_device{}() };
        std::discrete_distribution<int> pick(weights.begin(), weights.end());
        return kinds[static_cast<std::size_t>(pick(rng))];
    }

    // g_lock held. A reaction that has come due: the like or dislike, and perhaps a boost. The page is told.
    void ApplyReaction(const QueuedReaction& a_r, std::vector<json>& a_states)
    {
        auto* l = LineById(a_r.id);
        if (!l || OwnPost(*l, a_r.who) || ReactOf(*l, a_r.who)) return;
        if (!SetReaction(*l, a_r.who, a_r.emoji)) return;
        g_reactedAt[Util::Lower(a_r.who)] = Clock::now();   // 2.1.5: they rest a few passes
        logger::debug("World chat: {} reacts {} to post {}", a_r.who, a_r.emoji, a_r.id);
        if (!l->player && !l->who.empty() && Flag("wcFamiliarity")) Familiarity::NoteOnline(a_r.who, l->who, "a reaction");   // 2.1.4
        Activity::Note(a_r.who, std::format("reacted {} to #{} by {}: \"{}\"", Emojis::InWords(a_r.emoji), a_r.id, l->who.empty() ? std::string("the Network") : l->who,
            l->text.size() > 120 ? l->text.substr(0, 120) + "..." : l->text));
        const int kind = a_r.hype == -2 ? DecideHype(*l, a_r) : a_r.hype;   // 2.1.5: decided ahead when a live screen showed it
        if (kind >= 0 && Flag("wcFlare") && Flag("wcNpcHype")) {
            const auto* m = MemberOf(a_r.who);
            if (m && BoostPost(*l, a_r.who, TierOfMember(*m), kind)) {
                logger::info("World chat: {} hyped post {} with a {} ({} hype)", a_r.who, a_r.id, Flare::BoostName(kind), Flare::BoostCost(kind));
                Activity::Note(a_r.who, std::format("boosted #{} with a {} ({} hype)", a_r.id, Flare::BoostName(kind), Flare::BoostCost(kind)));
            }
        }
        a_states.push_back(ReactState(*l));
    }

    // Game thread (the clock): the reactions that have come due.
    void FlushReactions()   // game thread
    {
        std::vector<json> states;
        const auto now = Clock::now();
        std::vector<QueuedReaction> due;
        {
            std::scoped_lock lock(g_lock);
            if (g_reactQueue.empty()) return;
            std::erase_if(g_reactQueue, [&](const QueuedReaction& r) {
                if (r.due > now) return false;
                due.push_back(r);
                return true;
            });
        }
        // 2.0.3 (Device time): a reactor the player can see takes the device out, reads the post and reacts as they tap
        // it; the others react unseen, as before.
        const bool physical = Slate::Physical();
        for (auto& r : due) {
            if (physical && !r.who.empty()) {   // 2.1.6: someone loaded reacts with the device in hand, or not at all
                if (r.device && Sandbox::HasOut(r.who)) continue;
                r.device = false;
                const auto use = Sandbox::Reach(r.who);
                if (use == Sandbox::Use::Far) continue;
                if (use == Sandbox::Use::Wait) {
                    if (r.held == Clock::time_point{} || g_paused.load()) r.held = now;
                    if (now - r.held > 3min) r.dropped = true;
                    else r.due = now + 1500ms;
                    continue;
                }
            }
            if (r.device || r.who.empty()) continue;
            r.device = true;
            std::string text;
            int pics = 0, seen = 0;
            {
                std::scoped_lock lock(g_lock);
                const auto* l = LineById(r.id);
                if (!l || OwnPost(*l, r.who) || ReactOf(*l, r.who)) continue;
                text = l->text;
                pics = l->pic.empty() ? 0 : 1 + static_cast<int>(l->more.size());
                seen = static_cast<int>(l->reacts.size());
            }
            const int kind = (r.emoji == "👍" || r.emoji == "👎" || r.emoji.empty()) ? 0 : 1;
            if (const auto at = Slate::Reacts(r.who, text, pics, seen, kind); at && *at > now) {
                r.due = *at;
                // 2.1.5: on a live screen of theirs, the post found and the reaction tapped as it lands (a boost decided
                // now is tapped too, and is what ApplyReaction sends)
                std::string boost;
                {
                    std::scoped_lock lock(g_lock);
                    if (const auto* l = LineById(r.id)) r.hype = DecideHype(*l, r);
                    if (r.hype >= 0) boost = Flare::BoostName(r.hype);
                }
                LiveScreens::Reacts(r.who, r.id, r.emoji, boost, std::chrono::duration<float>(*at - now).count());
            }
        }
        {
            std::scoped_lock lock(g_lock);
            for (auto& r : due) {
                if (r.dropped) continue;
                if (r.due > now) g_reactQueue.push_back(std::move(r));
                else ApplyReaction(r, states);
            }
        }
        PushReacts(states);
    }

    std::string ReactLevel()   // 2.2.1: how freely people react
    {
        const auto v = Config::Get("wcReactLevel");
        const auto level = v.is_string() ? v.get<std::string>() : std::string{};
        return level == "few" || level == "lots" ? level : std::string("normal");
    }

    void StartReactions()
    {
        json ctx;
        std::vector<std::uint32_t> ids;
        std::vector<std::string> readers;
        {
            std::scoped_lock lock(g_lock);
            std::vector<const Line*> fresh, earlier;   // new since the last pass (to react to), and a few before (context)
            for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
                if (!it->id || !it->with.empty() || it->type == "system" || it->type == "hardcore") continue;
                if (it->id > g_reactedUpTo && fresh.size() < 10) fresh.push_back(&*it);
                else if (it->id <= g_reactedUpTo && earlier.size() < 4) earlier.push_back(&*it);
                if (fresh.size() >= 10 && earlier.size() >= 4) break;
                if (it->id <= g_reactedUpTo && earlier.size() >= 4) break;
            }
            // Posts drawing attention (1.16.0): seen in an earlier pass, reacted to since, still warm. Each one is shown
            // with a chance that grows with its heat; three at most.
            std::vector<std::pair<const Line*, float>> trending;
            if (Flag("wcReactAttention")) {
                std::vector<std::pair<const Line*, float>> warm;
                for (const auto& l : g_log) {
                    if (!l.id || l.id > g_reactedUpTo || !l.with.empty() || l.type == "system" || l.type == "hardcore") continue;
                    const float h = HeatOf(l.id);
                    if (h >= kNoticed && g_heat[l.id].shown < 4) warm.emplace_back(&l, h);
                }
                std::sort(warm.begin(), warm.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
                for (const auto& [l, h] : warm) {
                    if (trending.size() >= 3) break;
                    if (Rand(0.0f, 1.0f) < (h + 1.0f) / (h + 1.6f)) trending.emplace_back(l, h);
                }
            }
            if (fresh.empty() && trending.empty()) return;   // nothing new to react to
            // 2.1.5: a post drawing attention is one to react to, so it is not also among the earlier ones ("never react
            // to these"): it was shown both ways
            std::erase_if(earlier, [&](const Line* e) { return std::any_of(trending.begin(), trending.end(), [&](const auto& t) { return t.first == e; }); });
            std::reverse(fresh.begin(), fresh.end());
            std::reverse(earlier.begin(), earlier.end());
            if (!fresh.empty()) g_reactedUpTo = fresh.back()->id;
            for (const auto& [l, h] : trending) ++g_heat[l->id].shown;
            for (const auto& [l, h] : trending) SetHeat(l->id, h * 0.6f);   // shown: some of its pull is spent
            const auto catalog = Flare::BadgeCatalog();
            const auto badgeLabel = [&](const std::string& a_name) -> std::string {
                const auto* m = MemberOf(a_name);
                if (!m) return {};
                const auto b = BadgeFor(*m);
                return b.empty() || !catalog.contains(b) ? std::string{} : catalog[b].value("label", b);
            };
            // Who reads: people the new posts name, the posts' writers, the party, then others at random; now and
            // then a god. Those named come first: a post about someone is what they have a reason to react to.
            // 2.1.5: the party was in every pass, so in one session three followers gave half of all reactions (one of
            // them in four passes of five): each follower now reads about every other pass, and anyone who reacted in
            // the last few minutes rests unless a new post names them.
            std::set<std::string> seen;
            const auto rested = [&](const std::string& a_name) {
                const auto it = g_reactedAt.find(Util::Lower(a_name));
                return it != g_reactedAt.end() && Clock::now() - it->second < std::chrono::minutes(2);   // (5 before 2.2.1)
            };
            // 2.2.1: when only posts from before are shown, those who reacted to all of them have nothing left to do
            const auto done = [&](const std::string& a_name) {
                return fresh.empty() && std::all_of(trending.begin(), trending.end(), [&](const auto& t) { return ReactOf(*t.first, a_name) || OwnPost(*t.first, a_name); });
            };
            const auto add = [&](const std::string& a_name) {
                if (done(a_name)) return;
                const auto* m = MemberOf(a_name);
                if (!m || m->group == "divine" || g_dead.contains(Util::Lower(m->name)) || !seen.insert(Util::Lower(m->name)).second) return;
                if (AwayWhy(*m)) return;   // 2.1.4: asleep or out of it: no reactions
                readers.push_back(m->name);
            };
            const auto addRested = [&](const std::string& a_name, float a_chance) {   // not named: may rest or skip a pass
                if (rested(a_name) || Rand(0.0f, 1.0f) >= a_chance) return;
                add(a_name);
            };
            for (const auto* p : fresh) {
                const auto low = Util::Lower(p->text + " " + p->cap);
                for (const auto& m : g_roster) {
                    if (readers.size() >= 5) break;
                    if (Names(low, m.name)) add(m.name);
                }
                for (const auto& subject : p->subjects) add(subject);
            }
            for (auto it = fresh.rbegin(); it != fresh.rend() && readers.size() < 8; ++it) {
                if (!(*it)->player && !(*it)->who.empty()) add((*it)->who);
            }
            for (const auto& [l, h] : trending) {   // those a hot post names have a reason to look
                for (const auto& subject : l->subjects) add(subject);
            }
            for (const auto& name : PartyNames()) addRested(name, 0.5f);
            std::vector<const Member*> rest;
            for (const auto& m : g_roster) rest.push_back(&m);
            static std::mt19937 rng{ std::random_device{}() };
            std::shuffle(rest.begin(), rest.end(), rng);
            std::stable_partition(rest.begin(), rest.end(), [](const Member* m) { return Minds::Drive(m->name, "react") > 1.0; });   // 2.7.0: those who set out to like or hype something
            for (const auto* m : rest) {
                if (readers.size() >= 12) break;
                addRested(m->name, 1.0f);
            }
            if (Rand(0.0f, 1.0f) < 0.15f) {
                for (const auto* m : rest) {
                    if (m->group == "divine") {
                        readers.push_back(m->name);
                        break;
                    }
                }
            }
            const auto postJson = [&](const Line* p, int n) {
                // 2.1.5: the quote of what it answers kept short, the post itself whole: 220 characters in all cut the
                // answers ("lmao imagine getting caught selling fake ebony. A..."), and readers judged half a post
                std::string text = Readable(*p, 70);
                if (text.size() > 480) text = Util::Utf8Prefix(text, 480) + "...";
                const auto who = p->player ? Util::PlayerName() : p->who.empty() ? std::string("The Network") : p->who;
                return json{ { "n", n }, { "who", who }, { "about", p->subjects }, { "badge", p->player ? std::string{} : badgeLabel(p->who) },
                    { "flare", Flare::TierName(FlareTierOf(p->player ? std::string{} : who)) }, { "type", TypeTag(p->type.empty() ? "chat" : p->type) },
                    { "text", text }, { "likes", p->likes }, { "dislikes", p->dislikes } };
            };
            json jposts = json::array(), jearlier = json::array(), jreaders = json::array();
            for (const auto* p : earlier) jearlier.push_back(postJson(p, 0));
            int n = 0;
            for (const auto* p : fresh) {
                ids.push_back(p->id);
                jposts.push_back(postJson(p, ++n));
            }
            for (const auto& [p, h] : trending) {
                auto j = postJson(p, ++n);
                j["attention"] = h >= 8.0f ? "everyone is talking about it" : h >= 4.0f ? "drawing a crowd" : "getting noticed";
                json who = json::array();
                for (const auto& r : p->reacts) {
                    if (who.size() < 12) who.push_back(r.name.empty() ? Util::PlayerName() : r.name);
                }
                j["reacted"] = who;
                std::map<std::string, int> counts;
                for (const auto& r : p->reacts) ++counts[r.emoji];
                std::string summary;
                for (const auto& [e, c] : counts) summary += (summary.empty() ? "" : " ") + e + std::to_string(c);
                j["reactions"] = summary;
                ids.push_back(p->id);
                jposts.push_back(std::move(j));
            }
            for (const auto& r : readers) {
                const auto* m = MemberOf(r);
                jreaders.push_back({ { "name", r }, { "role", m ? m->role.substr(0, 90) : std::string{} }, { "badge", badgeLabel(r) },
                    { "flare", Flare::TierName(FlareTierOf(r)) },
                    { "hype", m && Flag("wcFlare") && Flag("wcNpcHype") && Flare::HypeSpent(r, GameDay()) == 0 } });
            }
            ctx = { { "player_name", Util::PlayerName() }, { "posts", jposts }, { "earlier", jearlier }, { "readers", jreaders }, { "level", ReactLevel() } };
            std::string given;   // 2.7.1: those people reacted with already come first
            for (const auto& p : jposts) given += " " + Util::JStr(p, "reactions");
            ctx["own_reactions"] = OwnEmojis() ? Emojis::ForPrompt(given, 10, true) : json::array();
        }
        if (readers.empty()) return;
        g_reacting = true;
        {
            std::scoped_lock lock(g_lock);
            ++g_lanes.reactions;
        }
        Util::Spawn("WorldChat.cpp:3967 worker", [ctx = std::move(ctx), ids = std::move(ids), readers = std::move(readers)]() {
            const auto variant = SnLink::Row("wcReactVariant");   // 2.1.4; 2.1.5: a row of its own when one is set
            const auto drawing = static_cast<std::size_t>(std::count_if(ctx["posts"].begin(), ctx["posts"].end(), [](const json& p) { return p.contains("attention"); }));
            logger::info("World chat: reactions turn ({} new post(s){}, {} readers)", ids.size() - drawing,
                drawing ? std::format(" and {} drawing attention", drawing) : std::string{}, readers.size());
            const bool queued = PublicSendCustomPromptToLLM(kReactPrompt, variant.c_str(), Util::Dump(ctx).c_str(),
                [ids, readers, level = ReactLevel()](const char* a_response, int a_success) {
                    const std::string text = a_response ? a_response : "";
                    if (!a_success) {
                        logger::warn("World chat: the reactions turn failed: {}", text.substr(0, 300));
                        SnLink::RowFailed(text, "wcReactVariant");
                        g_reacting = false;
                        return;
                    }
                    const auto parsed = ParseReactions(text, readers);
                    // At most two (three with Lots) per reader and two per post in all: a model that hands out reactions to
                    // everything is cut back. They arrive over the next minutes, in a random order, not at once.
                    const std::size_t cap = level == "few" ? std::max<std::size_t>(2, ids.size()) : level == "lots" ? std::max<std::size_t>(6, ids.size() * 3) : std::max<std::size_t>(4, ids.size() * 2);
                    const int each = level == "lots" ? 3 : 2;
                    int queuedCount = 0;
                    {
                        std::scoped_lock lock(g_lock);
                        std::map<std::string, int> perReader;
                        std::set<std::pair<std::string, int>> pairs;
                        std::vector<QueuedReaction> take;
                        for (const auto& [who, n, value, emoji] : parsed) {
                            if (take.size() >= cap || n < 1 || n > static_cast<int>(ids.size()) || perReader[who] >= each) continue;
                            if (!pairs.insert({ Util::Lower(who), n }).second) continue;
                            ++perReader[who];
                            take.push_back({ {}, who, ids[static_cast<std::size_t>(n - 1)], value, emoji });
                        }
                        static std::mt19937 rng{ std::random_device{}() };
                        std::shuffle(take.begin(), take.end(), rng);
                        float at = Rand(4.0f, 20.0f);
                        const auto now = Clock::now();
                        for (auto& r : take) {
                            r.due = now + std::chrono::duration_cast<Clock::duration>(Seconds(at));
                            at += Rand(6.0f, 35.0f);
                            g_reactQueue.push_back(std::move(r));
                            ++queuedCount;
                        }
                    }
                    logger::info("World chat: reactions turn answered, {} reaction(s) coming over the next minutes", queuedCount);
                    if (queuedCount == 0) logger::debug("World chat: no reactions in: {}", text.substr(0, 400));
                    g_reacting = false;
                });
            if (!queued) {
                logger::warn("World chat: SkyrimNet did not take the reactions turn (is the template '{}' installed?)", kReactPrompt);
                g_reacting = false;
            }
        });
    }

    // ---- the clock ---------------------------------------------------------------------------------------------
    void ScheduleAmbient()
    {
        const float minutes = Num("wcAmbientMinutes");
        g_nextAmbient = minutes > 0.0f ? Clock::now() + Seconds(minutes * 60.0f * Rand(0.7f, 1.3f)) : Clock::time_point::max();
    }

    void ScheduleNews()
    {
        const float minutes = Flag("wcNews") ? Num("wcNewsMinutes") : 0.0f;
        g_nextNews = minutes > 0.0f ? Clock::now() + Seconds(minutes * 60.0f * Rand(0.7f, 1.3f)) : Clock::time_point::max();
    }

    void ScheduleNpcWhisper()
    {
        const float minutes = Flag("wcNpcWhispers") || Flag("wcNpcWhispersBetween") ? Num("wcNpcWhisperMinutes") : 0.0f;
        g_nextNpcWhisper = minutes > 0.0f ? Clock::now() + Seconds(minutes * 60.0f * Rand(0.7f, 1.3f)) : Clock::time_point::max();
    }

    void ScheduleDivine()
    {
        const float minutes = Flag("wcDivineComments") && Flag("wcDivines") ? Num("wcDivineMinutes") : 0.0f;
        g_nextDivine = minutes > 0.0f ? Clock::now() + Seconds(minutes * 60.0f * Rand(0.7f, 1.3f)) : Clock::time_point::max();
    }

    void ScheduleAd()
    {
        const float minutes = Flag("wcAds") ? Num("wcAdMinutes") : 0.0f;
        g_nextAd = minutes > 0.0f ? Clock::now() + Seconds(minutes * 60.0f * Rand(0.7f, 1.3f)) : Clock::time_point::max();
    }

    constexpr const char* kSkillNames[] = { "One-handed", "Two-handed", "Archery", "Block", "Smithing", "Heavy Armor",
        "Light Armor", "Pickpocket", "Lockpicking", "Sneak", "Alchemy", "Speech", "Alteration", "Conjuration",
        "Destruction", "Illusion", "Restoration", "Enchanting" };

    // A trainer's level by the skill tiers the game uses for spells and perks (Faendal, up to 50: Adept).
    const char* TrainingTier(int a_max)
    {
        return a_max < 25 ? "Novice" : a_max < 50 ? "Apprentice" : a_max < 75 ? "Adept" : a_max < 90 ? "Expert" : "Master";
    }

    // Data load: every unique, named NPC who sells (a vendor faction with a merchant chest) or trains.
    void FindVendors()
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) return;
        int merchants = 0, trainers = 0, services = 0;
        for (auto* npc : handler->GetFormArray<RE::TESNPC>()) {
            if (!npc || !npc->IsUnique() || npc->GetFormID() == 0x7) continue;
            const char* raw = npc->GetName();
            if (!raw || !*raw) continue;
            const auto name = Util::GameText(raw);
            Vendor v{ name, npc->GetFormID() };
            for (const auto& fr : npc->factions) {
                if (fr.faction && fr.rank >= 0 && fr.faction->IsVendor() && fr.faction->vendorData.merchantContainer) {
                    v.faction = fr.faction;
                    v.fence = fr.faction->vendorData.vendorValues.buysStolen;
                    break;
                }
            }
            for (const auto& seed : kServices) {
                if (Util::Lower(seed.name) == Util::Lower(name)) v.service = &seed;
            }
            if (const auto* cls = npc->npcClass; cls && cls->data.maximumTrainingLevel > 0) {
                const auto skill = static_cast<int>(cls->data.teaches.get());
                if (skill >= 0 && skill < static_cast<int>(std::size(kSkillNames))) {
                    v.skill = skill;
                    v.maxLevel = cls->data.maximumTrainingLevel;
                }
            }
            if (!v.faction && v.skill < 0 && !v.service) continue;
            merchants += v.faction ? 1 : 0;
            trainers += v.skill >= 0 ? 1 : 0;
            services += v.service ? 1 : 0;
            g_vendors.push_back(std::move(v));
        }
        for (auto* cell : handler->interiorCells) {   // the houses stewards sell, to know when the player owns one
            const char* rawCell = cell ? cell->GetName() : nullptr;
            if (!rawCell || !*rawCell) continue;
            const auto n = Util::GameText(rawCell);
            for (const auto& seed : kServices) {
                if (std::string_view(seed.kind) == "house" && Util::Lower(seed.detail) == Util::Lower(n)) g_houseCells.try_emplace(seed.detail, cell);
            }
        }
        logger::info("World chat: {} merchant(s), {} trainer(s) and {} service(s) can advertise ({} house(s) found)", merchants,
            trainers, services, g_houseCells.size());
    }

    std::string VendorRole(const Vendor& a_v, const std::string& a_place, const std::string& a_area);

    // Game thread, once per game load: the actor reference of each merchant and trainer, and for the roster who they
    // are and the hold they were placed in.
    void FindVendorRefs()
    {
        g_vendorRefsBuilt = true;
        g_vendorRefs.clear();
        std::unordered_map<RE::FormID, const Vendor*> bases;
        for (const auto& v : g_vendors) bases.emplace(v.base, &v);
        std::unordered_map<RE::FormID, VendorInfo> info;
        {
            const auto& [map, lock] = RE::TESForm::GetAllForms();
            const RE::BSReadLockGuard guard{ lock };
            if (!map) return;
            for (auto& [id, form] : *map) {
                if (!form || form->GetFormType() != RE::FormType::ActorCharacter) continue;
                auto* actor = static_cast<RE::Actor*>(form);
                auto* base = actor->GetActorBase();
                if (!base) continue;
                const auto it = bases.find(base->GetFormID());
                if (it == bases.end() || !g_vendorRefs.try_emplace(base->GetFormID(), actor->GetFormID()).second) continue;
                if (actor->IsDead()) continue;   // still known for ads (which check again), but not in the channel
                auto* loc = actor->GetEditorLocation1();
                if (!loc) loc = actor->GetCurrentLocation();
                std::string place = loc && loc->GetName() ? Util::GameText(loc->GetName()) : "";
                std::string area = loc && loc->parentLoc && loc->parentLoc->GetName() ? Util::GameText(loc->parentLoc->GetName()) : "";
                if (place.empty()) std::swap(place, area);
                const Vendor& v = *it->second;
                std::string role = VendorRole(v, place, area);
                if (v.service) {
                    static const std::unordered_map<std::string, const char*> kKind = { { "bard", "bard" }, { "carriage", "carriage driver" },
                        { "horse", "stablemaster" }, { "ferry", "ferryman" }, { "hireling", "sellsword for hire" }, { "house", "steward who sells a house" },
                        { "wedding", "priest who performs weddings" }, { "job", "pays for chopped firewood" } };
                    const auto k = kKind.find(v.service->kind);
                    const std::string what = k != kKind.end() ? k->second : v.service->kind;
                    role = role.empty() ? what + (place.empty() ? std::string{} : " at " + place) : role + "; " + what;
                }
                if (v.fence) role += (role.empty() ? "" : "; ") + std::string("fence");
                info.emplace(base->GetFormID(), VendorInfo{ v.name, role, HoldOf(loc) });
            }
        }
        {
            std::scoped_lock lock(g_lock);
            g_vendorInfo = std::move(info);
        }
        logger::debug("World chat: {} of {} merchants and trainers found in the world", g_vendorRefs.size(), g_vendors.size());
    }

    std::string VendorRole(const Vendor& a_v, const std::string& a_place, const std::string& a_area)
    {
        std::string role;
        if (a_v.faction) role = "merchant" + (a_place.empty() ? std::string{} : " at " + a_place + (a_area.empty() ? "" : ", " + a_area));
        if (a_v.skill >= 0) {
            role += (role.empty() ? "" : "; ") + std::string(TrainingTier(a_v.maxLevel)) + " " + kSkillNames[a_v.skill] + " trainer";
        }
        return role;
    }

    // An item's name for chat: UTF-8, without the sorting tags some mods put in names ("[IW] ", "{Potion} ", a leading
    // "(Ench) "). The name as it was when nothing else is left.
    std::string ItemName(const char* a_raw)
    {
        const auto full = Util::GameText(a_raw ? a_raw : "");
        std::string out;
        int depth = 0;
        char close = 0;
        for (const char c : full) {
            if (!depth && (c == '[' || c == '{')) {
                depth = 1;
                close = c == '[' ? ']' : '}';
                continue;
            }
            if (depth) {
                if (c == close) depth = 0;
                continue;
            }
            out += c;
        }
        out = Util::Trim(out);
        if (out.size() > 2 && out.front() == '(') {
            if (const auto e = out.find(')'); e != std::string::npos && e + 1 < out.size()) out = Util::Trim(out.substr(e + 1));
        }
        std::string collapsed;
        for (const char c : out) {
            if (c == ' ' && !collapsed.empty() && collapsed.back() == ' ') continue;
            collapsed += c;
        }
        return collapsed.empty() ? full : collapsed;
    }

    // Where an actor is: its location (current, else where it was placed) and the one around it.
    std::pair<std::string, std::string> PlaceOf(RE::Actor* a_actor, RE::BGSLocation** a_loc = nullptr)
    {
        auto* loc = a_actor->GetCurrentLocation();
        if (!loc) loc = a_actor->GetEditorLocation1();
        if (a_loc) *a_loc = loc;
        std::string place = loc && loc->GetName() ? Util::GameText(loc->GetName()) : "";
        std::string area = loc && loc->parentLoc && loc->parentLoc->GetName() ? Util::GameText(loc->parentLoc->GetName()) : "";
        if (place.empty()) std::swap(place, area);
        return { place, area };
    }

    void NoteTrader(const std::string& a_name, const std::string& a_role)
    {
        {
            std::scoped_lock lock(g_lock);
            g_recentAds.push_back(Util::Lower(a_name));
            while (g_recentAds.size() > 8) g_recentAds.pop_front();
            std::erase_if(g_traders, [&](const Trader& t) { return Util::Lower(t.name) == Util::Lower(a_name); });
            g_traders.push_back({ a_name, a_role });
            while (g_traders.size() > 20) g_traders.pop_front();
        }
        PushPageNow();
    }

    // The vendors who may advertise now, shuffled: alive, enabled, not ignored, not recent, and matching a_want.
    template <class F>
    std::vector<std::pair<const Vendor*, RE::Actor*>> Candidates(F a_want)
    {
        if (!g_vendorRefsBuilt) FindVendorRefs();
        const auto removed = NameSet("wcRemoved");
        std::vector<const Vendor*> pool;
        {
            std::scoped_lock lock(g_lock);
            for (const auto& v : g_vendors) {
                const auto key = Util::Lower(v.name);
                if (!a_want(v) || g_dead.contains(key) || removed.contains(key) || !g_vendorRefs.contains(v.base)) continue;
                if (std::find(g_recentAds.begin(), g_recentAds.end(), key) != g_recentAds.end()) continue;
                pool.push_back(&v);
            }
        }
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::shuffle(pool.begin(), pool.end(), rng);
        std::stable_partition(pool.begin(), pool.end(), [](const Vendor* v) { return Minds::Drive(v->name, "sell") > 1.0; });   // 2.7.1: whoever has set out to sell something
        std::vector<std::pair<const Vendor*, RE::Actor*>> out;
        for (const auto* v : pool) {
            if (out.size() >= 12) break;
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_vendorRefs[v->base]);
            if (actor && !actor->IsDead() && !actor->IsDisabled()) out.emplace_back(v, actor);
        }
        return out;
    }

    json BaseAd(const std::string& a_type, const std::string& a_name, const std::string& a_place, const std::string& a_area)
    {
        return json{ { "type", a_type }, { "name", a_name }, { "place", a_place }, { "area", a_area },
            { "where", a_area.empty() ? a_place : a_area }, { "item", "" }, { "price", 0 }, { "skill", "" }, { "tier", "" },
            { "service", "" }, { "facts", "" }, { "fallback", "" }, { "must", "" }, { "quest", "" }, { "misc", false },
            { "pitch", "" }, { "line", "" }, { "reply", "" } };
    }

    // What a merchant has in their chest right now: value, name. Game thread.
    std::vector<std::pair<std::int32_t, std::string>> StockOf(const Vendor& a_v)
    {
        std::vector<std::pair<std::int32_t, std::string>> stock;
        auto* chest = a_v.faction ? a_v.faction->vendorData.merchantContainer : nullptr;
        if (!chest) return stock;
        auto inv = chest->GetInventory([](RE::TESBoundObject& a_obj) {
            const char* n = a_obj.GetName();
            return n && *n && a_obj.GetFormID() != 0xF && !a_obj.Is(RE::FormType::LeveledItem) && !a_obj.Is(RE::FormType::KeyMaster) && Requests::Sellable(n);
        });
        for (auto& [obj, data] : inv) {
            const auto& [count, entry] = data;
            if (count <= 0 || (entry && entry->IsQuestObject())) continue;
            const auto value = entry ? entry->GetValue() : obj->GetGoldValue();
            if (value > 0) stock.emplace_back(value, ItemName(entry && entry->GetDisplayName() ? entry->GetDisplayName() : obj->GetName()));
        }
        return stock;
    }

    // A merchant offers one item from their merchant chest (the most valuable ten, one at random) at its value; a
    // trainer their skill and level.
    std::optional<json> PickTrade()
    {
        if (!Flag("wcAdsTrade")) return std::nullopt;
        if (Rand(0.0f, 1.0f) < 0.45f) {   // 2.3.0: those who make things sell them too, whoever works for you first
            const auto ware = Economy::PickWare([](const std::string& a_name) {
                std::scoped_lock lock(g_lock);
                const auto key = Util::Lower(a_name);
                const auto* m = MemberOf(a_name);
                return m && !g_dead.contains(key) && !AwayWhy(*m) && std::find(g_recentAds.begin(), g_recentAds.end(), key) == g_recentAds.end();
            });
            if (ware) {
                json ad = BaseAd("sell", ware->who, ware->place.empty() ? ware->town : ware->place, ware->place.empty() ? std::string{} : ware->town);
                ad["form"] = ware->form, ad["name_each"] = ware->name, ad["count"] = ware->count, ad["each"] = ware->each;
                ad["item"] = ware->item, ad["price"] = ware->price, ad["role"] = Util::Lower(ware->role), ad["for"] = ware->for_, ad["firm"] = ware->firm;
                std::scoped_lock lock(g_lock);
                g_recentAds.push_back(Util::Lower(ware->who));
                while (g_recentAds.size() > 8) g_recentAds.pop_front();
                return ad;
            }
        }
        for (auto [v, actor] : Candidates([](const Vendor& a_v) { return (a_v.faction && !a_v.fence) || a_v.skill >= 0; })) {
            const auto [place, area] = PlaceOf(actor);
            json ad = BaseAd("sell", v->name, place, area);
            bool sell = v->faction && !v->fence && (v->skill < 0 || Rand(0.0f, 1.0f) < 0.6f);
            if (sell) {
                auto stock = StockOf(*v);
                if (stock.empty()) {
                    if (v->skill < 0) continue;   // nothing in stock right now: someone else
                    sell = false;
                } else {
                    std::sort(stock.begin(), stock.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                    const auto& pick = stock[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(std::min<std::size_t>(stock.size(), 10)) - 0.001f))];
                    ad["item"] = pick.second;
                    ad["price"] = pick.first;
                }
            }
            if (!sell) {
                ad["type"] = "train";
                ad["skill"] = kSkillNames[v->skill];
                ad["tier"] = TrainingTier(v->maxLevel);
            }
            NoteTrader(v->name, VendorRole(*v, place, area));
            return ad;
        }
        return std::nullopt;
    }

    std::string Fill(std::string a_text, const json& a_ad)
    {
        for (const char* key : { "place", "detail", "price", "where" }) {
            const std::string token = std::string("{") + key + "}";
            std::string value;
            if (std::string_view(key) == "price") value = std::to_string(a_ad.value("price", 0));
            else value = a_ad.value(key, std::string{});
            for (std::size_t i; (i = a_text.find(token)) != std::string::npos;) a_text.replace(i, token.size(), value);
        }
        return a_text;
    }

    // A service: one of kServices, an innkeeper (a merchant in an inn) or a fence. Facts for the model, a plain line
    // if it gets them wrong, and the price or house it must name.
    std::optional<json> PickService()
    {
        if (!Flag("wcAdsServices")) return std::nullopt;
        if (Flag("wcNsfw") && Flag("ecNsfw") && Rand(0.0f, 1.0f) < 0.25f) {   // 2.3.0: company for coin, grown-ups only, nothing described
            for (const auto& name : Economy::Known({ "courtesan" })) {
                std::scoped_lock lock(g_lock);
                const auto* m = MemberOf(name);
                if (!m || AwayWhy(*m) || std::find(g_recentAds.begin(), g_recentAds.end(), Util::Lower(name)) != g_recentAds.end()) continue;
                g_recentAds.push_back(Util::Lower(name));
                json ad = BaseAd("service", m->name, "", "");
                ad["service"] = "company";
                ad["facts"] = "keeps company for coin, an evening at a time, and chooses whom; they say so with wit and a wink, nothing is described, and what it costs is told in a whisper";
                ad["fallback"] = "Good company of an evening. Whisper me.";
                return ad;
            }
        }
        for (auto [v, actor] : Candidates([](const Vendor& a_v) { return a_v.service || a_v.faction; })) {
            RE::BGSLocation* loc = nullptr;
            const auto [place, area] = PlaceOf(actor, &loc);
            std::string kind = v->service ? v->service->kind : "";
            if (kind.empty() && v->fence) kind = "fence";
            if (kind.empty() && loc && loc->HasKeywordString("LocTypeInn")) kind = "inn";
            if (kind.empty()) continue;
            if (kind == "hireling" && actor->IsPlayerTeammate()) continue;
            if (kind == "house") {
                const auto it = g_houseCells.find(v->service->detail);
                if (it == g_houseCells.end()) continue;   // the house is not in this game
                if (auto* owner = it->second->GetActorOwner(); owner && owner->GetFormID() == 0x7) continue;   // the player's already
            }
            json ad = BaseAd("service", v->name, place, area);
            ad["service"] = kind;
            ad["detail"] = v->service ? v->service->detail : "";
            ad["price"] = v->service ? v->service->price : (kind == "inn" ? 10 : 0);
            static const std::unordered_map<std::string, std::pair<const char*, const char*>> kText = {
                { "bard", { "plays and sings at {place}: songs on request, such as Ragnar the Red, The Dragonborn Comes, The Age of Oppression or The Age of Aggression; tips welcome",
                            "Live music at {place} tonight! Songs on request, tips welcome." } },
                { "inn", { "rents rooms at {place} for 10 gold a night, with food, mead and the latest rumours",
                           "Rooms for rent at {place}, 10 gold a night! Food, mead and rumours." } },
                { "carriage", { "drives a carriage from {place} to every hold of Skyrim for a fare",
                                "Carriage rides from {place} to every hold! Fair fares." } },
                { "horse", { "sells horses at {place} for {price} gold", "WTS horses for {price} gold at {place}!" } },
                { "ferry", { "sails from {place} to {detail} for {price} gold", "Boat to {detail}, {price} gold, from {place}!" } },
                { "hireling", { "is a sword for hire for {price} gold and can be found at {place}", "Sword for hire, {price} gold. Find me at {place}." } },
                { "house", { "sells the house {detail} for {price} gold on behalf of the Jarl, to someone the Jarl trusts",
                             "WTS {detail} for {price} gold! Ask me at {place}." } },
                { "wedding", { "sells Amulets of Mara for {price} gold and performs weddings at the Temple of Mara in Riften",
                               "Amulets of Mara for {price} gold, and weddings at the Temple of Mara in Riften!" } },
                { "job", { "buys {detail} at {place} for {price} gold a bundle; anyone with an axe can chop it there",
                           "WTB {detail}, {price} gold a bundle, at {place}!" } },
                { "fence", { "quietly buys stolen goods, no questions asked (keep it shady and never say where)",
                             "WTB 'found' goods, no questions asked ;)" } },
            };
            const auto& text = kText.at(kind);
            ad["facts"] = Fill(text.first, ad);
            ad["fallback"] = Fill(text.second, ad);
            const int price = ad["price"].get<int>();
            ad["must"] = kind == "house" ? std::string(v->service->detail) : price >= 100 ? std::to_string(price) : std::string{};
            static const std::unordered_map<std::string, const char*> kRole = { { "bard", "bard" }, { "inn", "innkeeper" },
                { "carriage", "carriage driver" }, { "horse", "sells horses" }, { "ferry", "boatman" }, { "hireling", "sword for hire" },
                { "house", "steward selling a house" }, { "wedding", "priest of Mara" }, { "job", "buys firewood" }, { "fence", "a shady buyer" } };
            NoteTrader(v->name, std::string(kRole.at(kind)) + (kind == "fence" || place.empty() ? "" : " at " + place + (area.empty() ? "" : ", " + area)));
            return ad;
        }
        return std::nullopt;
    }

    // Whether the player has begun a quest: an objective of it shown (or done) in the journal, or completed.
    bool QuestBegun(RE::TESQuest* a_quest)
    {
        if (!a_quest || a_quest->IsCompleted()) return true;
        for (auto* o : a_quest->objectives) {
            if (o && o->state.get() != RE::QUEST_OBJECTIVE_STATE::kDormant) return true;
        }
        return false;
    }

    std::string JoinText(const json& a_lines)
    {
        std::string out;
        if (a_lines.is_array()) {
            for (const auto& l : a_lines) {
                if (l.is_string()) out += (out.empty() ? "" : " ") + l.get<std::string>();
            }
        } else if (a_lines.is_string()) {
            out = a_lines.get<std::string>();
        }
        return out;
    }

    // The quest givers of the player's hold for the roster (wcQuestGivers): those with a lead to a quest not begun.
    // Asking also keeps SkyrimNet scanning the hold the player is in, so the leads are ready when an ad wants one.
    void RefreshQuestGivers()
    {
        json res;
        try {
            res = json::parse(PublicGetQuestLeads(0, 0));
        } catch (...) {
            return;
        }
        if (res.value("state", std::string{}) == "unavailable") return;
        const auto leads = res.value("leads", json::array());
        if (leads.empty() && res.value("state", std::string{}) != "ready") return;   // the first scan: keep the last list
        std::vector<Member> givers;
        std::set<std::string> seen;
        for (const auto& l : leads) {
            const auto name = Util::GameText(l.value("npcName", std::string{}));
            if (name.empty() || !seen.insert(Util::Lower(name)).second) continue;
            if (QuestBegun(RE::TESForm::LookupByID<RE::TESQuest>(static_cast<RE::FormID>(l.value("questFormId", 0u))))) continue;
            const auto quest = l.value("questName", std::string{});
            const auto where = l.value("locationName", std::string{});
            Member m{ name, "of " + (where.empty() ? res.value("locationName", std::string{"the hold"}) : where) +
                                (quest.empty() ? ", looking for help" : ", looking for help (" + quest + ")"), "questgiver" };
            if (auto* form = RE::TESForm::LookupByID(static_cast<RE::FormID>(l.value("npcFormId", 0u)))) {
                if (auto* actor = form->As<RE::Actor>()) {
                    if (actor->IsDead() || actor->IsDisabled()) continue;
                    if (auto* base = actor->GetActorBase()) m.base = base->GetFormID();
                } else if (form->Is(RE::FormType::NPC)) {
                    m.base = form->GetFormID();
                }
            }
            givers.push_back(std::move(m));
        }
        std::scoped_lock lock(g_lock);
        g_questGivers = std::move(givers);
    }

    // A quest giver of the hold the player is in, from SkyrimNet's quest leads: NPCs with a line that opens a quest the
    // player has not begun, read from their dialogue as the game would offer it now (main quests left out). Each quest
    // at most twice a save, and not again within half an hour.
    std::optional<json> PickQuest()
    {
        if (!Flag("wcAdsQuests") || !PublicGetQuestLeads) return std::nullopt;
        json res;
        try {
            res = json::parse(PublicGetQuestLeads(0, 0));
        } catch (...) {
            return std::nullopt;
        }
        if (res.value("state", std::string{}) != "ready") {
            logger::debug("World chat: quest leads {} {}", res.value("state", std::string{}), res.value("reason", std::string{}));
            return std::nullopt;
        }
        const auto removed = NameSet("wcRemoved");
        std::vector<json> leads;
        for (const auto& l : res.value("leads", json::array())) leads.push_back(l);
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::shuffle(leads.begin(), leads.end(), rng);
        const auto now = Clock::now();
        for (const auto& l : leads) {
            const auto name = l.value("npcName", std::string{});
            const auto questId = static_cast<RE::FormID>(l.value("questFormId", 0u));
            const auto key = Util::Lower(name);
            if (name.empty() || !questId || removed.contains(key)) continue;
            {
                std::scoped_lock lock(g_lock);
                if (g_dead.contains(key)) continue;
                if (std::find(g_recentAds.begin(), g_recentAds.end(), key) != g_recentAds.end()) continue;
                if (const auto it = g_questAds.find(questId); it != g_questAds.end() && (it->second.count >= 2 || now - it->second.last < 30min)) continue;
            }
            if (QuestBegun(RE::TESForm::LookupByID<RE::TESQuest>(questId))) continue;   // check the quest ourselves too
            if (auto* form = RE::TESForm::LookupByID(static_cast<RE::FormID>(l.value("npcFormId", 0u)))) {
                if (auto* actor = form->As<RE::Actor>(); actor && (actor->IsDead() || actor->IsDisabled())) continue;
            }
            const auto area = l.value("locationName", std::string{});
            const auto pitch = Util::Trim(JoinText(l.value("pitch", json::array())));
            const auto line = Util::Trim(l.value("line", std::string{}));
            const auto reply = Util::Trim(JoinText(l.value("reply", json::array())));
            if (pitch.empty() && line.empty() && reply.empty()) continue;   // 2.8.4: never ask the model to invent a quest from an empty lead
            json ad = BaseAd("quest", name, area, "");
            const auto quest = l.value("questName", std::string{});
            ad["quest"] = quest;
            ad["misc"] = l.value("questIsMisc", false);
            ad["pitch"] = pitch;
            ad["line"] = line;
            ad["reply"] = reply;
            {
                std::scoped_lock lock(g_lock);
                auto& qa = g_questAds[questId];
                ++qa.count;
                qa.last = now;
            }
            NoteTrader(name, "looking for help" + (quest.empty() ? std::string{} : " (" + quest + ")") + (area.empty() ? "" : " in " + area));
            return ad;
        }
        return std::nullopt;
    }

    // Game thread: someone to advertise and what: a quest giver, a service or a merchant or trainer, in random order.
    // A Prince or a Divine of the channel and the mortal they speak of: the player for a deed of theirs (a quest, a
    // dragon soul), else someone the last news or happenings named, else anyone in the channel, by what they are
    // known for. Game thread.
    // Who whispers to whom, and about what (2.2.1: only with something to say). Knowing someone was reason enough, so
    // whispers came out of nowhere ("keep your eyes sharp on the trail ahead") and went between people with nothing to
    // do with each other. Now there is an occasion, a post of the last quarter of an hour, used once:
    //  - to you (wcNpcWhispers): the one you wrote to or about; or, when you were written about, someone who really
    //    knows you (travels with you, a SkyBook friend, met in person);
    //  - between two NPCs (wcNpcWhispersBetween): one answered or named the other, and they know each other;
    //  - a merchant whispers an offer only to someone who just asked for a thing they have in stock.
    // Nobody whispers unasked twice in half an hour, and the one picked may still have nothing to say ("none").
    std::set<std::uint32_t> g_offeredOver;                         // requests a merchant answered (g_lock)
    std::unordered_map<std::string, Clock::time_point> g_whisperedAt;   // lower-case name -> their last unasked whisper (g_lock)
    constexpr std::int64_t kOccasionMs = 15 * 60 * 1000;

    std::optional<json> PickOffer(bool a_toYou, bool a_between)   // game thread
    {
        struct Request
        {
            std::uint32_t id;
            std::string who, text;   // who "" the player
        };
        std::vector<Request> asked;
        std::set<std::string> out;
        {
            std::scoped_lock lock(g_lock);
            for (auto it = g_log.rbegin(); it != g_log.rend() && WallMs() - it->ms < kOccasionMs; ++it) {
                if (!it->id || g_offeredOver.contains(it->id) || (it->player ? !a_toYou : !a_between || it->who.empty())) continue;
                if (!Requests::Wanted(it->text).empty()) asked.push_back({ it->id, it->player ? std::string{} : it->who, it->text });
            }
            out = std::set<std::string>(g_dead.begin(), g_dead.end());
        }
        if (asked.empty()) return std::nullopt;
        for (const auto& n : NameSet("wcRemoved")) out.insert(n);
        if (!g_vendorRefsBuilt) FindVendorRefs();
        std::vector<const Vendor*> pool;
        for (const auto& v : g_vendors) {
            if (v.faction && !v.fence && g_vendorRefs.contains(v.base) && !out.contains(Util::Lower(v.name))) pool.push_back(&v);
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::shuffle(pool.begin(), pool.end(), rng);
        if (pool.size() > 40) pool.resize(40);
        std::vector<std::pair<const Vendor*, std::vector<std::pair<std::int32_t, std::string>>>> shops;
        for (const auto* v : pool) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_vendorRefs[v->base]);
            if (actor && !actor->IsDead() && !actor->IsDisabled()) shops.emplace_back(v, StockOf(*v));
        }
        for (const auto& r : asked) {
            const auto want = Requests::Wanted(r.text);
            for (const auto& [v, stock] : shops) {
                if (Util::Lower(v->name) == Util::Lower(r.who)) continue;
                std::vector<std::string> names;
                for (const auto& i : stock) names.push_back(i.second);
                const auto best = Requests::Best(want, names);   // 2.7.1: the very thing before one like it
                if (best == std::string::npos) continue;
                const auto item = stock.begin() + static_cast<std::ptrdiff_t>(best);
                const auto [place, area] = PlaceOf(RE::TESForm::LookupByID<RE::Actor>(g_vendorRefs[v->base]));
                NoteTrader(v->name, VendorRole(*v, place, area));
                std::scoped_lock lock(g_lock);
                g_offeredOver.insert(r.id);
                const auto target = r.who.empty() ? Util::PlayerName() : r.who;
                return json{ { "from", v->name }, { "target", target }, { "between", !r.who.empty() }, { "why", target + " wrote in World: \"" + Util::Utf8Prefix(r.text, 240) + "\"" },
                    { "item", item->second }, { "price", item->first }, { "where", place + (place.empty() || area.empty() ? "" : ", ") + area }, { "re", r.id } };
            }
        }
        return std::nullopt;
    }

    std::optional<json> PickNpcWhisper()   // game thread
    {
        const bool toYou = Flag("wcNpcWhispers"), betweenOn = Flag("wcNpcWhispersBetween");
        if (!toYou && !betweenOn) return std::nullopt;
        if (betweenOn) {   // 2.3.0: two who still have something to settle
            if (auto deal = Deals::Next()) return deal;
        }
        if (auto offer = PickOffer(toYou, betweenOn)) {
            if (offer->value("between", false) && Deals::On()) {   // the seller writes first; they settle it in the same exchange
                const int price = offer->value("price", 0);
                (*offer)["deal"] = { { "what", offer->value("item", std::string{}) }, { "kind", "thing" }, { "low", price * 7 / 10 }, { "high", price }, { "victim", "" }, { "sells", true } };
            }
            return offer;
        }
        // 2.7.0: whom somebody made up their mind to write to, and what about (Minds). Before, one of the people a recent post
        // named or answered was drawn by chance; now those posts are news to them, and they decide.
        const auto pick = Minds::TakeWhisper([&](const std::string& a_name) {
            std::scoped_lock lock(g_lock);
            const auto* m = MemberOf(a_name);
            if (!m || m->group == "divine" || g_dead.contains(Util::Lower(a_name)) || AwayWhy(*m)) return false;
            const auto it = g_whisperedAt.find(Util::Lower(a_name));
            return it == g_whisperedAt.end() || Clock::now() - it->second > 10min;
        });
        if (!pick) return std::nullopt;
        const bool between = pick->value("between", false);
        if (between ? !betweenOn : !toYou) return std::nullopt;
        std::scoped_lock lock(g_lock);
        g_whisperedAt[Util::Lower(Util::JStr(*pick, "from"))] = Clock::now();
        return pick;
    }

    std::optional<json> PickDivine()
    {
        RebuildRoster();
        std::scoped_lock lock(g_lock);
        std::vector<const Member*> gods, mortals;
        for (const auto& m : g_roster) {
            if (g_dead.contains(Util::Lower(m.name))) continue;
            (m.group == "divine" ? gods : mortals).push_back(&m);
        }
        // 2.8.3: gather Divines & Daedric Princes currently active in chat (all gods hold moderator rights)
        std::vector<std::string> activeGods;
        for (std::size_t i = g_log.size(); i-- > 0 && g_log.size() - i <= 40;) {
            if (g_log[i].group == "divine" && !g_log[i].who.empty()) {
                if (std::find(activeGods.begin(), activeGods.end(), g_log[i].who) == activeGods.end()) activeGods.push_back(g_log[i].who);
            }
        }
        for (const auto* g : gods) {
            if (std::find(activeGods.begin(), activeGods.end(), g->name) == activeGods.end()) activeGods.push_back(g->name);
        }
        if (auto c = Moderators::Next(activeGods)) return c;   // 2.4.0 & 2.8.3: Today's Hosts + any active god/Prince
        {   // 2.7.1: the day's hosts go before the other gods, when they have something to say and the channel has room for it
            const auto since = WallMs() - 120000;
            int lately = 0;
            for (auto it = g_log.rbegin(); it != g_log.rend() && it->ms > since; ++it) ++lately;
            if (auto h = Contests::HostTurn(lately > 8 || !g_posting.empty())) return h;
            Contests::NoHostNext();
        }
        if (gods.empty()) return std::nullopt;
        const auto* god = gods[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(gods.size()) - 0.001f))];
        const auto player = Util::PlayerName();
        std::vector<std::string> playerDeeds;
        std::vector<std::pair<std::string, std::string>> others;   // name, deed
        for (const auto& e : g_events) {
            if (Names(Util::Lower(e), player)) playerDeeds.push_back(e);
            for (const auto* m : mortals) {
                if (Names(Util::Lower(e), m->name)) others.emplace_back(m->name, e);
            }
        }
        for (std::size_t i = g_log.size() > 40 ? g_log.size() - 40 : 0; i < g_log.size(); ++i) {
            if (g_log[i].type != "news") continue;
            for (const auto* m : mortals) {
                if (Names(Util::Lower(g_log[i].text), m->name)) others.emplace_back(m->name, g_log[i].text);
            }
        }
        std::string target, deed;
        // The player's deeds by their share of what happened, at most a third of the time when others did things too.
        const float yours = others.empty() ? 1.0f : std::min(0.33f, static_cast<float>(playerDeeds.size()) / static_cast<float>(playerDeeds.size() + others.size()));
        if (!playerDeeds.empty() && Rand(0.0f, 1.0f) < yours) {
            target = player;
            deed = playerDeeds.back();
        } else if (!others.empty()) {
            const auto n = std::min<std::size_t>(others.size(), 3);   // one of the latest
            const auto& o = others[others.size() - 1 - static_cast<std::size_t>(Rand(0.0f, static_cast<float>(n) - 0.001f))];
            target = o.first;
            deed = o.second;
        } else if (!mortals.empty()) {
            target = mortals[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(mortals.size()) - 0.001f))]->name;
        } else {
            target = player;
        }
        return json{ { "god", god->name }, { "target", target }, { "deed", deed }, { "self", Rand(0.0f, 1.0f) < 0.3f } };   // 2.3.0: self: of their own fame
    }

    // 2.2.1: work people ask for: what is asked, the words that give it away in a post, who does it (words of their role),
    // and what it costs. The economy to come (2.3.0) keeps the books; here it is asked for and answered.
    struct Work
    {
        const char* what;
        std::vector<const char*> spot, by;   // vectors: an initializer_list's words would not outlive the table's making (the crash of 2.5.0 in PickAnswer)
        int low, high;
    };
    const std::vector<Work>& Works()
    {
        static const std::vector<Work> kWorks = {
            { "a blacksmith to make or mend something of theirs (a blade, a helm, a hinge, a horseshoe)", { "smith", "forge", "mend", "sharpen", "horseshoe", "reforge" }, { "smith", "armorer", "armourer" }, 30, 400 },
            { "a priest or healer for a wound, a sickness or a curse", { "heal", "wound", "sick", "cure", "curse", "bless", "rattles", "ataxia" }, { "priest", "healer", "temple" }, 10, 120 },
            { "an alchemist to brew something particular", { "brew", "alchem", "tonic", "remedy", "salve", "poultice" }, { "apothecary", "alchem", "herbalist" }, 25, 250 },
            { "a mage to enchant, recharge or explain something odd", { "enchant", "recharge", "mage", "wizard", "magicka", "soul gem" }, { "wizard", "mage", "enchant", "college" }, 80, 600 },
            { "a hunter for fresh meat, a pelt or a beast that takes their animals", { "hunter", "pelt", "venison", "hunt" }, { "hunter", "huntress" }, 20, 120 },
            { "a bard for a feast, a wedding or a wake", { "bard", "song", "music", "lute", "sing" }, { "bard" }, 25, 150 },
            { "a strong arm to guard a cart, collect a debt or clear a cellar", { "guard", "sellsword", "escort", "muscle", "cellar", "debt", "protection", "mercenary" }, { "sellsword", "mercenary", "sword for hire", "companion", "hire" }, 50, 500 },
            { "passage somewhere, by cart or by boat", { "passage", "carriage", "cart to", "ride to", "boat", "ferry", "sail" }, { "carriage", "ferry", "captain", "sailor" }, 20, 250 },
            { "hands for the harvest, the woodpile or the mine", { "harvest", "farmhand", "firewood", "dig", "miner", "hands for" }, { "farmer", "farmhand", "miner", "lumberjack", "mill" }, 10, 80 },
            { "company for an evening, for coin (said the way such things are said in public, nothing described)", { "company", "lonely", "courtesan", "bawdy", "bed warm" }, { "courtesan" }, 20, 200 },   // only with ecNsfw
            { "clothes made or altered for an occasion", { "tailor", "dress", "gown", "robe", "stitch", "sew" }, { "tailor", "clothier", "radiant raiment", "seamstress" }, 30, 300 },
        };
        return kWorks;
    }
    bool NightWork() { return Flag("wcNsfw") && Flag("ecNsfw"); }   // 2.3.0
    // Someone of the channel wants something: a few things shops have right now and some work people do, to choose from.
    std::optional<json> PickWanted()   // game thread
    {
        if (!Flag("wcAdsWanted")) return std::nullopt;
        static std::mt19937 rng{ std::random_device{}() };
        json wares = json::array(), works = json::array();
        for (auto [v, actor] : Candidates([](const Vendor& a_v) { return a_v.faction && !a_v.fence; })) {
            auto stock = StockOf(*v);
            std::erase_if(stock, [](const auto& i) { return i.first < 5 || i.first > 1200; });
            if (stock.empty()) continue;
            const auto& i = stock[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(stock.size()) - 0.001f))];
            wares.push_back({ { "item", i.second }, { "price", i.first } });
            if (wares.size() >= 5) break;
        }
        std::vector<std::size_t> order(Works().size());
        std::iota(order.begin(), order.end(), std::size_t{ 0 });
        std::shuffle(order.begin(), order.end(), rng);
        std::erase_if(order, [](std::size_t i) { return !NightWork() && std::string_view(Works()[i].what).starts_with("company"); });
        for (std::size_t i = 0; i < 3; ++i) works.push_back(Works()[order[i]].what);
        std::string who;
        if (Rand(0.0f, 1.0f) < 0.5f) {   // 2.3.0: someone whose trade runs short of what it takes
            const auto need = Economy::PickNeed([](const std::string& a_name) {
                std::scoped_lock lock(g_lock);
                const auto* m = MemberOf(a_name);
                return m && !g_dead.contains(Util::Lower(a_name)) && !AwayWhy(*m) && std::find(g_recentAds.begin(), g_recentAds.end(), Util::Lower(a_name)) == g_recentAds.end();
            });
            if (need) {
                json ad = BaseAd("buy", need->first, "", "");
                ad["wares"] = json::array(), ad["works"] = json::array(), ad["need"] = need->second;
                std::scoped_lock lock(g_lock);
                g_recentAds.push_back(Util::Lower(need->first));
                while (g_recentAds.size() > 8) g_recentAds.pop_front();
                return ad;
            }
        }
        {
            const auto removed = NameSet("wcRemoved");
            std::scoped_lock lock(g_lock);
            std::vector<std::string> can;
            for (const auto& m : g_roster) {
                const auto key = Util::Lower(m.name);
                if (m.group == "divine" || m.group == "local" || g_dead.contains(key) || removed.contains(key) || AwayWhy(m)) continue;
                if (std::find(g_recentAds.begin(), g_recentAds.end(), key) == g_recentAds.end()) can.push_back(m.name);
            }
            if (can.empty()) return std::nullopt;
            who = can[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(can.size()) - 0.001f))];
            g_recentAds.push_back(Util::Lower(who));
            while (g_recentAds.size() > 8) g_recentAds.pop_front();
        }
        json ad = BaseAd("buy", who, "", "");
        ad["wares"] = wares;
        ad["works"] = works;
        return ad;
    }
    // A request in World that nobody who can help has answered: whoever has the thing in stock, or does that work,
    // answers it in public (in a whisper when NPCs whisper to each other: PickOffer).
    std::optional<json> PickAnswer()   // game thread
    {
        if (!Flag("wcAdsWanted")) return std::nullopt;
        if (const auto offer = PickOffer(false, true)) {
            json ad = BaseAd("answer", offer->value("from", std::string{}), "", "");
            ad["asker"] = offer->value("target", std::string{});
            for (const char* k : { "why", "item", "price", "where", "re" }) ad[k] = (*offer)[k];
            return ad;
        }
        std::scoped_lock lock(g_lock);
        for (auto it = g_log.rbegin(); it != g_log.rend() && WallMs() - it->ms < kOccasionMs; ++it) {
            if (!it->id || it->player || it->who.empty() || g_offeredOver.contains(it->id) || Requests::Wanted(it->text).empty()) continue;
            const auto words = Requests::Words(it->text);
            const auto text = " " + Util::Lower(it->text);
            for (const auto& w : Works()) {
                const bool night = std::string_view(w.what).starts_with("company");
                if (night && !NightWork()) continue;
                if (std::none_of(w.spot.begin(), w.spot.end(), [&](const char* k) { return text.find(std::string(" ") + k) != std::string::npos; })) continue;
                std::vector<const Member*> can;
                for (const auto& m : g_roster) {
                    if (m.group == "divine" || Util::Lower(m.name) == Util::Lower(it->who) || g_dead.contains(Util::Lower(m.name)) || AwayWhy(m)) continue;
                    const auto role = Util::Lower(m.role) + " " + Economy::TradeOf(m.name);   // 2.3.0: their trade too
                    if (std::any_of(w.by.begin(), w.by.end(), [&](const char* k) { return role.find(k) != std::string::npos; })) can.push_back(&m);
                }
                if (can.empty()) continue;
                const auto* m = can[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(can.size()) - 0.001f))];
                g_offeredOver.insert(it->id);
                json ad = BaseAd("answer", m->name, "", "");
                ad["asker"] = it->who;
                ad["why"] = it->who + " wrote in World: \"" + Util::Utf8Prefix(it->text, 240) + "\"";
                ad["low"] = w.low, ad["high"] = w.high;
                ad["re"] = it->id;
                return ad;
            }
        }
        return std::nullopt;
    }

    // 2.8.4: Grounded, completable [LFM] task payouts & verifiers.
    void PayLfmReward(const LfmTask& a_task, const std::string& a_how, bool a_giveGold)   // game thread, g_lock NOT held
    {
        if (a_giveGold && a_task.reward > 0) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
            if (player && coin) player->AddObjectToContainer(coin, nullptr, a_task.reward, nullptr);
        }
        {
            std::scoped_lock lock(g_lock);
            GiveRenown("", a_task.renown);
        }
        Shop::Earn("", a_task.renown * 15, "LFM task for " + a_task.who);
        Ledger::Count("", "deals");
        Ledger::Count("", "lfm_done");
        Ledger::Count(a_task.who, "lfm_done");
        Activity::Note(a_task.who, std::format("paid {} ({} gold, +{} renown) for LFM: {}", Util::PlayerName(), a_task.reward, a_task.renown, a_how));
        Chat::System(std::format("LFM completed ({}): {} — {}+{} renown, +{} Flare points!",
            a_task.who, a_how, a_giveGold ? std::format("+{} gold, ", a_task.reward) : std::string{}, a_task.renown, a_task.renown * 15));
        const std::string thanks = a_giveGold
            ? std::format("@{} Just what I needed — sent {} gold your way. Appreciate it.", Util::PlayerName(), a_task.reward)
            : std::format("@{} Got the delivery, thanks! Pleasure doing business.", Util::PlayerName());
        Held h{ 0, Clock::now() + Seconds(Rand(3.0f, 7.0f)), Line{ a_task.who, thanks, false, "", "", "lfm" } };
        h.line.ready = true;
        h.line.re = a_task.postId;
        {
            std::scoped_lock lock(g_lock);
            if (h.line.re) FillComment(h.line);
            if (g_heldPosts.size() < 60) g_heldPosts.push_back(std::move(h));
        }
    }

    void CheckLfmPlayerPost(const Line& a_line)   // game thread
    {
        if (!a_line.player) return;
        const auto nowMs = WallMs();
        constexpr std::int64_t kLfmExpireMs = 2LL * 60 * 60 * 1000;
        const bool hasPic = !a_line.pic.empty();
        const std::string picDesc = hasPic ? Util::Lower(PictureText(a_line.pic)) : std::string{};
        const std::string textLow = Util::Lower(a_line.text + " " + a_line.cap);
        const auto* player = RE::PlayerCharacter::GetSingleton();
        const std::string hereLow = Util::Lower(PlaceName() + " " + (player ? Eyes::Place(const_cast<RE::PlayerCharacter*>(player)) : std::string{}));

        // Extract any valid SkyTube short ids linked in this post
        std::vector<std::string> linkedShorts;
        for (const auto& m : Links::Extract(a_line.text)) {
            const auto nl = Util::Lower(m.norm);
            if (nl.starts_with("skyrim.net/skytube/")) {
                auto tail = m.norm.substr(19);
                if (const auto sl = tail.find('/'); sl != std::string::npos) tail.resize(sl);
                const auto tl = Util::Lower(tail);
                if (!tail.empty() && tl != "trend" && tl != "friends" && tl != "liked" && !tl.starts_with("search?") && !tl.starts_with("tag") && !tl.starts_with("@")) {
                    if (const auto s = Shorts::Find(tail); s.is_object() && !s.empty()) linkedShorts.push_back(tail);
                }
            }
        }

        std::vector<std::pair<LfmTask, std::string>> done;
        {
            std::scoped_lock lock(g_lock);
            std::erase_if(g_lfmTasks, [&](const LfmTask& t) { return t.done || (nowMs - t.createdMs > kLfmExpireMs); });
            for (auto& t : g_lfmTasks) {
                if (t.done) continue;
                const bool direct = (a_line.re != 0 && a_line.re == t.postId);
                const bool inLfm = (a_line.type == "lfm");
                if (!direct && !inLfm) continue;

                if (t.kind == "photo_person" && hasPic) {
                    bool ok = Names(picDesc + " " + textLow, t.target);
                    if (!ok && direct && player) {
                        const auto tLow = Util::Lower(t.target);
                        for (const auto& [nm, ref] : g_nearbyRefs) {
                            if (ref && Util::Lower(nm) == tLow) {
                                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(ref); a && !a->IsDead()) {
                                    ok = a->GetPosition().GetDistance(player->GetPosition()) <= 1600.0f;
                                }
                                break;
                            }
                        }
                    }
                    if (ok) {
                        t.done = true;
                        done.emplace_back(t, "photo of " + t.target);
                    }
                } else if (t.kind == "photo_place" && hasPic) {
                    if (!t.matchKey.empty() && (hereLow.find(t.matchKey) != std::string::npos || picDesc.find(t.matchKey) != std::string::npos)) {
                        t.done = true;
                        done.emplace_back(t, "scouting photo of " + t.target);
                    }
                } else if (t.kind == "short_film" && !linkedShorts.empty()) {
                    t.done = true;
                    done.emplace_back(t, "SkyTube short linked (" + linkedShorts.front() + ")");
                } else if (t.kind == "meme_roast" && hasPic) {
                    const bool isMeme = Pictures::HasMeme(a_line.pic) || !a_line.cap.empty() || Util::Lower(a_line.pic).find("meme") != std::string::npos || direct;
                    if (isMeme && (direct || Names(textLow + " " + picDesc, t.target))) {
                        t.done = true;
                        done.emplace_back(t, "meme about " + t.target);
                    }
                }
            }
        }
        for (const auto& [task, how] : done) PayLfmReward(task, how, true);
    }

    void CheckLfmKill(RE::Actor* a_victim, RE::Actor* a_killer)   // game thread
    {
        if (!a_victim || !a_killer || a_victim == a_killer) return;
        if (!a_killer->IsPlayerRef() && !a_killer->IsPlayerTeammate()) return;
        std::string hay = " ";
        if (const char* n = a_victim->GetName(); n && *n) hay += Util::Lower(Util::GameText(n)) + " ";
        if (auto* r = a_victim->GetRace()) {
            if (r->GetFullName() && *r->GetFullName()) hay += Util::Lower(Util::GameText(r->GetFullName())) + " ";
            if (r->GetFormEditorID() && *r->GetFormEditorID()) hay += Util::Lower(r->GetFormEditorID()) + " ";
        }
        if (auto* b = a_victim->GetActorBase(); b && b->GetFormEditorID() && *b->GetFormEditorID()) hay += Util::Lower(b->GetFormEditorID()) + " ";
        if (a_victim->IsDragon()) hay += "dragon ";

        std::vector<LfmTask> completed;
        std::vector<std::string> notes;
        const auto nowMs = WallMs();
        constexpr std::int64_t kLfmExpireMs = 2LL * 60 * 60 * 1000;
        {
            std::scoped_lock lock(g_lock);
            std::erase_if(g_lfmTasks, [&](const LfmTask& t) { return t.done || (nowMs - t.createdMs > kLfmExpireMs); });
            for (auto& t : g_lfmTasks) {
                if (t.done || t.kind != "hunt_bounty" || t.matchKey.empty()) continue;
                if (hay.find(t.matchKey) == std::string::npos) continue;
                ++t.progress;
                if (t.progress >= t.count) {
                    t.done = true;
                    completed.push_back(t);
                } else {
                    notes.push_back(std::format("LFM progress ({}): {}/{} {} slain.", t.who, t.progress, t.count, t.target));
                }
            }
        }
        for (const auto& s : notes) Chat::System(s);
        for (const auto& t : completed) PayLfmReward(t, std::format("{} {} slain", t.count, t.target), true);
    }

    // 2.8.4: Pick a real, non-quest, acquirable Skyrim item (live vendor stock or real IngredientItem from TESDataHandler).
    struct RealItem { RE::FormID form = 0; std::int32_t value = 0; std::string name; };
    std::optional<RealItem> PickRealNonQuestItem()   // game thread
    {
        std::vector<RealItem> pool;
        std::set<RE::FormID> seen;
        auto okName = [](const std::string& n) {
            const auto l = Util::Lower(n);
            return n.size() >= 3 && n.size() <= 48 && l.find("key") == std::string::npos && l.find("test") == std::string::npos &&
                   l.find("dummy") == std::string::npos && l.find("quest") == std::string::npos && Requests::Sellable(n);
        };
        for (auto [v, actor] : Candidates([](const Vendor& a_v) { return a_v.faction && !a_v.fence; })) {
            auto* chest = v->faction ? v->faction->vendorData.merchantContainer : nullptr;
            if (!chest) continue;
            auto inv = chest->GetInventory([](RE::TESBoundObject& a_obj) {
                const char* n = a_obj.GetName();
                return n && *n && a_obj.GetFormID() != 0xF && !a_obj.Is(RE::FormType::LeveledItem) && !a_obj.Is(RE::FormType::KeyMaster) && a_obj.GetPlayable();
            });
            for (auto& [obj, data] : inv) {
                const auto& [count, entry] = data;
                if (count <= 0 || (entry && entry->IsQuestObject()) || !seen.insert(obj->GetFormID()).second) continue;
                const auto val = entry ? entry->GetValue() : obj->GetGoldValue();
                const auto nm = ItemName(entry && entry->GetDisplayName() ? entry->GetDisplayName() : obj->GetName());
                if (val >= 12 && val <= 350 && okName(nm)) pool.push_back({ obj->GetFormID(), val, nm });
            }
            if (pool.size() >= 30) break;
        }
        if (pool.size() < 8) {
            if (auto* dh = RE::TESDataHandler::GetSingleton()) {
                for (auto* ing : dh->GetFormArray<RE::IngredientItem>()) {
                    if (!ing || ing->IsDeleted() || !ing->GetPlayable() || !seen.insert(ing->GetFormID()).second) continue;
                    const char* raw = ing->GetName();
                    if (!raw || !*raw) continue;
                    const auto nm = ItemName(raw);
                    const auto val = ing->GetGoldValue();
                    if (val >= 15 && val <= 280 && okName(nm)) pool.push_back({ ing->GetFormID(), val, nm });
                    if (pool.size() >= 48) break;
                }
            }
        }
        if (pool.empty()) return std::nullopt;
        return pool[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(pool.size()) - 0.001f))];
    }

    // 2.8.4: Pick a grounded, genuinely doable [LFM] job (real non-quest item, Oculory photo/short/meme, real hunt, or SkyBook favor).
    std::optional<json> PickLfmTask()   // game thread
    {
        if (!Flag("wcAdsQuests")) return std::nullopt;
        const auto removed = NameSet("wcRemoved");
        std::string who, whoPlace;
        std::vector<std::string> peopleTargets;
        {
            std::scoped_lock lock(g_lock);
            const auto nowMs = WallMs();
            std::erase_if(g_lfmTasks, [&](const LfmTask& t) { return t.done || (nowMs - t.createdMs > 2LL * 60 * 60 * 1000); });
            if (g_lfmTasks.size() >= 6) return std::nullopt;   // don't flood LFM with open tasks
            std::set<std::string> busy;
            for (const auto& t : g_lfmTasks) busy.insert(Util::Lower(t.who));
            std::vector<const Member*> cands;
            for (const auto& m : g_roster) {
                const auto k = Util::Lower(m.name);
                if (m.group == "divine" || m.group == "local" || g_dead.contains(k) || removed.contains(k) || AwayWhy(m)) continue;
                peopleTargets.push_back(m.name);
                if (busy.contains(k) || std::find(g_recentAds.begin(), g_recentAds.end(), k) != g_recentAds.end()) continue;
                cands.push_back(&m);
            }
            if (cands.empty()) return std::nullopt;
            const auto* pick = cands[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(cands.size()) - 0.001f))];
            who = pick->name;
            g_recentAds.push_back(Util::Lower(who));
            while (g_recentAds.size() > 8) g_recentAds.pop_front();
        }
        std::erase_if(peopleTargets, [&](const std::string& n) { return Util::Lower(n) == Util::Lower(who) || Util::Lower(n) == Util::Lower(Util::PlayerName()); });

        // Build candidate doable task categories
        std::vector<std::string> kinds{ "item_fetch", "item_fetch", "hunt_bounty", "hunt_bounty", "photo_place" };
        if (!peopleTargets.empty()) kinds.push_back("photo_person"), kinds.push_back("meme_roast");
        if (Flag("wcShorts")) kinds.push_back("short_film");
        if (Walls::On() && Friends::On() && Friends::Are({}, who)) kinds.push_back("skybook_wall");
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::shuffle(kinds.begin(), kinds.end(), rng);

        LfmTask task;
        task.who = who;
        task.createdMs = WallMs();
        std::string summary, how, fallback;

        for (const auto& k : kinds) {
            if (k == "item_fetch") {
                const auto it = PickRealNonQuestItem();
                if (!it) continue;
                const int qty = it->value < 35 ? static_cast<int>(Rand(2.0f, 4.99f)) : it->value < 120 ? static_cast<int>(Rand(1.0f, 3.99f)) : 1;
                const int each = std::max(15, static_cast<int>(std::lround(it->value * Rand(1.6f, 2.0f))));
                task.kind = k, task.form = it->form, task.target = it->name, task.matchKey = Util::Lower(it->name);
                task.count = qty, task.reward = qty * each, task.renown = std::clamp(3 + task.reward / 80, 3, 8);
                const std::string qtyStr = qty > 1 ? std::format("{} {}", qty, it->name) : it->name;
                summary = std::format("acquire {} (paying {} gold total — {} gold each)", qtyStr, task.reward, each);
                how = "click the delivery card under this post to hand over the item(s) from your inventory";
                fallback = std::format("LFM: need {} — paying {} gold total. Deliver on the card below!", qtyStr, task.reward);
                break;
            }
            if (k == "photo_person" && !peopleTargets.empty()) {
                const auto& subj = peopleTargets[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(peopleTargets.size()) - 0.001f))];
                static const char* kAngles[] = { "proof of what they're up to", "a candid shot for my records", "evidence I can actually show people", "a recent photo so I know they're still around" };
                const char* why = kAngles[static_cast<std::size_t>(Rand(0.0f, 3.99f))];
                task.kind = k, task.target = subj, task.matchKey = Util::Lower(subj);
                task.count = 1, task.reward = 10 * static_cast<int>(Rand(11.0f, 22.99f)), task.renown = 5;
                summary = std::format("snap a photo of {} ({}) and reply here with the picture, paying {} gold", subj, why, task.reward);
                how = "reply to this [LFM] post with a photo/snip showing " + subj;
                fallback = std::format("LFM: paying {} gold for a photo of {} ({}). Reply here with the shot!", task.reward, subj, why);
                break;
            }
            if (k == "photo_place") {
                std::vector<std::string> places;
                if (const auto here = Util::Trim(PlaceName()); !here.empty() && here != "Skyrim" && here != "Tamriel") places.push_back(here);
                for (const char* p : { "Whiterun", "Riverwood", "Dragonsreach", "The Bannered Mare", "Solitude", "Windhelm", "Riften", "Markarth", "Falkreath", "Morthal", "Dawnstar", "Winterhold", "Bleak Falls Barrow" }) {
                    places.emplace_back(p);
                }
                const auto& pl = places[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(places.size()) - 0.001f))];
                task.kind = k, task.target = pl, task.matchKey = Util::Lower(pl);
                task.count = 1, task.reward = 10 * static_cast<int>(Rand(9.0f, 18.99f)), task.renown = 4;
                summary = std::format("take a scouting photo at {} and reply here with the picture, paying {} gold", pl, task.reward);
                how = "reply to this [LFM] post with a photo taken at " + pl;
                fallback = std::format("LFM: need a current scouting photo of {} — paying {} gold. Reply here with the pic!", pl, task.reward);
                break;
            }
            if (k == "short_film") {
                task.kind = k, task.target = "a SkyTube short", task.matchKey = "skytube";
                task.count = 1, task.reward = 10 * static_cast<int>(Rand(14.0f, 24.99f)), task.renown = 6;
                summary = std::format("film a SkyTube short and reply here with its SkyTube link, paying {} gold", task.reward);
                how = "film a short and share or paste its http://skyrim.net/skytube/... link in a reply here";
                fallback = std::format("LFM: paying {} gold for someone to film a SkyTube short and drop the link right here!", task.reward);
                break;
            }
            if (k == "meme_roast" && !peopleTargets.empty()) {
                const auto& subj = peopleTargets[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(peopleTargets.size()) - 0.001f))];
                task.kind = k, task.target = subj, task.matchKey = Util::Lower(subj);
                task.count = 1, task.reward = 10 * static_cast<int>(Rand(10.0f, 19.99f)), task.renown = 5;
                summary = std::format("make a meme about {} and reply here with it, paying {} gold", subj, task.reward);
                how = "reply to this [LFM] post with a meme image about " + subj;
                fallback = std::format("LFM: paying {} gold for a good meme about {} — reply here with it!", task.reward, subj);
                break;
            }
            if (k == "hunt_bounty") {
                struct Hunt { const char* label; const char* key; int lo, hi, goldEach, ren; };
                static constexpr Hunt kHunts[] = {
                    { "bandits", "bandit", 2, 4, 70, 5 },
                    { "draugr", "draugr", 3, 5, 60, 5 },
                    { "wolves", "wolf", 3, 5, 40, 4 },
                    { "sabre cats", "sabre", 1, 2, 120, 5 },
                    { "bears", "bear", 1, 2, 120, 5 },
                    { "frostbite spiders", "spider", 2, 4, 55, 4 },
                    { "trolls", "troll", 1, 2, 160, 6 },
                    { "giants", "giant", 1, 1, 350, 8 },
                    { "vampires", "vampire", 2, 3, 120, 6 },
                    { "Forsworn", "forsworn", 2, 4, 80, 5 },
                    { "skeletons", "skeleton", 3, 5, 45, 4 },
                    { "dragons", "dragon", 1, 1, 500, 10 },
                };
                const auto& h = kHunts[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(std::size(kHunts)) - 0.001f))];
                const int cnt = h.lo == h.hi ? h.lo : static_cast<int>(Rand(static_cast<float>(h.lo), static_cast<float>(h.hi) + 0.99f));
                task.kind = k, task.target = h.label, task.matchKey = h.key;
                task.count = cnt, task.reward = cnt * h.goldEach, task.renown = h.ren;
                summary = std::format("thin out {} {} anywhere in Skyrim, paying {} gold once done", cnt, h.label, task.reward);
                how = std::format("slay {} {} (tracked automatically)", cnt, h.label);
                fallback = std::format("LFM bounty: clear out {} {} — paying {} gold once the job is done!", cnt, h.label, task.reward);
                break;
            }
            if (k == "skybook_wall") {
                task.kind = k, task.target = who + "'s SkyBook page", task.matchKey = Util::Lower(who);
                task.count = 1, task.reward = 10 * static_cast<int>(Rand(6.0f, 11.99f)), task.renown = 3;
                summary = std::format("leave a note or shoutout on {}'s SkyBook page, paying {} gold", who, task.reward);
                how = "open " + who + "'s SkyBook page and write on their wall";
                fallback = std::format("LFM: paying {} gold to anyone who drops a note on my SkyBook page!", task.reward);
                break;
            }
        }
        if (task.kind.empty()) return std::nullopt;
        {
            std::scoped_lock lock(g_lock);
            task.id = g_nextLfmId++;
            g_lfmTasks.push_back(task);
            while (g_lfmTasks.size() > 12) g_lfmTasks.pop_front();
        }
        json ad = BaseAd("lfm_task", who, whoPlace, "");
        ad["lfm_id"] = task.id;
        ad["task_kind"] = task.kind;
        ad["target"] = task.target;
        ad["count"] = task.count;
        ad["reward"] = task.reward;
        ad["summary"] = summary;
        ad["how"] = how;
        ad["fallback"] = fallback;
        logger::info("World chat: picked grounded [LFM] task #{} ({}) by {}: {} ({}g)", task.id, task.kind, who, task.target, task.reward);
        return ad;
    }

    // 2.8.4: WoW-style public faction & guild recruitment ads for the [Recruit] channel (secret orders stay quiet).
    std::optional<json> PickRecruit()   // game thread
    {
        if (!Flag("wcAds")) return std::nullopt;
        const auto catalog = Flare::BadgeCatalog();
        if (!catalog.is_object() || catalog.empty()) return std::nullopt;
        const auto removed = NameSet("wcRemoved");
        struct Recruiter { std::string name, role, badge, faction; RE::FormID ref = 0; };
        std::vector<Recruiter> cands;
        {
            std::scoped_lock lock(g_lock);
            for (const auto& m : g_roster) {
                const auto k = Util::Lower(m.name);
                if (m.group == "divine" || g_dead.contains(k) || removed.contains(k) || AwayWhy(m)) continue;
                if (std::find(g_recentAds.begin(), g_recentAds.end(), k) != g_recentAds.end()) continue;
                const auto it = g_badgeOf.find(k);
                if (it == g_badgeOf.end() || it->second.empty() || !catalog.contains(it->second)) continue;
                const auto& info = catalog[it->second];
                if (info.value("secret", false)) continue;   // Dark Brotherhood, Thieves Guild, etc. never advertise openly
                const auto label = Util::JStr(info, "label");
                if (label.empty()) continue;
                cands.push_back({ m.name, m.role, it->second, label, m.ref });
            }
        }
        if (cands.empty()) return std::nullopt;
        const auto& pick = cands[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(cands.size()) - 0.001f))];
        {
            std::scoped_lock lock(g_lock);
            g_recentAds.push_back(Util::Lower(pick.name));
            while (g_recentAds.size() > 8) g_recentAds.pop_front();
        }
        std::string rank;
        if (pick.ref) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(pick.ref)) {
                const auto fr = Flare::RankIn(a, pick.badge);
                if (!fr.title.empty()) rank = fr.title;
            }
        }
        if (rank.empty()) rank = pick.role;

        const auto lowFac = Util::Lower(pick.faction + " " + pick.badge);
        std::string hq, pitch;
        if (lowFac.find("companion") != std::string::npos) {
            hq = "Jorrvaskr, Whiterun";
            pitch = "strong arms and shield-brothers/sisters for guild contracts, sparring, and glory — all weapon styles welcome, speak to Kodlak or the Circle";
        } else if (lowFac.find("college") != std::string::npos && lowFac.find("bard") == std::string::npos) {
            hq = "the College of Winterhold";
            pitch = "new apprentices with magical aptitude for arcane study, library access, and safe spellcraft — report to the bridge for a quick ward or spell test";
        } else if (lowFac.find("bard") != std::string::npos) {
            hq = "the Bards College, Solitude";
            pitch = "poets, musicians, and quick-tongued travellers for festival work, verse, and patronage across the holds — speak with Viarmo";
        } else if (lowFac.find("dawnguard") != std::string::npos) {
            hq = "Fort Dawnguard, east of Riften";
            pitch = "vampire hunters, crossbowmen, and fearless fighters to hold the line against the undead — gear and training provided";
        } else if (lowFac.find("imperial") != std::string::npos || lowFac.find("legion") != std::string::npos) {
            hq = "Castle Dour, Solitude";
            pitch = "disciplined recruits for the Imperial Legion — steady pay, steel armor, and a place in the ranks under General Tullius";
        } else if (lowFac.find("stormcloak") != std::string::npos) {
            hq = "Palace of the Kings, Windhelm";
            pitch = "true fighters ready to take up arms for Skyrim's independence under Ulfric Stormcloak — speak with Galmar Stone-Fist";
        } else if (lowFac.find("blade") != std::string::npos) {
            hq = "Sky Haven Temple";
            pitch = "capable dragon-hunters ready to stand watch with the Blades against the returning wyrms";
        } else if (lowFac.find("vigilant") != std::string::npos) {
            hq = "the Hall of the Vigilant";
            pitch = "devout healers and warriors sworn to hunt Daedra, witches, and the undead in Stendarr's name";
        } else {
            hq = "";
            pitch = "capable new members who fit the order's work and code — whisper for details on joining";
        }

        // 2.9.3: 35% of the time advertise a concrete open Job Vacancy from Oculory Jobs with direct job + employer links!
        if (Rand(0.0f, 1.0f) < 0.35f) {
            if (const auto vac = Jobs::PickRecruitVacancy(); vac && vac->is_object()) {
                const auto poster = Util::JStr(*vac, "poster");
                const auto emp = Util::JStr(*vac, "employer");
                const auto title = Util::JStr(*vac, "title");
                const auto town = Util::JStr(*vac, "town", "Skyrim");
                const auto ctype = Util::JStr(*vac, "contractType", "permanent");
                const int pay = vac->value("pay", 50);
                const auto jobUrl = Util::JStr(*vac, "url");
                const auto empUrl = Util::JStr(*vac, "employerUrl");
                if (!poster.empty() && !title.empty()) {
                    json ad = BaseAd("recruit", poster, town, "");
                    ad["faction"] = emp;
                    ad["rank"] = "Hiring";
                    ad["hq"] = town;
                    ad["url"] = jobUrl;
                    ad["empUrl"] = empUrl;
                    ad["pitch"] = std::format("{} ({}, {}g/day) — {}", title, ctype, pay, Util::JStr(*vac, "desc"));
                    ad["fallback"] = std::format("<{}> is hiring: {} ({}, {}g/day, {}). Apply: {} {}", emp, title, ctype, pay, town, jobUrl, empUrl);
                    logger::info("World chat: picked [Recruit] job vacancy ad by {} for {} ({})", poster, emp, title);
                    return ad;
                }
            }
        }
        json ad = BaseAd("recruit", pick.name, hq, "");
        ad["faction"] = pick.faction;
        ad["badge"] = pick.badge;
        ad["rank"] = rank;
        ad["hq"] = hq;
        ad["pitch"] = pitch;
        const std::string groupUrl = "http://skyrim.net/skybook/group/" + pick.badge;
        ad["url"] = groupUrl;
        ad["fallback"] = std::format("<{}> is recruiting! Looking for {}. Apply on SkyBook: {}",
            pick.faction, pitch, groupUrl);
        logger::info("World chat: picked [Recruit] ad by {} for {} ({})", pick.name, pick.faction, groupUrl);
        return ad;
    }

    // 2.8.8: Spell Teaching service & WTB Spell Learning ads in [Trade] (especially active during "learn a spell" quests).
    // Returns true when posted directly with an interactive Learn / Teach card.
    bool PostSpellAd()   // game thread, g_lock NOT held
    {
        if (!Offers::On() || !Flag("wcAdsServices")) return false;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return false;
        bool spellQuestOpen = false;
        for (const auto& q : Contests::Open()) {
            if (Util::JStr(q, "stat") == "spells") spellQuestOpen = true;
        }
        const auto goodSpell = [](const RE::SpellItem* a_sp) -> bool {
            if (!a_sp || a_sp->GetSpellType() != RE::MagicSystem::SpellType::kSpell) return false;
            const char* n = a_sp->GetName();
            if (!n || !*n) return false;
            const auto low = Util::Lower(n);
            if (low.find("test") != std::string::npos || low.find("debug") != std::string::npos || low.find("dummy") != std::string::npos) return false;
            return a_sp->CalculateMagickaCost(nullptr) >= 5.0f;
        };
        const auto spellPrice = [](const RE::SpellItem* a_sp) -> int {
            const float mag = a_sp ? a_sp->CalculateMagickaCost(nullptr) : 25.0f;
            const int raw = static_cast<int>(std::lround(mag * 3.2f));
            return std::clamp(((raw + 2) / 5) * 5, 65, 750);
        };

        // Collect eligible roster snapshots under g_lock
        struct Cand { std::string name, role; RE::FormID base = 0; };
        std::vector<Cand> cands;
        {
            const auto removed = NameSet("wcRemoved");
            std::scoped_lock lock(g_lock);
            for (const auto& m : g_roster) {
                const auto key = Util::Lower(m.name);
                if (m.group == "divine" || g_dead.contains(key) || removed.contains(key) || AwayWhy(m)) continue;
                if (std::find(g_recentAds.begin(), g_recentAds.end(), key) != g_recentAds.end()) continue;
                cands.push_back({ m.name, m.role, m.base });
            }
        }
        if (cands.empty()) return false;
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::shuffle(cands.begin(), cands.end(), rng);

        // 50% WTB spell request (70% when a "learn a spell" quest is open), else WTS Spell Lesson by a mage NPC
        const bool wantMode = Rand(0.0f, 1.0f) < (spellQuestOpen ? 0.65f : 0.45f);
        if (wantMode) {
            std::vector<RE::SpellItem*> pool;
            for (auto* sp : player->GetActorRuntimeData().addedSpells) {
                if (goodSpell(sp)) pool.push_back(sp);
            }
            if (!pool.empty()) {
                for (const auto& c : cands) {
                    const auto ref = WorldChat::ActorRefOf(c.name);
                    auto* actor = ref ? RE::TESForm::LookupByID<RE::Actor>(ref) : nullptr;
                    if (actor && actor->IsDead()) continue;
                    std::shuffle(pool.begin(), pool.end(), rng);
                    RE::SpellItem* pickSp = nullptr;
                    for (auto* sp : pool) {
                        if (!actor || !actor->HasSpell(sp)) { pickSp = sp; break; }
                    }
                    if (!pickSp) continue;
                    const std::string spName = Util::GameText(pickSp->GetName());
                    const int price = spellPrice(pickSp);
                    const auto cardId = Offers::WantSpell(c.name, pickSp->GetFormID(), spName, price);
                    if (!cardId) return false;
                    {
                        std::scoped_lock lock(g_lock);
                        g_recentAds.push_back(Util::Lower(c.name));
                        while (g_recentAds.size() > 8) g_recentAds.pop_front();
                    }
                    const std::string text = spellQuestOpen
                        ? std::format("WTB a spell lesson in {} — paying {} gold! Trying to finish today's spell challenge.", spName, price)
                        : std::format("WTB someone to teach me {} for {} gold. Serious mages only.", spName, price);
                    WorldChat::PostOffer(c.name, text, cardId, {}, 0);
                    logger::info("World chat: {} posts [Trade] WTB spell lesson '{}' ({} g)", c.name, spName, price);
                    return true;
                }
            }
        }

        // Spell Teaching service: find a mage/wizard/priest NPC whose base TESNPC knows castable spells
        for (const auto& c : cands) {
            auto* npc = c.base ? RE::TESForm::LookupByID<RE::TESNPC>(c.base) : nullptr;
            if (!npc || !npc->actorEffects || npc->actorEffects->numSpells == 0) continue;
            std::vector<RE::SpellItem*> teachable;
            for (std::uint32_t i = 0; i < npc->actorEffects->numSpells; ++i) {
                auto* sp = npc->actorEffects->spells[i];
                if (goodSpell(sp)) teachable.push_back(sp);
            }
            if (teachable.empty()) continue;
            // Prefer a spell the player does not yet know so the Learn button is exciting & actionable
            std::shuffle(teachable.begin(), teachable.end(), rng);
            RE::SpellItem* pickSp = teachable.front();
            for (auto* sp : teachable) {
                if (!player->HasSpell(sp)) { pickSp = sp; break; }
            }
            const std::string spName = Util::GameText(pickSp->GetName());
            const int price = spellPrice(pickSp);
            const auto cardId = Offers::SpellLesson(c.name, pickSp->GetFormID(), spName, price);
            if (!cardId) return false;
            {
                std::scoped_lock lock(g_lock);
                g_recentAds.push_back(Util::Lower(c.name));
                while (g_recentAds.size() > 8) g_recentAds.pop_front();
            }
            const std::string text = std::format("Offering private spell instruction in {} for {} gold — step up if you have the magicka.", spName, price);
            WorldChat::PostOffer(c.name, text, cardId, {}, 0);
            logger::info("World chat: {} posts [Trade] spell teaching service '{}' ({} g)", c.name, spName, price);
            return true;
        }
        return false;
    }

    std::optional<json> PickAd()
    {
        if (auto answer = PickAnswer()) return answer;
        std::vector<int> order = { 0, 1, 2, 3, 4, 5 };   // 0 trade, 1 service, 2 real quest, 3 WTB, 4 grounded doable LFM task, 5 faction recruitment (2.8.4)
        thread_local std::mt19937 rng{ std::random_device{}() };
        std::shuffle(order.begin(), order.end(), rng);
        for (const int c : order) {
            auto ad = c == 0 ? PickTrade() : c == 1 ? PickService() : c == 2 ? PickQuest() : c == 3 ? PickWanted() : c == 4 ? PickLfmTask() : PickRecruit();
            if (ad) return ad;
        }
        return std::nullopt;
    }

    // An ad must carry what is offered as it is: the item and its price, or the skill. Otherwise a plain one.
    // For comparing what the model wrote with what was offered: lowercase letters and digits only, so curly and straight
    // apostrophes, dashes, "1,000" and "1000" all match.
    std::string Loose(const std::string& a_text)
    {
        std::string out;
        for (std::size_t i = 0; i < a_text.size(); ++i) {
            const auto c = static_cast<unsigned char>(a_text[i]);
            if (c < 0x80) {
                if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
            } else {
                out += static_cast<char>(c);   // other letters stay as they are; punctuation in UTF-8 is dropped below
            }
        }
        // Drop UTF-8 punctuation that commonly stands in for ASCII: curly quotes, dashes, ellipsis.
        for (const char* p : { "\xE2\x80\x98", "\xE2\x80\x99", "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x93", "\xE2\x80\x94", "\xE2\x80\xA6" }) {
            for (std::size_t i; (i = out.find(p)) != std::string::npos;) out.erase(i, 3);
        }
        return out;
    }

    std::string CheckAd(const json& a_ad, const std::string& a_text)
    {
        const auto lower = Loose(a_text);
        const auto type = a_ad.value("type", std::string{});
        if (type == "service") {
            const auto must = a_ad.value("must", std::string{});
            if (!a_text.empty() && (must.empty() || lower.find(Loose(must)) != std::string::npos)) return a_text;
            return a_ad.value("fallback", std::string{});
        }
        if (type == "quest") return a_text;   // nothing to check it against; an empty answer posts nothing
        if (type == "lfm_task") {
            const auto target = a_ad.value("target", std::string{});
            const auto reward = std::to_string(a_ad.value("reward", 0));
            const bool hasTarget = target.empty() || lower.find(Loose(target)) != std::string::npos ||
                                   (target.find(' ') != std::string::npos && lower.find(Loose(target.substr(0, target.find(' ')))) != std::string::npos);
            if (!a_text.empty() && hasTarget && lower.find(reward) != std::string::npos) return a_text;
            return a_ad.value("fallback", std::string{});
        }
        if (type == "recruit") {
            const auto fac = a_ad.value("faction", std::string{});
            if (!a_text.empty() && (fac.empty() || lower.find(Loose(fac)) != std::string::npos)) return a_text;
            return a_ad.value("fallback", std::string{});
        }
        if (a_ad.value("type", std::string{}) == "sell") {
            const auto item = a_ad.value("item", std::string{});
            const auto price = std::to_string(a_ad.value("price", 0));
            if (!a_text.empty() && lower.find(Loose(item)) != std::string::npos && lower.find(price) != std::string::npos) return a_text;
            const auto place = a_ad.value("place", std::string{}), area = a_ad.value("area", std::string{});
            return "WTS " + item + " for " + price + " gold!" + (place.empty() ? std::string{} : " Come see me at " + place + (area.empty() ? "" : ", " + area) + ".");
        }
        const auto skill = a_ad.value("skill", std::string{});
        if (!a_text.empty() && lower.find(Loose(skill)) != std::string::npos) return a_text;
        const auto where = a_ad.value("where", std::string{});
        return a_ad.value("tier", std::string{}) + " level " + skill + " training for reasonable fees" + (where.empty() ? std::string{} : " in " + where) + "!";
    }

    // Game thread, once a second.
    // 2.1.4 (Who knows whom), game thread, every few seconds: the followers travel together; the game's tie of pairs due a
    // look; every five minutes, SkyrimNet's memory of who of the followers and those near the player have been in the
    // same events (on a worker: SkyrimNet's call may take a while).
    void KeepFamiliarity(Clock::time_point a_now)
    {
        static Clock::time_point s_nextShared{};
        std::vector<std::string> together;
        std::map<std::uint32_t, std::string> byFid;
        {
            std::scoped_lock lock(g_lock);
            for (const auto& f : g_followers) {
                if (f.group == "follower") together.push_back(f.name);
                if (f.ref) byFid[f.ref] = f.name;
            }
            for (const auto& [n, ref] : g_nearbyRefs) {
                if (ref) byFid[ref] = n;
            }
        }
        if (together.size() >= 2) Familiarity::NoteTogether(together);
        Familiarity::Tick();
        if (a_now < s_nextShared || byFid.size() < 2 || !PublicGetEventPairCounts) return;
        s_nextShared = a_now + 300s;
        std::string csv;
        for (const auto& [fid, n] : byFid) csv += (csv.empty() ? "" : ",") + std::to_string(fid);
        Util::Spawn("Who knows whom: SkyrimNet's shared events", [csv, byFid]() {
            const auto res = json::parse(PublicGetEventPairCounts(csv.c_str(), 1));
            if (!res.is_array()) return;
            for (const auto& r : res) {
                const auto a = byFid.find(r.value("formId1", 0u)), b = byFid.find(r.value("formId2", 0u));
                if (a != byFid.end() && b != byFid.end()) Familiarity::NoteShared(a->second, b->second, r.value("sharedEvents", 0));
            }
        });
    }

    void Tick()
    {
        Neural::Tick();   // 2.1.1: NR's quiet moments (the game paused or loading), before anything returns early
        if (!g_worldReady.load()) return;
        const auto now = Clock::now();
        // 2.0.3: the main menu and loading screens count too. 2.0.4: a SKSE Menu Framework window, the journal (MCM)
        // and the pause menu hold everything (halted); the game paused by Oculory's own box only holds new topics and
        // reactions, so answers to you keep coming while you type.
        const bool halted = Util::GameHalted();
        auto* ui = RE::UI::GetSingleton();
        g_paused = halted || (ui && ui->GameIsPaused());
        Clock::duration step{};
        {
            std::scoped_lock lock(g_lock);
            step = g_lastTick == Clock::time_point{} ? Clock::duration::zero() : now - g_lastTick;
            g_lastTick = now;
        }
        if (step < Clock::duration::zero() || step > 5s) step = Clock::duration::zero();

        std::deque<json> events;
        {
            std::scoped_lock lock(g_lock);
            events.swap(g_snEvents);
        }
        for (const auto& ev : events) HandleSnEvent(ev);

        if (halted) {   // 2.0.4: everything waiting moves on with the time spent in the menu; nothing is sent or posted
            static bool s_said = false;
            if (!s_said) {
                s_said = true;
                logger::info("World chat: on hold while a menu is open (SKSE menu, MCM, the pause menu); it carries on when it closes");
            }
            std::scoped_lock lock(g_lock);
            for (auto& p : g_posting) p.at += step;
            for (auto& r : g_reactQueue) r.due += step;
            for (auto& q : g_selfiePosts) q.at += step;
            for (auto& w : g_whisperQueue) w.at += step;
            if (now >= g_nextReactions) g_nextReactions = now + 5s;
            Party::Hold(step);
            Friends::Hold(step);
            return;
        }

        static std::unordered_set<std::string> s_pictureWanted;   // who of the channel may have pictures taken
        if (now - g_lastFollowers > 5s) {
            g_lastFollowers = now;
            RefreshPlayerHold();
            if (!g_vendorRefsBuilt) FindVendorRefs();
            RefreshFollowers();
            { Util::Took t("The channel's people"); RebuildRoster(); }
            if (Flag("wcFamiliarity")) { Util::Took t("Who knows whom"); KeepFamiliarity(now); }   // 2.1.4
            std::scoped_lock lock(g_lock);
            s_pictureWanted.clear();
            for (const auto& m : g_roster) {
                const auto key = Util::Lower(m.name);
                if (m.group != "divine" && !g_dead.contains(key)) s_pictureWanted.insert(key);
            }
            std::scoped_lock wanted(g_wantedLock);
            g_wanted = s_pictureWanted;
        }
        if (On()) { Util::Took t("Pictures"); Pictures::Tick(s_pictureWanted); }
        if (On()) { Util::Took t("Eye pictures"); Eyes::Tick(s_pictureWanted); }
        if (On()) { Util::Took t("Selfies"); Selfies::Tick(s_pictureWanted); }
        if (On()) Scenes::Tick();   // 2.0.9: selfies in OStim scenes (wcSceneShots, NSFW)
        if (On()) { Util::Took t("Sandbox"); Sandbox::Tick(s_pictureWanted); }   // 2.0.9: Oculory Sandbox
        else Sandbox::Revert();
        if (On()) { Util::Took t("ShowPhone"); ShowPhone::Tick(s_pictureWanted); }   // 2.8.5: autonomous phone showing
        Undress::Tick();   // whatever is off goes back on in time, World chat on or off
        PhotoMode::Tick();
        SnLink::Tick();   // 2.1.4
        Share::Tick();    // 2.8.0: files dropped on the window
        Notices::Push();        // 2.1.6: the red numbers, when they changed
        UIState::AskPump();     // 2.1.6: a pop-up waiting for a quiet moment
        if (On() && g_worldReady.load()) {   // 2.0.0
            WorldChat::KeepSessions(now);   // 2.1.4: play sessions in step with SkyrimNet's history
            { Util::Took t("Parties"); Party::Tick(); }
            { Util::Took t("Friends"); Friends::Tick(); }   // 2.1.4: SkyBook friends
            Walls::Tick();     // 2.5.0
            { Util::Took t("What people decide"); Minds::Tick(); }   // 2.7.0 (it buys in the Flare shop as well)
            { Util::Took t("The economy"); Economy::Tick(); }   // 2.3.0
            { Util::Took t("The ledger"); Ledger::Tick(); }
            { Util::Took t("Deals"); Deals::Tick(); Offers::Tick(); Factions::Tick(); Meetings::Tick(); Jobs::Tick(); Store::Tick(); Shop::TickMarket(); Music::Tick(); }
            { Util::Took t("Quests and challenges"); Contests::Tick(); }   // 2.5.0
            Hall::Tick();
            { Util::Took t("Whereabouts"); if (Whereabouts::Tick()) PushPageNow(); }
            Curses::Tick();   // 2.4.0
            Moderators::Tick(Available() && Flag("wcDivineComments") && Flag("wcDivines") && g_nextDivine != Clock::time_point::max());
            CursedPosts();
            if (Moderators::Waiting()) {   // a case does not wait a quarter of an hour
                std::scoped_lock lock(g_lock);
                if (g_nextDivine != Clock::time_point::max()) g_nextDivine = std::min(g_nextDivine, Clock::now() + 15s);
            }
            if (Deals::Waiting()) {   // those who settle something do not wait for the next whisper's turn
                std::scoped_lock lock(g_lock);
                if (g_nextNpcWhisper != Clock::time_point::max()) g_nextNpcWhisper = std::min(g_nextNpcWhisper, Clock::now() + 3s);
            }
            { Util::Took t("The avatar scanner"); Studio::Tick(); }
            { Util::Took t("The dragons' portraits"); Dragons::Tick(); }   // 2.7.2
        }
        if (On() && g_worldReady.load()) {
            FlushKills();
            FlushReactions();
            bool react = false;
            {
                std::scoped_lock lock(g_lock);
                const float minutes = Num("wcReactMinutes");
                if (!Flag("wcReactions") || minutes <= 0.0f) g_nextReactions = Clock::time_point::max();
                else if (g_nextReactions == Clock::time_point::max()) ScheduleReactions(Rand(60.0f, 120.0f));
                else if (g_paused.load()) {   // 2.0.3: reactions wait while the game is paused (they sent requests from the pause menu)
                    if (now >= g_nextReactions) g_nextReactions = now + 5s;
                } else if (Slate::Auto()) {   // 2.1.6: when the talk has settled over something new, not every so many minutes
                    int fresh = 0;
                    std::int64_t last = 0, first = 0;
                    for (auto it = g_log.rbegin(); it != g_log.rend() && fresh < 10; ++it) {
                        if (it->id && it->id <= g_reactedUpTo) break;
                        if (!it->id || !it->with.empty() || it->type == "system" || it->type == "hardcore") continue;
                        ++fresh;
                        last = std::max(last, it->ms), first = it->ms;
                    }
                    // 2.7.0: a stretch of talk goes on for minutes, and nobody's post waits for its end: three of them, or one
                    // that has stood there for as long as the answers used to take, are enough
                    const bool talk = std::any_of(g_posting.begin(), g_posting.end(), [](const Pending& p) { return p.line.key != 0; });
                    const bool settled = (WallMs() - last > 12000 && std::none_of(g_posting.begin(), g_posting.end(), [](const Pending& p) { return !p.initial && !p.line.key && !p.line.who.empty(); }) &&
                                             (!talk || fresh >= 3 || WallMs() - first > 40000)) || (talk && WallMs() - first > 60000);
                    const bool asked = now >= g_nextReactions;   // a post is taking off, or you wrote one (ScheduleReactions)
                    if (!g_reacting.load() && ((fresh > 0 && settled) || fresh >= 8 || asked)) {
                        react = true;
                        g_nextReactions = now + 24h;   // until something asks
                    }
                } else if (now >= g_nextReactions && !g_reacting.load()) {
                    react = true;
                    g_nextReactions = now + std::chrono::duration_cast<Clock::duration>(Seconds(minutes * 60.0f * Rand(0.8f, 1.2f)));
                }
            }
            if (react && Available()) StartReactions();
        }
        static Clock::time_point s_badgesAt{}, s_flareNoticeAt{}, s_youAt{};
        if (now >= s_youAt && g_worldReady.load()) {   // the player's panel: sent again when anything on it changed
            s_youAt = now + 3s;
            static std::string s_lastYou;
            std::string you;
            {
                std::scoped_lock lock(g_lock);
                you = Util::Dump(YouState());
            }
            if (you != s_lastYou) {
                s_lastYou = you;
                if (auto* host = Hosts::Get()) host->Call("cbYou", you);
            }
        }
        if (now >= s_badgesAt) {   // the player's own factions, as they join them
            s_badgesAt = now + 30s;
            Flare::SaveColorsIfDue(false);
            auto badges = Flare::PlayerBadges();
            bool changed = false;
            {
                std::scoped_lock lock(g_lock);
                changed = badges != g_playerBadges;
                g_playerBadges = std::move(badges);
            }
            if (changed) WorldChat::PushPage();
        }
        if (Flag("wcFlare") && Flag("wcFlareNotices") && now >= s_flareNoticeAt && g_worldReady.load()) {
            if (const auto up = Flare::TakeTierUp()) {   // as Discord says someone boosted: the Network says whose voice flares now
                s_flareNoticeAt = now + 90s;
                const auto who = up->first.empty() ? Util::PlayerName() : up->first;
                Post(Line{ "", who + "'s resonator now burns " + Flare::TierName(up->second) + " (flare " + std::to_string(up->second) + ").",
                    false, "", "", "system" });
                WorldChat::PushPage();
            }
        }

        // Due lines. While the game is paused a new topic's lines wait (they would all come at once after).
        std::vector<Pending> due;
        {
            std::scoped_lock lock(g_lock);
            if (g_paused.load() && step > Clock::duration::zero()) {
                for (auto& p : g_posting) {
                    if (p.initial) p.at += step;
                }
                std::stable_sort(g_posting.begin(), g_posting.end(), [](const Pending& a, const Pending& b) { return a.at < b.at; });
            }
            while (!g_posting.empty() && g_posting.front().at <= now) {
                due.push_back(std::move(g_posting.front()));
                g_posting.pop_front();
            }
        }
        // 2.0.3 (Device time, wcPostsWait): a writer the player can see, not already typing it, takes the device out now
        // and the post appears when they finish; the rest of that turn's lines wait as long, so the talk keeps its order.
        const bool physical = Slate::Physical();
        for (auto it = due.begin(); it != due.end();) {
            if (it->instant) {   // 2.8.7: direct reply to player whisper / quote / @<name> posts immediately without typing hold
                it->waited = true;
                if (!it->line.who.empty()) Sandbox::Touch(it->line.who);
                ++it;
                continue;
            }
            // 2.1.6 (wcPhysical): a writer whose 3D is loaded types every line, whispers too, with the device in hand. It
            // waits until they have it out, starts again when they had to put it away over it, and is never written when
            // that takes longer than three minutes.
            std::optional<Clock::time_point> until;
            bool typing = false;
            if (physical && !it->line.who.empty() && it->line.type != "system" && !it->line.player) {
                if (it->typed) {
                    if (Sandbox::HasOut(it->line.who)) {
                        ++it;
                        continue;
                    }
                    it->typed = false;
                    logger::debug("World chat: {} put the device away before the post was sent; they start again", it->line.who);
                }
                const auto use = Sandbox::Reach(it->line.who);
                if (use == Sandbox::Use::Far) {
                    ++it;
                    continue;
                }
                if (use == Sandbox::Use::Ready) {
                    until = Slate::BeginPost(it->line.who, it->line.text, it->line.pic.empty() ? 0 : 1 + static_cast<int>(it->line.more.size()), {},
                        it->line.with.empty() ? "World" : "Whisper", it->line.pic);
                    typing = until && *until > now;
                }
                if (!typing) {
                    if (it->held == Clock::time_point{} || g_paused.load()) it->held = now;
                    if (now - it->held > 3min) {
                        logger::info("World chat: {} never got to write a post (the device was not in their hand for three minutes)", it->line.who);
                        Activity::Note(it->line.who, "never got to write in World chat: something kept the device away for three minutes");
                        AfterPosted(*it, now);
                        it = due.erase(it);
                        continue;
                    }
                    until = now + 1500ms;
                }
            } else if (it->waited || it->line.who.empty() || it->line.type == "system" || !it->line.with.empty() || Slate::Typing(it->line.who)) {
                ++it;
                continue;
            }
            const auto at = until ? until : Slate::BeginPost(it->line.who, it->line.text, it->line.pic.empty() ? 0 : 1 + static_cast<int>(it->line.more.size()), {}, "World", it->line.pic);
            it->waited = true;
            if (!at || *at <= now) {
                ++it;
                continue;
            }
            it->typed = typing;
            const auto shift = *at - it->at;
            const auto from = it->at;
            const std::size_t index = static_cast<std::size_t>(it - due.begin());
            if (!until || typing) logger::debug("World chat: {}'s post waits {:.1f} s for them to type it", it->line.who, std::chrono::duration<float>(*at - now).count());
            Pending p = std::move(*it);
            due.erase(it);
            p.at = *at;
            std::scoped_lock lock(g_lock);
            for (auto& q : g_posting) {
                if (q.kind == p.kind) q.at += shift;
            }
            // later lines of the same turn due this second wait as long (and are not held again for their own writer)
            std::vector<Pending> keep;
            for (std::size_t i = 0; i < due.size(); ++i) {
                auto& q = due[i];
                if (i >= index && q.kind == p.kind && q.at >= from) {
                    q.at += shift;
                    q.waited = true;
                    g_posting.push_back(std::move(q));
                } else {
                    keep.push_back(std::move(q));
                }
            }
            due = std::move(keep);
            g_posting.push_back(std::move(p));
            std::stable_sort(g_posting.begin(), g_posting.end(), [](const Pending& a, const Pending& b) { return a.at < b.at; });
            it = due.begin() + static_cast<std::ptrdiff_t>(std::min(index, due.size()));
        }
        for (auto& p : due) {
            if (p.line.keyRe) {   // 2.7.0: it answers a message of the same talk, which has its number now
                std::scoped_lock lock(g_lock);
                const auto it = g_threadIds.find(p.line.keyRe);
                if (it == g_threadIds.end()) {
                    logger::debug("World chat: {}'s message answered one that was never posted: left out", p.line.who);
                    continue;
                }
                p.line.re = it->second;
                FillComment(p.line);
            }
            // 2.6.0: whoever sells or asks for something in their own words gets the card for it as well. Not a reply (that is
            // talk about somebody else's ware), not the gods.
            if (auto& l = p.line; l.type == "trade" && !l.deal && !l.player && !l.who.empty() && l.with.empty() && !l.re && l.group != "divine" && l.pic.empty() && Offers::On()) l.deal = Offers::FromText(l.who, l.text);
            // 2.8.4: attach real Want/Deliver card for grounded [LFM] item_fetch tasks
            if (auto& l = p.line; l.tag.starts_with("lfm:") && !l.deal && !l.who.empty() && Offers::On()) {
                const auto lid = static_cast<std::uint32_t>(std::strtoul(l.tag.c_str() + 4, nullptr, 10));
                RE::FormID form = 0;
                int qty = 0, each = 0;
                {
                    std::scoped_lock lock(g_lock);
                    for (const auto& t : g_lfmTasks) {
                        if (t.id == lid && t.kind == "item_fetch" && t.form && !t.done) {
                            form = t.form, qty = t.count, each = std::max(1, t.reward / std::max(1, t.count));
                            break;
                        }
                    }
                }
                if (form && qty > 0) {
                    if (const auto card = Offers::WantItem(l.who, form, qty, each)) {
                        l.deal = card;
                        std::scoped_lock lock(g_lock);
                        for (auto& t : g_lfmTasks) if (t.id == lid) { t.dealCard = card; break; }
                    }
                }
            }
            Post(p.line);
            if (!p.line.who.empty() && p.line.type != "system") Slate::Posted(p.line.who, p.line.text);
            MaybeTalkAbout(p.line);
            AfterPosted(p, now);
            if (p.kind == "asked" && !p.line.with.empty()) RememberNpcWhisper({ p.line });
        }
        if (g_knowledgeRecheck && *g_knowledgeRecheck <= now) {   // SkyrimNet may restore saved entries after the first look
            g_knowledgeRecheck.reset();
            EnsureKnowledge();
        }

        FlushBurst(false);

        // SkyrimNet scans a hold's quest leads in the background on first ask: keep the player's hold scanned.
        if (On() && PublicGetQuestLeads && ((Flag("wcAds") && Flag("wcAdsQuests")) || Flag("wcQuestGivers")) &&
            now - g_lastLeadsPoll > 120s) {
            g_lastLeadsPoll = now;
            RefreshQuestGivers();
        }

        if (!On() || !Available() || g_busy.load()) return;
        // A turn sent within a few seconds of the last answer can get that answer back word for word (seen up to 3 s
        // after): yours wait 5 s after the last answer, the automatic ones 10 s, and those also wait for answers still
        // being posted. Yours (a whisper, a message) go ahead of those.
        bool topicPending = false, answersPending = false, talkPending = false, rested = false, restedYou = false, restedDirect = false, hasDirect = false;
        {
            std::scoped_lock lock(g_lock);
            answersPending = std::any_of(g_posting.begin(), g_posting.end(), [](const Pending& p) { return !p.initial && !p.line.key; });
            // 2.7.0: a talk's messages come over minutes: they hold up the next talk, and nothing else
            talkPending = std::any_of(g_posting.begin(), g_posting.end(), [](const Pending& p) { return p.line.key != 0; });
            topicPending = talkPending || std::any_of(g_posting.begin(), g_posting.end(), [](const Pending& p) { return p.kind == "ambient"; });
            rested = now - g_lastAnswerAt >= 10s;
            restedYou = now - g_lastAnswerAt >= 5s;
            restedDirect = now - g_lastAnswerAt >= 500ms;
            hasDirect = std::any_of(g_whisperQueue.begin(), g_whisperQueue.end(), [&](const PendingWhisper& w) { return w.at <= now; }) ||
                        (g_playerTurnAt && *g_playerTurnAt <= now && g_playerDirect);
        }
        if (!restedYou && !(hasDirect && restedDirect)) return;

        std::string kind, text, to, notice;
        bool directTurn = false;
        {
            std::scoped_lock lock(g_lock);
            auto due = std::find_if(g_whisperQueue.begin(), g_whisperQueue.end(), [&](const PendingWhisper& w) { return w.at <= now; });
            // 2.1.4: someone asleep or out of it answers when they can (WoW's "is away"); after an hour, never
            const char* awayWhy = due != g_whisperQueue.end() ? AwayWhy(due->to) : nullptr;
            if (awayWhy) {
                if (due->since == Clock::time_point{}) due->since = now;
                if (now - due->since > 60min) {
                    notice = due->to + " never answered.";
                    g_whisperQueue.erase(due);
                } else {
                    if (!due->noted) {
                        due->noted = true;
                        notice = due->to + " is " + awayWhy + ". They'll answer when they can.";
                    }
                    due->at = now + 20s;
                }
                due = g_whisperQueue.end();
            }
            if (due != g_whisperQueue.end()) {
                kind = "whisper";
                text = due->text;
                to = due->to;
                directTurn = true;
                g_whisperQueue.erase(due);
            } else if (g_playerTurnAt && *g_playerTurnAt <= now && (restedYou || g_playerDirect)) {
                kind = "player";
                text = g_playerText;
                directTurn = g_playerDirect;
                g_playerText.clear();
                g_playerDirect = false;
                g_playerTurnAt.reset();
                g_followupAt.reset();
                CutTalk(0.0f);   // 2.7.0: a talk that was still being written when you wrote
                g_followups = 0;
            } else if (!g_paused.load() && rested && !answersPending && !g_playerTurnAt) {
                // 2.0.5: not while your message waits for its own turn (2 s): a followup sent in that gap saw your @Name
                // and answered it, then your turn answered it again (Valerica, twice).
                const auto cooldown = Seconds(std::max(0.5f, Num("wcEventCooldown")) * 60.0f);
                if (!g_newEvents.empty() && Flag("wcReactToEvents") && now - g_lastEventTurn >= cooldown && (!talkPending || CutTalk(45.0f))) {
                    kind = "event";
                    for (const auto& e : g_newEvents) text += (text.empty() ? "" : " ") + e;
                    g_newEvents.clear();
                    g_lastEventTurn = now;
                } else if (!g_askedAnswers.empty() && g_askedAnswers.front().at <= now) {
                    kind = "askedanswer";
                } else if (!g_selfiePosts.empty() && g_selfiePosts.front().at <= now) {
                    kind = "selfies";
                } else if (!g_snEventPosts.empty() && g_snEventPosts.front().at <= now) {
                    kind = "snevent";
                } else if (g_followupAt && *g_followupAt <= now && !talkPending) {
                    kind = "followup";
                    g_followupAt.reset();
                } else if (now >= g_nextEntry) {   // 2.5.0: somebody sends something in for a contest, when one is due
                    kind = "entry";
                    g_nextEntry = now + 12s;
                } else if (now >= g_nextAd) {
                    kind = "ad";
                    g_followups = 0;
                    ScheduleAd();
                } else if (now >= g_nextNews) {
                    kind = "news";
                    g_followups = 0;
                    ScheduleNews();
                } else if (now >= g_nextDivine) {
                    kind = "divine";
                    g_followups = 0;
                    ScheduleDivine();
                } else if (now >= g_nextNpcWhisper) {
                    kind = "npcwhisper";
                    ScheduleNpcWhisper();
                } else if ((now >= g_nextAmbient || (!g_riders.empty() && now - g_riders.front().since > 150s)) && !topicPending) {   // 2.7.0: what waits to ride along brings the next talk on
                    kind = "ambient";
                    g_followups = 0;
                }
            }
        }
        if (!notice.empty()) Chat::System(notice);
        if (kind.empty()) return;
        const bool rides = [&] { std::scoped_lock lock(g_lock); return Merge() != 0 && g_nextAmbient != Clock::time_point::max(); }();   // (no talks of their own: nothing to ride with)
        if (kind == "ambient") {
            std::scoped_lock lock(g_lock);
            ScheduleAmbient();
        }
        if (kind == "entry") {
            const auto e = Contests::NextEntry(WorldChat::CanWrite());
            if (!e) return;
            StartTurn(kind, "", Util::JStr(*e, "who"), *e);
            return;
        }
        if (kind == "ad") {
            // 2.8.8: Spell-teaching service & WTB spell-learning cards in [Trade] (boosted when a "learn a spell" quest is active)
            bool spellQuest = false;
            for (const auto& q : Contests::Open()) {
                if (Util::JStr(q, "stat") == "spells") spellQuest = true;
            }
            if (Rand(0.0f, 1.0f) < (spellQuest ? 0.34f : 0.14f) && PostSpellAd()) return;
            const auto ad = PickAd();
            if (!ad) {
                logger::debug("World chat: no merchant or trainer to advertise right now");
                return;
            }
            {   // 2.1.4: not from someone asleep or out of it
                std::scoped_lock lock(g_lock);
                if (const char* why = AwayWhy(ad->value("name", std::string{}))) {
                    logger::debug("World chat: {}'s ad waits ({})", ad->value("name", std::string{}), why);
                    return;
                }
            }
            // 2.3.0: a ware for sale, or the answer to a request, with its offer card: no model needed for it
            const auto adKind = Util::JStr(*ad, "type");
            const bool ware = !Util::JStr(*ad, "item").empty() && (adKind == "sell" || adKind == "answer");
            if (ware && Offers::On() && !Flag("dcWords") && Offers::Post(ad->value("name", std::string{}), *ad, adKind == "answer" ? Util::JStr(*ad, "asker") : std::string{}, false, ad->value("re", 0u))) return;
            // 2.7.0: it rides along with the next talk, unless it answers you: you are waiting for that
            if (rides && Util::Lower(Util::JStr(*ad, "asker")) != Util::Lower(Util::PlayerName())) return Ride(kind, ad->value("name", std::string{}), *ad);
            StartTurn(kind, "", ad->value("name", std::string{}), *ad);
            return;
        }
        if (kind == "news" && rides) return Ride(kind, {}, json::object());
        if (kind == "divine") {
            const auto pick = PickDivine();
            if (!pick) {
                logger::debug("World chat: no Prince or Divine in the channel to speak");
                return;
            }
            if (rides && !Util::JBool(*pick, "reprimand")) return Ride(kind, pick->value("god", std::string{}), *pick);   // (a case for those on duty does not wait)
            StartTurn(kind, "", pick->value("god", std::string{}), *pick);
            return;
        }
        if (kind == "selfies") {   // a selfie session's post: the writer picks some of their new selfies (1.15.0)
            SelfieQueued q;
            {
                std::scoped_lock lock(g_lock);
                if (g_selfiePosts.empty()) return;
                q = std::move(g_selfiePosts.front());
                g_selfiePosts.pop_front();
            }
            json pics = json::array();
            const bool light = [] { std::scoped_lock lock(g_lock); return LightOk(); }();
            for (const auto& [file, description] : q.pictures) {
                pics.push_back({ { "id", "shot" + std::to_string(pics.size() + 1) }, { "file", file }, { "description", WhatItShows(description, light) },
                    { "photo", file.starts_with("photo_") || file.starts_with("nsfw/photo_") } });   // 1.17.0: a photo they took, not a selfie
            }
            if (pics.empty() || !Flag("wcPictures")) return;
            const int most = std::clamp(static_cast<int>(Num("wcPostPicsMax")), 1, std::min(6, static_cast<int>(pics.size())));
            const int least = std::clamp(static_cast<int>(Num("wcPostPicsMin")), 1, most);
            logger::debug("World chat: {} picks {} to {} of their {} new selfie(s) for a post", q.who, least, most, pics.size());
            // 2.0.4: the moment, for a caption that fits it (captions spoke of twilight at 3 AM indoors): the time of day
            // with the hour, and whether it is indoors (selfie sessions happen near the player)
            std::string when, where;
            if (auto* cal = RE::Calendar::GetSingleton()) {
                const int h = static_cast<int>(cal->GetHour()) % 24;
                when = std::format("{} ({} {})", Eyes::When(), h % 12 == 0 ? 12 : h % 12, h < 12 ? "AM" : "PM");
            }
            if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
                const auto* cell = pc->GetParentCell();
                const auto place = Eyes::Place(pc);
                where = std::string(cell && cell->IsInteriorCell() ? "indoors" : "outdoors") + (place.empty() ? std::string{} : ", " + place);
            }
            const bool travels = [&] { std::scoped_lock lock(g_lock); return std::any_of(g_followers.begin(), g_followers.end(), [&](const auto& f) { return Util::Lower(f.name) == Util::Lower(q.who); }); }();
            const bool isShort = pics.size() == 1 && Util::JStr(pics[0], "file").starts_with("short_");
            std::string shortUrl;
            if (isShort) {
                const auto f = Util::JStr(pics[0], "file");
                if (f.size() > 10 && f.ends_with(".jpg")) shortUrl = "http://skyrim.net/skytube/" + f.substr(6, f.size() - 10);
            }
            StartTurn("selfies", "", q.who, json{ { "who", q.who }, { "pictures", pics }, { "min", least }, { "max", most }, { "taken_in", q.takenIn }, { "travels", travels },
                { "when", when }, { "where", where }, { "is_short", isShort }, { "short_url", shortUrl } });
            return;
        }
        if (kind == "snevent") {   // 2.8.4: an NPC triggered by a SkyrimNet event posts about what they are doing
            SnEventPost ev;
            {
                std::scoped_lock lock(g_lock);
                if (g_snEventPosts.empty()) return;
                ev = std::move(g_snEventPosts.front());
                g_snEventPosts.pop_front();
            }
            StartTurn("event", ev.summary, ev.who);
            return;
        }
        if (kind == "askedanswer") {   // the one whispered at someone's asking answers
            AskedAnswer a;
            {
                std::scoped_lock lock(g_lock);
                if (g_askedAnswers.empty()) return;
                a = g_askedAnswers.front();
                g_askedAnswers.pop_front();
                if (AwayWhy(a.from)) {   // 2.1.4: asleep or out of it: they answer later
                    g_askedAnswers.push_back(a);
                    return;
                }
            }
            StartTurn("npcwhisper", "", a.from, json{ { "from", a.from }, { "target", a.to }, { "between", true }, { "answer", true }, { "why", "" } });
            return;
        }
        if (kind == "npcwhisper") {
            const auto pick = PickNpcWhisper();
            if (!pick) {
                logger::debug("World chat: nobody to whisper right now");
                return;
            }
            if (Friends::BlockedBetween(pick->value("from", std::string{}), pick->value("target", std::string{}))) return;   // 2.6.3
            {   // 2.1.4: nobody asleep or out of it whispers
                std::scoped_lock lock(g_lock);
                if (const char* why = AwayWhy(pick->value("from", std::string{}))) {
                    logger::debug("World chat: {} would whisper but is {}", pick->value("from", std::string{}), why);
                    return;
                }
            }
            logger::debug("World chat: {} whispers to {}{}", pick->value("from", std::string{}), pick->value("target", std::string{}),
                pick->value("why", std::string{}).empty() ? std::string{} : " (" + pick->value("why", std::string{}) + ")");
            // 2.3.0: something for sale to whoever asked for it: a card in a whisper, no model needed
            if (!Util::JStr(*pick, "item").empty() && Offers::On() && Offers::Post(Util::JStr(*pick, "from"), *pick, Util::JStr(*pick, "target"), true)) return;
            StartTurn(kind, "", pick->value("from", std::string{}), *pick);
            return;
        }
        StartTurn(kind, text, to, json::object(), directTurn);
    }

    // The page's view of World chat: on or off, who is in it (for the name menu, /who and Tab completion), who is
    // ignored and who has died.
    // 2.6.1: made on a thread of its own, at most every 400 ms however many ask, and only what changed since the last one is
    // sent (cbWorld's "after" and "some"): the whole channel with everybody's looks was made on the game's thread and sent
    // whole to three pages each time somebody walked somewhere.
    std::mutex g_pushMx;                                // held while one is made
    std::atomic<bool> g_pushWanted{ false }, g_pushAll{ true };
    std::atomic<std::int64_t> g_pushedAt{ 0 };
    int g_pushRev = 0;                                  // g_pushMx
    std::unordered_map<std::string, std::string> g_pushedPeople, g_pushedRest;   // g_pushMx: as last sent
    void MakePush();
    void PushPageNow(bool a_all)
    {
        if (a_all) g_pushAll = true;
        if (g_pushWanted.exchange(true)) return;
        Util::Spawn("World chat: the pages' list", []() {
            const auto wait = g_pushedAt.load() + 400 - WallMs();
            if (wait > 0 && wait <= 400) std::this_thread::sleep_for(std::chrono::milliseconds(wait));
            std::scoped_lock lock(g_pushMx);
            g_pushWanted = false;   // whatever changes from here on asks again
            Util::Safely("World chat: the pages' list", [] { MakePush(); });
            g_pushedAt = WallMs();
        });
    }
    void MakePush()   // g_pushMx held; g_lock only for a moment at a time (the game's thread wants it too)
    {
        json roster = json::array(), dead = json::array();
        {
            std::vector<Member> members;
            std::deque<Trader> traders;
            {
                std::scoped_lock lock(g_lock);
                members = g_roster;
                traders.assign(g_traders.begin(), g_traders.end());
                for (const auto& d : g_dead) dead.push_back(d);
            }
            std::set<std::string> seen;
            const bool titles = Flag("wcTitles"), flare = Flag("wcFlare"), places = Whereabouts::On();
            const auto day = GameDay();
            for (const auto& m : members) {
                json r = { { "name", m.name }, { "role", m.role }, { "group", m.group }, { "color", Flare::ColorOf(m.name) } };
                if (titles && m.group != "divine") {
                    if (const auto title = TitleFor(m.name, m.role); !title.empty()) r["title"] = title;
                }
                int tier = 0;
                {
                    std::scoped_lock lock(g_lock);
                    if (const auto b = BadgeFor(m); !b.empty()) r["badge"] = b;
                    if (flare) tier = TierOfMember(m);
                }
                if (flare) {
                    Flare::Know(m.name, tier);
                    if (tier) {
                        r["flare"] = tier;
                        r["fx"] = Flare::FxOf(m.name) % static_cast<int>(std::max<std::size_t>(1, Flare::FxNames(tier).size()));
                    }
                    if (m.group != "divine") {   // for the card on their name
                        r["renown"] = Flare::Renown(m.name);
                        const auto got = Flare::ReceivedOf(m.name, day);
                        if (got.value("likes", 0) || got.value("dislikes", 0) || got.value("hype", 0)) r["received"] = got;
                    }
                }
                if (const auto av = Pictures::AvatarOf(m.name, m.role); !av.empty()) r["avatar"] = av;
                if (const auto tag = Party::PublicTagOf(m.name); !tag.empty()) r["party"] = tag;   // 2.0.0
                if (const auto rank = Party::RankOf(m.name); !rank.empty()) r["rank"] = rank;
                if (auto cos = Shop::Cos(m.name); !cos.is_null()) r["cos"] = std::move(cos);   // what they wear from Flare
                if (const auto mind = Minds::PageOf(m.name); mind.is_object() && !Util::JStr(mind, "status").empty()) r["status"] = Util::JStr(mind, "status");   // 2.7.0: on the card of their name
                if (places && m.group != "divine") r["at"] = Whereabouts::For(m.name);   // 2.3.0
                if (auto c = Curses::Mark(m.name); c.is_object()) r["curse"] = std::move(c);   // 2.4.0
                roster.push_back(std::move(r));
                seen.insert(Util::Lower(m.name));
            }
            for (const auto& t : traders) {
                if (seen.insert(Util::Lower(t.name)).second)
                    roster.push_back({ { "name", t.name }, { "role", t.role }, { "group", "trader" }, { "color", Flare::ColorOf(t.name) } });
            }
        }
        auto ignored = Config::Get("wcRemoved");
        if (!ignored.is_array()) ignored = json::array();
        if (auto* host = Hosts::Get()) {
            json you;
            std::vector<json> reacts;
            {
                std::scoped_lock lock(g_lock);
                you = YouState();
                for (const auto& l : g_log) {
                    if (l.id && (l.likes || l.dislikes || !l.boostedBy.empty())) reacts.push_back(ReactState(l));
                }
            }
            json whole{ { "enabled", On() }, { "trade", WorldChat::TradeState() }, { "deals", WorldChat::DealWindow() }, { "history", Config::HistoryLines() }, { "roster", roster }, { "ignored", ignored }, { "dead", dead },
                                                    { "mods", Moderators::On() }, { "npcWhispers", Flag("wcNpcWhispersBetween") }, { "shows", WorldChat::Shows() }, { "badges", Flare::BadgeCatalog() },
                                                    { "showBadges", Flag("wcBadges") }, { "you", you }, { "boosts", BoostCatalog() }, { "meetings", Meetings::Page() },
                                                    { "reactions", Flag("wcFlare") && Flag("wcReactions") },
                                                    { "panel", { { "show", Flag("wcPanel") }, { "side", Config::Get("wcPanelSide").is_string() ? Config::Get("wcPanelSide").get<std::string>() : std::string("right") },
                                                                 { "float", Flag("wcPanelFloat") }, { "pos", Config::Get("wcPanelPos") } } } };
            const bool all = g_pushAll.exchange(false);
            std::unordered_map<std::string, std::string> people, rest;
            json some = json::array(), gone = json::array(), part = json::object();
            for (const auto& r : roster) {
                const auto name = r.value("name", std::string{});
                auto text = Util::Dump(r);
                if (const auto it = g_pushedPeople.find(name); it == g_pushedPeople.end() || it->second != text) some.push_back(r);
                people[name] = std::move(text);
            }
            for (const auto& [name, text] : g_pushedPeople) {
                if (!people.contains(name)) gone.push_back(name);
            }
            for (const auto& [key, value] : whole.items()) {
                if (key == "roster") continue;
                auto text = Util::Dump(value);
                if (const auto it = g_pushedRest.find(key); it == g_pushedRest.end() || it->second != text) part[key] = value;
                rest[key] = std::move(text);
            }
            const bool changed = !some.empty() || !gone.empty() || !part.empty();
            g_pushedPeople = std::move(people);
            g_pushedRest = std::move(rest);
            if (all) {
                whole["rev"] = ++g_pushRev;
                host->Call("cbWorld", Util::Dump(whole));
                PushReacts(reacts);
            } else if (changed) {
                if (!some.empty()) part["some"] = std::move(some);
                if (!gone.empty()) part["gone"] = std::move(gone);
                part["after"] = g_pushRev;
                part["rev"] = ++g_pushRev;
                host->Call("cbWorld", Util::Dump(part));
            }
            Flare::SaveColorsIfDue(false);
        }
    }

    // A name as typed after /w, made into the channel's spelling: the exact name, else the only name starting with
    // it (first name, or the start of a longer name). Otherwise as typed: anyone can be whispered.
    std::string ResolveName(const std::string& a_typed)
    {
        const auto key = Util::Lower(a_typed);
        std::vector<std::string> starts;
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_roster) {
            const auto n = Util::Lower(m.name);
            if (n == key) return m.name;
            if (n.starts_with(key + " ") || n.starts_with(key)) starts.push_back(m.name);
        }
        return starts.size() == 1 ? starts.front() : a_typed;
    }

    // Saved with the game: the chat, recent events, NPCs met and the dead.
    constexpr std::uint32_t kRecord = 0x57434854;   // 'WCHT'
    constexpr std::uint32_t kRecordVersion = 1;
}

namespace WorldChat
{
    json Earlier(const std::string& a_about)
    {
        if (!Flag("snSmart") || !On()) return json::array();
        std::scoped_lock lock(g_lock);
        return EarlierPosts(a_about, {}, {});
    }
    std::string CleanText(const std::string& a_text) { return CleanTextImpl(a_text); }

    void Init()
    {
        if (g_init.exchange(true)) return;
        if (auto* handler = RE::TESDataHandler::GetSingleton()) {
            for (auto* npc : handler->GetFormArray<RE::TESNPC>()) {
                if (!npc) continue;
                const char* name = npc->GetName();
                if (!name || !*name) continue;
                const auto key = Util::Lower(Util::GameText(name));
                if (npc->IsUnique()) g_uniqueByName.try_emplace(key, npc->GetFormID());
                else g_anyByName.try_emplace(key, npc->GetFormID());
            }
        }
        int found = 0, missing = 0;
        for (const auto& s : kSeeds) {
            Member m{ s.name, s.role, s.group };
            if (m.group != "divine") {
                RE::FormID base = 0;
                if (const auto it = g_uniqueByName.find(Util::Lower(m.name)); it != g_uniqueByName.end()) base = it->second;
                else if (const auto any = g_anyByName.find(Util::Lower(m.name)); any != g_anyByName.end()) base = any->second;   // dragons, spirits: not flagged unique
                if (!base && Util::Lower(m.name) != "night mother") {
                    ++missing;
                    logger::debug("World chat: '{}' is not in this game", s.name);
                    continue;
                }
                m.base = base;
                ++found;
            }
            g_seeded.push_back(std::move(m));
        }
        logger::info("World chat: {} notable NPC(s) found ({} not in this game), {} Daedric Prince(s) and god(s)", found, missing,
            g_seeded.size() - found);
        // 2.8.2 / 2.10.2: auto-detect genuinely unique named dragons from installed mods (gated by wcModDragons, off by default).
        // Strictly requires a real dragon skeleton/race (IsTrueDragon) AND IsUnique(), and excludes boss-encounter / other-realm
        // plugins and generic/aspect/summon/creature names so combat spawns like "Aspect of Alduin", "Undead Beast Jaeva",
        // "Fefmem the Glow Eel" or "???" never leak into World Chat.
        if (auto* handler = RE::TESDataHandler::GetSingleton()) {
            std::set<std::string> have;
            for (const auto& m : g_seeded) have.insert(Util::Lower(m.name));
            static const std::set<std::string> kBaseFiles{ "skyrim.esm", "update.esm", "dawnguard.esm", "hearthfires.esm", "dragonborn.esm" };
            static const std::set<std::string> kExcludedDragonMods{
                "deadlydragons.esp", "vigilant.esm", "glenmoril.esm", "unslaad.esm", "dac0da.esm",
                "alternateperspective.esp", "floatingswordfollower.esp", "halls of order.esp", "fde aela part 3.esp"
            };
            static const std::set<std::string> kGenericDragon{
                "dragon", "blood dragon", "frost dragon", "elder dragon", "ancient dragon", "revered dragon", "legendary dragon",
                "serpentine dragon", "skeletal dragon", "bone dragon", "lesser dragon", "greater dragon", "wild dragon",
                "swamp dragon", "forest dragon", "tundra dragon", "mountain dragon", "lava dragon", "shadow dragon",
                "storm dragon", "plague dragon", "poison dragon", "dark dragon", "white dragon", "black dragon", "red dragon",
                "blue dragon", "green dragon", "gold dragon", "silver dragon", "bronze dragon", "ice dragon", "fire dragon",
                "necrotic dragon", "spectral dragon", "ghost dragon", "wounded dragon", "young dragon", "wyrm", "drake",
                "dragon whelp", "fire wyrm", "frost wyrm", "ice wyrm", "shadow wyrm", "dracolich", "wyvern", "mechadon",
                "the beast", "the messenger", "akaviri", "cockatrice", "mudborn"
            };
            static constexpr const char* kBadModDragonWords[] = {
                "dragon", "wyrm", "drake", "corpse", "skeleton", "test", "debug", "dummy", "cow", "horse", "goat",
                "chicken", "dog", "sitting ", "aspect of", "dregs of", "spawn of", "creation of", "keeper of",
                "herald of", "spectral", "dracolich", "wyvern", "mechadon", "cockatrice", "devourer", "eel",
                "daedroth", "beast", "undead", "midwife", "messenger", "witch hunter", "priestess", "mudborn",
                "ally", "summon", "clone", "shade", "avatar", "phantom", "illusion", "copper"
            };
            std::vector<std::string> modDragons;
            for (auto* npc : handler->GetFormArray<RE::TESNPC>()) {
                if (!npc || !npc->IsUnique() || !Dragons::IsTrueDragon(npc)) continue;
                const auto* origin = npc->GetFile(0);
                if (!origin || !origin->fileName[0]) continue;
                const auto pluginLow = Util::Lower(origin->fileName);
                if (kBaseFiles.contains(pluginLow) || kExcludedDragonMods.contains(pluginLow)) continue;
                const char* rawName = npc->GetName();
                if (!rawName || !*rawName) continue;
                const auto name = Util::Trim(Util::GameText(rawName));
                if (name.size() < 3 || IsJunkNpcName(name)) continue;
                // Reject debug-suffixed names like "NithhoggN" / "NithhoggM" (lowercase immediately followed by trailing uppercase)
                if (name.size() >= 4 && std::islower(static_cast<unsigned char>(name[name.size() - 2])) &&
                    std::isupper(static_cast<unsigned char>(name.back()))) continue;
                const auto key = Util::Lower(name);
                if (have.contains(key) || kGenericDragon.contains(key)) continue;
                const auto eid = Util::Lower(npc->GetFormEditorID() ? npc->GetFormEditorID() : "");
                bool bad = false;
                for (const char* w : kBadModDragonWords) {
                    if (key.find(w) != std::string::npos) { bad = true; break; }
                }
                if (bad || eid.find("dead") != std::string::npos || eid.find("corpse") != std::string::npos ||
                    eid.find("skel") != std::string::npos || eid.find("mound") != std::string::npos ||
                    eid.find("dummy") != std::string::npos || eid.find("lod") != std::string::npos ||
                    eid.find("cow") != std::string::npos || eid.find("livestock") != std::string::npos ||
                    eid.find("aspect") != std::string::npos || eid.find("summon") != std::string::npos) continue;
                std::string modLabel = origin->fileName;
                if (const auto dot = modLabel.rfind('.'); dot != std::string::npos) modLabel.resize(dot);
                Member m{ name, "a dragon (" + modLabel + ")", "legend", npc->GetFormID(), 0, true };
                g_seeded.push_back(std::move(m));
                have.insert(key);
                modDragons.push_back(name + " [" + origin->fileName + "]");
            }
            if (!modDragons.empty()) {
                std::string joined;
                for (std::size_t i = 0; i < modDragons.size(); ++i) joined += (i ? ", " : "") + modDragons[i];
                logger::info("World chat: detected {} unique named dragon(s) from installed mods (opt-in via wcModDragons): {}", modDragons.size(), joined);
            }
        }
        FindVendors();
        {   // 2.0.0: who is a creature, by race, for their drawn emblem (Pictures)
            const auto kindOf = [](RE::FormID a_base) -> std::string {
                auto* npc = a_base ? RE::TESForm::LookupByID<RE::TESNPC>(a_base) : nullptr;
                if (npc && Dragons::IsNpc(npc)) return "dragon";
                const char* id = npc && npc->race ? npc->race->GetFormEditorID() : nullptr;
                const auto race = Util::Lower(id ? id : "");
                if (race.find("dragon") != std::string::npos || race.find("alduin") != std::string::npos) return "dragon";
                for (const char* k : { "dog", "wolf", "hound", "husky", "barbas" })
                    if (race.find(k) != std::string::npos) return "hound";
                return {};
            };
            std::unordered_map<std::string, std::string> kinds;
            for (const auto& m : g_seeded) {   // the curated roles of notable people are trusted when the race says nothing
                if (!m.base) continue;
                if (auto k = kindOf(m.base); !k.empty() || Util::Lower(m.role).find("dragon") == std::string::npos) kinds[Util::Lower(m.name)] = std::move(k);
            }
            for (const auto& v : g_vendors)
                if (v.base) kinds.try_emplace(Util::Lower(v.name), kindOf(v.base));
            Pictures::SetCreatures(std::move(kinds));
        }
        if (!Available()) {
            logger::info("World chat: needs SkyrimNet's API v8 or later; off");
        } else {
            RegisterCallbacks();
        }
        Util::Spawn("WorldChat.cpp:5039 worker", []() {
            while (true) {
                std::this_thread::sleep_for(1s);
                Util::Task("WorldChat.cpp:5042 task", Tick);
            }
        });
    }

    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        if (!a_ready) {
            std::scoped_lock lock(g_lock);
            g_burst.clear();   // a memory is never written while another save is loading
            g_posting.clear();
            g_riders.clear(), g_threadIds.clear();   // 2.7.0
            g_knowledgeRecheck.reset();
            g_playerTurnAt.reset();
            g_followupAt.reset();
            g_snEvents.clear();
            g_whisperQueue.clear();
            g_rosterSig.clear();   // the page hears the roster again after the load
            g_vendorRefsBuilt = false;
            g_vendorInfo.clear();
            g_questGivers.clear();
            g_playerHold = 0;
            g_lastLeadsPoll = {};
            g_traders.clear();
            g_recentAds.clear();
            return;
        }
        std::vector<Line> back, whispers;
        {
            std::scoped_lock lock(g_lock);
            back.assign(g_log.begin(), g_log.end());   // 2.3.0: all that was kept (40 before)
            whispers.assign(g_whispers.begin(), g_whispers.end());
            g_nextAmbient = Clock::now() + Seconds(Rand(60.0f, 150.0f));
            g_nextAd = Flag("wcAds") && Num("wcAdMinutes") > 0.0f ? Clock::now() + Seconds(Rand(90.0f, 240.0f)) : Clock::time_point::max();
            g_nextNews = Flag("wcNews") && Num("wcNewsMinutes") > 0.0f ? Clock::now() + Seconds(Rand(100.0f, 240.0f)) : Clock::time_point::max();
            g_nextDivine = Flag("wcDivineComments") && Flag("wcDivines") && Num("wcDivineMinutes") > 0.0f
                               ? Clock::now() + Seconds(Rand(300.0f, 720.0f)) : Clock::time_point::max();
            g_nextNpcWhisper = (Flag("wcNpcWhispers") || Flag("wcNpcWhispersBetween")) && Num("wcNpcWhisperMinutes") > 0.0f
                                   ? Clock::now() + Seconds(Rand(150.0f, 360.0f)) : Clock::time_point::max();
            g_lastEventTurn = Clock::now();
            g_knowledgeRecheck = Clock::now() + 75s;
        }
        // 2.0.4: the save's World chat goes back into the box in the order it happened, each line at the time it was
        // posted, under a note that this is the chat as the save kept it. 2.6.4: with the party's and the faction's chat,
        // and all else that stood in the box, between each other as they were said (Chat::Batch).
        {
            Chat::Batch batch;
            Offers::PushAll();   // the cards before the posts that carry them
            Chat::Restore();
            Party::Restore();   // 2.3.0: party and faction chat as the save kept it
            if (!back.empty() || !whispers.empty()) {
                const auto first = std::min(back.empty() ? whispers.front().ms : back.front().ms, whispers.empty() ? back.front().ms : whispers.front().ms);
                Chat::Add(Chat::kWorld, "", "World chat as it was when this game was saved", "system", true, std::max<std::int64_t>(1, first - 1));
            }
            for (const auto& l : back) Chat::Add(Chat::kWorld, l.who, l.text.empty() && !l.pic.empty() ? std::string(kNoCaption) : l.text, WorldTarget(l), true, l.ms);
            for (const auto& l : whispers) Chat::Add(Chat::kWhisper, WhisperSpeaker(l), l.text, WhisperTarget(l), true, l.ms);
        }
        Util::RunOnGameThread([]() { RegisterDeedSinks(); });
        EnsureKnowledge();
        CheckDead();
        PushPageAll();   // (a save's reactions with it)
    }

    void PlayerSays(const std::string& a_text, const std::string& a_type, const std::string& a_pic, std::uint32_t a_re, const std::vector<std::string>& a_more)
    {
        auto text = Util::Trim(a_text);
        const auto lex = Lexicon::Cite(text);   // 2.3.0: you may quote it too: [[spam]]
        std::string firstPic = a_pic;
        std::vector<std::string> morePics = a_more;
        if (firstPic.empty() && !morePics.empty()) {
            firstPic = std::move(morePics.front());
            morePics.erase(morePics.begin());
        }
        if (text.empty() && firstPic.empty()) return;
        if (!On()) {
            Chat::System("World chat is off (SKSE Menu Framework: Oculory > World chat).");
            return;
        }
        auto type = TypeOf(a_type);
        if (type.empty()) type = "chat";
        Line line{ Util::PlayerName(), text, true, "", "", type };
        line.lex = lex;
        line.pic = firstPic;   // the player's own picture(s) (Snap): their words go beside them, no caption
        line.more = std::move(morePics);
        line.re = a_re;     // a comment on a post, from the picture view (1.13.0)
        if (a_re) {
            std::scoped_lock lock(g_lock);
            FillComment(line);
        }
        if (!Ready(line)) return;   // 2.4.0: silenced, or held back by a curse; else its words are the curse's now
        Post(line);
        if (a_re) Notices::Answered({}, a_re);   // 2.7.1
        MaybeTalkAbout(line);
        logger::debug("World chat: you wrote {} chars{}", text.size(), firstPic.empty() ? "" : line.more.empty() ? " with a picture" : std::format(" with {} pictures", 1 + line.more.size()));
        if (!Available()) {
            Chat::System("World chat needs SkyrimNet: nobody can answer.");
            return;
        }
        if (!Flag("wcReplyToPlayer")) return;
        const bool direct = (a_re != 0) || HasAtMention(text);
        if (!line.reWho.empty()) Sandbox::Touch(line.reWho);
        std::scoped_lock lock(g_lock);
        CutTalk(0.0f);   // 2.7.0
        g_playerText += (g_playerText.empty() ? "" : "\n") + std::string("[") + TypeTag(type) + "] " + Readable(line, 140, true);
        if (direct) g_playerDirect = true;
        g_playerTurnAt = direct ? Clock::now() : (Clock::now() + 2s);
        if (Flag("wcReactions")) ScheduleReactions(Rand(40.0f, 80.0f));   // people react to what you post
        if (Flag("wcNpcWhispers") && Num("wcNpcWhisperMinutes") > 0.0f && !Requests::Wanted(text).empty()) {   // 2.2.1: you asked for something: whoever has it writes soon
            g_nextNpcWhisper = std::min(g_nextNpcWhisper, Clock::now() + Seconds(Rand(20.0f, 50.0f)));
        }
    }

    bool Enabled() { return On(); }

    json TradeState() { return { { "on", Flag("wcTradeChannel") }, { "inWorld", Flag("wcTradeInWorld") } }; }

    void PushPage() { PushPageNow(); }
    void PushPageAll() { PushPageNow(true); }

    void PlayerReacts(const std::string& a_arg)
    {
        json a;
        try { a = json::parse(a_arg); } catch (...) { return; }
        const auto id = a.value("id", 0u);
        const auto r = a.value("r", std::string{});
        const int kind = a.value("b", 0);
        std::string note;
        json state;
        {
            std::scoped_lock lock(g_lock);
            auto* l = LineById(id);
            if (!l) note = "That post is too old to react to.";
            else if (OwnPost(*l, "") && (!l->player || r == "boost")) note = l->player ? "You can't hype your own post." : "You can't react to news about you.";
            else if (!Flag("wcFlare") || !Flag("wcReactions")) note = "Reactions are off (Oculory > World chat > Flare).";
            else if (r == "emoji" || r == "like" || r == "dislike") {
                auto emoji = r == "like" ? std::string(kLikeEmoji) : r == "dislike" ? std::string(kDislikeEmoji) : CanonEmoji(a.value("e", std::string{}));
                if (!EmojiValue(emoji)) emoji.clear();
                const auto* mine = ReactOf(*l, "");
                if (!emoji.empty() && mine && mine->emoji == emoji) emoji.clear();   // the same again takes it back
                if (l->player) {   // 2.6.6: on your own, as on Discord: shown, and nothing more (no like, no renown)
                    std::erase_if(l->reacts, [](const Line::React& x) { return x.name.empty(); });
                    if (!emoji.empty()) l->reacts.push_back({ "", 0, emoji });
                } else if (!emoji.empty() || mine) SetReaction(*l, "", emoji);
            } else if (r == "boost") {
                const int k = std::clamp(kind, 0, Flare::BoostCount() - 1);
                if (!BoostPost(*l, "", PlayerTier(), k)) {
                    note = std::format("Not enough hype left today for a {} ({} hype; {} left of {}).", Flare::BoostName(k), Flare::BoostCost(k),
                        Flare::HypeLeft("", PlayerTier(), GameDay()), Flare::HypeDaily(PlayerTier()));
                } else {
                    logger::info("World chat: you hyped post {} with a {}", id, Flare::BoostName(k));
                }
            }
            if (l) {
                state = ReactState(*l);
                state["hype"] = HypeState();
            }
        }
        if (!note.empty()) Chat::System(note);
        if (!state.is_null()) PushReacts({ state });
    }

    // 2.6.6: your own post changed where it stands: {id, text}. Those near you hear of it as of a post, and a contest it is
    // in goes by the new words.
    void PlayerEdits(const std::string& a_arg)
    {
        json a;
        try { a = json::parse(a_arg); } catch (...) { return; }
        const auto id = a.value("id", 0u);
        auto text = Util::Trim(a.value("text", std::string{}));
        const auto lex = Lexicon::Cite(text);
        Line now;
        {
            std::scoped_lock lock(g_lock);
            auto* l = LineById(id);
            if (!l || !l->player) return;
            if (text.empty() && l->pic.empty()) return;
            if (l->text == text) return;
            Line next = *l;
            next.text = text, next.lex = lex, next.edited = true, next.ready = false;
            now = next;
        }
        if (!Ready(now, true)) return;   // silenced, or a curse has your tongue: it stays as it was
        {
            std::scoped_lock lock(g_lock);
            auto* l = LineById(id);
            if (!l) return;
            l->text = now.text, l->lex = now.lex, l->edited = true;
            for (auto& other : g_log) if (other.re == id) other.reWords = now.text.empty() ? other.reWords : now.text;   // the quotes above its answers
            now = *l;
        }
        Chat::ChangePost(id, now.text.empty() && !now.pic.empty() ? std::string(kNoCaption) : now.text, WorldTarget(now));
        const auto me = Util::PlayerName();
        if (!now.text.empty()) {
            OcEvents::NoteNamed({}, "post", me + " changed their post in World chat, which now says: [" + std::string(TypeTag(now.type)) + "] \"" + Util::Utf8Prefix(Emojis::InWords(MarkCore::Strip(now.text)), 240) + "\"", {}, PostKey(now));
        }
        Contests::Reworded(id, now.text);
        logger::info("World chat: you changed post {}", id);
    }
    // 2.6.6: your own post taken back: out of the channel, for whoever has not read it yet and for what they are told of it.
    void PlayerDeletes(const std::string& a_arg)
    {
        const auto id = static_cast<std::uint32_t>(std::strtoul(a_arg.c_str(), nullptr, 10));
        if (!id) return;
        if (Contests::Holds(id)) {
            Chat::System("That post is your entry in a contest: it stays until the host has judged.");
            return;
        }
        {
            std::scoped_lock lock(g_lock);
            const auto it = std::find_if(g_log.begin(), g_log.end(), [&](const Line& l) { return l.id == id; });
            if (it == g_log.end() || !it->player) return;
            g_log.erase(it);
            g_heat.erase(id);
        }
        Chat::RemovePost(id);
        logger::info("World chat: you deleted post {}", id);
    }

    void RemovePostImage(std::uint32_t a_postId, const std::string& a_file, const std::string& a_god, const std::string& a_reason)
    {
        if (a_file.empty() && !a_postId) return;
        Line now;
        bool found = false;
        std::string owner;
        {
            std::scoped_lock lock(g_lock);
            Line* l = a_postId ? LineById(a_postId) : nullptr;
            if (!l && !a_file.empty()) {
                for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
                    if (it->pic == a_file || std::find(it->more.begin(), it->more.end(), a_file) != it->more.end()) { l = &(*it); break; }
                }
            }
            if (l) {
                if (!a_file.empty()) {
                    if (l->pic == a_file) {
                        if (!l->more.empty()) { l->pic = l->more.front(); l->more.erase(l->more.begin()); }
                        else { l->pic.clear(); l->cap.clear(); }
                    } else {
                        std::erase(l->more, a_file);
                    }
                } else {
                    l->pic.clear();
                    l->cap.clear();
                    l->more.clear();
                }
                const auto note = "[Image removed by " + (a_god.empty() ? std::string("a moderator") : a_god) + ": " + (a_reason.empty() ? std::string("non-consensual") : a_reason) + "]";
                if (l->text.find("[Image removed by ") == std::string::npos) {
                    l->text = l->text.empty() ? note : (l->text + " " + note);
                }
                l->edited = true;
                now = *l;
                owner = l->player ? Util::PlayerName() : l->who;
                found = true;
            }
        }
        if (found) {
            Chat::ChangePost(now.id, now.text.empty() && !now.pic.empty() ? std::string(kNoCaption) : now.text, WorldTarget(now));
        }
        if (!a_file.empty()) {
            if (found && !now.player && !now.who.empty()) Eyes::Remove(now.who, a_file);
            Snap::RemoveSkyBookPicture(a_file);
            Browser::ProfileAgain(owner.empty() ? Util::PlayerName() : owner);
        }
        PushPage();
        logger::info("World chat: removed non-consensual image '{}' from post #{} by {} (moderator: {})", a_file, found ? now.id : a_postId, owner, a_god);
    }

    void NoteNudeUpload(const std::string& a_file, const std::string& a_caption)
    {
        if (!a_file.empty()) CheckNudePost(Util::PlayerName(), true, 0, a_file, a_caption);
    }

    void RedactPost(std::uint32_t a_postId, const std::string& a_who, const std::string& a_god, const std::string& a_reason)
    {
        Line now;
        bool found = false;
        const auto key = Util::Lower(a_who);
        {
            std::scoped_lock lock(g_lock);
            Line* l = a_postId ? LineById(a_postId) : nullptr;
            if (!l && !key.empty()) {
                for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
                    const auto w = Util::Lower(it->player ? Util::PlayerName() : it->who);
                    if (w == key && it->type != "system" && it->type != "news" && it->text.find("[Post redacted by ") == std::string::npos) {
                        l = &(*it);
                        break;
                    }
                }
            }
            if (l) {
                l->pic.clear();
                l->cap.clear();
                l->more.clear();
                l->text = "[Post redacted by " + (a_god.empty() ? std::string("a moderator") : a_god) + ": " +
                          (a_reason.empty() ? std::string("rule violation") : Util::Utf8Prefix(a_reason, 120)) + "]";
                l->edited = true;
                now = *l;
                found = true;
            }
        }
        if (found) {
            Chat::ChangePost(now.id, now.text, WorldTarget(now));
            PushPage();
            logger::info("World chat: redacted post #{} by {} (moderator: {})", now.id, a_who, a_god);
        }
    }

    void QueueApology(const std::string& a_who, const std::string& a_to, const std::string& a_god, const std::string& a_reason)
    {
        if (a_who.empty()) return;
        Util::Spawn("WorldChat: ordered public apology", [a_who, a_to, a_god, a_reason]() {
            static thread_local std::mt19937 rng{ std::random_device{}() };
            std::this_thread::sleep_for(std::chrono::seconds(std::uniform_int_distribution<int>(14, 28)(rng)));
            if (!On()) return;
            const auto postApology = [a_who, a_to](const std::string& a_line) {
                if (a_line.empty()) return;
                Util::RunOnGameThread([a_who, a_line]() {
                    Line l;
                    l.who = a_who;
                    l.type = "chat";
                    l.text = a_line;
                    if (Ready(l, false)) PostNow(l);
                });
            };
            const std::string fallback = a_to.empty()
                ? ("@" + a_god + " Fine, I apologize to the channel for my conduct. It won't happen again.")
                : ("@" + a_to + " I apologize for what I did. " + a_god + " has made the point clear — I was wrong.");
            postApology(fallback);
        });
    }

    std::string RowNote()
    {
        std::scoped_lock lock(g_lock);
        return g_rowNote;
    }

    void SelfiePost(const std::string& a_who, const std::vector<std::pair<std::string, std::string>>& a_pictures, const std::string& a_takenIn)
    {
        if (a_who.empty() || a_pictures.empty()) return;
        std::scoped_lock lock(g_lock);
        while (g_selfiePosts.size() >= 6) g_selfiePosts.pop_front();
        g_selfiePosts.push_back({ a_who, a_pictures, a_takenIn, Clock::now() + Seconds(Rand(5.0f, 25.0f)) });
    }

    // 2.6.3: a selfie taken to be posted (SkyrimNet's TakeSelfieAndPost): with the words said for it as they are, else the
    // next turn is its writer's, before whatever other selfies wait.
    void SelfieAsked(const std::string& a_who, const std::vector<std::pair<std::string, std::string>>& a_pictures, const std::string& a_words, const std::string& a_takenIn)
    {
        if (a_who.empty() || a_pictures.empty() || !On() || !Flag("wcPictures")) return;
        std::scoped_lock lock(g_lock);
        const auto now = Clock::now();
        if (a_words.empty()) {
            while (g_selfiePosts.size() >= 6) g_selfiePosts.pop_back();
            g_selfiePosts.push_front({ a_who, a_pictures, a_takenIn, now });
            return;
        }
        Line line{ a_who, a_words, false, "asked" };
        line.pic = a_pictures.back().first;
        // 2.8.9: include canonical SkyBook upload hyperlink on TakeSelfieAndPost too
        if (Util::Lower(line.text).find("skyrim.net/") == std::string::npos && !line.pic.empty()) {
            const auto slPos = line.pic.rfind('/');
            const std::string leaf = slPos == std::string::npos ? line.pic : line.pic.substr(slPos + 1);
            if (leaf.starts_with("selfie_") || leaf.starts_with("photo_") || leaf.starts_with("eye_")) {
                std::string sl;
                for (const unsigned char c : a_who) {
                    if (std::isalnum(c)) sl.push_back(static_cast<char>(std::tolower(c)));
                    else if (!sl.empty() && sl.back() != '-') sl.push_back('-');
                }
                while (!sl.empty() && sl.back() == '-') sl.pop_back();
                if (!sl.empty()) line.text += " http://skyrim.net/skybook/" + sl + "/photo/" + leaf;
            }
        }
        line.type = "chat";
        Enqueue(Pending{ now + std::chrono::duration_cast<Clock::duration>(Seconds(Rand(1.0f, 3.0f))), line, "asked", true, true });
    }

    void NoteSnEvent(const std::string& a_summary)
    {
        if (a_summary.empty()) return;
        AddEvent(a_summary);
    }

    void TriggerSnEvent(const std::string& a_who, const std::string& a_action, const std::string& a_eventType, const std::string& a_summary)
    {
        if (a_who.empty() || !On()) return;
        const std::string summary = a_summary.empty() ? std::format("{} just experienced {}", a_who, a_eventType) : a_summary;
        AddEvent(summary);
        if (a_action == "meme" && Flag("wcPictures")) {
            std::string picFile, picDesc;
            auto own = Pictures::Of(a_who);
            if (!own.empty()) {
                static std::mt19937 rng{ std::random_device{}() };
                const auto& pick = own[std::uniform_int_distribution<std::size_t>(0, own.size() - 1)(rng)];
                picFile = pick.file;
                picDesc = pick.description;
            } else {
                auto all = Pictures::All();
                std::vector<Pictures::Pic> pool;
                for (const auto& [name, list] : all) {
                    for (const auto& p : list) pool.push_back(p);
                }
                if (!pool.empty()) {
                    static std::mt19937 rng{ std::random_device{}() };
                    const auto& pick = pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(rng)];
                    picFile = pick.file;
                    picDesc = pick.description;
                }
            }
            if (!picFile.empty()) {
                const std::string desc = (picDesc.empty() ? std::string("a meme picture") : picDesc) + " — posted as a meme reaction to: " + summary;
                std::scoped_lock lock(g_lock);
                while (g_selfiePosts.size() >= 6) g_selfiePosts.pop_back();
                g_selfiePosts.push_front({ a_who, { { picFile, desc } }, "", Clock::now() });
                return;
            }
        }
        // "chat" (or fallback when no meme pictures exist yet): NPC posts in World chat about what they are doing
        std::scoped_lock lock(g_lock);
        while (g_snEventPosts.size() >= 6) g_snEventPosts.pop_back();
        g_snEventPosts.push_front({ a_who, summary, Clock::now() });
    }

    std::unordered_set<std::string> Wanted()
    {
        std::scoped_lock lock(g_wantedLock);
        return g_wanted;
    }

    // A merchant's shop on SkyBook (2.0.0): the most valuable things in their merchant chest, a dozen at most, each kind
    // once, at its value. Empty for someone who sells nothing (or a fence). Game thread.
    json Stock(const std::string& a_name)
    {
        json out = json::array();
        const auto key = Util::Lower(a_name);
        const Vendor* v = nullptr;
        for (const auto& c : g_vendors) {
            if (Util::Lower(c.name) == key && c.faction && !c.fence) {
                v = &c;
                break;
            }
        }
        auto* chest = v ? v->faction->vendorData.merchantContainer : nullptr;
        if (!chest) return out;
        struct Item
        {
            std::int32_t value;
            RE::FormID id;
            std::string name;
            std::int32_t count;
        };
        std::vector<Item> stock;
        auto inv = chest->GetInventory([](RE::TESBoundObject& a_obj) {
            const char* n = a_obj.GetName();
            return n && *n && a_obj.GetFormID() != 0xF && !a_obj.Is(RE::FormType::LeveledItem) && !a_obj.Is(RE::FormType::KeyMaster) && Requests::Sellable(n);
        });
        for (auto& [obj, data] : inv) {
            const auto& [count, entry] = data;
            if (!obj || count <= 0 || (entry && entry->IsQuestObject())) continue;
            const auto value = entry ? entry->GetValue() : obj->GetGoldValue();
            if (value <= 0) continue;
            stock.push_back({ value, obj->GetFormID(), ItemName(entry && entry->GetDisplayName() ? entry->GetDisplayName() : obj->GetName()), count });
        }
        std::sort(stock.begin(), stock.end(), [](const Item& a, const Item& b) { return a.value > b.value; });
        for (const auto& i : stock) {
            if (out.size() >= 12) break;
            out.push_back({ { "id", i.id }, { "n", i.name }, { "price", i.value }, { "count", i.count } });
        }
        return out;
    }

    // The browser's people (2.0.0): the channel and the traders, with what SkyBook shows on their cards.
    json People()
    {
        json out = json::array();
        std::scoped_lock lock(g_lock);
        const bool flare = Flag("wcFlare"), titles = Flag("wcTitles");
        std::set<std::string> seen;
        for (const auto& m : g_roster) {
            const auto key = Util::Lower(m.name);
            if (!seen.insert(key).second) continue;
            json p = { { "name", m.name }, { "role", m.role }, { "group", m.group }, { "color", Flare::ColorOf(m.name) } };
            if (titles && m.group != "divine") {
                if (const auto title = TitleFor(m.name, m.role); !title.empty()) p["title"] = title;
            }
            if (const auto b = BadgeFor(m); !b.empty()) p["badge"] = b;
            if (flare) {
                const int tier = TierOfMember(m);
                p["flare"] = tier;
                p["tierName"] = Flare::TierName(tier);
                p["renown"] = Flare::Renown(m.name);
            }
            if (const auto av = Pictures::AvatarOf(m.name, m.role); !av.empty()) p["avatar"] = av;
            if (const auto own = g_own.find(key); own != g_own.end()) p["posts"] = own->second.size();
            if (g_dead.contains(key)) p["dead"] = true;
            if (const auto tag = Party::PublicTagOf(m.name); !tag.empty()) p["party"] = tag;
            if (const auto rank = Party::RankOf(m.name); !rank.empty()) p["rank"] = rank;
            if (auto cos = Shop::Cos(m.name); !cos.is_null()) p["cos"] = std::move(cos);
            out.push_back(std::move(p));
        }
        for (const auto& t : g_traders) {
            if (seen.insert(Util::Lower(t.name)).second)
                out.push_back({ { "name", t.name }, { "role", t.role }, { "group", "trader" }, { "color", Flare::ColorOf(t.name) } });
        }
        return out;
    }

    std::vector<Person> Network()
    {
        std::vector<Person> out;
        std::scoped_lock lock(g_lock);
        std::set<std::string> seen;
        const auto baseOf = [](const std::string& a_key, RE::FormID a_known) {
            if (a_known) return a_known;
            if (const auto it = g_uniqueByName.find(a_key); it != g_uniqueByName.end()) return it->second;
            if (const auto it = g_anyByName.find(a_key); it != g_anyByName.end()) return it->second;
            return RE::FormID{ 0 };
        };
        for (const auto& m : g_roster) {
            const auto key = Util::Lower(m.name);
            if (!seen.insert(key).second) continue;
            out.push_back({ m.name, m.role, m.group, baseOf(key, m.base) });
        }
        for (const auto& t : g_traders) {
            const auto key = Util::Lower(t.name);
            if (seen.insert(key).second) out.push_back({ t.name, t.role, "trader", baseOf(key, 0) });
        }
        return out;
    }

    // One person's profile for the browser (2.0.0): who they are, their standing and what they wrote in World (their own
    // archive, newest first, beyond the log's last lines). The player's comes from their own lines in the log.
    json Profile(const std::string& a_name)
    {
        json p = { { "name", a_name }, { "posts", json::array() } };
        std::scoped_lock lock(g_lock);
        const int day = GameDay();
        p["today"] = day;
        if (Util::Lower(a_name) == Util::Lower(Util::PlayerName())) {
            p["you"] = YouState();
            const auto tier = PlayerTier();
            p["flare"] = tier;
            p["tierName"] = Flare::TierName(tier);
            const auto catalog = Flare::BadgeCatalog();
            json badges = json::array();
            for (const auto& b : g_playerBadges) badges.push_back(b);
            p["badges"] = badges;
            for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
                if (it->player && it->with.empty()) p["posts"].push_back({ { "type", it->type.empty() ? "chat" : it->type }, { "text", Readable(*it) }, { "id", it->id } });
            }
            if (Friends::On()) p["friends"] = Friends::ProfileOf({});   // 2.1.4
            if (Walls::On()) p["wall"] = Walls::Page({});   // 2.5.0
            p["mind"] = Minds::PageOf({});   // 2.7.0: your status and about lines
            if (const auto of = Contests::ChampionOf({}); !of.empty()) p["champion"] = of;
            if (Ledger::On()) p["deeds"] = Ledger::Page({});   // 2.3.0
            return p;
        }
        if (const auto* m = MemberOf(a_name)) {
            p["name"] = m->name;
            p["role"] = m->role;
            p["group"] = m->group;
            if (Flag("wcTitles") && m->group != "divine") {
                if (const auto title = TitleFor(m->name, m->role); !title.empty()) p["title"] = title;
            }
            if (const auto b = BadgeFor(*m); !b.empty()) p["badge"] = b;
            const int tier = TierOfMember(*m);
            p["flare"] = tier;
            p["tierName"] = Flare::TierName(tier);
            p["renown"] = Flare::Renown(m->name);
            p["standing"] = StandingOf(*m);
            p["received"] = Flare::ReceivedOf(m->name, day);
            p["member"] = true;
        }
        p["color"] = Flare::ColorOf(a_name);
        if (const auto av = Pictures::AvatarOf(a_name); !av.empty()) p["avatar"] = av;
        if (g_dead.contains(Util::Lower(a_name))) p["dead"] = true;
        if (const auto own = g_own.find(Util::Lower(a_name)); own != g_own.end()) {
            for (auto it = own->second.rbegin(); it != own->second.rend(); ++it)
                p["posts"].push_back({ { "type", it->type }, { "text", it->text }, { "day", it->day } });
        }
        // 2.1.4 (Who knows whom): whom they know and how, closest first [{name, level, how, since, last, notes}]
        if (Flag("wcFamiliarity") && p.value("group", std::string{}) != "divine") p["knows"] = Familiarity::Json(p.value("name", a_name), 30);
        if (Friends::On() && p.value("group", std::string{}) != "divine") p["friends"] = Friends::ProfileOf(p.value("name", a_name));   // 2.1.4
        if (Walls::On() && p.value("group", std::string{}) != "divine") p["wall"] = Walls::Page(p.value("name", a_name));   // 2.5.0
        if (auto mind = Minds::PageOf(p.value("name", a_name)); mind.is_object()) p["mind"] = std::move(mind);   // 2.7.0
        if (const auto of = Contests::ChampionOf(p.value("name", a_name)); !of.empty()) p["champion"] = of;   // 2.5.0
        if (auto c = Curses::Mark(p.value("name", a_name)); c.is_object()) p["curse"] = std::move(c);   // 2.4.0
        if (Whereabouts::On() && p.value("group", std::string{}) != "divine" && !p.contains("dead")) p["at"] = Whereabouts::For(p.value("name", a_name));   // 2.3.0
        if (auto work = Economy::WorkOf(p.value("name", a_name)); !work.is_null()) p["work"] = std::move(work);   // 2.3.0
        if (Ledger::On() && p.value("group", std::string{}) != "divine") p["deeds"] = Ledger::Page(p.value("name", a_name));
        return p;
    }

    // 2.3.0
    std::unordered_map<RE::FormID, std::string> VendorRoles()
    {
        std::unordered_map<RE::FormID, std::string> out;
        std::scoped_lock lock(g_lock);
        for (const auto& [base, info] : g_vendorInfo) out.emplace(base, info.role);
        return out;
    }
    void PostOffer(const std::string& a_who, const std::string& a_text, std::uint32_t a_card, const std::string& a_whisperTo, std::uint32_t a_re)
    {
        const bool you = a_who.empty();
        Line l{ you ? Util::PlayerName() : a_who, a_text, you, "", "", "trade" };
        l.deal = a_card;
        if (!a_whisperTo.empty()) {
            const bool toYou = Util::Lower(a_whisperTo) == Util::Lower(Util::PlayerName());
            l.type = you || toYou ? std::string{} : "npc";
            l.with = toYou ? a_who : a_whisperTo;   // a whisper to you keeps the writer's name in 'with'
        } else if (!you) {
            l.re = a_re;
            std::scoped_lock lock(g_lock);
            if (const auto* m = MemberOf(a_who); m && Flag("wcAds") && FlareTierOf(a_who) >= static_cast<int>(Num("wcAdFlare")) && !a_re) l.group = "ad";
        }
        ::Post(l);
    }
    std::uint32_t PostOfCard(std::uint32_t a_card)
    {
        std::scoped_lock lock(g_lock);
        for (auto it = g_log.rbegin(); a_card && it != g_log.rend(); ++it) if (it->deal == a_card && it->with.empty()) return it->id;
        return 0;
    }
    // 2.7.0 (Minds): the last posts of these people within the last hour or so, and what they got for them.
    std::map<std::string, std::vector<std::string>> Lately(const std::vector<std::string>& a_names, std::size_t a_each)
    {
        std::map<std::string, std::vector<std::string>> out;
        std::set<std::string> want;
        for (const auto& n : a_names) want.insert(Util::Lower(n));
        std::scoped_lock lock(g_lock);
        std::size_t looked = 0;
        for (auto it = g_log.rbegin(); it != g_log.rend() && ++looked <= 150; ++it) {
            const auto& l = *it;
            if (l.player || l.who.empty() || !l.with.empty() || l.type == "system" || l.type == "news" || l.type == "hardcore") continue;
            const auto key = Util::Lower(l.who);
            if (!want.contains(key) || out[key].size() >= a_each) continue;
            auto text = Util::Utf8Prefix(Readable(l, 60), 170);
            std::string got, by;
            if (l.likes) got += std::to_string(l.likes) + (l.likes == 1 ? " like" : " likes");
            if (l.dislikes) got += (got.empty() ? "" : ", ") + std::to_string(l.dislikes) + (l.dislikes == 1 ? " dislike" : " dislikes");
            int n = 0;
            for (const auto& r : l.reacts) if (n < 3) by += (n++ ? ", " : "") + (r.name.empty() ? Util::PlayerName() : r.name) + " " + Emojis::InWords(r.emoji);
            out[key].push_back("they wrote in World chat: \"" + text + "\"" + (got.empty() ? " (nobody reacted)" : " (" + got + ": " + by + ")"));
        }
        return out;
    }
    std::uint64_t Uuid(const std::string& a_name, RE::FormID a_base, bool a_search)
    {
        if (a_base && PublicFormIDToUUID) {
            auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(a_base);
            if (auto* actor = npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr) {
                if (const auto id = PublicFormIDToUUID(actor->GetFormID())) return id;
            }
        }
        if (!a_search) return 0;
        const auto found = FindActor(a_name);
        return found ? found->first : 0;
    }
    void HostSays(const std::string& a_host, const std::string& a_text, const std::string& a_tag, const std::string& a_pic)   // 2.5.0
    {
        if (!On() || a_text.empty()) return;
        Line l{ a_host, a_text, false, "", "", "chat" };
        {
            std::scoped_lock lock(g_lock);
            if (const auto* m = MemberOf(a_host); m && m->group == "divine") l.group = "divine";
        }
        l.ready = true, l.tag = a_tag.empty() ? "host" : a_tag, l.pic = a_pic;
        l.lex = Lexicon::Cite(l.text);
        Post(l);
        MaybeTalkAbout(l);
        std::scoped_lock lock(g_lock);
        if (Flag("wcReactions")) ScheduleReactions(Rand(40.0f, 90.0f));
    }
    std::vector<std::string> CanWrite()   // 2.5.0
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_roster) {
            if (m.group != "divine" && !g_dead.contains(Util::Lower(m.name)) && !AwayWhy(m)) out.push_back(m.name);
        }
        return out;
    }
    std::vector<std::string> Happenings(std::size_t a_max)
    {
        std::scoped_lock lock(g_lock);
        std::vector<std::string> out(g_events.begin(), g_events.end());
        if (out.size() > a_max) out.erase(out.begin(), out.end() - static_cast<std::ptrdiff_t>(a_max));
        return out;
    }
    void Memory(const std::string& a_name, const std::string& a_text)
    {
        if (!Flag("wcRemember") || !PublicAddMemory || a_name.empty()) return;
        Util::Spawn("World chat: a memory", [name = a_name, text = a_text]() {
            const auto found = FindActor(name);
            if (found && found->second) PublicAddMemory(found->second, text.c_str(), 0.4f, "EXPERIENCE", "", "", "[\"world_chat\",\"contest\"]", "[]");
        });
    }
    void Righted(const std::string& a_who, const std::string& a_about, bool a_plain)   // 2.7.2
    {
        if (!a_plain) return;   // it had cost nothing but the verdict
        Whereabouts::Unhide(a_about);
        Deals::Forgiven(a_about, a_who.empty() ? Util::PlayerName() : a_who);
        std::scoped_lock lock(g_lock);
        GiveRenown(a_who, 12);
    }
    void SaysNow(const std::string& a_god, const std::string& a_text)   // 2.4.0
    {
        Line l{ a_god, a_text, false, "divine", "", "chat" };
        l.ready = true;
        Post(l);
    }
    void WhisperFromNpc(const std::string& a_who, const std::string& a_text)   // 2.8.5: e.g. Meetings status whisper
    {
        if (a_who.empty() || a_text.empty()) return;
        Line l{ a_who, a_text, false, GroupOf(a_who), a_who, {} };
        l.ready = true;
        Post(l);
    }
    std::vector<Walker> Walkers()
    {
        std::vector<Walker> out;
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_roster) {
            if (m.group == "divine" || g_dead.contains(Util::Lower(m.name))) continue;
            Walker w{ m.name, m.role, m.group, m.base, m.ref };
            if (!w.base) {
                if (const auto it = g_uniqueByName.find(Util::Lower(m.name)); it != g_uniqueByName.end()) w.base = it->second;
            }
            out.push_back(std::move(w));
        }
        return out;
    }
    std::vector<std::string> Shoppers()
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_roster) {
            if (m.group != "divine" && !g_dead.contains(Util::Lower(m.name)) && !AwayWhy(m)) out.push_back(m.name);
        }
        return out;
    }
    json DealWindow()
    {
        const auto side = Config::Get("dcSide");
        return { { "on", Flag("dcOn") && Flag("dcPop") }, { "sell", Flag("dcOn") && Flag("dcSell") }, { "key", Menu::KeyName(static_cast<std::uint32_t>(Config::OpenKey())) }, { "side", side.is_string() ? side.get<std::string>() : std::string("drag") }, { "pos", Config::Get("dcPos") } };
    }
    std::vector<std::string> MetNames()
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_met) out.push_back(m.name);
        return out;
    }
    Trader TraderOf(const std::string& a_name)
    {
        Trader out;
        if (!g_vendorRefsBuilt) FindVendorRefs();
        for (const auto& v : g_vendors) {
            if (Util::Lower(v.name) != Util::Lower(a_name)) continue;
            if (const auto it = g_vendorRefs.find(v.base); !out.ref && it != g_vendorRefs.end()) out.ref = it->second;
            if (out.skill.empty() && v.skill >= 0) {
                out.skill = kSkillNames[v.skill];
                out.skillIdx = v.skill;
                out.maxLevel = v.maxLevel;
            }
        }
        if (!out.ref) out.ref = Who(a_name).ref;
        return out;
    }
    RE::FormID ActorRefOf(const std::string& a_name)
    {
        if (const auto found = FindActor(a_name); found && found->second) return found->second;
        return Who(a_name).ref;
    }
    RE::TESObjectREFR* ChestOf(const std::string& a_merchant)
    {
        for (const auto& v : g_vendors) {
            if (v.faction && Util::Lower(v.name) == Util::Lower(a_merchant)) return v.faction->vendorData.merchantContainer;
        }
        return nullptr;
    }
    void Give(const std::string& a_who, int a_renown)
    {
        std::scoped_lock lock(g_lock);
        GiveRenown(a_who, a_renown);
    }
    void Announce(const std::vector<std::string>& a_about, const std::string& a_text, bool a_talk)
    {
        if (!On() || a_text.empty()) return;
        Line l{ "", a_text, false, "", "", "news" };
        l.subjects = a_about;
        ::Post(l);
        if (a_talk) AddEvent(a_text);
    }

    json FlareStatus()
    {
        json out;
        std::scoped_lock lock(g_lock);
        const int renown = Flare::Renown(""), standing = PlayerStanding(), tier = PlayerTier();
        out["renown"] = renown;
        out["standing"] = standing;
        out["tier"] = tier;
        out["title"] = Flare::TierName(tier);
        out["next"] = Flare::NextNeed(renown + standing);
        out["ladder"] = Flare::Ladder();
        out["hype"] = HypeState();
        out["fx"] = Flare::FxNames(tier);
        const auto catalog = Flare::BadgeCatalog();
        json badges = json::array();
        for (const auto& b : g_playerBadges) badges.push_back(catalog.contains(b) ? catalog[b].value("label", b) : b);
        out["badges"] = badges;
        json top = json::array();
        for (const auto& [name, points] : Flare::Top(12)) {
            if (name.empty()) continue;
            const auto* m = MemberOf(name);
            const int st = m ? StandingOf(*m) : 0, tierNow = m ? TierOfMember(*m) : std::min(Flare::Tier(points), Flare::kMortalCap);
            std::string badge;
            if (m) {
                const auto id = BadgeFor(*m);
                badge = id.empty() ? "" : catalog.contains(id) ? catalog[id].value("label", id) : id;
            }
            top.push_back({ { "name", m ? m->name : name }, { "renown", points }, { "standing", st }, { "tier", std::to_string(tierNow) + " " + Flare::TierName(tierNow) },
                { "badge", badge } });
        }
        out["top"] = top;
        return out;
    }

    // ---- whispers ------------------------------------------------------------------------------------------------
    void PlayerWhispers(const std::string& a_to, const std::string& a_text)
    {
        auto to = Util::Trim(a_to);
        const auto text = Util::Trim(a_text);
        if (to.empty() || text.empty()) return;
        if (!On()) {
            Chat::System("World chat is off (SKSE Menu Framework: Oculory > World chat).");
            return;
        }
        to = ResolveName(to);
        if (Curses::Id({}) == "wrong-recipient") {   // 2.4.0: Mephala's: somebody else gets it
            std::string other;
            {
                std::scoped_lock lock(g_lock);
                for (int i = 0; i < 12 && other.empty() && !g_roster.empty(); ++i) {
                    const auto& m = g_roster[static_cast<std::size_t>(Rand(0.0f, static_cast<float>(g_roster.size()) - 0.01f))];
                    if (m.group != "divine" && Util::Lower(m.name) != Util::Lower(to) && !g_dead.contains(Util::Lower(m.name))) other = m.name;
                }
            }
            if (!other.empty()) Chat::System("Mephala sent it to " + other + " instead of " + to + "."), to = other;
        }
        const auto key = Util::Lower(to);
        if (key == Util::Lower(Util::PlayerName())) {
            Chat::System("You can't whisper yourself.");
            return;
        }
        bool dead = false;
        {
            std::scoped_lock lock(g_lock);
            dead = g_dead.contains(key);
        }
        if (dead) {   // WoW's answer for a name that is not online
            Chat::System("No player named '" + to + "' is currently playing.");
            return;
        }
        if (NameSet("wcRemoved").contains(key)) {
            Chat::System("You are ignoring " + to + ". Unignore them to whisper.");
            return;
        }
        const Line whisper{ Util::PlayerName(), text, true, GroupOf(to), to };
        Post(whisper);
        Notices::Answered(to, 0);   // 2.7.1: what they whispered is read
        logger::debug("World chat: you whispered {} ({} chars)", to, text.size());
        if (!Available()) {
            Chat::System("World chat needs SkyrimNet: nobody can answer.");
            return;
        }
        Sandbox::Touch(to);
        std::scoped_lock lock(g_lock);
        for (auto& w : g_whisperQueue) {
            if (Util::Lower(w.to) == key) {   // quick lines to the same person are answered together
                w.text += "\n" + text;
                w.at = Clock::now();
                return;
            }
        }
        g_whisperQueue.push_back({ to, text, Clock::now() });
    }

    void WhisperCommand(const std::string& a_rest)
    {
        const auto rest = Util::Trim(a_rest);
        const auto lower = Util::Lower(rest);
        std::string best;
        {
            std::scoped_lock lock(g_lock);
            for (const auto& m : g_roster) {
                const auto n = Util::Lower(m.name);
                if (n.size() > best.size() && lower.starts_with(n) && (lower.size() == n.size() || lower[n.size()] == ' ')) best = m.name;
            }
        }
        if (best.empty()) best = rest.substr(0, rest.find(' '));
        const auto text = rest.size() > best.size() ? rest.substr(best.size()) : std::string{};
        if (Util::Trim(text).empty()) {
            Chat::System("Whisper whom? /w Name message");
            return;
        }
        PlayerWhispers(best, text);
    }

    void Reply(const std::string& a_text)
    {
        std::string to;
        {
            std::scoped_lock lock(g_lock);
            to = g_lastWhisperFrom;
        }
        if (to.empty()) {
            Chat::System("Nobody has whispered to you yet.");
            return;
        }
        PlayerWhispers(to, a_text);
    }

    void Ignore(const std::string& a_name)
    {
        const auto name = Util::Trim(a_name);
        if (name.empty()) return;
        auto removed = Config::Get("wcRemoved");
        if (!removed.is_array()) removed = json::array();
        for (const auto& r : removed) {
            if (r.is_string() && Util::Lower(r.get<std::string>()) == Util::Lower(name)) return;
        }
        removed.push_back(name);
        Config::Set("wcRemoved", removed);
        Chat::System(name + " is now being ignored.");
        Util::RunOnGameThread([]() { RebuildRoster(); });
    }

    void Unignore(const std::string& a_name)
    {
        const auto name = Util::Trim(a_name);
        if (name.empty()) return;
        Restore(name);
        Chat::System(name + " is no longer being ignored.");
    }

    void OnSetting(const std::string& a_key)
    {
        if (a_key == "popFriend" || a_key == "popParty" || a_key == "noticeBadges") {   // 2.1.6
            Util::Task("Pop-ups and notices", []() {
                Friends::PushPage();
                Party::PushPage();
                Notices::Push(true);
            });
            return;
        }
        if (a_key == "worldChat" || a_key == "snSmart" || a_key == "wcAware" || a_key == "wcLore" || a_key == "wcFlare" || a_key == "wcReactions" || a_key == "wcNpcHype" || a_key == "sbFriends" ||
            a_key == "wcPictures" || a_key == "wcModernMemes" || a_key == "wcMemeTalk" || a_key == "wcMarks" || a_key == "cmOn" || a_key == "cmPages" || a_key == "wcSandboxCourt" || a_key == "wcTradeChannel") EnsureKnowledge();   // (and dlOn, ecOn, lgOn: Menu)
        if (a_key == "wcNsfw") Util::RunOnGameThread([]() { RebuildRoster(); });   // children leave or come back
        if (a_key == "worldChat" || a_key == "wcTitles" || a_key == "wcNpcWhispersBetween" || a_key == "wcBadges" || a_key == "wcFlare" ||
            a_key == "wcFlareFx" || a_key == "wcPanel" || a_key == "wcPanelSide" || a_key == "wcReactions" || a_key == "wcTradeChannel" || a_key == "wcTradeInWorld" || a_key.starts_with("dc") ||
            std::any_of(kShows.begin(), kShows.end(), [&](const auto& s) { return a_key == s.second; }))
            PushPage();
        // A new timer, but never later than the one already running (only switching one off puts it off): turning the
        // news down to 2 minutes should not wait out what was left of the old 8.
        const auto sooner = [](Clock::time_point& a_next, void (*a_schedule)()) {
            const auto before = a_next;
            a_schedule();
            if (a_next != Clock::time_point::max() && before > Clock::now() && before < a_next) a_next = before;
        };
        if (a_key == "wcAmbientMinutes") {
            std::scoped_lock lock(g_lock);
            sooner(g_nextAmbient, ScheduleAmbient);
        }
        if (a_key == "wcAds" || a_key == "wcAdMinutes") {
            std::scoped_lock lock(g_lock);
            sooner(g_nextAd, ScheduleAd);
        }
        if (a_key == "wcNews" || a_key == "wcNewsMinutes") {
            std::scoped_lock lock(g_lock);
            sooner(g_nextNews, ScheduleNews);
        }
        if (a_key == "wcDivineComments" || a_key == "wcDivineMinutes" || a_key == "wcDivines") {
            std::scoped_lock lock(g_lock);
            sooner(g_nextDivine, ScheduleDivine);
        }
        if (a_key == "wcNpcWhispers" || a_key == "wcNpcWhispersBetween" || a_key == "wcNpcWhisperMinutes") {
            std::scoped_lock lock(g_lock);
            sooner(g_nextNpcWhisper, ScheduleNpcWhisper);
        }
        Util::RunOnGameThread([]() { RebuildRoster(); });
    }

    std::vector<RosterRow> Roster()
    {
        std::vector<RosterRow> out;
        const auto catalog = Flare::BadgeCatalog();
        std::scoped_lock lock(g_lock);
        for (const auto& m : g_roster) {
            RosterRow row{ m.name, m.role, m.group };
            row.flare = TierOfMember(m);
            row.base = m.base;
            if (const auto b = BadgeFor(m); !b.empty() && catalog.contains(b)) {
                row.badge = catalog[b].value("label", b);
                row.badgeColor = catalog[b].value("color", std::string{});
                row.badgeId = b;
            }
            out.push_back(std::move(row));
        }
        return out;
    }

    // 2.1.0: how the World post with this picture went (a short's still): likes, dislikes and boosts, while the post is
    // still in the log. nullopt: no such post (yet, or any more).
    std::optional<PostScore> PictureScore(const std::string& a_file)
    {
        if (a_file.empty()) return std::nullopt;
        std::string shortNeedle;
        if (a_file.starts_with("short_") && a_file.ends_with(".jpg") && a_file.size() > 10) {
            shortNeedle = "skyrim.net/skytube/" + Util::Lower(a_file.substr(6, a_file.size() - 10));
        }
        std::scoped_lock lock(g_lock);
        for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
            const bool matchPic = it->pic == a_file || std::find(it->more.begin(), it->more.end(), a_file) != it->more.end();
            const bool matchLink = !shortNeedle.empty() && Util::Lower(it->text).find(shortNeedle) != std::string::npos;
            if (!matchPic && !matchLink) continue;
            PostScore s;
            s.likes = it->likes, s.dislikes = it->dislikes;
            for (const int b : it->boosts) s.boosts += b;
            return s;
        }
        return std::nullopt;
    }

    namespace
    {
        FeedPost AsFeed(const Line& a_l)   // lock held
        {
            FeedPost p;
            p.id = a_l.id, p.who = a_l.who, p.player = a_l.player, p.type = a_l.type.empty() ? std::string("chat") : a_l.type;
            p.text = a_l.text.empty() ? a_l.cap : a_l.text;
            p.pic = a_l.pic.empty() && !a_l.more.empty() ? a_l.more.front() : a_l.pic;
            p.ms = a_l.ms, p.likes = a_l.likes, p.dislikes = a_l.dislikes;
            for (const int b : a_l.boosts) p.boosts += b;
            for (const auto& r : a_l.reacts) {
                if (r.emoji.empty() || r.emoji == "👍" || r.emoji == "👎") continue;   // likes and dislikes are counted
                const auto e = std::find_if(p.emoji.begin(), p.emoji.end(), [&](const auto& x) { return x.first == r.emoji; });
                if (e != p.emoji.end()) ++e->second;
                else p.emoji.emplace_back(r.emoji, 1);
            }
            if (a_l.re) p.reWho = a_l.reWho, p.reText = a_l.reText.empty() ? std::string("a picture") : a_l.reText;
            return p;
        }
    }

    std::vector<FeedPost> Recent(std::size_t a_max)
    {
        std::vector<FeedPost> out;
        std::scoped_lock lock(g_lock);
        for (auto it = g_log.rbegin(); it != g_log.rend() && out.size() < a_max; ++it) {
            if (it->type == "system") continue;   // "X left the channel." and the like
            auto p = AsFeed(*it);
            if (!p.text.empty() || !p.pic.empty()) out.push_back(std::move(p));
        }
        return out;
    }

    // 2.1.5: one post of the log by its number, as Recent gives them (a reaction's post on a live screen)
    std::optional<FeedPost> PostById(std::uint32_t a_id)
    {
        if (!a_id) return std::nullopt;
        std::scoped_lock lock(g_lock);
        for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) {
            if (it->id == a_id) return AsFeed(*it);
        }
        return std::nullopt;
    }

    void OnDevice(const std::string& a_name, const std::string& a_doing, float a_seconds)
    {
        if (a_name.empty()) return;
        std::scoped_lock lock(g_onDeviceLock);
        if (a_doing.empty() || a_seconds <= 0.0f) {
            g_onDevice.erase(a_name);
            return;
        }
        g_onDevice[a_name] = { a_doing, std::chrono::steady_clock::now() +
                                            std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(a_seconds)) };
    }

    WhoInfo Who(const std::string& a_name)
    {
        WhoInfo out;
        const auto key = Util::Lower(a_name);
        const auto catalog = Flare::BadgeCatalog();
        std::scoped_lock lock(g_lock);
        for (const auto& f : g_followers) {
            if (Util::Lower(f.name) == key) out.base = f.base, out.ref = f.ref;
        }
        for (const auto& [n, ref] : g_nearbyRefs) {
            if (!out.ref && ref && Util::Lower(n) == key) out.ref = ref;
        }
        if (const auto* m = MemberOf(a_name)) {
            if (!out.base) out.base = m->base;
            out.badge = BadgeFor(*m);
            if (!out.badge.empty()) out.badgeLabel = catalog.contains(out.badge) ? catalog[out.badge].value("label", out.badge) : out.badge;
        }
        if (!out.base) {
            if (const auto it = g_uniqueByName.find(key); it != g_uniqueByName.end()) out.base = it->second;
        }
        return out;
    }

    json Shows()
    {
        json out = json::object();
        for (const auto& [id, key] : kShows) out[id] = Flag(key);
        return out;
    }
    void SetShow(const std::string& a_id, bool a_on)
    {
        for (const auto& [id, key] : kShows) {
            if (a_id != id) continue;
            Config::Set(key, a_on);
            logger::info("Config: {} set to {} (the box's gear page)", key, a_on);
            OnSetting(key);
        }
    }

    void Notice(const std::string& a_text)
    {
        if (!On() || a_text.empty()) return;
        Post(Line{ "", a_text, false, "", "", "system" });
    }

    std::vector<std::pair<std::string, std::string>> PlayerTies(std::size_t a_max)
    {
        std::vector<std::pair<std::string, std::string>> out;
        const auto playerName = Util::PlayerName();
        const auto player = Util::Lower(playerName);
        std::scoped_lock lock(g_lock);
        const auto add = [&](const std::string& a_name, const std::string& a_why) {
            const auto key = Util::Lower(a_name);
            if (a_name.empty() || key == player || out.size() >= a_max || g_dead.contains(key)) return;
            if (const auto* m = MemberOf(a_name); !m || m->group == "divine") return;
            if (std::any_of(out.begin(), out.end(), [&](const auto& o) { return Util::Lower(o.first) == key; })) return;
            out.emplace_back(a_name, a_why);
        };
        for (const auto& f : g_followers) add(f.name, "travels with " + playerName);
        for (const auto& w : g_whispers) {
            if (w.type != "npc" && !w.with.empty()) add(w.with, "whispered with " + playerName);
        }
        const auto start = g_log.size() > 40 ? g_log.size() - 40 : 0;
        for (std::size_t i = g_log.size(); i > start; --i) {
            const auto& l = g_log[i - 1];
            const auto low = Util::Lower(l.text);
            if (l.player) {
                for (const auto& m : g_roster) {
                    if (m.group != "divine" && Names(low, m.name)) add(m.name, playerName + " wrote to or about them in World");
                }
            } else if (!l.who.empty() && (Names(low, playerName) || Util::Lower(l.reWho) == player)) {
                add(l.who, "wrote to or about " + playerName + " in World");
            }
        }
        for (const auto& m : g_met) add(m.name, "has met " + playerName);
        return out;
    }

    std::vector<std::string> FollowerNames()
    {
        std::scoped_lock lock(g_lock);
        std::vector<std::string> out;
        for (const auto& f : g_followers) out.push_back(f.name);
        return out;
    }

    std::vector<std::string> Dead()
    {
        std::scoped_lock lock(g_lock);
        return { g_dead.begin(), g_dead.end() };
    }

    bool EmojiTaken(const std::string& a_code)   // 2.7.1
    {
        static constexpr const char* kPacks[] = { "mudcrab", "skeever", "horker", "chicken", "goat", "slaughterfish" };   // the Flare shop's (web/cosmetics.js)
        const auto same = [&](std::string_view a_c) { return a_c == a_code; };
        return std::any_of(std::begin(kSkyrimEmojis), std::end(kSkyrimEmojis), [&](const auto& e) { return same(e.first); }) ||
               std::any_of(std::begin(kFlareEmojis), std::end(kFlareEmojis), same) || std::any_of(std::begin(kPacks), std::end(kPacks), same);
    }
    void EmojiGone(const std::string& a_code)
    {
        const auto emoji = ":" + a_code + ":";
        std::vector<json> states;
        {
            std::scoped_lock lock(g_lock);
            std::erase_if(g_reactQueue, [&](const QueuedReaction& r) { return r.emoji == emoji; });
            for (auto& l : g_log) {
                bool any = false;
                for (auto& r : l.reacts) {
                    if (r.emoji != emoji) continue;
                    any = true;   // the like or the dislike it was stays, by the plain sign
                    r.emoji = r.value > 0 ? std::string(kLikeEmoji) : r.value < 0 ? std::string(kDislikeEmoji) : std::string{};
                }
                if (!any) continue;
                std::erase_if(l.reacts, [](const Line::React& r) { return r.emoji.empty(); });
                states.push_back(ReactState(l));
            }
        }
        if (auto* host = Hosts::Get()) for (const auto& s : states) host->Call("cbReact", Util::Dump(s));
    }
    std::string LanesNote()   // 2.7.0
    {
        std::scoped_lock lock(g_lock);
        const auto& l = g_lanes;
        const int all = l.you + l.alone + l.talks;
        if (!all) return "No turn yet this session.";
        return std::format("This session: {} turns for you, {} talks with {} messages and {} other things along, {} turns for one message, {} reactions. {:.1f} messages a turn.", l.you, l.talks, l.lines, l.along, l.alone, l.reactions,
            static_cast<double>(l.lines + l.along + l.alone + l.you) / all);
    }
    std::string MenuNote()
    {
        std::scoped_lock lock(g_lock);
        return g_menuNote;
    }

    void Add(const std::string& a_name)
    {
        const auto name = Util::Trim(a_name);
        if (name.empty()) return;
        auto added = Config::Get("wcAdded");
        if (!added.is_array()) added = json::array();
        for (const auto& a : added) {
            if (a.is_string() && Util::Lower(a.get<std::string>()) == Util::Lower(name)) return;
        }
        added.push_back(name);
        Config::Set("wcAdded", added);
        auto removed = Config::Get("wcRemoved");
        if (removed.is_array()) {
            json kept = json::array();
            for (const auto& r : removed) {
                if (!(r.is_string() && Util::Lower(r.get<std::string>()) == Util::Lower(name))) kept.push_back(r);
            }
            Config::Set("wcRemoved", kept);
        }
        {
            std::scoped_lock lock(g_lock);
            g_dead.erase(Util::Lower(name));
            g_menuNote = name + " joined the World channel.";
        }
        Util::RunOnGameThread([]() { RebuildRoster(); });
    }

    void AddCrosshair()
    {
        Util::RunOnGameThread([]() {
            std::string note = "Nobody under the crosshair.";
            if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
                if (auto ref = pick->GetActiveTarget().get(); ref) {
                    if (auto* actor = ref->As<RE::Actor>(); actor && !actor->IsPlayerRef()) {
                        if (const char* name = actor->GetName(); name && *name) {
                            Add(Util::GameText(name));
                            return;
                        }
                    }
                }
            }
            std::scoped_lock lock(g_lock);
            g_menuNote = note;
        });
    }

    void Remove(const std::string& a_name)
    {
        auto removed = Config::Get("wcRemoved");
        if (!removed.is_array()) removed = json::array();
        removed.push_back(a_name);
        Config::Set("wcRemoved", removed);
        auto added = Config::Get("wcAdded");
        if (added.is_array()) {
            json kept = json::array();
            for (const auto& a : added) {
                if (!(a.is_string() && Util::Lower(a.get<std::string>()) == Util::Lower(a_name))) kept.push_back(a);
            }
            Config::Set("wcAdded", kept);
        }
        Util::RunOnGameThread([]() { RebuildRoster(); });
    }

    void Restore(const std::string& a_name)
    {
        auto removed = Config::Get("wcRemoved");
        if (!removed.is_array()) return;
        json kept = json::array();
        for (const auto& r : removed) {
            if (!(r.is_string() && Util::Lower(r.get<std::string>()) == Util::Lower(a_name))) kept.push_back(r);
        }
        Config::Set("wcRemoved", kept);
        Util::RunOnGameThread([]() { RebuildRoster(); });
    }

    void ClearDead()
    {
        {
            std::scoped_lock lock(g_lock);
            g_dead.clear();
        }
        Util::RunOnGameThread([]() { RebuildRoster(); });
    }

    // ---- 2.1.4: play sessions in step with SkyrimNet's history ---------------------------------------------------------
    // World chat is kept with the save; SkyrimNet keeps its history (events, memories, diaries) in its own database, as it
    // happens. Load an older save and SkyrimNet asks whether to keep what came after it or clear it. Cleared: both are
    // as the save has it. Kept: SkyrimNet's people remember what was posted, who befriended whom, who met whom after
    // the save, and World chat would not. So Oculory keeps a journal of each playthrough (by SkyrimNet's save ID) beside
    // its logs, written every couple of minutes and at each save, and once SkyrimNet has kept the future after a load,
    // World chat's people's side is read back from it (its log, the NPCs' own posts, whispers, the NPCs met, who knows
    // whom, SkyBook friends): the chat is again what SkyrimNet remembers. While SkyrimNet's check is under way the
    // journal isn't written over. (snSync, snJournalMinutes)
    // 2.1.4: playthroughs and their saves, Oculory's own (SkyrimNet or not). A playthrough has an ID kept with every save
    // of it (a new game makes one; a save from before 2.1.4 gets one from its character, so its saves stay together);
    // each save is a numbered save point that says which one it continues from, so a playthrough's branches (an older
    // save loaded and played on) are told apart. Both go in the journal's index (<id>.saves.json, beside the journal),
    // with the save's name as the game gives it. The journal is by playthrough too.
    namespace
    {
        std::string g_playthrough;                  // under g_journalMx
        int g_saveSeq = 0, g_saveFrom = 0, g_maxSeq = 0, g_knownSaves = 0;
        std::string g_saveName, g_loadName;
        std::chrono::steady_clock::time_point g_saveNameAt{}, g_savedAt{};
        double g_loadedDays = -1.0;                 // game days when the loaded save was made (-1 not known)
        std::atomic<int> g_syncPhase{ 0 };          // 1: a save was loaded, SkyrimNet's timeline check isn't done yet
        Clock::time_point g_syncSince{}, g_nextJournal{}, g_nextSyncPoll{};
        std::mutex g_journalMx;
        std::string g_syncNote;                     // what the last load did (the menu), under g_journalMx

        double GameDaysNow()
        {
            auto* cal = RE::Calendar::GetSingleton();
            return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
        }
        std::filesystem::path JournalPath(const std::string& a_id)
        {
            std::string safe;
            for (const char c : a_id) {
                if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') safe += c;
            }
            if (safe.empty()) return {};
            auto dir = SKSE::log::log_directory();
            if (!dir) return {};
            return *dir / "Oculory" / "sessions" / (safe.substr(0, 80) + ".json");
        }
        std::string NewPlaythrough()
        {
            std::random_device rd;
            const auto t = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
            const std::uint64_t v = (static_cast<std::uint64_t>(rd()) << 32 ^ rd()) ^ t;
            return std::format("p{:016x}", v);
        }
        // A save from before 2.1.4: an ID from its character (name, race, sex), the same for all of that character's saves
        std::string LegacyPlaythrough()
        {
            std::string key = Util::PlayerName();
            if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
                if (auto* base = pc->GetActorBase()) key += std::format("|{:08X}|{}", base->GetRace() ? base->GetRace()->GetFormID() : 0u, static_cast<int>(base->GetSex()));
            }
            std::uint64_t h = 1469598103934665603ull;
            for (const unsigned char c : key) h = (h ^ c) * 1099511628211ull;
            return std::format("c{:016x}", h);
        }
        std::filesystem::path IndexPath(const std::string& a_id)
        {
            auto p = JournalPath(a_id);
            if (p.empty()) return {};
            p.replace_filename(p.stem().wstring() + L".saves.json");
            return p;
        }
        json ReadIndex(const std::filesystem::path& a_path)   // g_journalMx held
        {
            std::ifstream f(a_path, std::ios::binary);
            if (!f) return json{ { "saves", json::array() } };
            std::stringstream ss;
            ss << f.rdbuf();
            try {
                auto j = json::parse(ss.str());
                if (j.is_object() && j.contains("saves") && j["saves"].is_array()) return j;
            } catch (...) {}
            return json{ { "saves", json::array() } };
        }
        void WriteFile(const std::filesystem::path& a_path, const std::string& a_text)   // g_journalMx held
        {
            std::error_code ec;
            std::filesystem::create_directories(a_path.parent_path(), ec);
            auto tmp = a_path;
            tmp += L".tmp";
            {
                std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
                if (!f) return;
                f.write(a_text.data(), static_cast<std::streamsize>(a_text.size()));
                if (!f) return;
            }
            std::filesystem::rename(tmp, a_path, ec);
            if (ec) {   // a rename onto a file in use: copy over it
                std::filesystem::copy_file(tmp, a_path, std::filesystem::copy_options::overwrite_existing, ec);
                std::filesystem::remove(tmp, ec);
            }
        }

        void SyncNote(const std::string& a_note)
        {
            std::scoped_lock lock(g_journalMx);
            g_syncNote = a_note;
        }
        // The journal written (on a worker). a_state: StateJson() and its "days". By Oculory's playthrough; SkyrimNet's save
        // ID beside it when there is one.
        void WriteJournal(json a_state, bool a_fromSave)
        {
            if (!Flag("snSync") || g_syncPhase.load() == 1) return;
            std::string id;
            {
                std::scoped_lock lock(g_journalMx);
                id = g_playthrough;
            }
            const auto path = JournalPath(id);
            if (path.empty()) return;
            a_state["playthrough"] = id;
            if (PublicGetSaveUniqueID && SkyNet::Available()) a_state["saveId"] = PublicGetSaveUniqueID();
            a_state["written"] = WallMs();
            a_state["fromSave"] = a_fromSave;
            Util::Spawn("Oculory: the play session's journal", [path, text = Util::Dump(a_state)]() {
                std::scoped_lock lock(g_journalMx);
                WriteFile(path, text);
            });
        }
    }

    // 2.1.4: World chat's state as the save keeps it (and the play session's journal). g_lock held.
    json StateJson()
    {
        json j;
        json log = json::array(), events = json::array(), met = json::array();
        for (const auto& l : g_log) {
            json e = { { "who", l.who }, { "text", l.text }, { "player", l.player }, { "group", l.group }, { "type", l.type } };
            if (!l.pic.empty()) {
                e["pic"] = l.pic;
                e["cap"] = l.cap;
                if (!l.more.empty()) e["more"] = l.more;
            }
            if (l.id) e["id"] = l.id;
            if (l.ms) e["ms"] = l.ms;
            if (l.at >= 0) e["at"] = l.at;
            if (l.edited) e["edited"] = true;
            if (l.deal) e["deal"] = l.deal;
            if (!l.lex.empty()) e["lex"] = l.lex;
            if (!l.subjects.empty()) e["subjects"] = l.subjects;
            if (!l.reacts.empty()) {
                json r = json::array();
                for (const auto& x : l.reacts) r.push_back({ x.name, x.value, x.emoji });
                e["reacts"] = r;
            }
            if (l.re) e["re"] = { l.re, l.reWho, l.reText, l.rePic, l.reWords };
            if (!l.boostedBy.empty()) {
                json b = json::array();
                for (const auto& [n, k] : l.boostedBy) b.push_back({ n, k });
                e["boosted"] = b;
            }
            log.push_back(std::move(e));
        }
        for (const auto& e : g_events) events.push_back(e);
        for (const auto& m : g_met) met.push_back({ { "name", m.name }, { "base", m.base } });
        json whispers = json::array();
        for (const auto& w : g_whispers) {
            whispers.push_back({ { "who", w.who }, { "text", w.text }, { "player", w.player }, { "group", w.group }, { "with", w.with },
                { "type", w.type }, { "ms", w.ms }, { "at", w.at }, { "deal", w.deal }, { "lex", w.lex } });   // "npc": between two NPCs
        }
        json questAds = json::array();
        for (const auto& [id, qa] : g_questAds) questAds.push_back({ { "quest", id }, { "count", qa.count } });
        json own = json::object();
        for (const auto& [name, posts] : g_own) {
            json list = json::array();
            for (const auto& a : posts) list.push_back({ a.day, a.type, a.text, a.at, a.post });
            if (!list.empty()) own[name] = std::move(list);
        }
        j = { { "own", own }, { "log", log }, { "events", events }, { "met", met }, { "dead", json(g_dead) }, { "whispers", whispers },
            { "lastWhisperFrom", g_lastWhisperFrom }, { "questAds", questAds }, { "renown", Flare::Save() },
            { "hype", Flare::SaveHype() }, { "received", Flare::SaveReceived() }, { "nextPost", g_nextPostId }, { "selfieSubjects", Selfies::Save() }, { "lastPhotos", Slate::SavePhotos() }, { "still", Slate::SaveStill() },
            { "undressed", Undress::Save() } };
        j["party"] = Party::Save();   // 2.0.0
        j["shop"] = Shop::Save();
        j["ledger"] = Ledger::Save();             // 2.3.0
        j["economy"] = Economy::Save();
        j["deals"] = Deals::Save();
        j["offers"] = Offers::Save();
        j["places"] = Whereabouts::Save();
        j["curses"] = Curses::Save();             // 2.4.0
        j["curseShow"] = CurseShow::Save();
        j["moderators"] = Moderators::Save();
        j["contests"] = Contests::Save();         // 2.5.0
        j["hall"] = Hall::Save();
        j["familiarity"] = Familiarity::Save();   // 2.1.4
        j["friends"] = Friends::Save();           // 2.1.4
        j["minds"] = Minds::Save();               // 2.7.0
        j["notices"] = Notices::Save();           // 2.7.1
        j["walls"] = Walls::Save();               // 2.5.0
        j["factions"] = Factions::Save();         // 2.8.4
        j["meetings"] = Meetings::Save();         // 2.8.5
        j["jobs"] = Jobs::Save();                 // 2.9.3
        j["store"] = Store::Save();               // 2.9.7
        j["box"] = Chat::Save();                  // 2.6.4
        return j;
    }

    void OnSave(SKSE::SerializationInterface* a_intfc)
    {
        json j;
        {
            std::scoped_lock lock(g_lock);
            j = StateJson();
            j["days"] = GameDaysNow();   // 2.1.4: when it was saved (the play session's journal is newer than this, or not)
        }
        {   // 2.1.4: this save's point in its playthrough, numbered after every one known, from the point it continues
            std::scoped_lock lock(g_journalMx);
            if (g_playthrough.empty()) g_playthrough = NewPlaythrough();
            const int seq = std::max(g_saveSeq, g_maxSeq) + 1;
            // the game's name for the save, when its message came just before (else it is filled in when it comes)
            const bool named = !g_saveName.empty() && std::chrono::steady_clock::now() - g_saveNameAt < std::chrono::seconds(5);
            const json point = { { "seq", seq }, { "from", g_saveSeq }, { "days", j["days"] }, { "ms", WallMs() }, { "name", named ? g_saveName : std::string{} } };
            g_saveName.clear();
            g_savedAt = std::chrono::steady_clock::now();
            j["playthrough"] = g_playthrough;
            j["save"] = point;
            g_saveFrom = g_saveSeq;
            g_saveSeq = g_maxSeq = seq;
            ++g_knownSaves;
            Util::Spawn("Oculory: the playthrough's saves", [path = IndexPath(g_playthrough), id = g_playthrough, point]() {
                std::scoped_lock lock(g_journalMx);
                if (path.empty()) return;
                auto index = ReadIndex(path);
                index["playthrough"] = id;
                index["saves"].push_back(point);
                while (index["saves"].size() > 500) index["saves"].erase(index["saves"].begin());
                WriteFile(path, Util::Dump(index, 1));
            });
        }
        WriteJournal(j, true);   // 2.1.4
        const auto text = Util::Dump(j);
        if (!a_intfc->OpenRecord(kRecord, kRecordVersion)) return;
        const auto size = static_cast<std::uint32_t>(text.size());
        a_intfc->WriteRecordData(size);
        a_intfc->WriteRecordData(text.data(), size);
    }

    // 2.1.4: the people's side of World chat read back: its log, the NPCs' own posts, events, the NPCs met, whispers.
    // From the save (FormIDs through its resolver) or the play session's journal. g_lock held.
    void ReadSocial(const json& j, const std::function<bool(RE::FormID, RE::FormID&)>& a_resolve)
    {
        g_log.clear();
        for (const auto& l : j.value("log", json::array())) {
            Line line{ l.value("who", std::string{}), l.value("text", std::string{}), l.value("player", false), l.value("group", std::string{}),
                "", l.value("type", std::string{}), l.value("pic", std::string{}) };
            if (!line.pic.empty() && !Util::IsPictureFile(line.pic)) line.pic.clear();   // only files in the pictures folder
            line.pic = Eyes::Where(line.pic);   // 2.6.1
            if (!line.pic.empty()) {   // before 1.12.0 a picture's text was its caption
                if (l.contains("cap")) line.cap = l.value("cap", std::string{});
                else if (line.text != kNoCaption) line.cap = std::exchange(line.text, std::string{});
                if (line.text == kNoCaption) line.text.clear();
                for (const auto& m : l.value("more", json::array())) {   // more pictures in the post (1.15.0)
                    if (m.is_string() && Util::IsPictureFile(m.get<std::string>())) line.more.push_back(Eyes::Where(m.get<std::string>()));
                }
            }
            line.id = l.value("id", 0u);
            line.ms = l.value("ms", static_cast<std::int64_t>(0));   // 2.0.4
            line.at = l.value("at", -1.0);   // 2.6.5
            line.edited = l.value("edited", false);   // 2.6.6
            line.deal = l.value("deal", 0u);
            line.lex = l.value("lex", std::string{});
            for (const auto& s : l.value("subjects", json::array())) {
                if (s.is_string()) line.subjects.push_back(s.get<std::string>());
            }
            for (const auto& r : l.value("reacts", json::array())) {   // counts follow from who gave them
                if (!r.is_array() || r.size() < 2 || !r[0].is_string() || !r[1].is_number_integer()) continue;
                const int raw = r[1].get<int>();
                std::string emoji = r.size() > 2 && r[2].is_string() ? r[2].get<std::string>() : std::string{};
                if (emoji.starts_with(":")) {   // 2.7.1: one of yours counts as it did then; deleted since, or no reaction any more: a like or a dislike it stays
                    if (const auto own = Emojis::Of(emoji)) {
                        line.reacts.push_back({ r[0].get<std::string>(), std::clamp(raw, -1, 1), own->emoji });
                        if (raw > 0) ++line.likes;
                        else if (raw < 0) ++line.dislikes;
                        continue;
                    }
                    if (raw == 0) continue;
                }
                if (emoji.empty() || !EmojiValue(emoji)) emoji = std::string(raw > 0 ? kLikeEmoji : raw < 0 ? kDislikeEmoji : kLikeEmoji);   // before 1.13.0
                const int v = EmojiValue(emoji).value_or(0);
                line.reacts.push_back({ r[0].get<std::string>(), v, emoji });
                if (v > 0) ++line.likes;
                else if (v < 0) ++line.dislikes;
            }
            if (const auto re = l.find("re"); re != l.end() && re->is_array() && re->size() == 4 && (*re)[0].is_number_unsigned()) {
                line.re = (*re)[0].get<std::uint32_t>();
                line.reWho = (*re)[1].is_string() ? (*re)[1].get<std::string>() : std::string{};
                line.reText = (*re)[2].is_string() ? (*re)[2].get<std::string>() : std::string{};
                line.rePic = (*re)[3].is_string() ? (*re)[3].get<std::string>() : std::string{};
                if (re->size() > 4 && (*re)[4].is_string()) line.reWords = (*re)[4].get<std::string>();
            }
            for (const auto& b : l.value("boosted", json::array())) {
                if (!b.is_array() || b.size() != 2 || !b[0].is_string() || !b[1].is_number_integer()) continue;
                const int k = std::clamp(b[1].get<int>(), 0, Flare::BoostCount() - 1);
                line.boostedBy.emplace_back(b[0].get<std::string>(), k);
                ++line.boosts[k];
            }
            g_log.push_back(std::move(line));
        }
        g_nextPostId = std::max<std::uint32_t>(j.value("nextPost", 1u), 1u);
        for (const auto& l : g_log) g_nextPostId = std::max(g_nextPostId, l.id + 1);
        g_reactedUpTo = g_nextPostId - 1;   // the saved posts had their reactions; only new ones get a pass
        g_reactQueue.clear();
        g_events.clear();
        for (const auto& e : j.value("events", json::array())) {
            if (e.is_string()) g_events.push_back(e.get<std::string>());
        }
        g_met.clear();
        for (const auto& m : j.value("met", json::array())) {
            RE::FormID base = m.value("base", 0u), resolved = 0;
            if (base && !a_resolve(base, resolved)) resolved = 0;
            g_met.push_back({ m.value("name", std::string{}), "someone " + Util::PlayerName() + " has met", "met", resolved });
        }
        g_dead.clear();
        for (const auto& d : j.value("dead", json::array())) {
            if (d.is_string()) g_dead.insert(d.get<std::string>());
        }
        g_whispers.clear();
        for (const auto& w : j.value("whispers", json::array())) {
            Line l{ w.value("who", std::string{}), w.value("text", std::string{}), w.value("player", false), w.value("group", std::string{}),
                w.value("with", std::string{}), w.value("type", std::string{}) };
            l.ms = w.value("ms", static_cast<std::int64_t>(0));
            l.at = w.value("at", -1.0);
            l.deal = w.value("deal", 0u);
            l.lex = w.value("lex", std::string{});
            if (!l.with.empty()) g_whispers.push_back(std::move(l));
        }
        // 2.6.4: lines from before 2.0.4 have no time: a moment before the first one after them that has. (A single one, and
        // a save keeps up to a thousand, put every whisper of the save below all of its posts.)
        for (auto* all : { &g_log, &g_whispers }) {
            std::int64_t next = 0;
            for (const auto& l : *all) if (l.ms > 0 && (!next || l.ms < next)) next = l.ms;
            if (!next) next = WallMs();
            for (auto it = all->rbegin(); it != all->rend(); ++it) {
                if (it->ms <= 0) it->ms = std::max<std::int64_t>(1, next - 1);
                next = it->ms;
            }
        }
        g_lastWhisperFrom = j.value("lastWhisperFrom", std::string{});
        g_own.clear();
        if (const auto own = j.find("own"); own != j.end() && own->is_object()) {
            for (const auto& [name, list] : own->items()) {
                auto& d = g_own[name];
                for (const auto& a : list) {
                    if (a.is_array() && a.size() >= 3 && a[0].is_number_integer() && a[1].is_string() && a[2].is_string())
                        d.push_back({ a[0].get<int>(), a[1].get<std::string>(), a[2].get<std::string>(), a.size() > 3 && a[3].is_number() ? a[3].get<double>() : -1.0, a.size() > 4 && a[4].is_number_integer() ? a[4].get<std::uint64_t>() : 0u });
                }
                while (d.size() > kOwnKept) d.pop_front();
            }
        } else {   // a save from before 1.13.0: what the log still holds
            for (const auto& l : g_log) {
                if (l.who.empty() || l.player) continue;
                auto text = Readable(l);
                if (text.size() > 260) text = text.substr(0, 260) + "...";
                g_own[Util::Lower(l.who)].push_back({ GameDay(), l.type.empty() ? std::string("chat") : l.type, std::move(text) });
            }
        }
    }

    // 2.1.4: SkyrimNet kept what came after the loaded save: World chat's people's side read back from the journal, if
    // it is newer. Game thread.
    void RestoreJournal()
    {
        std::string id;
        {
            std::scoped_lock lock(g_journalMx);
            id = g_playthrough;
        }
        const auto path = JournalPath(id);
        json jj;
        const char* none = nullptr;   // (2.6.1: said once the lock is let go: SyncNote takes it too)
        {
            std::scoped_lock lock(g_journalMx);
            std::ifstream f(path, std::ios::binary);
            if (!f) {
                none = "SkyrimNet kept what came after this save; Oculory has no journal of it (written from 2.1.4 on).";
            } else {
                std::stringstream ss;
                ss << f.rdbuf();
                try { jj = json::parse(ss.str()); } catch (...) { none = "SkyrimNet kept what came after this save; Oculory's journal of it could not be read."; }
                if (!none && !jj.is_object()) none = "SkyrimNet kept what came after this save; Oculory's journal of it could not be read.";
            }
        }
        if (none) return SyncNote(none);
        const double days = jj.value("days", -1.0);
        if (jj.value("playthrough", std::string{}) != id || days < 0.0 || (g_loadedDays >= 0.0 && days <= g_loadedDays + 0.0005)) {
            SyncNote("SkyrimNet kept its history; World chat had nothing newer than the save.");
            return;
        }
        std::vector<Line> newer, whispered;
        {
            std::scoped_lock lock(g_lock);
            std::int64_t lastWhisper = 0;   // 2.6.4: the whispers of that time too
            for (const auto& l : g_whispers) lastWhisper = std::max(lastWhisper, l.ms);
            std::uint32_t maxId = 0;
            for (const auto& l : g_log) maxId = std::max(maxId, l.id);
            const auto dead = g_dead;   // whoever is alive in the loaded game stays alive
            ReadSocial(jj, [](RE::FormID a_id, RE::FormID& a_out) { a_out = a_id; return true; });
            g_dead = dead;
            for (const auto& l : g_log) {
                if (l.id > maxId) newer.push_back(l);
            }
            for (const auto& l : g_whispers) {
                if (l.ms > lastWhisper) whispered.push_back(l);
            }
            Selfies::Load(jj.value("selfieSubjects", json::object()));
            Familiarity::Load(jj.value("familiarity", json::array()));
            Friends::Load(jj.value("friends", json::object()));
            Minds::Load(jj.value("minds", json::object()));   // 2.7.0
            Walls::Load(jj.value("walls", json::object()));   // 2.5.0
        }
        const auto note = std::format("SkyrimNet kept what came after this save, and so did World chat: {} post(s) written then, who knows whom and SkyBook friends as they were ({:.1f} game day(s) on).",
            newer.size(), days - std::max(0.0, g_loadedDays));
        SyncNote(note);
        logger::info("World chat: {}", note);
        {
            Chat::Batch batch;
            Chat::Add(Chat::kWorld, "", "World chat as SkyrimNet remembers it: what was written after this save", "system", true, newer.empty() ? 0 : newer.front().ms ? newer.front().ms - 1 : 0);
            for (const auto& l : newer) Chat::Add(Chat::kWorld, l.who, l.text.empty() && !l.pic.empty() ? std::string(kNoCaption) : l.text, WorldTarget(l), true, l.ms);
            for (const auto& l : whispered) Chat::Add(Chat::kWhisper, WhisperSpeaker(l), l.text, WhisperTarget(l), true, l.ms);
        }
        PushPage();
        Friends::PushPage();
    }

    // 2.1.4: after a load, SkyrimNet's keep-or-clear check followed; the journal written now and then. Game thread.
    void KeepSessions(Clock::time_point a_now)
    {
        if (g_syncPhase.load() == 1) {
            if (a_now < g_nextSyncPoll) return;
            g_nextSyncPoll = a_now + 1s;
            if (!Flag("snSync") || !PublicGetTimelineState || !SkyNet::Available()) {
                g_syncPhase = 0;
                return;
            }
            const int st = PublicGetTimelineState();
            if (st == 1 && a_now - g_syncSince < 20min) return;          // SkyrimNet is asking, or clearing
            if (st == 0 && a_now - g_syncSince < 12s) return;            // its check may not have begun yet
            g_syncPhase = 0;
            if (st == 2) RestoreJournal();
            else if (st == 3) SyncNote("SkyrimNet cleared what came after this save; World chat is as the save has it.");
            else SyncNote("Nothing came after this save in SkyrimNet's history; World chat is as the save has it.");
            g_nextJournal = a_now + 20s;
            return;
        }
        if (a_now < g_nextJournal) return;
        const int minutes = static_cast<int>(std::clamp(Num("snJournalMinutes"), 1.0f, 30.0f));
        g_nextJournal = a_now + std::chrono::minutes(minutes);
        json st;
        {
            std::scoped_lock lock(g_lock);
            st = StateJson();
        }
        st["days"] = GameDaysNow();
        WriteJournal(std::move(st), false);
    }

    void NoteSaveName(const std::string& a_name, bool a_loading)
    {
        if (a_name.empty()) return;
        std::scoped_lock lock(g_journalMx);
        if (a_loading) {
            g_loadName = a_name;
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if (g_saveSeq && now - g_savedAt < std::chrono::seconds(5)) {   // the save is written already: its entry gets the name
            Util::Spawn("Oculory: a save's name", [path = IndexPath(g_playthrough), seq = g_saveSeq, a_name]() {
                std::scoped_lock lock(g_journalMx);
                if (path.empty()) return;
                auto index = ReadIndex(path);
                for (auto& e : index["saves"]) {
                    if (e.value("seq", 0) == seq && e.value("name", std::string{}).empty()) e["name"] = a_name;
                }
                WriteFile(path, Util::Dump(index, 1));
            });
            return;
        }
        g_saveName = a_name;
        g_saveNameAt = now;
    }

    std::string PlaythroughId()   // 2.5.0
    {
        std::scoped_lock lock(g_journalMx);
        if (g_playthrough.empty()) g_playthrough = NewPlaythrough();
        return g_playthrough;
    }
    std::string PlaythroughStatus()
    {
        std::scoped_lock lock(g_journalMx);
        if (g_playthrough.empty()) return {};
        std::string out = "Playthrough " + g_playthrough.substr(0, 9) + ": ";
        out += g_saveSeq ? std::format("at save point {}{}", g_saveSeq, g_saveFrom && g_saveFrom != g_saveSeq ? std::format(" (going on from {})", g_saveFrom) : std::string{})
                         : std::string("not saved yet");
        out += std::format(", {} save(s) known", g_knownSaves);
        if (!g_loadName.empty()) out += "; loaded from \"" + g_loadName + "\"";
        return out + ".";
    }

    std::string SyncStatus()
    {
        std::scoped_lock lock(g_journalMx);
        if (g_syncPhase.load() == 1) return "Waiting for SkyrimNet's check of this save (keep or clear what came after it)...";
        return g_syncNote;
    }

    void OnLoad(SKSE::SerializationInterface* a_intfc)
    {
        std::uint32_t type = 0, version = 0, length = 0;
        while (a_intfc->GetNextRecordInfo(type, version, length)) {
            if (type != kRecord || version != kRecordVersion) continue;
            std::uint32_t size = 0;
            if (!a_intfc->ReadRecordData(size) || size > 64 * 1024 * 1024) {   // (4 MB until 2.6.4)
                logger::warn("World chat: a record of {} bytes in the save is not read", size);
                continue;
            }
            std::string text(size, '\0');
            if (!a_intfc->ReadRecordData(text.data(), size)) continue;
            try {
                const auto j = json::parse(text);
                std::scoped_lock lock(g_lock);
                ReadSocial(j, [a_intfc](RE::FormID a_id, RE::FormID& a_out) { return a_intfc->ResolveFormID(a_id, a_out); });
                g_loadedDays = j.value("days", -1.0);   // 2.1.4: when the save was made
                {   // 2.1.4: its playthrough and save point (a save from before 2.1.4: its character's playthrough)
                    std::scoped_lock jlock(g_journalMx);
                    g_playthrough = j.value("playthrough", std::string{});
                    if (g_playthrough.empty()) g_playthrough = LegacyPlaythrough();
                    const auto point = j.value("save", json::object());
                    g_saveSeq = g_saveFrom = point.is_object() ? point.value("seq", 0) : 0;
                    const auto index = ReadIndex(IndexPath(g_playthrough));
                    g_maxSeq = g_saveSeq;
                    g_knownSaves = static_cast<int>(index["saves"].size());
                    for (const auto& e : index["saves"]) g_maxSeq = std::max(g_maxSeq, e.value("seq", 0));
                }
                g_syncPhase = 1;                         // 2.1.4: SkyrimNet's keep-or-clear check comes next
                g_syncSince = Clock::now();
                g_nextSyncPoll = {};
                Selfies::Load(j.value("selfieSubjects", json::object()));   // what each NPC has had a selfie with (1.15.0)
                Undress::Load(j.value("undressed", json::array()), a_intfc);
                Slate::LoadPhotos(j.value("lastPhotos", json::object()), a_intfc);
                Slate::LoadStill(j.value("still", json::array()));   // 2.0.0: anyone held when this was saved is let go   // each NPC's last picture on their device (1.17.0)   // saved with something off: back on once loaded (1.16.0)
                Flare::Load(j.value("renown", json::object()));
                Flare::LoadHype(j.value("hype", json::object()));
                Flare::LoadReceived(j.value("received", json::object()));
                Party::Load(j.value("party", json::object()));   // 2.0.0
                Shop::Load(j.value("shop", json::object()));
                Ledger::Load(j.value("ledger", json::object()));            // 2.3.0
                Economy::Load(j.value("economy", json::object()));
                Deals::Load(j.value("deals", json::object()));
                Offers::Load(j.value("offers", json::object()), a_intfc);
                Whereabouts::Load(j.value("places", json::object()));
                Curses::Load(j.value("curses", json::array()));   // 2.4.0
                CurseShow::Load(j.value("curseShow", json::array()));
                Moderators::Load(j.value("moderators", json::object()));
                Contests::Load(j.value("contests", json::object()));   // 2.5.0
                Hall::Load(j.value("hall", json::object()));
                Familiarity::Load(j.value("familiarity", json::array()));   // 2.1.4
                Friends::Load(j.value("friends", json::object()));          // 2.1.4
                Minds::Load(j.value("minds", json::object()));              // 2.7.0
                Notices::Load(j.value("notices", json::array()));           // 2.7.1
                Walls::Load(j.value("walls", json::object()));              // 2.5.0
                Factions::Load(j.value("factions", json::object()), a_intfc);   // 2.8.4
                Meetings::Load(j.value("meetings", json::object()), a_intfc);   // 2.8.5
                Jobs::Load(j.value("jobs", json::object()), a_intfc);           // 2.9.3
                Store::Load(j.value("store", json::object()), a_intfc);         // 2.9.7
                Chat::Load(j.value("box", json::array()));                  // 2.6.4
                g_questAds.clear();
                g_lfmTasks.clear();
                g_nextLfmId = 1;
                for (const auto& q : j.value("questAds", json::array())) {
                    RE::FormID id = q.value("quest", 0u), resolved = 0;
                    if (id && a_intfc->ResolveFormID(id, resolved) && resolved) g_questAds[resolved].count = q.value("count", 0);
                }
                logger::info("World chat: {} line(s), {} NPC(s) met and {} dead read from the save", g_log.size(), g_met.size(), g_dead.size());
            } catch (const std::exception& e) {
                logger::warn("World chat: the saved chat could not be read: {}", e.what());
            }
        }
    }

    void OnRevert(SKSE::SerializationInterface*)
    {
        g_syncPhase = 0;   // 2.1.4: a new game, or a save without World chat in it
        g_loadedDays = -1.0;
        {
            std::scoped_lock jlock(g_journalMx);
            g_playthrough = NewPlaythrough();   // a load right after this reads its own
            g_saveSeq = g_saveFrom = g_maxSeq = g_knownSaves = 0;
        }
        // 2.6.1: each by itself: one that fails is named in the log and does not keep the others from being cleared
        const auto clear = [](const char* a_what, auto a_do) { Util::Safely(a_what, a_do); };
        clear("Clearing: selfies", [] { Selfies::Revert(); });
        clear("Clearing: undressing", [] { Undress::Revert(); });
        clear("Clearing: the party", [] { Party::Clear(); });
        clear("Clearing: the shop", [] { Shop::Clear(); });
        clear("Clearing: the ledger", [] { Ledger::Clear(); });
        clear("Clearing: work", [] { Economy::Clear(); });
        clear("Clearing: deals", [] { Deals::Clear(); });
        clear("Clearing: offers", [] { Offers::Clear(); });
        clear("Clearing: whereabouts", [] { Whereabouts::Clear(); });
        clear("Clearing: curses", [] { Curses::Clear(); });
        clear("Clearing: moderators", [] { Moderators::Clear(); });
        clear("Clearing: the dragons' portraits", [] { Dragons::Clear(); });
        clear("Clearing: contests", [] { Contests::Clear(); });
        clear("Clearing: the Hall", [] { Hall::Clear(); });
        clear("Clearing: walls", [] { Walls::Clear(); });
        clear("Clearing: factions", [] { Factions::Clear(); });
        clear("Clearing: meetings", [] { Meetings::Clear(); });
        clear("Clearing: jobs", [] { Jobs::Clear(); });
        clear("Clearing: store", [] { Store::Clear(); });
        {
            std::scoped_lock held(g_lock);
            g_heldPosts.clear();
        }
        clear("Clearing: who knows whom", [] { Familiarity::Revert(); });
        clear("Clearing: friends", [] { Friends::Clear(); });
        clear("Clearing: what people have in mind", [] { Minds::Clear(); });
        std::scoped_lock lock(g_lock);
        g_log.clear();
        g_own.clear();
        g_events.clear();
        g_newEvents.clear();
        g_met.clear();
        g_dead.clear();
        g_burst.clear();
        g_questSeen.clear();
        g_whispers.clear();
        g_whisperQueue.clear();
        OcEvents::Forget(), SkyNet::ForgetHeard();   // 2.6.5
        g_lastWhisperFrom.clear();
        g_questAds.clear();
        g_lfmTasks.clear();
        g_nextLfmId = 1;
        g_nextPostId = 1;
        g_reactedUpTo = 0;
        g_reactQueue.clear();
        g_kills.clear();
        g_clearedSeen.clear();
        g_questsDone.clear();
        Flare::Clear();
    }

    void NotifyLfmDeal(std::uint32_t a_card)
    {
        if (!a_card) return;
        std::optional<LfmTask> hit;
        {
            std::scoped_lock lock(g_lock);
            for (auto& t : g_lfmTasks) {
                if (!t.done && t.dealCard == a_card) {
                    t.done = true;
                    hit = t;
                    break;
                }
            }
        }
        if (hit) {
            const auto qtyStr = hit->count > 1 ? std::format("{} {}", hit->count, hit->target) : hit->target;
            PayLfmReward(*hit, "delivered " + qtyStr, false);
        }
    }

    void NotifyLfmWall(const std::string& a_owner)
    {
        if (a_owner.empty()) return;
        const auto low = Util::Lower(a_owner);
        std::optional<LfmTask> hit;
        {
            std::scoped_lock lock(g_lock);
            for (auto& t : g_lfmTasks) {
                if (!t.done && t.kind == "skybook_wall" && Util::Lower(t.who) == low) {
                    t.done = true;
                    hit = t;
                    break;
                }
            }
        }
        if (hit) PayLfmReward(*hit, "wrote on " + hit->who + "'s SkyBook page", true);
    }
}
