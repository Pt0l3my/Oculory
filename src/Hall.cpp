#include "Oculory.h"

#include "ContestCore.h"
#include "PublicAPI.h"

#include <map>
#include <random>

// The Hall of Echoes (2.5.0): every contest's winner, kept for good, with the score at the end, the host's verdict, the two
// who came next and what was said of them, and comments since. Each has a code, H27, that anyone can write in World chat:
// it is a link there, and whoever answers has the entry before them (Mentioned).
//  - Kept outside the save, one file for each playthrough (SKSE/Plugins/Oculory/hall/<playthrough>.json), its pictures as
//    copies of their own (pictures/hall), so nothing is lost when a picture or a post is. The save keeps which entries it knows:
//    after loading an older one the later winners are hidden, not deleted.
//  - NPCs comment: mostly on the newest (hallRecent game days, a week's winners three times as long), on an old one when
//    somebody cites it, and once in a while they dig one up. oculory_hall.prompt, two or three people a turn, at most
//    hallPerDay comments a game day.
// g_mx is a leaf, as in Contests.cpp.

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    std::mutex g_mx;
    std::map<int, json> g_all;          // code -> entry
    std::set<int> g_known;              // those this save knows
    std::map<int, double> g_cited;      // code -> the game day it was last cited
    std::string g_playthrough;
    bool g_dirty = false;
    int g_today = -1, g_said = 0;       // comments made today
    int g_wanted = 0;                   // cited just now: a turn about it soon
    Clock::time_point g_next{}, g_busySince{}, g_save{};
    std::atomic<bool> g_busy{ false };
    std::mt19937 g_rng{ std::random_device{}() };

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
    double Now()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    std::filesystem::path File(const std::string& a_playthrough)
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"hall" / (a_playthrough + ".json");
    }
    void Write()   // g_mx held
    {
        if (g_playthrough.empty() || !g_dirty) return;
        g_dirty = false, g_save = Clock::now();
        json list = json::array();
        for (const auto& [n, e] : g_all) list.push_back(e);
        const auto text = Util::Dump(json{ { "version", 1 }, { "entries", list } });
        Util::Spawn("Hall: saving", [path = File(g_playthrough), text]() {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
            const auto next = std::filesystem::path(path).concat(L".new");   // whole or not at all
            {
                std::ofstream out(next, std::ios::binary);
                out << text;
                if (!out.good()) return logger::warn("Hall: the archive could not be written");
            }
            std::filesystem::rename(next, path, ec);
            if (ec) logger::warn("Hall: the archive could not be replaced: {}", ec.message());
        });
    }
    void Open(const std::string& a_playthrough)   // g_mx held
    {
        g_all.clear();
        g_playthrough = Util::IsLeafName(a_playthrough) ? a_playthrough : std::string{};
        if (g_playthrough.empty()) return;
        try {
            std::ifstream in(File(g_playthrough), std::ios::binary);
            if (!in) return;
            for (const auto doc = json::parse(in); const auto& e : doc.value("entries", json::array())) {
                if (e.is_object() && e.value("n", 0) > 0) g_all[e.value("n", 0)] = e;
            }
        } catch (const std::exception& e) {
            logger::warn("Hall: the archive could not be read ({}): it is kept as it is, and a new one begins", e.what());
            std::error_code ec;
            std::filesystem::rename(File(g_playthrough), File(g_playthrough + "-unreadable"), ec);
        }
    }
    bool Shows(int a_n) { return g_known.contains(a_n) && g_all.contains(a_n); }   // g_mx held
    std::vector<int> Newest()   // g_mx held
    {
        std::vector<int> out;
        for (auto it = g_known.rbegin(); it != g_known.rend(); ++it) if (g_all.contains(*it)) out.push_back(*it);
        return out;
    }
    std::string Title(const json& a_e) { const auto t = Util::JStr(a_e, "theme"); return Util::JStr(a_e, "name") + (t.empty() ? "" : " (" + t + ")"); }
    json Told(const json& a_e, std::size_t a_comments)   // for a prompt
    {
        const auto one = [](const json& w) { return json{ { "who", Util::JStr(w, "who") }, { "text", Util::JStr(w, "text") }, { "caption", Util::JStr(w, "cap") }, { "shows", Util::JStr(w, "shows") }, { "likes", w.value("likes", 0) }, { "dislikes", w.value("dislikes", 0) }, { "hype", w.value("hype", 0) }, { "said", Util::JStr(w, "said") } }; };
        json others = json::array(), comments = json::array();
        for (const auto& o : a_e.value("others", json::array())) others.push_back(one(o));
        const auto all = a_e.value("comments", json::array());
        for (std::size_t i = all.size() > a_comments ? all.size() - a_comments : 0; i < all.size(); ++i) comments.push_back({ { "who", Util::JStr(all[i], "who") }, { "text", Util::JStr(all[i], "text") } });
        const int ago = std::max(0, static_cast<int>(std::floor(Now())) - static_cast<int>(std::floor(a_e.value("at", 0.0))));
        return { { "code", "H" + std::to_string(a_e.value("n", 0)) }, { "name", Title(a_e) }, { "week", a_e.value("week", false) }, { "event", a_e.value("event", false) }, { "medium", Util::JStr(a_e, "medium") }, { "host", Util::JStr(a_e, "host") }, { "why", Util::JStr(a_e, "why") }, { "robbed", Util::JStr(a_e, "robbed") },
            { "count", a_e.value("count", 0) }, { "ago", ago == 0 ? "today" : ago == 1 ? "yesterday" : std::to_string(ago) + " days ago" }, { "winner", one(a_e.value("winner", json::object())) }, { "others", others }, { "comments", comments } };
    }

    void Say(int a_n, const std::string& a_who, const std::string& a_text, int a_vote)   // g_mx held
    {
        const auto it = g_all.find(a_n);
        if (it == g_all.end()) return;
        auto& e = it->second;
        if (a_vote) e["later"][a_vote > 0 ? "likes" : "dislikes"] = (e.contains("later") ? e["later"].value(a_vote > 0 ? "likes" : "dislikes", 0) : 0) + 1;
        if (!a_text.empty()) {
            auto& c = e["comments"];
            if (!c.is_array()) c = json::array();
            c.push_back({ { "who", a_who.empty() ? Util::PlayerName() : a_who }, { "you", a_who.empty() }, { "text", Util::Utf8Prefix(a_text, 400) }, { "at", Now() } });
            while (c.size() > 80) c.erase(c.begin());
        }
        g_dirty = true;
    }

    // A turn about an entry: who has a reason to say something, and what they say. Game thread.
    void Talk(int a_n, bool a_cited)
    {
        json entry;
        {
            std::scoped_lock lock(g_mx);
            if (!Shows(a_n)) return;
            entry = g_all[a_n];
        }
        const auto can = WorldChat::CanWrite();
        std::vector<std::pair<std::string, std::string>> want;   // who, why
        std::set<std::string> spoke;
        const auto comments = entry.value("comments", json::array());
        for (std::size_t i = comments.size() > 4 ? comments.size() - 4 : 0; i < comments.size(); ++i) spoke.insert(Util::Lower(Util::JStr(comments[i], "who")));
        const auto add = [&](const std::string& a_who, const std::string& a_why, double a_chance) {
            if (a_who.empty() || std::uniform_real_distribution<double>(0, 1)(g_rng) > a_chance || spoke.contains(Util::Lower(a_who))) return;
            if (std::none_of(can.begin(), can.end(), [&](const std::string& n) { return Util::Lower(n) == Util::Lower(a_who); })) return;
            if (std::none_of(want.begin(), want.end(), [&](const auto& w) { return Util::Lower(w.first) == Util::Lower(a_who); })) want.emplace_back(a_who, a_why);
        };
        const auto winner = entry.value("winner", json::object());
        const auto name = Util::JStr(winner, "who");
        for (const auto& o : entry.value("others", json::array())) add(Util::JStr(o, "who"), "lost to it, and was told: \"" + Util::JStr(o, "said") + "\"", 0.5);
        if (!winner.value("you", false)) add(name, "won with it", comments.empty() ? 0.25 : 0.5);
        for (const auto& f : Friends::Of(winner.value("you", false) ? std::string{} : name)) add(f, "a friend of " + name, 0.3);
        auto rest = can;
        std::shuffle(rest.begin(), rest.end(), g_rng);
        for (const auto& n : rest) if (want.size() < 4) add(n, a_cited ? "just had it pointed out in World chat" : "came across it while browsing", 0.8);
        if (want.empty()) return;
        std::shuffle(want.begin(), want.end(), g_rng);
        want.resize(std::min<std::size_t>(want.size(), 2 + g_rng() % 2));
        json people = json::array();
        std::vector<std::string> names;
        for (const auto& [who, why] : want) {
            std::string role;
            for (const auto& r : WorldChat::Roster()) if (Util::Lower(r.name) == Util::Lower(who)) role = r.role;
            people.push_back({ { "name", who }, { "role", role }, { "why", why } }), names.push_back(who);
        }
        // the host answers whoever questions the verdict, now and then
        const auto host = Util::JStr(entry, "host");
        if (!comments.empty() && !spoke.contains(Util::Lower(host)) && g_rng() % 5 == 0) people.push_back({ { "name", host }, { "role", "the host, who chose the winner" }, { "why", "answers the comments, if one of them questions the verdict" } }), names.push_back(host);
        if (!PublicSendCustomPromptToLLM || !SkyNet::Available()) return;
        g_busy = true, g_busySince = Clock::now();
        const json ctx = { { "entry", Told(entry, 8) }, { "people", people }, { "cited", a_cited }, { "player_name", Util::PlayerName() }, { "nsfw", Flag("wcNsfw", false) } };
        for (const auto& n : names) WorldChat::OnDevice(n, std::format("looking at H{} in the Hall of Echoes", a_n), 90.0f);
        logger::info("Hall: {} look at H{}{}", names.size(), a_n, a_cited ? " (it was cited)" : "");
        const bool queued = PublicSendCustomPromptToLLM("oculory_hall", SnLink::Row().c_str(), Util::Dump(ctx).c_str(), [a_n, names](const char* a_response, int a_success) {
            const std::string text = a_response ? a_response : "";
            g_busy = false;
            if (!a_success) return logger::warn("Hall: the comments' turn failed: {}", text.substr(0, 200));
            const auto said = ContestCore::Labelled(text, names);
            std::scoped_lock lock(g_mx);
            int n = 0;
            for (const auto& who : names) {
                const auto it = said.find(who);
                if (it == said.end()) continue;
                auto parts = ContestCore::Split(it->second, 2);
                const auto mark = ContestCore::Low(parts[0]);
                const int vote = parts.size() < 2 ? 0 : mark.find("dislike") != std::string::npos ? -1 : mark.find("like") != std::string::npos ? 1 : 0;
                const auto words = WorldChat::CleanText(parts.back());
                if (words.size() < 2 || ContestCore::Low(words).starts_with("none")) continue;
                Say(a_n, who, words, vote), ++n;
                Activity::Note(who, std::format("wrote under H{} in the Hall of Echoes: \"{}\"", a_n, words));
            }
            g_said += n;
            if (n) Util::RunOnGameThread([]() { Contests::Push(); });
        });
        if (!queued) g_busy = false;
    }
}

