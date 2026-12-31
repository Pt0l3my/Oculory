#include "Oculory.h"
#include "CurseCore.h"

#include <map>

// The gods' curses (2.4.0): who is cursed, with what, by whom, why and until when. What a curse does to somebody's words
// is CurseCore.h's; what is seen, heard or happens to them in the world is CurseShow.cpp's; who gets one is up to the
// gods on duty (Moderators.cpp), or to you in the menu.
//  - One at a time each. A day by the game's clock (mdHours), sooner after an apology.
//  - Nothing of it is written into the game's own records: only this list is kept with the save (Oculory's co-save), and
//    everything seen is put on again from it after a load. Without Oculory nothing is left of a curse.
//  - Never children, nor the gods. You only with mdYou. Somebody with a part in a running quest gets those that change
//    words, pages or looks (Allowed).
// Any thread unless said; a mutex of its own, a leaf: World chat calls in with its lock held, nothing here calls out
// while holding ours.

namespace
{
    using namespace CurseCore;
    struct Laid
    {
        std::string name, id, god, why;
        double from = 0, until = 0;   // days
        bool worse = false;
        int posts = 0;                // since it began: more arrows in the target, a halo slips
        std::string last;             // their last post as they meant it (Again)
        double said = 0;              // when it was last repeated, or their offers got cheaper
        bool sorry = false;           // an apology has shortened it once
    };
    std::mutex g_mx;
    std::map<std::string, Laid> g_laid;          // small letters; "" you
    std::map<std::string, double> g_caught;      // a sneeze caught from somebody: until
    std::map<std::string, bool> g_role;          // who has a part in a running quest, as last looked at on the game thread
    std::set<std::string> g_child;
    std::string g_before, g_beforeWho;           // the last two posts' words, for Other Words
    std::string g_before2;
    Rng g_rng{ std::random_device{}() };

    double Days()
    {
        auto* cal = RE::Calendar::GetSingleton();
        return cal ? static_cast<double>(cal->GetDaysPassed()) : 0.0;
    }
    std::string Key(const std::string& a_name)
    {
        const auto k = Util::Lower(Util::Trim(a_name));
        return k == Util::Lower(Util::PlayerName()) ? std::string{} : k;
    }
    bool Flag(const char* a_key, bool a_default)
    {
        const auto v = Config::Get(a_key);
        return v.is_boolean() ? v.get<bool>() : a_default;
    }
    std::string Which()   // mdCurses: off, looks, all
    {
        const auto v = Config::Get("mdCurses");
        return v.is_string() ? Util::Lower(v.get<std::string>()) : std::string("all");
    }
    bool Physical(const Curse& a_c, bool a_worse)   // it moves them: only in a safe moment, and not somebody with a part in a quest
    {
        const std::string_view id = a_c.id;
        return a_c.kind == Kind::Body || a_c.kind == Kind::Animal || (a_worse && *a_c.worse && (a_c.kind == Kind::Looks || a_c.kind == Kind::Sound || id == "achoo" || id == "nodding-off"));
    }
    json Tell(const Laid& a_l, const Curse& a_c, double a_now)
    {
        return { { "id", a_l.id }, { "name", a_c.name }, { "god", a_l.god }, { "kind", KindName(a_c.kind) }, { "what", a_l.worse && *a_c.worse ? std::string(a_c.what) + ". " + a_c.worse : std::string(a_c.what) }, { "why", a_l.why }, { "worse", a_l.worse && *a_c.worse },
            { "posts", a_l.posts }, { "hours", static_cast<int>(std::max(0.0, (a_now - a_l.from) * 24)) }, { "left", static_cast<int>(std::ceil(std::max(0.0, (a_l.until - a_now) * 24))) } };
    }
}

namespace Curses
{
    bool On() { return Flag("mdOn", true) && Which() != "off"; }

    // Whether somebody may have this one; "" yes, else why not.
    std::string Refused(const std::string& a_name, const std::string& a_id)
    {
        const auto* c = Find(a_id);
        if (!c) return "there is no such curse";
        const auto which = Which();
        if (which == "off") return "curses are switched off";
        const auto k = Key(a_name);
        if (which == "looks" && Physical(*c, false)) return "only curses on words, pages and looks are switched on";
        if (k.empty()) return Flag("mdYou", false) ? "" : "curses on you are switched off";
        for (const auto& b : kBook) {
            if (Util::Lower(b.god) == k) return "a god";
        }
        for (const char* extra : { "shor", "sithis", "magnus", "auri-el", "y'ffre", "phynaster", "ithelia", "night mother" }) {
            if (k == extra) return "a god";
        }
        std::scoped_lock lock(g_mx);
        if (g_child.contains(k)) return "a child";
        if (Physical(*c, false)) {
            const auto it = g_role.find(k);
            if (it == g_role.end()) return "nothing is known of them yet";
            if (it->second) return "they have a part in a quest";
        }
        return {};
    }

