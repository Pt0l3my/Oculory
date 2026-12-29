#include "Oculory.h"
#include "ModCore.h"

// The moderators (2.4.0): the gods who keep the network look after World chat: each game day a Divine and a Daedric Prince
// are on duty. ModCore.h says what is taken up (the same post over and over, one person hounded); Whereabouts finds
// somebody given away; anybody can be reported, by you (the menu on a name, /report) or by whoever is hounded.
// A case goes to the one on duty at their next turn to speak: the model writes what they say, true to who they are, and
// ends with a verdict: nothing, a warning, a curse of theirs or a silence. ModCore::Ladder keeps that in bounds (light:
// a warning first, silence only the third time in a week). Nobody is ever banned. Without a model, or with the gods'
// remarks switched off, the ladder alone decides and a few ready words are posted.
// Any thread unless said; a mutex of its own, held for nothing but its own lists.

namespace
{
    using Clock = std::chrono::steady_clock;
    struct Case
    {
        std::string kind, who, about, by;       // who: as spelt ("" never; you by name); by: who reported it, "" the watch
        std::vector<std::string> lines;
        std::string text;                       // what it is, in a sentence, for the god
        Clock::time_point at = Clock::now();
        std::string god;                        // given to
        Clock::time_point given{};
    };
    struct Entry { int day = 0; std::string god, who, what, why; };   // what: warning, curse: <name>, silence, nothing, apology
    std::mutex g_mx;
    ModCore::Watch g_watch;
    std::deque<Case> g_cases;
    std::deque<Entry> g_log;
    std::map<std::string, std::vector<int>> g_before;    // small letters ("" you): the days they were told off
    std::map<std::string, double> g_silent;              // until
    std::map<std::string, Clock::time_point> g_last;     // when a case about them was last opened
    std::mt19937 g_rng{ std::random_device{}() };

    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    std::string Key(const std::string& a_name)
    {
        const auto k = Util::Lower(Util::Trim(a_name));
        return k == Util::Lower(Util::PlayerName()) ? std::string{} : k;
    }
    std::string Spelt(const std::string& a_name) { return a_name.empty() ? Util::PlayerName() : a_name; }
    bool God(const std::string& a_name)
    {
        const auto k = Util::Lower(a_name);
        return std::any_of(ModCore::kPrinces.begin(), ModCore::kPrinces.end(), [&](const char* g) { return Util::Lower(g) == k; }) || std::any_of(ModCore::kDivines.begin(), ModCore::kDivines.end(), [&](const char* g) { return Util::Lower(g) == k; });
    }
    int Before(const std::string& a_key)   // g_mx held: how often within a week
    {
        const int today = static_cast<int>(Days());
        auto& d = g_before[a_key];
        std::erase_if(d, [&](int x) { return today - x > 7 || x > today; });
        return static_cast<int>(d.size());
    }
    void Write(const Entry& a_e)
    {
        std::scoped_lock lock(g_mx);
        g_log.push_back(a_e);
        while (g_log.size() > 80) g_log.pop_front();
    }
    // The verdict done. Game thread (a curse looks at who they are).
    void Do(const std::string& a_god, const Case& a_c, std::string a_what, const std::string& a_curse)
    {
        const auto key = Key(a_c.who);
        if (a_what == "silence" && key.empty() && !Flag("mdYou", false)) a_what = "warning";
        std::string done = a_what;
        if (a_what == "curse") {
            auto can = Curses::ForGod(a_god, a_c.who);
            auto id = std::find(can.begin(), can.end(), a_curse) != can.end() ? a_curse : can.empty() ? std::string{} : can[g_rng() % can.size()];
            if (id.empty() || !Curses::Lay(a_c.who, id, a_c.text).empty()) done = "warning";
            else done = "curse: " + Curses::What(id).substr(0, Curses::What(id).find(':'));
        } else if (a_what == "silence") {
            std::scoped_lock lock(g_mx);
            g_silent[key] = Days() + 3.0 / 24;
        }
        if (a_what != "nothing") {
            std::scoped_lock lock(g_mx);
            g_before[key].push_back(static_cast<int>(Days()));
        }
        logger::info("Moderators: {} on {} ({}): {}", a_god, a_c.who, a_c.kind, done);
        Write({ static_cast<int>(Days()), a_god, a_c.who, done, a_c.text });
        if (done == "warning" || done == "silence") {
            const auto text = a_god + (done == "silence" ? " has silenced " : " has warned ") + Spelt(a_c.who) + " on the resonance network" + (done == "silence" ? " for three hours: " : ": ") + a_c.text;
            OcEvents::NoteNamed(key.empty() ? std::string{} : a_c.who, "curse", text);
        }
        if (key.empty() && done == "silence") Chat::System(a_god + " has silenced you in World for three hours.");
        WorldChat::PushPage();
    }
    std::string Because(const Case& a_c)
    {
        if (a_c.kind == "spam") return a_c.who + " keeps posting the same thing over and over";
        if (a_c.kind == "cruelty") return a_c.who + " keeps coming back to " + Spelt(a_c.about) + " only to hurt them";
        return a_c.text;
    }
    void Open(Case a_c)
    {
        if (!Moderators::On() || God(a_c.who)) return;
        const auto key = Key(a_c.who);
        std::scoped_lock lock(g_mx);
        const auto now = Clock::now();
        if (const auto it = g_last.find(key); it != g_last.end() && now - it->second < std::chrono::minutes(a_c.kind == "report" ? 1 : 6)) return;
        if (g_cases.size() >= 5 || std::any_of(g_cases.begin(), g_cases.end(), [&](const Case& c) { return Key(c.who) == key; })) return;
        g_last[key] = now;
        a_c.text = Because(a_c);
        logger::info("Moderators: taken up: {}", a_c.text);
        g_cases.push_back(std::move(a_c));
    }
}