namespace Hall
{
    int Add(json a_e)   // game thread: a new winner; its code
    {
        std::vector<std::pair<std::string, std::string>> copies;
        int n = 0;
        {
            std::scoped_lock lock(g_mx);
            if (g_playthrough.empty()) Open(WorldChat::PlaythroughId());
            n = (g_all.empty() ? 0 : g_all.rbegin()->first) + 1;
            const auto keep = [&](json& w, int i) {
                const auto pic = Util::JStr(w, "pic");
                if (pic.empty() || pic.starts_with("hall/")) return;
                const auto own = std::format("hall/{}_{}_{}{}", g_playthrough.substr(0, 8), n, i, std::filesystem::path(pic).extension().string());
                copies.emplace_back(pic, own);
                w["pic"] = own;
            };
            a_e["n"] = n;
            if (a_e.contains("winner")) keep(a_e["winner"], 1);
            if (a_e.contains("others")) for (std::size_t i = 0; i < a_e["others"].size(); ++i) keep(a_e["others"][i], static_cast<int>(i) + 2);
            a_e["comments"] = json::array();
            g_all[n] = std::move(a_e);
            g_known.insert(n);
            if (const int most = Num("hallKeep", 0, 0, 100000); most > 0) {
                while (static_cast<int>(g_known.size()) > most) {
                    const int old = *g_known.begin();
                    g_known.erase(g_known.begin()), g_all.erase(old);
                }
            }
            g_dirty = true;
            Write();
            g_next = std::min(g_next, Clock::now() + 90s);
        }
        const auto folder = Pictures::FolderFs();
        std::error_code ec;
        std::filesystem::create_directories(folder / L"hall", ec);
        for (const auto& [from, to] : copies) {
            std::filesystem::copy_file(folder / std::filesystem::path(from), folder / std::filesystem::path(to), std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) logger::warn("Hall: a winner's picture could not be kept: {}", ec.message());
        }
        return n;
    }

