#pragma once
// What people decide for themselves on Oculory (2.7.0): who has a turn to think, and how the model's answer for many people at
// once is read. The part without the game: tested on its own (tests/live/minds.cpp). Minds.cpp feeds it.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace MindCore
{
    enum class Do { None, Friend, Unfriend, Block, Answer, Invite, Whisper, Buy, Save, Wear, Quest, Status, About, Aim, Page };
    struct Act
    {
        int who = 0;         // the person's number in the list, from 1
        Do what = Do::None;
        std::string name;    // whom it is about
        std::string pick;    // the letter of a ware or a quest; an answer: "accept", "decline" or "block"; a party's name
        std::string text;    // why; what a whisper is about; the words of a status, an about or an aim
    };

    inline std::string Low(std::string a)
    {
        for (char& c : a) c = static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        return a;
    }
    inline std::string Trim(const std::string& a, const char* a_what = " \t\r\n")
    {
        const auto i = a.find_first_not_of(a_what), j = a.find_last_not_of(a_what);
        return i == std::string::npos ? std::string{} : a.substr(i, j - i + 1);
    }
    // Quotes, brackets and stars a model puts around a field, in pairs or alone at either end.
    inline std::string Bare(std::string a)
    {
        a = Trim(a);
        for (bool again = true; again && !a.empty();) {
            again = false;
            for (const std::string q : { "\"", "\xE2\x80\x9C", "\xE2\x80\x9D", "<", ">", "*", "`" }) {
                if (a.size() >= q.size() && a.compare(0, q.size(), q) == 0) a = Trim(a.substr(q.size())), again = true;
                if (a.size() >= q.size() && a.compare(a.size() - q.size(), q.size(), q) == 0) a = Trim(a.substr(0, a.size() - q.size())), again = true;
            }
        }
        return a;
    }
    // At most a_max bytes, cut between two words, whole letters.
    inline std::string Cut(const std::string& a_text, std::size_t a_max)
    {
        if (a_text.size() <= a_max) return a_text;
        std::size_t n = a_max;
        while (n > 0 && (static_cast<unsigned char>(a_text[n]) & 0xC0) == 0x80) --n;
        if (const auto sp = a_text.rfind(' ', n); sp != std::string::npos && sp > a_max / 2) n = sp;
        return Trim(a_text.substr(0, n), " \t,;:-");
    }

    inline Do Word(const std::string& a_word)
    {
        const auto w = Low(Trim(a_word));
        const auto is = [&](std::initializer_list<const char*> a_all) { return std::any_of(a_all.begin(), a_all.end(), [&](const char* x) { return w == x; }); };
        if (is({ "friend", "befriend", "request", "friend request", "add friend" })) return Do::Friend;
        if (is({ "unfriend", "drop" })) return Do::Unfriend;
        if (is({ "block" })) return Do::Block;
        if (is({ "answer", "reply", "respond" })) return Do::Answer;
        if (is({ "invite", "party" })) return Do::Invite;
        if (is({ "page", "wall", "write on" })) return Do::Page;
        if (is({ "whisper", "write to", "message" })) return Do::Whisper;
        if (is({ "buy" })) return Do::Buy;
        if (is({ "save", "save for", "saving" })) return Do::Save;
        if (is({ "wear", "put on" })) return Do::Wear;
        if (is({ "quest", "contest" })) return Do::Quest;
        if (is({ "status" })) return Do::Status;
        if (is({ "about", "bio" })) return Do::About;
        if (is({ "aim", "goal" })) return Do::Aim;
        return Do::None;
    }
    inline std::string Verdict(const std::string& a_text)   // "" when it can't be read
    {
        const auto w = Low(Bare(a_text));
        const auto starts = [&](const char* a_s) { return w.rfind(a_s, 0) == 0; };
        if (starts("block")) return "block";
        if (starts("yes") || starts("accept") || starts("join")) return "accept";
        if (starts("no") || starts("decline") || starts("refuse")) return "decline";
        return {};
    }
    inline std::string Letter(const std::string& a_text)   // "b", "B)", "b: the frame" -> "b"; "" none
    {
        const auto w = Low(Bare(a_text));
        if (w.empty() || !std::isalpha(static_cast<unsigned char>(w[0]))) return {};
        if (w.size() > 1 && std::isalpha(static_cast<unsigned char>(w[1]))) return {};
        return w.substr(0, 1);
    }

    // One act a line: "3 | friend | Ysolda | he wants a word in with the merchants". a_names: the people asked about, in their
    // order. Whoever stands in front of it may be the number, "3." or the name. What isn't an act of one of them is left
    // out, and so is the second of a kind by the same person, and what goes beyond a_most of theirs.
    inline std::vector<Act> Read(const std::string& a_text, const std::vector<std::string>& a_names, int a_most = 4)
    {
        std::vector<Act> out;
        std::set<std::string> had;
        std::vector<int> many(a_names.size() + 1, 0);
        std::size_t at = 0;
        while (at < a_text.size()) {
            const auto nl = a_text.find('\n', at);
            const auto line = Trim(a_text.substr(at, nl == std::string::npos ? std::string::npos : nl - at));
            at = nl == std::string::npos ? a_text.size() : nl + 1;
            std::vector<std::string> f;
            for (std::size_t i = 0;;) {
                const auto bar = line.find('|', i);
                f.push_back(Trim(line.substr(i, bar == std::string::npos ? std::string::npos : bar - i)));
                if (bar == std::string::npos) break;
                i = bar + 1;
            }
            while (!f.empty() && f.front().empty()) f.erase(f.begin());   // a table's outer bars
            while (!f.empty() && f.back().empty()) f.pop_back();
            if (f.size() < 3) continue;
            Act a;
            {
                const auto head = Trim(f[0], " \t-*#.):[(]");
                const auto digits = head.substr(0, head.find_first_not_of("0123456789"));
                if (!digits.empty() && digits.size() < 4) a.who = std::stoi(digits);
                else {
                    for (std::size_t i = 0; i < a_names.size(); ++i) if (Low(a_names[i]) == Low(Bare(head))) a.who = static_cast<int>(i) + 1;
                }
            }
            if (a.who < 1 || a.who > static_cast<int>(a_names.size())) continue;
            a.what = Word(Bare(f[1]));
            const auto field = [&](std::size_t i) { return i < f.size() ? Bare(f[i]) : std::string{}; };
            const auto rest = [&](std::size_t i) {   // words may hold a bar of their own
                std::string s;
                for (; i < f.size(); ++i) s += (s.empty() ? "" : " | ") + f[i];
                return Bare(s);
            };
            switch (a.what) {
            case Do::Friend:
            case Do::Unfriend:
            case Do::Block:
            case Do::Page:
            case Do::Whisper: a.name = field(2), a.text = rest(3); break;
            case Do::Answer: a.name = field(2), a.pick = Verdict(field(3)), a.text = rest(4); break;
            case Do::Invite: {
                a.name = field(2), a.pick = f.size() > 4 ? field(3) : std::string{}, a.text = rest(f.size() > 4 ? 4 : 3);
                const auto p = Low(a.pick);
                if (p == "-" || p == "none" || p == "no name" || p == "no") a.pick.clear();
                break;
            }
            case Do::Buy:
            case Do::Save:
            case Do::Wear:
            case Do::Quest: a.pick = Letter(field(2)), a.text = rest(3); break;
            case Do::Status: a.text = Cut(rest(2), 100); break;
            case Do::About: a.text = Cut(rest(2), 220); break;
            case Do::Aim: a.text = Cut(rest(2), 140); break;
            default: continue;
            }
            if (a.what == Do::Answer && (a.name.empty() || a.pick.empty())) continue;
            if ((a.what == Do::Friend || a.what == Do::Unfriend || a.what == Do::Block || a.what == Do::Whisper || a.what == Do::Invite || a.what == Do::Page) && a.name.empty()) continue;
            if ((a.what == Do::Whisper || a.what == Do::Page) && a.text.empty()) continue;   // about nothing: nothing to write
            if ((a.what == Do::Buy || a.what == Do::Save || a.what == Do::Wear || a.what == Do::Quest) && a.pick.empty()) continue;
            if ((a.what == Do::Status || a.what == Do::About || a.what == Do::Aim) && a.text.empty()) continue;
            // answers to several people are all theirs to give; of the rest one of a kind
            const auto kind = std::to_string(a.who) + "/" + std::to_string(static_cast<int>(a.what)) + (a.what == Do::Answer ? "/" + Low(a.name) : std::string{});
            if (!had.insert(kind).second) continue;
            if (a.what != Do::Answer && a.what != Do::Aim && ++many[static_cast<std::size_t>(a.who)] > a_most) continue;
            out.push_back(std::move(a));
        }
        return out;
    }

    // Whom a name means among a_names: the whole name, else the one whose first name (or a title's name) it is; "" none or
    // more than one.
    inline std::string Whom(const std::string& a_name, const std::vector<std::string>& a_names)
    {
        const auto want = Low(Trim(a_name, " \t@.,"));
        if (want.empty()) return {};
        for (const auto& n : a_names) if (Low(n) == want) return n;
        std::string found;
        int n = 0;
        for (const auto& x : a_names) {
            const auto low = Low(x);
            if (want.size() >= 3 && low.size() > want.size() && low.compare(0, want.size(), want) == 0 && low[want.size()] == ' ') found = x, ++n;
        }
        return n == 1 ? found : std::string{};
    }

    // ---- who has a turn ----------------------------------------------------------------------------------------------------
    struct Due
    {
        int waits = 0;         // requests and invites that wait for their answer
        double news = 0;       // how much has happened to them since their last turn
        double hours = -1;     // the game's hours since then, -1 never
        double keen = 1;       // how much they are around (a follower, someone near)
    };
    inline double Weight(const Due& a_d)
    {
        const double since = a_d.hours < 0 ? 48.0 : std::min(a_d.hours, 72.0);
        // whoever has just decided rests, whatever happens: an hour of the game's at least
        const double rest = a_d.hours < 0 ? 1.0 : std::clamp(a_d.hours / 3.0, 0.0, 1.0);
        return a_d.waits * 100.0 + (std::min(a_d.news, 12.0) * 3.0 * a_d.keen + since / 12.0) * rest;
    }
    // a_seats of them: who is asked something first, then most by weight, and a quarter of the seats by chance among the
    // quiet ones, so that those nobody mentions have a life there too. Their places in a_all.
    template <class Rng>
    std::vector<std::size_t> Choose(const std::vector<Due>& a_all, std::size_t a_seats, Rng& a_rng)
    {
        std::vector<std::size_t> order(a_all.size()), out;
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::shuffle(order.begin(), order.end(), a_rng);   // equals by chance
        std::vector<double> w(a_all.size());
        for (std::size_t i = 0; i < a_all.size(); ++i) w[i] = Weight(a_all[i]);
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return w[a] > w[b]; });
        const auto waiting = static_cast<std::size_t>(std::count_if(a_all.begin(), a_all.end(), [](const Due& d) { return d.waits > 0; }));
        const auto busy = std::min(a_seats, std::max(waiting, a_seats - a_seats / 4));
        for (const auto i : order) {
            if (out.size() >= busy) break;
            if (a_all[i].waits > 0 || a_all[i].news > 0) out.push_back(i);
        }
        std::vector<std::size_t> rest;
        for (const auto i : order) if (std::find(out.begin(), out.end(), i) == out.end() && (a_all[i].hours < 0 || a_all[i].hours >= 1)) rest.push_back(i);
        while (out.size() < a_seats && !rest.empty()) {   // the longest quiet likelier
            std::vector<double> p;
            for (const auto i : rest) p.push_back(0.2 + (a_all[i].hours < 0 ? 24.0 : std::min(a_all[i].hours, 72.0)));
            std::discrete_distribution<std::size_t> d(p.begin(), p.end());
            const auto k = d(a_rng);
            out.push_back(rest[k]);
            rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(k));
        }
        return out;
    }

    // How many of a kind one turn may bring for a_people of them: the channel's calm, whatever the model writes.
    // a_busy: 0 calm, 1 normal, 2 busy.
    inline int Most(Do a_what, int a_people, int a_busy)
    {
        const double per = [&] {
            switch (a_what) {
            case Do::Friend: return 0.25;
            case Do::Invite: return 0.10;
            case Do::Whisper: return 0.25;
            case Do::Block:
            case Do::Unfriend: return 0.07;
            case Do::Buy: return 0.30;
            case Do::Page: return 0.20;
            case Do::Status: return 0.35;
            case Do::About: return 0.25;
            default: return 10.0;   // what nobody else sees
            }
        }();
        const double times = a_busy <= 0 ? 0.5 : a_busy == 1 ? 1.0 : 1.8;
        return std::max(1, static_cast<int>(std::lround(per * times * std::max(1, a_people))));
    }
}
