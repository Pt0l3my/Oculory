#include "Oculory.h"

#include "ContestCore.h"
#include "HostCore.h"
#include "PublicAPI.h"
#include "stb/stb_image.h"

#include <map>
#include <random>

// Quests, special events and challenges (2.5.0). Each game day a god, a Prince or a living dragon sets a quest (everyone who
// does it is rewarded) and a challenge (a contest: one entry each, a deadline, one winner); each game week a bigger one of
// both; every three to ten days a special event. ContestCore.h has the rules, SKSE/Plugins/Oculory/games.json the catalogue.
//  - The plugin draws the hosts and offers each what can be done now and has not run lately; one turn of the model chooses,
//    sets the theme and writes the announcements (oculory_host.prompt). No model, or an answer that can't be read: dice and
//    ready words.
//  - Quests count what the ledger counts anyway (Ledger::All), from the hour they were set: for NPCs far away too, whose
//    trades the economy simulates. What only you can do is a good day's work at their trade for everyone else.
//  - Entries: World chat's "entry" turns, spread over the time there is; yours is any answer to the host's post. At the end
//    the three best liked go to the host, with their pictures on one sheet for the vision row (oculory_verdict.prompt); the
//    host may overrule the crowd, and is rude about whom they like.
//  - 2.7.1: whoever has set something hosts it until it ends (HostCore.h): the announcement with its plain facts is theirs, not the
//    Network's; they answer whoever asks what is to be done (World chat puts them among the writers), and once or twice a
//    game day they say something about it unasked (HostTurn, qsHostPosts), with a reason of their own they keep.
//  - Winners go into the Hall of Echoes (Hall.cpp). Winning and finishing for the same host earns their favour, and the most
//    favoured of all is their champion.
// g_mx is a leaf: World chat may call Posted, Answered, ForPrompt and the stories with its own lock held, and nothing here
// calls World chat, the ledger or the shop while holding g_mx.

namespace
{
    using namespace ContestCore;
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    struct Run   // a quest, or a special event
    {
        std::string id, host, hostKind, post, theme, why;   // post: the announcement; why (2.7.1): the host's own reason
        bool week = false, event = false;
        double from = 0, until = 0;
        std::map<std::string, long> base;      // "stat|who" -> what they had when it was set
        std::vector<std::string> done;         // small letters ("" you), the first first
        json more = json::object();            // an event's own: guilds, whom to find, the riddle; 2.8.0: the sum of all, the other host
        bool over = false;
        double pay = 1;                        // 2.8.0: what it pays of the book's: several at once pay less each, a lazy host too
        std::shared_ptr<const Task> own;       // the task with that
    };
    struct Contest   // a challenge, or an event the crowd decides
    {
        std::string key, id, host, hostKind, theme, post, why;
        std::string pic, picAbout, picWho;     // a caption contest's picture
        bool week = false, event = false, extended = false, judging = false;
        double from = 0, until = 0;
        std::uint32_t postId = 0;              // the announcement
        std::vector<Entry> entries;
        std::vector<double> due;               // when the next NPC entries come
        std::set<std::string> asked;           // who had their turn (small letters)
        double pay = 1;                        // 2.8.0, as above
        std::shared_ptr<const Task> own;
        int tries = 0;
        Clock::time_point asking{}, judgeAt{};
    };
    struct Story { std::string who, text; Clock::time_point until; };
    struct Voice   // 2.7.1: what a host has said of their own accord
    {
        int day = -1, n = 0;             // how often that game day
        double last = -1;                // when
        std::deque<std::string> words;   // the last few, not to be said again
    };
    struct Say { std::string who, text, tag, pic; Clock::time_point at; };

    struct Under { std::uint32_t post = 0; std::string key, name, slot; bool first = false; };   // 2.8.0: a host's post, and what it is about

    std::mutex g_mx;
    Catalogue g_book;
    std::deque<Under> g_under;                                    // the last of them
    std::map<std::string, std::string> g_answering;               // host (small letters) -> the thing they are asked about
    std::vector<Due> g_plan;                                      // who means to set something, and when
    std::map<std::string, double> g_moods;                        // host -> better or worse than they are by nature
    std::vector<Shirk> g_shirk;                                   // whose turn it was today, or this week, and could not be bothered
    std::vector<Run> g_runs;
    std::vector<Contest> g_contests;
    std::map<std::string, std::map<std::string, int>> g_favour;   // host -> who (small letters) -> how much
    std::map<std::string, std::string> g_champions;               // host -> who
    std::vector<std::string> g_lately, g_hosts;                   // "q:likes", "c:meme"; hosts, newest last
    std::deque<std::string> g_themes;
    std::deque<Story> g_stories;
    std::map<std::string, Voice> g_voices;                        // 2.7.1: host -> what they have said
    std::string g_lastHost;                                       // who spoke last of them: never two in a row
    std::deque<Say> g_says;
    int g_day = -1, g_week = -1, g_serial = 0;
    double g_lastEvent = -1, g_nextEvent = -1;
    std::atomic<bool> g_busy{ false };
    Clock::time_point g_busySince{}, g_nextCheck{}, g_nextSlow{}, g_nextEntry{}, g_nextNews{};
    std::deque<std::pair<std::string, std::string>> g_news;       // who, text
    Rng g_rng{ std::random_device{}() };
    bool g_changed = false;

    bool Flag(const char* a_key, bool a_default = true)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    int Num(const char* a_key, int a_default, int a_lo, int a_hi)
    {
        const auto v = Config::Get(a_key);
        return std::clamp(v.is_number() ? static_cast<int>(v.get<double>()) : a_default, a_lo, a_hi);
    }
    double Now()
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
    bool Can(const Task& a_t)
    {
        return std::all_of(a_t.needs.begin(), a_t.needs.end(), [](const std::string& n) { return Flag(n.c_str(), false); });
    }
    std::string When(double a_until, double a_now)   // "until five tomorrow morning"
    {
        const double h = std::max(0.0, (a_until - a_now) * 24);
        const int days = static_cast<int>(std::floor(a_until)) - static_cast<int>(std::floor(a_now));
        const int hour = static_cast<int>(std::lround((a_until - std::floor(a_until)) * 24)) % 24;
        const auto clock = std::format("{} {}", hour % 12 ? hour % 12 : 12, hour < 12 ? "in the morning" : hour < 18 ? "in the afternoon" : "at night");
        return h < 1.5 ? "for an hour yet" : days <= 0 ? "until " + clock : days == 1 ? "until tomorrow, " + clock : std::format("for {} days, until {}", days, clock);
    }
    void Changed() { g_changed = true; }   // g_mx held
    void Later(const std::string& a_who, std::string a_text, const std::string& a_tag = {}, float a_wait = 0, const std::string& a_pic = {})   // g_mx held: a host's post, one after another
    {
        auto at = Clock::now() + std::chrono::milliseconds(static_cast<int>(a_wait * 1000) + 3000);
        for (const auto& s : g_says) at = std::max(at, s.at + std::chrono::milliseconds(static_cast<int>(std::uniform_real_distribution<float>(18000, 45000)(g_rng))));
        g_says.push_back({ a_who, std::move(a_text), a_tag, a_pic, at });
    }
    void Tell(const std::string& a_who, const std::string& a_text) { if (Flag("qsNews")) { g_news.emplace_back(a_who, a_text); while (g_news.size() > 6) g_news.pop_front(); } }   // g_mx held
    void Remind(const std::string& a_who, const std::string& a_text)   // g_mx held: something they may bring up
    {
        if (a_who.empty()) return;
        g_stories.push_back({ a_who, a_text, Clock::now() + 40min });
        while (g_stories.size() > 8) g_stories.pop_front();
    }
    const Task* TaskOf(const Run& a_r) { return a_r.own ? a_r.own.get() : g_book.Find(a_r.event ? Kind::Event : Kind::Quest, a_r.id); }
    const Task* TaskOf(const Contest& a_c) { return a_c.own ? a_c.own.get() : g_book.Find(a_c.event ? Kind::Event : Kind::Challenge, a_c.id); }
    template <class T>
    void Own(T& a_x)   // its own copy of the task, with what it pays
    {
        if (const auto* t = TaskOf(a_x); t && !a_x.own && std::abs(a_x.pay - 1) > 0.001) a_x.own = std::make_shared<const Task>(Paid(*t, a_x.pay));
    }
    std::string KeyOf(const Run& a_r) { return std::format("q:{}:{:.2f}", a_r.id, a_r.from); }
    std::string SlotOf(const Run& a_r) { return a_r.event ? "special event" : a_r.week ? "quest of the week" : "quest of the day"; }
    std::string SlotOf(const Contest& a_c) { return a_c.event ? "special event" : a_c.week ? "challenge of the week" : "challenge of the day"; }
    // What it asks for, in words: sides, riddles and whom to look for have their own.
    std::string WhatOf(const Run& a_r, const Task& a_t)
    {
        if (a_t.type == "riddle") return "answer a riddle, \"" + Util::JStr(a_r.more, "q") + "\" (the first right answer wins)";
        if (a_t.type == "guilds" && a_r.more.contains("sides")) return std::format("the {} against the {}: whose people collect more likes", a_r.more["sides"][0].value("label", ""), a_r.more["sides"][1].value("label", ""));
        if (a_t.type == "hidden") return "find " + Util::JStr(a_r.more, "who") + ", who is hiding somewhere: whoever stands before them first wins";
        auto what = What(a_t);
        for (const auto& [mark, name] : { std::pair<std::string, std::string>{ "{a}", a_r.host }, { "{b}", Util::JStr(a_r.more, "host2") } }) {
            for (std::size_t at; !name.empty() && (at = what.find(mark)) != std::string::npos;) what.replace(at, mark.size(), name);
        }
        return what;
    }

    // ---- who may host -----------------------------------------------------------------------------------------------------
    std::vector<Patron> Patrons()
    {
        const std::set<std::string> dragons{ "alduin", "paarthurnax", "odahviing", "durnehviir" };
        const auto v = Config::Get("qsDragons");
        const auto which = v.is_string() ? v.get<std::string>() : std::string("all");
        std::set<std::string> dead, met;
        for (const auto& n : WorldChat::Dead()) dead.insert(Util::Lower(n));
        for (const auto& n : WorldChat::MetNames()) met.insert(Util::Lower(n));
        std::vector<Patron> out;
        for (const auto& r : WorldChat::Roster()) {
            const auto low = Util::Lower(r.name);
            if (dead.contains(low)) continue;
            if (r.group == "divine") out.push_back({ r.name, Util::Lower(r.role).find("prince") != std::string::npos || r.name == "Jyggalag" ? "prince" : "divine" });
            else if (dragons.contains(low) && which != "off" && (which == "all" || met.contains(low))) out.push_back({ r.name, "dragon" });
        }
        return out;
    }

    // ---- what is counted --------------------------------------------------------------------------------------------------
    std::map<std::string, long> Snapshot(const Task& a_t)   // no lock of ours held
    {
        std::map<std::string, long> out;
        const auto put = [&](const std::string& a_stat, bool a_you, bool a_others) {
            for (const auto& [who, n] : Ledger::All(a_stat)) {
                if (who.empty() ? a_you : a_others) out[a_stat + "|" + who] = n;
            }
        };
        put(a_t.stat, a_t.only != "npc", a_t.only != "you");
        if (!a_t.stat2.empty()) put(a_t.stat2, a_t.only != "npc", a_t.only != "you");   // 2.8.0 / 2.9.8: two, rivals, either, all_either
        return out;
    }
    // Who has done it by now: small letters, how much. a_now: another Snapshot.
    std::vector<std::pair<std::string, long>> Doing(const Task& a_t, const Run& a_r, const std::map<std::string, long>& a_now, bool a_all)
    {
        std::vector<std::pair<std::string, long>> out;
        if (a_t.type == "either") {
            // 2.9.8: Dual-target quest (e.g. 1 mudcrab photo OR 10 mudcrab emojis): either stat meeting its target completes it
            std::set<std::string> people;
            for (const auto& [k, n] : a_now) {
                const auto bar = k.find('|');
                if (bar != std::string::npos) people.insert(k.substr(bar + 1));
            }
            for (const auto& who : people) {
                const auto k1 = a_t.stat + "|" + who, k2 = a_t.stat2 + "|" + who;
                const auto n1 = a_now.find(k1), h1 = a_r.base.find(k1);
                const auto n2 = a_now.find(k2), h2 = a_r.base.find(k2);
                const long g1 = (n1 == a_now.end() ? 0L : n1->second) - (h1 == a_r.base.end() ? 0L : h1->second);
                const long g2 = (n2 == a_now.end() ? 0L : n2->second) - (h2 == a_r.base.end() ? 0L : h2->second);
                if (a_all ? (g1 > 0 || g2 > 0) : ((a_t.n > 0 && g1 >= a_t.n) || (a_t.n2 > 0 && g2 >= a_t.n2))) {
                    out.emplace_back(who, std::max(g1, g2));
                }
            }
            return out;
        }
        for (const auto& [k, n] : a_now) {
            const auto bar = k.find('|');
            const auto stat = k.substr(0, bar), who = k.substr(bar + 1);
            if (stat == a_t.stat2 && stat != a_t.stat) continue;   // looked at with the first
            const auto had = a_r.base.find(k);
            const long got = n - (had == a_r.base.end() ? 0 : had->second);
            const long need = a_t.n;
            if (a_t.type == "two" && !a_all) {   // 2.8.0: the other half as well
                const auto k2 = a_t.stat2 + "|" + who;
                const auto n2 = a_now.find(k2), had2 = a_r.base.find(k2);
                if ((n2 == a_now.end() ? 0 : n2->second) - (had2 == a_r.base.end() ? 0 : had2->second) < a_t.n2) continue;
            }
            if (got > 0 && (a_all || (need > 0 && got >= need))) out.emplace_back(who, got);
        }
        return out;
    }
    long Since(const Run& a_r, const std::string& a_stat, const std::string& a_who)   // how much of it somebody has done since it was set
    {
        const auto b = a_r.base.find(a_stat + "|" + Key(a_who));
        return std::max(0L, Ledger::Fresh(a_who, a_stat) - (b == a_r.base.end() ? 0 : b->second));
    }
    // The sums of two sides, or of everybody (one side): who did how much.
    std::array<std::map<std::string, long>, 2> Sides(const Task& a_t, const Run& a_r, const std::map<std::string, long>& a_now)
    {
        std::array<std::map<std::string, long>, 2> out;
        for (const auto& [k, n] : a_now) {
            const auto bar = k.find('|');
            const auto stat = k.substr(0, bar);
            const auto had = a_r.base.find(k);
            const long got = n - (had == a_r.base.end() ? 0 : had->second);
            if (got > 0 && (stat == a_t.stat || stat == a_t.stat2)) out[stat == a_t.stat ? 0 : 1][k.substr(bar + 1)] += got;
        }
        return out;
    }
    void Favour(const std::string& a_host, const std::string& a_kind, const std::string& a_who, int a_n)   // g_mx held
    {
        const auto key = Key(a_who);
        auto& f = g_favour[a_host];
        f[key] += a_n;
        auto& champion = g_champions[a_host];
        if (f[key] < 6 || (!champion.empty() && Key(champion) == key) || (!champion.empty() && f[key] <= f[Key(champion)])) return;
        champion = Shown(a_who);
        Tell(champion, std::format("{} is now the champion of {}, having pleased them more than anybody else.", champion, a_host));
        const auto who = key.empty() ? std::string{} : a_who;
        Util::RunOnGameThread([who, a_kind, host = a_host]() {
            Ledger::Count(who, "champion");
            const auto got = Shop::Unlock(who, "favour:" + a_kind);
            if (who.empty()) Chat::System(std::format("You are the champion of {}.{}", host, got.empty() ? "" : " Yours to wear (Flare > Yours): " + got + "."));
        });
    }

