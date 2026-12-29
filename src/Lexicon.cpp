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

    // What a_text asks about, looked up: [{title, brief}], two at most; [] when it asks nothing.
    json Look(const std::string& a_text)
    {
        json out = json::array();
        const auto low = Util::Lower(a_text);
        const bool asks = low.find('?') != std::string::npos || Word(low, "how do") || Word(low, "what is") || Word(low, "rule") || Word(low, "allowed") || Word(low, "lexicon") || Word(low, "spam");
        if (!asks) return out;
        std::scoped_lock lock(g_mx);
        std::vector<std::pair<std::size_t, const json*>> found;   // the longest word that brings it up: the most particular first
        const auto entries = g_doc.value("entries", json::array());
        for (const auto& e : entries) {
            if (!Shown(e)) continue;
            std::size_t best = 0;
            for (const auto& k : e.value("keys", json::array())) {
                if (k.is_string() && k.get_ref<const std::string&>().size() > best && Word(low, k.get_ref<const std::string&>())) best = k.get_ref<const std::string&>().size();
            }
            if (best) found.emplace_back(best, &e);
        }
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < found.size() && i < 2; ++i) out.push_back({ { "title", found[i].second->value("title", std::string{}) }, { "brief", found[i].second->value("brief", std::string{}) } });
        return out;
    }
}
