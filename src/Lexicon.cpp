#include "Oculory.h"

// The Lexicon (2.3.0): Oculory's guide, begun by the Dwemer and kept by the gods in its margins: a page of linked entries
// (SKSE/Plugins/Oculory/lexicon.json, written by tools/lexicon/make_lexicon.py). An entry about something switched off is
// left out, and links to it are plain words. People of the channel can look things up in it: when somebody asks how
// something works, or what is allowed, the entry's few words go into the prompt of whoever answers. Any thread.

namespace
{
    std::mutex g_mx;
    json g_doc;   // {chapters, entries}

    bool Shown(const json& a_entry)
    {
        for (const auto& n : a_entry.value("needs", json::array())) {
            const auto v = n.is_string() ? Config::Get(n.get<std::string>()) : json();
            if (v.is_boolean() && !v.get<bool>()) return false;
        }
        return true;
    }
    bool Word(const std::string& a_text, const std::string& a_word)   // small letters, as a word of its own (a plural too)
    {
        for (auto at = a_text.find(a_word); at != std::string::npos; at = a_text.find(a_word, at + 1)) {
            const auto letter = [&](std::size_t i) { return i < a_text.size() && std::isalnum(static_cast<unsigned char>(a_text[i])); };
            if (at && letter(at - 1)) continue;
            const auto end = at + a_word.size();
            if (!letter(end) || (a_text[end] == 's' && !letter(end + 1))) return true;
        }
        return false;
    }
}

namespace Lexicon
{
    void Init()   // kDataLoaded
    {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        const auto path = std::filesystem::path(buf).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"Oculory" / L"lexicon.json";
        json doc;
        try {
            std::ifstream in(path);
            if (in) doc = json::parse(in);
        } catch (const std::exception& e) {
            logger::warn("Lexicon: it could not be read: {}", e.what());
        }
        std::scoped_lock lock(g_mx);
        g_doc = doc.is_object() ? doc : json::object();
        logger::info("Lexicon: {} entries", g_doc.value("entries", json::array()).size());
    }

    json Page()
    {
        std::scoped_lock lock(g_mx);
        json out = { { "chapters", g_doc.value("chapters", json::array()) }, { "entries", json::array() } };
        for (const auto& e : g_doc.value("entries", json::array())) {
            if (!Shown(e)) continue;
            auto x = e;
            x.erase("needs"), x.erase("brief");
            out["entries"].push_back(std::move(x));
        }
        return out;
    }

    // The entries a_text touches, the most particular first.
    json About(const std::string& a_text, std::size_t a_most)
    {
        json out = json::array();
        const auto low = Util::Lower(a_text);
        const auto today = Word(low, "host") || Word(low, "hosts") || Word(low, "hosting") || Word(low, "on duty") ? Contests::HostsText(false) : std::string{};   // 2.7.1: who they are today
        std::scoped_lock lock(g_mx);
        std::vector<std::pair<std::size_t, const json*>> found;   // the longest word that brings it up
        if (!g_doc.contains("entries")) return out;
        for (const auto& e : g_doc["entries"]) {
            if (!Shown(e)) continue;
            std::size_t best = 0;
            for (const auto& k : e.value("keys", json::array())) {
                if (k.is_string() && k.get_ref<const std::string&>().size() > best && Word(low, k.get_ref<const std::string&>())) best = k.get_ref<const std::string&>().size();
            }
            if (best) found.emplace_back(best, &e);
        }
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < found.size() && i < a_most; ++i) {
            const auto& e = *found[i].second;
            const auto id = e.value("id", std::string{});
            out.push_back({ { "id", id }, { "title", e.value("title", std::string{}) }, { "brief", e.value("brief", std::string{}) + (id == "hosts" && !today.empty() ? " " + today : "") } });
        }
        return out;
    }

    // What a_text asks about, looked up: two entries at most; [] when it asks nothing.
    json Look(const std::string& a_text)
    {
        const auto low = Util::Lower(a_text);
        const bool asks = low.find('?') != std::string::npos || Word(low, "how do") || Word(low, "what is") || Word(low, "rule") || Word(low, "allowed") || Word(low, "lexicon") || Word(low, "spam");
        return asks ? About(a_text, 2) : json::array();
    }

    // Quotes from it in a message (2.3.0): "[[spam|the entry on spam]]", "[[spam]]" or "[[Rules of conduct]]" becomes the words
    // alone, so whatever reads the message later (the log, a voice, a memory) reads plain text; what they lead to is
    // returned for the page ("spam~the entry on spam;..."), two at most. An entry that is not there: only the words.
    std::string Cite(std::string& a_text)
    {
        std::string out, refs;
        std::size_t at = 0, count = 0;
        while (true) {
            const auto open = a_text.find("[[", at);
            const auto close = open == std::string::npos ? open : a_text.find("]]", open + 2);
            if (close == std::string::npos) break;
            out += a_text.substr(at, open - at);
            at = close + 2;
            const auto inner = a_text.substr(open + 2, close - open - 2);
            const auto bar = inner.find('|');
            auto what = Util::Lower(Util::Trim(inner.substr(0, bar)));
            for (const char* p : { "the lexicon:", "lexicon:" }) {
                if (what.starts_with(p)) what = Util::Trim(what.substr(std::strlen(p)));
            }
            auto words = bar == std::string::npos ? std::string{} : Util::Trim(inner.substr(bar + 1));
            std::string id;
            {
                std::scoped_lock lock(g_mx);
                if (g_doc.contains("entries")) {
                    for (const auto& e : g_doc["entries"]) {
                        const auto title = e.value("title", std::string{});
                        if ((e.value("id", std::string{}) != what && Util::Lower(title) != what) || !Shown(e)) continue;
                        id = e.value("id", std::string{});
                        if (words.empty()) words = title;
                        break;
                    }
                }
            }
            if (words.empty()) words = bar == std::string::npos ? Util::Trim(inner) : what;
            std::erase_if(words, [](char c) { return c == ';' || c == '~' || c == '[' || c == ']' || c == '|'; });
            if (words.size() > 60) id.clear();   // a whole sentence in it is no quote
            out += words;
            if (id.empty() || words.empty() || count >= 2) continue;
            refs += (count++ ? ";" : "") + id + "~" + words;
        }
        if (at) a_text = out + a_text.substr(at);
        return refs;
    }

    json Entry(const std::string& a_id)
    {
        std::scoped_lock lock(g_mx);
        if (g_doc.contains("entries")) {
            for (const auto& e : g_doc["entries"]) {
                if (e.value("id", std::string{}) != a_id || !Shown(e)) continue;
                auto x = e;
                x.erase("needs"), x.erase("brief"), x.erase("keys");
                return x;
            }
        }
        return { { "id", a_id } };
    }
}