    // ---- setting the day's things ------------------------------------------------------------------------------------------
    struct Slot
    {
        std::string label, what;
        Patron host;
        Kind kind = Kind::Quest;
        bool week = false;
        double until = 0;
        std::vector<Task> offered;
        Zeal zeal = Zeal::Usual;      // 2.8.0
        double pay = 1, mood = 0;
        std::string rival;            // the other god, should they choose something with two sides
    };
    std::string Named(std::string a_what, const std::string& a_host, const std::string& a_rival)   // whose the two sides are
    {
        for (const auto& [mark, name] : { std::pair<std::string, std::string>{ "{a}", a_host }, { "{b}", a_rival } }) {
            for (std::size_t at; !name.empty() && (at = a_what.find(mark)) != std::string::npos;) a_what.replace(at, mark.size(), name);
        }
        return a_what;
    }
    std::string PlainPost(const Slot& a_s, const Task& a_t)
    {
        const auto what = Named(What(a_t), "me", a_s.rival);
        static const std::array<const char*, 4> kQuest{ "I want to see this today: %w. Whoever does it will not regret it.", "Something to do, for once: %w. I am watching.", "Mortals. %w. That is all I ask.", "Here is a small thing, and I reward small things: %w." };
        static const std::array<const char*, 4> kContest{ "A contest: %w. Answer me here, one each, and I will choose.", "Show me what you have: %w. One each. I decide.", "I am bored, so: %w. Answer this. The best one wins, and I will say what I think of the others.", "%w. One try each. Make it a good one." };
        static const std::array<const char*, 3> kEvent{ "Hear me, all of you: %w.", "Something out of the ordinary: %w.", "It has been too quiet. So: %w." };
        std::string t = a_s.kind == Kind::Event ? kEvent[g_rng() % 3] : a_s.kind == Kind::Quest ? kQuest[g_rng() % 4] : kContest[g_rng() % 4];
        if (a_s.week) t += " You have until the week is over.";
        auto w = what;
        const auto at = t.find("%w");
        if (at == 0 || (at > 1 && (t[at - 2] == '.' ))) w[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
        t.replace(at, 2, w);
        return t;
    }

    void Begin(const Slot& a_slot, const Task& a_task, const std::string& a_theme, std::string a_post, const std::string& a_why);

    // 2.7.1: what it is worth, and how it is done: as a host tells it, and as it stands under their announcement.
    std::string RewardOf(const Task& a_t, bool a_contest)
    {
        std::string out = a_t.points ? std::format("{} Flare points", a_t.points) : std::string{};
        if (a_t.renown) out += std::format("{}{} renown", out.empty() ? "" : " and ", a_t.renown);
        if (out.empty()) return a_t.type == "double" ? "every Flare point counts double" : a_t.type == "sale" ? "everything in the Flare market costs a third less" : "";
        if (a_contest || a_t.type == "hidden" || a_t.type == "riddle") return out + " for the winner";
        if (a_t.type == "guilds") return out + " for those on the winning side";
        if (a_t.type == "most") return out + " for whoever has the most";
        if (a_t.type == "all" || a_t.type == "all_either") return out + " for everyone who had a hand in it";
        if (a_t.type == "rivals") return out + " for those on the winning side";
        return out + (a_t.type == "race" ? " for the first, half of it for everyone after" : " for everyone who does it");
    }
    std::string HowOf(const Task& a_t, bool a_contest)
    {
        if (a_contest) {
            return a_t.medium == "short" ? "every short put on SkyTube until then takes part" : a_t.medium == "words" || a_t.medium == "caption" ? "to enter, answer the host's post with it, one entry each" :
                                                                                                                                             "to enter, answer the host's post with the picture, one entry each";
        }
        if (a_t.type == "riddle") return "the first right answer written in World wins";
        if (a_t.type == "hidden") return "whoever stands before them first wins";
        if (a_t.type == "double" || a_t.type == "sale") return {};
        if (a_t.type == "all" || a_t.type == "all_either") return "all of Skyrim does it together: whatever anybody does counts, and the sum so far stands on the network's page Quests and challenges";
        if (a_t.type == "either") return "do either option to finish it; progress stands on the network's page Quests and challenges";
        if (a_t.type == "rivals") return "one takes a side by doing what that side does; whichever is further along at the end wins";
        return std::string("it is counted by itself as one does it, and how far one is stands on the network's page Quests and challenges") + (a_t.only == "you" ? "; for most people a good day's work at their own trade counts" : "");
    }
    // 2.8.0: under a host's words, every time: a card with what the network's page says (Brief, the pages' OcGames). What only
    // reads the words, a prompt or a memory, gets it in brackets (Told). A line in brackets for all until 2.7.2, under the first.
    void Mark(std::uint32_t a_post, const std::string& a_key)   // g_mx held
    {
        if (!a_post || a_key.empty() || !Flag("qsNotices")) return;
        Under u{ a_post, a_key, {}, {}, false };
        for (const auto& r : g_runs) if (const auto* t = TaskOf(r); t && KeyOf(r) == a_key) u.name = t->name, u.slot = SlotOf(r);
        for (const auto& c : g_contests) if (const auto* t = TaskOf(c); t && c.key == a_key) u.name = t->name, u.slot = SlotOf(c);
        if (u.name.empty()) return;
        u.first = std::none_of(g_under.begin(), g_under.end(), [&](const Under& x) { return x.key == a_key; });
        std::erase_if(g_under, [&](const Under& x) { return x.post == a_post; });
        g_under.push_back(std::move(u));
        while (g_under.size() > 150) g_under.pop_front();
        Changed();
    }

    void Set(std::vector<Slot> a_slots, const std::string& a_answer)   // game thread: the model has answered ("" not)
    {
        g_busy = false;
        std::vector<std::string> labels;
        for (const auto& s : a_slots) labels.push_back(s.label), labels.push_back(s.label + " WHY");
        const auto lines = Labelled(a_answer, labels);
        for (const auto& s : a_slots) {
            if (s.offered.empty()) continue;
            std::vector<const Task*> offered;
            for (const auto& t : s.offered) offered.push_back(&t);
            Chosen c;
            if (const auto it = lines.find(s.label); it != lines.end()) c = ReadChoice(it->second, offered, s.kind == Kind::Challenge);
            const bool chosen = c.task != nullptr;
            if (!c.task) c.task = offered[g_rng() % std::min<std::size_t>(offered.size(), 3)];   // theirs come first
            auto post = WorldChat::CleanText(c.post);
            if (post.size() < 12) post = PlainPost(s, *c.task);
            logger::info("Contests: {} sets {} '{}'{}{}", s.host.name, s.what, c.task->name, c.theme.empty() ? "" : ", on " + c.theme, chosen ? "" : a_answer.empty() ? " (drawn)" : " (drawn: the answer named none of those offered)");
            const auto why = lines.find(s.label + " WHY");
            Begin(s, *c.task, Util::Utf8Prefix(c.theme, 90), post, chosen && why != lines.end() ? Util::Utf8Prefix(WorldChat::CleanText(Unquote(why->second)), 200) : std::string{});
        }
    }

    // Somebody's meme picture for a caption contest.
    bool PictureFor(Contest& a_c)
    {
        auto all = Pictures::All();
        std::shuffle(all.begin(), all.end(), g_rng);
        for (const auto& [who, pics] : all) {
            for (const auto& p : pics) {
                if (p.id.starts_with("eye") || p.id.starts_with("selfie") || p.description.empty() || p.file.empty()) continue;
                a_c.pic = p.file, a_c.picAbout = p.description, a_c.picWho = who;
                return true;
            }
        }
        return false;
    }

    // Two factions whose members write here, for the War of Banners.
    json TwoBanners()
    {
        std::map<std::string, std::pair<std::string, json>> all;
        for (const auto& r : WorldChat::Roster()) {
            if (r.badgeId.empty() || r.group == "divine") continue;
            all[r.badgeId].first = r.badge;
            if (all[r.badgeId].second.is_null()) all[r.badgeId].second = json::array();
            all[r.badgeId].second.push_back(r.name);
        }
        std::vector<std::string> can;
        for (const auto& [b, m] : all) if (m.second.size() >= 3) can.push_back(b);
        if (can.size() < 2) return nullptr;
        std::shuffle(can.begin(), can.end(), g_rng);
        json out = json::array();
        for (int i = 0; i < 2; ++i) out.push_back({ { "badge", can[static_cast<std::size_t>(i)] }, { "label", all[can[static_cast<std::size_t>(i)]].first }, { "members", all[can[static_cast<std::size_t>(i)]].second } });
        return out;
    }
    // Somebody to look for: at home in a named place, not with you, not where you are.
    json SomebodyHidden()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        std::set<std::string> close;
        for (const auto& n : WorldChat::FollowerNames()) close.insert(Util::Lower(n));
        auto all = WorldChat::Walkers();
        std::shuffle(all.begin(), all.end(), g_rng);
        for (const auto& w : all) {
            auto* npc = w.base ? RE::TESForm::LookupByID<RE::TESNPC>(w.base) : nullptr;
            auto* actor = w.ref ? RE::TESForm::LookupByID<RE::Actor>(w.ref) : npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
            if (!actor || !player || actor->IsDead() || actor->IsDisabled() || actor->IsChild() || actor->Is3DLoaded() || close.contains(Util::Lower(w.name))) continue;
            auto* loc = actor->GetCurrentLocation();
            if (!loc && actor->GetEditorLocation()) loc = actor->GetEditorLocation();
            const auto place = loc && loc->GetName() ? Util::GameText(loc->GetName()) : std::string{};
            if (place.empty()) continue;
            auto* up = loc->parentLoc;
            const auto area = up && up->GetName() ? Util::GameText(up->GetName()) : std::string{};
            auto* race = actor->GetRace();
            return { { "who", w.name }, { "ref", actor->GetFormID() }, { "place", place }, { "area", area == place ? std::string{} : area }, { "race", race && race->GetName() ? Util::GameText(race->GetName()) : std::string{} },
                { "woman", npc && npc->IsFemale() }, { "hints", 0 } };
        }
        return nullptr;
    }

    void Begin(const Slot& a_slot, const Task& a_task, const std::string& a_theme, std::string a_post, const std::string& a_why)   // game thread
    {
        const double now = Now();
        const bool contest = a_slot.kind == Kind::Challenge || (a_slot.kind == Kind::Event && a_task.type == "contest");
        const auto paid = Paid(a_task, a_slot.pay);
        const auto tag = (a_slot.kind == Kind::Quest ? "q:" : a_slot.kind == Kind::Event ? "e:" : "c:") + a_task.id;
        if (contest) {
            Contest c;
            c.id = a_task.id, c.host = a_slot.host.name, c.hostKind = a_slot.host.kind, c.theme = a_theme, c.post = a_post, c.week = a_slot.week, c.event = a_slot.kind == Kind::Event, c.why = a_why;
            // 2.9.8: Rotating weekly peaceful landmark challenge — pick this week's combat-free Skyrim landmark
            if (a_task.landmark) {
                const auto& marks = PeacefulLandmarks();
                if (!marks.empty()) {
                    const int wk = std::max(0, WeekOf(now));
                    c.theme = marks[static_cast<std::size_t>(wk) % marks.size()];
                }
            }
            c.from = now, c.until = a_slot.until, c.pay = a_slot.pay;
            Own(c);
            if (a_task.medium == "caption" && !PictureFor(c)) return;
            int also = 0;   // 2.8.0: several at once share those who write, so that each costs less
            {
                std::scoped_lock lock(g_mx);
                for (const auto& x : g_contests) also += !x.judging && x.week == c.week;
            }
            const int n = std::max(3, static_cast<int>(std::lround(Num("chEntries", 6, 3, 12) * (also == 0 ? 1.0 : also == 1 ? 0.75 : 0.6)))) + (c.week ? 2 : 0);
            c.due = EntryTimes(now, c.until, a_task.medium == "short" ? 0 : n, g_rng);
            std::scoped_lock lock(g_mx);
            c.key = std::format("{}{}", a_task.id, ++g_serial);
            Later(c.host, a_post, "contest:" + c.key, 0, c.pic);
            g_contests.push_back(std::move(c));
            g_lately.push_back(tag), g_themes.push_back(a_theme.empty() ? a_task.name : a_theme);
            while (g_themes.size() > 12) g_themes.pop_front();
            Changed();
        } else {
            Run r;
            r.id = a_task.id, r.host = a_slot.host.name, r.hostKind = a_slot.host.kind, r.post = a_post, r.week = a_slot.week, r.event = a_slot.kind == Kind::Event, r.from = now, r.until = a_slot.until, r.why = a_why, r.pay = a_slot.pay;
            Own(r);
            if (!a_task.stat.empty()) r.base = Snapshot(a_task);
            if (a_task.type == "rivals") {   // 2.8.0: another god wants the opposite
                r.more["host2"] = a_slot.rival;
                if (Util::JStr(r.more, "host2").empty()) return;
            }
            if (a_task.type == "guilds") {
                const auto two = TwoBanners();
                if (!two.is_array()) return;
                r.more["sides"] = two;
                Task likes = a_task;
                likes.stat = "likes_got", likes.only.clear();
                r.base = Snapshot(likes);
                a_post = std::format("The {} against the {}: whoever's people collect more likes wins. ", two[0].value("label", ""), two[1].value("label", "")) + a_post;
            } else if (a_task.type == "hidden") {
                const auto whom = SomebodyHidden();
                if (!whom.is_object()) return;
                r.more = whom;
                a_post = std::format("{} has gone into hiding, and I helped. Whoever stands before them first is richly rewarded. A hint, since I am kind: look in {}.", Util::JStr(whom, "who"), Util::JStr(whom, "area").empty() ? Util::JStr(whom, "place") : Util::JStr(whom, "area"));
            } else if (a_task.type == "riddle") {
                std::scoped_lock lock(g_mx);
                if (g_book.riddles.empty()) return;
                const auto& q = g_book.riddles[g_rng() % g_book.riddles.size()];
                r.more = { { "q", q.q }, { "a", q.a } };
                a_post += " \"" + q.q + "\"";
            } else if (a_task.type == "double") {
                Shop::Special(2, 0, now + a_task.hours / 24);
            } else if (a_task.type == "sale") {
                Shop::Special(1, 33, now + a_task.hours / 24);
            }
            std::scoped_lock lock(g_mx);
            r.post = a_post;
            Later(r.host, a_post, "quest:" + KeyOf(r));
            g_runs.push_back(std::move(r));
            g_lately.push_back(tag);
            Changed();
        }
        {
            std::scoped_lock lock(g_mx);
            if (a_slot.kind == Kind::Event) g_lastEvent = now, g_nextEvent = -1;
            while (g_lately.size() > 260) g_lately.erase(g_lately.begin());
        }
    }