    std::vector<std::string> ForGod(const std::string& a_god, const std::string& a_name)   // what this god may lay on them
    {
        std::vector<std::string> out;
        for (const auto& c : kBook) {
            if (Util::Lower(c.god) == Util::Lower(a_god) && Refused(a_name, c.id).empty()) out.push_back(c.id);
        }
        // 2.8.3: every Divine and Daedric Prince has moderator rights; deities without bespoke entries fall back to general curses
        if (out.empty()) {
            for (const auto& c : kBook) {
                if ((c.kind == Kind::Chat || c.kind == Kind::Looks || c.kind == Kind::Page) && Refused(a_name, c.id).empty()) {
                    out.push_back(c.id);
                    if (out.size() >= 3) break;
                }
            }
        }
        return out;
    }
    std::string What(const std::string& a_id)
    {
        const auto* c = Find(a_id);
        return c ? std::string(c->name) + ": " + c->what : std::string{};
    }

    std::string Lay(const std::string& a_name, const std::string& a_id, const std::string& a_why)
    {
        if (auto why = Refused(a_name, a_id); !why.empty()) {
            logger::info("Curses: {} does not get '{}': {}", a_name, a_id, why);
            return why;
        }
        const auto* c = Find(a_id);
        const auto k = Key(a_name);
        const auto name = k.empty() ? Util::PlayerName() : a_name;
        const auto hours = Config::Get("mdHours");
        const double now = Days(), span = std::clamp(hours.is_number() ? hours.get<double>() : 24.0, 1.0, 168.0) / 24.0;
        bool worse = false, first = true;
        {
            std::scoped_lock lock(g_mx);
            auto it = g_laid.find(k);
            const bool role = !k.empty() && (!g_role.contains(k) || g_role[k]);
            if (it != g_laid.end() && it->second.until > now) {
                first = false;
                const auto* had = Find(it->second.id);
                // again while cursed: what they have gets worse, if it can and they may have that; else the new one takes its place
                if (had && *had->worse && !it->second.worse && !(role && Physical(*had, true)) && !(Which() == "looks" && Physical(*had, true))) {
                    it->second.worse = worse = true;
                    it->second.until = now + span;
                    it->second.why = a_why;
                    c = had;
                }
            }
            if (!worse) g_laid[k] = Laid{ name, a_id, c->god, a_why, now, now + span };
        }
        logger::info("Curses: {} {} '{}' ({}) for {:.0f} hours: {}", name, worse ? "gets it worse:" : "is cursed with", c->name, c->god, span * 24, a_why);
        const std::string what = worse ? c->worse : c->what;
        Activity::Note(name, "was cursed by " + std::string(c->god) + (worse ? " again, worse: " : ": ") + c->name + " (" + what + ")");
        OcEvents::NoteNamed(k.empty() ? std::string{} : name, "curse", std::string(c->god) + (first ? " has cursed " : " has cursed again ") + name + " for how they behaved on the resonance network (" + a_why + "). The curse is called " + c->name + ". " + what + ". It lasts a day.");
        if (k.empty()) Chat::System(std::string(c->god) + " has cursed you: " + c->name + ". " + what + ".");
        WorldChat::PushPage();
        return {};
    }

