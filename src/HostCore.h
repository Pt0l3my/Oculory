#pragma once

#include <algorithm>
#include <cctype>
#include <random>
#include <string>
#include <string_view>
#include <vector>

// The hosts (2.7.1): whichever gods, Daedric Princes and dragons have set the channel something now. They look after it: they
// say what is to be done and answer whoever asks. (All gods and Princes keep order as moderators; two of them are the
// day's.) Whether a message asks about them, who of them answers, and how it is told. Knows nothing of the game
// (tests/live/hosts.cpp runs it on its own); Contests.cpp feeds it, World chat asks it.
namespace HostCore
{
    struct Thing
    {
        std::string slot;     // quest of the day, quest of the week, challenge of the day, challenge of the week, special event
        std::string name, what, until;
        std::string reward;   // "80 Flare points and 4 renown for everyone who does it"
        std::string how;      // how to do or to enter it
        std::string stand;    // how it stands: who has done it, who is in it
        std::string why;      // the host's own reason, for the day
        std::string said;     // how they announced it
        std::string key;      // for Contests::Progress
    };
    struct Host
    {
        std::string name, kind;   // prince, divine or dragon
        std::vector<Thing> things;
    };

    inline std::string Low(std::string_view a)
    {
        std::string out;
        for (const char c : a) out += static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        return out;
    }
    inline bool Has(const std::string& a_low, std::string_view a_word)   // a word or words standing on their own
    {
        const auto letter = [&](std::size_t i) { return i < a_low.size() && (std::isalnum(static_cast<unsigned char>(a_low[i])) || static_cast<unsigned char>(a_low[i]) >= 0x80); };
        for (auto i = a_low.find(a_word); i != std::string::npos; i = a_low.find(a_word, i + 1)) {
            if (!(i > 0 && letter(i - 1)) && !letter(i + a_word.size())) return true;
        }
        return false;
    }
    template <class... W>
    bool Any(const std::string& a_low, W... a_words) { return (Has(a_low, a_words) || ...); }

    enum class About { None, Who, What };   // who hosts; what there is to do, how, until when, for what
    struct Asked
    {
        About about = About::None;
        std::string slot;      // which of them, "" any
        bool dragon = false;   // a dragon's
        explicit operator bool() const { return about != About::None; }
    };
    // Whether a message asks about the hosts or about what they have set.
    inline Asked Question(const std::string& a_text)
    {
        Asked out;
        const auto low = Low(a_text);
        const bool asks = low.find('?') != std::string::npos || Any(low, "who is", "who's", "whos", "who are", "which god", "what is", "what's", "whats", "what are", "what do", "how do", "how does", "how can", "tell me", "remind me", "anyone know", "anybody know", "does anyone", "someone explain", "explain");
        if (!asks || Any(low, "won", "winner", "winners", "winning", "robbed")) return out;   // who won is the Hall's business
        const bool feast = Any(low, "feast", "wedding", "dinner", "supper", "party", "ball", "funeral", "inn", "tavern", "guests");
        const bool host = Any(low, "host", "hosts", "hosting", "hosted", "hostess");
        out.dragon = Any(low, "dragon", "dragons", "dragon's", "alduin", "paarthurnax", "odahviing", "durnehviir");
        const bool week = Any(low, "week", "weekly", "week's", "weeklies"), contest = Any(low, "challenge", "challenges", "contest", "contests"), event = Any(low, "special event", "event", "riddle");
        const bool quest = Any(low, "quest", "quests", "daily", "dailies", "weeklies");
        const bool mine = Any(low, "your quest", "your own quest", "his quest", "her quest", "their quest", "your quests") && !Any(low, "today", "daily", "of the day", "of the week", "network") && !host && !out.dragon;   // "how did your quest go?"
        if (event) out.slot = "special event";
        else if (contest) out.slot = week ? "challenge of the week" : "challenge of the day";
        else if (week && quest) out.slot = "quest of the week";
        else if (quest && Any(low, "daily", "dailies", "today", "today's", "of the day")) out.slot = "quest of the day";
        if (host && !feast && (Any(low, "who", "who's", "whos", "which", "what", "is", "are", "chat", "today") || quest || contest)) {
            out.about = Any(low, "who", "who's", "whos", "which", "is", "are") || !(quest || contest) ? About::Who : About::What;
            return out;
        }
        if (mine) return out = {};
        if (quest || contest || (event && out.slot == "special event" && Any(low, "special event", "riddle"))) {
            // a word about them in some other question ("can you lend me 10 gold for the quest?") is not one about them
            const bool about = Any(low, "what", "what's", "whats", "which", "how", "when", "until", "where", "any", "anything", "who has", "who set", "who gave", "whose", "is there", "are there", "worth", "reward", "rewards", "enter", "explain", "tell me", "remind me", "done", "do", "doing", "count", "counts", "answer", "about");
            if (about && !Any(low, "lend", "borrow", "sell", "selling", "wts", "wtb")) out.about = About::What;
            return out;
        }
        if (Any(low, "what needs doing", "what needs to be done", "what is there to do", "what's there to do", "anything to do for", "what do the gods want", "what does the host want", "how do i get flare points", "how do i earn flare points", "how do i get points", "how do i earn points", "how do i get renown", "how do i earn renown")) out.about = About::What;
        if (out.about == About::None) out.dragon = false;
        return out;
    }