    bool Model() { return PublicSendCustomPromptToLLM && SkyNet::Available() && PublicGetVersion && PublicGetVersion() >= 8; }
    void Ask(const char* a_prompt, const std::string& a_row, json a_ctx, std::function<void(std::string)> a_done)   // game thread; a_done too ("" failed)
    {
        g_busy = true, g_busySince = Clock::now();
        const auto fail = [a_done]() { Util::RunOnGameThread([a_done]() { Util::Safely("A host's turn without an answer", [&] { a_done({}); }); }); };
        if (!Model()) return fail();
        a_ctx["player_name"] = Util::PlayerName();
        const bool queued = PublicSendCustomPromptToLLM(a_prompt, a_row.c_str(), Util::Dump(a_ctx).c_str(), [a_done, prompt = std::string(a_prompt), row = a_row](const char* a_response, int a_success) {
            const std::string text = a_response ? a_response : "";
            if (!a_success) {
                logger::warn("Contests: {} on the '{}' row failed: {}", prompt, row, text.substr(0, 300));
                SnLink::RowFailed(text);
            } else {
                logger::debug("Contests: {} answered: {}", prompt, text.substr(0, 900));
            }
            Util::RunOnGameThread([a_done, t = a_success ? text : std::string{}]() { Util::Safely("A host's answer", [&] { a_done(t); }); });
        });
        if (!queued) {
            logger::warn("Contests: SkyrimNet did not take {}", a_prompt);
            fail();
        }
    }

    // What is due now: hosts drawn, choices offered, the model asked once for all of it.
    void Deal(double a_now)   // game thread
    {
        if (g_busy) return;
        const auto hosts = Patrons();
        if (hosts.empty()) return;
        const bool ask = Model();
        bool quests = Flag("qsOn") && Ledger::On(), contests = Flag("chOn") && ask, events = Flag("evOn") && Ledger::On();
        std::vector<Slot> slots;
        {
            std::scoped_lock lock(g_mx);
            if (g_book.quests.empty()) return;
            const bool day = DayDue(a_now, g_day), week = WeekOf(a_now) != g_week && WeekEnd(a_now) - a_now > 2.0 && a_now - std::floor(a_now) >= kMorning, moods = Flag("qsMoods");
            if (events && g_nextEvent < 0) g_nextEvent = NextEvent(g_lastEvent, a_now, Num("evMin", 3, 1, 60), std::max(Num("evMin", 3, 1, 60), Num("evMax", 10, 1, 60)), g_rng);
            const bool special = events && a_now >= g_nextEvent && std::none_of(g_runs.begin(), g_runs.end(), [](const Run& r) { return r.event && !r.over; });
            auto drawn = g_hosts;
            const auto unbusy = [&](const std::string& a_but = {}) {   // one challenge each at a time, dragons and gods: those with one, running or still to come, are left out
                auto out = hosts;
                std::erase_if(out, [&](const Patron& p) {
                    if (p.name == a_but) return false;
                    return std::any_of(g_contests.begin(), g_contests.end(), [&](const auto& c) { return c.host == p.name; }) ||
                           std::any_of(g_plan.begin(), g_plan.end(), [&](const Due& d) { return d.kind == Kind::Challenge && d.host.name == p.name; }) ||
                           std::any_of(slots.begin(), slots.end(), [&](const Slot& s) { return s.kind == Kind::Challenge && s.host.name == p.name; });
                });
                return out;
            };
            // 2.8.0: one to three of each, a day and a week: how many is up to the gods, and they come over the day
            const auto ahead = [&](Kind a_kind, bool a_week, const char* a_min, const char* a_max) {
                const int lo = Num(a_min, 1, 0, 5), hi = std::max(lo, Num(a_max, 3, 0, 5));
                auto some = Plan(a_kind, a_week, a_now, a_week ? WeekEnd(a_now) : DayEnd(a_now), moods ? lo : hi, hi, moods, a_kind == Kind::Challenge ? unbusy() : hosts, drawn, g_moods, g_shirk, g_rng);
                logger::info("Contests: {} {} of the {} ({} to {})", some.size(), a_kind == Kind::Quest ? "quest(s)" : "challenge(s)", a_week ? "week" : "day", lo, hi);
                g_plan.insert(g_plan.end(), some.begin(), some.end());
            };
            if (day) {
                std::erase_if(g_plan, [](const Due& d) { return !d.week; });
                std::erase_if(g_shirk, [](const Shirk& x) { return !x.week; });
                for (auto it = g_moods.begin(); it != g_moods.end();) it = (it->second = Fade(it->second)) == 0 ? g_moods.erase(it) : std::next(it);
                if (quests) ahead(Kind::Quest, false, "qsDayMin", "qsDayMax");
                if (contests) ahead(Kind::Challenge, false, "chDayMin", "chDayMax");
                g_day = static_cast<int>(std::floor(a_now));
            }
            if (week) {
                std::erase_if(g_plan, [](const Due& d) { return d.week; });
                std::erase_if(g_shirk, [](const Shirk& x) { return x.week; });
                if (quests) ahead(Kind::Quest, true, "qsWeekMin", "qsWeekMax");
                if (contests) ahead(Kind::Challenge, true, "chWeekMin", "chWeekMax");
                g_week = WeekOf(a_now);
            }
            if ((day || week) && !g_shirk.empty() && g_rng() % 2) {   // whoever could not be bothered: the Network notices
                const auto& x = g_shirk[g_rng() % g_shirk.size()];
                static const std::array<const char*, 4> k{ "It was {}'s turn to set something. {} could not be bothered.", "Nothing from {} this time. Asked why, {} yawned.", "{} was to give Skyrim something to do. {} said \"tomorrow\".", "{} has been asked twice. {} is looking the other way." };
                std::string text = k[g_rng() % k.size()];
                for (std::size_t at; (at = text.find("{}")) != std::string::npos;) text.replace(at, 2, x.host);
                Tell({}, text);
            }
            if (day || week) {
                g_hosts = drawn;
                while (g_hosts.size() > 24) g_hosts.erase(g_hosts.begin());
                Changed();
            }
            std::set<std::string> on;   // what runs already, or is offered with these
            for (const auto& r : g_runs) if (!r.over) on.insert("q:" + r.id);
            for (const auto& c : g_contests) on.insert("c:" + c.id);
            const auto slot = [&](const char* a_label, const char* a_what, Kind a_kind, bool a_week, double a_until, const Due& a_due) {
                int same = 1;
                for (const auto& s : slots) same += s.what == a_what;
                Slot s{ same > 1 ? std::format("{} {}", a_label, same) : a_label, a_what, a_due.host, a_kind, a_week, a_until, {}, a_due.zeal, a_due.pay, 0 };
                if (const auto m = g_moods.find(s.host.name); m != g_moods.end()) s.mood = m->second;
                std::vector<std::string> lately;
                const char* mark = a_kind == Kind::Quest ? "q:" : a_kind == Kind::Event ? "e:" : "c:";
                const std::size_t all = static_cast<std::size_t>(std::count_if(g_book.Of(a_kind).begin(), g_book.Of(a_kind).end(), [&](const Task& t) { return t.week == a_week; }));
                const std::size_t most = a_kind == Kind::Event ? 5 : all * 3 / 5;   // three fifths of them come before one comes again
                for (auto it = g_lately.rbegin(); it != g_lately.rend() && lately.size() < most; ++it) {
                    if (it->starts_with(mark) && (a_kind == Kind::Event || [&] { const auto* t = g_book.Find(a_kind, it->substr(2)); return t && t->week == a_week; }())) lately.push_back(it->substr(2));
                }
                for (int i = 0; i < 6 && s.offered.empty(); ++i) {
                    if (s.host.name.empty() || i) s.host = PickHost(a_kind == Kind::Challenge ? unbusy() : hosts, drawn, g_rng);
                    if (s.host.name.empty()) break;
                    for (const auto* t : Choices(g_book.Of(a_kind), s.host, lately, [&](const Task& x) { return x.week == a_week && Can(x) && !on.contains(mark + x.id) && (a_kind != Kind::Event || x.type != "contest" || contests); }, 6, g_rng)) s.offered.push_back(*t);
                }
                if (s.offered.empty()) return;
                for (const auto& t : s.offered) on.insert(mark + t.id);   // two of the same batch never choose the same
                if (a_due.host.name.empty()) drawn.push_back(s.host.name), g_hosts = drawn;
                slots.push_back(std::move(s));
            };
            for (auto it = g_plan.begin(); it != g_plan.end();) {
                if (it->at > a_now) {
                    ++it;
                    continue;
                }
                const auto d = *it;
                it = g_plan.erase(it);
                Changed();
                if (d.kind == Kind::Quest ? !quests : !contests) continue;
                const double until = d.week ? WeekEnd(a_now) : g_day + 1 + kNight;
                if (until - a_now < 0.1) continue;   // slept through
                slot(d.week ? d.kind == Kind::Quest ? "WEEKLY QUEST" : "WEEKLY CHALLENGE" : d.kind == Kind::Quest ? "QUEST" : "CHALLENGE",
                    d.week ? d.kind == Kind::Quest ? "a quest of the week" : "a challenge of the week" : d.kind == Kind::Quest ? "a quest of the day" : "a challenge of the day", d.kind, d.week, until, d);
            }
            if (special) {
                slot("EVENT", "a special event", Kind::Event, false, 0, {});
                g_lastEvent = a_now, g_nextEvent = -1;
                Changed();
            }
        }
        for (auto& s : slots) {
            if (s.kind == Kind::Event) {   // each lasts as long as it lasts: one is settled on here
                s.offered = { s.offered[g_rng() % std::min<std::size_t>(3, s.offered.size())] };
                s.until = a_now + s.offered[0].hours / 24;
            }
        }
        if (slots.empty()) return;
        for (auto& s : slots) {   // 2.8.0: against whom
            auto others = hosts;
            std::erase_if(others, [&](const Patron& p) { return p.name == s.host.name || p.kind == "dragon"; });
            if (!others.empty()) s.rival = others[g_rng() % others.size()].name;
            else std::erase_if(s.offered, [](const Task& t) { return t.type == "rivals"; });
        }
        json js = json::array(), themes = json::array();
        for (const auto& s : slots) {
            json options = json::array();
            for (const auto& t : s.offered) options.push_back({ { "id", t.id }, { "name", t.name }, { "what", Named(What(t), s.host.name + " (the host)", s.rival) } });
            js.push_back({ { "label", s.label }, { "host", s.host.name }, { "kind", s.host.kind }, { "what", s.what }, { "until", When(s.until, a_now) }, { "themed", s.kind == Kind::Challenge }, { "options", options },
                { "mood", s.zeal == Zeal::Lazy ? (s.mood < -0.15 ? "sulking: hardly anyone did what they asked last time, and they let it show; they keep it as short as they can" : "lazy today: they can hardly be bothered, it shows, and they keep it as short as they can") :
                          s.zeal == Zeal::Keen ? (s.mood > 0.1 ? "in high spirits: many did what they asked last time, and they want more of it" : "eager: they have been looking forward to this") : "" } });
        }
        {
            std::scoped_lock lock(g_mx);
            for (const auto& t : g_themes) themes.push_back(t);
        }
        if (!ask || !Flag("qsModel")) return Set(std::move(slots), {});
        logger::info("Contests: {} thing(s) to set; the hosts are asked", slots.size());
        Ask("oculory_host", SnLink::Row(), { { "slots", js }, { "themes", themes }, { "happened", WorldChat::Happenings(6) }, { "nsfw", Flag("wcNsfw", false) } }, [slots](std::string a_text) { Set(slots, a_text); });
    }

    // ---- quests and events running ------------------------------------------------------------------------------------------
    void Reward(const std::string& a_key, int a_points, int a_renown, const std::string& a_why) { Ledger::Reward(a_key.empty() ? std::string{} : Ledger::NameOf(a_key), a_renown, a_points, a_why); }

    void Finished(const std::string& a_id, bool a_event, const std::string& a_who, int a_place)   // game thread, no lock
    {
        Task t;
        std::string host, kind;
        bool week = false;
        const auto name = a_who.empty() ? std::string{} : Ledger::NameOf(a_who);
        {
            std::scoped_lock lock(g_mx);
            const auto r = std::find_if(g_runs.begin(), g_runs.end(), [&](const Run& x) { return x.id == a_id && x.event == a_event; });
            if (r == g_runs.end() || !TaskOf(*r)) return;
            t = *TaskOf(*r), host = r->host, kind = r->hostKind, week = r->week;
            if (a_place == 0) Tell(Shown(name), std::format("{} is the first to finish {} by {}: {}.", Shown(name), t.name, host, What(t)));
            Favour(host, kind, name, a_event ? 2 : week ? 2 : 1);
            if (a_place == 0) Remind(name, std::format("was the first in Skyrim to finish {}'s {} ({})", host, a_event ? "special event" : week ? "quest of the week" : "quest of the day", t.name));
            Changed();
        }
        const int share = a_event && a_place > 0 ? t.points / 2 : t.points;
        Reward(a_who, share, t.renown, std::format("{} ({})", t.name, host));
        Ledger::Count(name, a_event ? "events" : week ? "w_quests" : "d_quests");
        if (a_event && a_place == 0) {
            const auto got = Shop::Unlock(name, "event:" + a_id);
            if (a_who.empty() && !got.empty()) Chat::System("Yours alone, from " + t.name + ": " + got + ".");
        }
        Activity::Note(name.empty() ? Util::PlayerName() : name, std::format("finished {} by {}{}", t.name, host, a_place == 0 ? ", the first of all" : ""));
        if (a_who.empty()) {
            const auto text = std::format("{} done{}: {} Flare points and {} renown from {}.", t.name, a_place == 0 ? ", the first in Skyrim" : "", share, t.renown, host);
            Chat::System(text);
            Notices::Add("achievement", Util::PlayerName(), text);
        }
    }

