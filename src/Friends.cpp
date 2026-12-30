#include "Oculory.h"
#include "PublicAPI.h"

#include <format>
#include <map>
#include <random>

// SkyBook friends (2.1.4): people on SkyBook have friends, as on a social network. A friend request is a small public
// gesture; an accepted one makes the two friends there, and Oculory knows it at once (Who knows whom: Familiarity).
//  - NPCs send each other requests: every few minutes (sbFriendMinutes) a turn on World chat's LLM row picks, among the
//    people who know each other (Familiarity) and aren't friends yet, whether one sends another a request, and how
//    the one asked answers (oculory_friends.prompt, kind "pick"). The answer comes a little later, as a person would
//    give it. Both can show in World chat: "Friend request: Lydia > Mjoll the Lioness", then "Mjoll the Lioness
//    accepted Lydia's friend request." (sbFriendShowRequests, sbFriendShowAnswers).
//  - NPCs with a reason (they travel with you, have met you, whispered with you) may send you one
//    (sbFriendToPlayer): you answer in the chatbox's popup, on SkyBook, or with /friend accept|decline Name.
//  - You send requests from SkyBook (a profile's Add friend), the name menu or /friend add Name: the one asked
//    answers as they would (kind "answer"), a minute or so later; /friend remove Name and a profile take a friend off.
//  - 2.6.3: blocks: whoever can't stand somebody blocks them, with their answer to a request or, rivals and enemies, out of
//    the blue. World chat shows it ("Hulda blocked Nazeem on SkyBook.", sbFriendShowBlocks). A friendship ends with it, and
//    for three weeks neither asks the other or whispers to them.
//  - Kept with the save. Thread safety: one mutex of its own; nothing of World chat is called while it is held (World
//    chat calls in with its own lock held).

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    struct FriendRequest
    {
        std::uint32_t id = 0;
        std::string from, to;            // "" the player
        int day = 0;
        std::string answer;              // NPC to NPC: "accept" or "decline", decided with the request
        std::string why;
        Clock::time_point due{};         // when the one asked answers (an NPC); the player answers when they do
        bool asked = false;              // the player's request: the answer turn has been sent
    };
    struct Friendship
    {
        std::string a, b;                // "" the player
        int day = 0;
    };

    std::mutex g_mx;
    std::map<std::pair<std::string, std::string>, Friendship> g_friends;   // lower-case key pair, the player as ""
    std::vector<FriendRequest> g_requests;
    std::uint32_t g_nextId = 1;
    Clock::time_point g_nextTurn{};
    std::atomic<bool> g_busy{ false };
    struct Blocked
    {
        std::string by, whom;            // "" the player
        int day = 0;
    };
    std::map<std::pair<std::string, std::string>, Blocked> g_blocks;   // 2.6.3: lower-case keys, who blocked and whom
    constexpr int kBlockDays = 21;       // then it is forgotten
    std::mt19937 g_rng{ std::random_device{}() };

    std::string Key(const std::string& a_name) { return Util::Lower(Util::Trim(a_name)); }
    std::string Me(const std::string& a_name)   // the player's own name becomes ""
    {
        return Key(a_name) == Key(Util::PlayerName()) ? std::string{} : a_name;
    }
    std::pair<std::string, std::string> PairKey(const std::string& a_a, const std::string& a_b)
    {
        auto x = Key(Me(a_a)), y = Key(Me(a_b));
        return x < y ? std::make_pair(x, y) : std::make_pair(y, x);
    }
    std::string Shown(const std::string& a_name) { return a_name.empty() ? Util::PlayerName() : a_name; }
    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? v.get<int>() : a_default, a_lo, a_hi);
    }
    int Today()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<int>(cal->GetDaysPassed()) : 0;
    }
    std::string Row() { return SnLink::Row(); }

    // g_mx held
    bool AreLocked(const std::string& a_a, const std::string& a_b) { return g_friends.contains(PairKey(a_a, a_b)); }
    bool BlockedLocked(const std::string& a_a, const std::string& a_b)   // either way round
    {
        for (const auto& k : { std::pair{ Key(Me(a_a)), Key(Me(a_b)) }, std::pair{ Key(Me(a_b)), Key(Me(a_a)) } }) {
            if (const auto it = g_blocks.find(k); it != g_blocks.end() && Today() - it->second.day < kBlockDays) return true;
        }
        return false;
    }
    int CountLocked(const std::string& a_name)
    {
        const auto k = Key(Me(a_name));
        int n = 0;
        for (const auto& [key, f] : g_friends) n += key.first == k || key.second == k;
        return n;
    }
    FriendRequest* PendingLocked(const std::string& a_a, const std::string& a_b)   // either way round
    {
        const auto k = PairKey(a_a, a_b);
        for (auto& r : g_requests) {
            if (PairKey(r.from, r.to) == k) return &r;
        }
        return nullptr;
    }

    // Outside g_mx: what follows a friendship made or a request turned down.
    void Befriend(const std::string& a_a, const std::string& a_b)
    {
        {
            std::scoped_lock lock(g_mx);
            g_friends[PairKey(a_a, a_b)] = { Me(a_a), Me(a_b), Today() };
        }
        for (const auto& n : { a_a, a_b }) {   // 2.3.0: friends count, and are worth something to both
            Ledger::Reach(Me(n), "friends", static_cast<long>(Friends::Of(Me(n)).size()));
            if (Ledger::Once(Me(n), "friend:" + Util::Lower(Me(n == a_a ? a_b : a_a)))) Ledger::Count(Me(n), "friends_made"), Ledger::Took(Me(n), 2, 50, "a new friend");   // (friends_made, 2.6.4: for quests: the number of friends does not grow when an old one was lost)
        }
        if (!Me(a_a).empty() && !Me(a_b).empty()) Familiarity::NoteFriends(a_a, a_b, true);
        // 2.1.4: SkyrimNet events: the two are friends on SkyBook now (for whichever of them is in the loaded world)
        OcEvents::NoteNamed(Me(a_b), "friends", Shown(Me(a_b)) + " and " + Shown(Me(a_a)) + " became friends on SkyBook", Me(a_a));
        for (const auto& n : { a_a, a_b }) {
            if (!Me(n).empty()) Activity::Note(n, "became friends on SkyBook with " + Shown(Me(n == a_a ? a_b : a_a)));
        }
    }

    void Push()
    {
        if (auto* host = Hosts::Get()) {
            const auto state = Util::Dump(Friends::State());
            host->Call("cbFriends", state);
        }
        Notices::Touch();   // 2.1.6: the requests waiting are counted
    }

    // 2.6.3: a_by (an NPC) blocks a_whom ("" the player). Game thread, outside g_mx.
    void Block(const std::string& a_by, const std::string& a_whom)
    {
        const auto by = Me(a_by), whom = Me(a_whom);
        if (by.empty() || Key(by) == Key(whom)) return;
        bool friends = false;
        {
            std::scoped_lock lock(g_mx);
            if (BlockedLocked(by, whom)) return;
            friends = g_friends.erase(PairKey(by, whom)) > 0;
            std::erase_if(g_requests, [&](const FriendRequest& r) { return PairKey(r.from, r.to) == PairKey(by, whom); });
            std::erase_if(g_blocks, [](const auto& b) { return Today() - b.second.day >= kBlockDays; });
            g_blocks[{ Key(by), Key(whom) }] = { by, whom, Today() };
        }
        if (friends && !whom.empty()) Familiarity::NoteFriends(by, whom, false);
        logger::info("Friends: {} blocks {}", by, whom.empty() ? "you" : whom);
        Activity::Note(by, "blocked " + Shown(whom) + " on SkyBook");
        if (!whom.empty()) Activity::Note(whom, "was blocked by " + by + " on SkyBook");
        OcEvents::NoteNamed(by, "friends", by + " blocked " + Shown(whom) + " on SkyBook", whom);
        if (Flag("sbFriendShowBlocks", true)) WorldChat::Notice(by + " blocked " + Shown(whom) + " on SkyBook.");
        else if (whom.empty()) Chat::System(by + " blocked you on SkyBook.");
    }

    // NPC to NPC: the answer comes now (game thread, outside g_mx).
    void Settle(const FriendRequest& a_r)
    {
        const bool yes = a_r.answer == "accept";
        if (yes) Befriend(a_r.from, a_r.to);
        else Familiarity::NoteDeclined(a_r.from, a_r.to);
        Activity::Note(a_r.to, std::format("{} {}'s friend request on SkyBook", yes ? "accepted" : "declined", a_r.from));
        logger::info("Friends: {} {} {}'s request", a_r.to, yes ? "accepts" : "declines", a_r.from);
        if (Flag("sbFriendShowAnswers", true)) WorldChat::Notice(std::format("{} {} {}'s friend request.", a_r.to, yes ? "accepted" : "declined", a_r.from));
        if (a_r.answer == "block") Block(a_r.to, a_r.from);   // 2.6.3
    }

    // Who of the channel can have a friend request now: alive, awake, in the channel. Game thread.
    std::vector<WorldChat::RosterRow> Pool()
    {
        std::vector<WorldChat::RosterRow> out;
        std::unordered_set<std::string> dead;
        for (const auto& d : WorldChat::Dead()) dead.insert(Key(d));
        for (auto& r : WorldChat::Roster()) {
            if (r.group != "divine" && !dead.contains(Key(r.name))) out.push_back(std::move(r));
        }
        return out;
    }
    // 2.6.1: from the row itself. It made the whole channel's list anew for each person of the channel (over half a
    // million rows with 738 people): the game stood still for a third of a second at every one of these turns.
    bool Awake(const WorldChat::RosterRow& a_row)
    {
        if (a_row.base) {
            auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(a_row.base);
            auto* actor = npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
            if (actor && Util::Unavailable(actor)) return false;
        }
        return !Sandbox::Away(a_row.name);   // 2.1.6
    }

    std::string Field(const std::string& a_part, std::string& a_key)
    {
        const auto c = a_part.find(':');
        if (c == std::string::npos) return {};
        a_key = Util::Lower(Util::Trim(a_part.substr(0, c)));
        auto v = Util::Trim(a_part.substr(c + 1));
        while (!v.empty() && (v.front() == '"' || v.front() == '\'' || v.front() == '<' || v.front() == '*')) v.erase(v.begin());
        while (!v.empty() && (v.back() == '"' || v.back() == '\'' || v.back() == '>' || v.back() == '*' || v.back() == '.')) v.pop_back();
        return Util::Trim(v);
    }

    void Ask(json a_ctx, std::function<void(std::string)> a_done)
    {
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) {   // SkyrimNet is optional: the caller decides by itself
            Util::RunOnGameThread([a_done]() { Util::Safely("A friends turn without SkyrimNet", [&] { a_done({}); }); });
            return;
        }
        g_busy = true;
        const auto kind = a_ctx.value("kind", std::string{});
        a_ctx["player_name"] = Util::PlayerName();
        logger::info("Friends: {} turn (LLM row '{}')", kind, Row());
        const bool queued = PublicSendCustomPromptToLLM("oculory_friends", Row().c_str(), Util::Dump(a_ctx).c_str(), [a_done, kind](const char* a_response, int a_success) {
            const std::string text = a_response ? a_response : "";
            g_busy = false;
            if (!a_success) {
                logger::warn("Friends: the {} turn failed: {}", kind, text.substr(0, 300));
                SnLink::RowFailed(text);
                Util::RunOnGameThread([a_done]() { Util::Safely("A friends turn that failed", [&] { a_done({}); }); });
                return;
            }
            Util::RunOnGameThread([a_done, text]() { Util::Safely("A friends turn's answer", [&] { a_done(text); }); });
        });
        if (!queued) {
            g_busy = false;
            logger::warn("Friends: SkyrimNet did not take the {} turn", kind);
            Util::RunOnGameThread([a_done]() { Util::Safely("A friends turn not taken", [&] { a_done({}); }); });
        }
    }

    // Without SkyrimNet: one request picked by who knows whom (the closer, the likelier), answered as the tie says (a
    // rival or an enemy turns it down). Now and then to you, from whoever has the strongest reason. Game thread.
    void RulePick(const json& a_pairs, const json& a_players)
    {
        std::uniform_real_distribution<float> roll(0.0f, 1.0f);
        if (!a_players.empty() && roll(g_rng) < 0.2f) {
            Friends::OfferByHand(a_players[0].value("name", std::string{}), {}, "", a_players[0].value("why", std::string{}));
            return;
        }
        if (a_pairs.empty()) return;
        float total = 0.0f;
        std::vector<float> weight;
        for (const auto& p : a_pairs) {
            const int l = p.value("level", 2);
            weight.push_back(l >= 4 ? 4.0f : l >= 3 ? 2.5f : 1.0f);
            total += weight.back();
        }
        float at = roll(g_rng) * total;
        std::size_t i = 0;
        for (; i + 1 < weight.size() && at > weight[i]; ++i) at -= weight[i];
        const auto& p = a_pairs[i];
        const auto how = Util::Lower(p.value("how", std::string{}));
        const int l = p.value("level", 2);
        const bool foe = how.find("rival") != std::string::npos || how.find("enemy") != std::string::npos || how.find("archnemesis") != std::string::npos;
        const float yes = foe ? 0.05f : l >= 4 ? 0.95f : l >= 3 ? 0.8f : 0.55f;
        const bool flip = roll(g_rng) < 0.5f;
        Friends::OfferByHand(p.value(flip ? "b" : "a", std::string{}), p.value(flip ? "a" : "b", std::string{}), roll(g_rng) < yes ? "accept" : foe && roll(g_rng) < 0.4f ? "block" : "decline", "");
    }

    // The NPCs' turn: who sends whom a request. Game thread.
    void PickTurn()
    {
        const auto pool = Pool();
        if (pool.size() < 2) return;
        std::vector<std::string> names;
        std::unordered_set<std::string> keys;
        for (const auto& r : pool) {
            if (!Awake(r)) continue;
            names.push_back(r.name);
            keys.insert(Key(r.name));
        }
        std::shuffle(names.begin(), names.end(), g_rng);
        const auto inPool = [&](const std::string& n) { return keys.contains(Key(n)); };
        const int cap = Num("sbFriendMax", 40, 1, 500);
        json pairs = json::array();
        std::set<std::pair<std::string, std::string>> seen;
        {
            std::scoped_lock lock(g_mx);
            int looked = 0;
            for (const auto& n : names) {
                if (pairs.size() >= 16 || ++looked > 150) break;   // (each look goes through everybody's ties; the others have the next turn)
                if (CountLocked(n) >= cap) continue;
                for (const auto& t : Familiarity::Of(n, 8)) {
                    if (pairs.size() >= 16) break;
                    if (t.level < Familiarity::kOnline || !inPool(t.other) || BlockedLocked(n, t.other) || AreLocked(n, t.other) || PendingLocked(n, t.other) || CountLocked(t.other) >= cap) continue;
                    if (!seen.insert(PairKey(n, t.other)).second) continue;
                    pairs.push_back({ { "a", n }, { "b", t.other }, { "how", t.how.empty() ? std::string("know each other") : t.how }, { "level", t.level } });
                }
            }
        }
        json players = json::array();
        const bool toPlayer = Flag("sbFriendToPlayer", true);
        if (toPlayer) {
            std::scoped_lock lock(g_mx);
            int incoming = 0;
            for (const auto& r : g_requests) incoming += r.to.empty();
            if (incoming < 3) {
                for (const auto& [name, why] : WorldChat::PlayerTies(10)) {
                    if (!inPool(name) || BlockedLocked(name, {}) || AreLocked(name, {}) || PendingLocked(name, {})) continue;
                    players.push_back({ { "name", name }, { "why", why } });
                }
            }
        }
        // 2.6.3: two who can't stand each other: now and then one of them blocks the other, and that is this turn
        if (std::uniform_real_distribution<float>(0.0f, 1.0f)(g_rng) < 0.2f) {
            for (const auto& p : pairs) {
                const auto how = Util::Lower(p.value("how", std::string{}));
                if (how.find("rival") == std::string::npos && how.find("enem") == std::string::npos && how.find("archnemesis") == std::string::npos && how.find("foe") == std::string::npos) continue;
                const bool flip = std::uniform_int_distribution<int>(0, 1)(g_rng) == 1;
                const auto by = p.value(flip ? "b" : "a", std::string{});
                if (!Sandbox::HasOut(by)) continue;   // (those near you do things on SkyBook with the device in hand)
                Block(by, p.value(flip ? "a" : "b", std::string{}));
                Push();
                return;
            }
        }
        if (pairs.empty() && players.empty()) {
            logger::debug("Friends: nobody who knows someone is left to befriend");
            return;
        }
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) {   // 2.1.4: without SkyrimNet, by who knows whom
            RulePick(pairs, players);
            return;
        }
        json ctx = { { "kind", "pick" }, { "pairs", pairs }, { "player_candidates", players }, { "allow_player", toPlayer && !players.empty() } };
        Ask(std::move(ctx), [pairs, players](std::string a_text) {
            std::istringstream in(a_text);
            std::string line;
            while (std::getline(in, line)) {
                line = Util::Trim(line);
                if (Util::Lower(line).rfind("request", 0) != 0) continue;
                std::string from, to, answer, why;
                std::size_t at = 0;
                while (at != std::string::npos) {
                    const auto bar = line.find('|', at);
                    const auto part = line.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
                    std::string k;
                    const auto v = Field(part, k);
                    if (k == "from") from = v;
                    else if (k == "to") to = v;
                    else if (k == "answer") answer = Util::Lower(v);
                    else if (k == "why") why = v;
                    at = bar == std::string::npos ? bar : bar + 1;
                }
                // only the pairs and the people offered
                const auto pairOk = [&](const std::string& a, const std::string& b, std::string& fa, std::string& fb) {
                    for (const auto& p : pairs) {
                        const auto pa = p.value("a", std::string{}), pb = p.value("b", std::string{});
                        if ((Key(pa) == Key(a) && Key(pb) == Key(b)) || (Key(pa) == Key(b) && Key(pb) == Key(a))) {
                            fa = Key(pa) == Key(a) ? pa : pb;
                            fb = Key(pa) == Key(a) ? pb : pa;
                            return true;
                        }
                    }
                    return false;
                };
                std::string fa, fb;
                if (Key(to) == Key(Util::PlayerName())) {
                    for (const auto& c : players) {
                        if (Key(c.value("name", std::string{})) == Key(from)) {
                            Friends::OfferByHand(c.value("name", std::string{}), {}, "", why);
                            return;
                        }
                    }
                    logger::info("Friends: a request to you skipped: '{}' was not offered", from);
                } else if (pairOk(from, to, fa, fb)) {
                    Friends::OfferByHand(fa, fb, answer.rfind("block", 0) == 0 ? "block" : answer.rfind("decline", 0) == 0 ? "decline" : "accept", why);
                    return;
                } else {
                    logger::info("Friends: a request skipped: {} > {} is not a pair offered", from, to);
                }
            }
            logger::debug("Friends: nobody sends a request this time");
        });
    }

    // The player's request: the one asked answers (kind "answer"). Game thread.
    void AnswerTurn(const FriendRequest& a_r)
    {
        const auto roster = WorldChat::Roster();
        json who = { { "name", a_r.to }, { "role", "" }, { "faction", "" } };
        for (const auto& r : roster) {
            if (Key(r.name) == Key(a_r.to)) who = { { "name", r.name }, { "role", r.role }, { "faction", r.badge } };
        }
        std::string how;
        for (const auto& [name, why] : WorldChat::PlayerTies(30)) {
            if (Key(name) == Key(a_r.to)) how = why;
        }
        int count = 0;
        {
            std::scoped_lock lock(g_mx);
            count = CountLocked(a_r.to);
        }
        const auto id = a_r.id;
        const auto to = a_r.to;
        const bool known = !how.empty();
        Ask({ { "kind", "answer" }, { "who", who }, { "from", Util::PlayerName() }, { "how", how }, { "friends", count } }, [id, to, known](std::string a_text) {
            std::string said;
            bool yes = false, read = false, block = false;
            std::istringstream in(a_text);
            std::string line;
            while (std::getline(in, line)) {
                line = Util::Trim(line);
                const auto low = Util::Lower(line);
                if (low.rfind("accept", 0) == 0 || low.rfind("decline", 0) == 0 || low.rfind("block", 0) == 0) {
                    block = low.rfind("block", 0) == 0;
                    yes = low.rfind("accept", 0) == 0;
                    const auto c = line.find(':');
                    said = c == std::string::npos ? std::string{} : WorldChat::CleanText(Util::Trim(line.substr(c + 1)));
                    read = true;
                    break;
                }
            }
            if (!read) {   // no answer read (the row failed): as the people of Skyrim mostly would
                std::uniform_real_distribution<float> roll(0.0f, 1.0f);
                yes = roll(g_rng) < (known ? 0.85f : 0.45f);
            }
            {
                std::scoped_lock lock(g_mx);
                const auto it = std::find_if(g_requests.begin(), g_requests.end(), [&](const FriendRequest& r) { return r.id == id; });
                if (it == g_requests.end()) return;   // taken back meanwhile
                g_requests.erase(it);
            }
            if (yes) Befriend({}, to);
            Notices::Add("friend", to, yes ? "accepted your friend request." : "declined your friend request.");   // 2.1.6
            Activity::Note(to, std::format("{} {}'s friend request on SkyBook{}", yes ? "accepted" : "declined", Util::PlayerName(), said.empty() ? "" : ": \"" + said + "\""));
            Chat::System(std::format("{} {} your friend request{}", to, yes ? "accepted" : "declined", said.empty() ? "." : ": \"" + said + "\""));
            if (block) Block(to, {});
            Push();
        });
    }
}

