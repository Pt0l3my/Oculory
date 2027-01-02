#include "Oculory.h"

#include "ContestCore.h"
#include "PublicAPI.h"

#include <random>

// Posting on a friend's page (2.5.0): on SkyBook, friends write on each other's pages: NPCs on their friends' and on
// yours, you on theirs. Whoever's page it is answers under it, and you can write under a post on your page as well.
//  - NPCs write on a page, and answer there, when they decide to (Minds.cpp, 2.7.0), sbWallsDay posts a game day at most.
//    What you write gets its answer at once: a turn of its own (oculory_wall.prompt, on World chat's row).
//  - Kept with the save: the last thirty posts of a page. The page: Walls::Page, inside WorldChat::Profile.
// g_mx is a leaf: World chat's lock may be held when Page is called, nothing of World chat is called while it is held.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    struct Note { std::string who, text; };           // who: "" you
    struct Post
    {
        int id = 0;
        std::string who, text;
        int day = 0;
        std::vector<Note> under;
        std::string pic;   // 2.8.4: optional picture uploaded straight to SkyBook
    };
    std::mutex g_mx;
    std::map<std::string, std::vector<Post>> g_walls;   // the page's owner in small letters ("" yours) -> posts, oldest first
    std::map<std::string, std::string> g_names;         // owner -> the name as written
    int g_nextId = 1, g_today = -1, g_made = 0;
    Clock::time_point g_next{}, g_busySince{};
    std::atomic<bool> g_busy{ false };
    std::mt19937 g_rng{ std::random_device{}() };
    struct Due { std::string owner; int id = 0; };
    std::deque<Due> g_due;                              // posts of yours (or words under one) that wait for an answer

    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_default, a_lo, a_hi);
    }
    bool Flag(const char* a_key, bool a_default = true)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Today()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<int>(cal->GetDaysPassed()) : 0;
    }
    std::string Me(const std::string& a_n) { return Util::Lower(a_n) == Util::Lower(Util::PlayerName()) ? std::string{} : a_n; }
    std::string Shown(const std::string& a_n) { return a_n.empty() ? Util::PlayerName() : a_n; }
    std::string RoleOf(const std::string& a_n)
    {
        for (const auto& r : WorldChat::Roster()) if (Util::Lower(r.name) == Util::Lower(a_n)) return r.role;
        return {};
    }
    std::string TieOf(const std::string& a_a, const std::string& a_b)   // what b is to a, and the last thing between them
    {
        const auto t = Familiarity::Get(Shown(a_a), Shown(a_b));
        auto out = t.how.empty() ? std::string{ "a friend on SkyBook" } : t.how;
        if (!t.notes.empty()) out += "; last: " + t.notes.back();
        return out;
    }
    int Add(const std::string& a_owner, const std::string& a_who, const std::string& a_text)   // its number
    {
        int id;
        {
            std::scoped_lock lock(g_mx);
            auto& w = g_walls[Util::Lower(a_owner)];
            g_names[Util::Lower(a_owner)] = a_owner;
            w.push_back({ id = g_nextId++, a_who, Util::Utf8Prefix(a_text, 600), Today(), {} });
            if (w.size() > 30) w.erase(w.begin());
        }
        if (a_owner.empty()) Notices::Add("wall", a_who, a_text);
        Familiarity::NoteOnline(Shown(a_who), Shown(a_owner), "a post on their page");
        if (!a_who.empty()) Activity::Note(a_who, std::format("wrote on {}'s page on SkyBook: \"{}\"", Shown(a_owner), a_text));
        Moderators::Read(a_who, a_text, Shown(a_owner));
        return id;
    }
    void Under(const std::string& a_owner, int a_id, const std::string& a_who, const std::string& a_text)
    {
        std::string author;
        bool found = false;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_walls.find(Util::Lower(a_owner));
            if (it == g_walls.end()) return;
            for (auto& p : it->second) if (p.id == a_id && p.under.size() < 20) p.under.push_back({ a_who, Util::Utf8Prefix(a_text, 400) }), author = p.who, found = true;
        }
        if (!found || a_who.empty()) return;
        if (a_owner.empty() || author.empty()) Notices::Add("wall", a_who, a_text);
        Activity::Note(a_who, std::format("wrote under a post on {}'s page on SkyBook: \"{}\"", Shown(a_owner), a_text));
    }
    void Show(const std::string& a_owner)   // game thread: the page again, if it is open
    {
        Browser::ProfileAgain(Shown(a_owner));
    }

    // Somebody answers what you wrote (on their page, or under theirs on yours). Game thread.
    void Turn(const std::string& a_owner, const std::string& a_who, int a_id, const std::string& a_answers)
    {
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) return;
        json earlier = json::array(), thread = nullptr;
        std::uint64_t uuid = 0;   // 2.7.0: the one who answers, for their biography
        for (const auto& r : WorldChat::Roster()) if (Util::Lower(r.name) == Util::Lower(a_answers)) uuid = WorldChat::Uuid(r.name, r.base, false);
        {
            std::scoped_lock lock(g_mx);
            if (const auto it = g_walls.find(Util::Lower(a_owner)); it != g_walls.end()) {
                for (const auto& p : it->second) {
                    json under = json::array();
                    for (const auto& n : p.under) under.push_back({ { "who", Shown(n.who) }, { "text", Emojis::InWords(n.text) } });
                    json j = { { "who", Shown(p.who) }, { "text", Emojis::InWords(p.text) }, { "under", under } };
                    if (p.id == a_id) thread = j;
                    else earlier.push_back(std::move(j));
                }
            }
        }
        if (thread.is_null()) return;
        while (earlier.size() > 4) earlier.erase(earlier.begin());
        const json ctx = { { "owner", Shown(a_owner) }, { "owner_role", a_owner.empty() ? "" : RoleOf(a_owner) }, { "writer", Shown(a_who) }, { "writer_role", a_who.empty() ? "" : RoleOf(a_who) }, { "tie", TieOf(a_answers, Util::Lower(a_answers) == Util::Lower(a_owner) ? a_who : a_owner) }, { "uuid", uuid },
            { "answers", a_answers }, { "thread", thread }, { "earlier", earlier }, { "happened", WorldChat::Happenings(4) }, { "player_name", Util::PlayerName() }, { "nsfw", Flag("wcNsfw", false) } };
        g_busy = true, g_busySince = Clock::now();
        const auto& hand = a_answers;
        if (!hand.empty() && Util::Lower(hand) != Util::Lower(Util::PlayerName())) WorldChat::OnDevice(hand, std::format("writing on {}'s page on SkyBook", Shown(a_owner)), 60.0f);
        const bool queued = PublicSendCustomPromptToLLM("oculory_wall", SnLink::Row().c_str(), Util::Dump(ctx).c_str(), [a_owner, a_id, a_answers](const char* a_response, int a_success) {
            const std::string text = a_response ? a_response : "";
            g_busy = false;
            if (!a_success) return logger::warn("SkyBook: a page's turn failed: {}", text.substr(0, 200));
            const auto said = ContestCore::Labelled(text, { "ANSWER" });
            const auto words = [&](const char* a_key) {
                const auto it = said.find(a_key);
                auto t = it == said.end() ? std::string{} : WorldChat::CleanText(it->second);
                return t.size() < 2 || ContestCore::Low(t).starts_with("none") ? std::string{} : t;
            };
            Util::RunOnGameThread([a_owner, a_id, a_answers, answer = words("ANSWER")]() {
                if (!answer.empty()) Under(a_owner, a_id, Me(a_answers), answer);
                Show(a_owner);
            });
        });
        if (!queued) g_busy = false;
    }
}

