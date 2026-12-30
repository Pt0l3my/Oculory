#include "Oculory.h"

#include "MindCore.h"
#include "PublicAPI.h"

#include <format>
#include <map>
#include <random>

// What people decide for themselves (2.7.0). Friend requests, parties, whispers and purchases used to be drawn by chance:
// the plugin rolled the dice over pairs of people and asked the model to make one of them fit. Now each of them decides, with
// reasons of their own, and one request does it for many people at once (oculory_minds.prompt):
//  - Who has a turn: whoever has something to answer (a friend request, an invitation to a party), whoever something has
//    happened to since their last one (their post was liked or mocked, somebody wrote about them, turned them down...), and a
//    quarter of the seats for the quiet ones, so that everybody gets a life there in time (MindCore::Choose).
//  - What they are given: SkyrimNet's biography of them (what they are like and what they want, rendered in the prompt),
//    what has happened to them, their friends and whom else they know, their points, some things in the Flare shop they could
//    have or save for, the day's quests and contests, and what they had made up their minds about before.
//  - What they answer: at most a few acts each, as short lines. They are carried out over the next minutes by the same rules
//    as yours (points, tiers, blocks, party sizes): by whoever is near you with the device in hand (wcPhysical).
//  - What stays with them: an aim, a ware they save for (bought once they have the points), a quest they go for (they write or
//    react more until it is done), a status and a few words about themselves on their SkyBook page. World chat's turns and
//    SkyrimNet's talks know of it.
// It needs SkyrimNet: without it nobody decides anything here. g_mx is a leaf: World chat may call Note, Stir, Drive, ForPrompt
// and PageOf with its own lock held, and nothing here calls another module while holding g_mx.

namespace
{
    using namespace MindCore;
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    constexpr const char* kPrompt = "oculory_minds";
    constexpr const char* kRowKey = "cmVariant";

    struct Mind
    {
        std::string name;                  // as written
        std::string aim, wish;             // what they are after; the ware they save for (its id)
        std::string quest, questName, questStat;
        int questDay = -1;                 // 2.7.1: the game day they took it on
        std::string status, about;
        double statusDay = -1, aboutDay = -1;
        double last = -1;                  // the game day of their last turn, -1 never
        // not kept with the save: what has happened to them since
        std::deque<std::pair<std::string, double>> notes;
        double news = 0;
    };
    struct Chore   // something they will do in a moment
    {
        std::string who, name, pick, text;
        Do what = Do::None;
        bool party = false;                // an answer: to an invitation (else to a friend request)
        Clock::time_point at{}, since{};
    };
    struct Whisper { std::string from, target, why; bool between = false; Clock::time_point until; };
    struct Seat   // what one of them was offered, for reading the answer
    {
        WorldChat::RosterRow row;
        std::vector<Shop::Ware> wares;
        std::vector<std::string> asked, invited;   // who waits for their answer: friend requests, parties
        std::vector<std::string> pages;            // who wrote on their page and got no word back
        std::vector<std::string> around;            // whom their lines may be about
        bool you = false;                          // the player as well
    };

    std::mutex g_mx;
    std::map<std::string, Mind> g_minds;           // small letters ("" you)
    std::deque<Whisper> g_whispers;
    std::vector<Chore> g_chores;                   // the game's thread only
    std::map<std::string, std::uint64_t> g_uuids;  // g_mx; this session's
    std::atomic<bool> g_busy{ false }, g_now{ false };
    Clock::time_point g_next{}, g_lastTurn{}, g_nextWish{};
    std::string g_told;                            // g_mx: the last turn, for the menu
    int g_turns = 0, g_acts = 0;
    std::mt19937 g_rng{ std::random_device{}() };  // the game's thread only

