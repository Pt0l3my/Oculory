#include "Oculory.h"

#include "PublicAPI.h"

#include <array>
#include <cmath>
#include <format>
#include <map>
#include <random>
#include <set>

#ifdef GetObject
#    undef GetObject   // <windows.h>'s, over BSScript::Variable::GetObject
#endif

// Selfie sessions (1.15.0). Eyes.cpp strikes the pose and takes each picture; this file decides
// who takes selfies, of what, and where they stand.
//
//  - Who and when: an NPC of the channel near the player who has had time to themselves: wcSelfieIdleSeconds (20) in an
//    idle or sandbox package without moving, sitting, talking, fighting or a weapon out; a follower when the player has
//    stood still that long too. A session is wcSelfiesPerSession (8, up to 25) selfies; sessions wcSelfiesSeconds (300) apart.
//  - Of what: a subject, found around them each time. Moments (a place just found or cleared, a wedding, the player in
//    beast form), trophies (a dragon, dragon priest, giant, boss or named foe just slain), the realms (Soul Cairn,
//    Forgotten Vale, Apocrypha, Sovngarde, Blackreach), famous places, landmarks (the Gildergreen, the Skyforge, word
//    walls, standing stones, Daedric shrines and statues, the Eye of Magnus...), people (notable NPCs, the player, a
//    friend, a dragon at peace), wildlife at a distance, the sky (aurora, sunrise, sunset, the moons), points of interest
//    in dungeons, and last common things (a forge, an alchemy lab). Landmarks are found by name and by the model's file
//    name, so mods that reuse the meshes count too.
//  - Each NPC remembers what they have had a selfie with (in the save): the same subject again only after
//    wcSelfieSubjectDays (7) game days. Common things count by kind (one forge covers every forge).
//  - Where they stand: they walk to it (Actor.PathToReference to a marker placed beside it: the game's own pathing,
//    no plugin file), at most ~20 m from where the session began and near the player, then turn their back to it so it
//    is behind them in the picture. Beside a person, the same way as them; under the sky, their back to the sun or the
//    aurora, the lens lower.
//  - Interrupted (a fight, a hit, a weapon out, sitting, a talk, the player walking off from a follower, a pose given
//    up), the session pauses with the selfies left; it resumes when they are free again and a subject they have not had
//    is in reach. Paused for 30 minutes, it ends.
//  - When a session ends, the descriptions are awaited and World chat gets a "selfies" turn: the NPC picks
//    wcPostPicsMin..wcPostPicsMax (1..3) of them for one post. Selfies taken where the resonance does not reach (the Soul
//    Cairn, Apocrypha, Sovngarde; wcNoSignal) wait until the player is back in Tamriel.

