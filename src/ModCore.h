#pragma once
// The moderators (2.4.0), the part without the game: what counts as going too far in World chat, whose turn it is, and how
// a god's verdict is read. Light on purpose: quarrels and insults are what the channel is for. Tested on its own
// (tests/live/moderators.cpp).
#include "CurseCore.h"

#include <deque>
#include <optional>

namespace ModCore
{
    struct Post { std::string who, text, to; double at = 0; };   // names in small letters ("" you); to: whom it answers or calls; at: seconds
    struct Found { std::string kind, who, about; std::vector<std::string> lines; };   // kind: spam, cruelty

    inline std::string Bare(const std::string& a_text)   // the words alone, small: the same thing said twice
    {
        std::string out;
        for (const auto& b : CurseCore::Bits(a_text)) {
            if (b.word) out += (out.empty() ? "" : " ") + CurseCore::Low(b.text);
        }
        return out;
    }
    inline bool Same(const std::string& a, const std::string& b)   // word for word, or nearly
    {
        if (a.empty() || b.empty()) return false;
        if (a == b) return true;
        const auto words = [](const std::string& s) { std::vector<std::string> w; std::string x; for (const char c : s + " ") { if (c == ' ') { if (!x.empty()) w.push_back(x); x.clear(); } else x += c; } std::sort(w.begin(), w.end()); return w; };
        const auto x = words(a), y = words(b);
        if (x.size() < 4 || y.size() < 4) return false;
        std::vector<std::string> both;
        std::set_intersection(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(both));
        return both.size() * 100 >= std::max(x.size(), y.size()) * 80;
    }

    class Watch   // one post after another
    {
    public:
        std::optional<Found> Read(const Post& a_p, bool a_strict)
        {
            _posts.push_back(a_p);
            while (_posts.size() > 120) _posts.pop_front();
            const auto bare = Bare(a_p.text);
            Found spam{ "spam", a_p.who, "", {} }, cruel{ "cruelty", a_p.who, a_p.to, {} };
            int all = 0, back = 0;
            for (const auto& p : _posts) {
                if (p.who == a_p.who && a_p.at - p.at < 900) {
                    if (bare.size() > 7 && Same(bare, Bare(p.text))) spam.lines.push_back(p.text);
                    all += a_p.at - p.at < 60;
                    if (!a_p.to.empty() && p.to == a_p.to && CurseCore::HarshIn(p.text)) cruel.lines.push_back(p.text);
                }
                if (!a_p.to.empty() && p.who == a_p.to && p.to == a_p.who && a_p.at - p.at < 1200 && CurseCore::HarshIn(p.text)) ++back;
            }
            const std::size_t spamAt = a_strict ? 3 : 4, cruelAt = a_strict ? 4 : 5;
            if (spam.lines.size() >= spamAt || all >= (a_strict ? 10 : 14)) {
                if (spam.lines.empty()) spam.lines.push_back(a_p.text);
                return Forget(spam);
            }
            // one person, again and again, who does not give as good as they get; and this one is part of it
            if (CurseCore::HarshIn(a_p.text) && cruel.lines.size() >= cruelAt && back * 2 < static_cast<int>(cruel.lines.size())) return Forget(cruel);
            return std::nullopt;
        }
        std::vector<std::string> Lately(const std::string& a_who, std::size_t a_n) const
        {
            std::vector<std::string> out;
            for (auto it = _posts.rbegin(); it != _posts.rend() && out.size() < a_n; ++it) {
                if (it->who == a_who) out.insert(out.begin(), it->text);
            }
            return out;
        }
        void Clear() { _posts.clear(); }

    private:
        std::optional<Found> Forget(const Found& a_f)   // the slate is clean after it was taken up
        {
            std::erase_if(_posts, [&](const Post& p) { return p.who == a_f.who; });
            return a_f;
        }
        std::deque<Post> _posts;
    };