    // Who of a_hosts answers: the one named, else the one whose it is, else any of them. -1: there is none.
    // a_other: a god or dragon who is named and hosts nothing (they are asked, so they say whose it is), "" none.
    inline int Answers(const std::string& a_text, const Asked& a_asked, const std::vector<Host>& a_hosts, std::mt19937& a_rng)
    {
        if (a_hosts.empty()) return -1;
        const auto low = Low(a_text);
        for (std::size_t i = 0; i < a_hosts.size(); ++i) {
            if (Has(low, Low(a_hosts[i].name))) return static_cast<int>(i);
        }
        std::vector<int> can;
        const auto take = [&](auto a_which) {
            for (std::size_t i = 0; can.empty() && i < a_hosts.size(); ++i) {
                if (a_which(a_hosts[i])) can.push_back(static_cast<int>(i));
            }
        };
        if (a_asked.dragon) take([](const Host& h) { return h.kind == "dragon"; });
        if (!a_asked.slot.empty()) take([&](const Host& h) { return std::any_of(h.things.begin(), h.things.end(), [&](const Thing& t) { return t.slot == a_asked.slot; }); });
        if (a_asked.slot.starts_with("challenge")) take([](const Host& h) { return std::any_of(h.things.begin(), h.things.end(), [](const Thing& t) { return t.slot.starts_with("challenge"); }); });
        if (a_asked.slot.starts_with("quest")) take([](const Host& h) { return std::any_of(h.things.begin(), h.things.end(), [](const Thing& t) { return t.slot.starts_with("quest"); }); });
        if (!can.empty()) return can.front();
        return static_cast<int>(std::uniform_int_distribution<std::size_t>(0, a_hosts.size() - 1)(a_rng));
    }

    inline std::string KindWords(const std::string& a_kind) { return a_kind == "prince" ? "a Daedric Prince" : a_kind == "dragon" ? "a dragon" : "one of the Divines"; }
    // One thing in words: the quest of the day, "Well Liked": collect three likes, until tomorrow; 80 Flare points for...
    inline std::string Tell(const Thing& a_t, bool a_whole = true)
    {
        std::string out = "the " + a_t.slot + ", \"" + a_t.name + "\": " + a_t.what;
        if (!a_t.until.empty()) out += ", " + a_t.until;
        if (!a_t.reward.empty()) out += "; " + a_t.reward;
        if (a_whole && !a_t.how.empty()) out += "; " + a_t.how;
        if (a_whole && !a_t.stand.empty()) out += "; " + a_t.stand;
        return out;
    }
    // All of it, for somebody who asks away from the network (a talk, the Lexicon): "" when nothing is set.
    inline std::string TellAll(const std::vector<Host>& a_hosts)
    {
        if (a_hosts.empty()) return {};
        std::string out = "Today's hosts on the network: ";
        for (std::size_t i = 0; i < a_hosts.size(); ++i) {
            out += (i ? " " : "") + a_hosts[i].name + " (" + KindWords(a_hosts[i].kind) + ") has set ";
            for (std::size_t k = 0; k < a_hosts[i].things.size(); ++k) out += (k ? "; and " : "") + Tell(a_hosts[i].things[k]);
            out += ".";
        }
        return out;
    }

    // ---- a host's own post, now and then --------------------------------------------------------------------------------
    // What it is about, by how the thing stands: a_gone: how much of its time is over (0..1), a_done: how many have done it
    // or are in it, a_first: nothing said since the announcement.
    inline std::string Occasion(const Thing& a_t, double a_gone, std::size_t a_done, int a_said)
    {
        const bool contest = a_t.slot.starts_with("challenge") || a_t.how.find("answer") != std::string::npos;
        if (a_gone > 0.8) return contest ? "it ends soon: a last call, with a word on what has come in so far" : a_done ? "it ends soon: a last nudge for those who have not done it" : "it ends soon and nobody has done it: what they think of that";
        if (!a_done) return a_said ? (contest ? "nobody has sent anything in yet: they want to see something" : "nobody has done it yet: they ask what is keeping everyone, and say again how it is done") : "they tell people what is to be done and how, as if it were the most natural thing in the world to want it";
        if (contest) return a_done < 3 ? "too few have sent something in: they want more, and say how to enter" : "what has come in so far: a tease, a favourite, or somebody who should be ashamed";
        return a_said % 2 ? "somebody has done it: praise in their own way, and a push for the rest" : "how it goes, with a tease for those who only talk about it, and what it is worth";
    }
    // Whether this host may speak up now. a_today: their own posts this game day, a_most: how many a day; a_since: game days
    // since their last (or since they announced it).
    inline bool May(int a_today, int a_most, double a_since) { return a_most > 0 && a_today < a_most && a_since >= (a_most > 2 ? 0.1 : 0.17); }
}