namespace
{
    using Clock = Util::PlayClock;   // 2.1.6: stands still while the game is paused
    using namespace std::chrono_literals;

    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_default, a_lo, a_hi);
    }
    bool On() { return Flag("wcSelfies", true) && Flag("wcPictures", true) && Config::Get("worldChat") != json(false); }

    RE::NiPoint3 Flat(RE::NiPoint3 a_v)
    {
        a_v.z = 0.0f;
        const float len = std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y);
        return len > 1e-3f ? RE::NiPoint3{ a_v.x / len, a_v.y / len, 0.0f } : RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
    }
    float YawOf(const RE::NiPoint3& a_dir) { return std::atan2(a_dir.x, a_dir.y); }   // Skyrim: 0 north (+y), clockwise
    float Dist2D(const RE::NiPoint3& a, const RE::NiPoint3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
    std::string NameOf(RE::TESObjectREFR* a_ref)
    {
        if (!a_ref) return {};
        const char* n = a_ref->GetDisplayFullName();
        if (!n || !*n) n = a_ref->GetName();
        return n && *n ? Util::GameText(n) : std::string{};
    }
    double GameDay()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    std::string Article(const std::string& a_name)   // "a troll", "an ice wraith"; a proper name stays
    {
        if (a_name.empty() || std::isupper(static_cast<unsigned char>(a_name[0]))) return a_name;
        return (std::string_view("aeiou").find(a_name[0]) != std::string_view::npos ? "an " : "a ") + a_name;
    }

    // ---- subjects -----------------------------------------------------------------------------------------------
    enum class Kind { Moment, Trophy, Realm, Place, Landmark, Person, Wildlife, Sky, Point, Common, Food };
    const char* KindName(Kind a_kind)
    {
        switch (a_kind) {
        case Kind::Moment: return "moment";
        case Kind::Trophy: return "trophy";
        case Kind::Realm: return "realm";
        case Kind::Place: return "place";
        case Kind::Landmark: return "landmark";
        case Kind::Person: return "person";
        case Kind::Wildlife: return "wildlife";
        case Kind::Food: return "food";
        case Kind::Sky: return "sky";
        case Kind::Point: return "point";
        default: return "common";
        }
    }

    struct Subject
    {
        std::string key, name, phrase;   // "landmark:gildergreen", "the Gildergreen", "with the Gildergreen behind them"
        Kind kind = Kind::Common;
        int score = 0;
        RE::ObjectRefHandle ref;         // what it is (none: where they are)
        RE::NiPoint3 at;
        float radius = 0.0f;
        bool walk = false;               // walk up to it
        bool back = false;               // their back to it
        float yaw = NAN;                 // a heading to turn to (the sky; beside a person)
        float tilt = 0.0f;
        bool kneel = false;
        RE::FormID with = 0;             // someone in the selfie with them
        float distance = 0.0f;
        bool photo = false;              // 1.17.0: a photo of it, not a selfie (decided when it is chosen)
        bool photoOnly = false;          // only ever a photo (a meal on the table)
    };

    // The realms: worldspace names. The resonance does not reach the first three (wcNoSignal).
    constexpr const char* kNoSignal[] = { "soul cairn", "apocrypha", "sovngarde" };
    constexpr const char* kRealms[] = { "soul cairn", "apocrypha", "sovngarde", "forgotten vale", "blackreach" };

    // Famous places, by the location's or the cell's name (lower case).
    constexpr const char* kPlaces[] = { "throat of the world", "high hrothgar", "sky haven temple", "ysgramor's tomb", "dragonsreach",
        "jorrvaskr", "college of winterhold", "the college of winterhold", "hall of the elements", "the arcanaeum", "arcanaeum", "the midden",
        "blue palace", "palace of the kings", "mistveil keep", "understone keep", "castle dour", "temple of the divines", "temple of mara",
        "temple of kynareth", "the ragged flagon", "ragged flagon", "dark brotherhood sanctuary", "bleak falls barrow", "labyrinthian", "ustengrav",
        "skuldafn", "forelhost", "saarthal", "alftand", "mzinchaleft", "arkngthamz", "raldbthar", "nchuand-zel", "irkngthand", "kagrenzel",
        "tower of mzark", "castle volkihar", "fort dawnguard", "dimhollow crypt", "darkfall cave", "auriel's chapel", "chantry of auriel",
        "redwater den", "raven rock", "skaal village", "tel mithryn", "temple of miraak", "white ridge barrow", "kolbjorn barrow",
        "castle karstaag", "shrine of azura", "kilkreath ruins", "shrine of mehrunes dagon", "statue to meridia", "hall of valor",
        "nightcaller temple", "frostflow lighthouse", "volskygge", "valthume", "high gate ruins", "shroud hearth barrow", "the ratway" };

    // Landmarks and points of interest by the model's file name (lower case): the part to find, the subject's key and
    // name, its kind and score. The first that matches counts.
    struct ModelMark
    {
        const char* part;
        const char* key;
        const char* name;
        Kind kind;
        int score;
        bool perPlace;   // one per place (word walls, waterfalls...), not one in all Skyrim
    };
    constexpr ModelMark kModels[] = {
        { "gildergreen", "gildergreen", "the Gildergreen", Kind::Landmark, 85, false },
        { "skyforge", "skyforge", "the Skyforge", Kind::Landmark, 85, false },
        { "eyeofmagnus", "eye_of_magnus", "the Eye of Magnus", Kind::Landmark, 90, false },
        { "magnuseye", "eye_of_magnus", "the Eye of Magnus", Kind::Landmark, 90, false },
        { "elderscroll", "elder_scroll", "an Elder Scroll", Kind::Landmark, 85, false },
        { "wordwall", "word_wall", "a word wall", Kind::Landmark, 75, true },
        { "aetherium", "aetherium_forge", "the Aetherium forge", Kind::Landmark, 80, false },
        { "atronachforge", "atronach_forge", "the Atronach Forge", Kind::Landmark, 80, false },
        { "azura", "azura", "Azura's statue", Kind::Landmark, 80, false },
        { "meridia", "meridia", "Meridia's statue", Kind::Landmark, 80, false },
        { "boethiah", "boethiah", "Boethiah's shrine", Kind::Landmark, 75, false },
        { "molagbal", "molag_bal", "Molag Bal's shrine", Kind::Landmark, 70, false },
        { "mehrunes", "mehrunes_dagon", "the shrine of Mehrunes Dagon", Kind::Landmark, 70, false },
        { "namira", "namira", "Namira's shrine", Kind::Landmark, 70, false },
        { "peryite", "peryite", "Peryite's shrine", Kind::Landmark, 70, false },
        { "nocturnal", "nocturnal", "Nocturnal's shrine", Kind::Landmark, 70, false },
        { "malacath", "malacath", "Malacath's shrine", Kind::Landmark, 70, false },
        { "vaermina", "vaermina", "Vaermina's shrine", Kind::Landmark, 70, false },
        { "hircine", "hircine", "Hircine's shrine", Kind::Landmark, 70, false },
        { "mephala", "mephala", "Mephala's shrine", Kind::Landmark, 70, false },
        { "clavicus", "clavicus_vile", "Clavicus Vile's shrine", Kind::Landmark, 70, false },
        { "sheogorath", "sheogorath", "Sheogorath's likeness", Kind::Landmark, 70, false },
        { "hermaeus", "hermaeus_mora", "a sign of Hermaeus Mora", Kind::Landmark, 80, false },
        { "blackbook", "black_book", "a Black Book", Kind::Landmark, 80, true },
        { "miraak", "miraak", "Miraak's shrine", Kind::Landmark, 75, false },
        { "allmaker", "all_maker_stone", "an All-Maker stone", Kind::Landmark, 70, true },
        { "standingstone", "standing_stone", "a standing stone", Kind::Landmark, 70, true },
        { "auriel", "auriel", "Auriel's shrine", Kind::Landmark, 80, false },
        { "chantry", "chantry", "the Chantry of Auriel", Kind::Landmark, 80, false },
        { "boneyard", "boneyard", "the Boneyard", Kind::Landmark, 70, false },
        { "dragonskeleton", "dragon_bones", "old dragon bones", Kind::Point, 70, true },
        { "dragonbones", "dragon_bones", "old dragon bones", Kind::Point, 70, true },
        { "dragonmound", "dragon_mound", "a dragon burial mound", Kind::Point, 65, true },
        { "dragonskull", "dragon_skull", "a dragon skull", Kind::Point, 60, true },
        { "lexicon", "lexicon", "a Lexicon pedestal", Kind::Point, 70, true },
        { "dynamo", "dynamo", "a centurion dynamo", Kind::Point, 60, true },
        { "giantmushroom", "giant_mushrooms", "giant glowing mushrooms", Kind::Point, 65, true },
        { "mushroomgiant", "giant_mushrooms", "giant glowing mushrooms", Kind::Point, 65, true },
        { "glowingmushroom", "giant_mushrooms", "giant glowing mushrooms", Kind::Point, 65, true },
        { "puzzledoor", "claw_door", "a dragon-claw door", Kind::Point, 55, true },
        { "clawdoor", "claw_door", "a dragon-claw door", Kind::Point, 55, true },
        { "norpuzzle", "claw_door", "a dragon-claw door", Kind::Point, 55, true },
        { "falmershrine", "falmer_shrine", "a Falmer shrine", Kind::Point, 55, true },
        { "shipwreck", "shipwreck", "a shipwreck", Kind::Point, 55, true },
        { "lighthouse", "lighthouse", "the lighthouse", Kind::Point, 55, true },
        { "hotspring", "hot_spring", "a hot spring", Kind::Point, 55, true },
        { "throne", "throne", "a throne", Kind::Point, 55, true },
        { "waterfall", "waterfall", "a waterfall", Kind::Point, 40, true },
        { "statue", "statue", "a statue", Kind::Point, 35, true },
        { "sarcoph", "sarcophagus", "a stone sarcophagus", Kind::Common, 20, true },
    };

    // Named things: activators and furniture by their name (lower case).
    constexpr const char* kStones[] = { "the warrior stone", "the mage stone", "the thief stone", "the lady stone", "the lord stone", "the steed stone",
        "the apprentice stone", "the atronach stone", "the ritual stone", "the serpent stone", "the shadow stone", "the tower stone", "the lover stone",
        "earth stone", "water stone", "wind stone", "sun stone", "beast stone", "tree stone" };
    constexpr const char* kCommon[] = { "blacksmith forge", "forge", "anvil", "workbench", "grindstone", "smelter", "tanning rack", "alchemy lab",
        "arcane enchanter", "cooking pot", "cooking spit", "chopping block", "wood chopping block", "oven" };

    // Foes worth a trophy selfie when just slain, by a word of their name or race (lower case), with a score; big ones
    // get the kneeling pose.
    struct Foe
    {
        const char* word;
        int score;
        bool big;
    };
    constexpr Foe kFoes[] = { { "dragon priest", 90, false }, { "dragon", 95, true }, { "vampire lord", 75, false }, { "giant", 75, true },
        { "centurion", 70, true }, { "lurker", 65, true }, { "werewolf", 65, false }, { "frost troll", 60, false }, { "deathlord", 60, false },
        { "draugr overlord", 60, false }, { "wight lord", 60, false }, { "seeker", 60, false }, { "mammoth", 55, true }, { "troll", 55, false },
        { "hagraven", 55, false }, { "gargoyle", 55, false }, { "spriggan matron", 55, false }, { "spriggan earth mother", 60, false },
        { "bandit chief", 55, false }, { "bandit leader", 55, false }, { "reaper", 80, false } };

    // ---- what happened lately (event sinks; game thread, but kept under a lock) ---------------------------------------
    std::mutex g_mx;   // g_kills, g_moments, g_memory, g_shots, g_hits
    struct Kill
    {
        RE::FormID ref = 0;
        std::string name;   // "the dragon Mirmulnir", "a frost troll", "Vyrthur"
        int score = 0;
        bool big = false, boss = false;
        Clock::time_point at{};
    };
    std::vector<Kill> g_kills;
    struct Moment
    {
        std::string key, name, phrase;
        Clock::time_point until{};
    };
    std::vector<Moment> g_moments;
    Clock::time_point g_lastSoul{};
    std::map<RE::FormID, Clock::time_point> g_hits;   // who was hit, when

    // What each NPC has had a selfie with: lower-case name -> subject key -> {game day, name}. Saved with the game.
    struct Had
    {
        double day = 0.0;
        std::string name;
    };
    std::map<std::string, std::map<std::string, Had>> g_memory;
    std::deque<bool> g_withYou;   // 2.7.2: of the last pictures taken near you, which had you in them (g_mx)
    constexpr const char* kYou = "person:player";
    // How far you are ahead of or behind your share of them (wcSelfieYouShare): below it you come before all else, above it
    // you are what is left when nothing else is.
    bool YourTurn()   // g_mx held
    {
        const auto v = Config::Get("wcSelfieYouShare");
        const int share = v.is_number() ? std::clamp(static_cast<int>(v.get<double>()), 0, 100) : 30;
        const auto had = std::count(g_withYou.begin(), g_withYou.end(), true);
        return share > 0 && had * 100 < share * static_cast<long long>(std::max<std::size_t>(g_withYou.size(), 1));
    }
    // 2.1.1: NPCs whose selfies were deleted to be taken again (the menu's Retake all), by key: how many; game thread.
    // Their session comes first when they are free near you, without the wait, and their subjects are forgotten.
    std::map<std::string, int> g_retake;

    // A session's pictures (session id): those kept with their descriptions, how many descriptions are still coming,
    // and when it closed (the post waits for the descriptions, at most two minutes).
    struct Shots
    {
        std::string who;
        std::vector<std::pair<std::string, std::string>> kept;   // file, description
        int waiting = 0;
        bool closed = false;
        Clock::time_point closedAt{};
        std::string realm;   // taken where the resonance does not reach (held until the player is back), "" none
        bool post = false;   // 2.6.3: one to take and post (TakeSelfieAndPost): it goes out as soon as it is described
        std::string words;   // with these ("" the writer's own)
    };
    std::map<std::uint32_t, Shots> g_shots;

    // ---- sessions (game thread) ---------------------------------------------------------------------------------
    enum class Step { Choose, Walk, Settle, Shoot, Gap };
    struct Session
    {
        std::uint32_t id = 0;
        RE::FormID fid = 0;
        std::string name, key;
        int planned = 8, taken = 0, fails = 0, skips = 0;
        Step step = Step::Choose;
        Clock::time_point stepAt{}, startedAt{}, progressAt{};
        Clock::time_point shotAt{};   // 2.1.5: when the shot was asked (Step::Shoot's guard counts from it)
        // 2.0.0: they turn to face what the picture is of before the pose, over half a second (not in one jump, and
        // never during the pose, where they are held facing one way)
        float turnFrom = std::numeric_limits<float>::quiet_NaN(), turnTo = 0.0f;
        Clock::time_point turnAt{};
        RE::NiPoint3 anchor;
        Subject cur;
        RE::ObjectRefHandle marker;
        RE::NiPoint3 spot;
        std::set<std::string> used;   // subjects done or skipped this session
        bool stopping = false;
        // 1.16.0: walks are short and few. One that fails, and the rest of the session is taken where they stand
        // (1.15.0 sent them up to twenty metres and they slid along, the pose still on, when the game's pathing gave up).
        bool noWalk = false;
        int walkFails = 0;               // 2.8.4: allow one blocked spot before giving up on walking for the session
        int unposeTries = 0;
        float walkBest = 0.0f;
        float walkSpeed = 0.0f;          // 2.8.4: 1.0 = run (photos / longer approaches), 0.0 = walk
        RE::NiPoint3 walkLastPos{};      // 2.8.4: track actual movement around obstacles (stairs, tables, pillars)
        bool walkRetried = false;        // 2.0.5: sent again, straight to the person or the thing itself
        bool reached = false;            // ...and that walk is the one under way
        Clock::time_point walkStart{};
        Clock::time_point walkCheck{};
        std::map<std::string, int> retakes;   // 2.0.0: subjects whose picture the vision row rejected, and how often
        std::optional<Subject> asked;    // 2.6.1: the one picture somebody asked them for (TakePhoto, TakeSelfie), nothing else
        std::string said;
        bool post = false;               // 2.6.3: and posted at once, with these words
        std::string words;
        Clock::time_point askedUntil{};
        std::map<std::string, int> lightFix;  // 2.0.0: a retake of a picture they judged poor: the light up (+1) or down (-1)
    };
    // 2.6.1: pictures asked for in a talk, taken as soon as the one asked is free (two minutes at most). g_mx.
    struct AskedFor
    {
        RE::FormID fid = 0;
        bool photo = false;
        std::string said;                // of whom or what, or with whom, as the talk had it
        Clock::time_point at{}, until{};
        bool post = false;               // 2.6.3: to be posted in World chat at once, with these words ("" their own)
        std::string words;
    };
    std::vector<AskedFor> g_askedFor;
    // What can be named as they are asked, kept for SkyrimNet's workers (once every few seconds, game thread). g_mx.
    struct Around1
    {
        std::vector<std::pair<RE::FormID, std::string>> people;   // near you, you among them (0x14), no children
        std::vector<std::string> things;
    } g_choices;
    // 2.5.0: several at once with the hidden camera (hcPictures): a place each; g_active is the one being worked on (Turn).
    std::array<std::optional<Session>, 10> g_sessions;
    std::size_t g_atSession = 0;
#define g_active (g_sessions[g_atSession])
    struct Turn
    {
        std::size_t was = g_atSession;
        explicit Turn(std::size_t a_i) { g_atSession = a_i; }
        ~Turn() { g_atSession = was; }
        Turn(const Turn&) = delete;
        Turn& operator=(const Turn&) = delete;
    };
    int Active() { return static_cast<int>(std::count_if(g_sessions.begin(), g_sessions.end(), [](const auto& a_s) { return a_s.has_value(); })); }
    int AtOnce();                      // how many may be under way
    std::optional<std::size_t> FreePlace()
    {
        if (Active() >= AtOnce()) return std::nullopt;
        for (std::size_t i = 0; i < g_sessions.size(); ++i) if (!g_sessions[i]) return i;
        return std::nullopt;
    }
    std::optional<std::size_t> PlaceOf(std::uint32_t a_id)
    {
        for (std::size_t i = 0; i < g_sessions.size(); ++i) if (g_sessions[i] && g_sessions[i]->id == a_id) return i;
        return std::nullopt;
    }
    std::mutex g_walkMx;
    std::map<std::uint32_t, bool> g_walks;   // sessions whose walk the game has ended (PathToReference returned), and whether they got there
    void WalkEnds(std::uint32_t a_id, bool a_ok) { std::scoped_lock lock(g_walkMx); g_walks[a_id] = a_ok; }
    void WalkOn(std::uint32_t a_id) { std::scoped_lock lock(g_walkMx); g_walks.erase(a_id); }
    bool WalkEnded(std::uint32_t a_id) { std::scoped_lock lock(g_walkMx); return g_walks.contains(a_id); }
    bool WalkOk(std::uint32_t a_id) { std::scoped_lock lock(g_walkMx); const auto it = g_walks.find(a_id); return it != g_walks.end() && it->second; }
    struct Parked
    {
        std::uint32_t id = 0;
        std::string name, key;
        int left = 0, taken = 0;
        std::set<std::string> used;
        Clock::time_point since{};
        std::string why;
    };
    std::map<RE::FormID, Parked> g_parked;
    std::uint32_t g_nextId = 1;
    Clock::time_point g_nextSession{};
    Clock::time_point g_nextLook{};   // the next look around for someone to start (a look scans the references around them)
    std::atomic<bool> g_worldReady{ false };
    std::string g_status;       // for the menu (g_mx): the last thing that happened
    std::string g_statusTail;   // and the wait for the next session, the paused ones (g_mx; written once a second)

    // Who has stood still and free since when (game thread).
    struct Still
    {
        RE::NiPoint3 at;
        Clock::time_point since{};
    };
    std::map<RE::FormID, Still> g_still;
    Still g_playerStill;
    Clock::time_point g_playerFought{};

    void SetStatus(std::string a_text)
    {
        std::scoped_lock lock(g_mx);
        g_status = std::move(a_text);
    }

    // ---- freedom ------------------------------------------------------------------------------------------------
    bool BusyPackage(RE::Actor* a_actor)
    {
        auto* pkg = a_actor->GetCurrentPackage();
        if (!pkg) return false;
        using P = RE::PACKAGE_PROCEDURE_TYPE;
        switch (pkg->procedureType.get()) {
        case P::kSleep:
        case P::kEat:
        case P::kDialogue:
        case P::kAlarm:
        case P::kGreet:
        case P::kObserveCombat:
        case P::kTalkToDead:
        case P::kFlee:
        case P::kTrespass:
        case P::kEscortActor:
        case P::kEscortObject:
        case P::kAccompany:
        case P::kUseItemAt:
        case P::kVampireFeed:
        case P::kAmbush:
        case P::kAmbushFollow:
        case P::kFleeNotCombat:
        case P::kSearchForAttacker:
        case P::kMountActor:
        case P::kDismountActor:
        case P::kWaitForDialogue:
        case P::kAvoidPlayer:
        case P::kStealWarning:
        case P::kPickPocketWarning:
        case P::kUseWeapon:
        case P::kMovementBlocked:
        case P::kCannibal:
        case P::kLanding:
        case P::kSurface:
        case P::kActivate:
            return true;
        default:
            return false;
        }
    }
    // Free this moment: standing, idle, near the player (not yet "has had time": that is FreeFor).
    int AtOnce() { return Eyes::Hidden() ? Num("hcPictures", 3, 1, 10) : 1; }
    float Far() { return Eyes::Range(3000.0f); }   // from you
    bool FreeNow(RE::Actor* a_actor, float a_range = 0.0f)
    {
        if (a_range <= 0.0f) a_range = Far() + 200.0f;
        // 2.0.5: not while their slate is out to write or read a post (a session that began while the NPC was writing left
        // the writing slate in their hand in front of their face for the selfie)
        if (!a_actor || a_actor->IsPlayerRef() || !Slate::Free(a_actor, a_range) || Slate::Taken(a_actor) || Eyes::Busy(a_actor) || BusyPackage(a_actor)) return false;
        if (auto* race = a_actor->GetRace(); race && race->IsChildRace()) return false;
        return true;
    }
    float FreeFor(RE::Actor* a_actor)
    {
        const auto it = g_still.find(a_actor->GetFormID());
        return it == g_still.end() ? 0.0f : std::chrono::duration<float>(Clock::now() - it->second.since).count();
    }
    float PlayerStillFor() { return std::chrono::duration<float>(Clock::now() - g_playerStill.since).count(); }

    // No living foe near, the player out of combat for a while: a fight is over.
    bool Peace()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || player->IsInCombat() || Clock::now() - g_playerFought < 10s) return false;
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& h : lists->highActorHandles) {
                auto a = h.get();
                if (Util::Gone(a.get()) || a->IsDead() || !a->Is3DLoaded()) continue;
                if ((a->IsInCombat() || a->IsHostileToActor(player)) && a->GetPosition().GetDistance(player->GetPosition()) < 2800.0f && a->IsHostileToActor(player)) return false;
            }
        }
        return true;
    }

    // ---- what is around ---------------------------------------------------------------------------------------------
    std::string LocName(RE::BGSLocation* a_loc) { return a_loc && a_loc->GetName() && *a_loc->GetName() ? Util::GameText(a_loc->GetName()) : std::string{}; }
    std::string RealmOf(RE::TESObjectREFR* a_ref)
    {
        auto* ws = a_ref ? a_ref->GetWorldspace() : nullptr;
        const auto name = ws && ws->GetFullName() ? Util::Lower(Util::GameText(ws->GetFullName())) : std::string{};
        for (const char* r : kRealms) {
            if (name == r || (name.find(r) != std::string::npos && name.size() < std::string_view(r).size() + 12)) return r;
        }
        return {};
    }
    std::string Pretty(const std::string& a_lower)
    {
        std::string out = a_lower;
        bool up = true;
        for (auto& c : out) {
            if (up && c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
            up = c == ' ' || c == '-';
        }
        for (const char* word : { " Of ", " The ", " To ", " And " }) {   // "Throat of the World"
            std::string s = word, l = Util::Lower(word);
            for (auto at = out.find(s); at != std::string::npos; at = out.find(s, at + 1)) out.replace(at, s.size(), l);
        }
        if (out.starts_with("The ") && a_lower.starts_with("the ")) out[0] = 'T';
        return out;
    }
    bool IsNoSignal(const std::string& a_realm)
    {
        return std::any_of(std::begin(kNoSignal), std::end(kNoSignal), [&](const char* r) { return a_realm == r; });
    }
    std::string ModelOf(RE::TESBoundObject* a_base)
    {
        if (auto* model = a_base ? skyrim_cast<RE::TESModel*>(a_base) : nullptr; model && model->GetModel()) return Util::Lower(model->GetModel());
        return {};
    }
    bool InChannel(const std::string& a_lowerName, const std::unordered_set<std::string>& a_wanted) { return a_wanted.contains(a_lowerName); }

    // The subjects around a_actor, best first, without those they have had lately or this session.
    std::vector<Subject> Around(RE::Actor* a_actor, const std::string& a_key, const std::set<std::string>& a_used, const std::unordered_set<std::string>& a_wanted,
        bool a_all = false)
    {
        std::vector<Subject> out;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !player) return out;
        static std::mt19937 rng{ std::random_device{}() };
        const auto here = a_actor->GetPosition();
        auto* cell = a_actor->GetParentCell();
        const bool outside = cell && !cell->IsInteriorCell();
        const auto place = Util::Lower(LocName(a_actor->GetCurrentLocation()));
        const auto add = [&](Subject s) {
            if (s.key.empty()) return;
            if (!a_all) {
                if (a_used.contains(s.key)) return;
                std::scoped_lock lock(g_mx);
                const auto m = g_memory.find(a_key);
                if (m != g_memory.end()) {
                    const auto h = m->second.find(s.key);
                    const double days = s.key == kYou ? std::min(Num("wcSelfieSubjectDays", 7, 0, 365), 1) * 0.2 : Num("wcSelfieSubjectDays", 7, 0, 365);   // 2.7.2: you again after some hours
                    if (h != m->second.end() && days > 0 && GameDay() - h->second.day < days && GameDay() >= h->second.day) return;
                }
            }
            for (const auto& o : out) {
                if (o.key == s.key) return;
            }
            out.push_back(std::move(s));
        };

        // Moments and where they are.
        {
            std::vector<Moment> moments;
            {
                std::scoped_lock lock(g_mx);
                moments = g_moments;
            }
            for (const auto& m : moments) {
                if (Clock::now() < m.until) add(Subject{ m.key, m.name, m.phrase, Kind::Moment, 100 });
            }
        }
        if (const auto realm = RealmOf(a_actor); !realm.empty()) {
            const bool bare = realm == "apocrypha" || realm == "sovngarde" || realm == "blackreach";   // "in Apocrypha", "in the Soul Cairn"
            add(Subject{ "realm:" + realm, (bare ? "" : "the ") + Pretty(realm), "in " + std::string(bare ? "" : "the ") + Pretty(realm), Kind::Realm, 80 });
        }
        {
            std::vector<std::string> names;
            for (auto* loc = a_actor->GetCurrentLocation(); loc && names.size() < 4; loc = loc->parentLoc) names.push_back(Util::Lower(LocName(loc)));
            if (cell && cell->IsInteriorCell() && cell->GetFullName()) names.push_back(Util::Lower(Util::GameText(cell->GetFullName())));
            for (const auto& n : names) {
                if (n.empty()) continue;
                for (const char* p : kPlaces) {
                    if (n != p) continue;
                    const auto pretty = Pretty(n);
                    add(Subject{ "place:" + n, pretty, "at " + pretty, Kind::Place, 75 });
                }
            }
        }
        if (outside && Flag("wcSelfieSky", true)) {
            const float h = RE::Calendar::GetSingleton() ? RE::Calendar::GetSingleton()->GetHour() : 12.0f;
            auto* sky = RE::Sky::GetSingleton();
            bool aurora = false, clear = false;
            if (sky && sky->currentWeather) {
                using W = RE::TESWeather::WeatherDataFlag;
                const auto& flags = sky->currentWeather->data.flags;
                aurora = flags.any(W::kPermAurora, W::kAuroraFollowsSun);
                clear = flags.any(W::kPleasant) && !flags.any(W::kRainy, W::kSnow);
            }
            constexpr float kPi = 3.14159265f;
            if (aurora && (h >= 20.0f || h < 5.0f)) {
                Subject s{ "sky:aurora", "the aurora", "under the aurora", Kind::Sky, 70 };
                s.yaw = kPi;   // their back to the north
                s.tilt = 16.0f;
                add(s);
            }
            if (clear && h >= 5.0f && h < 7.5f) {
                Subject s{ "sky:sunrise", "the sunrise", "at sunrise", Kind::Sky, 55 };
                s.yaw = -kPi / 2.0f;   // facing west, the sun rising behind them
                s.tilt = 10.0f;
                add(s);
            }
            if (clear && h >= 17.5f && h < 20.0f) {
                Subject s{ "sky:sunset", "the sunset", "at sunset", Kind::Sky, 55 };
                s.yaw = kPi / 2.0f;
                s.tilt = 10.0f;
                add(s);
            }
            if (clear && !aurora && (h >= 21.0f || h < 4.0f)) {
                Subject s{ "sky:moons", "Masser and Secunda", "under Masser and Secunda", Kind::Sky, 45 };
                s.tilt = 16.0f;
                add(s);
            }
        }
        // The player in beast form, a wedding.
        if (auto* race = player->GetRace(); race && race->GetFullName()) {
            const auto r = Util::Lower(Util::GameText(race->GetFullName()));
            if ((r.find("werewolf") != std::string::npos || r.find("vampire lord") != std::string::npos) && player->GetPosition().GetDistance(here) < 1500.0f &&
                RE::PlayerCamera::GetSingleton() && RE::PlayerCamera::GetSingleton()->IsInThirdPerson()) {
                Subject s{ "moment:beast", Util::PlayerName() + " in beast form", "next to " + Util::PlayerName() + " in " + (r.find("werewolf") != std::string::npos ? "werewolf" : "Vampire Lord") + " form",
                    Kind::Moment, 90 };
                s.ref = player->GetHandle();
                s.at = player->GetPosition();
                s.with = player->GetFormID();
                s.walk = true;
                add(s);
            }
        }
        if (static auto* wedding = RE::TESForm::LookupByEditorID<RE::TESQuest>("RelationshipMarriageWedding"); wedding && wedding->IsRunning() &&
                                                                                                                 cell && cell->GetFullName() &&
                                                                                                                 Util::Lower(cell->GetFullName()).find("temple of mara") != std::string::npos) {
            add(Subject{ "moment:wedding", "the wedding", "at the wedding in the Temple of Mara", Kind::Moment, 95 });
        }

        // Trophies: notable foes slain in the last 15 minutes, their bodies near, the fight over.
        std::vector<Kill> kills;
        {
            std::scoped_lock lock(g_mx);
            kills = g_kills;
        }
        const bool peace = Peace();
        if (peace && Flag("wcSelfieTrophies", true)) {
            for (const auto& k : kills) {
                auto* body = RE::TESForm::LookupByID<RE::Actor>(k.ref);
                if (!body || !body->Is3DLoaded() || !body->IsDead() || body->GetPosition().GetDistance(here) > 2200.0f) continue;
                Subject s{ "kill:" + std::format("{:08X}", k.ref), k.name, std::string(k.big ? "kneeling beside " : "beside the body of ") + k.name +
                                                                          (k.boss ? ", the boss of this place," : "") + " just slain", Kind::Trophy, k.score + (k.boss ? 8 : 0) };
                if (Clock::now() - g_lastSoul < 90s && k.name.find("dragon") != std::string::npos)
                    s.phrase = "kneeling beside " + k.name + ", whose soul " + Util::PlayerName() + " just took";
                s.ref = body->GetHandle();
                s.at = body->GetPosition();
                if (auto* root = body->Get3D(false)) s.radius = root->worldBound.radius;
                s.walk = s.back = true;
                s.kneel = k.big;
                add(s);
            }
        }

        // People and wildlife: everyone loaded near.
        const bool wantCrab = Contests::ActiveStat("crab_photos") || Contests::ActiveStat("crabs");
        const bool wantVip = Contests::ActiveStat("meme_vip");
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            const auto consider = [&](RE::Actor* b) {
                if (Util::Gone(b) || b == a_actor || !b->Is3DLoaded()) return;
                const float d = b->GetPosition().GetDistance(here);
                const auto name = NameOf(b);
                const auto low = Util::Lower(name);
                auto* race = b->GetRace();
                const auto raceName = race && race->GetFullName() ? Util::Lower(Util::GameText(race->GetFullName())) : std::string{};
                // 2.9.8: Living OR dead mudcrabs are valid photo/selfie subjects (with +75 quest-priority boost!)
                if ((raceName.find("mudcrab") != std::string::npos || low.find("mudcrab") != std::string::npos) && d < 2200.0f && !b->IsInCombat()) {
                    const bool dead = b->IsDead();
                    Subject s{ std::string("wildlife:mudcrab:") + std::format("{:08X}", b->GetFormID()), dead ? "a slain mudcrab" : "a mudcrab",
                        dead ? "beside a dead mudcrab" : "with a mudcrab nearby", Kind::Wildlife, wantCrab ? 115 : 40 };
                    s.ref = b->GetHandle();
                    s.at = b->GetPosition();
                    s.walk = !dead && d > 180.0f;
                    s.back = true;
                    s.distance = d;
                    add(s);
                    return;
                }
                if (b->IsDead()) return;
                const bool hostile = b->IsHostileToActor(player) || b->IsInCombat();
                if (raceName.find("dragon") != std::string::npos && raceName.find("priest") == std::string::npos) {   // a dragon at peace
                    if (!hostile && d < 4500.0f && d > 500.0f && !name.empty()) {
                        Subject s{ "person:" + low, name, "with the dragon " + name + " behind them", Kind::Person, 90 };
                        s.ref = b->GetHandle();
                        s.at = b->GetPosition();
                        s.back = true;
                        s.distance = d;
                        add(s);
                    }
                    return;
                }
                if (!hostile && (raceName.find("mammoth") != std::string::npos || raceName == "giant" || raceName.find("giant race") != std::string::npos) && d > 700.0f &&
                    d < 4000.0f) {
                    const bool mammoth = raceName.find("mammoth") != std::string::npos;
                    Subject s{ mammoth ? "wildlife:mammoth" : "wildlife:giant", mammoth ? "a mammoth" : "a giant",
                        std::string("with ") + (mammoth ? "a mammoth" : "a giant") + " in the distance behind them", Kind::Wildlife, 55 };
                    s.ref = b->GetHandle();
                    s.at = b->GetPosition();
                    s.back = true;
                    s.distance = d;
                    add(s);
                    return;
                }
                if (hostile || d > 1500.0f || name.empty() || b->IsMoving() || b->IsInCombat()) return;
                if (b->IsPlayerRef()) return;
                const bool channel = InChannel(low, a_wanted);
                auto* base = b->GetActorBase();
                const bool unique = base && base->IsUnique();
                if (!channel && !unique) {
                    if (raceName.find("horse") != std::string::npos || raceName.find("dog") != std::string::npos || raceName.find("husky") != std::string::npos) {
                        Subject s{ "animal:" + (unique ? low : raceName), unique ? name : Article(raceName.substr(0, raceName.find(' '))),
                            "with " + (unique ? name : Article(raceName.substr(0, raceName.find(' ')))) + " beside them", Kind::Common, 18 };
                        s.ref = b->GetHandle();
                        s.at = b->GetPosition();
                        s.walk = true;
                        s.distance = d;
                        add(s);
                    }
                    return;
                }
                if (b->IsChild() || (race && race->IsChildRace())) return;
                if (b->IsPlayerTeammate() && !Flag("wcSelfieFriends", true)) return;
                int score = b->IsPlayerTeammate() ? 45 : channel ? 60 : 50;
                for (const auto& r : WorldChat::Roster()) {
                    if (Util::Lower(r.name) == low && r.group == "notable") score = wantVip ? 125 : 65;
                }
                if (wantVip && (low.find("jarl") != std::string::npos || low.find("balgruuf") != std::string::npos || low.find("ulfric") != std::string::npos || low.find("elisif") != std::string::npos || low.find("tullius") != std::string::npos || low.find("maven") != std::string::npos || low.find("brynjolf") != std::string::npos || low.find("kodlak") != std::string::npos || low.find("tolfdir") != std::string::npos || low.find("serana") != std::string::npos)) {
                    score = std::max(score, 125);
                }
                if (Selfies::Has(b)) return;   // 2.5.0: busy with their own
                bool losUnused = false;
                if (!a_actor->HasLineOfSight(b, losUnused)) score -= 15;   // 2.8.4: prefer people already in clear sight
                Subject s{ "person:" + low, name, "with " + name, Kind::Person, score };
                s.ref = b->GetHandle();
                s.at = b->GetPosition();
                s.with = b->GetFormID();
                s.walk = true;
                s.yaw = b->GetAngleZ();   // side by side, facing the way they face
                s.distance = d;
                add(s);
            };
            for (auto& h : lists->highActorHandles) consider(h.get().get());
            for (auto& h : lists->middleHighActorHandles) consider(h.get().get());
        }
        // With you: whoever travels with you, your friends and those who know you well; others for your flare. 2.7.2: in first
        // person too (your body is shown for the picture's frame alone, Eyes.cpp), and for a share of the pictures (YourTurn).
        // Before, only in third person, and behind every new place and most people: whoever plays in first person never was.
        if (Flag("wcSelfieWithPlayer", true) && player->GetPosition().GetDistance(here) < 1500.0f && PlayerStillFor() > 4.0f && Eyes::SeesYou() && !player->IsInCombat() &&
            !player->IsOnMount() && player->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal && !player->AsActorState()->IsSwimming()) {
            int tier = 0;
            try {
                tier = WorldChat::FlareStatus().value("tier", 0);
            } catch (...) {}
            const auto me = Util::PlayerName(), own = NameOf(a_actor);
            const bool friendOf = a_actor->IsPlayerTeammate() || Friends::Are({}, own) || Familiarity::Get(own, me).level >= Familiarity::kClose;
            if (friendOf || tier >= 2 || a_all) {
                bool turn = false;
                {
                    std::scoped_lock lock(g_mx);
                    turn = YourTurn();
                }
                Subject s{ kYou, me, friendOf ? "with " + me : "with " + me + ", the famous one, met in person", Kind::Person, turn ? 110 : 22 + tier * 3 + (friendOf ? 5 : 0) };
                s.ref = player->GetHandle();
                s.at = player->GetPosition();
                s.with = player->GetFormID();
                s.walk = true;
                s.yaw = player->GetAngleZ();
                s.distance = player->GetPosition().GetDistance(here);
                add(s);
            }
        }

        // Things: landmarks, points of interest, common things (the closest of each kind).
        if (auto* tes = RE::TES::GetSingleton()) {
            tes->ForEachReferenceInRange(a_actor, 1800.0f, [&](RE::TESObjectREFR* a_ref) {
                if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted() || !a_ref->Is3DLoaded() || a_ref->Is(RE::FormType::ActorCharacter)) return RE::BSContainer::ForEachResult::kContinue;
                auto* base = a_ref->GetBaseObject();
                if (!base) return RE::BSContainer::ForEachResult::kContinue;
                const auto type = base->GetFormType();
                if (type == RE::FormType::AlchemyItem) {   // 1.17.0: food on a table (only ever a photo)
                    auto* food = base->As<RE::AlchemyItem>();
                    const float fd = a_ref->GetPosition().GetDistance(here);
                    const char* fn = base->GetName();
                    if (food && food->IsFood() && fd < 450.0f && fn && *fn && Flag("wcPhotos", true)) {
                        const auto nm = Util::GameText(fn);
                        Subject s{ "food:" + Util::Lower(nm) + "@" + place, Article(Util::Lower(nm)), "of " + Article(Util::Lower(nm)), Kind::Food, 22 };
                        s.ref = a_ref->GetHandle();
                        s.at = a_ref->GetPosition();
                        s.radius = 12.0f;
                        s.distance = fd;
                        s.photo = s.photoOnly = true;
                        add(s);
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (type != RE::FormType::Activator && type != RE::FormType::Furniture && type != RE::FormType::Static && type != RE::FormType::MovableStatic &&
                    type != RE::FormType::Tree && type != RE::FormType::Flora && type != RE::FormType::TalkingActivator && type != RE::FormType::Door) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const float d = a_ref->GetPosition().GetDistance(here);
                const auto name = Util::Lower(Util::GameText(base->GetName() ? base->GetName() : ""));
                Subject s;
                s.ref = a_ref->GetHandle();
                s.at = a_ref->GetPosition();
                if (auto* root = a_ref->Get3D()) {
                    s.radius = root->worldBound.radius;
                    if (s.radius > 1.0f) s.at = root->worldBound.center;
                }
                s.distance = d;
                s.walk = s.back = true;
                bool found = false;
                if (!name.empty()) {
                    if (std::any_of(std::begin(kStones), std::end(kStones), [&](const char* st) { return name == st; })) {
                        const auto pretty = Pretty(name);
                        s.key = "landmark:" + name;
                        s.name = pretty;
                        s.kind = Kind::Landmark;
                        s.score = 75;
                        found = true;
                    } else if (name.starts_with("wayshrine")) {
                        s.key = "landmark:" + name;
                        s.name = "the " + Pretty(name);
                        s.kind = Kind::Landmark;
                        s.score = 75;
                        found = true;
                    } else if (name.starts_with("shrine of ")) {
                        s.key = "shrine:" + name.substr(10);
                        s.name = "a " + Pretty(name);
                        s.kind = Kind::Point;
                        s.score = 50;
                        found = true;
                    } else if (name.starts_with("black book")) {
                        s.key = "landmark:black_book@" + place;
                        s.name = "a Black Book";
                        s.kind = Kind::Landmark;
                        s.score = 80;
                        found = true;
                    } else if (name == "word wall") {
                        s.key = "landmark:word_wall@" + place;
                        s.name = "a word wall";
                        s.kind = Kind::Landmark;
                        s.score = 75;
                        found = true;
                    } else if (name == "elder scroll" || name.starts_with("elder scroll")) {
                        s.key = "landmark:elder_scroll";
                        s.name = "an Elder Scroll";
                        s.kind = Kind::Landmark;
                        s.score = 85;
                        found = true;
                    } else if (name == "atronach forge") {
                        s.key = "landmark:atronach_forge";
                        s.name = "the Atronach Forge";
                        s.kind = Kind::Landmark;
                        s.score = 80;
                        found = true;
                    } else if (name == "throne") {
                        s.key = "point:throne@" + place;
                        s.name = "a throne";
                        s.kind = Kind::Point;
                        s.score = 55;
                        found = true;
                    } else if (std::any_of(std::begin(kCommon), std::end(kCommon), [&](const char* c) { return name == c; }) && Flag("wcSelfieCommon", true)) {
                        s.key = "common:" + name;
                        s.name = Article(name);
                        s.kind = Kind::Common;
                        s.score = 12;
                        found = true;
                    }
                }
                if (!found) {
                    const auto model = ModelOf(base);
                    if (!model.empty()) {
                        for (const auto& m : kModels) {
                            if (model.find(m.part) == std::string::npos) continue;
                            if (m.kind == Kind::Common && !Flag("wcSelfieCommon", true)) break;
                            s.key = std::string(m.kind == Kind::Landmark ? "landmark:" : m.kind == Kind::Point ? "point:" : "common:") + m.key + (m.perPlace ? "@" + place : "");
                            s.name = m.name;
                            s.kind = m.kind;
                            s.score = m.score;
                            found = true;
                            break;
                        }
                    }
                }
                if (found) {
                    s.phrase = "with " + s.name + " behind them";
                    // The closest of each subject: replace a farther one found before.
                    for (auto& o : out) {
                        if (o.key == s.key) {
                            if (o.distance > d && o.ref) o = s;
                            found = false;
                            break;
                        }
                    }
                    if (found) add(s);
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        // Best first, some chance among those close in score; closer a little better.
        std::uniform_real_distribution<float> jitter(0.0f, 12.0f);
        std::vector<std::pair<float, Subject>> ranked;
        for (auto& s : out) ranked.push_back({ static_cast<float>(s.score) + jitter(rng) - (s.walk ? s.distance / 300.0f : 0.0f), std::move(s) });
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        out.clear();
        for (auto& [score, s] : ranked) out.push_back(std::move(s));
        return out;
    }

    // Where they stand for a subject, and which way they face; false when it is out of reach (too far from where the
    // session began, or from the player).
    constexpr float kMaxWalk = 560.0f;   // eight metres (1.16.0)
    bool Plan(RE::Actor* a_actor, const Subject& a_s, const RE::NiPoint3& a_anchor, RE::NiPoint3& a_spot, float& a_yaw, bool a_noWalk = false)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto here = a_actor->GetPosition();
        a_spot = here;
        a_yaw = std::isnan(a_s.yaw) ? a_actor->GetAngleZ() : a_s.yaw;
        if (!a_s.ref) return true;   // where they are: nothing to walk to
        if (a_s.with) {               // beside them, on their right, facing their way
            auto* other = RE::TESForm::LookupByID<RE::Actor>(a_s.with);
            if (!other) return false;
            const float y = other->GetAngleZ();
            const RE::NiPoint3 right{ std::cos(y), -std::sin(y), 0.0f };
            a_spot = other->GetPosition() + right * 72.0f;
            a_yaw = y;
            const float away = Dist2D(a_spot, here);
            if (away > kMaxWalk || (a_noWalk && away > 160.0f)) return false;   // too far to go and stand beside them
        } else if (a_s.walk) {        // in front of it, at a distance that fits its size, their back to it
            const float standoff = std::clamp(a_s.radius * 0.5f + (a_s.kneel ? 120.0f : 100.0f), a_s.kind == Kind::Trophy ? 80.0f : 120.0f, 520.0f);
            const auto dir = Flat(here - a_s.at);
            a_spot = a_s.at + dir * standoff;
            a_spot.z = std::abs(a_s.at.z - here.z) < 300.0f ? here.z : a_s.at.z;
            a_yaw = YawOf(dir);
            if (Dist2D(a_spot, here) > kMaxWalk || a_noWalk) {   // too far to walk (or no more walking): their back to it where they stand
                if (Dist2D(a_s.at, here) > 2500.0f) return false;
                a_spot = here;
                a_yaw = YawOf(Flat(here - a_s.at));
                return true;
            }
        } else if (a_s.back) {        // far off (a dragon, a mammoth): their back to it where they stand
            a_yaw = YawOf(Flat(here - a_s.at));
            return true;
        }
        const float roam = static_cast<float>(Num("wcSelfieRoam", 1500, 300, 4000));
        // A follower stays close to the player (who would otherwise seem to have been left behind).
        const float leash = a_actor->IsPlayerTeammate() ? 800.0f : 2800.0f;
        if (Dist2D(a_spot, a_anchor) > roam || (player && Dist2D(a_spot, player->GetPosition()) > leash)) return false;
        return true;
    }

    // ---- walking ------------------------------------------------------------------------------------------------
    class WalkDone : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit WalkDone(std::uint32_t a_id) :
            _id(a_id) {}
        void operator()(RE::BSScript::Variable a_result) override
        {
            WalkEnds(_id, a_result.IsBool() && a_result.GetBool());
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

    private:
        std::uint32_t _id;
    };

    // Actor.PathToReference(marker, speed): the game's own pathing (latent; the result comes back through WalkDone).
    // a_speed: 0.0 = walk, 1.0 = run.
    bool PathTo(RE::Actor* a_actor, RE::TESObjectREFR* a_target, std::uint32_t a_id, float a_speed = 0.0f)
    {
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm || !a_actor || !a_target) return false;
        RE::BSScript::Variable self;
        RE::BSScript::PackValue(&self, a_actor);   // binds a script object to the actor if it has none
        if (!self.IsObject()) return false;
        auto object = self.GetObject();
        if (!object) return false;
        auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(a_target), float{ std::clamp(a_speed, 0.0f, 1.0f) });
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> done{ new WalkDone(a_id) };
        return vm->DispatchMethodCall(object, "PathToReference", args, done);
    }
    void DropMarker(Session& a_s)
    {
        if (auto marker = a_s.marker.get()) {
            marker->Disable();
            marker->SetDelete(true);
        }
        a_s.marker.reset();
    }
    RE::ObjectRefHandle PlaceMarker(RE::Actor* a_actor, const RE::NiPoint3& a_at)
    {
        auto* xmarker = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000003B);   // XMarker (Skyrim.esm)
        if (!xmarker) return {};
        auto ref = a_actor->PlaceObjectAtMe(xmarker, false);
        if (!ref) return {};
        ref->SetPosition(a_at);
        return ref->GetHandle();
    }

    // ---- the session's course -------------------------------------------------------------------------------------
    // The pose taken back for sure (1.16.0): IdleForceDefaultState now and twice more over the next two seconds, since
    // one sent while a pose is still blending in can be lost, and a pose left on while their AI walks them about slides
    // them along with the phone in hand (1.15.0).
    void Unpose(RE::FormID a_fid)
    {
        if (auto* a = RE::TESForm::LookupByID<RE::Actor>(a_fid); a && a->Is3DLoaded() && !Eyes::Busy(a)) {
            Poses::Stop(a);
            Slate::Release(a);
        }
        Util::Spawn("Selfies unpose", [a_fid]() {
            for (const auto wait : { 700, 1400 }) {
                std::this_thread::sleep_for(std::chrono::milliseconds(wait));
                Util::RunOnGameThread([a_fid]() {
                    auto* a = RE::TESForm::LookupByID<RE::Actor>(a_fid);
                    if (!a || !a->Is3DLoaded() || Eyes::Busy(a) || Slate::Holds(a)) return;   // a new pose on its way: left alone
                    Poses::Stop(a);
                });
            }
        });
    }
    void MarkBusy(RE::FormID a_fid, bool a_busy)
    {
        if (!SkyNet::Available()) return;
        if (a_busy && PublicSetActorBusy) PublicSetActorBusy(a_fid, "taking selfies");
        else if (!a_busy && PublicClearActorBusy) PublicClearActorBusy(a_fid);
    }

    void Close(std::uint32_t a_id)
    {
        std::scoped_lock lock(g_mx);
        auto it = g_shots.find(a_id);
        if (it == g_shots.end()) return;
        it->second.closed = true;
        it->second.closedAt = Clock::now();
    }
    void Cooldown() { g_nextSession = Clock::now() + std::chrono::seconds(Num("wcSelfiesSeconds", 300, 10, 7200)); }   // 2.1.1: seconds (minutes before)

    void Finish(Session& a_s, const char* a_how)
    {
        DropMarker(a_s);
        Unpose(a_s.fid);
        MarkBusy(a_s.fid, false);
        if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_s.fid)) Undress::Dress(actor, "the selfies are done");
        logger::info("Selfies: {}'s session is done ({}, {} taken); the post goes out when the descriptions are in", a_s.name, a_how, a_s.taken);
        Close(a_s.id);
        SetStatus(a_s.name + "'s session is done (" + std::to_string(a_s.taken) + " taken)");
        Cooldown();
        g_active.reset();
    }
    std::string g_lastPark;   // 2.1.5: why the last session paused (TakeFor tells the sandbox)

    void Park(Session& a_s, const std::string& a_why)
    {
        g_lastPark = a_why;
        DropMarker(a_s);
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_s.fid);
        if (actor && a_s.step == Step::Shoot) {   // 2.1.7: a SkyrimNet event: what cut the selfie short
            auto* player = RE::PlayerCharacter::GetSingleton();
            const char* stop = a_why == "a fight" || a_why == "a hit" ? (actor->IsInCombat() || a_why == "a hit" || !player || !player->IsInCombat() ? "they are in a fight" : "you are in a fight") :
                               a_why == "a weapon out" ? "they drew a weapon" : a_why == "asked to put it away" ? "asked to put it away" : a_why == "the player walked off" ? "you walked off" : nullptr;
            if (stop) Sandbox::NoteStop(actor, "taking a selfie with their resonator", stop);
        }
        if (actor && a_s.step == Step::Walk) actor->EvaluatePackage(true, false);   // off the walk, back to their own business
        const int left = a_s.planned - a_s.taken;
        if (left <= 0) {
            Finish(a_s, "all taken");
            return;
        }
        Unpose(a_s.fid);
        MarkBusy(a_s.fid, false);
        if (actor) Undress::Dress(actor, "the selfies paused");
        if (a_s.asked) {   // 2.6.1: one they were asked for: tried again while it is still wanted, never kept as a session
            Close(a_s.id);
            logger::info("Selfies: {}'s picture they were asked for waits ({})", a_s.name, a_why);
            if (Clock::now() < a_s.askedUntil) {
                std::scoped_lock lock(g_mx);
                g_askedFor.push_back({ a_s.fid, a_s.asked->photo, a_s.said, Clock::now(), a_s.askedUntil, a_s.post, a_s.words });
            }
            g_active.reset();
            return;
        }
        // What they took so far posts now (1.16.0: 1.15.0 waited for the session's end, which a pause could put off for
        // good); the rest goes in a post of its own.
        Close(a_s.id);
        const auto next = g_nextId++;
        {
            std::scoped_lock lock(g_mx);
            g_shots[next].who = a_s.name;
        }
        logger::info("Selfies: {}'s session pauses ({}); {} left; what they took so far will post", a_s.name, a_why, left);
        g_parked[a_s.fid] = Parked{ next, a_s.name, a_s.key, left, a_s.taken, a_s.used, Clock::now(), a_why };
        SetStatus(a_s.name + "'s session pauses (" + a_why + "), " + std::to_string(left) + " left");
        Cooldown();
        g_active.reset();
    }

    void Begin(RE::Actor* a_actor, int a_planned, std::uint32_t a_id, int a_taken, std::set<std::string> a_used, bool a_resume)
    {
        Slate::SandboxEnd(a_actor, "to take pictures");   // 2.1.6
        Session s;
        s.id = a_id;
        s.fid = a_actor->GetFormID();
        s.name = Util::GameText(a_actor->GetDisplayFullName());
        s.key = Util::Lower(s.name);
        s.planned = a_planned;
        s.taken = a_taken;
        s.used = std::move(a_used);
        s.anchor = a_actor->GetPosition();
        s.startedAt = s.progressAt = s.stepAt = Clock::now();
        s.step = Step::Choose;
        {
            std::scoped_lock lock(g_mx);
            auto& shots = g_shots[s.id];
            shots.who = s.name;
        }
        logger::info("Selfies: {} {} a session ({} of {} to take)", s.name, a_resume ? "resumes" : "starts", a_planned - a_taken, a_planned);
        MarkBusy(s.fid, true);
        g_active = std::move(s);
    }

    // The next subject, and off they go (or straight to the pose when it is where they stand).
    // 1.17.0: some shots are photos of the subject, not selfies: what people take photos of, and why. A fox that
    // finally held still, the sky, a landmark to remember, a friend who did not see it coming, a meal on the table.
    bool InDungeon(RE::Actor* a_actor)
    {
        auto* cell = a_actor ? a_actor->GetParentCell() : nullptr;
        auto* loc = a_actor ? a_actor->GetCurrentLocation() : nullptr;
        if (!cell || !cell->IsInteriorCell() || !loc) return false;
        for (const char* k : { "LocTypeDungeon", "LocTypeDraugrCrypt", "LocTypeDwarvenAutomatons", "LocTypeFalmerHive", "LocTypeVampireLair",
                 "LocTypeWarlockLair", "LocTypeAnimalDen", "LocTypeDragonPriestLair" }) {
            if (loc->HasKeywordString(k)) return true;
        }
        return false;
    }
    bool WantPhoto(RE::Actor* a_actor, const Subject& a_s)
    {
        if (a_s.photoOnly) return true;
        if (!Flag("wcPhotos", true)) return false;
        if (InDungeon(a_actor)) {   // the dungeon switches (1.17.0)
            const bool selfies = Flag("wcSelfiesInDungeons", true), photos = Flag("wcPhotosInDungeons", true);
            if (!selfies) return true;
            if (!photos) return false;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        int chance = 25;
        switch (a_s.kind) {
        case Kind::Wildlife: chance = 65; break;
        case Kind::Sky: chance = 45; break;
        case Kind::Landmark: chance = 35; break;
        case Kind::Trophy: chance = 30; break;
        case Kind::Person: chance = player && a_s.with == player->GetFormID() ? 40 : 25; break;
        case Kind::Common: chance = a_s.key.starts_with("animal:") ? 60 : 25; break;
        case Kind::Moment: chance = 15; break;
        default: break;
        }
        chance = chance * Num("wcPhotoShare", 100, 0, 300) / 100;
        static std::mt19937 rng{ std::random_device{}() };
        return std::uniform_int_distribution<int>(0, 99)(rng) < chance;
    }
    std::string PhotoWhy(const Subject& a_s)
    {
        static std::mt19937 rng{ std::random_device{}() };
        const auto pick = [&](std::initializer_list<const char*> a_list) {
            std::vector<const char*> v(a_list);
            return std::string(v[std::uniform_int_distribution<std::size_t>(0, v.size() - 1)(rng)]);
        };
        auto* player = RE::PlayerCharacter::GetSingleton();
        switch (a_s.kind) {
        case Kind::Food: return pick({ "it looked too good not to", "proof they eat well", "to make everyone hungry" });
        case Kind::Wildlife: return pick({ "it held still for once", "nobody would believe them otherwise", "it was too close to pass up" });
        case Kind::Sky: return pick({ "the sky was worth keeping", "it will not look like that again", "everyone should see this" });
        case Kind::Landmark: case Kind::Place: case Kind::Realm: return pick({ "to remember they were here", "to show everyone where they made it to", "proof they saw it" });
        case Kind::Trophy: return pick({ "proof of the kill", "nobody would believe the size of it", "for the bragging" });
        case Kind::Person:
            if (player && a_s.with == player->GetFormID()) return pick({ "a candid of the Dragonborn, who did not see it coming", "the Dragonborn looked like a hero for once", "to tease the Dragonborn later" });
            return pick({ "a candid, they did not see it coming", "a good moment of a friend", "to tease them about it later" });
        case Kind::Common: return a_s.key.starts_with("animal:") ? pick({ "an animal worth a picture", "it looked so calm" }) : pick({ "it caught their eye", "something to remember the day by" });
        default: return pick({ "it was a moment worth keeping", "to remember the day" });
        }
    }
    // Framing point for a photo: upper chest/shoulders for an actor, bounding center for objects.
    RE::NiPoint3 PhotoTargetOf(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_fallback)
    {
        if (!a_ref) return a_fallback;
        if (auto* actor = a_ref->As<RE::Actor>()) {
            auto head = Eyes::Head(actor);
            head.z -= 16.0f;   // upper chest/neck: centers head & torso in frame instead of aiming over the head
            return head;
        }
        auto target = a_ref->GetPosition();
        if (auto* root = a_ref->Get3D(); root && root->worldBound.radius > 1.0f) target = root->worldBound.center;
        return target;
    }
    constexpr float kPersonPhotoWant = 200.0f;       // ~2.85 m: crisp framing for a person even on ultrawide
    constexpr float kMaxPersonPhotoDist = 420.0f;    // ~6.0 m: never snap a person from further away than this
    // Where to stand for a photo and which way to face: run closer when too far or occluded, and require clear
    // line of sight (no walls/pillars in the way) before taking the shot.
    bool PlanPhoto(RE::Actor* a_actor, const Subject& a_s, const RE::NiPoint3& a_anchor, RE::NiPoint3& a_spot, float& a_yaw, RE::NiPoint3& a_target, bool a_noWalk, int a_attempt = 0)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto here = a_actor->GetPosition();
        auto ref = a_s.ref.get();
        a_target = PhotoTargetOf(ref.get(), a_s.at);
        const RE::NiPoint3 floorAt = ref ? ref->GetPosition() : a_s.at;
        if (a_s.kind == Kind::Sky || (!a_s.ref && a_s.at == RE::NiPoint3{})) {   // the sky, or where they are: from here, looking up
            const float yaw = std::isnan(a_s.yaw) ? a_actor->GetAngleZ() : a_s.yaw + 3.14159265f;
            a_spot = here;
            a_yaw = yaw;
            a_target = here + RE::NiPoint3{ std::sin(yaw), std::cos(yaw), 0.0f } * 4000.0f + RE::NiPoint3{ 0.0f, 0.0f, 900.0f + a_s.tilt * 40.0f };
            return true;
        }
        const float d = Dist2D(floorAt, here);
        if (d > 6000.0f || d < 40.0f) return false;
        const bool isPerson = a_s.with != 0;
        const float want = a_s.kind == Kind::Food ? 70.0f : isPerson ? kPersonPhotoWant : std::clamp(a_s.radius * 2.4f, 160.0f, 1400.0f);
        const float roam = static_cast<float>(Num("wcSelfieRoam", 1500, 300, 4000));
        const float maxRun = std::clamp(roam, kMaxWalk, 1800.0f);
        const float leash = a_actor->IsPlayerTeammate() ? 950.0f : 2800.0f;
        const auto inBounds = [&](const RE::NiPoint3& p) {
            return Dist2D(p, a_anchor) <= roam && (!player || Dist2D(p, player->GetPosition()) <= leash);
        };
        const auto hasLos = [&]() {
            if (!ref || ref.get() == a_actor) return true;
            bool unused = false;
            return a_actor->HasLineOfSight(ref.get(), unused);
        };
        a_spot = here;
        if (a_attempt > 0) {   // 2.0.0: a retake after a rejected picture: from round the side and closer, if they can reach it
            if (a_noWalk) return false;
            const float turn = (a_attempt % 2 ? 1.0f : -1.0f) * 1.05f;   // about 60 degrees round the subject
            const auto from = Flat(here - floorAt);
            const RE::NiPoint3 dir{ from.x * std::cos(turn) - from.y * std::sin(turn), from.x * std::sin(turn) + from.y * std::cos(turn), 0.0f };
            const float closer = want * 0.78f;
            a_spot = floorAt + Flat(dir) * closer;
            a_spot.z = floorAt.z;
            if (Dist2D(a_spot, here) > maxRun || !inBounds(a_spot)) return false;
            a_yaw = YawOf(Flat(a_target - a_spot));
            return true;
        }
        if (isPerson) {
            if (d > want * 1.35f) {
                if (!a_noWalk && d - want <= maxRun) {
                    RE::NiPoint3 candidate = floorAt + Flat(here - floorAt) * want;
                    candidate.z = floorAt.z;   // target's floor Z so markers don't float over stairs/dais
                    if (inBounds(candidate)) {
                        a_spot = candidate;
                        a_yaw = YawOf(Flat(a_target - a_spot));
                        return true;
                    }
                }
                // Cannot run closer: only allow taking from here if already close enough and unobstructed.
                if (d > kMaxPersonPhotoDist || !hasLos()) return false;
            } else if (!hasLos()) {
                // Close in 2D, but a wall or pillar is in the way: run around to a closer vantage point if walking is on.
                if (a_noWalk) return false;
                RE::NiPoint3 candidate = floorAt + Flat(here - floorAt) * 140.0f;
                candidate.z = floorAt.z;
                if (!inBounds(candidate)) return false;
                a_spot = candidate;
            }
            a_yaw = YawOf(Flat(a_target - a_spot));
            return true;
        }
        if (!a_noWalk && d > want * 1.5f && d - want <= maxRun) {
            RE::NiPoint3 candidate = floorAt + Flat(here - floorAt) * want;
            candidate.z = floorAt.z;
            if (inBounds(candidate)) {
                a_spot = candidate;
                a_yaw = YawOf(Flat(a_target - a_spot));
                return true;
            }
        }
        if (!hasLos()) return false;
        if ((a_s.kind == Kind::Food || a_s.radius < 120.0f) && d > std::max(want * 2.5f, 450.0f)) return false;
        a_yaw = YawOf(Flat(a_target - a_spot));
        return true;
    }

    void Choose(RE::Actor* a_actor, Session& a_s, const std::unordered_set<std::string>& a_wanted)
    {
        if (!a_s.asked && InDungeon(a_actor) && !Flag("wcSelfiesInDungeons", true) && !Flag("wcPhotosInDungeons", true)) {
            Park(a_s, "no pictures in dungeons (the settings)");
            return;
        }
        std::vector<Subject> subjects;
        if (!a_s.asked) subjects = Around(a_actor, a_s.key, a_s.used, a_wanted);
        else if (!a_s.used.contains(a_s.asked->key)) subjects.push_back(*a_s.asked);   // 2.6.1
        for (const auto& sub : subjects) {
            RE::NiPoint3 spot;
            float yaw = 0.0f;
            if ((sub.kind == Kind::Common || sub.kind == Kind::Food) && a_s.used.contains("@common")) continue;   // one common thing a session, at most
            const bool photo = a_s.asked ? sub.photo : WantPhoto(a_actor, sub);
            if (!a_s.asked && !photo && InDungeon(a_actor) && !Flag("wcSelfiesInDungeons", true)) continue;
            RE::NiPoint3 target;
            const auto retake = a_s.retakes.find(sub.key);
            // a retake for the light (they judged it too dark or washed out) is taken from the same spot
            const int attempt = retake == a_s.retakes.end() || a_s.lightFix.contains(sub.key) ? 0 : retake->second;
            if (photo ? !PlanPhoto(a_actor, sub, a_s.anchor, spot, yaw, target, a_s.noWalk, attempt) : !Plan(a_actor, sub, a_s.anchor, spot, yaw, a_s.noWalk)) {
                a_s.used.insert(sub.key);   // out of reach from here this session
                continue;
            }
            const float away = Dist2D(spot, a_actor->GetPosition());
            if (sub.ref && away > 70.0f && !Poses::Props(a_actor).empty()) {   // still holding the last pose's phone: not walking off like that
                Poses::Stop(a_actor);
                if (++a_s.unposeTries <= 3) {
                    a_s.step = Step::Gap;
                    a_s.stepAt = Clock::now() + 700ms;
                    return;
                }
                a_s.noWalk = true;   // it will not let go: the rest where they stand
                continue;
            }
            a_s.unposeTries = 0;
            a_s.cur = sub;
            a_s.cur.yaw = yaw;
            a_s.cur.photo = photo;
            if (photo) a_s.cur.at = target;
            a_s.spot = spot;
            a_s.progressAt = Clock::now();
            if (!a_s.asked && a_s.taken == 0 && a_s.used.size() <= 1) {
                const bool fitnessQuest = Contests::ActiveStat("fitness_shot");
                Undress::Consider(a_actor, fitnessQuest ? (sub.phrase + " — Oculory workout/training results quest is active (remove torso armor to show abs, legs, or glutes)") : sub.phrase, a_s.id);
            }
            if (sub.ref && away > 70.0f) {
                const float speed = (photo || away > 260.0f) ? 1.0f : 0.0f;   // 2.8.4: run closer for photos and longer approaches
                a_s.marker = PlaceMarker(a_actor, spot);
                auto marker = a_s.marker.get();
                WalkOn(a_s.id);
                if (marker && PathTo(a_actor, marker.get(), a_s.id, speed)) {
                    const char* verb = speed >= 0.8f ? "runs" : "walks";
                    const int msPerMeter = speed >= 0.8f ? 750 : 1250;
                    logger::info("Selfies: {} {} to {} ({:.1f} m)", a_s.name, verb, sub.name, away / 70.0f);
                    SetStatus(a_s.name + " " + verb + " to " + sub.name + " (" + std::to_string(a_s.taken + 1) + " of " + std::to_string(a_s.planned) + ")");
                    a_s.step = Step::Walk;
                    a_s.stepAt = Clock::now() + std::chrono::milliseconds(std::clamp(static_cast<int>(4500.0f + away / 70.0f * msPerMeter), 7000, 20000));
                    a_s.walkBest = away;
                    a_s.walkSpeed = speed;
                    a_s.walkLastPos = a_actor->GetPosition();
                    a_s.walkCheck = Clock::now() + 4s;
                    a_s.walkRetried = false;
                    a_s.reached = false;
                    a_s.walkStart = Clock::now();
                    return;
                }
                DropMarker(a_s);
                if (photo && sub.with) {
                    // Could not dispatch pathing to a distant/occluded person: skip rather than snapping from afar.
                    bool losUnused = false;
                    auto ref = sub.ref.get();
                    if (!ref || Dist2D(ref->GetPosition(), a_actor->GetPosition()) > kMaxPersonPhotoDist || !a_actor->HasLineOfSight(ref.get(), losUnused)) {
                        logger::debug("Selfies: {} could not be sent running to {}; skipping out-of-reach subject", a_s.name, sub.name);
                        a_s.used.insert(sub.key);
                        continue;
                    }
                }
                logger::debug("Selfies: {} could not be sent walking to {}; taken where they stand", a_s.name, sub.name);
            }
            a_s.turnFrom = a_actor->GetHeading(false);
            a_s.turnTo = yaw;
            a_s.turnAt = Clock::now();
            a_s.step = Step::Settle;
            a_s.stepAt = Clock::now() + 700ms;
            return;
        }
        if (a_s.asked) {
            Activity::Note(a_s.name, "could not take the picture they were asked for: " + a_s.asked->name + " is out of sight or reach from where they are");
            Finish(a_s, "it could not be taken from there");
            return;
        }
        Park(a_s, "nothing new in reach");
    }

    // ---- 2.6.1: asked for one in a talk (SkyrimNet's actions TakePhoto and TakeSelfie) ----------------------------------
    std::string Bare(std::string a_said)   // "a photo of the forge" -> "forge"
    {
        a_said = Util::Lower(Util::Trim(a_said));
        for (bool again = true; again;) {
            again = false;
            for (const std::string_view w : { "a photo of ", "a picture of ", "photo of ", "picture of ", "the ", "a ", "an ", "with ", "of ", "my ", "your ", "this ", "that ", "these ", "those " }) {
                if (a_said.starts_with(w)) a_said.erase(0, w.size()), again = true;
            }
        }
        while (!a_said.empty() && (a_said.back() == '.' || a_said.back() == '!' || a_said.back() == '?' || a_said.back() == '"')) a_said.pop_back();
        return a_said;
    }
    bool Shares(const std::string& a_a, const std::string& a_b)   // a word of four letters or more in common
    {
        std::stringstream in(a_a);
        for (std::string w; in >> w;) {
            if (w.size() >= 4 && a_b.find(w) != std::string::npos) return true;
        }
        return false;
    }
    Subject AskedSubject(RE::Actor* a_actor, bool a_photo, const std::string& a_said, const std::unordered_set<std::string>& a_wanted)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto said = Bare(a_said), me = Util::Lower(Util::PlayerName()), own = Util::Lower(NameOf(a_actor));
        const bool nothing = said.empty() || said == "none" || said == "nobody" || said == "no one" || said == "nothing" || said == "myself" || said == "themselves" || said == "just me" || said == own;
        const auto here = a_actor->GetPosition();
        RE::Actor* who = nullptr;
        if (!nothing && player && (said == me || said == "player" || said == "you" || said == "me" || said == "us" || said == "both of us")) who = player;
        if (!nothing && !who) {
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                float best = 3000.0f;
                for (auto& h : lists->highActorHandles) {
                    auto a = h.get();
                    if (Util::Gone(a.get()) || a.get() == a_actor || !a->Is3DLoaded() || a->IsChild()) continue;
                    const auto name = Util::Lower(NameOf(a.get()));
                    if (name.empty() || (name != said && !(said.size() >= 3 && (name.starts_with(said + " ") || name.ends_with(" " + said))) && said.find(name) == std::string::npos)) continue;
                    if (const float d = a->GetPosition().GetDistance(here); d < best) best = d, who = a.get();
                }
            }
        }
        const auto key = std::format("asked:{:08X}:{}", a_actor->GetFormID(), std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count());
        if (who) {
            const auto name = who->IsPlayerRef() ? Util::PlayerName() : NameOf(who);
            Subject s{ key, name, (a_photo ? "of " : "with ") + name, Kind::Person, 100 };
            s.ref = who->GetHandle();
            s.at = who->GetPosition();
            s.with = who->GetFormID();
            s.walk = true;
            s.yaw = who->GetAngleZ();
            s.distance = who->GetPosition().GetDistance(here);
            s.photo = a_photo;
            if (a_photo || !who->IsDead()) return s;
        }
        if (!nothing) {   // a thing, a place or the sky, as they find them for themselves
            const Subject* found = nullptr;
            const auto all = Around(a_actor, own, {}, a_wanted, true);
            for (const auto& s : all) {
                const auto name = Util::Lower(s.name);
                if (s.kind == Kind::Person) continue;
                if (name == said || Bare(name) == said) { found = &s; break; }
                if (!found && (name.find(said) != std::string::npos || Shares(said, name) || (s.kind == Kind::Sky && (said.find("sky") != std::string::npos || said.find("star") != std::string::npos)))) found = &s;
            }
            if (found) {
                auto s = *found;
                s.key = key;
                s.photo = a_photo;
                s.photoOnly = a_photo;
                if (a_photo) s.phrase = "of " + s.name;
                return s;
            }
        }
        if (!a_photo) {
            const auto place = Eyes::Place(a_actor);
            return Subject{ key, place.empty() ? std::string("themselves") : place, place.empty() ? std::string("where they are") : "at " + place, Kind::Place, 100 };
        }
        // Nothing here by that name: what you look at when you are by them ("take a photo of that"), else what is before them.
        Subject s{ key, nothing ? std::string("what is in front of them") : Util::Trim(a_said), "of " + (nothing ? std::string("what is in front of them") : Util::Trim(a_said)), Kind::Point, 100 };
        s.photo = s.photoOnly = true;
        const float yaw = a_actor->GetAngleZ();
        s.at = here + RE::NiPoint3{ std::sin(yaw), std::cos(yaw), 0.0f } * 600.0f + RE::NiPoint3{ 0.0f, 0.0f, 80.0f };
        s.radius = 120.0f;
        if (player && player->GetPosition().GetDistance(here) < 900.0f) {
            if (auto* pick = RE::CrosshairPickData::GetSingleton()) {
                if (auto ref = pick->GetActiveTarget().get(); ref && ref.get() != a_actor && ref->Is3DLoaded() && !ref->IsPlayerRef()) {
                    auto* actor = ref->As<RE::Actor>();
                    if (!actor || !actor->IsChild()) {
                        s.ref = ref->GetHandle();
                        s.at = ref->GetPosition();
                        if (auto* root = ref->Get3D()) s.radius = root->worldBound.radius;
                        return s;
                    }
                }
            }
            RE::NiPoint3 eye, look;
            if (auto* cam = RE::Main::WorldRootCamera(); cam && cam->WindowPointToRay(1, 1, eye, look, 2.0f, 2.0f)) s.at = eye + look * (700.0f / std::max(0.01f, look.Length()));
        }
        return s;
    }
    void GatherChoices(const std::unordered_set<std::string>& a_wanted)   // game thread
    {
        static Clock::time_point s_next{};
        const auto now = Clock::now();
        if (now < s_next || !Flag("wcAskedPictures", true)) return;
        s_next = now + 6s;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists || player->IsInCombat()) return;
        Around1 out;
        RE::Actor* nearest = nullptr;
        float best = 1500.0f;
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get()) || a->IsDead() || !a->Is3DLoaded() || a->IsChild() || !a->GetRace() || a->GetRace()->IsChildRace() || !a->GetRace()->HasKeywordString("ActorTypeNPC")) continue;
            const float d = a->GetPosition().GetDistance(player->GetPosition());
            const auto name = NameOf(a.get());
            if (d > 2000.0f || name.empty()) continue;
            if (out.people.size() < 24) out.people.emplace_back(a->GetFormID(), name);
            if (d < best) best = d, nearest = a.get();
        }
        out.people.emplace_back(0x14, Util::PlayerName());
        if (nearest) {
            for (const auto& s : Around(nearest, Util::Lower(NameOf(nearest)), {}, a_wanted, true)) {
                if (s.kind != Kind::Person && out.things.size() < 14 && std::find(out.things.begin(), out.things.end(), s.name) == out.things.end()) out.things.push_back(s.name);
            }
        }
        std::scoped_lock lock(g_mx);
        g_choices = std::move(out);
    }
    void TendAsked(const std::unordered_set<std::string>& a_wanted)   // game thread, once a second
    {
        GatherChoices(a_wanted);
        std::vector<AskedFor> all;
        {
            std::scoped_lock lock(g_mx);
            all.swap(g_askedFor);
        }
        const auto now = Clock::now();
        for (auto& q : all) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(q.fid);
            std::string why;
            bool wait = true;
            if (!actor || !actor->Is3DLoaded() || actor->IsDead()) why = "they are gone", wait = false;
            else if (now - q.at < 2500ms) why = "";   // the words first
            else if (Scenes::In(actor)) {   // where they are, by the arm alone
                if (q.photo) why = "their hands were busy", wait = false;
                else {
                    std::uint32_t id = 0;
                    if (q.post) {   // 2.6.3: no session there: its picture's own number, closed by ShotDone
                        std::scoped_lock lock(g_mx);
                        id = g_nextId++;
                        auto& shots = g_shots[id];
                        shots.who = NameOf(actor), shots.post = true, shots.words = q.words;
                    }
                    if (Scenes::SelfieNow(actor, &why, id)) continue;
                    if (id) {
                        std::scoped_lock lock(g_mx);
                        g_shots.erase(id);
                    }
                }
            } else if (const auto place = FreePlace(); !place || Selfies::Has(actor)) why = "others are taking pictures";
            else if (!Eyes::CanShoot()) why = "another picture was being taken";
            else if (!FreeNow(actor, 4000.0f)) why = Slate::Taken(actor) ? "the device was still in their hand" : BusyPackage(actor) ? "they had something to do" : "they were not standing free";
            else {
                const Turn turn(*place);
                auto subject = AskedSubject(actor, q.photo, q.said, a_wanted);
                g_parked.erase(q.fid);
                Begin(actor, 1, g_nextId++, 0, {}, false);
                g_active->asked = subject;
                g_active->said = q.said;
                g_active->askedUntil = q.until;
                g_active->post = q.post, g_active->words = q.words;
                if (q.post) {
                    std::scoped_lock lock(g_mx);
                    g_shots[g_active->id].post = true, g_shots[g_active->id].words = q.words;
                }
                logger::info("Selfies: {} was asked for a {} {}{}", g_active->name, q.photo ? "photo" : "selfie", subject.phrase, q.post ? ", to post" : "");
                Activity::Note(g_active->name, std::format("was asked for a {} {}{}", q.photo ? "photo" : "selfie", subject.phrase, q.post ? ", and to post it" : ""));
                Choose(actor, *g_active, a_wanted);
                continue;
            }
            if (wait && now < q.until) {
                std::scoped_lock lock(g_mx);
                g_askedFor.push_back(std::move(q));
                continue;
            }
            const auto name = actor ? NameOf(actor) : std::string{};
            logger::info("Selfies: {} did not take the {} they were asked for ({})", name, q.photo ? "photo" : "selfie", why);
            if (!name.empty()) Activity::Note(name, std::format("did not take the {} they were asked for: {}", q.photo ? "photo" : "selfie", why));
        }
    }

    void Shoot(RE::Actor* a_actor, Session& a_s)
    {
        Eyes::SelfieOrder order;
        order.session = a_s.id;
        order.subjectKey = a_s.cur.key;
        order.subjectName = a_s.cur.name;
        order.subjectKind = KindName(a_s.cur.kind);
        order.phrase = a_s.cur.phrase;
        order.with = a_s.cur.with;
        order.tilt = a_s.cur.tilt;
        order.kneel = a_s.cur.kneel;
        if (const auto r = a_s.retakes.find(a_s.cur.key); (r == a_s.retakes.end() || r->second == 0) && Flag("wcJudgePictures", true)) order.canRetake = true;
        if (const auto f = a_s.lightFix.find(a_s.cur.key); f != a_s.lightFix.end()) order.lightFix = f->second;
        if (a_s.cur.photo) {   // 1.17.0: a photo of it: they are not in it, nobody is "with" them
            order.photo = true;
            order.at = a_s.cur.at;
            order.why = a_s.asked ? std::string("they were asked to take it") : PhotoWhy(a_s.cur);
            order.of = order.with;   // 2.6.1
            order.with = 0;
            order.kneel = false;
            order.phrase = a_s.cur.photoOnly || a_s.cur.phrase.starts_with("of ") ? a_s.cur.phrase : "of " + a_s.cur.name;
        }
        if (Eyes::Selfie(a_actor, order)) {
            SetStatus(a_s.name + ": " + (a_s.cur.photo ? "photo " : "selfie ") + std::to_string(a_s.taken + 1) + " of " + std::to_string(a_s.planned) + ", " + order.phrase);
            a_s.step = Step::Shoot;
            a_s.stepAt = Clock::now() + 15s;
            a_s.shotAt = Clock::now();
            a_s.progressAt = Clock::now();
            return;
        }
        if (a_s.cur.photo && Eyes::CanShoot()) {   // the device could not be set for a photo: a selfie of it, or the next subject
            if (a_s.cur.photoOnly) {
                a_s.used.insert(a_s.cur.key);
                a_s.step = Step::Gap;
                a_s.stepAt = Clock::now() + 500ms;
            } else {
                a_s.cur.photo = false;
            }
            return;
        }
        if (Clock::now() - a_s.progressAt > 6s) Park(a_s, "the camera was busy");
    }

    // Something they have to do, or someone who needs them: the session pauses. "" when nothing is in the way.
    std::string InTheWay(RE::Actor* a_actor, Session& a_s)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!a_actor || !a_actor->Is3DLoaded() || a_actor->IsDead()) return "they are gone";
        if (a_actor->IsInCombat() || (player && player->IsInCombat())) return "a fight";
        {
            std::scoped_lock lock(g_mx);
            if (const auto it = g_hits.find(a_s.fid); it != g_hits.end() && Clock::now() - it->second < 2s) return "a hit";
        }
        const auto* state = a_actor->AsActorState();
        if (state && state->IsWeaponDrawn()) return "a weapon out";
        if (state && state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) return "they sat down";
        if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && topics->speaker && topics->speaker.get().get() == a_actor && a_s.step != Step::Shoot) return "a talk";   // 2.1.7: a selfie under way goes on; they do not walk off mid-talk
        if (Sandbox::AskedAway(a_actor)) return "asked to put it away";
        if (a_s.step != Step::Walk && BusyPackage(a_actor)) return "something to do";   // (the walk itself may change the package)
        if (a_actor->IsPlayerTeammate() && player && player->GetPosition().GetDistance(a_actor->GetPosition()) > 950.0f) return "the player walked off";
        if (player && player->IsSneaking() && a_s.step == Step::Walk) return "the player is sneaking";
        if (a_s.step != Step::Walk && a_s.step != Step::Shoot && a_actor->IsMoving() && Clock::now() - a_s.progressAt > 1500ms) return "they moved off";
        return {};
    }
}