    // 2.8.0 / 2.9.8: what all do together (all / all_either), and what two sides do against each other: the sums, and the end of it. Game thread.
    void Together_(double a_now)
    {
        std::vector<std::pair<Run, Task>> some;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_runs) if (const auto* t = TaskOf(r); t && !r.over && (t->type == "all" || t->type == "all_either" || t->type == "rivals")) some.emplace_back(r, *t);
        }
        for (const auto& [r, t] : some) {
            const auto got = Sides(t, r, Snapshot(t));
            std::array<long, 2> sum{};
            for (std::size_t i = 0; i < 2; ++i) for (const auto& [who, n] : got[i]) sum[i] += n;
            const bool allEither = t.type == "all_either";
            const bool all = (t.type == "all" || allEither);
            const bool reached = allEither ? ((t.n > 0 && sum[0] >= t.n) || (t.n2 > 0 && sum[1] >= t.n2)) : (all && sum[0] >= t.n);
            const bool end = !all && a_now >= r.until;
            const auto had = r.more.value("sum", json::array());
            if (!reached && !end && had.size() == 2 && had[0] == sum[0] && had[1] == sum[1]) continue;
            // how far each is along: the sides do different things
            const std::size_t won = !all && static_cast<double>(sum[1]) / std::max(1L, t.n2) > static_cast<double>(sum[0]) / std::max(1L, t.n) ? 1 : 0;
            const auto host2 = Util::JStr(r.more, "host2");
            // For all_either, merge contributors from BOTH stat1 and stat2 so everyone who helped gets rewarded
            std::map<std::string, long> winners;
            if (allEither) {
                for (const auto& [who, n] : got[0]) winners[who] += n;
                for (const auto& [who, n] : got[1]) winners[who] += n;
            } else {
                winners = got[won];
            }
            {
                std::scoped_lock lock(g_mx);
                for (auto& x : g_runs) {
                    if (KeyOf(x) != KeyOf(r)) continue;
                    x.more["sum"] = sum, x.over = x.over || reached || end;
                    if (x.over) {
                        for (const auto& [who, n] : winners) x.done.push_back(who);
                        if (!all) x.more["won"] = won;
                    }
                }
                Changed();
                if (reached) {
                    Tell({}, std::format("Skyrim has done it: {} for {} ({}). {} had a hand in it.", What(t), r.host, t.name, winners.size()));
                    static const std::array<const char*, 3> k{ "You did it. All of you, together. I had a speech ready for the other case.", "Look at that. Mortals, agreeing on something. It is done.", "Done, and I did not have to raise my voice. Remember how this felt." };
                    Later(r.host, k[g_rng() % 3], "about:" + KeyOf(r));
                } else if (end && sum[0] + sum[1] > 0) {
                    const auto& w = won ? host2 : r.host;
                    const auto& l = won ? r.host : host2;
                    Tell({}, std::format("{} is over: {} has won against {}, {} to {}.", t.name, w, l, sum[won], sum[1 - won]));
                    Later(w, std::format("I never doubted you. {} may want a moment alone.", l), "about:" + KeyOf(r));
                }
                if (reached || end) g_moods[r.host] = After(g_moods[r.host], winners.size(), false);
            }
            if (!reached && !end) continue;
            for (const auto& [who, n] : winners) {
                const auto name = who.empty() ? std::string{} : Ledger::NameOf(who);
                Reward(who, t.points, t.renown, std::format("{} ({})", t.name, won ? host2 : r.host));
                Ledger::Count(name, r.week ? "w_quests" : "d_quests");
                if (who.empty()) Chat::System(all ? std::format("{}: done, all of you together, and {} of it was you.", t.name, n) : std::format("{}: your side has won, {} to {}.", t.name, sum[won], sum[1 - won]));
                std::scoped_lock lock(g_mx);
                Favour(won ? host2 : r.host, r.hostKind, name, 1);
            }
        }
    }

    void Follow(double a_now)   // game thread, every few seconds: who has done what
    {
        struct Look { std::string id; bool event; Task task; Run run; };
        std::vector<Look> looks;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_runs) {
                const auto* t = TaskOf(r);
                if (t && !r.over && !t->stat.empty() && (t->type.empty() || t->type == "race" || t->type == "two" || t->type == "either")) looks.push_back({ r.id, r.event, *t, r });
            }
        }
        // 2.6.4: how far you are, on an open page as it grows
        static std::map<std::string, long> s_have;
        for (const auto& l : looks) {
            const long have = Ledger::Fresh({}, l.task.stat) + (l.task.stat2.empty() ? 0 : Ledger::Fresh({}, l.task.stat2) * 1000003);
            if (auto [it, fresh] = s_have.try_emplace(l.task.stat + l.task.stat2, have); !fresh && std::exchange(it->second, have) != have) {
                std::scoped_lock lock(g_mx);
                Changed();
            }
        }
        for (const auto& l : looks) {
            auto got = Doing(l.task, l.run, Snapshot(l.task), false);
            std::erase_if(got, [&](const auto& g) { return std::find(l.run.done.begin(), l.run.done.end(), g.first) != l.run.done.end(); });
            std::shuffle(got.begin(), got.end(), g_rng);
            for (const auto& [who, n] : got) {
                int place = -1;
                {
                    std::scoped_lock lock(g_mx);
                    for (auto& r : g_runs) {
                        if (r.id != l.id || r.event != l.event || std::find(r.done.begin(), r.done.end(), who) != r.done.end()) continue;
                        place = static_cast<int>(r.done.size());
                        r.done.push_back(who);
                    }
                }
                if (place >= 0) Finished(l.id, l.event, who, place);
            }
        }
        Together_(a_now);
        // what is over
        std::vector<std::pair<Run, Task>> over;
        {
            std::scoped_lock lock(g_mx);
            for (auto& r : g_runs) {
                if (r.over || a_now < r.until) continue;
                r.over = true;
                if (!r.event) g_moods[r.host] = After(g_moods[r.host], r.done.size(), false);   // 2.8.0: how it went is not lost on them
                if (const auto* t = TaskOf(r)) over.emplace_back(r, *t);
                Changed();
            }
            std::erase_if(g_runs, [&](const Run& r) { return r.over && (a_now - r.until > 3 || r.until - a_now > 40 || !TaskOf(r)); });
        }
        for (const auto& [r, t] : over) {
            if (t.type == "most") {
                auto all = Doing(t, r, Snapshot(t), true);
                std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
                if (all.empty()) continue;
                const auto who = all.front().first;
                {
                    std::scoped_lock lock(g_mx);
                    for (auto& x : g_runs) if (x.id == r.id && x.event) x.done = { who };
                }
                Finished(r.id, true, who, 0);
            } else if (t.type == "guilds") {
                Task likes = t;
                likes.stat = "likes_got", likes.only.clear();
                std::map<std::string, long> got;
                for (const auto& [who, n] : Doing(likes, r, Snapshot(likes), true)) got[who] = n;
                std::array<long, 2> sum{};
                const auto& sides = r.more["sides"];
                for (std::size_t i = 0; i < 2; ++i) for (const auto& m : sides[i]["members"]) sum[i] += got[Key(m.get<std::string>())];
                for (const auto& b : Flare::PlayerBadges()) for (std::size_t i = 0; i < 2; ++i) if (sides[i].value("badge", "") == b) sum[i] += got[""];
                const std::size_t won = sum[1] > sum[0];
                const auto label = sides[won].value("label", std::string{}), other = sides[1 - won].value("label", std::string{});
                for (const auto& m : sides[won]["members"]) Reward(Key(m.get<std::string>()), t.points / 2, 2, t.name), Shop::Unlock(m.get<std::string>(), "event:" + r.id);
                const auto mine = Flare::PlayerBadges();
                if (std::find(mine.begin(), mine.end(), sides[won].value("badge", std::string{})) != mine.end()) {
                    Reward({}, t.points, t.renown, t.name);
                    const auto item = Shop::Unlock({}, "event:" + r.id);
                    Chat::System(std::format("{}: the {} have won, {} likes to {}, and you are one of them.{}", t.name, label, sum[won], sum[1 - won], item.empty() ? "" : " Yours: " + item + "."));
                }
                std::scoped_lock lock(g_mx);
                for (auto& x : g_runs) if (x.id == r.id && x.event) x.more["won"] = won, x.more["sum"] = sum;
                Tell({}, std::format("{} is over: the {} beat the {}, {} likes to {}.", t.name, label, other, sum[won], sum[1 - won]));
                Later(r.host, std::format("So. The {} it is, {} to {}. The {} may go home and think about it.", label, sum[won], sum[1 - won], other));
            } else if ((t.type == "hidden" || t.type == "riddle") && r.done.empty()) {
                std::scoped_lock lock(g_mx);
                Later(r.host, t.type == "hidden" ? std::format("Nobody. Not one of you. {} may come out again. I had hoped for more.", Util::JStr(r.more, "who")) : std::format("Nobody? It was \"{}\". I despair.", r.more["a"].empty() ? std::string{} : r.more["a"][0].get<std::string>()));
            }
        }
    }

    void Seek(double a_now)   // hide and seek: hints, and whoever stands before them. Game thread
    {
        Run r;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_runs.begin(), g_runs.end(), [](const Run& x) { return x.event && !x.over && x.more.contains("ref") && x.done.empty(); });
            if (it == g_runs.end()) return;
            r = *it;
        }
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(r.more.value("ref", 0u));
        auto* player = RE::PlayerCharacter::GetSingleton();
        std::string who = "?";
        if (actor && player && actor->Is3DLoaded() && !actor->IsDead() && actor->GetPosition().GetDistance(player->GetPosition()) < 260.0f) who = {};
        else if ((a_now - r.from) / std::max(0.01, r.until - r.from) > 0.45 && std::uniform_real_distribution<double>(0, 1)(g_rng) < 0.0009) {   // somebody else gets there first, some time in the second half
            const auto all = WorldChat::Walkers();
            for (int i = 0; i < 20 && !all.empty(); ++i) {
                const auto& w = all[g_rng() % all.size()];
                if (Util::Lower(w.name) != Util::Lower(Util::JStr(r.more, "who"))) { who = Util::Lower(w.name); break; }
            }
        }
        if (who != "?") {
            {
                std::scoped_lock lock(g_mx);
                for (auto& x : g_runs) if (x.event && x.id == r.id) x.done = { who }, x.over = true;
                Later(r.host, std::format("{} has been found, by {}. Well looked. The rest of you: the door was open the whole time.", Util::JStr(r.more, "who"), who.empty() ? Util::PlayerName() : Ledger::NameOf(who)), "about:" + KeyOf(r));
            }
            Finished(r.id, true, who, 0);
            return;
        }
        const int hints = r.more.value("hints", 0);
        const double u = (a_now - r.from) / std::max(0.01, r.until - r.from);
        if ((hints == 0 && u > 0.25) || (hints == 1 && u > 0.55)) {
            const auto race = Util::JStr(r.more, "race");
            const auto text = hints == 0 ? std::format("Still nobody? You are looking for {}{}. Not far from {}.", race.empty() ? "somebody" : (std::string("AEIOU").find(race[0]) != std::string::npos ? "an " : "a ") + race, r.more.value("woman", false) ? " woman" : "", Util::JStr(r.more, "place"))
                                         : std::format("This is getting embarrassing. {} is in {}. Go and look.", Util::JStr(r.more, "who"), Util::JStr(r.more, "place"));
            std::scoped_lock lock(g_mx);
            for (auto& x : g_runs) if (x.event && x.id == r.id) x.more["hints"] = hints + 1;
            Later(r.host, text, "about:" + KeyOf(r));
        }
    }

    // ---- contests running -----------------------------------------------------------------------------------------------------
    void Close(const Contest& a_c, const Task& a_t, const std::vector<std::size_t>& a_top, int a_winner, const Verdict& a_v);

    // The pictures of the best three side by side, for the vision row: from left to right as they are numbered.
    std::string Sheet(const std::vector<std::string>& a_files)
    {
        constexpr int kH = 480, kGap = 24;
        std::vector<std::tuple<std::vector<std::uint8_t>, int, int>> got;
        int width = 0;
        for (const auto& f : a_files) {
            std::ifstream in(Pictures::FolderFs() / std::filesystem::path(f), std::ios::binary);
            const std::vector<std::uint8_t> bytes{ std::istreambuf_iterator<char>(in), {} };
            int w = 0, h = 0, n = 0;
            auto* px = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &n, 4);
            if (!px || w < 8 || h < 8) {
                if (px) stbi_image_free(px);
                return {};
            }
            const int ow = std::clamp(w * kH / h, 120, 900);
            std::vector<std::uint8_t> shrunk(static_cast<std::size_t>(ow) * kH * 4);
            for (int y = 0; y < kH; ++y) {   // a box around each point: enough for a look
                const int y0 = y * h / kH, y1 = std::max(y0 + 1, (y + 1) * h / kH);
                for (int x = 0; x < ow; ++x) {
                    const int x0 = x * w / ow, x1 = std::max(x0 + 1, (x + 1) * w / ow);
                    std::array<unsigned, 3> s{};
                    unsigned k = 0;
                    for (int v = y0; v < y1; v += std::max(1, (y1 - y0) / 3)) {
                        for (int u = x0; u < x1; u += std::max(1, (x1 - x0) / 3), ++k) {
                            const auto* p = px + (static_cast<std::size_t>(v) * w + u) * 4;
                            s[0] += p[0], s[1] += p[1], s[2] += p[2];
                        }
                    }
                    auto* o = shrunk.data() + (static_cast<std::size_t>(y) * ow + x) * 4;
                    for (std::size_t c = 0; c < 3; ++c) o[c] = static_cast<std::uint8_t>(s[c] / std::max(1u, k));
                    o[3] = 255;
                }
            }
            stbi_image_free(px);
            width += ow + (got.empty() ? 0 : kGap);
            got.emplace_back(std::move(shrunk), ow, kH);
        }
        if (got.empty()) return {};
        std::vector<std::uint8_t> all(static_cast<std::size_t>(width) * kH * 4, 255);
        int at = 0;
        for (const auto& [px, w, h] : got) {
            for (int y = 0; y < h; ++y) std::memcpy(all.data() + (static_cast<std::size_t>(y) * width + at) * 4, px.data() + static_cast<std::size_t>(y) * w * 4, static_cast<std::size_t>(w) * 4);
            at += w + kGap;
        }
        const auto jpg = Pictures::Jpeg(all.data(), width, kH, 86);
        return jpg.empty() ? std::string{} : "data:image/jpeg;base64," + Screen::Base64Of(jpg);
    }

    void Judge(Contest a_c, Task a_t)   // game thread: its time is up and there are enough
    {
        auto top = Ranked(a_c.entries);
        if (top.size() > 3) top.resize(3);
        if (a_c.event || !Model()) {   // the crowd alone decides
            const auto& w = a_c.entries[top[0]];
            Verdict v{ 1, a_c.event ? std::format("The crowd decided: {} likes, {} dislikes, hyped {} times.", w.likes, w.dislikes, w.hype) : "The best liked of them.", {}, {} };
            return Close(a_c, a_t, top, 1, v);
        }
        json es = json::array();
        std::vector<std::string> files;
        bool all = true;
        for (std::size_t i = 0; i < top.size(); ++i) {
            const auto& e = a_c.entries[top[i]];
            es.push_back({ { "n", static_cast<int>(i) + 1 }, { "who", Shown(e.who) }, { "text", e.text }, { "caption", e.cap }, { "shows", e.about }, { "likes", e.likes }, { "dislikes", e.dislikes }, { "hype", e.hype } });
            all = all && !e.pic.empty();
            files.push_back(e.pic);
        }
        json ctx = { { "host", a_c.host }, { "kind", a_c.hostKind }, { "name", a_t.name }, { "what", a_t.what }, { "theme", a_c.theme }, { "judge", a_t.judge }, { "week", a_c.week }, { "medium", a_t.medium }, { "entries", es },
            { "count", static_cast<int>(a_c.entries.size()) }, { "picture", a_c.picAbout }, { "nsfw", Flag("wcNsfw", false) } };
        const auto done = [a_c, a_t, top, ctx](std::string a_text, bool a_saw) {
            auto v = ReadVerdict(a_text, static_cast<int>(top.size()));
            if (!v.winner && a_saw) {   // the vision row gave nothing to use: by the descriptions, on World chat's row
                auto words = ctx;
                words["imageDataUrl"] = "";
                return Ask("oculory_verdict", SnLink::Row(), words, [a_c, a_t, top](std::string t) {
                    g_busy = false;
                    auto w = ReadVerdict(t, static_cast<int>(top.size()));
                    if (!w.winner) w.winner = 1, w.why = "The best liked of them.";
                    Close(a_c, a_t, top, w.winner, w);
                });
            }
            g_busy = false;
            if (!v.winner) v.winner = 1, v.why = "The best liked of them.";
            Close(a_c, a_t, top, v.winner, v);
        };
        g_busy = true, g_busySince = Clock::now();
        if (!all || !Flag("chVision")) {
            ctx["imageDataUrl"] = "";
            return Ask("oculory_verdict", SnLink::Row(), ctx, [done](std::string t) { done(t, false); });
        }
        Util::Spawn("Contests: a sheet of pictures", [files, ctx, done]() mutable {   // read and drawn off the game thread
            auto image = Sheet(files);
            Util::RunOnGameThread([image = std::move(image), ctx, done]() mutable {
                Util::Safely("A verdict", [&] {
                    const bool saw = !image.empty();
                    ctx["imageDataUrl"] = image;
                    const auto v = Config::Get("wcVisionRow");
                    auto row = v.is_string() ? Util::Trim(v.get<std::string>()) : std::string{};
                    Ask("oculory_verdict", saw ? row.empty() ? std::string("vision") : row : SnLink::Row(), ctx, [done, saw](std::string t) { done(t, saw); });
                });
            });
        });
    }

    void Close(const Contest& a_c, const Task& a_t, const std::vector<std::size_t>& a_top, int a_winner, const Verdict& a_v)   // game thread
    {
        {   // only once, and not after another save was loaded meanwhile
            std::scoped_lock lock(g_mx);
            const auto n = std::erase_if(g_contests, [&](const Contest& c) { return c.key == a_c.key; });
            if (n) g_moods[a_c.host] = After(g_moods[a_c.host], a_c.entries.size(), true);   // 2.8.0
            Changed();
            if (!n) return;
        }
        const auto at = static_cast<std::size_t>(std::clamp(a_winner, 1, static_cast<int>(a_top.size())) - 1);
        const auto& w = a_c.entries[a_top[at]];
        const auto name = Shown(w.who);
        const bool robbed = at != 0 && a_c.entries[a_top[0]].Score() > w.Score();
        json entry = { { "medium", a_t.medium }, { "name", a_t.name }, { "theme", a_c.theme }, { "week", a_c.week }, { "event", a_c.event }, { "host", a_c.host }, { "kind", a_c.hostKind }, { "at", Now() }, { "why", Util::Utf8Prefix(a_v.why, 600) },
            { "post", w.post }, { "count", a_c.entries.size() }, { "robbed", robbed ? Shown(a_c.entries[a_top[0]].who) : std::string{} }, { "about", a_c.picAbout } };
        const auto of = [&](const Entry& e, const std::string& a_said) {
            return json{ { "who", e.who.empty() ? Util::PlayerName() : e.who }, { "you", e.who.empty() }, { "text", e.text }, { "cap", e.cap }, { "pic", a_t.medium == "caption" ? a_c.pic : e.pic }, { "shows", a_t.medium == "caption" ? a_c.picAbout : e.about }, { "id", e.id }, { "likes", e.likes }, { "dislikes", e.dislikes }, { "hype", e.hype }, { "said", Util::Utf8Prefix(a_said, 400) } };
        };
        entry["winner"] = of(w, at < a_v.on.size() ? a_v.on[at] : std::string{});
        entry["others"] = json::array();
        for (std::size_t i = 0; i < a_top.size(); ++i) if (i != at) entry["others"].push_back(of(a_c.entries[a_top[i]], i < a_v.on.size() ? a_v.on[i] : std::string{}));
        const int code = Hall::Add(entry);

        auto post = WorldChat::CleanText(a_v.post);
        if (post.size() < 12 || (Util::Lower(post).find(Util::Lower(name)) == std::string::npos && Util::Lower(post).find(Util::Lower(name.substr(0, name.find(' ')))) == std::string::npos)) {
            post = std::format("{} wins {}. {}", name, a_t.name, a_v.why.empty() || a_c.event ? "The rest of you know what you did." : a_v.why);
        }
        const auto week = a_c.event ? "special event" : a_c.week ? "challenge of the week" : "challenge of the day";
        logger::info("Contests: {} wins {} by {} (H{}, {} entries{})", name, a_t.name, a_c.host, code, a_c.entries.size(), robbed ? "; the crowd had chosen otherwise" : "");
        {
            std::scoped_lock lock(g_mx);
            Later(a_c.host, std::format("{} H{}", post, code), "verdict:" + a_c.key, 0, a_t.medium == "caption" ? a_c.pic : w.pic);
            const auto wanted = robbed ? Shown(a_c.entries[a_top[0]].who) : std::string{};
            Tell(name, std::format("{} has won {}, {}'s {}, against {} others: H{}.{}", name, a_t.name, a_c.host, week, a_c.entries.size() - 1, code, robbed ? std::format(" It was {}'s pick; the crowd had liked {}'s entry best.", a_c.host, wanted) : ""));   // 2.7.1: all three named
            Favour(a_c.host, a_c.hostKind, w.who, a_c.week || a_c.event ? 4 : 3);
            Remind(w.who, std::format("has just won {}'s {}, {} (it hangs in the Hall of Echoes as H{})", a_c.host, week, a_t.name, code));
            for (std::size_t i = 0; i < a_top.size(); ++i) {
                const auto& e = a_c.entries[a_top[i]];
                if (i == at) continue;
                const auto told = i < a_v.on.size() && !a_v.on[i].empty() ? std::format("; {} said of theirs: \"{}\"", a_c.host, Util::Utf8Prefix(a_v.on[i], 160)) : std::string{};
                Remind(e.who, i == 0 && robbed ? std::format("was robbed, as people say: in {}'s {} ({}, H{}) the crowd liked {}'s entry best, and still {} picked {}, who won{}", a_c.host, week, a_t.name, code, Shown(e.who), a_c.host, name, told)
                                               : std::format("has just lost {}'s {} ({}, H{}) to {}, who won{}", a_c.host, week, a_t.name, code, name, told));
            }
            while (g_stories.size() > 8) g_stories.pop_front();
        }
        const auto who = w.who;
        Ledger::Reward(who, a_t.renown, a_t.points, std::format("winning {} ({})", a_t.name, a_c.host));
        Ledger::Count(who, "wins");
        if (a_c.event) Ledger::Count(who, "events");
        if (a_c.hostKind == "dragon") Ledger::Count(who, "dragon_wins");
        if (robbed) Ledger::Count(a_c.entries[a_top[0]].who, "robbed");
        for (const auto& e : a_c.entries) Ledger::Count(e.who, "entries");
        std::string got;
        for (const int n : { 1, 5, 10 }) {
            if (Ledger::Get(who, "wins") >= n) if (const auto item = Shop::Unlock(who, std::format("wins:{}", n)); !item.empty()) got += (got.empty() ? "" : ", ") + item;
        }
        if (a_c.event) if (const auto item = Shop::Unlock(who, "event:" + a_c.id); !item.empty()) got += (got.empty() ? "" : ", ") + item;
        if (who.empty()) {
            const auto text = std::format("You have won {}: {} Flare points and {} renown. It hangs in the Hall of Echoes as H{}.{}", a_t.name, a_t.points, a_t.renown, code, got.empty() ? "" : " Yours to wear: " + got + ".");
            Chat::System(text);
            Notices::Add("achievement", Util::PlayerName(), text);
        } else {
            WorldChat::Memory(who, std::format("I won {} on the network, set by {}, against {} others. {} said: \"{}\"", a_t.name, a_c.host, a_c.entries.size() - 1, a_c.host, a_v.why));
        }
        for (std::size_t i = 0; i < a_top.size(); ++i) {
            const auto& e = a_c.entries[a_top[i]];
            if (i != at && !e.who.empty() && i < a_v.on.size() && !a_v.on[i].empty()) WorldChat::Memory(e.who, std::format("I lost {} on the network to {}. {} said of what I sent in, for everyone to read: \"{}\"", a_t.name, name, a_c.host, a_v.on[i]));
        }
    }

    void Watch(double a_now)   // contests: scores, shorts, deadlines. Game thread
    {
        std::vector<std::pair<std::string, std::uint32_t>> posts;   // whose score to look up
        bool shorts = false;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& c : g_contests) {
                for (const auto& e : c.entries) if (e.post) posts.emplace_back(c.key, e.post);
                if (const auto* t = TaskOf(c)) shorts = shorts || t->medium == "short";
            }
        }
        std::map<std::uint32_t, WorldChat::FeedPost> now;
        for (const auto& [k, id] : posts) if (const auto p = WorldChat::PostById(id)) now[id] = *p;
        const auto films = shorts ? Shorts::PageList() : json::array();
        const auto unix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        std::vector<std::pair<Contest, Task>> judge;
        std::vector<std::pair<Contest, Task>> off;
        {
            std::scoped_lock lock(g_mx);
            for (auto& c : g_contests) {
                const auto* t = TaskOf(c);
                if (!t) continue;
                for (auto& e : c.entries) {
                    if (const auto it = now.find(e.post); it != now.end()) e.likes = it->second.likes, e.dislikes = it->second.dislikes, e.hype = it->second.boosts;
                }
                if (t->medium == "short") {   // whatever was put on SkyTube since: each person's best liked
                    const auto since = unix - static_cast<std::int64_t>((a_now - c.from) * 86400.0 / std::max(1.0f, RE::Calendar::GetSingleton() ? RE::Calendar::GetSingleton()->GetTimescale() : 20.0f)) - 60;
                    c.entries.clear();
                    for (const auto& s : films) {
                        if (s.value("made", std::int64_t{ 0 }) < since) continue;
                        Entry e;
                        e.who = Util::JStr(s, "who"), e.text = Util::JStr(s, "title"), e.about = Util::JStr(s, "text"), e.id = Util::JStr(s, "id"), e.at = c.from, e.likes = s.value("likes", 0), e.dislikes = s.value("dislikes", 0);
                        const auto had = std::find_if(c.entries.begin(), c.entries.end(), [&](const Entry& x) { return Key(x.who) == Key(e.who); });
                        if (had == c.entries.end()) c.entries.push_back(e);
                        else if (e.Score() > had->Score()) *had = e;
                    }
                }
                if (a_now < c.until || c.judging || g_busy) continue;
                if (c.judgeAt == Clock::time_point{}) c.judgeAt = Clock::now() + 45s;   // the last entries get a moment to be seen
                if (Clock::now() < c.judgeAt) continue;
                if (c.entries.size() >= 3) {
                    c.judging = true;
                    judge.emplace_back(c, *t);
                    break;   // one at a time
                }
                if (!c.extended && a_now - c.until < 2) {
                    c.extended = true, c.until = a_now + (c.week ? 1.0 : 0.5), c.judgeAt = {}, c.tries = 0;
                    if (t->medium != "short") c.due = EntryTimes(a_now, c.until, static_cast<int>(5 - c.entries.size()), g_rng);
                    static const std::array<const char*, 3> k{ "%n so far for %t. Embarrassing. I give you a little longer.", "Nobody wants to win %t? You have until %u. Do not make me wait twice.", "%t: %n. I had expected a crowd. A little more time, then." };
                    std::string text = k[g_rng() % 3];
                    const auto count = c.entries.empty() ? std::string("Not one") : c.entries.size() == 1 ? "One" : "Two";
                    for (const auto& [from, to] : { std::pair<std::string, std::string>{ "%n", count }, { "%t", t->name }, { "%u", When(c.until, a_now).substr(0, 60) } }) if (const auto at = text.find(from); at != std::string::npos) text.replace(at, 2, to);
                    if (const auto at = text.find("until until"); at != std::string::npos) text.erase(at, 6);
                    Later(c.host, text, "contest:" + c.key);
                    Changed();
                } else {
                    off.emplace_back(c, *t);
                }
            }
            for (const auto& [c, t] : off) {
                std::erase_if(g_contests, [&](const Contest& x) { return x.key == c.key; });
                static const std::array<const char*, 4> k{ "%t is off. I have seen more life in a crypt.", "%t: nobody wins, since nobody came. I will remember this.", "I set you %t, and you gave me this silence. Fine. No prize.", "Forget %t. I shall ask the mudcrabs next time." };
                std::string text = k[g_rng() % 4];
                text.replace(text.find("%t"), 2, t.name);
                Later(c.host, text);
                logger::info("Contests: {} by {} is off: {} entries", t.name, c.host, c.entries.size());
                Changed();
            }
        }
        for (auto& [c, t] : judge) Judge(c, t);
    }
    // ---- the hosts (2.7.1) -----------------------------------------------------------------------------------------------------
    struct Set_ { std::string host, kind; HostCore::Thing thing; double from = 0, until = 0; std::size_t done = 0; };
    // Everything that is on, with who set it: the day's quest and challenge first. No lock of ours held; World chat's may be.
    std::vector<Set_> AllSet(double a_now)
    {
        std::vector<std::pair<Run, Task>> runs;
        std::vector<std::pair<Contest, Task>> contests;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_runs) if (const auto* t = TaskOf(r); t && !r.over) runs.emplace_back(r, *t);
            for (const auto& c : g_contests) if (const auto* t = TaskOf(c); t && !c.judging) contests.emplace_back(c, *t);
        }
        const auto names = [](const std::vector<std::string>& a_who, std::size_t a_most) {
            std::string out;
            for (std::size_t i = 0; i < a_who.size() && i < a_most; ++i) out += (i ? ", " : "") + (a_who[i].empty() ? Util::PlayerName() : Ledger::NameOf(a_who[i]));
            if (a_who.size() > a_most) out += std::format(" and {} more", a_who.size() - a_most);
            return out;
        };
        std::vector<Set_> out;
        for (const auto& [r, t] : runs) {
            Set_ s{ r.host, r.hostKind, {}, r.from, r.until, r.done.size() };
            s.thing = { SlotOf(r), t.name, WhatOf(r, t), When(r.until, a_now), RewardOf(t, false), HowOf(t, false), {}, r.why, r.post, KeyOf(r) };
            if (t.type == "all" || t.type == "all_either" || t.type == "rivals") {
                const auto sum = r.more.value("sum", json::array({ 0, 0 }));
                s.thing.stand = t.type == "all" ? std::format("{} of {} so far, all together", sum[0].get<long>(), t.n) :
                                t.type == "all_either" ? std::format("{} of {} photos OR {} of {} emojis so far, all together", sum[0].get<long>(), t.n, sum[1].get<long>(), t.n2) :
                                std::format("{} of {} for {}, {} of {} for {}", sum[0].get<long>(), t.n, r.host, sum[1].get<long>(), t.n2, Util::JStr(r.more, "host2"));
            }
            if (!t.stat.empty() && (t.type.empty() || t.type == "race" || t.type == "two" || t.type == "either")) s.thing.stand = r.done.empty() ? "nobody has done it yet" : "done so far by " + names(r.done, 3);
            out.push_back(std::move(s));
        }
        for (const auto& [c, t] : contests) {
            Set_ s{ c.host, c.hostKind, {}, c.from, c.until, c.entries.size() };
            s.thing = { SlotOf(c), t.name, t.what + (c.theme.empty() ? std::string{} : ", on \"" + c.theme + "\""), When(c.until, a_now), RewardOf(t, true), HowOf(t, true), {}, c.why, c.post, c.key };
            std::vector<std::string> in;
            for (const auto& e : c.entries) in.push_back(Key(e.who));
            s.thing.stand = in.empty() ? "nobody has sent anything in yet" : "in it so far: " + names(in, 4);
            out.push_back(std::move(s));
        }
        const auto rank = [](const Set_& a) { return a.thing.slot == "quest of the day" ? 0 : a.thing.slot == "challenge of the day" ? 1 : a.thing.slot == "special event" ? 2 : 3; };
        std::stable_sort(out.begin(), out.end(), [&](const Set_& a, const Set_& b) { return rank(a) < rank(b); });
        return out;
    }
    std::vector<HostCore::Host> HostsNow()
    {
        std::vector<HostCore::Host> out;
        for (auto& s : AllSet(Now())) {
            const auto it = std::find_if(out.begin(), out.end(), [&](const HostCore::Host& h) { return h.name == s.host; });
            if (it != out.end()) it->things.push_back(std::move(s.thing));
            else out.push_back({ s.host, s.kind, { std::move(s.thing) } });
        }
        return out;
    }

    void SpeakOut()   // what hosts have to say, one after another. Game thread
    {
        Say s;
        std::pair<std::string, std::string> news;
        {
            std::scoped_lock lock(g_mx);
            const auto now = Clock::now();
            if (!g_says.empty() && g_says.front().at <= now) s = std::move(g_says.front()), g_says.pop_front();
            if (!g_news.empty() && now >= g_nextNews && g_says.empty()) news = std::move(g_news.front()), g_news.pop_front(), g_nextNews = now + 100s;
        }
        if (!s.text.empty()) WorldChat::HostSays(s.who, s.text, s.tag, s.pic);
        if (!news.second.empty()) WorldChat::Announce(news.first.empty() ? std::vector<std::string>{} : std::vector<std::string>{ news.first }, news.second, true);
    }
}

