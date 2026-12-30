#pragma once
// What somebody recalls of the resonance network in a talk, chosen by what the talk is about (2.6.5). Before, every reply
// got the whole of it: their last posts, the channel's latest lines, all as long as they were written. Now a few newest of
// each are always there, and beside those the older lines the talk touches: a name that was said, a thing, a place. Asked
// about the chat itself, they get much more of it. A memory or a letter gets their own posts and what was written to them,
// not the channel. The counts in the settings stay the most that is ever given.
// The part without the game: tested on its own (tests/live/recall.cpp).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace RecallCore
{
    enum class Part { Own, About, Whisper, Party, Channel };
    enum class For { Talk, Thought, Memory };
    struct Line
    {
        Part part = Part::Channel;
        std::string who;    // the writer ("" = the Network)
        std::string text;   // as it is told, one line, without the "- "
        bool stands = false;   // an offer, a search or a call that still stands ([Trade], [LFM], [LFG])
        std::string role;      // who the writer is ("Jarl of Solitude"), found by it, not told
        bool note = false;     // the channel's own notice (who became friends): one of them, unless the talk is about it
    };
    struct Ask
    {
        For use = For::Talk;
        std::string heard;               // what was just said around them, newest last
        std::vector<std::string> present;   // who is in the talk
        int ownMax = 20, channelMax = 15;
    };

    inline std::string Low(std::string a_text)
    {
        for (char& c : a_text) if (static_cast<unsigned char>(c) < 0x80) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return a_text;
    }
    // Words worth comparing, in a plain form ("picture's", "pictures" -> "picture"); any script: only ASCII marks split.
    inline std::vector<std::string> Words(const std::string& a_text)
    {
        static const std::set<std::string, std::less<>> kSkip{ "about", "after", "again", "all", "also", "and", "any", "anyone", "are", "back", "because", "been", "before", "being", "but", "can", "come", "could",
            "did", "does", "doing", "done", "don", "down", "else", "even", "ever", "every", "for", "from", "get", "give", "going", "gonna", "good", "got", "had", "has", "have", "hear", "her", "here", "him", "his",
            "how", "into", "its", "just", "keep", "know", "last", "let", "like", "little", "long", "look", "made", "make", "many", "may", "maybe", "more", "most", "much", "must", "need", "never", "new", "not", "nothing",
            "now", "off", "old", "one", "only", "other", "our", "out", "over", "own", "put", "really", "right", "said", "same", "say", "see", "she", "should", "some", "someone", "something", "still", "such", "sure",
            "take", "tell", "than", "that", "the", "their", "them", "then", "there", "these", "they", "thing", "think", "this", "those", "time", "today", "too", "two", "very", "want", "was", "way", "well", "were", "what",
            "when", "where", "which", "while", "who", "why", "will", "with", "without", "world", "would", "yes", "yesterday", "yet", "you", "your", "chat", "trade", "lfm", "lfg", "wts", "wtb", "post", "captioned",
            "replying", "network", "day", "ago", "hand", "eye", "face", "head", "resonator", "emotion", "prosody", "speed", "stand", "turn" };
        std::vector<std::string> out;
        std::string w;
        const auto flush = [&]() {
            if (w.size() > 3 && w.ends_with("'s")) w.resize(w.size() - 2);
            if (w.size() > 4 && w.ends_with("ies")) w.replace(w.size() - 3, 3, "y");
            else if (w.size() > 3 && w.back() == 's' && w[w.size() - 2] != 's') w.pop_back();
            if (w.size() >= 3 && !kSkip.contains(w)) out.push_back(w);
            w.clear();
        };
        for (const char c : Low(a_text)) {
            const auto u = static_cast<unsigned char>(c);
            if (u >= 0x80 || std::isalnum(u) || (c == '\'' && !w.empty())) w += c;
            else flush();
        }
        flush();
        return out;
    }
    // What a word is a kind of, so "a cheap weapon" finds the daggers and "a place to sleep" the room at the inn. "" none.
    inline std::string_view Kind(std::string_view a_word)
    {
        static const std::map<std::string_view, std::string_view> kKinds = [] {
            std::map<std::string_view, std::string_view> m;
            const auto add = [&m](std::string_view a_kind, std::initializer_list<std::string_view> a_words) { for (const auto w : a_words) m[w] = a_kind; };
            add("#pic", { "picture", "photo", "selfie", "portrait", "snapshot", "image", "pose", "posing" });
            add("#bed", { "room", "bed", "sleep", "inn", "lodging", "rent" });
            add("#weapon", { "weapon", "sword", "dagger", "axe", "bow", "mace", "greatsword", "warhammer", "blade", "arrow", "crossbow", "bolt", "battleaxe" });
            add("#armor", { "armor", "armour", "shield", "helmet", "boot", "gauntlet", "cuirass", "bracer" });
            add("#food", { "food", "eat", "hungry", "meal", "bread", "meat", "cheese", "stew", "soup", "sweetroll", "venison", "salmon", "apple" });
            add("#drink", { "drink", "ale", "mead", "wine", "beer", "thirsty", "brew", "tavern" });
            add("#magic", { "magic", "spell", "scroll", "enchantment", "wizard", "mage", "staff", "arcane", "college" });
            add("#potion", { "potion", "elixir", "alchemy", "alchemist", "poison", "ingredient" });
            add("#trade", { "sell", "selling", "sale", "buy", "buying", "cheap", "price", "gold", "offer", "offering", "merchant", "shop", "bargain", "ware" });
            add("#work", { "job", "work", "hire", "hiring", "bounty", "quest", "task", "help" });
            add("#danger", { "bandit", "brigand", "danger", "dangerous", "safe", "attack", "attacked", "treacherous", "raid", "ambush", "dragon", "vampire", "wolf" });
            add("#crime", { "thief", "steal", "stolen", "smuggle", "smuggler", "guard", "jail", "arrest", "murder", "crime" });
            add("#love", { "love", "lover", "romance", "romantic", "flirt", "kiss", "marry", "marriage", "wedding", "pickup" });
            add("#win", { "achievement", "award", "earned", "winner", "won", "champion", "prize", "reward" });
            add("#friend", { "friend", "friendship", "unfriend", "blocked" });
            add("#weather", { "weather", "snow", "rain", "storm", "cold", "blizzard" });
            add("#hurt", { "hurt", "wound", "wounded", "injured", "unconscious", "sick", "ill", "dead", "died", "killed" });
            return m;
        }();
        const auto it = kKinds.find(a_word);
        return it == kKinds.end() ? std::string_view{} : it->second;
    }
    // The words of a text and the kinds they stand for.
    inline std::set<std::string> Meant(const std::string& a_text)
    {
        std::set<std::string> out;
        for (auto& w : Words(a_text)) {
            if (const auto k = Kind(w); !k.empty()) out.emplace(k);
            if (w != "picture") out.insert(std::move(w));
        }
        return out;
    }
    // Whether the talk is about the network: then they are told much more of it.
    inline bool Network(const std::string& a_heard)
    {
        const auto low = Low(a_heard);
        for (const char* w : { "world chat", "resonator", "network", "skybook", "skytube", "oculory", "skyrim.net", "the chat", "the channel", "the feed", "party chat", "faction chat", "your post", "my post", "you post", "they post",
                 "posted", "your message", "you wrote", "you write", "selfie", "whisper", "any news", "the news", "what's new", "gossip", "rumor", "rumour", "flare", "trending", "online", "your photo", "your picture", "photo you", "picture you", "you put up", "picture i ", "photo i " })
            if (low.find(w) != std::string::npos) return true;
        return false;
    }
    // Cut at the end of a word, whole letters only.
    inline std::string Short(const std::string& a_text, std::size_t a_max)
    {
        if (a_text.size() <= a_max) return a_text;
        std::size_t n = a_max;
        while (n > 0 && (static_cast<unsigned char>(a_text[n]) & 0xC0) == 0x80) --n;
        if (const auto sp = a_text.rfind(' ', n); sp != std::string::npos && sp > n * 2 / 3) n = sp;
        return a_text.substr(0, n) + "...";
    }
    // A line as told in a talk: what a picture shows in its first words (the words of the post stay whole).
    inline std::string Tight(std::string a_text, std::size_t a_picture, std::size_t a_all)
    {
        const auto open = a_text.find("picture");
        const auto from = a_text.find('[');
        if (from != std::string::npos && open != std::string::npos && open - from < 14 && open > from) {
            const auto close = a_text.rfind(']');
            const auto colon = a_text.find(": ", open);
            if (close != std::string::npos && colon != std::string::npos && colon < close) {
                auto what = a_text.substr(colon + 2, close - colon - 2);
                std::string cap;
                if (const auto c = what.rfind(", captioned \""); c != std::string::npos) cap = what.substr(c), what.resize(c);
                a_text = a_text.substr(0, colon + 2) + Short(what, a_picture) + cap + a_text.substr(close);
            }
        }
        return Short(a_text, a_all);
    }

    struct Pick
    {
        std::vector<std::size_t> kept;   // the lines given, in their order
        std::size_t picture = 90, all = 220;
        bool network = false;
    };
    // a_lines: per part oldest first. What is kept, in the same order.
    inline Pick Choose(const std::vector<Line>& a_lines, const Ask& a_ask)
    {
        Pick out;
        out.network = a_ask.use == For::Talk && Network(a_ask.heard);
        struct Quota { std::size_t own, about, whisper, party, channel, extra; };
        Quota q = a_ask.use == For::Memory ? Quota{ 3, 3, 0, 0, 0, 0 } : a_ask.use == For::Thought ? Quota{ 3, 2, 2, 2, 3, 0 } :
                        out.network ? Quota{ 10, 6, 6, 6, 12, 8 } : Quota{ 3, 2, 2, 3, 3, 5 };
        if (out.network) out.picture = 180, out.all = 420;
        std::string last;   // what was said last weighs the most: it is what they answer
        if (const auto end = a_ask.heard.find_last_not_of("\r\n "); end != std::string::npos) {
            const auto nl = a_ask.heard.rfind('\n', end);
            last = a_ask.heard.substr(nl == std::string::npos ? 0 : nl + 1);
        }
        if (q.extra && last.find('?') != std::string::npos) q.extra = 8;   // a question may need more

        const auto most = [&](Part p) -> std::size_t {
            const auto cap = [](std::size_t a, int b) { return std::min(a, static_cast<std::size_t>(std::max(0, b))); };
            switch (p) {
            case Part::Own: return cap(q.own, a_ask.ownMax);
            case Part::About: return q.about;
            case Part::Whisper: return q.whisper;
            case Part::Party: return q.party;
            default: return cap(q.channel, a_ask.channelMax);
            }
        };
        std::vector<char> keep(a_lines.size(), 0);
        std::map<Part, std::size_t> n;
        bool noted = false;
        for (std::size_t i = a_lines.size(); i-- > 0;) {
            if (a_lines[i].note && std::exchange(noted, true)) continue;
            if (n[a_lines[i].part] < most(a_lines[i].part)) keep[i] = 1, ++n[a_lines[i].part];
        }
        // the older lines the talk touches
        if (q.extra && !a_ask.heard.empty()) {
            std::vector<std::set<std::string>> words;
            std::unordered_map<std::string, int> in;   // how many lines have the word
            for (const auto& l : a_lines) {
                auto s = Meant(l.who + " " + l.role + " " + l.text);
                for (const auto& w : s) ++in[w];
                words.push_back(std::move(s));
            }
            std::set<std::string> heard, present;
            heard = Meant(a_ask.heard);
            const auto asked = Meant(last);
            for (const auto& name : a_ask.present) for (auto& w : Words(name)) present.insert(std::move(w));
            const double all = static_cast<double>(a_lines.size()) + 1.0;
            std::vector<std::pair<double, std::size_t>> found;
            for (std::size_t i = 0; i < a_lines.size(); ++i) {
                if (keep[i]) continue;
                double score = 0;
                int hits = 0;
                std::set<std::string> writer;
                for (auto& w : Words(a_lines[i].who + " " + a_lines[i].role)) writer.insert(std::move(w));
                for (const auto& w : words[i]) {
                    if (!heard.contains(w)) continue;
                    // the names of those in the talk are said all the time: they tell nothing on their own
                    if (present.contains(w)) { score += 0.4; continue; }
                    ++hits;
                    const double rare = std::log(all / in[w]);
                    if (asked.contains(w)) score += writer.contains(w) ? 2.5 + rare * 1.5 : rare * 2.0;
                    else score += rare * (writer.contains(w) ? 1.3 : 1.0);
                }
                if (!hits) continue;
                if (a_lines[i].part == Part::Own) score *= 1.4;   // their own words first
                else if (a_lines[i].part == Part::About || a_lines[i].part == Part::Whisper) score *= 1.2;
                if (a_lines[i].stands) score += 0.5;
                score += 0.8 * static_cast<double>(i) / all;      // the newer of two alike
                found.emplace_back(score, i);
            }
            std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second > b.second); });
            const double floor = out.network ? 1.5 : 2.8;   // one rare word, or two common ones
            for (std::size_t k = 0; k < found.size() && k < q.extra; ++k) {
                if (found[k].first < floor) break;
                keep[found[k].second] = 1;
            }
        }
        // their own open offers and searches: people come about them face to face
        if (a_ask.use == For::Talk) {
            std::size_t open = 0;
            for (std::size_t i = a_lines.size(); i-- > 0 && open < 2;) {
                if (a_lines[i].part != Part::Own || !a_lines[i].stands) continue;
                ++open;
                if (a_ask.ownMax > 0) keep[i] = 1;
            }
        }
        for (std::size_t i = 0; i < keep.size(); ++i) if (keep[i]) out.kept.push_back(i);
        return out;
    }

    // What a post's event tells SkyrimNet of a picture: the first words of what it shows.
    inline std::string Shows(const std::string& a_what) { return Short(a_what, 90); }
}