    bool Flag(const char* a_key, bool a_default = true)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(std::lround(v.get<double>())) : a_default, a_lo, a_hi);
    }
    int Busyness()
    {
        const auto v = Config::Get("cmBusy");
        const auto s = v.is_string() ? v.get<std::string>() : std::string("normal");
        return s == "calm" ? 0 : s == "busy" ? 2 : 1;
    }
    double Today()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    std::string Key(const std::string& a_name)
    {
        const auto k = Util::Lower(Util::Trim(a_name));
        return k == Util::Lower(Util::PlayerName()) ? std::string{} : k;
    }
    std::string Shown(const std::string& a_name) { return a_name.empty() ? Util::PlayerName() : a_name; }
    Mind& Of(const std::string& a_name)   // g_mx held
    {
        auto& m = g_minds[Key(a_name)];
        if (m.name.empty()) m.name = a_name;
        return m;
    }
    bool Whispers()   // never, by the slider
    {
        const auto v = Config::Get("wcNpcWhisperMinutes");
        return !v.is_number() || v.get<double>() > 0;
    }
    int Between(int a_lo, int a_hi) { return std::uniform_int_distribution<int>(a_lo, std::max(a_lo, a_hi))(g_rng); }

    // How well they know somebody, for the list: "friend", "rival, met in person"...
    std::string How(const Familiarity::Tie& a_t)
    {
        if (a_t.level == Familiarity::kOnline && (a_t.how.empty() || a_t.how == "World chat only")) return "only from the network";
        return a_t.how.empty() ? "know each other" : a_t.how;
    }

    // ---- the turn ----------------------------------------------------------------------------------------------------------
    struct Turn
    {
        json ctx;
        std::vector<Seat> seats;
        json games = json::array();   // letters in their order
    };
    std::optional<Turn> Build()   // game thread
    {
        const auto player = Util::PlayerName();
        const double today = Today();
        std::unordered_set<std::string> dead;
        for (const auto& d : WorldChat::Dead()) dead.insert(Util::Lower(d));
        std::vector<WorldChat::RosterRow> all;
        for (auto& r : WorldChat::Roster()) {
            if (r.group != "divine" && !dead.contains(Util::Lower(r.name)) && !Key(r.name).empty()) all.push_back(std::move(r));
        }
        if (all.empty()) return std::nullopt;

        const auto asked = Friends::On() ? Friends::Waiting() : std::vector<Friends::Asked>{};
        const auto invited = Party::On() ? Party::Waiting() : std::vector<Party::Asked>{};
        std::map<std::string, int> waits;
        for (const auto& a : asked) ++waits[Key(a.to)];
        for (const auto& a : invited) ++waits[Key(a.to)];
        std::set<std::string> with;
        for (const auto& n : WorldChat::FollowerNames()) with.insert(Key(n));

        std::vector<Due> dues;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : all) {
                Due d;
                const auto key = Key(r.name);
                if (const auto it = g_minds.find(key); it != g_minds.end()) {
                    d.news = it->second.news;
                    d.hours = it->second.last < 0 ? -1.0 : std::max(0.0, today - it->second.last) * 24.0;
                }
                if (const auto w = waits.find(key); w != waits.end()) d.waits = w->second;
                if (with.contains(key)) d.keen = 0.7;   // they are talked about all the time: the others get their turn too
                dues.push_back(d);
            }
        }
        const auto seats = static_cast<std::size_t>(Num("cmPeople", 16, 4, 30));
        auto order = Choose(dues, std::min(all.size(), seats + 10), g_rng);
        std::vector<WorldChat::RosterRow> chosen;
        for (const auto i : order) {   // nobody asleep, fighting, or without a hand for the device
            if (chosen.size() >= seats) break;
            const auto& r = all[i];
            auto* npc = r.base ? RE::TESForm::LookupByID<RE::TESNPC>(r.base) : nullptr;
            auto* actor = npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
            if ((actor && Util::Unavailable(actor)) || Sandbox::Away(r.name)) continue;
            chosen.push_back(r);
        }
        if (chosen.empty()) return std::nullopt;

        const bool friendsOn = Friends::On(), shopOn = Flag("cmShop") && Flag("wcFlare", true), questsOn = Flag("cmQuests") && Contests::On() && Num("qsShare", 40, 0, 100) > 0, pageOn = Flag("cmPages"), walls = Walls::On();
        const bool may = Whispers(), toYou = may && Flag("wcNpcWhispers", true), between = may && Flag("wcNpcWhispersBetween", false);
        const bool invites = Party::On() && Flag("ptNpcInviteNpc", true);
        std::map<std::string, std::string> ties;
        for (const auto& [name, why] : WorldChat::PlayerTies(60)) ties.emplace(Key(name), why);
        std::vector<std::string> names;
        for (const auto& r : chosen) names.push_back(r.name);
        const auto lately = WorldChat::Lately(names, 2);

        Turn t;
        if (questsOn) t.games = Contests::Open();
        if (Contests::On()) {   // 2.7.1: what is over is nobody's aim any more
            const auto open = questsOn ? t.games : Contests::Open();
            std::scoped_lock lock(g_mx);
            for (auto& [k, m] : g_minds) {
                if (m.quest.empty() || std::any_of(open.begin(), open.end(), [&](const json& g) { return Util::JStr(g, "key") == m.quest; })) continue;
                m.quest.clear(), m.questName.clear(), m.questStat.clear();
            }
        }
        json games = json::array();
        for (std::size_t i = 0; i < t.games.size() && i < 12; ++i) {
            const auto& g = t.games[i];
            games.push_back({ { "k", std::string(1, static_cast<char>('a' + i)) }, { "name", Util::JStr(g, "name") }, { "what", Util::JStr(g, "what") }, { "until", Util::JStr(g, "until") },
                { "host", Util::JStr(g, "host") }, { "reward", Util::JStr(g, "reward") }, { "contest", Util::JBool(g, "contest") } });
        }
        json people = json::array();
        for (const auto& r : chosen) {
            Seat s;
            s.row = r;
            const auto key = Key(r.name);
            Mind m;
            {
                std::scoped_lock lock(g_mx);
                if (const auto it = g_minds.find(key); it != g_minds.end()) m = it->second;
            }
            const auto addNear = [&](const std::string& a_name) {
                if (!Key(a_name).empty() && Key(a_name) != key && std::none_of(s.around.begin(), s.around.end(), [&](const std::string& n) { return Key(n) == Key(a_name); })) s.around.push_back(a_name);
            };
            json news = json::array(), waiting = json::array(), wares = json::array(), knows = json::array(), pages = json::array();
            if (const auto it = lately.find(Util::Lower(r.name)); it != lately.end()) for (const auto& l : it->second) news.push_back(l);
            for (auto it = m.notes.rbegin(); it != m.notes.rend() && news.size() < 5; ++it) news.push_back(it->first);
            for (const auto& w : walls ? Walls::Unanswered(r.name) : std::vector<Walls::Open>{}) {   // on their page, without a word back
                if (s.pages.size() >= 2) break;
                const auto text = Util::Utf8Prefix(Emojis::InWords(w.text), 160);
                std::erase_if(m.notes, [&](const auto& n) { return n.first.find(w.who + " wrote on their SkyBook page") == 0; });
                pages.push_back({ { "who", w.who }, { "text", text } });
                s.pages.push_back(w.who), addNear(w.who);
            }
            for (const auto& a : asked) {
                if (Key(a.to) != key || waiting.size() >= 4) continue;
                std::string how;
                if (const auto tie = Familiarity::Get(r.name, a.from); tie.level > Familiarity::kStranger) how = How(tie);
                waiting.push_back({ { "from", a.from }, { "what", "a friend request" }, { "how", how.empty() ? "a stranger to them" : how }, { "why", a.why } });
                s.asked.push_back(a.from), addNear(a.from);
            }
            for (const auto& a : invited) {
                if (Key(a.to) != key || waiting.size() >= 4) continue;
                const auto tie = Familiarity::Get(r.name, a.from);
                waiting.push_back({ { "from", a.from }, { "what", "an invitation to a party" + (a.name.empty() ? std::string{} : ", " + a.name) }, { "how", tie.level > Familiarity::kStranger ? How(tie) : "a stranger to them" }, { "why", a.why } });
                s.invited.push_back(a.from), addNear(a.from);
            }
            std::vector<std::string> friends = friendsOn ? Friends::Of(r.name) : std::vector<std::string>{};
            const auto count = friends.size();
            std::shuffle(friends.begin(), friends.end(), g_rng);
            if (friends.size() > 5) friends.resize(5);
            for (const auto& f : friends) addNear(f);
            // whom else they know, the closest and a few by chance, so the same five don't stand there every time
            auto known = Familiarity::Of(r.name, 40);
            std::erase_if(known, [&](const Familiarity::Tie& k) {
                return k.level < Familiarity::kOnline || Key(k.other).empty() || dead.contains(Util::Lower(k.other)) || Friends::Are(r.name, k.other) || Friends::BlockedBetween(r.name, k.other) ||
                       std::none_of(all.begin(), all.end(), [&](const WorldChat::RosterRow& x) { return Key(x.name) == Key(k.other); });
            });
            if (known.size() > 5) std::shuffle(known.begin() + 2, known.end(), g_rng), known.resize(5);
            for (const auto& k : known) knows.push_back({ { "name", k.other }, { "how", How(k) } }), addNear(k.other);
            for (const auto& [text, w] : m.notes) {   // whoever is in what happened to them
                for (const auto& x : all) if (text.size() > x.name.size() && text.find(x.name) != std::string::npos) addNear(x.name);
            }
            const auto tie = ties.find(key);
            s.you = tie != ties.end();
            if (shopOn) {
                s.wares = Shop::ForMind(r, m.wish, 5);
                // whoever saves for something they can't pay yet has made up their mind: mostly no other wares are put to them
                if (!m.wish.empty() && !s.wares.empty() && s.wares[0].id == m.wish && s.wares[0].state == "later" && Between(1, 4) > 1) s.wares.resize(1);
                for (std::size_t i = 0; i < s.wares.size(); ++i) {
                    const auto& w = s.wares[i];
                    wares.push_back({ { "k", std::string(1, static_cast<char>('a' + i)) }, { "name", w.name }, { "kind", w.kind }, { "price", w.price }, { "state", w.state } });
                }
            }
            std::string quest;
            if (!m.quest.empty()) {
                const auto how = Contests::Progress(r.name, m.quest);
                quest = m.questName + (how.empty() ? "" : " (" + how + ")");
            }
            json did = json::array();
            for (std::size_t i = 0; i < games.size(); ++i) {
                const auto how = Contests::Progress(r.name, Util::JStr(t.games[i], "key"));
                if (how == "done" || how == "entered") did.push_back(games[i]["k"]);
            }
            people.push_back({ { "n", people.size() + 1 }, { "name", r.name }, { "role", r.role }, { "faction", r.badge }, { "uuid", 0 }, { "flare", Flare::TierName(r.flare) }, { "renown", Flare::Renown(r.name) },
                { "points", Shop::PointsOf(r.name) }, { "wears", shopOn ? Shop::Wears(r.name) : std::vector<std::string>{} }, { "aim", m.aim }, { "wish", m.wish.empty() ? std::string{} : Shop::TitleOf(m.wish) }, { "quest", quest },
                { "did", did }, { "status", m.status }, { "status_old", m.statusDay >= 0 ? static_cast<int>(today - m.statusDay) : 0 }, { "about", m.about }, { "news", news }, { "waiting", waiting }, { "pages", pages }, { "friends", friends },
                { "friends_more", count - friends.size() }, { "knows", knows }, { "party", Party::On() ? Party::NameFor(r.name) : std::string{} }, { "you", s.you ? tie->second : std::string{} },
                { "you_friend", friendsOn && Friends::Are({}, r.name) }, { "wares", wares } });
            t.seats.push_back(std::move(s));
        }
        std::string hour;
        if (auto* cal = RE::Calendar::GetSingleton()) hour = std::format("{:02}:00", static_cast<int>(cal->GetHour()) % 24);
        const auto nsfw = Flag("wcNsfw", false);
        t.ctx = { { "player_name", player }, { "people", people }, { "games", games }, { "hour", hour }, { "nsfw", nsfw }, { "busy", Busyness() }, { "share", Num("qsShare", 40, 0, 100) },
            { "may", { { "friends", friendsOn }, { "friends_you", friendsOn && Flag("sbFriendToPlayer", true) }, { "whisper", between }, { "whisper_you", toYou }, { "invite", invites },
                         { "invite_you", Party::On() && Flag("ptNpcInvitePlayer", true) }, { "shop", shopOn }, { "pages", pageOn }, { "walls", walls }, { "quests", !games.empty() } } } };
        return t;
    }

    void Later(Chore a_c, int a_lo, int a_hi)   // game thread
    {
        a_c.since = Clock::now();
        a_c.at = a_c.since + std::chrono::seconds(Between(a_lo, a_hi));
        g_chores.push_back(std::move(a_c));
    }

    void Apply(const Turn& a_t, const std::string& a_text)   // game thread
    {
        std::vector<std::string> names;
        for (const auto& s : a_t.seats) names.push_back(s.row.name);
        auto acts = Read(a_text, names);
        const double today = Today();
        {
            std::scoped_lock lock(g_mx);
            for (const auto& s : a_t.seats) {   // they have had their turn, whatever came of it
                auto& m = Of(s.row.name);
                m.last = today, m.news = 0;
                while (m.notes.size() > 2) m.notes.pop_front();   // the last two are still on their minds
                for (auto& n : m.notes) n.second = 0;
            }
        }
        const int people = static_cast<int>(names.size()), busy = Busyness();
        std::map<Do, int> had;
        std::shuffle(acts.begin(), acts.end(), g_rng);   // who comes too late for a crowded kind is chance
        const int spread = std::max(30, Num("cmMinutes", 8, 0, 60) * 45);   // over the time until the next turn
        std::vector<std::string> done;
        int refused = 0;
        const auto no = [&](const Act& a, const char* a_why) {
            ++refused;
            logger::debug("Minds: {}: not done ({}): {} {} {}", names[static_cast<std::size_t>(a.who) - 1], a_why, static_cast<int>(a.what), a.name, a.pick);
        };
        for (const auto& a : acts) {
            const auto& s = a_t.seats[static_cast<std::size_t>(a.who) - 1];
            const auto& who = s.row.name;
            std::string whom;
            const bool you = !a.name.empty() && (Key(Trim(a.name, " @")).empty() || Low(Trim(a.name, " @")) == "you");
            if (!a.name.empty() && !you) {
                whom = Whom(a.name, s.around);
                if (whom.empty()) {   // somebody who wasn't put to them: only by the whole name
                    for (const auto& r : WorldChat::Roster()) if (Util::Lower(r.name) == Low(Trim(a.name, " @")) && r.group != "divine") whom = r.name;
                }
                if (whom.empty() || Key(whom) == Key(who)) {
                    no(a, "nobody of that name");
                    continue;
                }
            }
            if (you && !s.you && a.what != Do::Answer) {
                no(a, "they don't know you");
                continue;
            }
            if (a.what != Do::Answer && had[a.what] >= Most(a.what, people, busy)) {
                no(a, "enough of those for now");
                continue;
            }
            const auto why = WorldChat::CleanText(Cut(a.text, 240));
            const auto target = you ? std::string{} : whom;
            switch (a.what) {
            case Do::Friend:
                if (!Friends::MayAsk(who, target)) {
                    no(a, "friends already, asked, or blocked");
                    continue;
                }
                Later({ who, target, {}, Cut(why, 120), a.what }, 10, spread);
                break;
            case Do::Answer: {
                const auto is = [&](const std::string& n) { return Key(n) == Key(whom); };
                const bool friendship = std::any_of(s.asked.begin(), s.asked.end(), is), party = std::any_of(s.invited.begin(), s.invited.end(), is);
                if (!friendship && !party) {
                    no(a, "nothing asked");
                    continue;
                }
                if (friendship) Later({ who, whom, a.pick, why, a.what, false }, 2, 40);
                if (party) Later({ who, whom, a.pick, why, a.what, true }, 2, 60);
                break;
            }
            case Do::Unfriend:
                if (!Friends::Are(who, target)) {
                    no(a, "not friends");
                    continue;
                }
                Later({ who, target, {}, why, a.what }, 10, spread);
                break;
            case Do::Block:
                if (!Friends::On() || Friends::BlockedBetween(who, target)) {
                    no(a, "blocked already");
                    continue;
                }
                Later({ who, target, {}, why, a.what }, 10, spread);
                break;
            case Do::Invite:
                if (!Party::MayInvite(who, target)) {
                    no(a, "no invitation now");
                    continue;
                }
                Later({ who, target, a.pick, Cut(why, 160), a.what }, 10, spread);
                break;
            case Do::Whisper: {
                if (!Whispers() || (you ? !Flag("wcNpcWhispers", true) : !Flag("wcNpcWhispersBetween", false) || Friends::BlockedBetween(who, whom))) {
                    no(a, "no whispers");
                    continue;
                }
                if (you && Friends::BlockedBetween(who, {})) continue;
                std::scoped_lock lock(g_mx);
                if (std::any_of(g_whispers.begin(), g_whispers.end(), [&](const Whisper& w) { return Key(w.from) == Key(who); })) continue;
                g_whispers.push_back({ who, Shown(target), why, !you, Clock::now() + 30min });
                while (g_whispers.size() > 8) g_whispers.pop_front();
                break;
            }
            case Do::Buy:
            case Do::Save:
            case Do::Wear: {
                const auto i = static_cast<std::size_t>(a.pick[0] - 'a');
                if (i >= s.wares.size()) {
                    no(a, "no such ware");
                    continue;
                }
                const auto& w = s.wares[i];
                if (w.state == "own") Later({ who, {}, w.id, {}, Do::Wear }, 10, spread);
                else if (a.what == Do::Buy && w.state == "can") Later({ who, {}, w.id, {}, Do::Buy }, 10, spread);
                else {   // buying what they can't pay yet: they save for it
                    std::scoped_lock lock(g_mx);
                    Of(who).wish = w.id;
                }
                break;
            }
            case Do::Page: {
                const bool back = !you && std::any_of(s.pages.begin(), s.pages.end(), [&](const std::string& n) { return Key(n) == Key(whom); });
                const auto words = WorldChat::CleanText(Cut(a.text, 320));
                if (words.empty() || (!back && !Walls::MayWrite(who, target))) {
                    no(a, "no friend of theirs, or enough written on pages today");
                    continue;
                }
                Later({ who, target, back ? "back" : "", words, a.what }, 10, spread);
                break;
            }
            case Do::Quest: {
                const auto i = static_cast<std::size_t>(a.pick[0] - 'a');
                if (i >= a_t.games.size()) {
                    no(a, "no such quest");
                    continue;
                }
                const auto& g = a_t.games[i];
                const int day = static_cast<int>(today);
                const auto all = WorldChat::Roster();
                const auto most = static_cast<std::ptrdiff_t>(std::ceil(static_cast<double>(std::count_if(all.begin(), all.end(), [](const auto& r) { return r.group != "divine"; })) * Num("qsShare", 40, 0, 100) / 100.0));
                std::scoped_lock lock(g_mx);
                auto& m = Of(who);
                if (m.questDay != day && std::count_if(g_minds.begin(), g_minds.end(), [&](const auto& x) { return x.second.questDay == day; }) >= most) {   // 2.7.1
                    no(a, "enough of them go for something today");
                    continue;
                }
                m.questDay = day;
                m.quest = Util::JStr(g, "key"), m.questName = Util::JStr(g, "name"), m.questStat = Util::JBool(g, "contest") ? "posts" : Util::JStr(g, "stat");
                break;
            }
            case Do::Status:
            case Do::About: {
                if (!Flag("cmPages") || why.empty()) continue;
                {
                    std::scoped_lock lock(g_mx);
                    const auto& m = Of(who);
                    const auto last = a.what == Do::Status ? m.statusDay : m.aboutDay;
                    if (last >= 0 && today - last < (a.what == Do::Status ? 0.5 : 4.0)) continue;   // not every hour
                }
                Later({ who, {}, {}, why, a.what }, 10, spread);
                break;
            }
            case Do::Aim: {
                std::scoped_lock lock(g_mx);
                Of(who).aim = why;
                break;
            }
            default: continue;
            }
            ++had[a.what];
        }
        static const std::map<Do, const char*> kWords{ { Do::Friend, "friend request" }, { Do::Unfriend, "friend dropped" }, { Do::Block, "block" }, { Do::Answer, "answer" }, { Do::Invite, "invitation" }, { Do::Whisper, "whisper" },
            { Do::Buy, "purchase" }, { Do::Save, "wish" }, { Do::Wear, "change of look" }, { Do::Quest, "quest" }, { Do::Status, "status" }, { Do::About, "page" }, { Do::Aim, "aim" }, { Do::Page, "post on a page" } };
        std::string sum;
        int n = 0;
        for (const auto& [what, many] : had) if (many) sum += (sum.empty() ? "" : ", ") + std::to_string(many) + " " + kWords.at(what) + (many > 1 && what != Do::Page ? "s" : ""), n += many;
        logger::info("Minds: {} people decided: {}{}", people, sum.empty() ? "nothing" : sum, refused ? std::format(" ({} not possible or too many)", refused) : "");
        std::scoped_lock lock(g_mx);
        ++g_turns, g_acts += n;
        g_told = std::format("{} people: {}", people, sum.empty() ? "nothing" : sum);
    }

    void Send(Turn a_t)
    {
        g_busy = true;
        g_lastTurn = Clock::now();
        const auto row = SnLink::Row(kRowKey);
        logger::info("Minds: a turn for {} people (LLM row '{}')", a_t.seats.size(), row);
        Util::Spawn("Minds: a turn", [t = std::make_shared<Turn>(std::move(a_t)), row]() {
            for (std::size_t i = 0; i < t->seats.size(); ++i) {   // SkyrimNet's id of each, for their biography in the prompt
                const auto& r = t->seats[i].row;
                std::uint64_t id = 0;
                {
                    std::scoped_lock lock(g_mx);
                    if (const auto it = g_uuids.find(Key(r.name)); it != g_uuids.end()) id = it->second;
                }
                if (!id) {
                    id = WorldChat::Uuid(r.name, r.base, true);
                    std::scoped_lock lock(g_mx);
                    if (id) g_uuids[Key(r.name)] = id;
                }
                t->ctx["people"][i]["uuid"] = id;
            }
            const bool queued = PublicSendCustomPromptToLLM(kPrompt, row.c_str(), Util::Dump(t->ctx).c_str(), [t](const char* a_response, int a_success) {
                const std::string text = a_response ? a_response : "";
                g_busy = false;
                if (!a_success) {
                    logger::warn("Minds: the turn failed: {}", text.substr(0, 300));
                    SnLink::RowFailed(text, kRowKey);
                    return;
                }
                Util::RunOnGameThread([t, text]() { Util::Safely("What people decided", [&] { Apply(*t, text); }); });
            });
            if (!queued) {
                g_busy = false;
                logger::warn("Minds: SkyrimNet did not take the turn");
            }
        });
    }

    // Something they decided is due (game thread): done, or later while the device can't be in their hand.
    enum class Went { Done, Later, Not };
    Went Do_(const Chore& a_c)
    {
        const bool own = a_c.what == Do::Friend || (a_c.what == Do::Answer && !a_c.party);   // Friends waits for the device itself
        if (!own && Sandbox::Reach(a_c.who) == Sandbox::Use::Wait) return Went::Later;
        switch (a_c.what) {
        case Do::Friend:
            if (!Friends::MayAsk(a_c.who, a_c.name)) return Went::Not;
            Friends::OfferByHand(a_c.who, a_c.name, {}, a_c.text);
            return Went::Done;
        case Do::Answer:
            if (a_c.party) Party::Reply(a_c.who, a_c.name, a_c.pick == "accept");
            else Friends::Reply(a_c.who, a_c.name, a_c.pick);
            return Went::Done;
        case Do::Unfriend: Friends::DropBy(a_c.who, a_c.name); return Went::Done;
        case Do::Block: Friends::BlockBy(a_c.who, a_c.name); return Went::Done;
        case Do::Invite: Party::Propose(a_c.who, a_c.name, a_c.pick, a_c.text); return Went::Done;
        case Do::Page:
            if (a_c.pick != "back") Walls::WriteBy(a_c.who, a_c.name, a_c.text);
            else if (!Walls::AnswerBy(a_c.who, a_c.name, a_c.text)) return Went::Not;
            return Went::Done;
        case Do::Wear: return Shop::Wear(a_c.who, a_c.pick) ? Went::Done : Went::Not;
        case Do::Buy: {
            for (const auto& r : WorldChat::Roster()) {
                if (Key(r.name) != Key(a_c.who)) continue;
                std::string why;
                const auto got = Shop::BuyNow(r, a_c.pick, why);
                if (got.empty()) {
                    logger::debug("Minds: {} did not buy '{}': {}", r.name, a_c.pick, why);
                    return Went::Not;
                }
                Minds::Got(r.name, a_c.pick);
                Minds::Note(r.name, "they bought " + got + " in the Flare shop and wear it", 0.5);
                return Went::Done;
            }
            return Went::Not;
        }
        case Do::Status:
        case Do::About: {
            {
                std::scoped_lock lock(g_mx);
                auto& m = Of(a_c.who);
                (a_c.what == Do::Status ? m.status : m.about) = a_c.text;
                (a_c.what == Do::Status ? m.statusDay : m.aboutDay) = Today();
            }
            Activity::Note(a_c.who, std::format("{} on SkyBook: \"{}\"", a_c.what == Do::Status ? "changed their status" : "wrote about themselves", a_c.text));
            WorldChat::PushPage();
            return Went::Done;
        }
        default: return Went::Not;
        }
    }
    void DoChores(Clock::time_point a_now)
    {
        for (std::size_t i = 0; i < g_chores.size();) {
            if (g_chores[i].at > a_now) {
                ++i;
                continue;
            }
            const auto c = g_chores[i];
            const auto went = Do_(c);
            if (went == Went::Later && a_now - c.since < 12min) {
                g_chores[i].at = a_now + 6s;
                ++i;
                continue;
            }
            g_chores.erase(g_chores.begin() + static_cast<std::ptrdiff_t>(i));
            return;   // one a second
        }
    }

    // Whoever saves for something and has the points by now buys it (game thread, twice a minute).
    void Wishes()
    {
        std::vector<std::pair<std::string, std::string>> wishes;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [k, m] : g_minds) if (!k.empty() && !m.wish.empty()) wishes.emplace_back(m.name, m.wish);
        }
        if (wishes.empty()) return;
        std::map<std::string, WorldChat::RosterRow> rows;
        for (auto& r : WorldChat::Roster()) rows.emplace(Key(r.name), std::move(r));
        for (const auto& [name, id] : wishes) {
            const auto r = rows.find(Key(name));
            if (r == rows.end() || std::any_of(g_chores.begin(), g_chores.end(), [&](const Chore& c) { return c.what == Do::Buy && Key(c.who) == Key(name); })) continue;
            const auto lacks = Shop::Lacks(r->second, id);
            if (!lacks) {   // theirs already, or no longer for sale
                Minds::Got(name, id);
                continue;
            }
            if (*lacks == 0) Later({ name, {}, id, {}, Do::Buy }, 5, 120);
        }
    }
}

