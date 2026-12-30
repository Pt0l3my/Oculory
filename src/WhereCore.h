#pragma once
// Whereabouts (2.3.0), the part without the game: how openly somebody shows where they are, and when words give away a
// place that was kept back. Tested on its own (tests/live/where.cpp).
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace WhereCore
{
    enum Share : int { kPrivate = 0, kFriends = 1, kPublic = 2 };
    inline const char* NameOf(int a_s) { return a_s <= kPrivate ? "private" : a_s == kFriends ? "friends" : "public"; }
    inline int FromName(const std::string& a_s, int a_else) { return a_s == "private" ? kPrivate : a_s == "friends" ? kFriends : a_s == "public" ? kPublic : a_else; }

    inline std::uint32_t Hash(const std::string& a_s)   // the same in every session
    {
        std::uint32_t h = 2166136261u;
        for (const char c : a_s) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        return h ^ (h >> 15);
    }
    inline bool Has(const std::string& a_low, std::initializer_list<const char*> a_words)
    {
        return std::any_of(a_words.begin(), a_words.end(), [&](const char* w) { return a_low.find(w) != std::string::npos; });
    }
    // What somebody of this role would have chosen: a shop wants to be found, a thief does not. a_roll 0 to 99.
    inline int Choice(const std::string& a_lowRole, const std::string& a_group, std::uint32_t a_roll)
    {
        int open = 45, friends = 40;
        if (Has(a_lowRole, { "thief", "thieves", "assassin", "brotherhood", "nightingale", "fence", "smuggler", "vampire", "agent", "spy", "bandit", "skooma", "fugitive" })) open = 4, friends = 16;
        else if (Has(a_lowRole, { "innkeep", "merchant", "smith", "apothecary", "trader", "shop", "bard", "general goods", "tailor", "fletcher", "court", "steward" }) || a_group == "trader" || a_group == "questgiver") open = 76, friends = 19;
        else if (a_group == "court") open = 60, friends = 25;
        const int roll = static_cast<int>(a_roll % 100);
        return roll < open ? kPublic : roll < open + friends ? kFriends : kPrivate;
    }

    inline bool Word(const std::string& a_low, const std::string& a_word)   // as words of its own; both in small letters
    {
        if (a_word.size() < 4) return false;
        const auto letter = [&](std::size_t i) { return i < a_low.size() && (std::isalnum(static_cast<unsigned char>(a_low[i])) || static_cast<unsigned char>(a_low[i]) >= 0x80); };
        for (auto at = a_low.find(a_word); at != std::string::npos; at = a_low.find(a_word, at + 1)) {
            if ((!at || !letter(at - 1)) && !letter(at + a_word.size())) return true;
        }
        return false;
    }
    // 2.7.2: whether a post gives away where somebody is. Until then a name and that person's place anywhere in one post was
    // enough, so "Lydia made me do it #riften" under somebody's own selfie got her cursed. Now a sentence has to say it OF them
    // (kPlain: "Lydia is in Riften", "saw her at the inn"), or nearly (kPerhaps: a god reads it and may find nothing in it).
    // Never: a hashtag, a question, what is over ("was in Riften last week"), where the writer is themselves with them there.
    enum Told : int { kNo = 0, kPerhaps = 1, kPlain = 2 };
    inline bool In(const std::string& a_w, std::initializer_list<const char*> a_of)
    {
        return std::any_of(a_of.begin(), a_of.end(), [&](const char* w) { return a_w == w; });
    }
    // The words of a sentence; whoever it is about is "\1", their place "\2", "'s" a word of its own.
    inline std::vector<std::string> Tokens(std::string a_low, const std::vector<std::string>& a_names, const std::vector<std::string>& a_places)
    {
        const auto wordy = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80 || c == '\''; };
        const auto put = [&](const std::vector<std::string>& a_of, const char* a_mark) {
            auto all = a_of;
            std::sort(all.begin(), all.end(), [](const auto& x, const auto& y) { return x.size() > y.size(); });
            for (const auto& n : all) {
                if (n.empty()) continue;
                for (auto at = a_low.find(n); at != std::string::npos; at = a_low.find(n, at)) {
                    const bool cut = (!at || !wordy(a_low[at - 1])) && (at + n.size() >= a_low.size() || !wordy(a_low[at + n.size()]) || a_low[at + n.size()] == '\'');
                    if (!cut) ++at;
                    else a_low.replace(at, n.size(), a_mark), at += 1;
                }
            }
        };
        put(a_names, "\1"), put(a_places, "\2");
        std::vector<std::string> out;
        std::string w;
        const auto end = [&] {
            if (w.size() > 2 && w.ends_with("'s") && !In(w, { "it's", "that's", "let's" })) out.push_back(w.substr(0, w.size() - 2)), out.push_back("'s");
            else if (!w.empty()) out.push_back(w);
            w.clear();
        };
        for (std::size_t i = 0; i < a_low.size(); ++i) {
            const char c = a_low[i];
            if (c == '\1' || c == '\2') end(), out.push_back(std::string(1, c));
            else if (c == '@' || c == ',') end(), out.push_back(std::string(1, c));
            else if (wordy(c)) w += c;
            else end();
        }
        end();
        return out;
    }
    inline Told TellsSentence(const std::vector<std::string>& t, bool a_there)
    {
        const auto n = t.size();
        const auto any = [&](std::size_t a, std::size_t b, std::initializer_list<const char*> a_of) {
            for (auto i = a; i < b && i < n; ++i) if (In(t[i], a_of)) return true;
            return false;
        };
        const auto us = [](const std::string& w) { return In(w, { "i", "i'm", "im", "i've", "me", "my", "we", "we're", "we've", "us", "our", "myself" }); };
        // over, wished for, or not so
        if (any(0, n, { "not", "isn't", "isnt", "wasn't", "never", "ago", "yesterday", "once", "used", "left", "leaving", "if", "wish", "would", "dreamt", "dreamed", "born", "comes", "grew" })) return kNo;
        for (std::size_t i = 1; i < n; ++i) if (t[i - 1] == "last" && In(t[i], { "week", "month", "year", "summer", "winter", "time", "night" })) return kNo;
        Told best = kNo;
        for (std::size_t i = 0; i < n; ++i) {
            if (t[i] != "\1") continue;
            for (std::size_t j = 0; j < n; ++j) {
                if (t[j] != "\2") continue;
                // the word that puts somebody there, right before the place ("at the old", "in", "@")
                auto k = j;
                while (k && In(t[k - 1], { "the", "a", "that", "this", "old", "good", "dear", "her", "his", "their", "beautiful", "lovely", "sunny", "rainy", "smelly", "cold", "warm" })) --k;
                const std::string loc = k ? t[k - 1] : std::string{};
                const bool at = In(loc, { "in", "at", "inside", "near", "by", "outside", "behind", "around", "@", "under", "beside", "within" });
                const bool to = In(loc, { "to", "toward", "towards", "into", "for" });
                // where the writer is themselves, with them: their own whereabouts
                const bool with = (i && t[i - 1] == "with") || (i + 2 < n && In(t[i + 1], { "and", "&" }) && us(t[i + 2])) || (i > 1 && In(t[i - 1], { "and", "&" }) && us(t[i - 2]));
                const bool seen = i && (In(t[i - 1], { "saw", "seen", "found", "met", "spotted", "passed", "caught", "watched", "watching", "find", "visit", "see", "meet", "catch", "drew", "overheard" }) ||
                                           (i > 1 && In(t[i - 1], { "into", "for", "at", "on", "of" }) && In(t[i - 2], { "ran", "bumped", "walked", "look", "looking", "wave", "waved", "spied", "sight", "glimpse" })));
                if (i < j) {
                    if (any(i + 1, j, { "location", "whereabouts", "hideout", "address", "hiding", "lair" })) { best = kPlain; continue; }
                    if (!at && !to) continue;
                    const auto from = i + 1, till = k - 1;
                    if (till < from) { if (at) best = std::max(best, with ? a_there ? kNo : kPerhaps : kPlain); continue; }
                    if (any(from, till, { "because", "while", "when", "but", "so", "then", "makes", "made", "make", "told", "asked", "said", "says", "\1" })) continue;
                    bool mine = false, plain = true;
                    for (auto x = from; x < till; ++x) {
                        const auto& w = t[x];
                        if (us(w) && !(with && x == from + 1)) mine = true;
                        if (In(w, { "'s", "is", "are", "was", "be", "now", "right", "here", "there", "still", "back", "over", "down", "up", "out", "today", "tonight", "just", "again", "all", "alone", "currently", "always", "and", ",", "sits", "sit", "sat", "stands", "stood", "sleeps", "slept",
                                    "hides", "hid", "stays", "stayed", "lives", "lurks", "drinks", "drank", "eats", "ate", "shops", "walks", "walked", "waits", "went", "gone", "arrived", "holed", "camped", "spotted", "seen", "found", "has", "been", "got", "on", "way", "headed", "off", "her", "his", "their", "himself", "herself", "drunk", "asleep", "safe", "i", "me", "us", "we" }) ||
                            (w.size() > 4 && (w.ends_with("ing") || w.ends_with("ly")))) continue;
                        plain = false;
                    }
                    if (mine) continue;
                    if (with) { best = std::max(best, a_there ? kNo : kPerhaps); continue; }
                    if (to) { if (plain) best = std::max(best, kPerhaps); continue; }
                    if (plain || (seen && till - from <= 4)) best = kPlain;
                    else if (till - from <= 4) best = std::max(best, kPerhaps);
                } else {
                    if (any(j + 1, i, { "i", "i'm", "me", "because", "but", "\2" })) continue;
                    if (with || any(j + 1, i, { "we", "we're", "us" })) { best = std::max(best, a_there ? kNo : kPerhaps); continue; }
                    if (i - j > 6) continue;
                    if (any(j + 1, i, { "where", "find", "hides", "hiding", "has", "holds", "houses" })) best = kPlain;   // "Riften is where Lydia hides"
                    else if (at && i - j <= 2) best = std::max(best, kPerhaps);                                        // "in Riften, Lydia sings"
                }
            }
        }
        return best;
    }
    // a_low: the post in small letters; a_names: what they are called in it; a_there: the writer is there as well. The places
    // where everybody knows them to live and work do not count ("Hulda is at the Bannered Mare" tells nobody anything).
    inline Told GivesAway(const std::string& a_low, const std::vector<std::string>& a_names, const std::string& a_place, const std::string& a_town, const std::string& a_homePlace, const std::string& a_homeTown, bool a_there)
    {
        const auto bare = [](std::string s) { return s.rfind("the ", 0) == 0 ? s.substr(4) : s; };
        const auto place = bare(a_place), town = bare(a_town);
        std::vector<std::string> places;
        for (const auto& p : { place, town }) {
            if (p.size() >= 4 && p != bare(a_homePlace) && p != bare(a_homeTown) && Word(a_low, p)) places.push_back(p);
        }
        if (places.empty()) return kNo;
        // the sentences, without what is tagged
        std::vector<std::string> said(1);
        Told best = kNo;
        for (std::size_t i = 0; i < a_low.size(); ++i) {
            const auto c = a_low[i];
            if (c == '#') { while (i + 1 < a_low.size() && (std::isalnum(static_cast<unsigned char>(a_low[i + 1])) || a_low[i + 1] == '_' || a_low[i + 1] == '\'' || static_cast<unsigned char>(a_low[i + 1]) >= 0x80)) ++i; said.back() += ' '; continue; }
            if (a_low.compare(i, 3, "\xE2\x80\x99") == 0) { said.back() += '\'', i += 2; continue; }
            if (c == '?') { said.back() = "?" + said.back(), said.emplace_back(); continue; }
            if (c == '.' || c == '!' || c == '\n' || c == ';') { said.emplace_back(); continue; }
            said.back() += c;
        }
        bool before = false;   // the sentence before was about them: "Looking for Lydia? She is at the inn."
        for (const auto& s : said) {
            if (s.find_first_not_of(" ") == std::string::npos) continue;
            const bool asks = s[0] == '?';
            auto t = Tokens(asks ? s.substr(1) : s, a_names, places);
            const bool names = std::find(t.begin(), t.end(), "\1") != t.end();
            if (!asks) {
                if (names) best = std::max(best, TellsSentence(t, a_there));
                else if (before && !t.empty() && In(t[0], { "she", "he", "they", "she's", "he's", "they're" })) {
                    if (t[0].size() > 4 || t[0] == "he's") t.insert(t.begin() + 1, "is");
                    t[0] = "\1";
                    best = std::max(best, TellsSentence(t, a_there));
                }
            }
            before = names;
        }
        return best;
    }
}
