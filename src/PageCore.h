#pragma once
// Somebody's own SkyBook page in words (2.6.4), for a talk or a whisper: what stands on it, in numbers and names, so that
// they tell it as it is. The part without the game: tested on its own (tests/live/page.cpp).
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace PageCore
{
    using json = nlohmann::json;
    inline long N(const json& a_j, const char* a_key)
    {
        const auto it = a_j.is_object() ? a_j.find(a_key) : a_j.end();
        return a_j.is_object() && it != a_j.end() && it->is_number() ? static_cast<long>(it->get<double>()) : 0L;
    }
    inline std::string S(const json& a_j, const char* a_key)
    {
        if (!a_j.is_object()) return {};
        const auto it = a_j.find(a_key);
        return it != a_j.end() && it->is_string() ? it->get<std::string>() : std::string{};
    }
    inline const json& Sub(const json& a_j, const char* a_key)
    {
        static const json none;
        if (!a_j.is_object()) return none;
        const auto it = a_j.find(a_key);
        return it == a_j.end() ? none : *it;
    }
    inline std::string Some(long a_n, const char* a_one, const char* a_many) { return std::to_string(a_n) + " " + (a_n == 1 ? a_one : a_many); }
    inline std::string Cut(const std::string& a_text, std::size_t a_max)   // whole letters
    {
        if (a_text.size() <= a_max) return a_text;
        std::size_t n = a_max;
        while (n > 0 && (static_cast<unsigned char>(a_text[n]) & 0xC0) == 0x80) --n;
        return a_text.substr(0, n) + "...";
    }
    inline std::string Join(const std::vector<std::string>& a_all, const char* a_by = ", ")
    {
        std::string out;
        for (const auto& s : a_all) out += (out.empty() ? "" : a_by) + s;
        return out;
    }

    // a_p, each part only if there: {player, tier, tierName, score, badge, received {likes, dislikes, hype, likesToday, dislikesToday,
    // hypeToday}, friends {list, count, you}, work {role, place, town, employer, time, fortune}, deeds (Ledger::Page), champion,
    // curse {name, god, what}, at {share, place}, pictures {portraits, selfies, photos}, shorts [{title, views, likes}],
    // wall [{who, text, ago}], status, about, within (2.7.0: only for themselves: their aim, what they save for)}.
    inline std::string Tell(const json& a_p, std::size_t a_names = 24)
    {
        std::string out;
        const auto line = [&](const std::string& a_t) { if (!a_t.empty()) out += "- " + a_t + "\n"; };
        const auto you = S(a_p, "player");
        if (!S(a_p, "status").empty()) line("Status, in their own words: \"" + S(a_p, "status") + "\"");   // 2.7.0
        if (!S(a_p, "about").empty()) line("About, in their own words: \"" + S(a_p, "about") + "\"");
        line(S(a_p, "within"));
        if (const auto& f = Sub(a_p, "friends"); f.is_object()) {
            std::vector<std::string> names;
            for (const auto& n : Sub(f, "list")) if (n.is_string()) names.push_back(n.get<std::string>());
            if (const auto it = std::find(names.begin(), names.end(), you); it != names.end()) std::rotate(names.begin(), it, it + 1);   // the player first
            const auto count = static_cast<long>(names.size());
            std::string t = "Friends on SkyBook: " + (count ? std::to_string(count) : std::string("none yet"));
            if (count) {
                const auto shown = std::min(names.size(), a_names);
                t += " (" + Join({ names.begin(), names.begin() + static_cast<std::ptrdiff_t>(shown) });
                if (names.size() > shown) t += " and " + std::to_string(names.size() - shown) + " others";
                t += ")";
            }
            const auto rel = S(f, "you");
            if (rel == "sent") t += ". " + you + " has asked to be friends; not answered yet";
            else if (rel == "received") t += ". A friend request to " + you + " waits for an answer";
            line(t);
        }
        {
            std::vector<std::string> t;
            if (const long tier = N(a_p, "tier")) t.push_back("Flare " + std::to_string(tier) + (S(a_p, "tierName").empty() ? "" : " (" + S(a_p, "tierName") + ")"));
            if (a_p.contains("score")) t.push_back(std::to_string(N(a_p, "score")) + " renown and standing");
            if (!S(a_p, "badge").empty()) t.push_back("the badge of " + S(a_p, "badge"));
            if (!S(a_p, "champion").empty()) t.push_back("champion of " + S(a_p, "champion"));
            if (!t.empty()) line("Standing: " + Join(t));
        }
        if (const auto& r = Sub(a_p, "received"); r.is_object() && N(r, "likes") + N(r, "dislikes") + N(r, "hype") > 0) {
            std::string t = "What their posts got: " + Some(N(r, "likes"), "like", "likes") + ", " + Some(N(r, "dislikes"), "dislike", "dislikes") + ", " + std::to_string(N(r, "hype")) + " hype";
            if (N(r, "likesToday") + N(r, "dislikesToday") + N(r, "hypeToday") > 0)
                t += " (today " + std::to_string(N(r, "likesToday")) + ", " + std::to_string(N(r, "dislikesToday")) + " and " + std::to_string(N(r, "hypeToday")) + ")";
            line(t);
        }
        if (const auto& w = Sub(a_p, "work"); w.is_object() && !S(w, "role").empty()) {
            std::string t = "Work: " + S(w, "role");
            if (!S(w, "place").empty()) t += ", " + S(w, "place");
            if (!S(w, "town").empty() && S(w, "town") != S(w, "place")) t += ", " + S(w, "town");
            if (!S(w, "employer").empty()) t += ", for " + S(w, "employer");
            if (!S(w, "time").empty()) t += ", " + S(w, "time");
            if (!S(w, "fortune").empty()) t += "; business: " + S(w, "fortune");
            line(t);
        }
        if (const auto& d = Sub(a_p, "deeds"); d.is_object()) {
            // what is counted on their page, as it stands ("{n} selfies posted" -> "24 selfies posted")
            struct Deed { std::string text, name; long done, steps; };
            std::vector<Deed> have;
            for (const auto& l : Sub(d, "ladders")) {
                const long n = N(l, "have");
                auto what = S(l, "what");
                const auto at = what.find("{n}");
                if (n <= 0 || at == std::string::npos) continue;
                what.replace(at, 3, std::to_string(n));
                have.push_back({ what, S(l, "name"), N(l, "done"), static_cast<long>(Sub(l, "steps").size()) });
            }
            // the network's first: what people ask about; then the furthest
            static const std::vector<const char*> kFirst{ "posts written", "posts", "replies", "selfies", "photos", "memes", "shorts", "party chat", "faction chat" };
            const auto rank = [](const Deed& a_d) {
                for (std::size_t i = 0; i < kFirst.size(); ++i) if (a_d.text.find(kFirst[i]) != std::string::npos) return static_cast<long>(i) - 100;
                return -a_d.done;
            };
            std::stable_sort(have.begin(), have.end(), [&](const Deed& a, const Deed& b) { return rank(a) < rank(b); });
            std::vector<std::string> counted;
            for (const auto& h : have) if (counted.size() < 14) counted.push_back(h.text);
            if (!counted.empty()) line("Counted on the page: " + Join(counted));
            if (const long n = N(d, "count")) {
                std::string t = "Achievements: " + std::to_string(n);
                if (N(d, "place") > 0) t += ", place " + std::to_string(N(d, "place")) + " of " + std::to_string(N(d, "of")) + " in Skyrim";
                std::stable_sort(have.begin(), have.end(), [](const Deed& a, const Deed& b) { return a.done > b.done; });
                std::vector<std::string> best;
                for (const auto& h : have) if (best.size() < 5 && h.done > 0) best.push_back(h.name);
                for (const auto& s : Sub(d, "secrets")) if (best.size() < 7 && !S(s, "name").empty()) best.push_back(S(s, "name") + " (a secret)");
                if (!best.empty()) t += "; the best: " + Join(best);
                if (const auto firsts = Sub(d, "firsts").size()) t += "; the first in Skyrim to " + Some(static_cast<long>(firsts), "step", "steps");
                line(t);
            }
            if (const long s = N(d, "streak"); s > 1) line("Has posted " + std::to_string(s) + " days in a row");
        }
        if (const auto& p = Sub(a_p, "pictures"); p.is_object() && N(p, "portraits") + N(p, "selfies") + N(p, "photos") > 0)
            line("Pictures on the page now: " + Some(N(p, "portraits"), "portrait", "portraits") + ", " + Some(N(p, "selfies"), "selfie", "selfies") + ", " + Some(N(p, "photos"), "photo", "photos"));
        if (const auto& all = Sub(a_p, "shorts"); all.is_array() && !all.empty()) {
            std::vector<std::string> t;
            for (const auto& s : all) if (t.size() < 4) t.push_back("\"" + Cut(S(s, "title"), 60) + "\" with " + Some(N(s, "views"), "view", "views") + " and " + Some(N(s, "likes"), "like", "likes"));
            line("Shorts on SkyTube: " + std::to_string(all.size()) + " (" + Join(t, "; ") + (all.size() > t.size() ? "; ..." : "") + ")");
        }
        if (const auto& a = Sub(a_p, "at"); a.is_object() && !S(a, "share").empty())
            line("Who sees on the page where they are: " + std::string(S(a, "share") == "public" ? "everyone" : S(a, "share") == "friends" ? "friends only" : "nobody"));
        if (const auto& c = Sub(a_p, "curse"); c.is_object() && !S(c, "name").empty()) line("Under a curse of " + S(c, "god") + ": " + S(c, "name") + (S(c, "what").empty() ? "" : ". " + Cut(S(c, "what"), 160)));
        if (const auto& w = Sub(a_p, "wall"); w.is_array() && !w.empty()) {
            std::vector<std::string> t;
            for (const auto& x : w) {
                if (t.size() >= 3) break;
                const long ago = N(x, "ago");
                t.push_back(S(x, "who") + (ago <= 0 ? " today" : ago == 1 ? " yesterday" : " " + std::to_string(ago) + " days ago") + ": \"" + Cut(S(x, "text"), 140) + "\"");
            }
            line("Friends wrote on the page (" + Some(static_cast<long>(w.size()), "post", "posts") + "), the latest: " + Join(t, "; "));
        }
        return out;
    }

    // 2.6.5: the page in a line, for a talk that is about something else: enough not to be wrong about it.
    inline std::string Brief(const json& a_p)
    {
        std::vector<std::string> t;
        if (const auto& f = Sub(a_p, "friends"); f.is_object()) {
            const auto n = static_cast<long>(Sub(f, "list").is_array() ? Sub(f, "list").size() : 0);
            t.push_back(n ? Some(n, "friend", "friends") : std::string("no friends yet"));
        }
        if (const long tier = N(a_p, "tier")) t.push_back("Flare " + std::to_string(tier) + (S(a_p, "tierName").empty() ? "" : " (" + S(a_p, "tierName") + ")"));
        if (const long n = N(Sub(a_p, "deeds"), "count")) t.push_back(Some(n, "achievement", "achievements"));
        if (!S(a_p, "champion").empty()) t.push_back("champion of " + S(a_p, "champion"));
        if (!S(a_p, "status").empty()) t.push_back("status \"" + S(a_p, "status") + "\"");
        if (const auto& w = Sub(a_p, "work"); w.is_object() && !S(w, "role").empty()) t.push_back(S(w, "role") + (S(w, "place").empty() ? "" : ", " + S(w, "place")));
        if (const auto& c = Sub(a_p, "curse"); c.is_object() && !S(c, "name").empty()) t.push_back("cursed by " + S(c, "god") + " (" + S(c, "name") + ")");
        return (t.empty() ? std::string{} : "- " + Join(t) + "\n") + (S(a_p, "within").empty() ? std::string{} : "- " + S(a_p, "within") + "\n");
    }
    // Whether a talk is about a page: narrower than Asks, since "like", "work" or "page" are said all day.
    inline bool Talked(std::string a_text)
    {
        for (char& c : a_text) c = static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        for (const char* w : { "skybook", "your profile", "my profile", "'s profile", "your page", "my page", "'s page", "achievement", "renown", "your flare", "my flare", "flare level", "how many friends", "how many likes", "how many posts",
                 "how many selfies", "how many views", "how much hype", "your friends list", "friends on", "your badge", "your selfies", "your photos", "your pictures", "your shorts", "your posts", "followers", "your standing" })
            if (a_text.find(w) != std::string::npos) return true;
        return false;
    }

    // Whether a talk is about what stands on Skyrim.net's front page: the quests and contests of the day, who set them, who won.
    inline bool FrontPage(std::string a_text)
    {
        for (char& c : a_text) c = static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        for (const char* w : { "skyrim.net", "front page", "daily", "weekly", "quest of the", "network quest", "today's quest", "the challenge", "challenges", "contest", "hall of echoes", "message of the day", " host ", " host?", " host.", " host,", " hosts", " hosting", " hosted", "who won", "winner", "special event", "flare point" })
            if ((" " + a_text).find(w) != std::string::npos) return true;
        return false;
    }
    // Skyrim.net's front page in words. a_f: {games (Contests::ForPrompt), hall (Hall::Recent), today {divine, prince, divineSays, princeSays}}.
    inline std::string Front(const json& a_f)
    {
        std::string out;
        const auto one = [&](const json& a_q, const std::string& a_kind) {
            if (S(a_q, "what").empty()) return;
            out += "- " + S(a_q, "host") + "'s " + a_kind + ", " + S(a_q, "name") + ": " + Cut(S(a_q, "what"), 220);
            if (!S(a_q, "theme").empty()) out += ", on \"" + Cut(S(a_q, "theme"), 80) + "\"";
            if (!S(a_q, "until").empty()) out += ", " + S(a_q, "until");
            std::vector<std::string> who;
            for (const char* k : { "first", "in" }) for (const auto& n : Sub(a_q, k)) if (n.is_string() && who.size() < 6) who.push_back(n.get<std::string>());
            if (!who.empty()) out += (Sub(a_q, "in").is_array() ? ". In it so far: " : ". Done by ") + Join(who);
            out += "\n";
        };
        const auto& g = Sub(a_f, "games");
        for (const auto& q : Sub(g, "quests")) one(q, q.is_object() && q.value("week", false) ? "quest of the week" : "quest of the day");
        for (const auto& c : Sub(g, "contests")) one(c, "contest");
        if (Sub(g, "event").is_object()) one(Sub(g, "event"), "special event");
        for (const auto& m : Sub(g, "mine")) if (!S(m, "text").empty()) out += "- " + S(m, "who") + " has " + S(m, "text") + "\n";
        std::vector<std::string> won;
        for (const auto& h : Sub(a_f, "hall")) if (won.size() < 3) won.push_back(S(h, "name") + ": " + S(h, "who") + " (" + S(h, "code") + ")");
        if (!won.empty()) out += "- Latest winners in the Hall of Echoes: " + Join(won, "; ") + "\n";
        const auto& t = Sub(a_f, "today");
        for (const auto& [who, says] : { std::pair{ "divine", "divineSays" }, std::pair{ "prince", "princeSays" } })
            if (!S(t, says).empty()) out += "- Message of the day by " + S(t, who) + ": \"" + Cut(S(t, says), 220) + "\"\n";
        return out;
    }

    // Whether a message in World asks for something that stands on a page.
    inline bool Asks(std::string a_text)
    {
        for (char& c : a_text) c = static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        for (const char* w : { "skybook", "profile", "page", "friend", "like", "hype", "selfie", "photo", "picture", "achievement", "flare", "renown", "rank", "how many", "how much", "short", "views", "badge", "champion", "work", "job", "posts" })
            if (a_text.find(w) != std::string::npos) return true;
        return false;
    }
}