namespace Minds
{
    bool On() { return Flag("cmOn") && Flag("worldChat") && PublicSendCustomPromptToLLM && SkyNet::Available(); }

    void Tick()
    {
        if (!On() || Util::GameHalted()) return;
        const auto now = Clock::now();
        DoChores(now);
        if (now >= g_nextWish) {
            g_nextWish = now + 30s;
            if (Flag("cmShop")) Wishes();
        }
        const int minutes = Num("cmMinutes", 8, 0, 60);
        if (g_next == Clock::time_point{}) g_next = now + 2min;   // after a load: the world first
        if (g_busy.load()) {
            if (now - g_lastTurn < 5min) return;
            g_busy = false;   // no answer ever came
        }
        const bool asked = g_now.exchange(false);
        if (!asked) {
            if (!minutes) return;
            if (now < g_next) return;
        }
        g_next = now + std::chrono::seconds(minutes * 60 + Between(-minutes * 6, minutes * 6));
        if (auto t = Build()) Send(std::move(*t));
    }

    void Note(const std::string& a_who, const std::string& a_what, double a_weight)
    {
        if (a_what.empty() || !Flag("cmOn")) return;
        const auto key = Key(a_who);
        if (key.empty()) return;
        std::scoped_lock lock(g_mx);
        auto& m = Of(a_who);
        if (std::any_of(m.notes.begin(), m.notes.end(), [&](const auto& n) { return n.first == a_what; })) return;
        m.notes.emplace_back(Util::Utf8Prefix(a_what, 230), a_weight);
        while (m.notes.size() > 6) m.notes.pop_front();
        m.news = std::min(20.0, m.news + a_weight);
    }
    void Stir(const std::string& a_who, double a_weight)
    {
        if (!Flag("cmOn") || Key(a_who).empty()) return;
        std::scoped_lock lock(g_mx);
        auto& m = Of(a_who);
        m.news = std::min(20.0, m.news + a_weight);
    }