namespace Selfies
{
    class Sinks :
        public RE::BSTEventSink<RE::TESDeathEvent>,
        public RE::BSTEventSink<RE::TESHitEvent>,
        public RE::BSTEventSink<RE::LocationCleared::Event>,
        public RE::BSTEventSink<RE::LocationDiscovery::Event>,
        public RE::BSTEventSink<RE::DragonSoulsGained::Event>
    {
    public:
        static Sinks* Get()
        {
            static Sinks sinks;
            return &sinks;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
        {
            Util::Safely("Selfies: a death", [&] {
                if (!a_event || !a_event->dead || !a_event->actorDying || !g_worldReady.load()) return;
                auto* victim = a_event->actorDying->As<RE::Actor>();
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (!victim || victim->IsPlayerRef() || !player || victim->GetPosition().GetDistance(player->GetPosition()) > 4000.0f) return;
                const auto name = NameOf(victim);
                if (name.empty()) return;
                auto* race = victim->GetRace();
                const auto key = Util::Lower(name + " | " + (race && race->GetFullName() ? Util::GameText(race->GetFullName()) : std::string{}));
                for (const auto& r : WorldChat::Roster()) {
                    if (Util::Lower(r.name) == Util::Lower(name)) return;   // a friend of the channel: no trophy
                }
                auto* base = victim->GetActorBase();
                const bool unique = base && base->IsUnique();
                Kill k;
                k.ref = victim->GetFormID();
                k.at = Clock::now();
                for (const auto& f : kFoes) {
                    if (key.find(f.word) == std::string::npos) continue;
                    if (std::string_view(f.word) == "dragon" && key.find("dragon priest") != std::string::npos) continue;
                    k.score = f.score;
                    k.big = f.big;
                    const bool isDragon = std::string_view(f.word) == "dragon";
                    k.name = unique ? (isDragon ? "the dragon " + name : name) : Article(Util::Lower(name));
                    break;
                }
                if (!k.score && unique && victim->IsHostileToActor(player)) {
                    k.score = 85;
                    k.name = name;
                }
                if (!k.score) return;
                std::scoped_lock lock(g_mx);
                std::erase_if(g_kills, [](const Kill& x) { return Clock::now() - x.at > 15min; });
                g_kills.push_back(std::move(k));
            });
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
        {
            if (a_event && a_event->target && g_worldReady.load()) {
                const auto fid = a_event->target->GetFormID();
                if (g_active && g_active->fid == fid) {
                    std::scoped_lock lock(g_mx);
                    g_hits[fid] = Clock::now();
                }
                if (a_event->target->IsPlayerRef()) g_playerFought = Clock::now();
            }
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::LocationCleared::Event*, RE::BSTEventSource<RE::LocationCleared::Event>*) override
        {
            Util::Safely("Selfies: a place cleared", [&] {
                auto* player = RE::PlayerCharacter::GetSingleton();
                const auto name = player ? LocName(player->GetCurrentLocation()) : std::string{};
                if (name.empty()) return;
                std::scoped_lock lock(g_mx);
                // The last foe slain just before is the place's boss (the game clears a place when its boss dies).
                for (auto it = g_kills.rbegin(); it != g_kills.rend(); ++it) {
                    if (Clock::now() - it->at < 15s) {
                        it->boss = true;
                        it->score = std::max(it->score, 85);
                    }
                    break;
                }
                g_moments.push_back({ "moment:cleared:" + Util::Lower(name), name + " cleared", "just after clearing " + name, Clock::now() + 10min });
            });
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::LocationDiscovery::Event* a_event, RE::BSTEventSource<RE::LocationDiscovery::Event>*) override
        {
            Util::Safely("Selfies: a place found", [&] {
                if (!a_event || !a_event->mapMarkerData) return;
                const char* raw = a_event->mapMarkerData->locationName.GetFullName();
                if (!raw || !*raw) return;
                const auto name = Util::GameText(raw);
                std::scoped_lock lock(g_mx);
                g_moments.push_back({ "moment:found:" + Util::Lower(name), name + " found", "having just found " + name, Clock::now() + 10min });
            });
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::BSEventNotifyControl ProcessEvent(const RE::DragonSoulsGained::Event*, RE::BSTEventSource<RE::DragonSoulsGained::Event>*) override
        {
            g_lastSoul = Clock::now();
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    void SetWorldReady(bool a_ready)
    {
        g_worldReady = a_ready;
        if (a_ready) {
            Util::RunOnGameThread([]() {
                static bool done = false;
                if (!done) {
                    done = true;
                    if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
                        holder->AddEventSink<RE::TESDeathEvent>(Sinks::Get());
                        holder->AddEventSink<RE::TESHitEvent>(Sinks::Get());
                    }
                    if (auto* src = RE::LocationCleared::GetEventSource()) src->AddEventSink(Sinks::Get());
                    if (auto* src = RE::LocationDiscovery::GetEventSource()) src->AddEventSink(Sinks::Get());
                    if (auto* src = RE::DragonSoulsGained::GetEventSource()) src->AddEventSink(Sinks::Get());
                    logger::info("Selfies: watching for kills, hits, places found and cleared, and dragon souls");
                }
            });
            g_nextSession = Clock::now() + 2min;
            return;
        }
        Util::RunOnGameThread([]() {   // a load: sessions under way are dropped (their pictures stay in the bank)
            for (std::size_t i = 0; i < g_sessions.size(); ++i) {
                const Turn turn(i);
                if (g_active) {
                    DropMarker(*g_active);
                    MarkBusy(g_active->fid, false);
                }
                g_active.reset();
            }
            {
                std::scoped_lock lock(g_walkMx);
                g_walks.clear();
            }
            g_parked.clear();
            g_still.clear();
            std::scoped_lock lock(g_mx);
            g_kills.clear();
            g_moments.clear();
            g_hits.clear();
            std::erase_if(g_shots, [](const auto& p) { return !p.second.closed || p.second.kept.empty(); });   // what was finished still posts
        });
    }

    void Wait(Clock::duration a_for) { g_nextSession = std::max(g_nextSession, Clock::now() + a_for); }
    bool Busy() { return Active() > 0; }

    void ShotDone(std::uint32_t a_session, bool a_ok, const std::string& a_why)
    {
        const auto place = PlaceOf(a_session);
        if (!place) {   // 2.6.3: a scene's picture to post: nothing else ends it
            bool post = false;
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_shots.find(a_session); it != g_shots.end()) post = it->second.post && !it->second.closed;
            }
            if (post) Close(a_session);
            return;
        }
        const Turn turn(*place);
        auto& s = *g_active;
        s.progressAt = Clock::now();
        Unpose(s.fid);   // back to their normal stance after every selfie, for sure
        if (a_ok) {
            ++s.taken;
            s.fails = 0;
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid); actor && Undress::Active(actor)) Undress::Shot(actor);
            s.stopping = false;   // a stop asked while the frame was being drawn: the shot made it, the next check decides
            s.used.insert(s.cur.key);
            if (s.cur.kind == Kind::Common || s.cur.kind == Kind::Food) s.used.insert("@common");
            {
                std::scoped_lock lock(g_mx);
                g_memory[s.key][s.cur.key] = Had{ GameDay(), s.cur.name };
                g_withYou.push_back(s.cur.with == 0x14);
                while (g_withYou.size() > 12) g_withYou.pop_front();
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid); actor) {
                    if (const auto realm = RealmOf(actor); IsNoSignal(realm) && Flag("wcNoSignal", true)) g_shots[s.id].realm = Pretty(realm);
                }
            }
            if (s.taken >= s.planned) {
                Finish(s, "all taken");
                return;
            }
            s.step = Step::Gap;
            s.stepAt = Clock::now() + 1200ms;
            return;
        }
        const bool interrupted = s.stopping || a_why == "they moved" || a_why == "they were busy" || a_why == "they are gone" || a_why == "they came into sight" ||
                                 a_why == "the game is loading";
        if (interrupted) {
            Park(s, s.stopping ? "stopped" : a_why);
            return;
        }
        s.used.insert(s.cur.key);   // that subject did not work out: another one
        const bool subjectLost = a_why == "subject is out of sight" || a_why == "subject moved too far away" || a_why == "subject is gone";
        if (!subjectLost && ++s.fails >= 2) {
            Finish(s, "two shots failed");
            return;
        }
        s.step = Step::Gap;
        s.stepAt = Clock::now() + 1200ms;
    }

    void Expect(std::uint32_t a_session)
    {
        std::scoped_lock lock(g_mx);
        if (auto it = g_shots.find(a_session); it != g_shots.end()) ++it->second.waiting;
    }

    void Rejected(std::uint32_t a_session, const std::string& a_subjectKey, const std::string& a_why, bool a_poor, int a_lightFix)
    {
        {
            std::scoped_lock lock(g_mx);
            if (auto it = g_shots.find(a_session); it != g_shots.end()) it->second.waiting = std::max(0, it->second.waiting - 1);
        }
        // The session is the game thread's: the subject goes back there, once (not done this session, not remembered as
        // had), to be taken again from another angle.
        Util::RunOnGameThread([a_session, key = a_subjectKey, why = a_why, a_poor, a_lightFix]() {
            const auto forget = [&](const std::string& a_npcKey) {
                std::scoped_lock lock(g_mx);
                if (auto m = g_memory.find(a_npcKey); m != g_memory.end()) m->second.erase(key);
            };
            if (const auto place = PlaceOf(a_session)) {
                const Turn turn(*place);
                auto& s = *g_active;
                const int n = ++s.retakes[key];
                if (s.taken > 0) --s.taken;
                if (n <= 1 && !key.empty()) {
                    s.used.erase(key);
                    forget(s.key);
                    if (a_lightFix) s.lightFix[key] = a_lightFix;
                    if (a_poor) logger::info("Selfies: {} did not like how it came out ({}); taking it again", s.name, why);
                    else logger::info("Selfies: {}'s picture was no good ({}); it is taken again from another angle", s.name, why);
                } else {
                    s.used.insert(key);
                    logger::info("Selfies: {}'s picture was no good again ({}); that subject is left", s.name, why);
                }
                return;
            }
            for (auto& [fid, p] : g_parked) {
                if (p.id != a_session) continue;
                if (!key.empty()) {
                    p.used.erase(key);
                    forget(p.key);
                    ++p.left;
                }
                logger::info("Selfies: {}'s picture was no good ({}); it is taken again when the session resumes", p.name, why);
                return;
            }
            logger::info("Selfies: a picture was no good ({}); the session is over", why);
        });
    }

    void Kept(std::uint32_t a_session, const std::string& a_file, const std::string& a_description, const std::string&)
    {
        std::scoped_lock lock(g_mx);
        auto it = g_shots.find(a_session);
        if (it == g_shots.end()) return;
        it->second.waiting = std::max(0, it->second.waiting - 1);
        if (!a_file.empty()) it->second.kept.emplace_back(a_file, a_description);
    }

    void FrameOf();
    void Frame()
    {
        if (!g_worldReady.load()) return;
        for (std::size_t i = 0; i < g_sessions.size(); ++i) {
            if (!g_sessions[i]) continue;
            const Turn turn(i);
            FrameOf();
        }
    }
    void FrameOf()
    {
        auto& s = *g_active;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(s.fid);
        if (!actor || !actor->Is3DLoaded()) {   // unloaded: what they took still posts
            logger::info("Selfies: {} is gone; the session ends", s.name);
            Finish(s, "they are gone");
            return;
        }
        if (s.step != Step::Gap) {
            if (const auto why = InTheWay(actor, s); !why.empty()) {
                if (s.step == Step::Shoot) {
                    const auto id = s.id;
                    s.stopping = true;
                    Eyes::Interrupt(actor, why.c_str());   // ends the pose; ShotDone parks the session (and resets g_active)
                    if (g_active && g_active->id == id && !Eyes::Busy(actor)) Park(*g_active, why);
                } else {
                    Park(s, why);
                }
                return;
            }
        }
        const auto now = Clock::now();
        switch (s.step) {
        case Step::Walk:
            {
                const auto actorPos = actor->GetPosition();
                const float left = Dist2D(actorPos, s.spot);
                const bool ended = WalkEnded(s.id);
                const auto startSettle = [&]() {
                    s.walkFails = 0;
                    s.turnFrom = actor->GetHeading(false);
                    s.turnTo = s.cur.yaw;
                    s.turnAt = now;
                    s.step = Step::Settle;
                    s.stepAt = now + 800ms;
                    s.progressAt = now;
                };
                // 2.8.4: while running up for a photo of a person, track them live and stop as soon as we reach
                // ideal photo range with an unobstructed line of sight (no walls/pillars between us).
                if (s.cur.photo && s.cur.with) {
                    auto* target = RE::TESForm::LookupByID<RE::Actor>(s.cur.with);
                    if (!target || !target->Is3DLoaded() || target->IsDead()) {
                        DropMarker(s);
                        actor->EvaluatePackage(true, false);
                        s.used.insert(s.cur.key);
                        s.step = Step::Gap;
                        s.stepAt = now + 400ms;
                        break;
                    }
                    const float liveDist = Dist2D(actorPos, target->GetPosition());
                    bool losUnused = false;
                    if (liveDist <= kPersonPhotoWant * 1.35f && liveDist >= 65.0f && actor->HasLineOfSight(target, losUnused)) {
                        DropMarker(s);
                        actor->EvaluatePackage(true, false);
                        s.cur.at = PhotoTargetOf(target, target->GetPosition());
                        s.cur.yaw = YawOf(Flat(s.cur.at - actorPos));
                        startSettle();
                        break;
                    }
                }
                const bool moved = Dist2D(actorPos, s.walkLastPos) >= 45.0f;
                const bool closer = left <= s.walkBest - 30.0f;
                if (now > s.walkCheck && (closer || moved)) {   // getting closer or actively routing around an obstacle
                    s.walkBest = std::min(s.walkBest, left);
                    s.walkLastPos = actorPos;
                    s.walkCheck = now + 4s;
                }
                const bool stalled = now > s.walkCheck && !closer && !moved;
                const auto tryDirect = [&]() -> bool {
                    if (s.walkRetried || !s.cur.ref) return false;
                    s.walkRetried = true;
                    RE::TESObjectREFR* to = nullptr;
                    if (s.cur.with) to = RE::TESForm::LookupByID<RE::Actor>(s.cur.with);
                    RE::NiPointer<RE::TESObjectREFR> thing;
                    if (!to) {
                        thing = s.cur.ref.get();
                        to = thing.get();
                    }
                    if (!to) return false;
                    const float toDist = Dist2D(actorPos, to->GetPosition());
                    WalkOn(s.id);
                    if (PathTo(actor, to, s.id, s.walkSpeed)) {
                        DropMarker(s);
                        const int msPerMeter = s.walkSpeed >= 0.8f ? 750 : 1250;
                        logger::debug("Selfies: {} could not path to the spot by {}; going straight to {}", s.name, s.cur.name, s.cur.with ? "them" : "it");
                        s.walkBest = toDist;
                        s.walkLastPos = actorPos;
                        s.walkCheck = now + 4s;
                        s.stepAt = now + std::chrono::milliseconds(std::clamp(static_cast<int>(4500.0f + toDist / 70.0f * msPerMeter), 7000, 18000));
                        s.reached = true;
                        return true;
                    }
                    WalkEnds(s.id, false);
                    return false;
                };
                // 2.0.5 / 2.8.4: if the marker spot is off navmesh or stalled behind furniture/stairs, retry once straight to the subject.
                if (!s.walkRetried && left >= 80.0f && ((ended && !WalkOk(s.id) && now < s.walkStart + 6s) || stalled)) {
                    if (tryDirect()) break;
                }
                const bool arrived = ended && WalkOk(s.id) && s.reached;   // straight to it, and there
                if (left < 80.0f || (ended && left < 220.0f) || (now > s.stepAt && left < 220.0f) || arrived) {
                    DropMarker(s);
                    if (s.cur.photo && s.cur.ref) {
                        auto ref = s.cur.ref.get();
                        auto* target = s.cur.with ? RE::TESForm::LookupByID<RE::Actor>(s.cur.with) : nullptr;
                        if (!ref || (s.cur.with && (!target || !target->Is3DLoaded() || target->IsDead()))) {
                            s.used.insert(s.cur.key);
                            s.step = Step::Gap;
                            s.stepAt = now + 400ms;
                            break;
                        }
                        s.cur.at = PhotoTargetOf(ref.get(), s.cur.at);
                        s.cur.yaw = YawOf(Flat(s.cur.at - actorPos));
                        const float liveDist = Dist2D(actorPos, ref->GetPosition());
                        bool losUnused = false;
                        const bool hasLos = ref.get() == actor || actor->HasLineOfSight(ref.get(), losUnused);
                        const bool tooFar = target && liveDist > kMaxPersonPhotoDist + 30.0f;
                        if (!hasLos || tooFar) {
                            if (target && liveDist <= 1600.0f && tryDirect()) break;
                            actor->EvaluatePackage(true, false);
                            logger::info("Selfies: {} skips photo of {} ({}, {:.1f} m)", s.name, s.cur.name, !hasLos ? "no line of sight" : "moved too far away", liveDist / 70.0f);
                            s.used.insert(s.cur.key);
                            s.step = Step::Gap;
                            s.stepAt = now + 500ms;
                            break;
                        }
                    } else if (arrived && left >= 220.0f && !s.cur.with) {   // from here: their back to it
                        s.cur.yaw = YawOf(Flat(actorPos - s.cur.at));
                    }
                    if (ended && !WalkOk(s.id) && left >= 80.0f) logger::debug("Selfies: {} stopped {:.1f} m short of {}", s.name, left / 70.0f, s.cur.name);
                    startSettle();
                } else if (ended || now > s.stepAt || stalled) {
                    DropMarker(s);
                    actor->EvaluatePackage(true, false);
                    if (++s.walkFails >= 2) {
                        logger::info("Selfies: {} could not get to {}; the rest of the session where they stand", s.name, s.cur.name);
                        s.noWalk = true;
                    } else {
                        logger::info("Selfies: {} could not get to {}; trying another subject", s.name, s.cur.name);
                    }
                    s.used.insert(s.cur.key);
                    if (++s.skips >= 4) {
                        Park(s, "nowhere to get to");
                        return;
                    }
                    s.step = Step::Gap;
                    s.stepAt = now + 500ms;
                }
                break;
            }
        case Step::Settle:
            if (!std::isnan(s.turnFrom) && !std::isnan(s.turnTo)) {   // the turn, eased over 500 ms
                const float t = std::clamp(std::chrono::duration<float>(now - s.turnAt).count() / 0.5f, 0.0f, 1.0f);
                float d = s.turnTo - s.turnFrom;
                while (d > RE::NI_PI) d -= RE::NI_TWO_PI;
                while (d < -RE::NI_PI) d += RE::NI_TWO_PI;
                const float e = t * t * (3.0f - 2.0f * t);
                actor->SetHeading(s.turnFrom + d * e);
                if (t >= 1.0f) s.turnFrom = std::numeric_limits<float>::quiet_NaN();
            }
            if (now >= s.stepAt) {
                // 2.8.4: re-verify live target, range, and line of sight right before striking the photo pose.
                if (s.cur.photo && s.cur.ref) {
                    auto ref = s.cur.ref.get();
                    auto* target = s.cur.with ? RE::TESForm::LookupByID<RE::Actor>(s.cur.with) : nullptr;
                    bool losUnused = false;
                    const float liveDist = ref ? Dist2D(actor->GetPosition(), ref->GetPosition()) : 99999.0f;
                    const bool gone = !ref || (s.cur.with && (!target || !target->Is3DLoaded() || target->IsDead()));
                    const bool blocked = !gone && ref.get() != actor && !actor->HasLineOfSight(ref.get(), losUnused);
                    const bool tooFar = !gone && target && liveDist > kMaxPersonPhotoDist + 40.0f;
                    if (gone || blocked || tooFar) {
                        logger::info("Selfies: {} cancels photo of {} before posing ({}, {:.1f} m)", s.name, s.cur.name,
                            gone ? "gone" : blocked ? "no line of sight" : "too far away", liveDist / 70.0f);
                        s.used.insert(s.cur.key);
                        s.step = Step::Gap;
                        s.stepAt = now + 500ms;
                        break;
                    }
                    s.cur.at = PhotoTargetOf(ref.get(), s.cur.at);
                    s.cur.yaw = YawOf(Flat(s.cur.at - actor->GetPosition()));
                }
                // In place: anything they chose to take off for these selfies comes off now, before the pose (1.16.0)
                if (const int u = Undress::Prepare(actor, s.id); u != 0) {
                    s.stepAt = now + (u == 2 ? 1200ms : 300ms);
                    s.progressAt = now;
                    break;
                }
                if (!std::isnan(s.cur.yaw)) actor->SetHeading(s.cur.yaw);   // their AI may have turned them meanwhile
                Shoot(actor, s);
            }
            break;
        case Step::Shoot:
            if (now > s.stepAt) {   // Eyes ends every pose itself; this is only a last guard
                // 2.1.5: a shot is the taps before it (3 to 5 s), the pose and the picture, then about 10 s of tapping to post
                // it (2.0.9), so 15 s ran out before Eyes was done (four of four retakes in one session "never came back"),
                // and a menu that paused the game meanwhile used it up too. While Eyes still has them, it is not over.
                if (Eyes::Busy(actor) && now - s.shotAt < 90s) {
                    s.stepAt = now + 2s;
                    break;
                }
                logger::info("Selfies: {}'s shot never came back; the session pauses", s.name);
                Park(s, "the shot never came back");
            }
            break;
        default:
            break;
        }
    }

    void Tail()
    {
        std::string tail;
        const auto wait = std::chrono::duration_cast<std::chrono::seconds>(g_nextSession - Clock::now()).count();
        if (!Active() && wait > 0) tail = std::format("next session in {}:{:02}", wait / 60, wait % 60);
        if (const int n = Active(); n > 1) tail = std::to_string(n) + " at once";
        if (!g_parked.empty()) tail += (tail.empty() ? "" : "; ") + std::to_string(g_parked.size()) + " paused";
        std::scoped_lock lock(g_mx);
        g_statusTail = std::move(tail);
    }

    void Tick(const std::unordered_set<std::string>& a_wanted)
    {
        if (!g_worldReady.load()) return;
        const auto now = Clock::now();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return;
        struct OnExit
        {
            ~OnExit() { Tail(); }
        } onExit;

        // Who has been still and free, and since when; the player's own stillness.
        if (player->GetPosition().GetDistance(g_playerStill.at) > 60.0f || player->IsInCombat()) g_playerStill = { player->GetPosition(), now };
        if (player->IsInCombat()) g_playerFought = now;
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            std::set<RE::FormID> seen;
            for (auto& h : lists->highActorHandles) {
                auto a = h.get();
                if (Util::Gone(a.get())) continue;
                const char* raw = a->GetDisplayFullName();
                if (!raw || !*raw || !a_wanted.contains(Util::Lower(Util::GameText(raw)))) continue;
                seen.insert(a->GetFormID());
                auto& st = g_still[a->GetFormID()];
                if (!FreeNow(a.get()) || a->GetPosition().GetDistance(st.at) > 40.0f) st = { a->GetPosition(), now };
            }
            std::erase_if(g_still, [&](const auto& p) { return !seen.contains(p.first); });
        }
        {   // old events go; finished sessions post when their descriptions are in
            std::vector<std::pair<std::uint32_t, Shots>> due;
            const auto here = RealmOf(player);
            {
                std::scoped_lock lock(g_mx);
                std::erase_if(g_kills, [&](const Kill& k) { return now - k.at > 15min; });
                std::erase_if(g_moments, [&](const Moment& m) { return now > m.until; });
                std::erase_if(g_hits, [&](const auto& p) { return now - p.second > 10s; });
                for (auto it = g_shots.begin(); it != g_shots.end();) {
                    auto& sh = it->second;
                    if (!sh.closed || (sh.waiting > 0 && now - sh.closedAt < 2min)) { ++it; continue; }
                    if (!sh.realm.empty() && IsNoSignal(here) && Flag("wcNoSignal", true)) { ++it; continue; }   // still where the hum does not reach
                    if (sh.kept.empty() && sh.post) logger::info("Selfies: {}'s selfie to post is not posted (it was not taken, did not come out well, or is one that is not posted: wcNsfwPost)", sh.who);
                    if (!sh.kept.empty()) due.emplace_back(it->first, std::move(sh));
                    it = g_shots.erase(it);
                }
            }
            for (auto& [id, sh] : due) {
                if (sh.post) {   // 2.6.3
                    logger::info("Selfies: {}'s selfie goes to World chat as they were asked ({})", sh.who, sh.words.empty() ? "their own words follow" : "with their words");
                    WorldChat::SelfieAsked(sh.who, sh.kept, sh.words, sh.realm);
                    continue;
                }
                logger::info("Selfies: {}'s post with {} of their {} new selfie(s) is queued{}", sh.who, std::min<int>(Num("wcPostPicsMax", 3, 1, 6), static_cast<int>(sh.kept.size())),
                    sh.kept.size(), sh.realm.empty() ? std::string{} : " (taken in " + sh.realm + ", where the resonance does not reach)");
                WorldChat::SelfiePost(sh.who, sh.kept, sh.realm);
            }
        }
        for (auto it = g_parked.begin(); it != g_parked.end();) {   // paused half an hour: the session ends
            if (now - it->second.since < 30min) { ++it; continue; }
            logger::info("Selfies: {}'s paused session ends ({} taken)", it->second.name, it->second.taken);
            Close(it->second.id);
            it = g_parked.erase(it);
        }

        for (std::size_t i = 0; i < g_sessions.size(); ++i) {
            if (!g_sessions[i]) continue;
            const Turn turn(i);
            if (!On()) {
                Park(*g_active, "selfies were turned off");
                continue;
            }
            // a session under way: a guard against one that stopped making progress
            if (now - g_active->progressAt > 45s) Park(*g_active, "no progress");
            else if ((g_active->step == Step::Gap && now >= g_active->stepAt) || g_active->step == Step::Choose) {
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(g_active->fid)) Choose(actor, *g_active, a_wanted);
            }
        }
        TendAsked(a_wanted);   // 2.6.1
        const auto place = FreePlace();
        if (!On() || !place) return;
        const Turn turn(*place);
        const bool others = Active() > 0;
        if (const auto overlay = Input::Overlay(); !Eyes::Hidden() && !Screen::QuickReady() && !overlay.empty()) {   // nothing starts while a menu or a window would be in the picture
            static std::string last;
            if (overlay != last) logger::debug("Selfies: waiting while {} is open", overlay);
            last = overlay;
            return;
        }
        if (!Eyes::CanShoot() || player->IsInCombat() || player->IsSneaking() || now < g_nextLook) return;
        // 2.1.6 (wcAuto): no waits: a session begins when someone who has come to rest has something new around them to take
        // one with (Around: what they have had is remembered), and is as long as there is something new. Whoever has not had
        // a turn for longest goes first.
        const bool automatic = Slate::Auto();
        const float idle = automatic ? 3.0f : static_cast<float>(Num("wcSelfieIdleSeconds", 20, 0, 300));
        const bool cooled = automatic || now >= g_nextSession;
        static std::map<RE::FormID, int> s_turn;
        static int s_turns = 0;

        // Paused sessions first (no cooldown), then a trophy (no cooldown), then anyone when the cooldown is over.
        struct Option
        {
            float score;
            RE::Actor* actor;
            bool resume;
        };
        std::vector<Option> options;
        bool trophy = false;
        {
            std::scoped_lock lock(g_mx);
            trophy = !g_kills.empty() || std::any_of(g_moments.begin(), g_moments.end(), [](const Moment& m) { return m.key.starts_with("moment:cleared") || m.key.starts_with("moment:found"); });
        }
        static std::mt19937 rng{ std::random_device{}() };
        std::uniform_real_distribution<float> jitter(0.0f, 30.0f);
        for (const auto& [fid, st] : g_still) {
            auto* a = RE::TESForm::LookupByID<RE::Actor>(fid);
            if (!a || Has(a) || !FreeNow(a) || FreeFor(a) < idle) continue;
            const float d = a->GetPosition().GetDistance(player->GetPosition());
            if (d > Far()) continue;
            if (a->IsPlayerTeammate() && PlayerStillFor() < idle) continue;
            const bool resume = g_parked.contains(fid);
            const bool retake = g_retake.contains(Util::Lower(Util::GameText(a->GetDisplayFullName())));   // 2.1.1
            if (!resume && !retake && !cooled && !(trophy && a->IsPlayerTeammate())) continue;
            const auto turn = s_turn.find(fid);
            const float waited = !automatic ? 0.0f : turn == s_turn.end() ? 600.0f : 60.0f * static_cast<float>(std::min(10, s_turns - turn->second));
            options.push_back({ waited + (resume ? 500.0f : 0.0f) + (retake ? 800.0f : 0.0f) + (a->IsPlayerTeammate() ? 120.0f : 0.0f) + (Minds::Drive(Util::GameText(a->GetDisplayFullName()), "picture") > 1.0 ? 300.0f : 0.0f) - d * 0.02f + jitter(rng), a, resume });   // 2.7.1: a quest of theirs asks for pictures
        }
        std::sort(options.begin(), options.end(), [](const Option& x, const Option& y) { return x.score > y.score; });
        for (const auto& o : options) {
            const auto name = Util::GameText(o.actor->GetDisplayFullName());
            const auto key = Util::Lower(name);
            if (::InDungeon(o.actor) && !Flag("wcSelfiesInDungeons", true) && !Flag("wcPhotosInDungeons", true)) continue;   // the settings (1.17.0)
            std::set<std::string> used;
            if (o.resume) used = g_parked[o.actor->GetFormID()].used;
            const auto subjects = ::Around(o.actor, key, used, a_wanted);
            bool reachable = false, special = false;
            int fresh = 0;   // how many new things there are for them here
            for (const auto& sub : subjects) {
                RE::NiPoint3 spot;
                float yaw;
                if (sub.kind == Kind::Common || sub.kind == Kind::Food) continue;   // a forge or a meal is no reason to start (or resume): only something interesting
                if (Plan(o.actor, sub, o.actor->GetPosition(), spot, yaw)) {
                    if (!reachable) special = sub.kind == Kind::Trophy || sub.kind == Kind::Moment;
                    reachable = true;
                    if (!automatic || ++fresh >= 12) break;
                }
            }
            if (!reachable) continue;
            s_turn[o.actor->GetFormID()] = ++s_turns;
            const auto again = g_retake.find(key);   // 2.1.1: their selfies are taken again (Retake all)
            if (!o.resume && !cooled && !special && again == g_retake.end()) continue;   // before the wait is over, only for a trophy or a moment
            if (o.resume) {
                auto p = std::move(g_parked[o.actor->GetFormID()]);
                g_parked.erase(o.actor->GetFormID());
                Begin(o.actor, p.taken + p.left, p.id, p.taken, std::move(p.used), true);
            } else if (again != g_retake.end()) {
                const int count = again->second;
                g_retake.erase(again);
                logger::info("Selfies: {} takes their {} selfie(s) again", name, count);
                Begin(o.actor, count, g_nextId++, 0, {}, false);
            } else {
                Begin(o.actor, automatic ? fresh : Num("wcSelfiesPerSession", 8, 1, 25), g_nextId++, 0, {}, false);
            }
            Choose(o.actor, *g_active, a_wanted);
            if (AtOnce() > 1) g_nextLook = now + std::chrono::seconds(others ? 6 + rng() % 14 : 4 + rng() % 8);   // 2.5.0: never all at the same moment
            return;
        }
        if (!options.empty()) g_nextLook = now + 5s;   // nobody had anything new around them: look again in a while
        if (cooled) SetStatus("waiting for someone free with something new around them");
    }

    bool Has(RE::Actor* a_actor) { return a_actor && std::any_of(g_sessions.begin(), g_sessions.end(), [&](const auto& a_s) { return a_s && a_s->fid == a_actor->GetFormID(); }); }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json out = json::object();
        const double today = GameDay();
        for (const auto& [npc, subjects] : g_memory) {
            json list = json::object();
            for (const auto& [key, had] : subjects) {
                if (today - had.day < 120.0) list[key] = { had.day, had.name };
            }
            if (!list.empty()) out[npc] = std::move(list);
        }
        return out;
    }
    void Load(const json& a_j)
    {
        std::scoped_lock lock(g_mx);
        g_memory.clear();
        if (!a_j.is_object()) return;
        for (const auto& [npc, subjects] : a_j.items()) {
            if (!subjects.is_object()) continue;
            for (const auto& [key, had] : subjects.items()) {
                if (had.is_array() && had.size() == 2 && had[0].is_number() && had[1].is_string()) g_memory[npc][key] = Had{ had[0].get<double>(), had[1].get<std::string>() };
            }
        }
    }
    void Revert()
    {
        std::scoped_lock lock(g_mx);
        g_memory.clear();
        g_retake.clear();
        g_askedFor.clear();   // 2.6.1 (under the lock above)
        g_choices = {};
    }

    std::vector<Found> Around(RE::Actor* a_actor, const std::unordered_set<std::string>& a_wanted)
    {
        std::vector<Found> out;
        auto* who = a_actor ? a_actor : RE::PlayerCharacter::GetSingleton();
        if (!who) return out;
        const auto key = a_actor ? Util::Lower(Util::GameText(a_actor->GetDisplayFullName())) : std::string{};
        const auto all = ::Around(who, key, {}, a_wanted, true);
        const auto fresh = ::Around(who, key, {}, a_wanted, false);
        for (const auto& s : all) {
            const bool isFresh = std::any_of(fresh.begin(), fresh.end(), [&](const Subject& f) { return f.key == s.key; });
            out.push_back({ s.key, s.name, KindName(s.kind), s.score, s.ref ? s.distance / 70.0f : 0.0f, isFresh });
        }
        return out;
    }

    std::vector<std::pair<std::string, std::vector<std::pair<std::string, double>>>> Memory()
    {
        std::scoped_lock lock(g_mx);
        std::vector<std::pair<std::string, std::vector<std::pair<std::string, double>>>> out;
        const double today = GameDay();
        for (const auto& [npc, subjects] : g_memory) {
            std::vector<std::pair<std::string, double>> list;
            for (const auto& [key, had] : subjects) list.emplace_back(had.name, today - had.day);
            std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
            out.emplace_back(npc, std::move(list));
        }
        return out;
    }

    void ForgetMemory()
    {
        std::scoped_lock lock(g_mx);
        g_memory.clear();
    }

    std::string Status()
    {
        std::scoped_lock lock(g_mx);
        auto status = g_status;
        if (!g_statusTail.empty()) status += (status.empty() ? "" : "; ") + g_statusTail;
        return status.empty() ? std::string("idle") : status;
    }

    // 2.0.9 (Oculory Sandbox): a short session for this NPC where they are (an upload): false when they are not free,
    // another session is under way, or there is nothing around worth a selfie.
    // 2.1.1: the menu's Retake all: their selfies are gone (the menu deleted them); they take as many again, first in line
    // when they are free near you (at once if they are now), with any subject (what they had is forgotten).
    std::string Retake(const std::string& a_name, int a_count, const std::unordered_set<std::string>& a_wanted)
    {
        const auto key = Util::Lower(a_name);
        const int count = std::clamp(a_count, 1, 25);
        {
            std::scoped_lock lock(g_mx);
            g_memory.erase(key);
        }
        g_retake[key] = count;
        RE::Actor* here = nullptr;   // not "near": windows.h defines it
        if (auto* lists = RE::ProcessLists::GetSingleton()) {
            for (auto& h : lists->highActorHandles) {
                auto a = h.get();
                if (Util::Gone(a.get()) || !a->Is3DLoaded()) continue;
                const char* raw = a->GetDisplayFullName();
                if (raw && *raw && Util::Lower(Util::GameText(raw)) == key) {
                    here = a.get();
                    break;
                }
            }
        }
        if (here && TakeFor(here, count, a_wanted, nullptr)) {
            g_retake.erase(key);
            return std::format("{} takes {} new selfie(s) now.", a_name, count);
        }
        return std::format("{} takes {} new selfie(s) the next time they are free near you (before anyone else).", a_name, count);
    }

    // 2.6.1: SkyrimNet's Actions v2 (plugin API 22): actions/takephoto.yaml and actions/takeselfie.yaml, run by these handlers.
    bool Ask(RE::Actor* a_actor, bool a_photo, const std::string& a_said, bool a_post, const std::string& a_words)
    {
        if (!a_actor || a_actor->IsPlayerRef() || a_actor->IsChild()) return false;
        const auto now = Clock::now();
        std::scoped_lock lock(g_mx);
        std::erase_if(g_askedFor, [&](const AskedFor& q) { return q.fid == a_actor->GetFormID(); });   // the last word counts
        g_askedFor.push_back({ a_actor->GetFormID(), a_photo, a_said, now, now + 2min, a_post, a_words });
        return true;
    }
    void RegisterActions()
    {
        if (!PublicRegisterDecoratorArgs || !PublicUUIDToFormID || !PublicRegisterNativeActionHandler || !PublicGetVersion || PublicGetVersion() < 22) return;
        const auto choices = [](const char* a_args, bool a_things) -> std::string {
            json out = json::array();
            try {
                const auto args = json::parse(a_args ? a_args : "[]");
                const auto self = args.empty() || !args[0].is_number() ? 0 : PublicUUIDToFormID(args[0].get<std::uint64_t>());
                std::scoped_lock lock(g_mx);
                for (const auto& [fid, name] : g_choices.people) {
                    if (fid != self) out.push_back({ { "value", name }, { "label", name } });
                }
                if (a_things) for (const auto& t : g_choices.things) out.push_back({ { "value", t }, { "label", t } });
            } catch (...) {}
            return Util::Dump(out);
        };
        const bool subjects = PublicRegisterDecoratorArgs("oculory_photo_subjects", "Oculory: who and what is near this character to take a photo of, as choices",
            [choices](const char* a_args) { return choices(a_args, true); });
        const bool company = PublicRegisterDecoratorArgs("oculory_selfie_company", "Oculory: who is near this character to take a selfie with, as choices",
            [choices](const char* a_args) { return choices(a_args, false); });
        const auto may = [](std::uint64_t a_uuid, bool a_photo) {
            const auto fid = PublicUUIDToFormID(a_uuid);
            if (!fid || fid == 0x14 || !On() || !Flag("wcAskedPictures", true) || (a_photo && !Flag("wcPhotos", true))) return false;
            std::scoped_lock lock(g_mx);   // near you, and no child
            return std::any_of(g_choices.people.begin(), g_choices.people.end(), [&](const auto& p) { return p.first == fid; });
        };
        const auto run = [](std::uint64_t a_uuid, const char* a_params, bool a_photo, bool a_post = false) {
            const auto fid = PublicUUIDToFormID(a_uuid);
            auto* actor = fid ? RE::TESForm::LookupByID<RE::Actor>(fid) : nullptr;
            json p;
            try { p = json::parse(a_params ? a_params : "{}"); } catch (...) { return false; }
            bool ok = false;
            Util::Safely(a_photo ? "The TakePhoto action" : a_post ? "The TakeSelfieAndPost action" : "The TakeSelfie action", [&] {
                const auto str = [&](const char* a_key) { return p.is_object() && p.contains(a_key) && p[a_key].is_string() ? Util::Trim(p[a_key].get<std::string>()) : std::string{}; };
                auto words = a_post ? str("words") : std::string{};
                if (const auto low = Util::Lower(words); low == "none" || low == "nothing" || low == "empty") words.clear();
                ok = Ask(actor, a_photo, str(a_photo ? "subject" : "with"), a_post, Util::Utf8Prefix(words, 400));
            });
            return ok;
        };
        const bool photo = PublicRegisterNativeActionHandler("Oculory.TakePhoto", [may](std::uint64_t a_u) { return may(a_u, true); },
            [run](std::uint64_t a_u, const char* a_p) { return run(a_u, a_p, true); });
        const bool selfie = PublicRegisterNativeActionHandler("Oculory.TakeSelfie", [may](std::uint64_t a_u) { return may(a_u, false); },
            [run](std::uint64_t a_u, const char* a_p) { return run(a_u, a_p, false); });
        const bool post = PublicRegisterNativeActionHandler("Oculory.TakeSelfieAndPost",   // 2.6.3
            [may](std::uint64_t a_u) { return WorldChat::Enabled() && may(a_u, false); }, [run](std::uint64_t a_u, const char* a_p) { return run(a_u, a_p, false, true); });
        logger::info("Selfies: SkyrimNet's actions: TakePhoto {}, TakeSelfie {}, TakeSelfieAndPost {}, their choices {}", photo ? "handled" : "not handled", selfie ? "handled" : "not handled",
            post ? "handled" : "not handled", subjects && company ? "ready" : "refused");
    }

    bool TakeFor(RE::Actor* a_actor, int a_count, const std::unordered_set<std::string>& a_wanted, std::string* a_why)
    {
        // 2.1.5: why not, for the activity log ("could not take one here" said nothing)
        const auto no = [&](std::string a_reason) {
            if (a_why) *a_why = std::move(a_reason);
            return false;
        };
        if (!a_actor) return no("they are gone");
        const auto place = FreePlace();
        if (!place) return no(AtOnce() > 1 ? std::string("enough people are taking selfies already") : "somebody is taking selfies already");
        if (Has(a_actor)) return no("they are taking selfies already");
        const Turn turn(*place);
        if (!Flag("wcSelfies", true)) return no("selfies are off");
        if (!Eyes::CanShoot()) return no("another picture is being taken");
        if (!FreeNow(a_actor)) {
            if (Slate::Taken(a_actor)) return no("the device was still in their hand");
            if (Eyes::Busy(a_actor)) return no("they were posing for another picture");
            if (BusyPackage(a_actor)) return no("they had something to do");
            return no("they were not free");
        }
        const char* raw = a_actor->GetDisplayFullName();
        if (!raw || !*raw || !a_wanted.contains(Util::Lower(Util::GameText(raw)))) return no("not one of the channel's people");
        g_parked.erase(a_actor->GetFormID());
        g_lastPark.clear();
        Begin(a_actor, std::clamp(a_count, 1, 25), g_nextId++, 0, {}, false);
        Choose(a_actor, *g_active, a_wanted);
        if (!g_active) return no(g_lastPark.empty() ? std::string("nothing to take a picture of") : g_lastPark);
        return true;
    }

    std::string TakeNow(const std::unordered_set<std::string>& a_wanted)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* lists = RE::ProcessLists::GetSingleton();
        if (!player || !lists) return "Not in the game.";
        const auto place = FreePlace();
        if (!place) return "Enough people are taking selfies already.";
        const Turn turn(*place);
        if (!Eyes::CanShoot()) return "A picture is already on its way (or a menu is open).";
        RE::Actor* best = nullptr;
        float bestD = Far();
        for (auto& h : lists->highActorHandles) {
            auto a = h.get();
            if (Util::Gone(a.get())) continue;
            const char* raw = a->GetDisplayFullName();
            if (!raw || !*raw || !a_wanted.contains(Util::Lower(Util::GameText(raw))) || Has(a.get()) || !FreeNow(a.get())) continue;
            const float d = a->GetPosition().GetDistance(player->GetPosition());
            if (d < bestD) {
                bestD = d;
                best = a.get();
            }
        }
        if (!best) return "Nobody of the channel near you is free (standing, idle, not talking or fighting).";
        g_parked.erase(best->GetFormID());
        Begin(best, Num("wcSelfiesPerSession", 8, 1, 25), g_nextId++, 0, {}, false);
        Choose(best, *g_active, a_wanted);
        return g_active ? g_active->name + " starts a session." : Util::GameText(best->GetDisplayFullName()) + " has nothing new around them to take a selfie with.";
    }
}