    bool Lift(const std::string& a_name, const std::string& a_how)
    {
        Laid was;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_laid.find(Key(a_name));
            if (it == g_laid.end()) return false;
            was = it->second;
            g_laid.erase(it);
        }
        const auto* c = Find(was.id);
        logger::info("Curses: {} is rid of '{}' ({})", was.name, was.id, a_how);
        const bool you = Key(a_name).empty();
        if (c) OcEvents::NoteNamed(you ? std::string{} : was.name, "curse", std::string(c->god) + "'s curse on " + was.name + " (" + c->name + ") is over: " + a_how + ".");
        if (you && c) Chat::System(std::string(c->name) + " is over: " + a_how + ".");
        WorldChat::PushPage();
        return true;
    }
    void LiftAll(const std::string& a_how)
    {
        std::vector<std::string> all;
        {
            std::scoped_lock lock(g_mx);
            for (const auto& [k, l] : g_laid) all.push_back(l.name);
        }
        for (const auto& n : all) Lift(n, a_how);
    }

    std::string Id(const std::string& a_name)
    {
        if (!On()) return {};
        std::scoped_lock lock(g_mx);
        const auto it = g_laid.find(Key(a_name));
        return it == g_laid.end() || it->second.until <= Days() ? std::string{} : it->second.id;
    }
    std::vector<State> All()
    {
        std::vector<State> out;
        if (!On()) return out;
        const double now = Days();
        std::scoped_lock lock(g_mx);
        for (const auto& [k, l] : g_laid) {
            if (l.until > now) out.push_back({ l.name, l.id, k.empty(), l.worse, static_cast<float>((now - l.from) * 24), static_cast<float>((l.until - now) * 24), l.posts });
        }
        return out;
    }
    json Mark(const std::string& a_name)   // for the pages; null without one
    {
        if (!On()) return nullptr;
        std::scoped_lock lock(g_mx);
        const auto it = g_laid.find(Key(a_name));
        const auto* c = it == g_laid.end() || it->second.until <= Days() ? nullptr : Find(it->second.id);
        return c ? Tell(it->second, *c, Days()) : json(nullptr);
    }
    // What becomes of a post: held back for a time (days from now, 0 not), and its words. a_raw: exactly what they wrote.
    double HoldFor(const std::string& a_name)
    {
        const auto id = Id(a_name);
        if (id == "late") return 1.0 / 24;
        if (id != "dusk-and-dawn") return 0;
        const double now = Days(), hour = (now - std::floor(now)) * 24;   // sunset at seven; those written in the evening go out at dawn, at six
        return hour < 6 ? (6 - hour) / 24 : hour < 19 ? (19 - hour) / 24 : (30 - hour) / 24;
    }
    std::string Speak(const std::string& a_name, const std::string& a_text, bool a_reply)
    {
        if (a_text.empty() || !On()) return a_text;
        const double now = Days();
        std::scoped_lock lock(g_mx);
        const auto k = Key(a_name);
        const auto it = g_laid.find(k);
        const bool cursed = it != g_laid.end() && it->second.until > now;
        std::string id = cursed ? it->second.id : std::string{};
        if (!cursed) {
            const auto s = g_caught.find(k);
            if (s == g_caught.end() || s->second <= now) return a_text;
            id = "achoo";
        }
        Speaker who{ a_name, g_beforeWho == k ? g_before2 : g_before, cursed ? static_cast<int>((now - it->second.from) * 24) : 0, 1, a_reply };
        for (const char c : k) who.seed = who.seed * 31 + static_cast<unsigned char>(c);
        if (id == "with-love" && !a_reply) return a_text;
        if (cursed) ++it->second.posts, it->second.last = a_text;
        return CurseCore::Speak(id, a_text, who, g_rng);
    }
    // After a post is out: the line that follows it {who, text} (""), and what the next one's Other Words are.
    std::pair<std::string, std::string> Posted(const std::string& a_name, const std::string& a_text, const std::string& a_answers)
    {
        const auto id = Id(a_name);
        const double now = Days();
        std::scoped_lock lock(g_mx);
        const auto k = Key(a_name);
        if (g_beforeWho != k) g_before2 = g_before;
        g_before = a_text, g_beforeWho = k;
        if (!a_answers.empty() && Key(a_answers) != k) {   // it answers somebody who sneezes
            const auto it = g_laid.find(Key(a_answers));
            if (it != g_laid.end() && it->second.until > now && it->second.id == "catching" && (!k.empty() || Flag("mdYou", false))) g_caught[k] = now + 1.0 / 24;
        }
        if (id.empty() || (id == "overdue" && Pick(g_rng, 3))) return {};
        return After(id, a_name, g_rng);
    }
    // Who says their last post again now (Again), and whose offers get cheaper (Haggles Against Themselves). Once each when due.
    std::vector<std::pair<std::string, std::string>> Again()
    {
        std::vector<std::pair<std::string, std::string>> out;
        const double now = Days();
        std::scoped_lock lock(g_mx);
        for (auto& [k, l] : g_laid) {
            if (l.id != "again" || l.last.empty() || l.until <= now) continue;
            if (l.said <= 0 || l.said > now) l.said = now;
            if (now - l.said >= 1.0 / 24) l.said = now, out.emplace_back(k.empty() ? Util::PlayerName() : l.name, l.last);
        }
        return out;
    }

    // Somebody cursed says sorry, in their own words (before the curse is on them): once it helps, a lot when a third is served.
    std::string Sorry(const std::string& a_name, const std::string& a_text)   // "": nothing; "over" or "shorter", with the god in a_god
    {
        const auto low = Util::Lower(a_text);
        bool sorry = false;
        for (const char* w : { "sorry", "apolog", "forgive", "my fault", "i was wrong", "mercy", "won't happen again", "i take it back" }) sorry = sorry || low.find(w) != std::string::npos;
        if (!sorry || !On()) return {};
        bool over = false;
        {
            std::scoped_lock lock(g_mx);
            const auto it = g_laid.find(Key(a_name));
            const double now = Days();
            if (it == g_laid.end() || it->second.until <= now || it->second.sorry) return {};
            auto& l = it->second;
            l.sorry = true;
            over = now - l.from >= (l.until - l.from) / 3;
            if (!over) l.until = now + (l.until - now) / 2;
        }
        if (over) Lift(a_name, "an apology was accepted");
        else logger::info("Curses: {}'s apology halves what is left", a_name), WorldChat::PushPage();
        return over ? "over" : "shorter";
    }

    // Game thread, every few seconds: those whose time is over, and who may have what.
    void Tick()
    {
        const double now = Days();
        std::vector<std::string> over;
        std::map<std::string, bool> role;
        std::set<std::string> child;
        static std::chrono::steady_clock::time_point s_next{};
        const bool look = std::chrono::steady_clock::now() >= s_next;
        if (look && On()) {
            s_next = std::chrono::steady_clock::now() + std::chrono::seconds(30);
            for (const auto& w : WorldChat::Walkers()) {
                auto* npc = w.base ? RE::TESForm::LookupByID<RE::TESNPC>(w.base) : nullptr;
                auto* actor = w.ref ? RE::TESForm::LookupByID<RE::Actor>(w.ref) : npc && npc->IsUnique() ? npc->GetUniqueActor() : nullptr;
                const auto k = Util::Lower(w.name);
                if (npc && npc->race && npc->race->IsChildRace()) child.insert(k);
                if (actor && actor->IsChild()) child.insert(k);
                role[k] = !actor || CurseShow::QuestRole(actor) || (npc && (npc->IsEssential() || npc->IsProtected()) && !actor->IsPlayerTeammate());
            }
        }
        {
            std::scoped_lock lock(g_mx);
            if (!role.empty()) g_role = std::move(role), g_child = std::move(child);
            for (const auto& [k, l] : g_laid) {
                if (l.until <= now || now < l.from - 0.01) over.push_back(l.name);   // before it began: an older save's clock
            }
            std::erase_if(g_caught, [&](const auto& c) { return c.second <= now; });
        }
        for (const auto& n : over) Lift(n, "its time was up");
    }

    json Book()   // every curse, for the page
    {
        json out = json::array();
        for (const auto& c : kBook) out.push_back({ { "id", c.id }, { "god", c.god }, { "name", c.name }, { "kind", KindName(c.kind) }, { "what", c.what }, { "worse", c.worse } });
        return out;
    }
    json List()   // who has one now
    {
        json out = json::array();
        for (const auto& s : All()) {
            auto m = Mark(s.name);
            if (!m.is_object()) continue;
            m["who"] = s.name;
            out.push_back(std::move(m));
        }
        return out;
    }
    json Save()
    {
        std::scoped_lock lock(g_mx);
        json out = json::array();
        for (const auto& [k, l] : g_laid) out.push_back({ { "k", k }, { "n", l.name }, { "id", l.id }, { "why", l.why }, { "from", l.from }, { "until", l.until }, { "worse", l.worse }, { "posts", l.posts }, { "last", l.last }, { "sorry", l.sorry } });
        return out;
    }
    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_laid.clear(), g_caught.clear(), g_before.clear(), g_before2.clear(), g_beforeWho.clear();
    }
    void Load(const json& a_j)
    {
        Clear();
        if (!a_j.is_array()) return;
        std::scoped_lock lock(g_mx);
        for (const auto& j : a_j) {
            const auto id = j.value("id", std::string{});
            const auto* c = Find(id);
            if (!c) continue;
            Laid l{ j.value("n", std::string{}), id, c->god, j.value("why", std::string{}), j.value("from", 0.0), j.value("until", 0.0), j.value("worse", false), j.value("posts", 0), j.value("last", std::string{}) };
            l.sorry = j.value("sorry", false);
            g_laid[j.value("k", Util::Lower(l.name))] = std::move(l);
        }
    }
}