    std::optional<json> TakeWhisper(const std::function<bool(const std::string&)>& a_can)
    {
        std::vector<Whisper> all;
        {
            std::scoped_lock lock(g_mx);
            std::erase_if(g_whispers, [](const Whisper& w) { return w.until < Clock::now(); });
            all.assign(g_whispers.begin(), g_whispers.end());
        }
        for (const auto& w : all) {
            if (!a_can(w.from) || (w.between && !a_can(w.target))) continue;
            std::scoped_lock lock(g_mx);
            std::erase_if(g_whispers, [&](const Whisper& x) { return x.from == w.from && x.target == w.target; });
            return json{ { "from", w.from }, { "target", w.target }, { "between", w.between }, { "why", w.from + " wants to write to them: " + w.why } };
        }
        return std::nullopt;
    }

    json ForPrompt(const std::vector<std::string>& a_writers)
    {
        json out = json::array();
        if (!Flag("cmOn")) return out;
        struct Told { std::string name, aim, wish, quest, status, key; };
        std::vector<Told> told;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& w : a_writers) {
                const auto it = g_minds.find(Key(w));
                if (it == g_minds.end() || it->first.empty()) continue;
                told.push_back({ w, it->second.aim, it->second.wish, it->second.questName, it->second.status, it->second.quest });
            }
        }
        const auto open = std::any_of(told.begin(), told.end(), [](const Told& t) { return !t.key.empty(); }) ? Contests::Open() : json::array();
        for (const auto& t : told) {
            std::string text;
            const auto add = [&](const std::string& a_s) { if (!a_s.empty()) text += (text.empty() ? "" : "; ") + a_s; };
            if (!t.aim.empty()) add("what they are after: " + t.aim);
            if (!t.wish.empty()) if (const auto n = Shop::TitleOf(t.wish); !n.empty()) add("saving Flare points for " + n);
            if (!t.quest.empty()) {   // 2.7.1: how far they are, and what they get for it
                const auto how = Contests::Progress(t.name, t.key);
                std::string reward;
                for (const auto& g : open) if (Util::JStr(g, "key") == t.key) reward = Util::JStr(g, "reward");
                if (how == "done") add("has done \"" + t.quest + "\"" + (reward.empty() ? "" : " and has " + reward.substr(0, reward.find(" for "))));
                else if (how == "entered") add("has entered \"" + t.quest + "\" and wants to win");
                else add("going for \"" + t.quest + "\"" + (how.empty() ? ", not begun yet" : ", " + how) + (reward.empty() ? "" : " (" + reward + ")"));
            }
            if (!t.status.empty()) add("their status on SkyBook: \"" + t.status + "\"");
            if (!text.empty()) out.push_back({ { "who", t.name }, { "text", text } });
        }
        return out;
    }

    double Drive(const std::string& a_name, const char* a_what)
    {
        static const std::set<std::string> kSpeak{ "posts", "replies", "likes_got", "boosts_got", "pic_likes", "memes", "emojis", "crabs", "wanted", "crowds", "answers", "deals", "party_lines", "faction_lines" };
        static const std::set<std::string> kReact{ "likes_given", "hype_given" };
        std::scoped_lock lock(g_mx);
        const auto it = g_minds.find(Key(a_name));
        if (it == g_minds.end()) return 1.0;
        const auto& m = it->second;
        static const std::set<std::string> kSell{ "sold", "deals", "gold", "items", "answers" }, kPicture{ "selfies", "photos", "shorts", "pic_likes", "memes", "crowds" };   // 2.7.1
        const std::string_view what = a_what;
        if (what == "sell" || what == "picture") return !m.quest.empty() && (what == "sell" ? kSell : kPicture).contains(m.questStat) ? 4.0 : 1.0;
        const bool react = what == "react";
        double by = !m.quest.empty() && (react ? kReact : kSpeak).contains(m.questStat) ? 4.0 : 1.0;
        if (!react && by == 1.0 && !m.aim.empty() && m.news >= 2) by = 1.8;   // something has just happened to them
        return by;
    }
    bool Wants(const std::string& a_name, const std::string& a_contest)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_minds.find(Key(a_name));
        return it != g_minds.end() && it->second.quest == a_contest;
    }
    std::string WishOf(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_minds.find(Key(a_name));
        return it == g_minds.end() ? std::string{} : it->second.wish;
    }
    void Got(const std::string& a_name, const std::string& a_ware)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_minds.find(Key(a_name));
        if (it != g_minds.end() && it->second.wish == a_ware) it->second.wish.clear();
    }

    json PageOf(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        const auto it = g_minds.find(Key(a_name));
        if (it == g_minds.end() || (it->second.status.empty() && it->second.about.empty())) return nullptr;
        return { { "status", it->second.status }, { "about", it->second.about }, { "day", static_cast<int>(it->second.statusDay) } };
    }
    std::string Within(const std::string& a_name)
    {
        std::string aim, wish, quest;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_minds.find(Key(a_name));
            if (it == g_minds.end()) return {};
            aim = it->second.aim, wish = it->second.wish, quest = it->second.questName;
        }
        std::string out;
        if (!aim.empty()) out += "What they are after on the network, which they need not say: " + aim + ". ";
        if (!wish.empty()) if (const auto n = Shop::TitleOf(wish); !n.empty()) out += "They save their Flare points for " + n + ". ";
        if (!quest.empty()) out += "They have a go at \"" + quest + "\". ";
        return Util::Trim(out);
    }

    std::string Write(const std::string& a_kind, const std::string& a_text)
    {
        const bool status = a_kind == "status";
        if (!status && a_kind != "about") return "There is no such line.";
        const auto text = Cut(WorldChat::CleanText(a_text), status ? 100 : 220);
        {
            std::scoped_lock lock(g_mx);
            auto& m = g_minds[""];
            (status ? m.status : m.about) = text;
            (status ? m.statusDay : m.aboutDay) = Today();
        }
        WorldChat::PushPage();
        return {};
    }
    bool Command(const std::string& a_line)
    {
        const auto line = Util::Trim(a_line), low = Util::Lower(line);
        for (const std::string kind : { "status", "about" }) {
            const auto cmd = "/" + kind;
            if (low != cmd && low.rfind(cmd + " ", 0) != 0) continue;
            const auto text = Util::Trim(line.substr(cmd.size()));
            const auto why = Write(kind, text);
            Chat::System(!why.empty() ? why : text.empty() ? "Your " + kind + " line on SkyBook is empty again." : "On your SkyBook page now, as your " + kind + " line: \"" + text + "\"");
            return true;
        }
        return false;
    }

    void Now() { g_now = true; }
    json List()
    {
        std::vector<Mind> all;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [k, m] : g_minds) if (!k.empty() && (!m.aim.empty() || !m.wish.empty() || !m.quest.empty() || !m.status.empty() || !m.about.empty())) all.push_back(m);
        }
        json out = json::array();
        for (const auto& m : all) {
            out.push_back({ { "name", m.name }, { "aim", m.aim }, { "wish", m.wish.empty() ? std::string{} : Shop::TitleOf(m.wish) }, { "quest", m.questName }, { "status", m.status }, { "about", m.about }, { "day", m.last } });
        }
        return out;
    }
    std::string Status()
    {
        std::scoped_lock lock(g_mx);
        if (g_busy.load()) return "Some of them are thinking right now...";
        if (!g_turns) return "Nobody has had a turn yet this session.";
        return std::format("{} turn(s) this session, {} thing(s) decided. The last: {}.", g_turns, g_acts, g_told);
    }

    json Save()
    {
        json people = json::object();
        std::scoped_lock lock(g_mx);
        for (const auto& [k, m] : g_minds) {
            if (m.last < 0 && m.status.empty() && m.about.empty()) continue;
            json j = { { "n", m.name }, { "l", m.last } };
            const auto put = [&](const char* a_k, const std::string& a_v) { if (!a_v.empty()) j[a_k] = a_v; };
            put("a", m.aim), put("w", m.wish), put("q", m.quest), j["qd"] = m.questDay, put("qn", m.questName), put("qs", m.questStat), put("s", m.status), put("b", m.about);
            if (!m.status.empty()) j["sd"] = m.statusDay;
            if (!m.about.empty()) j["bd"] = m.aboutDay;
            people[k] = std::move(j);
        }
        return { { "v", 1 }, { "people", people } };
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        for (const auto all = a_j.value("people", json::object()); const auto& [k, j] : all.items()) {
            if (!j.is_object()) continue;
            Mind m;
            m.name = Util::JStr(j, "n"), m.aim = Util::JStr(j, "a"), m.wish = Util::JStr(j, "w"), m.quest = Util::JStr(j, "q"), m.questName = Util::JStr(j, "qn"), m.questStat = Util::JStr(j, "qs");
            m.status = Util::JStr(j, "s"), m.about = Util::JStr(j, "b");
            const auto num = [&](const char* a_k) { return j.contains(a_k) && j[a_k].is_number() ? j[a_k].get<double>() : -1.0; };
            m.last = num("l"), m.questDay = static_cast<int>(num("qd")), m.statusDay = num("sd"), m.aboutDay = num("bd");
            g_minds[k] = std::move(m);
        }
        logger::info("Minds: {} people's plans read from the save", g_minds.size());
    }
    void Clear()
    {
        Util::RunOnGameThread([]() { g_chores.clear(); });
        std::scoped_lock lock(g_mx);
        g_minds.clear(), g_whispers.clear(), g_uuids.clear();
        g_told.clear(), g_turns = 0, g_acts = 0;
        g_next = {}, g_lastTurn = {}, g_nextWish = {};
    }
}