namespace Contests
{
    bool On() { return Flag("qsOn") || Flag("chOn") || Flag("evOn"); }

    void Init()   // kDataLoaded
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        const auto path = std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"games.json";
        json doc = json::object();
        try {
            std::ifstream in(path);
            if (in) doc = json::parse(in);
        } catch (const std::exception& e) {
            logger::warn("Contests: games.json could not be read: {}", e.what());
        }
        std::string wrong;
        std::scoped_lock lock(g_mx);
        g_book = Read(doc.is_object() ? doc : json::object(), wrong);
        if (!wrong.empty()) logger::warn("Contests: left out of games.json: {}", wrong);
        logger::info("Contests: {} quests, {} special events, {} challenges, {} riddles", g_book.quests.size(), g_book.events.size(), g_book.challenges.size(), g_book.riddles.size());
    }

    void Tick()   // game thread
    {
        const auto now = Clock::now();
        if (g_busy && now - g_busySince > 5min) g_busy = false;   // the answer never came
        SpeakOut();
        bool push = false;
        if (now >= g_nextCheck) {
            g_nextCheck = now + 5s;
            const double day = Now();
            Follow(day);
            Seek(day);
            Watch(day);
            if (now >= g_nextSlow) {
                if (g_nextSlow != Clock::time_point{} && On()) Deal(day);   // not in the first moments after a load
                g_nextSlow = now + 20s;
            }
            std::scoped_lock lock(g_mx);
            push = std::exchange(g_changed, false);
        }
        if (push) Push();
    }
    void Push() { if (auto* host = Hosts::Get()) host->Call("cbGames", Util::Dump(Brief())), host->CallBrowser("obGames", Util::Dump(Page())); }

    // The next entry that is due: an ad for World chat's "entry" turn, or null. a_can: who could write now. Game thread.
    std::optional<json> NextEntry(const std::vector<std::string>& a_can)
    {
        const double day = Now();
        const auto now = Clock::now();
        Contest c;
        Task t;
        std::string who;
        {
            std::scoped_lock lock(g_mx);
            if (now < g_nextEntry || a_can.empty()) return std::nullopt;
            for (auto& x : g_contests) {
                const auto* task = TaskOf(x);
                if (!task || x.judging || x.due.empty() || x.due.front() > day || !x.postId || (x.asking != Clock::time_point{} && now - x.asking < 3min)) continue;
                c = x, t = *task;
                break;
            }
            if (c.key.empty()) return std::nullopt;
        }
        auto can = a_can;
        std::shuffle(can.begin(), can.end(), g_rng);
        std::stable_partition(can.begin(), can.end(), [&](const std::string& n) { return Minds::Wants(n, c.key); });   // 2.7.0: whoever means to take part first
        json pictures = json::array();
        const bool pics = t.medium == "meme" || t.medium == "selfie" || t.medium == "photo";
        std::set<std::string> used;
        for (const auto& e : c.entries) used.insert(Key(e.who)), used.insert(e.pic);
        for (const auto& n : can) {
            if (c.asked.contains(Key(n)) || used.contains(Key(n))) continue;
            if (pics) {
                auto mine = Pictures::Of(n);
                std::erase_if(mine, [&](const Pictures::Pic& p) {
                    const bool eye = p.id.starts_with("eye"), self = p.id.starts_with("selfie");
                    return p.description.empty() || used.contains(p.file) || (t.medium == "meme" ? eye || self : t.medium == "selfie" ? !self : !eye);
                });
                if (mine.empty()) continue;
                if (t.medium == "meme") std::shuffle(mine.begin(), mine.end(), g_rng);
                for (std::size_t i = 0; i < mine.size() && i < 6; ++i) pictures.push_back({ { "id", std::format("shot{}", i + 1) }, { "file", mine[i].file }, { "description", mine[i].description } });
            }
            who = n;
            break;
        }
        std::scoped_lock lock(g_mx);
        g_nextEntry = now + 35s;
        for (auto& x : g_contests) {
            if (x.key != c.key) continue;
            if (who.empty()) {   // nobody has anything to send in
                x.due.clear();
                return std::nullopt;
            }
            x.asked.insert(Key(who)), x.asking = now;
        }
        json others = json::array();
        for (const auto& e : c.entries) others.push_back({ { "who", Shown(e.who) }, { "text", e.cap.empty() ? e.text : e.cap } });
        return json{ { "who", who }, { "contest", c.key }, { "host", c.host }, { "name", t.name }, { "what", t.what }, { "judge", t.judge }, { "theme", c.theme }, { "medium", t.medium }, { "week", c.week }, { "pictures", pictures },
            { "picture", t.medium == "caption" ? c.picAbout : std::string{} }, { "picture_who", c.picWho }, { "others", others }, { "re", c.postId } };
    }
    void EntryMade(const std::string& a_key, bool a_ok)   // the turn is over: with a post, or not
    {
        std::scoped_lock lock(g_mx);
        for (auto& c : g_contests) {
            if (c.key != a_key) continue;
            c.asking = {};
            if ((a_ok || ++c.tries > 4) && !c.due.empty()) c.due.erase(c.due.begin()), c.tries = 0;
        }
    }

    // A post has gone out (World chat, its lock may be held). a_tag: the host's, or an entry's.
    void Posted(const std::string& a_tag, std::uint32_t a_id, const std::string& a_who, const std::string& a_text, const std::string& a_cap, const std::string& a_pic, std::uint32_t a_re)
    {
        const auto about = a_pic.empty() ? std::string{} : Pictures::Describe(a_pic);
        std::scoped_lock lock(g_mx);
        if (a_tag.starts_with("contest:")) {
            for (auto& c : g_contests) if (c.key == a_tag.substr(8)) c.postId = a_id, Changed();
            return Mark(a_id, a_tag.substr(8));
        }
        if (a_tag.starts_with("quest:")) {
            for (auto& r : g_runs) if (KeyOf(r) == a_tag.substr(6) && r.more.contains("a")) r.more["post"] = a_id, Changed();
            return Mark(a_id, a_tag.substr(6));
        }
        if (a_tag.starts_with("about:")) return Mark(a_id, a_tag.substr(6));
        // 2.8.0: a host who was asked about it, or who names it by themselves
        if (a_tag.empty() && !a_who.empty()) {
            const auto me = Util::Lower(a_who);
            std::string key;
            if (const auto it = g_answering.find(me); it != g_answering.end()) key = it->second, g_answering.erase(it);
            const auto low = Util::Lower(a_text);
            for (const auto& r : g_runs) if (const auto* t = TaskOf(r); key.empty() && t && !r.over && Util::Lower(r.host) == me && low.find(Util::Lower(t->name)) != std::string::npos) key = KeyOf(r);
            for (const auto& c : g_contests) if (const auto* t = TaskOf(c); key.empty() && t && Util::Lower(c.host) == me && low.find(Util::Lower(t->name)) != std::string::npos) key = c.key;
            Mark(a_id, key);
        }
        const auto answers = [&](const Contest& c) {   // any post of the host's about it is one to answer
            return a_re && (a_re == c.postId || std::any_of(g_under.begin(), g_under.end(), [&](const Under& u) { return u.post == a_re && u.key == c.key; }));
        };
        const bool entry = a_tag.starts_with("entry:");
        for (auto& c : g_contests) {
            const auto* t = TaskOf(c);
            if (!t || c.judging || (entry ? c.key != a_tag.substr(6) : !a_who.empty() || !answers(c))) continue;
            const bool wantsPic = t->medium == "meme" || t->medium == "selfie" || t->medium == "photo";
            if (wantsPic && a_pic.empty()) continue;   // you may still talk to the host
            Entry e;
            e.who = a_who, e.post = a_id, e.text = a_text, e.cap = a_cap, e.pic = a_pic, e.about = about, e.at = Now();
            const bool again = std::erase_if(c.entries, [&](const Entry& x) { return Key(x.who) == Key(a_who); }) > 0;
            c.entries.push_back(std::move(e));
            if (a_who.empty()) {
                const auto text = std::format("{} for {} by {}. {}", again ? "Your new entry replaces the last one" : "You are in", t->name, c.host, "Likes, dislikes and hype count until the end.");
                Util::RunOnGameThread([text]() { Chat::System(text); });
            }
            Changed();
        }
        // a riddle: the first right answer to the host's post, or anywhere in World
        for (auto& r : g_runs) {
            if (!r.event || r.over || !r.done.empty() || !r.more.contains("a") || a_id <= r.more.value("post", 0u) || !r.more.contains("post")) continue;
            if (Key(a_who) == Key(r.host) || !Solves(a_text, r.more["a"].get<std::vector<std::string>>())) continue;
            r.done = { Key(a_who) }, r.over = true;
            Later(r.host, std::format("\"{}\". Yes. {} has it. It took you long enough.", r.more["a"][0].get<std::string>(), Shown(a_who)), {}, 8);
            Util::RunOnGameThread([id = r.id, who = Key(a_who)]() { Finished(id, true, who, 0); });
            Changed();
        }
    }
    // The post "/enter words" answers: the open contest of words that ends first, else any; 0 none.
    bool Holds(std::uint32_t a_post)
    {
        std::scoped_lock lock(g_mx);
        for (const auto& c : g_contests) {
            for (const auto& e : c.entries) if (e.who.empty() && e.post == a_post) return true;
        }
        return false;
    }
    void Reworded(std::uint32_t a_post, const std::string& a_text)
    {
        std::scoped_lock lock(g_mx);
        for (auto& c : g_contests) {
            for (auto& e : c.entries) if (e.who.empty() && e.post == a_post && !a_text.empty() && !c.judging) e.text = a_text;
        }
    }
    std::uint32_t EnterWhere(std::string& a_text, std::string& a_which)   // a_which: several, and it does not say which
    {
        std::scoped_lock lock(g_mx);
        const Contest* best = nullptr;
        std::string all;
        int open = 0;
        for (const auto& c : g_contests) {   // 2.8.0: "/enter One Star: ...", or by the host's name
            const auto* t = TaskOf(c);
            if (!t || !c.postId || c.judging || (t->medium != "words" && t->medium != "caption")) continue;
            ++open, all += (all.empty() ? "" : ", ") + t->name + " (" + c.host + ")";
            for (const auto& name : { t->name, c.host }) {
                if (Util::Lower(a_text).rfind(Util::Lower(name), 0) != 0 || a_text.size() < name.size() + 3 || std::isalnum(static_cast<unsigned char>(a_text[name.size()]))) continue;
                a_text = Util::Trim(a_text.substr(name.size() + (a_text[name.size()] == ':' ? 1 : 0)));
                return c.postId;
            }
        }
        if (open > 1) {
            a_which = all;
            return 0;
        }
        for (const auto& c : g_contests) {
            const auto* t = TaskOf(c);
            if (!t || !c.postId || c.judging || t->medium == "short") continue;
            const bool words = t->medium == "words" || t->medium == "caption";
            if (words && (!best || c.until < best->until)) best = &c;
        }
        return best ? best->postId : 0;
    }

    // What is on, for World chat's prompt: a_writers' own progress with it. World chat's lock may be held.
    json ForPrompt(const std::vector<std::string>& a_writers)
    {
        const double now = Now();
        json quests = json::array(), contests = json::array(), mine = json::array(), event = nullptr;
        std::vector<std::pair<Run, Task>> runs;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_runs) if (const auto* t = TaskOf(r); t && !r.over) runs.emplace_back(r, *t);
            for (const auto& c : g_contests) {
                const auto* t = TaskOf(c);
                if (!t) continue;
                json in = json::array();
                for (const auto& e : c.entries) in.push_back(Shown(e.who));
                contests.push_back({ { "name", t->name }, { "reward", RewardOf(*t, true) }, { "host", c.host }, { "what", t->what }, { "theme", c.theme }, { "week", c.week }, { "until", When(c.until, now) }, { "in", in } });
            }
        }
        for (const auto& [r, t] : runs) {
            json first = json::array();
            for (std::size_t i = 0; i < r.done.size() && i < 3; ++i) first.push_back(r.done[i].empty() ? Util::PlayerName() : Ledger::NameOf(r.done[i]));
            std::string whatStr = WhatOf(r, t);
            if (t.stat == "crabs" || t.stat == "crab_photos" || t.stat2 == "crab_emojis") whatStr += " (hint: post a photo of a mudcrab dead/alive, or include mudcrab emojis :crab: / :mudcrab: / \xF0\x9F\xA6\x80)";
            else if (t.stat == "emojis") whatStr += " (hint: reply using only emojis, no words)";
            else if (t.stat == "meme_vip") whatStr += " (hint: post a meme with a Jarl, guild leader, or legend where both you and they are visible)";
            else if (t.stat == "fitness_shot") whatStr += " (hint: remove torso armor and post a training results photo showing abs, legs, or glutes)";
            else if (t.stat == "craft_showcase") whatStr += " (hint: forge, cook, or brew/distill an item and post a photo or Phantasm shot of it)";
            else if (t.stat == "spells_taught") whatStr += " (hint: offer to teach a spell in Trade or teach one directly)";
            else if (t.stat == "group_photo") whatStr += " (hint: post a selfie or photo with two or more people in frame)";
            else if (t.stat == "sky_shot") whatStr += " (hint: post a photo of the aurora, twin moons, sunrise, or sunset)";
            else if (t.stat == "show_phone") whatStr += " (hint: show something on your resonator screen to someone nearby)";
            else if (t.stat == "haggles_won") whatStr += " (hint: haggle and close a trade deal)";
            else if (t.stat == "store_orders") whatStr += " (hint: order an item from a merchant's storefront)";
            else if (t.stat == "craft_ordered") whatStr += " (hint: commission an item or service from a craftsman)";
            else if (t.stat == "lfm_done") whatStr += " (hint: take and finish a task from the LFM channel)";
            else if (t.stat == "meetings_kept") whatStr += " (hint: schedule and show up for an in-person meeting)";
            else if (t.stat == "wall_posts") whatStr += " (hint: write a message on someone's SkyBook wall)";
            else if (t.stat == "tube_engage") whatStr += " (hint: comment on or react to a SkyTube short)";
            else if (t.stat == "guild_contrib") whatStr += " (hint: contribute gold or supplies to your faction hall)";
            else if (t.stat == "link_shares") whatStr += " (hint: share an Oculory link to a post, short, store, or quest in chat)";
            else if (t.type == "all" || t.type == "all_either") whatStr += " (community goal — every post/action from any NPC counts toward the shared total)";
            else if (t.type == "rivals") whatStr += " (pick either host's side and contribute)";
            json q = { { "name", t.name }, { "reward", RewardOf(t, false) }, { "host", r.host }, { "what", whatStr }, { "week", r.week }, { "until", When(r.until, now) }, { "first", first }, { "done", r.done.size() }, { "else_work", t.only == "you" } };
            if (r.event) event = q;
            else quests.push_back(q);
            if (t.stat.empty() || t.only == "you" || (!t.type.empty() && t.type != "two")) continue;
            for (const auto& w : a_writers) {
                const auto k = Key(w);
                if (k.empty() || std::find(r.done.begin(), r.done.end(), k) != r.done.end()) continue;
                const auto had = r.base.find(t.stat + "|" + k);
                const long got = Ledger::Fresh(w, t.stat) - (had == r.base.end() ? 0 : had->second);
                if (got > 0 && got < t.n && mine.size() < 4) mine.push_back({ { "who", w }, { "text", std::format("{} of {} for {}", got, t.n, t.name) } });
            }
        }
        if (quests.empty() && contests.empty() && event.is_null()) return nullptr;
        json hosts = json::array();   // 2.7.1: by who set it
        int told = 0;
        for (const auto& h : HostsNow()) {
            json things = json::array();
            for (const auto& x : h.things) {   // 2.8.0: with many things on, all of it only for the first of them (the day's come first)
                const bool whole = ++told <= 6;
                things.push_back({ { "slot", x.slot }, { "name", x.name }, { "what", x.what }, { "until", x.until }, { "reward", x.reward }, { "stand", whole ? x.stand : std::string{} }, { "why", whole ? x.why : std::string{} } });
            }
            hosts.push_back({ { "name", h.name }, { "kind", HostCore::KindWords(h.kind) }, { "things", things } });
        }
        return { { "quests", quests }, { "contests", contests }, { "event", event }, { "mine", mine }, { "hosts", hosts } };
    }
    // ---- 2.7.1: the hosts. World chat's lock may be held for all of these.
    bool Hosting(const std::string& a_who)
    {
        std::scoped_lock lock(g_mx);
        const auto k = Util::Lower(a_who);
        return std::any_of(g_runs.begin(), g_runs.end(), [&](const Run& r) { return !r.over && Util::Lower(r.host) == k; }) || std::any_of(g_contests.begin(), g_contests.end(), [&](const Contest& c) { return Util::Lower(c.host) == k; });
    }
    std::string HostsText(bool a_whole)   // for a talk, a party, the Lexicon: "" nothing on
    {
        auto hosts = HostsNow();
        if (!a_whole) for (auto& h : hosts) for (auto& t : h.things) t.how.clear(), t.stand.clear();
        return HostCore::TellAll(hosts);
    }
    // Whether a_text (somebody wrote it; "" you) asks about the hosts or what they have set, and who answers it: {host, kind,
    // about, thing, how, stand, why, done (how far the asker is), others}, or null. a_to: whispered to them.
    json AskedOf(const std::string& a_text, const std::string& a_who, const std::string& a_to)
    {
        const auto asked = HostCore::Question(a_text);
        if (!asked || Util::Lower(a_text).starts_with("[trade]")) return nullptr;
        const auto hosts = HostsNow();
        if (hosts.empty()) return nullptr;
        int at = -1;
        if (!a_to.empty()) {
            const auto it = std::find_if(hosts.begin(), hosts.end(), [&](const HostCore::Host& h) { return Util::Lower(h.name) == Util::Lower(a_to); });
            if (it == hosts.end()) return nullptr;   // somebody else: they know who hosts from the list
            at = static_cast<int>(it - hosts.begin());
        } else {
            std::scoped_lock lock(g_mx);
            at = HostCore::Answers(a_text, asked, hosts, g_rng);
        }
        if (at < 0) return nullptr;
        const auto& h = hosts[static_cast<std::size_t>(at)];
        const auto of = std::find_if(h.things.begin(), h.things.end(), [&](const HostCore::Thing& t) { return t.slot == asked.slot; });
        const auto& t = of == h.things.end() ? h.things.front() : *of;
        json others = json::array();
        for (const auto& o : hosts) if (o.name != h.name) others.push_back(o.name);
        return { { "host", h.name }, { "key", t.key }, { "kind", h.kind }, { "about", asked.about == HostCore::About::Who ? "who" : "what" }, { "asker", Shown(a_who) }, { "thing", HostCore::Tell(t, false) }, { "how", t.how }, { "stand", t.stand }, { "why", t.why },
            { "done", Progress(a_who, t.key) }, { "others", others } };
    }
    // A host's word of their own accord, for a god's turn (World chat's "divine"), or nothing. a_busy: the channel has enough to read.
    std::optional<json> HostTurn(bool a_busy)
    {
        const int most = Num("qsHostPosts", 2, 0, 6);
        if (!most || a_busy) return std::nullopt;
        const double now = Now();
        const int day = static_cast<int>(std::floor(now));
        const auto all = AllSet(now);
        std::scoped_lock lock(g_mx);
        int today = 0;   // 2.8.0: with a dozen things on, not a dozen times as many posts
        for (const auto& [host, v] : g_voices) if (v.day == day) today += v.n;
        if (today >= most * 4) return std::nullopt;
        std::vector<const Set_*> can;
        std::set<std::string> hosts;
        for (const auto& s : all) hosts.insert(s.host);
        for (const auto& s : all) {
            const auto it = g_voices.find(s.host);
            const auto* v = it == g_voices.end() ? nullptr : &it->second;
            const double since = now - std::max(v ? v->last : -1.0, s.from);
            if (s.host == g_lastHost || !HostCore::May(v && v->day == day ? v->n : 0, most, since) || s.until - now < 0.02) continue;
            can.push_back(&s);
        }
        if (can.empty()) return std::nullopt;
        const auto& s = *can[g_rng() % can.size()];
        auto& v = g_voices[s.host];
        const int said = v.day == day ? v.n : 0;
        json before = json::array({ s.thing.said });
        for (const auto& w : v.words) before.push_back(w);
        v.day = day, v.n = said + 1, v.last = now, g_lastHost = s.host;
        Changed();
        const double gone = (now - s.from) / std::max(0.01, s.until - s.from);
        json ad = { { "god", s.host }, { "target", "" }, { "deed", "" }, { "self", false }, { "host", true }, { "kind", s.kind }, { "key", s.thing.key }, { "thing", HostCore::Tell(s.thing) }, { "why", s.thing.why }, { "occasion", HostCore::Occasion(s.thing, gone, s.done, said) }, { "before", before } };
        return std::optional<json>(std::in_place, std::move(ad));
    }
    void NoHostNext()   // another god has spoken: a host may again, whoever it was
    {
        std::scoped_lock lock(g_mx);
        g_lastHost.clear();
    }
    void HostSaid(const std::string& a_host, const std::string& a_text)
    {
        std::scoped_lock lock(g_mx);
        auto& v = g_voices[a_host];
        v.words.push_back(Util::Utf8Prefix(a_text, 200));
        while (v.words.size() > 4) v.words.pop_front();
        Changed();
    }
    // 2.7.0: what people can choose to go for (Minds): the quests they can do and the contests, [{key, name, host, what, until,
    // stat, contest}]. World chat's lock may be held.
    json Open()
    {
        const double now = Now();
        json out = json::array();
        std::scoped_lock lock(g_mx);
        for (const auto& r : g_runs) {
            const auto* t = TaskOf(r);
            if (!t || r.over || r.event || t->stat.empty() || t->only == "you" || (!t->type.empty() && t->type != "two" && t->type != "all" && t->type != "either" && t->type != "all_either")) continue;
            out.push_back({ { "key", KeyOf(r) }, { "name", t->name }, { "host", r.host }, { "what", WhatOf(r, *t) }, { "until", When(r.until, now) }, { "reward", RewardOf(*t, false) }, { "stat", t->stat }, { "stat2", t->stat2 }, { "contest", false } });
        }
        for (const auto& c : g_contests) {
            const auto* t = TaskOf(c);
            if (!t || c.judging) continue;
            out.push_back({ { "key", c.key }, { "name", t->name }, { "host", c.host }, { "what", t->what + (c.theme.empty() ? std::string{} : ", on \"" + c.theme + "\"") }, { "until", When(c.until, now) }, { "reward", RewardOf(*t, true) }, { "stat", "" }, { "contest", true } });
        }
        return out;
    }
    // How far somebody is with one of them: "", "2 of 3", "done" or "entered".
    std::string Progress(const std::string& a_who, const std::string& a_key)
    {
        const auto k = Key(a_who);
        std::string stat;
        long need = 0, had = 0;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& c : g_contests) {
                if (c.key == a_key) return std::any_of(c.entries.begin(), c.entries.end(), [&](const Entry& e) { return Key(e.who) == k; }) ? "entered" : "";
            }
            for (const auto& r : g_runs) {
                if (KeyOf(r) != a_key) continue;
                if (std::find(r.done.begin(), r.done.end(), k) != r.done.end()) return "done";
                const auto* t = TaskOf(r);
                if (!t) return {};
                stat = t->stat, need = t->n;
                if (const auto b = r.base.find(stat + "|" + k); b != r.base.end()) had = b->second;
            }
        }
        if (stat.empty()) return {};
        const long got = Ledger::Fresh(a_who, stat) - had;
        return got <= 0 ? std::string{} : std::format("{} of {}", std::min(got, need), need);
    }
    std::vector<std::string> WithStories()
    {
        std::vector<std::string> out;
        std::scoped_lock lock(g_mx);
        std::erase_if(g_stories, [&](const Story& s) { return s.until < Clock::now(); });
        for (const auto& s : g_stories) out.push_back(s.who);
        return out;
    }
    json TakeStory(const std::vector<std::string>& a_can)
    {
        std::scoped_lock lock(g_mx);
        for (auto it = g_stories.begin(); it != g_stories.end(); ++it) {
            if (std::none_of(a_can.begin(), a_can.end(), [&](const std::string& n) { return Util::Lower(n) == Util::Lower(it->who); })) continue;
            json out = { { "who", it->who }, { "text", it->text } };
            g_stories.erase(it);
            return out;
        }
        return nullptr;
    }
    std::string ChampionOf(const std::string& a_who)   // the hosts whose champion they are, for a profile
    {
        std::string out;
        std::scoped_lock lock(g_mx);
        for (const auto& [host, who] : g_champions) if (!who.empty() && Key(who) == Key(a_who)) out += (out.empty() ? "" : ", ") + host;
        return out;
    }
    bool ActiveStat(const std::string& a_stat)
    {
        if (a_stat.empty()) return false;
        std::scoped_lock lock(g_mx);
        for (const auto& r : g_runs) {
            if (r.over) continue;
            if (const auto* t = TaskOf(r); t && (t->stat == a_stat || t->stat2 == a_stat)) return true;
        }
        return false;
    }

    json Brief()   // for the chatbox: what is on, and which posts are about it (2.8.0: the cards; "Enter" on them)
    {
        const double now = Now();
        json cards = json::array(), under = json::array();
        std::vector<std::pair<Run, Task>> runs;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_runs) if (const auto* t = TaskOf(r)) runs.emplace_back(r, *t);
            for (const auto& c : g_contests) {
                const auto* t = TaskOf(c);
                if (!t) continue;
                cards.push_back({ { "key", c.key }, { "contest", true }, { "slot", SlotOf(c) }, { "name", t->name }, { "what", t->what }, { "theme", c.theme }, { "judge", t->judge }, { "host", c.host }, { "medium", t->medium }, { "points", t->points }, { "renown", t->renown }, { "until", When(c.until, now) },
                    { "n", c.entries.size() }, { "judging", c.judging }, { "in", std::any_of(c.entries.begin(), c.entries.end(), [](const Entry& e) { return e.who.empty(); }) } });
            }
            for (const auto& u : g_under) under.push_back({ u.post, u.key, u.name, u.slot, u.first });
        }
        for (const auto& [r, t] : runs) {
            json c = { { "key", KeyOf(r) }, { "contest", false }, { "slot", SlotOf(r) }, { "name", t.name }, { "what", WhatOf(r, t) }, { "type", t.type }, { "host", r.host }, { "points", t.points }, { "renown", t.renown }, { "until", When(r.until, now) }, { "n", r.done.size() }, { "over", r.over },
                { "mine", std::find(r.done.begin(), r.done.end(), std::string{}) != r.done.end() }, { "npc", t.only == "npc" } };
            if (!t.stat.empty() && t.n > 0 && t.only != "npc" && t.type != "all" && t.type != "all_either" && t.type != "rivals") c["have"] = std::min(t.n, Since(r, t.stat, {})), c["need"] = t.n;
            if (t.type == "two" || t.type == "either") c["have2"] = std::min(t.n2, Since(r, t.stat2, {})), c["need2"] = t.n2;
            if (t.type == "all" || t.type == "all_either" || t.type == "rivals") c["sum"] = r.more.value("sum", json::array({ 0, 0 })), c["need"] = t.n, c["need2"] = t.n2, c["host2"] = Util::JStr(r.more, "host2"), c["yours"] = json::array({ Since(r, t.stat, {}), t.stat2.empty() ? 0L : Since(r, t.stat2, {}) });
            cards.push_back(std::move(c));
        }
        return { { "on", On() }, { "cards", cards }, { "under", under }, { "codes", Hall::Codes() } };
    }
    // 2.8.0: what a prompt reads after a host's post: " [new quest of the day: Well Liked, collect 3 likes, until ..., 150 Flare points ...]".
    std::string Told(std::uint32_t a_post)
    {
        const double now = Now();
        std::scoped_lock lock(g_mx);
        const auto u = std::find_if(g_under.begin(), g_under.end(), [&](const Under& x) { return x.post == a_post; });
        if (u == g_under.end()) return {};
        std::string what;
        for (const auto& r : g_runs) if (const auto* t = TaskOf(r); t && !r.over && KeyOf(r) == u->key) what = std::format("{}, {}, {}", WhatOf(r, *t), When(r.until, now), RewardOf(*t, false));
        for (const auto& c : g_contests) if (const auto* t = TaskOf(c); t && c.key == u->key) what = std::format("{}{}, {}, {}", t->what, c.theme.empty() ? std::string{} : ", on \"" + c.theme + "\"", When(c.until, now), RewardOf(*t, true));
        return std::format(" [{}{}: {}{}]", u->first ? "new " : "about the ", u->slot, u->name, what.empty() ? ", over by now" : u->first ? ", " + what : std::string{});
    }
    void Answering(const std::string& a_host, const std::string& a_key)   // their next post is about it
    {
        std::scoped_lock lock(g_mx);
        g_answering[Util::Lower(a_host)] = a_key;
    }
    json Page()   // Oculory's page
    {
        const double now = Now();
        struct Look { Run run; Task task; };
        std::vector<Look> runs;
        json contests = json::array(), favour = json::array();
        {
            std::scoped_lock lock(g_mx);
            for (const auto& r : g_runs) if (const auto* t = TaskOf(r)) runs.push_back({ r, *t });
            for (const auto& c : g_contests) {
                const auto* t = TaskOf(c);
                if (!t) continue;
                json es = json::array();
                for (const auto i : Ranked(c.entries)) {
                    const auto& e = c.entries[i];
                    es.push_back({ { "who", Shown(e.who) }, { "you", e.who.empty() }, { "text", e.text }, { "cap", e.cap }, { "pic", e.pic }, { "id", e.id }, { "post", e.post }, { "likes", e.likes }, { "dislikes", e.dislikes }, { "hype", e.hype } });
                }
                contests.push_back({ { "key", c.key }, { "name", t->name }, { "what", t->what }, { "judge", t->judge }, { "theme", c.theme }, { "medium", t->medium }, { "host", c.host }, { "kind", c.hostKind }, { "week", c.week }, { "event", c.event }, { "said", c.post },
                    { "until", When(c.until, now) }, { "left", std::max(0.0, (c.until - now) * 24) }, { "judging", c.judging }, { "points", t->points }, { "renown", t->renown }, { "post", c.postId }, { "pic", c.pic }, { "entries", es } });
            }
            for (const auto& [host, all] : g_favour) {
                std::vector<std::pair<std::string, int>> top(all.begin(), all.end());
                std::stable_sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
                json names = json::array();
                for (std::size_t i = 0; i < top.size() && i < 3; ++i) names.push_back({ top[i].first, top[i].second });
                const auto mine = all.find("");
                const auto ch = g_champions.find(host);
                favour.push_back({ { "host", host }, { "champion", ch == g_champions.end() ? std::string{} : ch->second }, { "top", names }, { "you", mine == all.end() ? 0 : mine->second } });
            }
        }
        for (auto& f : favour) for (auto& n : f["top"]) n[0] = n[0].get<std::string>().empty() ? Util::PlayerName() : Ledger::NameOf(n[0].get<std::string>());
        json quests = json::array(), idle = json::array();
        {   // 2.8.0: whose turn it was
            std::scoped_lock lock(g_mx);
            for (const auto& x : g_shirk) idle.push_back({ { "host", x.host }, { "week", x.week }, { "quest", x.kind == Kind::Quest }, { "sulks", [&] { const auto m = g_moods.find(x.host); return m != g_moods.end() && m->second < -0.15; }() } });
        }
        for (const auto& [r, t] : runs) {
            json done = json::array(), top = json::array();
            for (std::size_t i = 0; i < r.done.size() && i < 12; ++i) done.push_back(r.done[i].empty() ? Util::PlayerName() : Ledger::NameOf(r.done[i]));
            long have = 0;
            if (!t.stat.empty() && t.only != "npc") {
                const auto b = r.base.find(t.stat + "|");
                have = std::max(0L, Ledger::Fresh({}, t.stat) - (b == r.base.end() ? 0 : b->second));
            }
            if (t.type == "most" && !r.over) {
                auto all = Doing(t, r, Snapshot(t), true);
                std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
                for (std::size_t i = 0; i < all.size() && i < 5; ++i) top.push_back({ all[i].first.empty() ? Util::PlayerName() : Ledger::NameOf(all[i].first), all[i].second });
            }
            if (t.type == "two") have = std::min(have, t.n) + std::min(Since(r, t.stat2, {}), t.n2);   // 2.8.0: both halves
            json q = { { "id", t.id }, { "key", KeyOf(r) }, { "name", t.name }, { "what", WhatOf(r, t) }, { "n", t.type == "two" ? t.n + t.n2 : t.n }, { "have", t.type == "two" ? have : std::min(have, t.n ? t.n : have) }, { "mine", !r.done.empty() && std::find(r.done.begin(), r.done.end(), std::string{}) != r.done.end() }, { "only", t.only }, { "type", t.type },
                { "host", r.host }, { "kind", r.hostKind }, { "week", r.week }, { "event", r.event }, { "said", r.post }, { "until", When(r.until, now) }, { "left", std::max(0.0, (r.until - now) * 24) }, { "over", r.over }, { "points", t.points }, { "renown", t.renown }, { "done", done }, { "count", r.done.size() }, { "top", top } };
            if (t.type == "either") q["have2"] = std::min(Since(r, t.stat2, {}), t.n2), q["m"] = t.n2, q["stat1"] = t.stat, q["stat2"] = t.stat2;
            if (t.type == "riddle") q["riddle"] = Util::JStr(r.more, "q"), q["post"] = r.more.value("post", 0u);
            if (t.type == "guilds") q["sides"] = json::array({ r.more["sides"][0].value("label", ""), r.more["sides"][1].value("label", "") }), q["sum"] = r.more.value("sum", json::array());
            if (t.type == "all" || t.type == "all_either" || t.type == "rivals") q["sum"] = r.more.value("sum", json::array({ 0, 0 })), q["m"] = t.n2, q["stat1"] = t.stat, q["stat2"] = t.stat2, q["host2"] = Util::JStr(r.more, "host2"), q["yours"] = json::array({ Since(r, t.stat, {}), t.stat2.empty() ? 0L : Since(r, t.stat2, {}) });
            if (t.type == "hidden") q["whom"] = Util::JStr(r.more, "who");
            quests.push_back(std::move(q));
        }
        return { { "on", On() }, { "quests", quests }, { "contests", contests }, { "favour", favour }, { "hall", Hall::Page() }, { "now", now }, { "idle", idle } };
    }
    std::string Status()   // the menu, /quests
    {
        const auto p = Page();
        std::string out;
        for (const auto& q : p["quests"]) if (!q.value("over", false)) out += std::format("{}{} by {}: {} ({}){}", out.empty() ? "" : "\n", q.value("name", ""), q.value("host", ""), q.value("what", ""), q.value("until", ""), q.value("mine", false) ? ". Done." : q.value("n", 0) > 1 && q.value("only", "") != "npc" ? std::format(". You: {} of {}.", q.value("have", 0), q.value("n", 0)) : ".");
        for (const auto& c : p["contests"]) out += std::format("{}{} by {}: {}{} ({}). {} in it.", out.empty() ? "" : "\n", c.value("name", ""), c.value("host", ""), c.value("what", ""), c.value("theme", "").empty() ? "" : ", on " + c.value("theme", ""), c.value("until", ""), c["entries"].size());
        return out;
    }
    void SetNow()   // the menu: the next morning's things at once
    {
        std::scoped_lock lock(g_mx);
        g_day = -1, g_nextSlow = Clock::now();
        for (auto& d : g_plan) d.at = 0;
    }
    void EventNow()
    {
        std::scoped_lock lock(g_mx);
        g_nextEvent = 0, g_nextSlow = Clock::now();
        for (auto& r : g_runs) if (r.event) r.over = true;
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json runs = json::array(), contests = json::array();
        for (const auto& r : g_runs) runs.push_back({ { "id", r.id }, { "h", r.host }, { "k", r.hostKind }, { "p", r.post }, { "y", r.why }, { "w", r.week }, { "e", r.event }, { "f", r.from }, { "u", r.until }, { "b", r.base }, { "d", r.done }, { "m", r.more }, { "o", r.over }, { "pay", r.pay } });
        for (const auto& c : g_contests) {
            json es = json::array();
            for (const auto& e : c.entries) es.push_back({ e.who, e.post, e.text, e.cap, e.pic, e.about, e.id, e.at, e.likes, e.dislikes, e.hype });
            contests.push_back({ { "key", c.key }, { "id", c.id }, { "h", c.host }, { "k", c.hostKind }, { "t", c.theme }, { "p", c.post }, { "y", c.why }, { "pic", c.pic }, { "pa", c.picAbout }, { "pw", c.picWho }, { "w", c.week }, { "e", c.event }, { "x", c.extended }, { "f", c.from },
                { "u", c.until }, { "pay", c.pay }, { "n", c.postId }, { "es", es }, { "due", c.due }, { "asked", c.asked } });
        }
        json under = json::array(), plan = json::array(), shirk = json::array();   // 2.8.0
        for (const auto& u : g_under) under.push_back({ u.post, u.key, u.name, u.slot, u.first });
        for (const auto& d : g_plan) plan.push_back({ d.at, static_cast<int>(d.kind), d.week, d.host.name, d.host.kind, static_cast<int>(d.zeal), d.pay });
        for (const auto& x : g_shirk) shirk.push_back({ x.host, static_cast<int>(x.kind), x.week });
        json voices = json::object();   // 2.7.1
        for (const auto& [host, v] : g_voices) voices[host] = { { "d", v.day }, { "n", v.n }, { "l", v.last }, { "w", std::vector<std::string>(v.words.begin(), v.words.end()) } };
        return { { "runs", runs }, { "contests", contests }, { "under", under }, { "plan", plan }, { "shirk", shirk }, { "moods", g_moods }, { "voices", voices }, { "favour", g_favour }, { "champions", g_champions }, { "lately", g_lately }, { "hosts", g_hosts }, { "themes", std::vector<std::string>(g_themes.begin(), g_themes.end()) }, { "day", g_day }, { "week", g_week },
            { "serial", g_serial }, { "last", g_lastEvent }, { "next", g_nextEvent } };
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_runs.clear(), g_contests.clear(), g_favour.clear(), g_champions.clear(), g_lately.clear(), g_hosts.clear(), g_themes.clear(), g_stories.clear(), g_voices.clear(), g_lastHost.clear(), g_says.clear(), g_news.clear();
        g_under.clear(), g_answering.clear(), g_plan.clear(), g_shirk.clear(), g_moods.clear();
        g_day = g_week = -1, g_serial = 0, g_lastEvent = g_nextEvent = -1, g_busy = false, g_nextSlow = {}, g_changed = true;
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        try {
            for (const auto& j : a_j.value("runs", json::array())) {
                Run r;
                r.id = Util::JStr(j, "id"), r.host = Util::JStr(j, "h"), r.hostKind = Util::JStr(j, "k"), r.post = Util::JStr(j, "p"), r.why = Util::JStr(j, "y"), r.week = j.value("w", false), r.event = j.value("e", false), r.from = j.value("f", 0.0), r.until = j.value("u", 0.0);
                r.base = j.value("b", std::map<std::string, long>{}), r.done = j.value("d", std::vector<std::string>{}), r.more = j.value("m", json::object()), r.over = j.value("o", false), r.pay = j.value("pay", 1.0);
                Own(r);
                if (TaskOf(r)) g_runs.push_back(std::move(r));
            }
            for (const auto& j : a_j.value("contests", json::array())) {
                Contest c;
                c.key = Util::JStr(j, "key"), c.id = Util::JStr(j, "id"), c.host = Util::JStr(j, "h"), c.hostKind = Util::JStr(j, "k"), c.theme = Util::JStr(j, "t"), c.post = Util::JStr(j, "p"), c.why = Util::JStr(j, "y"), c.pic = Util::JStr(j, "pic"), c.picAbout = Util::JStr(j, "pa"), c.picWho = Util::JStr(j, "pw");
                c.week = j.value("w", false), c.event = j.value("e", false), c.extended = j.value("x", false), c.from = j.value("f", 0.0), c.until = j.value("u", 0.0), c.postId = j.value("n", 0u);
                c.due = j.value("due", std::vector<double>{}), c.asked = j.value("asked", std::set<std::string>{}), c.pay = j.value("pay", 1.0);
                Own(c);
                for (const auto& e : j.value("es", json::array())) {
                    if (e.is_array() && e.size() == 11) c.entries.push_back({ e[0].get<std::string>(), e[1].get<std::uint32_t>(), e[2].get<std::string>(), e[3].get<std::string>(), e[4].get<std::string>(), e[5].get<std::string>(), e[6].get<std::string>(), e[7].get<double>(), e[8].get<int>(), e[9].get<int>(), e[10].get<int>() });
                }
                if (!TaskOf(c)) continue;
                if (!c.postId) Later(c.host, c.post, "contest:" + c.key, 20, c.pic);   // saved before its announcement went out
                g_contests.push_back(std::move(c));
            }
            for (const auto& [host, j] : a_j.value("voices", json::object()).items()) {   // 2.7.1
                Voice v;
                v.day = j.value("d", -1), v.n = j.value("n", 0), v.last = j.value("l", -1.0);
                for (const auto& w : j.value("w", std::vector<std::string>{})) v.words.push_back(w);
                g_voices[host] = std::move(v);
            }
            for (const auto& u : a_j.value("under", json::array())) if (u.is_array() && u.size() == 5) g_under.push_back({ u[0].get<std::uint32_t>(), u[1].get<std::string>(), u[2].get<std::string>(), u[3].get<std::string>(), u[4].get<bool>() });
            for (const auto& d : a_j.value("plan", json::array())) if (d.is_array() && d.size() == 7) g_plan.push_back({ d[0].get<double>(), static_cast<Kind>(std::clamp(d[1].get<int>(), 0, 2)), d[2].get<bool>(), { d[3].get<std::string>(), d[4].get<std::string>() }, static_cast<Zeal>(std::clamp(d[5].get<int>(), 0, 2)), d[6].get<double>() });
            for (const auto& x : a_j.value("shirk", json::array())) if (x.is_array() && x.size() == 3) g_shirk.push_back({ x[0].get<std::string>(), static_cast<Kind>(std::clamp(x[1].get<int>(), 0, 2)), x[2].get<bool>() });
            g_moods = a_j.value("moods", std::map<std::string, double>{});
            g_favour = a_j.value("favour", std::map<std::string, std::map<std::string, int>>{});
            g_champions = a_j.value("champions", std::map<std::string, std::string>{});
            g_lately = a_j.value("lately", std::vector<std::string>{}), g_hosts = a_j.value("hosts", std::vector<std::string>{});
            for (const auto& t : a_j.value("themes", std::vector<std::string>{})) g_themes.push_back(t);
            g_day = a_j.value("day", -1), g_week = a_j.value("week", -1), g_serial = a_j.value("serial", 0), g_lastEvent = a_j.value("last", -1.0), g_nextEvent = a_j.value("next", -1.0);
        } catch (const std::exception& e) {
            logger::warn("Contests: part of the save could not be read: {}", e.what());
        }
        logger::info("Contests: {} quest(s) and event(s) and {} contest(s) read from the save", g_runs.size(), g_contests.size());
    }
}