namespace Friends
{
    bool On() { return Flag("sbFriends", true); }

    // A request made: NPC to NPC (answer decided), NPC to the player (to ""), or the player's (from ""). Game thread.
    void Offer(const std::string& a_from, const std::string& a_to, const std::string& a_answer, const std::string& a_why)
    {
        FriendRequest r;
        {
            std::scoped_lock lock(g_mx);
            if (BlockedLocked(a_from, a_to) || AreLocked(a_from, a_to) || PendingLocked(a_from, a_to) || PairKey(a_from, a_to).first == PairKey(a_from, a_to).second) return;
            r.id = g_nextId++;
            r.from = Me(a_from), r.to = Me(a_to);
            r.day = Today();
            r.answer = a_answer;
            r.why = a_why;
            std::uniform_int_distribution<int> secs(r.from.empty() ? 25 : 40, r.from.empty() ? 90 : 240);
            r.due = Clock::now() + std::chrono::seconds(secs(g_rng));
            g_requests.push_back(r);
        }
        Ledger::Count(r.from, "requests");   // 2.3.0
        if (Ledger::Once(r.to, "asked:" + Util::Lower(r.from))) Ledger::Took(r.to, 0, 10, "a friend request");
        if (!r.from.empty()) Activity::Note(r.from, "sent " + Shown(r.to) + " a friend request on SkyBook" + (a_why.empty() ? "" : " (" + a_why + ")"));
        OcEvents::NoteNamed(r.from, "friends", Shown(r.from) + " sent " + Shown(r.to) + " a friend request on SkyBook", r.to);   // 2.1.4
        if (r.to.empty()) {
            logger::info("Friends: {} sends you a request", r.from);
            Chat::System(r.from + " sent you a friend request on SkyBook. Answer in the box, on SkyBook, or with /friend accept " + r.from + " or /friend decline " + r.from + ".");
        } else if (r.from.empty()) {
            logger::info("Friends: you send {} a request", r.to);
            Chat::System("Friend request sent to " + r.to + ".");
        } else {
            logger::info("Friends: {} > {} ({}, {})", r.from, r.to, a_answer, a_why);
            if (Flag("sbFriendShowRequests", true)) WorldChat::Notice("Friend request: " + r.from + " > " + r.to);
        }
        Push();
    }