    struct Verdict { std::string what; std::string curse; };   // what: nothing, warning, curse, silence
    // The last line of a god's answer: "VERDICT: warning", "VERDICT: curse cheese-speech", "VERDICT: silence", "VERDICT:
    // nothing". Taken off a_text. Without one, or with a curse not among those offered, the ladder decides.
    inline Verdict Read(std::string& a_text, const std::vector<std::string>& a_can)
    {
        Verdict v;
        const auto low = CurseCore::Low(a_text);
        const auto at = low.rfind("verdict");
        if (at == std::string::npos) return v;
        const auto line = low.substr(at, low.find('\n', at) == std::string::npos ? std::string::npos : low.find('\n', at) - at);
        auto from = at;
        while (from && a_text[from - 1] != '\n') --from;
        if (std::any_of(a_text.begin() + static_cast<std::ptrdiff_t>(from), a_text.begin() + static_cast<std::ptrdiff_t>(at), [](char c) { return std::isalnum(static_cast<unsigned char>(c)); })) from = at;   // on the message's own line
        a_text = CurseCore::Trim(a_text.substr(0, from));
        for (const auto& c : a_can) {
            const auto* book = CurseCore::Find(c);
            if (line.find(c) != std::string::npos || (book && line.find(CurseCore::Low(book->name)) != std::string::npos)) v.what = "curse", v.curse = c;
        }
        if (!v.what.empty()) return v;
        if (line.find("silence") != std::string::npos) v.what = "silence";
        else if (line.find("warn") != std::string::npos) v.what = "warning";
        else if (line.find("nothing") != std::string::npos || line.find("none") != std::string::npos || line.find("innocent") != std::string::npos) v.what = "nothing";
        else if (line.find("curse") != std::string::npos) v.what = "curse";
        return v;
    }
    // How far a god may go: a first time ends with a warning (being given away and the like: a curse), after that a curse;
    // silence only from the third time within a week. a_v: what the god said, "" nothing readable.
    inline std::string Ladder(const std::string& a_v, int a_before, bool a_grave, bool a_curses)
    {
        const std::string by = a_before <= 0 && !a_grave ? "warning" : a_curses ? "curse" : a_before >= 2 ? "silence" : "warning";
        if (a_v.empty()) return by;
        if (a_v == "nothing" || a_v == "warning") return a_v;
        if (a_v == "silence") return a_before >= 2 ? "silence" : by;
        return a_curses && (a_before >= 1 || a_grave) ? "curse" : by;
    }

    inline constexpr std::array<const char*, 17> kPrinces{ "Azura", "Boethiah", "Clavicus Vile", "Hermaeus Mora", "Hircine", "Jyggalag", "Malacath", "Mehrunes Dagon", "Mephala", "Meridia", "Molag Bal", "Namira", "Nocturnal", "Peryite", "Sanguine", "Sheogorath", "Vaermina" };
    inline constexpr std::array<const char*, 9> kDivines{ "Akatosh", "Arkay", "Dibella", "Julianos", "Kynareth", "Mara", "Stendarr", "Talos", "Zenithar" };
    // Who is on duty that day: a Divine and a Prince, everyone in turn before anyone comes again.
    inline std::pair<std::string, std::string> Duty(int a_day)
    {
        const auto turn = [&](int n, std::uint32_t salt) {
            const int d = std::max(0, a_day), round = d / n;
            std::vector<int> order(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) order[static_cast<std::size_t>(i)] = i;
            CurseCore::Rng rng(static_cast<std::uint32_t>(round) * 2654435761u + salt);
            for (std::size_t i = order.size() - 1; i > 0; --i) std::swap(order[i], order[rng() % (i + 1)]);
            return order[static_cast<std::size_t>(d % n)];
        };
        return { kDivines[static_cast<std::size_t>(turn(9, 7))], kPrinces[static_cast<std::size_t>(turn(17, 11))] };
    }
}