    // The entry a text points at, by its code or in plain words: for the prompt; null for none. World chat's lock may be held.
    json Mentioned(const std::string& a_text)
    {
        std::scoped_lock lock(g_mx);
        if (g_known.empty() || a_text.empty()) return nullptr;
        for (const int n : ContestCore::Codes(a_text)) if (Shows(n)) return Told(g_all[n], 4);
        std::vector<ContestCore::Known> all;
        for (const int n : Newest()) {
            const auto& e = g_all[n];
            all.push_back({ n, Util::JStr(e.value("winner", json::object()), "who"), Util::JStr(e, "medium"), e.value("week", false), static_cast<int>(std::floor(e.value("at", 0.0))) });
            if (all.size() > 60) break;
        }
        const int n = ContestCore::Meant(a_text, all, static_cast<int>(std::floor(Now())));
        return n ? Told(g_all[n], 4) : json(nullptr);
    }
    // Somebody wrote about it ("" you): a turn on it soon, and it is alive again for a day. Any thread.
    void Cited(const std::string& a_who, const std::string& a_text)
    {
        std::scoped_lock lock(g_mx);
        if (g_known.empty()) return;
        for (const int n : ContestCore::Codes(a_text)) {
            if (!Shows(n)) continue;
            const double now = Now(), age = now - g_all[n].value("at", 0.0);
            if (age > 14 && !(g_all[n].value("revived", false))) {   // an old one comes back to life
                g_all[n]["revived"] = true, g_dirty = true;
                const auto w = g_all[n].value("winner", json::object());
                Util::RunOnGameThread([who = w.value("you", false) ? std::string{} : Util::JStr(w, "who")]() { Ledger::Count(who, "revived"); });
            }
            g_cited[n] = now;
            if (a_who.empty() || g_rng() % 3 == 0) g_wanted = n;
        }
    }
    json Recent(std::size_t a_most)   // the latest winners, for the prompt
    {
        json out = json::array();
        std::scoped_lock lock(g_mx);
        const double now = Now();
        for (const int n : Newest()) {
            const auto& e = g_all[n];
            if (out.size() >= a_most || now - e.value("at", 0.0) > 4) break;
            out.push_back({ { "code", "H" + std::to_string(n) }, { "name", Title(e) }, { "who", Util::JStr(e.value("winner", json::object()), "who") }, { "host", Util::JStr(e, "host") }, { "robbed", Util::JStr(e, "robbed") } });
        }
        return out;
    }