    // 2.1.6 (wcPhysical): requests an NPC near you is about to send: on SkyBook, with the device in hand. Game thread.
    struct Sending
    {
        std::string from, to, answer, why;
        Clock::time_point since{}, at{};
        bool on = false;   // their SkyBook page is before them: sent at 'at'
    };
    std::vector<Sending> g_sending;
    void OfferByHand(const std::string& a_from, const std::string& a_to, const std::string& a_answer, const std::string& a_why)
    {
        if (!Slate::Physical()) {
            Offer(a_from, a_to, a_answer, a_why);
            return;
        }
        g_sending.push_back({ a_from, a_to, a_answer, a_why, Clock::now(), {}, false });
    }
    // Whether a_name can do something on SkyBook now (the device in hand, or far off); takes it out when nothing is in the way.
    bool AtHand(const std::string& a_name, const std::string& a_whose)
    {
        const auto use = Sandbox::Reach(a_name);
        if (use == Sandbox::Use::Ready) LiveScreens::Visits(a_name, a_whose.empty() ? Util::PlayerName() : a_whose, 8.0f);
        return use != Sandbox::Use::Wait;
    }
    void SendWaiting(Clock::time_point a_now)
    {
        for (std::size_t i = 0; i < g_sending.size();) {
            auto& s = g_sending[i];
            if (Util::GameHalted()) return;
            if (!s.on && AtHand(s.from, s.to)) s.on = true, s.at = a_now + 4s;
            const bool send = s.on && a_now >= s.at && Sandbox::HasOut(s.from);
            if (s.on && a_now >= s.at && !send) s.on = false;   // put away over it: from the start
            if (send || a_now - s.since > 5min) {
                const auto done = s;
                g_sending.erase(g_sending.begin() + static_cast<std::ptrdiff_t>(i));
                if (send) Offer(done.from, done.to, done.answer, done.why);
                continue;
            }
            ++i;
        }
    }

