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
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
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
        std::uint32_t id = 0;  // the post, 0 none: the same one in two places is one
        std::uint32_t re = 0;  // the post it answers
        bool told = false;     // in SkyrimNet's history of theirs already: not told twice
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
        static const std::unordered_set<std::string_view> kSkip{ "about", "after", "again", "all", "also", "and", "any", "anyone", "are", "back", "because", "been", "before", "being", "but", "can", "come", "could",
            "did", "does", "doing", "done", "don", "down", "else", "even", "ever", "every", "for", "from", "get", "give", "going", "gonna", "good", "got", "had", "has", "have", "hear", "her", "here", "him", "his",
            "how", "into", "its", "just", "keep", "know", "last", "let", "like", "little", "long", "look", "made", "make", "many", "may", "maybe", "more", "most", "much", "must", "need", "never", "new", "not", "nothing",
            "now", "off", "old", "one", "only", "other", "our", "out", "over", "own", "put", "really", "right", "said", "same", "say", "see", "she", "should", "some", "someone", "something", "still", "such", "sure",
            "take", "tell", "than", "that", "the", "their", "them", "then", "there", "these", "they", "thing", "think", "this", "those", "time", "today", "too", "two", "very", "want", "was", "way", "well", "were", "what",
            "when", "where", "which", "while", "who", "why", "will", "with", "without", "world", "would", "yes", "yesterday", "yet", "you", "your", "chat", "trade", "lfm", "lfg", "wts", "wtb", "post", "captioned",
            "replying", "network", "day", "ago", "hand", "eye", "face", "head", "resonator", "emotion", "prosody", "speed", "stand", "turn",
            // said all day, of anything: two people using them are not talking of the same thing
            "absolutely", "actually", "aren't", "asking", "away", "bad", "barely", "better", "big", "bit", "bold", "boring", "break", "breath", "bring", "busy", "call", "can't", "cannot", "care", "careful", "carry", "certain", "chance",
            "claim", "clearly", "clear", "close", "coming", "common", "completely", "couldn't", "damn", "deal", "deep", "definitely", "didn't", "doesn't", "don't", "door", "drop", "early", "easy", "edge", "empty", "end", "enough", "entire", "every",
            "everyone", "everything", "exactly", "fact", "fair", "fast", "feel", "feeling", "few", "fill", "final", "finally", "find", "fine", "finish", "first", "fit", "focus", "follow", "forget", "found", "front", "full", "funny", "game", "getting",
            "goes", "gone", "great", "guess", "guy", "half", "hands", "happen", "hard", "harder", "hate", "hear", "heard", "heart", "heavy", "here's", "he's", "high", "him", "hit", "hold", "honest", "honestly", "hope", "hot", "hour", "huge", "i'll", "i'm",
            "i've", "idea", "imagine", "inside", "instead", "isn't", "it's", "keeping", "kind", "lack", "late", "leave", "left", "less", "let's", "life", "light", "line", "listen", "literally", "live", "looking", "lose", "losing", "lost", "loud", "low",
            "lot", "making", "man", "matter", "mean", "meant", "mess", "mind", "moment", "morning", "mouth", "move", "myself", "name", "nice", "nobody", "none", "open", "part", "patience", "people", "perfect", "perhaps", "place", "plain", "play",
            "please", "point", "pretty", "probably", "proper", "proud", "prove", "pull", "push", "quiet", "quite", "rather", "reach", "read", "ready", "real", "reason", "remember", "rest", "run", "save", "says", "second", "seem", "seen", "serious",
            "seriously", "set", "share", "sharp", "she's", "shall", "show", "side", "sight", "silence", "simple", "simply", "since", "sit", "small", "soft", "somewhere", "soon", "sound", "spare", "speak", "spend", "spent", "start", "staring", "stay",
            "steady", "step", "stop", "straight", "strange", "strong", "stuff", "suppose", "talk", "talking", "taste", "that's", "there's", "they're", "thinking", "thought", "tired", "together", "tonight", "touch", "true", "truly", "trust", "truth",
            "try", "trying", "under", "until", "use", "used", "useless", "wait", "waiting", "walk", "wall", "wanted", "warm", "wasn't", "waste", "watch", "watching", "week", "weight", "we'll", "we're", "what's", "whole", "won't", "wonder", "word",
            "work", "working", "worry", "worse", "worst", "worth", "wouldn't", "write", "wrong", "year", "yet", "you'd", "you'll", "you're", "you've", "young", "yourself", "gods", "skyrim", "camera", "caught", "expression", "held", "holding",
            "wide", "bright", "dark", "dim", "background", "lmao", "lol", "tbh", "ngl", "fr", "smh", "u're", "gonna", "wanna", "yeah", "actual", "bother", "blind", "dare", "divine", "earn", "faith", "fate", "fool", "glad", "hell", "luck", "mortal",
            "noise", "pride", "price", "rude", "shame", "soul", "spirit", "step", "sweet", "warmth", "whatever", "wild", "wise", "yapping", "yap" };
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
        static const std::unordered_map<std::string_view, std::string_view> kKinds = [] {
            std::unordered_map<std::string_view, std::string_view> m;
            const auto add = [&m](std::string_view a_kind, std::initializer_list<std::string_view> a_words) { for (const auto w : a_words) m[w] = a_kind; };
            add("#pic", { "picture", "photo", "photograph", "photographed", "selfie", "portrait", "snapshot", "image", "pose", "posing" });
            add("#bed", { "room", "bed", "sleep", "inn", "lodging", "rent" });
            add("#weapon", { "weapon", "sword", "dagger", "axe", "bow", "mace", "greatsword", "warhammer", "blade", "arrow", "crossbow", "bolt", "battleaxe" });
            add("#armor", { "armor", "armour", "shield", "helmet", "boot", "gauntlet", "cuirass", "bracer" });
            add("#food", { "food", "eat", "hungry", "meal", "bread", "meat", "cheese", "stew", "soup", "sweetroll", "venison", "salmon", "apple" });
            add("#drink", { "drink", "ale", "mead", "wine", "beer", "thirsty", "brew", "tavern" });
            add("#magic", { "magic", "spell", "scroll", "enchantment", "wizard", "mage", "staff", "arcane", "college" });
            add("#potion", { "potion", "elixir", "alchemy", "alchemist", "poison", "ingredient" });
            add("#trade", { "sell", "selling", "sale", "buy", "buying", "cheap", "price", "gold", "offer", "offering", "merchant", "shop", "bargain", "ware" });
            add("#work", { "job", "hire", "hiring", "bounty", "quest", "task", "help" });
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

    // "(replying to Hod: the mill wheel is stuck again) come" -> "(replying to Hod) come".
    inline std::string Unquote(const std::string& a_text)
    {
        const auto at = std::min(a_text.find("(replying to "), a_text.find("(on "));
        if (at == std::string::npos) return a_text;
        std::size_t colon = std::string::npos;
        int deep = 0;
        for (auto i = at; i < a_text.size(); ++i) {
            if (a_text[i] == '(') ++deep;
            else if (a_text[i] == ':' && colon == std::string::npos && i > at + 13) colon = i;
            else if (a_text[i] == ')' && --deep == 0) return colon == std::string::npos ? a_text : a_text.substr(0, colon) + a_text.substr(i);
        }
        return a_text;
    }
    // What a post is known by wherever it is told (the channel, their own posts, SkyrimNet's history): its writer and words.
    inline std::uint64_t KeyOf(const std::string& a_who, const std::string& a_text)
    {
        std::uint64_t h = 1469598103934665603ull;
        const auto add = [&h](std::string_view a_s) { for (const char c : a_s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull; };
        add(Low(a_who)), add("|"), add(std::string_view(a_text).substr(0, 180));
        return h ? h : 1;
    }
    // The words of a post out of the event that told of it: '... [Chat] "words", with a picture (...)'.
    inline std::string Quoted(const std::string& a_event)
    {
        const auto from = a_event.find('"');
        if (from == std::string::npos) return {};
        auto to = a_event.find("\", with ", from + 1);
        if (to == std::string::npos) to = a_event.rfind('"');
        return to <= from ? std::string{} : a_event.substr(from + 1, to - from - 1);
    }
    // A post's own words: without when and where it was written, the post it answers (kept for what they wrote themselves), and, unless the talk is about pictures,
    // what a picture shows (its caption stays).
    inline std::string Plain(const std::string& a_text, bool a_pictures, bool a_quote)
    {
        std::string t = a_text;
        if (t.starts_with("[") && !t.starts_with("[picture") && t.find(']') != std::string::npos && t.find(']') < 60) t = t.substr(t.find(']') + 1);
        if (const auto at = a_quote ? std::string::npos : std::min(t.find("(replying to "), t.find("(on ")); at != std::string::npos && at < 70) {
            t = Unquote(t);   // whom it answers stays
        }
        if (a_pictures) return t;
        const auto from = t.find('['), to = t.rfind(']'), what = t.find("picture");
        if (from != std::string::npos && to != std::string::npos && what != std::string::npos && what > from && what - from < 14 && to > what) {
            std::string cap;
            if (const auto c = t.rfind("captioned \"", to); c != std::string::npos && c > from) cap = t.substr(c + 11, to - c - 11);
            t = t.substr(0, from) + cap + t.substr(to + 1);
        }
        return t;
    }
    // Whether two lines are the same post, or the same words by the same writer ("WTS iron dagger, 20 gold" again).
    inline bool Same(const Line& a, const Line& b)
    {
        if (a.id && a.id == b.id) return true;
        if (a.part != b.part || a.who != b.who) return false;
        const auto x = Words(a.text), y = Words(b.text);
        const std::set<std::string> p(x.begin(), x.end()), q(y.begin(), y.end());
        if (p.size() < 3 || q.size() < 3) return a.text == b.text;
        std::size_t both = 0;
        for (const auto& w : p) both += q.contains(w);
        return static_cast<double>(both) / static_cast<double>(p.size() + q.size() - both) >= 0.8;
    }
    // When a post was written, as people say it: "today 2:05 PM", "yesterday 9:40 PM", "Loredas, 21st of Last Seed, 9:40 PM".
    // Days since the game began, with the hour in the fraction; a_weekday 0 Sundas, a_day of the month from 1, a_month from 0.
    struct Today { double now = 0; int weekday = 0, day = 1, month = 0; };
    inline std::string Stamp(double a_at, const Today& a_t)
    {
        if (a_at < 0 || a_at > a_t.now + 0.01) return {};
        const int ago = static_cast<int>(std::floor(a_t.now)) - static_cast<int>(std::floor(a_at));
        const int minutes = std::clamp(static_cast<int>((a_at - std::floor(a_at)) * 1440.0), 0, 1439);
        const int hour = minutes / 60, minute = minutes % 60;
        const auto clock = std::to_string(hour % 12 ? hour % 12 : 12) + (minute < 10 ? ":0" : ":") + std::to_string(minute) + (hour < 12 ? " AM" : " PM");
        if (ago <= 0) return "today " + clock;
        if (ago == 1) return "yesterday " + clock;
        static constexpr const char* kDays[] = { "Sundas", "Morndas", "Tirdas", "Middas", "Turdas", "Fredas", "Loredas" };
        static constexpr std::pair<const char*, int> kMonths[] = { { "Morning Star", 31 }, { "Sun's Dawn", 28 }, { "First Seed", 31 }, { "Rain's Hand", 30 }, { "Second Seed", 31 }, { "Midyear", 30 },
            { "Sun's Height", 31 }, { "Last Seed", 31 }, { "Hearthfire", 30 }, { "Frostfall", 31 }, { "Sun's Dusk", 30 }, { "Evening Star", 31 } };
        int day = a_t.day - ago, month = std::clamp(a_t.month, 0, 11);
        while (day < 1) month = (month + 11) % 12, day += kMonths[month].second;
        const char* th = day % 10 == 1 && day != 11 ? "st" : day % 10 == 2 && day != 12 ? "nd" : day % 10 == 3 && day != 13 ? "rd" : "th";
        return std::string(kDays[((a_t.weekday - ago) % 7 + 7) % 7]) + ", " + std::to_string(day) + th + " of " + kMonths[month].first + ", " + clock;
    }

    // The last of what was said: it is what they answer.
    inline std::string Last(const std::string& a_heard)
    {
        const auto end = a_heard.find_last_not_of("\r\n ");
        if (end == std::string::npos) return {};
        const auto nl = a_heard.rfind('\n', end);
        return a_heard.substr(nl == std::string::npos ? 0 : nl + 1);
    }
    // The lines what was said touches, best first: shared words weigh by how rare they are among the lines, more in the last
    // sentence. a_have: lines that are given already.
    inline std::vector<std::size_t> Related(const std::vector<Line>& a_lines, const std::string& a_heard, const std::vector<std::string>& a_present, const std::vector<char>& a_have, std::size_t a_most, double a_floor)
    {
        // who speaks, and to whom, stands before each line ("Lydia: ...", "Lydia (to Farkas): ..."): not what they talk about
        std::set<std::string> present;
        for (const auto& name : a_present) for (auto& w : Words(name)) present.insert(std::move(w));
        std::string talk, last;
        for (std::size_t at = 0; at < a_heard.size();) {
            const auto end = std::min(a_heard.find('\n', at), a_heard.size());
            auto line = a_heard.substr(at, end - at);
            at = end + 1;
            if (const auto c = line.find(": "); c != std::string::npos && c < 70 && line.find_first_of(".!?") > c) {
                for (auto& w : Words(line.substr(0, c))) present.insert(std::move(w));
                line = line.substr(c + 2);
            }
            if (line.find_first_not_of("\r ") == std::string::npos) continue;
            talk += line + "\n";
            last = line;
        }
        const bool network = Network(talk), asks = last.find('?') != std::string::npos;
        const auto heard = Meant(talk), asked = Meant(last);
        // somebody beside them who is asked about counts; the two who talk do not
        std::set<std::string> both;
        for (std::size_t i = 0; i < a_present.size() && i < 2; ++i) for (auto& w : Words(a_present[i])) both.insert(std::move(w));
        if (asks) std::erase_if(present, [&](const std::string& w) { return asked.contains(w) && !both.contains(w); });
        const bool pictures = network || (asks && asked.contains("#pic"));
        std::vector<std::set<std::string>> words;
        std::unordered_map<std::string, int> in;   // how many lines have the word
        for (const auto& l : a_lines) {
            auto w = Meant(l.who + " " + l.role + " " + Plain(l.text, pictures, l.part != Part::Channel));
            for (const auto& x : w) ++in[x];
            words.push_back(std::move(w));
        }
        const double all = static_cast<double>(a_lines.size()) + 1.0;
        std::vector<std::pair<double, std::size_t>> found;
        for (std::size_t i = 0; i < a_lines.size(); ++i) {
            if (a_have[i] || a_lines[i].told) continue;
            double score = 0;
            int hits = 0, direct = 0;   // in all, and in what was said last
            std::set<std::string> writer;
            for (auto& w : Words(a_lines[i].who + " " + a_lines[i].role)) writer.insert(std::move(w));
            for (const auto& w : words[i]) {
                if (!heard.contains(w)) continue;
                // the names of those in the talk are said all the time: they tell nothing on their own
                if (present.contains(w)) { score += 0.4; continue; }
                const bool kind = w.starts_with('#');
                if (kind && !asks) continue;   // "a weapon" asked for finds the daggers; two talks that both have gold in them are not one
                if (!asks && !network && in[w] > 2 + static_cast<int>(a_lines.size()) / 40) continue;   // what everybody writes of
                ++hits;
                if (asked.contains(w)) ++direct;
                const double rare = std::log(all / in[w]);
                if (asked.contains(w)) score += writer.contains(w) ? 2.5 + rare * 1.5 : rare * 2.0;
                else score += rare * (writer.contains(w) ? 1.3 : 1.0);
            }
            // a question brings up what one word of it touches; anything else said needs two, one of them just now
            if (!direct || (!asks && hits < 2)) continue;
            if (a_lines[i].part == Part::Own) score *= 1.4;   // their own words first
            else if (a_lines[i].part == Part::About || a_lines[i].part == Part::Whisper) score *= 1.2;
            if (a_lines[i].stands) score += 0.5;
            score += 0.8 * static_cast<double>(i) / all;      // the newer of two alike
            if (score >= a_floor) found.emplace_back(score, i);
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second > b.second); });
        std::vector<std::size_t> out;
        for (const auto& [score, i] : found) {
            if (out.size() >= a_most || score < found.front().first * (network ? 0.4 : 0.55)) break;   // beside a good match a weak one is noise
            if (std::none_of(out.begin(), out.end(), [&](std::size_t k) { return Same(a_lines[k], a_lines[i]); })) out.push_back(i);
        }
        return out;
    }
    // Of lines that say the same (an offer posted again), the newest alone.
    inline void Once(const std::vector<Line>& a_lines, std::vector<char>& a_keep)
    {
        for (std::size_t i = a_lines.size(); i-- > 0;) {
            if (!a_keep[i]) continue;
            for (std::size_t k = 0; k < i; ++k) if (a_keep[k] && Same(a_lines[k], a_lines[i])) a_keep[k] = 0;
        }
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
                        out.network ? Quota{ 10, 6, 6, 6, 12, 8 } : Quota{ 3, 2, 2, 3, 3, 3 };
        if (out.network) out.picture = 180, out.all = 420;
        if (q.extra && Last(a_ask.heard).find('?') != std::string::npos) q.extra = 8;   // a question may need more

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
            if (a_lines[i].told) continue;   // it stands in the history they are given anyway
            if (a_lines[i].note && std::exchange(noted, true)) continue;
            if (n[a_lines[i].part] < most(a_lines[i].part)) keep[i] = 1, ++n[a_lines[i].part];
        }
        // the older lines the talk touches
        if (q.extra && !a_ask.heard.empty()) {
            for (const auto i : Related(a_lines, a_ask.heard, a_ask.present, keep, q.extra, out.network ? 1.5 : 2.8)) keep[i] = 1;
        }
        // their own open offers and searches: people come about them face to face
        if (a_ask.use == For::Talk) {
            std::size_t open = 0;
            for (std::size_t i = a_lines.size(); i-- > 0 && open < 2;) {
                if (a_lines[i].part != Part::Own || !a_lines[i].stands || a_lines[i].told) continue;
                ++open;
                if (a_ask.ownMax > 0) keep[i] = 1;
            }
        }
        Once(a_lines, keep);
        for (std::size_t i = 0; i < keep.size(); ++i) if (keep[i]) out.kept.push_back(i);
        return out;
    }

    // What a post's event tells SkyrimNet of a picture: the first words of what it shows.
    inline std::string Shows(const std::string& a_what) { return Short(a_what, 90); }
}
