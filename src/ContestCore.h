#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

// Quests, special events and challenges (2.5.0): the catalogue (SKSE/Plugins/Oculory/games.json), whose turn it is and when,
// what a host may choose, how the model's answers are read, scores and codes. Knows nothing of the game
// (tests/live/contests.cpp runs it on its own); Contests.cpp and Hall.cpp feed it.
// Times are the game's days as a number (12.5: noon of the thirteenth day). "" is you.
namespace ContestCore
{
    using json = nlohmann::json;
    using Rng = std::mt19937;

    inline std::string Low(std::string a)
    {
        for (char& c : a) c = static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        return a;
    }
    inline std::string Trim(const std::string& a)
    {
        const auto i = a.find_first_not_of(" \t\r\n"), j = a.find_last_not_of(" \t\r\n");
        return i == std::string::npos ? std::string{} : a.substr(i, j - i + 1);
    }
    inline std::string Fill(std::string a_what, long a_n)
    {
        for (std::size_t at; (at = a_what.find("{n}")) != std::string::npos;) a_what.replace(at, 3, std::to_string(a_n));
        return a_what;
    }

    // ---- the catalogue ----------------------------------------------------------------------------------------------------
    enum class Kind { Quest, Event, Challenge };
    struct Task
    {
        Kind kind = Kind::Quest;
        std::string id, name, what, judge, stat, type, medium, only;
        std::string stat2;           // 2.8.0: two: the second thing to do; rivals: what the other side does; 2.9.8: either/all_either alternate stat
        bool week = false, dragons = false, landmark = false;
        long n = 0, n2 = 0;
        int points = 0, renown = 0;
        double hours = 24;
        std::vector<std::string> gods, needs;
    };
    inline std::string What(const Task& a_t)   // with its numbers: {n} and, for two things, {m}
    {
        auto out = Fill(a_t.what, a_t.n);
        for (std::size_t at; (at = out.find("{m}")) != std::string::npos;) out.replace(at, 3, std::to_string(a_t.n2));
        return out;
    }
    struct Riddle { std::string q; std::vector<std::string> a; };
    // 2.9.8: Curated peaceful, zero-combat scenic landmarks of Skyrim (rotates weekly for landmark photo challenges)
    inline const std::vector<std::string>& PeacefulLandmarks()
    {
        static const std::vector<std::string> k{
            "the Gildergreen in Whiterun",
            "the Blue Palace Courtyard in Solitude",
            "the Dragonsreach Great Porch",
            "the Temple of Mara in Riften",
            "the College of Winterhold Courtyard",
            "the steps of High Hrothgar",
            "Eldergleam Sanctuary",
            "the Skyforge in Whiterun",
            "the Markarth Waterfalls",
            "the Riften Canal Market",
            "the Bannered Mare hearth in Whiterun",
            "the Riverwood Mill by the White River"
        };
        return k;
    }
    struct Catalogue
    {
        std::vector<Task> quests, events, challenges;
        std::vector<Riddle> riddles;
        const std::vector<Task>& Of(Kind a_k) const { return a_k == Kind::Quest ? quests : a_k == Kind::Event ? events : challenges; }
        const Task* Find(Kind a_k, const std::string& a_id) const
        {
            for (const auto& t : Of(a_k)) {
                if (t.id == a_id) return &t;
            }
            return nullptr;
        }
    };
    inline Catalogue Read(const json& a_doc, std::string& a_wrong)   // what cannot be used is left out and named in a_wrong
    {
        Catalogue c;
        const auto strings = [](const json& a_j, const char* a_k) {
            std::vector<std::string> out;
            if (a_j.contains(a_k) && a_j[a_k].is_array()) for (const auto& s : a_j[a_k]) if (s.is_string()) out.push_back(s.get<std::string>());
            return out;
        };
        const auto list = [&](const char* a_key, Kind a_kind, std::vector<Task>& a_out) {
            std::set<std::string> ids;
            if (!a_doc.contains(a_key) || !a_doc[a_key].is_array()) return;
            for (const auto& j : a_doc[a_key]) {
                Task t;
                try {
                    t.kind = a_kind, t.id = j.value("id", ""), t.name = j.value("name", ""), t.what = j.value("what", ""), t.judge = j.value("judge", ""), t.stat = j.value("stat", ""), t.type = j.value("type", "");
                    t.medium = j.value("medium", ""), t.only = j.value("only", ""), t.week = j.value("every", std::string("day")) == "week", t.dragons = j.value("dragons", a_kind != Kind::Challenge);
                    t.landmark = j.value("landmark", false);
                    t.stat2 = j.value("stat2", ""), t.n2 = j.value("m", 0L);
                    t.n = j.value("n", 0L), t.points = std::clamp(j.value("points", 0), 0, 5000), t.renown = std::clamp(j.value("renown", 0), 0, 50), t.hours = std::clamp(j.value("hours", 24.0), 2.0, 240.0);
                    t.gods = strings(j, "gods"), t.needs = strings(j, "needs");
                } catch (...) {
                    a_wrong += std::string(a_key) + ": " + t.id + "; ";
                    continue;
                }
                static const std::set<std::string> kMedium{ "words", "meme", "selfie", "photo", "short", "caption" }, kType{ "race", "most", "contest", "double", "sale", "guilds", "hidden", "riddle" }, kQuest{ "", "two", "all", "rivals", "either", "all_either" };
                const bool needsTwo = (t.type == "two" || t.type == "rivals" || t.type == "either" || t.type == "all_either");
                const bool ok = !t.id.empty() && !t.name.empty() && !t.what.empty() && ids.insert(t.id).second && (a_kind != Kind::Quest || (!t.stat.empty() && t.n > 0 && kQuest.contains(t.type) && (!needsTwo || (!t.stat2.empty() && t.n2 > 0)))) && (a_kind != Kind::Challenge || kMedium.contains(t.medium)) &&
                                (a_kind != Kind::Event || (kType.contains(t.type) && (t.type != "race" || (!t.stat.empty() && t.n > 0)) && (t.type != "most" || !t.stat.empty()) && (t.type != "contest" || kMedium.contains(t.medium))));
                if (ok) a_out.push_back(std::move(t));
                else a_wrong += std::string(a_key) + ": " + t.id + "; ";
            }
        };
        list("quests", Kind::Quest, c.quests), list("events", Kind::Event, c.events), list("challenges", Kind::Challenge, c.challenges);
        if (a_doc.contains("riddles") && a_doc["riddles"].is_array()) {
            for (const auto& r : a_doc["riddles"]) {
                Riddle x{ r.is_object() && r.contains("q") && r["q"].is_string() ? r["q"].get<std::string>() : std::string{}, r.is_object() ? strings(r, "a") : std::vector<std::string>{} };
                if (!x.q.empty() && !x.a.empty()) c.riddles.push_back(std::move(x));
            }
        }
        return c;
    }