    void Tick()
    {
        if (!On()) return;
        const auto now = Clock::now();
        SendWaiting(now);
        std::vector<FriendRequest> settle, ask;
        // 2.1.6: those due who are near you answer with the device in hand; else a little later
        if (Slate::Physical()) {
            std::vector<std::pair<std::uint32_t, std::pair<std::string, std::string>>> dueNow;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& r : g_requests) {
                    if (!r.to.empty() && !r.asked && now >= r.due) dueNow.push_back({ r.id, { r.to, r.from } });
                }
            }
            std::vector<std::uint32_t> later;
            for (const auto& [id, who] : dueNow) {
                if (!AtHand(who.first, who.second)) later.push_back(id);
            }
            std::scoped_lock lock(g_mx);
            for (auto& r : g_requests) {
                if (std::find(later.begin(), later.end(), r.id) != later.end()) r.due = now + 3s;
            }
        }
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_requests.begin(); it != g_requests.end();) {
                if (!it->from.empty() && !it->to.empty() && now >= it->due) {   // NPC to NPC: answered now
                    settle.push_back(*it);
                    it = g_requests.erase(it);
                    continue;
                }
                if (it->from.empty() && !it->asked && now >= it->due && !g_busy.load()) {   // yours: the one asked thinks it over
                    it->asked = true;
                    ask.push_back(*it);
                }
                ++it;
            }
            if (g_nextTurn == Clock::time_point{}) g_nextTurn = now + 3min;
        }
        for (const auto& r : settle) Settle(r);
        if (!settle.empty()) Push();
        for (const auto& r : ask) AnswerTurn(r);
        if (Util::GameHalted() || g_busy.load() || now < g_nextTurn) return;   // 2.1.4: SkyrimNet or not
        if (Slate::Auto()) {   // 2.1.6: when two people have come to know each other better, not every so many minutes
            static int s_grown = -1;
            const int grown = Familiarity::Grown();
            if (grown == s_grown) return;
            s_grown = grown;
            g_nextTurn = now + 20s;   // a burst of them (a load, a talk among many) is one turn
            PickTurn();
            return;
        }
        const int minutes = Num("sbFriendMinutes", 5, 0, 120);
        if (!minutes) {
            g_nextTurn = now + 1min;
            return;
        }
        g_nextTurn = now + std::chrono::minutes(minutes);
        std::uniform_int_distribution<int> pct(1, 100);
        if (pct(g_rng) > Num("sbFriendChance", 50, 0, 100)) {
            logger::debug("Friends: no request this time (the roll)");
            return;
        }
        PickTurn();
    }

    void Hold(std::chrono::steady_clock::duration a_step)
    {
        if (a_step <= Clock::duration::zero()) return;
        std::scoped_lock lock(g_mx);
        for (auto& r : g_requests) r.due += a_step;
        if (g_nextTurn != Clock::time_point{}) g_nextTurn += a_step;
    }

    bool Request(const std::string& a_name)
    {
        const auto name = Util::Trim(a_name);
        if (!On()) {
            Chat::System("SkyBook friends are off (SKSE Menu Framework: Oculory > World chat).");
            return false;
        }
        std::string exact;
        for (const auto& r : Pool()) {
            if (Key(r.name) == Key(name)) exact = r.name;
        }
        if (exact.empty() || Me(exact).empty()) {
            Chat::System(name.empty() ? "Befriend whom? /friend add Name" : name + " isn't on SkyBook.");
            return false;
        }
        std::string theirs;   // they asked you first: that's an answer
        {
            std::scoped_lock lock(g_mx);
            if (AreLocked({}, exact)) {
                Chat::System("You and " + exact + " are friends already.");
                return false;
            }
            if (auto* r = PendingLocked({}, exact)) {
                if (!r->to.empty()) {
                    Chat::System("You asked " + exact + " already; they haven't answered yet.");
                    return false;
                }
                theirs = r->from;
                const auto id = r->id;
                std::erase_if(g_requests, [&](const FriendRequest& x) { return x.id == id; });
            } else if (CountLocked(exact) >= Num("sbFriendMax", 40, 1, 500)) {
                Chat::System(exact + " has as many friends as they keep.");
                return false;
            }
        }
        if (!theirs.empty()) {   // (2.6.1: outside the lock: both take it, and the game stopped)
            Befriend({}, theirs);
            Chat::System("You and " + theirs + " are friends now.");
            Push();
            return true;
        }
        Offer({}, exact, "", "");
        return true;
    }

    void Answer(const std::string& a_from, bool a_accept)
    {
        std::string from;
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_requests.begin(); it != g_requests.end(); ++it) {
                if (!it->to.empty() || it->from.empty()) continue;
                if (!a_from.empty() && Key(it->from) != Key(a_from)) continue;
                from = it->from;
                g_requests.erase(it);
                break;
            }
        }
        if (from.empty()) {
            Chat::System(a_from.empty() ? "No friend request is waiting." : "No friend request from " + a_from + " is waiting.");
            return;
        }
        if (a_accept) {
            Befriend({}, from);
            Chat::System("You and " + from + " are friends now.");
        } else {
            Activity::Note(from, Util::PlayerName() + " declined their friend request on SkyBook");
            Chat::System("You declined " + from + "'s friend request.");
        }
        Push();
    }

    void Remove(const std::string& a_name)
    {
        std::string who;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_friends.find(PairKey({}, a_name));
            if (it != g_friends.end()) {
                who = it->second.a.empty() ? it->second.b : it->second.a;
                g_friends.erase(it);
            }
            // a request of yours still waiting is taken back
            g_requests.erase(std::remove_if(g_requests.begin(), g_requests.end(), [&](const FriendRequest& r) { return r.from.empty() && Key(r.to) == Key(a_name); }),
                g_requests.end());
        }
        if (who.empty()) {
            Chat::System("You and " + Util::Trim(a_name) + " aren't friends on SkyBook.");
        } else {
            Activity::Note(who, Util::PlayerName() + " took them off their SkyBook friends");
            Chat::System(who + " is no longer your friend on SkyBook.");
        }
        Push();
    }

    bool Command(const std::string& a_line)
    {
        const auto line = Util::Trim(a_line);
        const auto low = Util::Lower(line);
        const auto rest = [&](std::size_t n) { return Util::Trim(line.substr(std::min(n, line.size()))); };
        if (low == "/friends") {
            const auto s = State();
            std::string list;
            for (const auto& f : s["friends"]) list += (list.empty() ? "" : ", ") + f.value("name", std::string{});
            std::string in;
            for (const auto& r : s["incoming"]) in += (in.empty() ? "" : ", ") + r.value("name", std::string{});
            Chat::System(list.empty() ? "You have no friends on SkyBook yet." : "Your SkyBook friends: " + list + ".");
            if (!in.empty()) Chat::System("Friend requests waiting: " + in + ".");
            return true;
        }
        if (low.rfind("/unfriend ", 0) == 0) {
            Remove(rest(10));
            return true;
        }
        if (low.rfind("/friend", 0) != 0 || (low.size() > 7 && low[7] != ' ')) return false;
        auto args = rest(7);
        const auto sp = args.find(' ');
        const auto verb = Util::Lower(args.substr(0, sp));
        const auto name = sp == std::string::npos ? std::string{} : Util::Trim(args.substr(sp + 1));
        if (verb == "accept") Answer(name, true);
        else if (verb == "decline") Answer(name, false);
        else if (verb == "remove" || verb == "unfriend") Remove(name);
        else if (verb == "add") Request(name);
        else if (!args.empty()) Request(args);   // "/friend Lydia"
        else Chat::System("/friend add Name, /friend accept Name, /friend decline Name, /friend remove Name, /friends");
        return true;
    }

    bool Are(const std::string& a_a, const std::string& a_b)
    {
        std::scoped_lock lock(g_mx);
        return AreLocked(a_a, a_b);
    }

    std::vector<std::string> Of(const std::string& a_name)
    {
        std::vector<std::string> out;
        const auto k = Key(Me(a_name));
        std::scoped_lock lock(g_mx);
        for (const auto& [key, f] : g_friends) {
            if (key.first == k) out.push_back(Shown(Key(f.a) == key.second ? f.a : f.b));
            else if (key.second == k) out.push_back(Shown(Key(f.a) == key.first ? f.a : f.b));
        }
        return out;
    }

    std::string Between(const std::string& a_name)
    {
        std::scoped_lock lock(g_mx);
        if (AreLocked({}, a_name)) return "friends";
        if (const auto* r = PendingLocked({}, a_name)) return r->from.empty() ? "sent" : "received";
        return {};
    }

    bool BlockedBetween(const std::string& a_a, const std::string& a_b)   // 2.6.3
    {
        std::scoped_lock lock(g_mx);
        return BlockedLocked(a_a, a_b);
    }

    json ProfileOf(const std::string& a_name)
    {
        json list = json::array();
        for (const auto& n : Of(a_name)) list.push_back(n);
        json out = { { "list", list }, { "count", list.size() } };
        if (!Me(a_name).empty()) out["you"] = Between(a_name);
        return out;
    }

    json State()
    {
        json friends = json::array(), incoming = json::array(), outgoing = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& [key, f] : g_friends) {
            if (!key.first.empty()) continue;   // the player's own sort first ("")
            friends.push_back({ { "name", f.a.empty() ? f.b : f.a }, { "day", f.day } });
        }
        for (const auto& r : g_requests) {
            if (r.to.empty()) incoming.push_back({ { "id", r.id }, { "name", r.from }, { "day", r.day } });
            else if (r.from.empty()) outgoing.push_back({ { "id", r.id }, { "name", r.to }, { "day", r.day } });
        }
        return { { "on", Flag("sbFriends", true) }, { "friends", friends }, { "incoming", incoming }, { "outgoing", outgoing }, { "today", Today() }, { "pop", Flag("popFriend", false) } };
    }

    void PushPage() { Push(); }

    json Save()
    {
        json friends = json::array(), requests = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& [key, f] : g_friends) friends.push_back({ f.a, f.b, f.day });
        for (const auto& r : g_requests) requests.push_back({ { "id", r.id }, { "from", r.from }, { "to", r.to }, { "day", r.day }, { "answer", r.answer }, { "why", r.why } });
        json blocks = json::array();   // 2.6.3
        for (const auto& [key, b] : g_blocks) blocks.push_back({ b.by, b.whom, b.day });
        return { { "friends", friends }, { "requests", requests }, { "blocks", blocks }, { "next", g_nextId } };
    }

    void Load(const json& a_j)
    {
        std::scoped_lock lock(g_mx);
        g_friends.clear();
        g_requests.clear();
        g_blocks.clear();
        g_nextId = 1;
        g_nextTurn = {};
        if (!a_j.is_object()) return;
        for (const auto& f : a_j.value("friends", json::array())) {
            if (!f.is_array() || f.size() < 3 || !f[0].is_string() || !f[1].is_string()) continue;
            const auto a = f[0].get<std::string>(), b = f[1].get<std::string>();
            g_friends[PairKey(a, b)] = { a, b, f[2].is_number() ? f[2].get<int>() : 0 };
        }
        for (const auto& b : a_j.value("blocks", json::array())) {
            if (!b.is_array() || b.size() < 3 || !b[0].is_string() || !b[1].is_string() || !b[2].is_number()) continue;
            const auto by = b[0].get<std::string>(), whom = b[1].get<std::string>();
            if (!by.empty()) g_blocks[{ Key(by), Key(whom) }] = { by, whom, b[2].get<int>() };
        }
        std::uniform_int_distribution<int> secs(30, 180);
        for (const auto& r : a_j.value("requests", json::array())) {
            FriendRequest q;
            q.id = r.value("id", 0u);
            q.from = r.value("from", std::string{});
            q.to = r.value("to", std::string{});
            q.day = r.value("day", 0);
            q.answer = r.value("answer", std::string{});
            q.why = r.value("why", std::string{});
            q.due = Clock::now() + std::chrono::seconds(secs(g_rng));   // a request of yours is thought over again
            if (q.from.empty() && q.to.empty()) continue;
            g_requests.push_back(q);
        }
        g_nextId = std::max<std::uint32_t>(a_j.value("next", 1u), 1);
        logger::info("Friends: {} friendship(s) and {} request(s) read from the save", g_friends.size(), g_requests.size());
    }

    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_friends.clear();
        g_requests.clear();
        g_blocks.clear();
        g_nextId = 1;
        g_nextTurn = {};
    }
}
