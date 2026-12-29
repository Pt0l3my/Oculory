#include "Oculory.h"

#include <chrono>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <random>

// The memes of the day (2.2.1), for World chat's posts and captions (wcModernMemes) and SkyrimNet's talks (wcMemeTalk).
// Named in a list, a model drops them anywhere ("skibidi" at the end of a sentence); so each comes with a guide: what
// it means, when and what for people use it in a message, and how they say it out loud. They are in a file of their own
// (SKSE/Plugins/Oculory/modern_memes.json), since memes age: anyone can add the next ones. A turn gets a handful of
// them, not those just used nor those it was given lately, first those the last messages call for (someone said seven).

namespace
{
    struct Entry
    {
        std::string id, line, means, post, say;
        std::vector<std::string> spot, cue;   // small letters
    };
    std::mutex g_mx;
    std::vector<Entry> g_entries;
    std::filesystem::file_time_type g_stamp{};
    bool g_read = false;
    std::deque<std::string> g_given[2];                                                         // ids lately given: posts, talks
    std::map<std::uint32_t, std::pair<std::chrono::steady_clock::time_point, std::string>> g_talk;   // one answer's prompt may be made more than once

    std::filesystem::path File()
    {
        wchar_t buf[MAX_PATH]{};
        const auto n = ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(std::wstring(buf, n)).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"modern_memes.json";
    }
    std::vector<std::string> Words(const json& a_entry, const char* a_key)
    {
        std::vector<std::string> out;
        const auto it = a_entry.find(a_key);
        if (it == a_entry.end() || !it->is_array()) return out;
        for (const auto& w : *it) {
            if (w.is_string() && !w.get<std::string>().empty()) out.push_back(Util::Lower(w.get<std::string>()));
        }
        return out;
    }
    void Read()   // g_mx held: the file, when it is new or changed
    {
        std::error_code ec;
        const auto path = File();
        const auto stamp = std::filesystem::last_write_time(path, ec);
        if (g_read && (ec || stamp == g_stamp)) return;
        g_read = true;
        if (ec) {
            logger::info("Modern memes: no Data/SKSE/Plugins/Oculory/modern_memes.json");
            return;
        }
        g_stamp = stamp;
        try {
            std::ifstream in(path);
            const auto j = json::parse(in);
            std::vector<Entry> all;
            for (const auto& m : j.value("memes", json::array())) {
                if (!m.is_object()) continue;
                Entry e{ Util::JStr(m, "id"), Util::JStr(m, "line"), Util::JStr(m, "means"), Util::JStr(m, "post"), Util::JStr(m, "say"), Words(m, "spot"), Words(m, "cue") };
                if (e.line.empty() || e.means.empty()) continue;
                if (e.id.empty()) e.id = e.line;
                if (e.spot.empty()) e.spot.push_back(Util::Lower(e.line));
                all.push_back(std::move(e));
            }
            g_entries = std::move(all);
            logger::info("Modern memes: {} in modern_memes.json", g_entries.size());
        } catch (const std::exception& e) {
            logger::warn("Modern memes: modern_memes.json could not be read, the ones read before stay: {}", e.what());
        }
    }
    bool Letter(char a_c) { return std::isalnum(static_cast<unsigned char>(a_c)) != 0; }
    // a_word in a_text (both in small letters), from the start of a word ("tuff" is not in "stuff"); a_whole: to its end too.
    bool Has(const std::string& a_text, const std::string& a_word, bool a_whole)
    {
        for (auto at = a_text.find(a_word); at != std::string::npos; at = a_text.find(a_word, at + 1)) {
            if (at > 0 && Letter(a_text[at - 1]) && Letter(a_word.front())) continue;
            const auto end = at + a_word.size();
            if (a_whole && end < a_text.size() && Letter(a_text[end])) continue;
            return true;
        }
        return false;
    }
    std::mt19937& Rng()
    {
        static std::mt19937 rng{ std::random_device{}() };
        return rng;
    }
    json Pick(bool a_talk, std::size_t a_count, const std::string& a_recent)   // g_mx held
    {
        Read();
        const auto recent = Util::Lower(a_recent);
        auto& given = g_given[a_talk ? 1 : 0];
        const auto any = [&](const std::vector<std::string>& a_words, bool a_whole) {
            return std::any_of(a_words.begin(), a_words.end(), [&](const std::string& w) { return Has(recent, w, a_whole); });
        };
        std::vector<const Entry*> called, others;
        for (const auto& e : g_entries) {
            if ((a_talk ? e.say : e.post).empty() || any(e.spot, false)) continue;
            if (any(e.cue, true)) called.push_back(&e);
            else if (std::find(given.begin(), given.end(), e.id) == given.end()) others.push_back(&e);
        }
        std::shuffle(others.begin(), others.end(), Rng());
        called.insert(called.end(), others.begin(), others.end());
        json out = json::array();
        for (std::size_t i = 0; i < called.size() && i < a_count; ++i) {
            const auto& e = *called[i];
            out.push_back({ { "line", e.line }, { "means", e.means }, { "how", a_talk ? e.say : e.post } });
            given.push_back(e.id);
        }
        while (given.size() > g_entries.size() / 2) given.pop_front();   // half of them rest
        return out;
    }
}

namespace ModernMemes
{
    json Offer(bool a_talk, std::size_t a_count, const std::string& a_recent)
    {
        std::scoped_lock lock(g_mx);
        return Pick(a_talk, a_count, a_recent);
    }
    std::string ForTalk(std::uint32_t a_actor, int a_chance)
    {
        const auto now = std::chrono::steady_clock::now();
        std::scoped_lock lock(g_mx);
        if (const auto it = g_talk.find(a_actor); it != g_talk.end() && now - it->second.first < std::chrono::seconds(12)) return it->second.second;
        std::string text;
        if (std::uniform_int_distribution<int>(1, 100)(Rng()) <= a_chance) {
            for (const auto& m : Pick(true, 3, {})) {
                text += "- \"" + m["line"].get<std::string>() + "\": " + m["means"].get<std::string>() + ". When: " + m["how"].get<std::string>() + ".\n";
            }
        }
        if (g_talk.size() > 200) g_talk.clear();
        g_talk[a_actor] = { now, text };
        return text;
    }
    std::size_t Count()
    {
        std::scoped_lock lock(g_mx);
        Read();
        return g_entries.size();
    }
}