namespace Moderators
{
    bool On() { return Flag("mdOn", true); }
    std::pair<std::string, std::string> Duty() { return ModCore::Duty(static_cast<int>(Days())); }

    void Read(const std::string& a_name, const std::string& a_text, const std::string& a_to)
    {
        if (!On() || a_text.empty() || God(a_name)) return;
        std::optional<ModCore::Found> f;
        {
            std::scoped_lock lock(g_mx);
            f = g_watch.Read({ Key(a_name), a_text, a_to.empty() ? std::string("-") : Key(a_to), std::chrono::duration<double>(Clock::now().time_since_epoch()).count() }, Flag("mdStrict", false));
        }
        if (!f || f->about == "-") {
            if (f) f->about.clear();
            if (!f || f->kind == "cruelty") return;
        }
        Case c{ f->kind, Spelt(a_name), a_to, f->kind == "cruelty" ? Spelt(a_to) : std::string{}, f->lines };
        Open(std::move(c));
    }
    void GaveAway(const std::string& a_name, const std::string& a_whom, const std::string& a_share, const std::string& a_line)
    {
        Case c{ "doxxing", Spelt(a_name), a_whom, "", { a_line } };
        c.text = c.who + " told the whole channel where " + a_whom + " is, though " + a_whom + " shows that to " + (a_share == "friends" ? "friends only" : "nobody") + ". That is doxxing";
        Open(std::move(c));
    }
    std::string Report(const std::string& a_name, const std::string& a_why)   // by you; what to tell you
    {
        if (!On()) return "Nobody moderates World chat (the menu: World chat > The moderators).";
        if (Key(a_name).empty()) return "You can't report yourself. The gods appreciate the thought.";
        if (God(a_name)) return a_name + " has been told, and is amused.";
        Case c{ "report", a_name, "", Util::PlayerName(), {} };
        {
            std::scoped_lock lock(g_mx);
            c.lines = g_watch.Lately(Key(a_name), 5);
            if (const auto it = g_last.find(Key(a_name)); it != g_last.end() && Clock::now() - it->second < std::chrono::minutes(1)) return a_name + " has only just been looked at.";
        }
        if (c.lines.empty()) return a_name + " has written nothing lately that anyone could look at.";
        c.text = Util::PlayerName() + " has reported " + a_name + (a_why.empty() ? std::string{} : ": " + Util::Utf8Prefix(a_why, 160));
        Open(std::move(c));
        const auto [divine, prince] = Duty();
        return "Reported. " + divine + " or " + prince + " will look at what " + a_name + " wrote.";
    }