    void Tick()   // game thread
    {
        const auto now = Clock::now();
        if (g_busy && now - g_busySince > 4min) g_busy = false;
        int about = 0;
        bool cited = false;
        {
            std::scoped_lock lock(g_mx);
            if (g_dirty && now - g_save > 60s) Write();
            if (now < g_next || g_known.empty()) return;
            g_next = now + 20s;
            const double day = Now();
            if (static_cast<int>(day) != g_today) g_today = static_cast<int>(day), g_said = 0;
            if (g_busy || !Flag("hallComments") || g_said >= Num("hallPerDay", 12, 0, 100)) return;
            if (g_wanted && Shows(g_wanted)) {
                about = std::exchange(g_wanted, 0), cited = true;
            } else {
                std::vector<int> can;
                std::vector<double> w;
                const double recent = Num("hallRecent", 3, 1, 30);
                for (const auto n : Newest()) {
                    const auto& e = g_all[n];
                    const double age = day - e.value("at", 0.0), life = e.value("week", false) ? recent * 3 : recent;
                    const auto c = g_cited.find(n);
                    const double back = c == g_cited.end() ? 9 : day - c->second;
                    const double said = static_cast<double>(e.value("comments", json::array()).size());
                    double x = age < life ? (1.0 - age / life) / (1.0 + said * 0.25) : back < 1.0 ? 0.6 * (1.0 - back) : 0.0;
                    if (x <= 0 && age > 10) x = 0.004;   // dug up
                    if (x > 0) can.push_back(n), w.push_back(x);
                }
                g_next = now + std::chrono::seconds(std::uniform_int_distribution<int>(240, 600)(g_rng));
                if (can.empty()) return;
                about = can[std::discrete_distribution<std::size_t>(w.begin(), w.end())(g_rng)];
            }
        }
        Talk(about, cited);
    }