namespace Walls
{
    bool On() { return Flag("sbWalls") && Friends::On(); }

    void Tick()   // game thread
    {
        const auto now = Clock::now();
        if (g_busy && now - g_busySince > 4min) g_busy = false;
        if (g_busy || now < g_next || !On()) return;
        g_next = now + 5s;
        Due due;
        {
            std::scoped_lock lock(g_mx);
            if (!g_due.empty()) due = g_due.front(), g_due.pop_front();
        }
        const auto can = WorldChat::CanWrite();
        const auto able = [&](const std::string& a_n) { return std::any_of(can.begin(), can.end(), [&](const std::string& n) { return Util::Lower(n) == Util::Lower(a_n); }); };
        if (due.id) {   // yours first: the page's owner, or on your own page whoever wrote the post, answers
            std::string who, answers;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& p : g_walls[Util::Lower(due.owner)]) if (p.id == due.id) who = p.who, answers = due.owner.empty() ? p.who : due.owner;
            }
            if (!answers.empty() && able(answers)) Turn(due.owner, who, due.id, answers);
            return;
        }
    }

    // ---- 2.7.0: for Minds ------------------------------------------------------------------------------------------------
    // What friends wrote on an NPC's page within three days and got no word for yet. Any thread.
    std::vector<Open> Unanswered(const std::string& a_owner)
    {
        std::vector<Open> out;
        const int today = Today();
        std::scoped_lock lock(g_mx);
        const auto it = g_walls.find(Util::Lower(a_owner));
        if (a_owner.empty() || it == g_walls.end()) return out;
        for (const auto& p : it->second) {
            if (p.who.empty() || today - p.day > 3 || std::any_of(p.under.begin(), p.under.end(), [&](const Note& n) { return Util::Lower(n.who) == Util::Lower(a_owner); })) continue;
            out.push_back({ p.who, p.text });
        }
        return out;
    }
    bool MayWrite(const std::string& a_who, const std::string& a_owner)   // a_owner "": your page
    {
        if (!On() || !Friends::Are(a_who, a_owner)) return false;
        std::scoped_lock lock(g_mx);
        if (Today() != g_today) g_today = Today(), g_made = 0;
        return g_made < Num("sbWallsDay", 6, 0, 60);
    }
    void WriteBy(const std::string& a_who, const std::string& a_owner, const std::string& a_text)   // game thread
    {
        if (!MayWrite(a_who, a_owner)) return;
        {
            std::scoped_lock lock(g_mx);
            ++g_made;
        }
        Add(a_owner, a_who, a_text);
        Ledger::Count(a_who, "wall_posts");
        if (!a_owner.empty()) Minds::Note(a_owner, a_who + " wrote on their SkyBook page: \"" + a_text + "\"", 3);
        Show(a_owner);
    }
    bool AnswerBy(const std::string& a_owner, const std::string& a_who, const std::string& a_text)   // game thread: under the last thing a_who wrote on their page
    {
        int id = 0;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_walls.find(Util::Lower(a_owner));
            if (it == g_walls.end()) return false;
            for (const auto& p : it->second) if (Util::Lower(p.who) == Util::Lower(a_who)) id = p.id;
        }
        if (!id) return false;
        Under(a_owner, id, a_owner, a_text);
        Minds::Note(a_who, a_owner + " answered what they wrote on " + a_owner + "'s page: \"" + a_text + "\"", 1.5);
        Show(a_owner);
        return true;
    }

    std::string Write(const std::string& a_owner, const std::string& a_text)   // you, on a friend's page; "" done. Game thread
    {
        const auto text = WorldChat::CleanText(a_text), owner = Me(a_owner);
        if (!On()) return "Writing on pages is switched off.";
        if (text.empty()) return "Write something first.";
        if (owner.empty()) return "That is your own page: a post to World chat shows there.";
        if (!Friends::Are({}, owner)) return "Only friends write on each other's pages. Send " + a_owner + " a friend request first.";
        const int id = Add(owner, {}, text);
        Ledger::Count("", "wall_posts");
        {
            std::scoped_lock lock(g_mx);
            g_due.push_back({ owner, id });
            g_next = Clock::now() + std::chrono::seconds(6 + g_rng() % 14);
        }
        WorldChat::NotifyLfmWall(owner);
        return {};
    }
    std::string Answer(const std::string& a_owner, int a_id, const std::string& a_text)   // you, under a post. Game thread
    {
        const auto text = WorldChat::CleanText(a_text), owner = Me(a_owner);
        if (text.empty()) return "Write something first.";
        if (!owner.empty() && !Friends::Are({}, owner)) return "Only friends write on each other's pages.";
        Under(owner, a_id, {}, text);
        std::scoped_lock lock(g_mx);
        g_due.push_back({ owner, a_id });
        g_next = Clock::now() + std::chrono::seconds(6 + g_rng() % 14);
        return {};
    }

    void PostOwn(const std::string& a_text, const std::string& a_pic)
    {
        const auto text = Util::Trim(a_text);
        if (text.empty() && a_pic.empty()) return;
        {
            std::scoped_lock lock(g_mx);
            auto& w = g_walls[""];
            g_names[""] = "";
            Post p;
            p.id = g_nextId++;
            p.who = "";
            p.text = Util::Utf8Prefix(text, 600);
            p.day = Today();
            p.pic = a_pic;
            w.push_back(std::move(p));
            if (w.size() > 30) w.erase(w.begin());
        }
        Browser::ProfileAgain(Util::PlayerName());
    }

    void PostPicture(const std::string& a_pic, const std::string& a_text)
    {
        if (a_pic.empty()) return;
        PostOwn(a_text, a_pic);
    }

    json Page(const std::string& a_owner)   // newest first; World chat's lock may be held
    {
        json out = json::array();
        const auto key = Util::Lower(Me(a_owner));
        const int today = Today();
        std::scoped_lock lock(g_mx);
        const auto it = g_walls.find(key);
        if (it == g_walls.end()) return out;
        for (auto p = it->second.rbegin(); p != it->second.rend(); ++p) {
            json under = json::array();
            for (const auto& n : p->under) under.push_back({ { "who", Shown(n.who) }, { "text", n.text } });
            json row = { { "id", p->id }, { "who", Shown(p->who) }, { "text", p->text }, { "ago", std::max(0, today - p->day) }, { "under", under } };
            if (!p->pic.empty()) row["pic"] = p->pic;
            out.push_back(std::move(row));
        }
        return out;
    }

    json Save()
    {
        json walls = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& [key, posts] : g_walls) {
            json list = json::array();
            for (const auto& p : posts) {
                json under = json::array();
                for (const auto& n : p.under) under.push_back({ n.who, n.text });
                json row = { { "id", p.id }, { "who", p.who }, { "text", p.text }, { "day", p.day }, { "under", under } };
                if (!p.pic.empty()) row["pic"] = p.pic;
                list.push_back(std::move(row));
            }
            if (!list.empty()) walls.push_back({ { "of", g_names[key] }, { "posts", list } });
        }
        return { { "walls", walls }, { "next", g_nextId } };
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        g_nextId = std::max(1, a_j.value("next", 1));
        for (const auto& w : a_j.value("walls", json::array())) {
            const auto of = Util::JStr(w, "of");
            auto& list = g_walls[Util::Lower(of)];
            g_names[Util::Lower(of)] = of;
            for (const auto& j : w.value("posts", json::array())) {
                Post p{ j.value("id", 0), Util::JStr(j, "who"), Util::JStr(j, "text"), j.value("day", 0), {}, Util::JStr(j, "pic") };
                for (const auto& n : j.value("under", json::array())) if (n.is_array() && n.size() == 2 && n[0].is_string() && n[1].is_string()) p.under.push_back({ n[0].get<std::string>(), n[1].get<std::string>() });
                list.push_back(std::move(p));
            }
        }
        g_next = Clock::now() + 3min;
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_walls.clear(), g_names.clear(), g_due.clear();
        g_nextId = 1, g_today = -1, g_made = 0, g_busy = false;
    }
}