    // ---- a day's work, for those who cannot do what only you can ----------------------------------------------------------
    inline const std::map<std::string, long>& DayWork()   // the ledger's count for each trade: a good day's worth
    {
        static const std::map<std::string, long> k{ { "forged", 2 }, { "brewed", 4 }, { "enchanted", 1 }, { "hunted", 3 }, { "harvested", 12 }, { "mined", 7 }, { "felled", 9 }, { "gathered", 6 }, { "sewn", 2 }, { "guests", 9 },
            { "sold", 7 }, { "songs", 3 }, { "blessings", 2 }, { "arrests", 1 }, { "thefts", 2 }, { "errands", 1 }, { "company", 2 } };
        return k;
    }

    // ---- hosts ------------------------------------------------------------------------------------------------------------
    struct Patron { std::string name; std::string kind; };   // prince, divine or dragon
    inline bool Likes(const Task& a_t, const std::string& a_host) { return std::any_of(a_t.gods.begin(), a_t.gods.end(), [&](const std::string& g) { return Low(g) == Low(a_host); }); }
    template <class T>
    const T* Weighted(const std::vector<T>& a_from, const std::vector<double>& a_w, Rng& a_rng)
    {
        double all = 0;
        for (const double w : a_w) all += w;
        if (a_from.empty() || all <= 0) return nullptr;
        double at = std::uniform_real_distribution<double>(0, all)(a_rng);
        for (std::size_t i = 0; i < a_from.size(); ++i) {
            if ((at -= a_w[i]) <= 0 && a_w[i] > 0) return &a_from[i];
        }
        return nullptr;
    }
    // Everyone in turn, more or less: whoever was host lately waits. A dragon is one host in eight, when one lives.
    inline Patron PickHost(const std::vector<Patron>& a_can, const std::vector<std::string>& a_lately, Rng& a_rng)
    {
        const double gods = static_cast<double>(std::count_if(a_can.begin(), a_can.end(), [](const Patron& h) { return h.kind != "dragon"; })), dragons = static_cast<double>(a_can.size()) - gods;
        std::vector<double> w;
        for (const auto& h : a_can) {
            const auto it = std::find(a_lately.rbegin(), a_lately.rend(), h.name);
            const auto ago = it - a_lately.rbegin();
            double x = h.kind == "dragon" ? (gods > 0 && dragons > 0 ? gods / 7.0 / dragons : 1.0) : 1.0;
            if (it != a_lately.rend()) x *= ago < 6 ? 0.02 : ago < 14 ? 0.3 : 1.0;
            w.push_back(x);
        }
        const auto* h = Weighted(a_can, w, a_rng);
        return h ? *h : a_can.empty() ? Patron{} : a_can.front();
    }
    // What this host may choose from: up to a_most, those of their liking first, none that ran lately, none that cannot be done.
    inline std::vector<const Task*> Choices(const std::vector<Task>& a_all, const Patron& a_host, const std::vector<std::string>& a_lately, const std::function<bool(const Task&)>& a_can, std::size_t a_most, Rng& a_rng)
    {
        std::vector<const Task*> mine, rest, again;
        for (const auto& t : a_all) {
            if (!a_can(t) || (a_host.kind == "dragon" && !t.dragons)) continue;
            const bool lately = std::find(a_lately.begin(), a_lately.end(), t.id) != a_lately.end();
            (lately ? again : Likes(t, a_host.name) ? mine : rest).push_back(&t);
        }
        std::shuffle(mine.begin(), mine.end(), a_rng), std::shuffle(rest.begin(), rest.end(), a_rng), std::shuffle(again.begin(), again.end(), a_rng);
        std::vector<const Task*> out;
        for (auto* l : { &mine, &rest }) {
            for (const auto* t : *l) {
                if (out.size() < a_most) out.push_back(t);
            }
        }
        if (out.empty() && !again.empty()) out.push_back(again.front());   // everything ran lately: one of them again
        return out;
    }