    std::string Comment(int a_n, const std::string& a_text)   // yours; "" done, else why not. Game thread
    {
        const auto text = WorldChat::CleanText(a_text);
        std::scoped_lock lock(g_mx);
        if (!Shows(a_n)) return "That is not in the Hall.";
        if (text.empty()) return "Write something first.";
        Say(a_n, {}, text, 0);
        g_cited[a_n] = Now(), g_wanted = a_n, g_next = std::min(g_next, Clock::now() + 12s);
        return {};
    }
    void Vote(int a_n, int a_vote)   // yours: 1, -1, 0
    {
        std::scoped_lock lock(g_mx);
        if (!Shows(a_n)) return;
        auto& e = g_all[a_n];
        if (!e.contains("later") || !e["later"].is_object()) e["later"] = json::object();
        const int had = e.value("vote", 0);
        const auto count = [&](int v, int by) { if (v) { auto& l = e["later"][v > 0 ? "likes" : "dislikes"]; l = std::max(0, (l.is_number() ? l.get<int>() : 0) + by); } };
        count(had, -1), count(a_vote == had ? 0 : a_vote, 1);
        e["vote"] = a_vote == had ? 0 : a_vote;
        g_dirty = true;
    }
    json Codes()   // for the chatbox: code -> {who, name}, of the newest 200
    {
        json out = json::object();
        std::scoped_lock lock(g_mx);
        int k = 0;
        for (const int n : Newest()) {
            if (++k > 200) break;
            const auto& e = g_all[n];
            const auto w = e.value("winner", json::object());
            out[std::to_string(n)] = { { "who", Util::JStr(w, "who") }, { "name", Title(e) }, { "host", Util::JStr(e, "host") }, { "pic", Util::JStr(w, "pic") }, { "text", Util::JStr(w, "cap").empty() ? Util::JStr(w, "text") : Util::JStr(w, "cap") }, { "likes", w.value("likes", 0) } };
        }
        return out;
    }
    json Page()   // everything this save knows, newest first
    {
        json out = json::array();
        std::scoped_lock lock(g_mx);
        for (const int n : Newest()) out.push_back(g_all[n]);
        return out;
    }
    json Save()
    {
        std::scoped_lock lock(g_mx);
        Write();
        return { { "known", g_known } };
    }
    void Load(const json& a_j)
    {
        const auto id = WorldChat::PlaythroughId();
        std::scoped_lock lock(g_mx);
        if (g_dirty) Write();
        Open(id);
        g_known = a_j.is_object() ? a_j.value("known", std::set<int>{}) : std::set<int>{};
        g_cited.clear(), g_wanted = 0, g_today = -1, g_next = Clock::now() + 2min;
        if (!g_all.empty()) logger::info("Hall: {} entries, {} of them known to this save", g_all.size(), g_known.size());
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        if (g_dirty) Write();
        g_all.clear(), g_known.clear(), g_cited.clear(), g_playthrough.clear(), g_wanted = 0, g_busy = false;
    }
}