    bool Waiting()
    {
        std::scoped_lock lock(g_mx);
        return std::any_of(g_cases.begin(), g_cases.end(), [](const Case& c) { return c.god.empty(); });
    }
    // The next case, for a god who speaks now (World chat's divine turn), or nothing. World chat's lock may be held.
    std::optional<json> Next()
    {
        const auto [divine, prince] = Duty();
        json ad;
        std::string god, who;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [](const Case& c) { return c.god.empty(); });
            if (it == g_cases.end()) return std::nullopt;
            it->god = god = g_rng() % 2 ? divine : prince, it->given = Clock::now();
            who = it->who;
            json lines = json::array();
            for (std::size_t i = it->lines.size() > 5 ? it->lines.size() - 5 : 0; i < it->lines.size(); ++i) lines.push_back(Util::Utf8Prefix(it->lines[i], 200));
            ad = { { "god", god }, { "target", it->who }, { "self", false }, { "reprimand", true }, { "kind", it->kind }, { "deed", it->text + (it->kind == "report" ? "" : ", and those who keep the network do not allow it.") }, { "lines", lines }, { "before", Before(Key(it->who)) }, { "grave", it->kind == "doxxing" }, { "reporter", it->by } };
        }
        json can = json::array();
        if (ad.value("grave", false) || ad.value("before", 0) > 0)   // a first time ends with a warning: no curse to promise
            for (const auto& id : Curses::ForGod(god, who)) can.push_back({ { "id", id }, { "what", Curses::What(id) } });
        ad["can"] = can;
        return std::optional<json>(std::in_place, std::move(ad));
    }
    // The god has answered: the verdict is taken off the text and done. Any thread.
    void Decide(const json& a_ad, std::string& a_text)
    {
        std::vector<std::string> can;
        for (const auto& c : a_ad.value("can", json::array())) can.push_back(Util::JStr(c, "id"));
        const auto v = ModCore::Read(a_text, can);
        const auto god = Util::JStr(a_ad, "god"), who = Util::JStr(a_ad, "target");
        Case c;
        {
            std::scoped_lock lock(g_mx);
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [&](const Case& x) { return x.who == who && x.god == god; });
            if (it == g_cases.end()) return;
            c = *it;
            g_cases.erase(it);
        }
        const auto what = ModCore::Ladder(v.what, a_ad.value("before", 0), a_ad.value("grave", false), !can.empty());
        Util::RunOnGameThread([god, c, what, curse = v.curse]() { Do(god, c, what, curse); });
    }

    bool Silenced(const std::string& a_name)
    {
        if (!On()) return false;
        std::scoped_lock lock(g_mx);
        const auto it = g_silent.find(Key(a_name));
        return it != g_silent.end() && it->second > Days();
    }
    void Pardoned(const std::string& a_name, const std::string& a_god, bool a_over)
    {
        Write({ static_cast<int>(Days()), a_god, Spelt(a_name), "apology", a_over ? "The curse is over." : "What is left of the curse is halved." });
    }

    // Game thread, about once a second: cases nobody spoke about (no model, the gods' remarks off): settled with ready words.
    void Tick(bool a_godsSpeak)
    {
        std::optional<Case> c;
        {
            std::scoped_lock lock(g_mx);
            const auto now = Clock::now();
            for (auto& x : g_cases) {
                if (!x.god.empty() && now - x.given > std::chrono::minutes(4)) x.god.clear(), x.at = now - std::chrono::minutes(10);   // the turn came to nothing
            }
            const auto it = std::find_if(g_cases.begin(), g_cases.end(), [&](const Case& x) { return x.god.empty() && now - x.at > (a_godsSpeak ? std::chrono::seconds(400) : std::chrono::seconds(20)); });
            if (it != g_cases.end()) c = *it, g_cases.erase(it);
            std::erase_if(g_silent, [&](const auto& s) { return s.second <= Days(); });
        }
        if (!c) return;
        const auto [divine, prince] = Duty();
        const auto god = g_rng() % 2 ? divine : prince;
        int before = 0;
        {
            std::scoped_lock lock(g_mx);
            before = Before(Key(c->who));
        }
        if (c->kind == "report") {   // nobody judges a report without reading it: noted, no more
            Write({ static_cast<int>(Days()), god, c->who, "nothing", c->text });
            return;
        }
        const auto what = ModCore::Ladder("", before, c->kind == "doxxing", !Curses::ForGod(god, c->who).empty());
        static constexpr const char* kWarn[] = { "%w. Enough. I keep this network, and I am watching.", "I have read it all, %w, and once was too often. Stop.", "%w, there is one rule about this, and you have found it. Do not find it again." };
        static constexpr const char* kCurse[] = { "%w was warned. Now %w is cursed. I trust everyone will enjoy it more than %w does.", "Words did not help, %w. Perhaps this will.", "So be it, %w. A day of this, and then we speak again." };
        static constexpr const char* kSilence[] = { "Three hours of silence, %w. Listen to how pleasant it is." };
        std::string text = what == "curse" ? kCurse[g_rng() % 3] : what == "silence" ? kSilence[0] : kWarn[g_rng() % 3];
        for (std::size_t at; (at = text.find("%w")) != std::string::npos;) text.replace(at, 2, c->who);
        WorldChat::SaysNow(god, text);
        Do(god, *c, what, {});
    }

    json Page()
    {
        const auto [divine, prince] = Duty();
        json log = json::array(), silent = json::array();
        const int today = static_cast<int>(Days());
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_log.rbegin(); it != g_log.rend(); ++it) log.push_back({ { "ago", std::max(0, today - it->day) }, { "god", it->god }, { "who", it->who }, { "what", it->what }, { "why", it->why } });
            for (const auto& [k, u] : g_silent) {
                if (u > Days()) silent.push_back({ { "who", k.empty() ? Util::PlayerName() : k }, { "hours", static_cast<int>(std::ceil((u - Days()) * 24)) } });
            }
        }
        return { { "on", On() }, { "divine", divine }, { "prince", prince }, { "log", log }, { "silent", silent }, { "cursed", Curses::List() }, { "book", Curses::Book() } };
    }
    json Save()
    {
        std::scoped_lock lock(g_mx);
        json log = json::array();
        for (const auto& e : g_log) log.push_back({ { "d", e.day }, { "g", e.god }, { "w", e.who }, { "v", e.what }, { "y", e.why } });
        return { { "log", log }, { "before", g_before }, { "silent", g_silent } };
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_watch.Clear(), g_cases.clear(), g_log.clear(), g_before.clear(), g_silent.clear(), g_last.clear();
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_object()) return;
        std::scoped_lock lock(g_mx);
        for (const auto& e : a_j.value("log", json::array())) g_log.push_back({ e.value("d", 0), e.value("g", std::string{}), e.value("w", std::string{}), e.value("v", std::string{}), e.value("y", std::string{}) });
        try {
            g_before = a_j.value("before", json::object()).get<std::map<std::string, std::vector<int>>>();
            g_silent = a_j.value("silent", json::object()).get<std::map<std::string, double>>();
        } catch (...) {}
    }
}