    // ---- when -------------------------------------------------------------------------------------------------------------
    constexpr double kMorning = 6.0 / 24, kNight = 5.0 / 24;   // the day's things begin at six and end at five the next morning
    inline double DayEnd(double a_now) { return std::floor(a_now) + 1 + kNight; }
    inline bool DayDue(double a_now, int a_lastDay)   // a_lastDay: the day whose things were given last, -1 never
    {
        const int day = static_cast<int>(std::floor(a_now));
        return day != a_lastDay && a_now - std::floor(a_now) >= kMorning;
    }
    inline int WeekOf(double a_now) { return static_cast<int>(std::floor(a_now)) / 7; }
    inline double WeekEnd(double a_now) { return (WeekOf(a_now) + 1) * 7 + kNight; }
    // The next special event: a_min to a_max days after the last began (a_last below 0: some days into the game).
    inline double NextEvent(double a_last, double a_now, int a_min, int a_max, Rng& a_rng)
    {
        const int lo = std::clamp(a_min, 1, 60), hi = std::clamp(a_max, lo, 60);
        const double from = a_last < 0 ? a_now : a_last;
        return std::floor(from) + std::uniform_int_distribution<int>(lo, hi)(a_rng) + kMorning + std::uniform_real_distribution<double>(0.0, 0.35)(a_rng);
    }
    // ---- how many, and in what mood (2.8.0) --------------------------------------------------------------------------------
    // How much each of them can be bothered, 0 to 1, as the old books have them; whoever is not named is in between.
    inline double Temper(const std::string& a_host)
    {
        static const std::map<std::string, double> k{ { "azura", 0.8 }, { "boethiah", 0.75 }, { "clavicus vile", 0.6 }, { "hermaeus mora", 0.8 }, { "hircine", 0.8 }, { "malacath", 0.6 }, { "mehrunes dagon", 0.55 }, { "mephala", 0.75 },
            { "meridia", 0.85 }, { "molag bal", 0.65 }, { "namira", 0.35 }, { "nocturnal", 0.35 }, { "peryite", 0.95 }, { "sanguine", 0.3 }, { "sheogorath", 0.5 }, { "vaermina", 0.4 }, { "jyggalag", 1.0 }, { "akatosh", 0.75 },
            { "arkay", 0.85 }, { "dibella", 0.5 }, { "julianos", 0.9 }, { "kynareth", 0.6 }, { "mara", 0.7 }, { "stendarr", 0.85 }, { "talos", 0.75 }, { "zenithar", 0.95 }, { "paarthurnax", 0.55 }, { "alduin", 0.4 }, { "odahviing", 0.6 },
            { "durnehviir", 0.4 } };
        const auto it = k.find(Low(a_host));
        return it == k.end() ? 0.6 : it->second;
    }
    inline double Will(const std::string& a_host, double a_mood) { return std::clamp(Temper(a_host) + a_mood, 0.05, 0.97); }
    enum class Zeal { Lazy, Usual, Keen };
    inline Zeal ZealOf(double a_will) { return a_will < 0.38 ? Zeal::Lazy : a_will > 0.82 ? Zeal::Keen : Zeal::Usual; }
    // Somebody's mood after what they set is over: many takers please, none hurt. It wears off by itself, a fifth a day.
    inline double After(double a_mood, std::size_t a_takers, bool a_contest)
    {
        const double by = a_takers == 0 ? -0.25 : a_takers < (a_contest ? 3u : 2u) ? -0.1 : a_takers >= (a_contest ? 5u : 4u) ? 0.15 : 0.0;
        return std::clamp(a_mood + by, -0.45, 0.35);
    }
    inline double Fade(double a_mood) { return std::abs(a_mood) < 0.02 ? 0.0 : a_mood * 0.8; }
    // What each pays: several at once are not several times as much, and a mood shows in the purse.
    inline double Pay(std::size_t a_n, Zeal a_z)
    {
        const double share = a_n <= 1 ? 1.0 : a_n == 2 ? 0.65 : 0.5;
        return share * (a_z == Zeal::Lazy ? 0.7 : a_z == Zeal::Keen ? 1.1 : 1.0);
    }
    inline Task Paid(Task a_t, double a_pay)
    {
        if (a_t.points > 0) a_t.points = std::max(10, static_cast<int>(std::lround(a_t.points * a_pay / 10.0)) * 10);
        if (a_t.renown > 0) a_t.renown = std::max(1, static_cast<int>(std::lround(a_t.renown * a_pay)));
        return a_t;
    }
    struct Due   // somebody means to set something at that time
    {
        double at = 0;
        Kind kind = Kind::Quest;
        bool week = false;
        Patron host;
        Zeal zeal = Zeal::Usual;
        double pay = 1;
    };
    struct Shirk { std::string host; Kind kind = Kind::Quest; bool week = false; };   // whose turn it was, and who could not be bothered
    // A day's (or a week's) things of one kind: a_lo of them at least, up to a_hi: each beyond the least is somebody's turn, and
    // whether they take it is up to them. The first comes at once, the others in their own time, the lazy ones late.
    inline std::vector<Due> Plan(Kind a_kind, bool a_week, double a_now, double a_until, int a_lo, int a_hi, bool a_moods, const std::vector<Patron>& a_hosts, std::vector<std::string>& a_drawn, const std::map<std::string, double>& a_mood, std::vector<Shirk>& a_shirk, Rng& a_rng)
    {
        std::vector<Due> out;
        const auto roll = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(a_rng); };
        a_hi = std::clamp(a_hi, 0, 5), a_lo = std::clamp(a_lo, 0, a_hi);
        // nothing that would be over before anybody could do it
        const double last = a_until - (a_week ? 2.2 : 0.4);
        auto left = a_hosts;
        for (int i = 0; i < a_hi && !left.empty(); ++i) {
            const auto h = PickHost(left, a_drawn, a_rng);
            if (h.name.empty()) break;
            a_drawn.push_back(h.name);
            // each is somebody else's; a second challenge from the same one there never is, however few they are
            if (a_kind == Kind::Challenge || a_hosts.size() > 5) std::erase_if(left, [&](const Patron& p) { return p.name == h.name; });
            const auto m = a_mood.find(h.name);
            const double will = Will(h.name, m == a_mood.end() ? 0.0 : m->second);
            const bool must = static_cast<int>(out.size()) < a_lo;
            if (a_moods && !must && roll(0, 1) > will * 0.9) {
                a_shirk.push_back({ h.name, a_kind, a_week });
                continue;
            }
            const auto zeal = a_moods ? ZealOf(will) : Zeal::Usual;
            double at = a_now;
            if (!out.empty()) at = a_week ? a_now + roll(0.3, 1.2) * static_cast<double>(out.size()) : a_now + roll(0.07, 0.2) * static_cast<double>(out.size());
            if (zeal == Zeal::Lazy && !out.empty()) at += a_week ? 0.4 : 0.06;
            if (at > last) {
                if (!must) continue;
                at = a_now;
            }
            out.push_back({ at, a_kind, a_week, h, zeal, 1.0 });
        }
        for (auto& d : out) d.pay = Pay(out.size(), d.zeal);
        std::stable_sort(out.begin(), out.end(), [](const Due& a, const Due& b) { return a.at < b.at; });
        return out;
    }

    // When a_n entries come in: spread over the first four fifths, in order.
    inline std::vector<double> EntryTimes(double a_from, double a_until, int a_n, Rng& a_rng)
    {
        std::vector<double> t;
        const double len = std::max(0.0, a_until - a_from);
        for (int i = 0; i < a_n; ++i) t.push_back(a_from + len * (0.04 + 0.76 * (i + std::uniform_real_distribution<double>(0.1, 0.9)(a_rng)) / std::max(1, a_n)));
        std::sort(t.begin(), t.end());
        return t;
    }

    // ---- what the model answers ----------------------------------------------------------------------------------------------
    // Lines "LABEL: rest", the label in capitals or not, with or without ** around it; a line without a label goes on with the
    // one before. The labels asked for only.
    inline std::map<std::string, std::string> Labelled(const std::string& a_text, const std::vector<std::string>& a_labels)
    {
        std::map<std::string, std::string> out;
        std::string at;
        std::size_t i = 0;
        while (i <= a_text.size()) {
            const auto end = std::min(a_text.find('\n', i), a_text.size());
            auto line = Trim(a_text.substr(i, end - i));
            i = end + 1;
            while (!line.empty() && (line.front() == '*' || line.front() == '#' || line.front() == '-' || line.front() == '`')) line.erase(line.begin());
            line = Trim(line);
            std::string found;
            for (const auto& l : a_labels) {
                if (Low(line.substr(0, l.size())) != Low(l) || l.size() < found.size()) continue;
                auto p = l.size();
                while (p < line.size() && (line[p] == '*' || line[p] == ' ')) ++p;
                if (p < line.size() && line[p] == ':') found = l;
            }
            if (!found.empty()) {
                auto rest = line.substr(line.find(':', found.size()) + 1);
                while (!rest.empty() && (rest.front() == '*' || rest.front() == ' ')) rest.erase(rest.begin());
                at = found;
                out[at] = Trim(rest);
            } else if (!at.empty() && !line.empty() && out[at].size() < 1500) {
                out[at] += (out[at].empty() ? "" : " ") + line;
            }
            if (end == a_text.size()) break;
        }
        return out;
    }
    inline std::string Unquote(std::string a)
    {
        a = Trim(a);
        while (a.size() > 1 && (a.front() == '"' || a.front() == '`') && a.back() == a.front()) a = Trim(a.substr(1, a.size() - 2));
        return a;
    }
    inline std::vector<std::string> Split(const std::string& a_text, std::size_t a_most)   // at " | "
    {
        std::vector<std::string> out;
        std::size_t i = 0;
        while (out.size() + 1 < a_most) {
            const auto at = a_text.find('|', i);
            if (at == std::string::npos) break;
            out.push_back(Unquote(a_text.substr(i, at - i))), i = at + 1;
        }
        out.push_back(Unquote(a_text.substr(i)));
        return out;
    }
    struct Chosen { const Task* task = nullptr; std::string theme, post; };
    // 2.7.1: the announcement alone: some models write the title over it ("Market Leader | We all want...", "**Market
    // Leader**: we all want...").
    inline std::string Bare(std::string a_post, const Task& a_t)
    {
        a_post = Unquote(a_post);
        for (const auto& title : { a_t.name, a_t.id }) {
            std::size_t i = 0;
            while (i < a_post.size() && (a_post[i] == '*' || a_post[i] == '#' || a_post[i] == '"' || a_post[i] == '[' || a_post[i] == ' ')) ++i;
            if (title.empty() || Low(a_post.substr(i, title.size())) != Low(title)) continue;
            auto j = i + title.size();
            while (j < a_post.size() && (a_post[j] == '*' || a_post[j] == '"' || a_post[j] == ']' || a_post[j] == ' ')) ++j;
            const auto rest = a_post.substr(j);
            for (const std::string_view mark : { "|", ":", "\xE2\x80\x94", "\xE2\x80\x93", "- ", "\n" }) {
                if (!rest.starts_with(mark)) continue;
                j += mark.size();
                while (j < a_post.size() && (a_post[j] == '*' || a_post[j] == ' ')) ++j;
                if (j < a_post.size()) return Unquote(a_post.substr(j));
                break;
            }
        }
        return a_post;
    }
    // "likes | the announcement" (a challenge: "meme | the theme | the announcement"): one of those offered, by its id or name.
    inline Chosen ReadChoice(const std::string& a_line, const std::vector<const Task*>& a_offered, bool a_theme)
    {
        Chosen c;
        auto parts = Split(a_line, 6);
        if (parts.empty()) return c;
        const auto id = Low(parts[0]);
        for (const auto* t : a_offered) {
            if (Low(t->id) == id || Low(t->name) == id) c.task = t;
        }
        if (!c.task) {
            for (const auto* t : a_offered) {   // "id: likes", "[likes]"
                const auto at = id.find(Low(t->id));
                const auto word = [&](std::size_t i) { return i < id.size() && (std::isalnum(static_cast<unsigned char>(id[i])) || id[i] == '_'); };
                if (at != std::string::npos && !(at && word(at - 1)) && !word(at + t->id.size()) && id.size() < t->id.size() + 30) c.task = t;
            }
        }
        if (!c.task) return c;
        const auto plain = [](std::string a) {
            std::erase_if(a, [](char x) { return x == '*' || x == '"' || x == '#' || x == '[' || x == ']'; });
            return Low(Trim(a));
        };
        std::vector<std::string> rest(parts.begin() + 1, parts.end());
        std::erase_if(rest, [&](const std::string& p) { return p.empty() || plain(p) == Low(c.task->name) || plain(p) == Low(c.task->id); });   // the title again
        if (a_theme && rest.size() > 1) c.theme = rest.front(), rest.erase(rest.begin());
        const auto title = [&](const std::string& p) {   // one of its own: "The Golden Stalls", "none"
            if (plain(p) == "none" || p == "-") return true;
            int big = 0;
            bool word = false;
            for (std::size_t i = 0; i < p.size(); ++i) {
                const auto c = static_cast<unsigned char>(p[i]);
                if (c == '.' || c == '!' || c == '?' || c == ',') return false;
                if (!word && std::isupper(c)) ++big;
                if (!word && std::islower(c) && p.find(' ', i) != i + 1 && p.find(' ', i) != i + 2 && p.find(' ', i) != i + 3) return false;
                word = p[i] != ' ' && p[i] != '*';
            }
            return big >= 2;
        };
        while (rest.size() > 1 && title(rest.front())) rest.erase(rest.begin());
        for (const auto& p : rest) c.post += (c.post.empty() ? "" : " ") + p;
        c.post = Bare(c.post, *c.task);
        if (Low(c.theme) == "none" || c.theme == "-") c.theme.clear();
        return c;
    }
    struct Verdict { int winner = 0; std::string why, post; std::vector<std::string> on; };   // winner: 1..a_n; 0: not to be read
    inline Verdict ReadVerdict(const std::string& a_text, int a_n)
    {
        Verdict v;
        std::vector<std::string> labels{ "WINNER", "WHY", "POST" };
        for (int i = 1; i <= a_n; ++i) labels.push_back("ON " + std::to_string(i));
        const auto l = Labelled(a_text, labels);
        const auto get = [&](const std::string& k) { const auto it = l.find(k); return it == l.end() ? std::string{} : Unquote(it->second); };
        for (const char c : get("WINNER")) {
            if (c >= '1' && c <= '0' + a_n) {
                v.winner = c - '0';
                break;
            }
        }
        v.why = get("WHY"), v.post = get("POST");
        for (int i = 1; i <= a_n; ++i) v.on.push_back(get("ON " + std::to_string(i)));
        return v;
    }

    // ---- scores -----------------------------------------------------------------------------------------------------------
    struct Entry
    {
        std::string who;             // "" you
        std::uint32_t post = 0;
        std::string text, cap, pic, about, id;   // about: what the picture shows; id: a short's
        double at = 0;
        int likes = 0, dislikes = 0, hype = 0;
        long Score() const { return static_cast<long>(likes) - dislikes + 2L * hype; }
    };
    inline std::vector<std::size_t> Ranked(const std::vector<Entry>& a_e)   // the best score first; of two alike the earlier
    {
        std::vector<std::size_t> i(a_e.size());
        for (std::size_t k = 0; k < i.size(); ++k) i[k] = k;
        std::stable_sort(i.begin(), i.end(), [&](std::size_t a, std::size_t b) { return a_e[a].Score() != a_e[b].Score() ? a_e[a].Score() > a_e[b].Score() : a_e[a].at < a_e[b].at; });
        return i;
    }

    // ---- riddles ----------------------------------------------------------------------------------------------------------
    inline bool Solves(const std::string& a_text, const std::vector<std::string>& a_answers)
    {
        std::string t = " ";
        for (const char c : Low(a_text)) t += std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80 ? c : ' ';
        t += ' ';
        return std::any_of(a_answers.begin(), a_answers.end(), [&](const std::string& a) { return t.find(" " + Low(a) + " ") != std::string::npos; });
    }

    // ---- the Hall's codes -------------------------------------------------------------------------------------------------
    // "H27" standing on its own, in the order they are named.
    inline std::vector<int> Codes(const std::string& a_text)
    {
        std::vector<int> out;
        const auto word = [&](std::size_t i) { return i < a_text.size() && (std::isalnum(static_cast<unsigned char>(a_text[i])) || a_text[i] == '_' || static_cast<unsigned char>(a_text[i]) >= 0x80); };
        for (std::size_t i = 0; i < a_text.size(); ++i) {
            if ((a_text[i] != 'H' && a_text[i] != 'h') || (i && word(i - 1))) continue;
            std::size_t j = i + 1;
            while (j < a_text.size() && std::isdigit(static_cast<unsigned char>(a_text[j]))) ++j;
            if (j == i + 1 || j - i > 5 || word(j)) continue;
            const int n = std::stoi(a_text.substr(i + 1, j - i - 1));
            if (n > 0 && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
        }
        return out;
    }
    struct Known { int n = 0; std::string who, medium; bool week = false; int day = 0; };   // an entry, as plain words may mean it
    // "yesterday's meme", "the meme of the week", "Nazeem's winning selfie": the one it can only mean, or 0. a_all: newest first.
    inline int Meant(const std::string& a_text, const std::vector<Known>& a_all, int a_today)
    {
        const auto t = Low(a_text);
        const auto has = [&](const std::string& w) { return t.find(w) != std::string::npos; };
        const bool wins = has("winning") || has("winner") || has(" won") || has("of the day") || has("of the week") || has("hall of echoes") || has("last week") || has("yesterday");
        if (!wins) return 0;
        std::string medium;
        for (const char* m : { "meme", "selfie", "photo", "short", "caption" }) if (has(m)) medium = m;
        const bool week = has("week"), yesterday = has("yesterday");
        for (const auto& k : a_all) {
            const bool named = !k.who.empty() && has(Low(k.who) + "'s");
            if (!medium.empty() && k.medium != medium) continue;
            if (named && (has("winning") || has("winner"))) return k.n;
            if (medium.empty()) continue;
            if (yesterday && !k.week && a_today - k.day <= 2) return k.n;
            if (week && k.week && a_today - k.day <= 14) return k.n;
            if (!yesterday && !week && has("of the day") && !k.week && a_today - k.day <= 2) return k.n;
        }
        return 0;
    }
}
