#include "Oculory.h"

namespace
{
    struct Line
    {
        std::uint64_t id;
        std::string category;
        std::string speaker;
        std::string target;
        std::string text;
        std::int64_t time;   // unix ms
        bool old;
    };

    struct Recent
    {
        std::string speakerKey;
        std::string textKey;
        std::chrono::steady_clock::time_point when;
    };

    std::mutex g_mutex;
    std::deque<Line> g_lines;
    std::deque<Recent> g_recent;
    std::uint64_t g_nextId = 1;

    constexpr auto kDupWindow = 12s;
    constexpr auto kNotificationDupWindow = 1500ms;

    std::string TextKey(std::string_view text)
    {
        std::string out;
        out.reserve(text.size());
        bool space = false;
        for (unsigned char c : text) {
            if (std::isspace(c)) {
                space = !out.empty();
                continue;
            }
            // Punctuation and quotes differ between SN's line and the game's subtitle of it.
            if (std::ispunct(c) && c < 0x80) continue;
            if (space) out.push_back(' ');
            space = false;
            out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    }

    json ToJson(const Line& l)
    {
        return { { "id", l.id }, { "cat", l.category }, { "speaker", l.speaker }, { "target", l.target },
            { "text", l.text }, { "time", l.time }, { "old", l.old } };
    }

    // 2.3.0: the channel a line belongs to; each keeps its own last historyLines. g_mutex held for the rest.
    std::map<std::string, std::size_t> g_count;
    int g_batch = 0;
    std::vector<json> g_held;
    json g_boxed = json::array();   // 2.6.4: the save's own (Load), until Restore
    constexpr std::size_t kBoxKept = 400;
    std::string ChannelOf(const Line& l)
    {
        if (l.category == Chat::kWorld) return l.target.starts_with("trade") ? "trade" : "world";
        if (l.category == Chat::kWhisper || l.category == "party" || l.category == "faction") return l.category;
        return "game";
    }
    void TrimLocked(const std::string& a_channel)
    {
        const auto max = static_cast<std::size_t>(Config::HistoryLines());
        auto& n = g_count[a_channel];
        for (auto it = g_lines.begin(); n > max && it != g_lines.end();) {
            if (ChannelOf(*it) == a_channel) it = g_lines.erase(it), --n;
            else ++it;
        }
    }

    std::int64_t NowMs()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    }
}

namespace Chat
{
    void Add(std::string_view category, std::string_view a_speaker, std::string_view a_text, std::string_view target, bool old, std::int64_t a_timeMs)
    {
        // Every line passes here: whatever came from game data in another code page reaches the page as UTF-8.
        const auto speakerText = Util::GameText(a_speaker);
        const auto bodyText = Util::GameText(a_text);
        const std::string_view speaker = speakerText;
        auto clean = Util::Trim(bodyText);
        if (clean.empty()) return;

        Line line;
        {
            std::lock_guard lk(g_mutex);
            const auto now = std::chrono::steady_clock::now();
            const bool notification = category == kNotification;
            const auto window = notification ? std::chrono::steady_clock::duration(kNotificationDupWindow) : kDupWindow;
            while (!g_recent.empty() && now - g_recent.front().when > kDupWindow) g_recent.pop_front();

            // The player's line is echoed when sent and again when SN reports it, under whatever name SN uses.
            // A whisper and its answer have the same speaker (the other person); the direction tells them apart.
            const std::string speakerKey = category == kSnPlayer ? "\x01player" :
                                           category == kWhisper  ? Util::Lower(Util::Trim(speaker)) + "\x01" + std::string(target) :
                                                                   Util::Lower(Util::Trim(speaker));
            const std::string textKey = TextKey(clean);
            // 2.6.4: SkyrimNet's history after a load: what the save has put back is not said twice
            if (old && a_timeMs == 0 && category.starts_with("sn_")) {
                int looked = 0;
                for (auto it = g_lines.rbegin(); it != g_lines.rend() && looked < 400; ++it) {
                    if (!it->category.starts_with("sn_")) continue;
                    ++looked;
                    if (it->category == category && TextKey(it->text) == textKey) return;
                }
            }
            if (!old) {
                for (const auto& r : g_recent) {
                    if (r.textKey == textKey && r.speakerKey == speakerKey && now - r.when <= window) return;
                }
                g_recent.push_back({ speakerKey, textKey, now });
            }

            line = { g_nextId++, std::string(category), Util::Trim(speaker), Util::Trim(target), std::move(clean), a_timeMs > 0 ? a_timeMs : NowMs(), old };
            g_lines.push_back(line);
            ++g_count[ChannelOf(line)];
            TrimLocked(ChannelOf(line));
            if (g_batch > 0) {
                g_held.push_back(ToJson(line));
                return;
            }
        }
        if (auto* host = Hosts::Get()) {
            host->Call("cbAdd", Util::Dump(ToJson(line)));
        }
    }

    void System(std::string_view text) { Add(kSystem, "", text); }

    // 2.6.6: a World post is known by "|id=N" in its target
    static bool IsPost(const Line& a_line, std::uint32_t a_post)
    {
        if (a_line.category != kWorld) return false;
        const auto key = "|id=" + std::to_string(a_post);
        const auto at = a_line.target.find(key);
        return at != std::string::npos && (at + key.size() == a_line.target.size() || a_line.target[at + key.size()] == '|');
    }
    void ChangePost(std::uint32_t a_post, const std::string& a_text, const std::string& a_target)
    {
        json out;
        {
            std::lock_guard lk(g_mutex);
            const auto it = std::find_if(g_lines.rbegin(), g_lines.rend(), [&](const Line& l) { return IsPost(l, a_post); });
            if (it == g_lines.rend()) return;
            it->text = Util::Trim(Util::GameText(a_text)), it->target = a_target;
            out = ToJson(*it);
        }
        if (auto* host = Hosts::Get()) host->Call("cbEdit", Util::Dump(out));
    }
    void RemovePost(std::uint32_t a_post)
    {
        {
            std::lock_guard lk(g_mutex);
            const auto it = std::find_if(g_lines.begin(), g_lines.end(), [&](const Line& l) { return IsPost(l, a_post); });
            if (it == g_lines.end()) return;
            --g_count[ChannelOf(*it)];
            g_lines.erase(it);
        }
        if (auto* host = Hosts::Get()) host->Call("cbGone", Util::Dump(json{ { "id", a_post } }));
    }

    void Clear()
    {
        {
            std::lock_guard lk(g_mutex);
            g_lines.clear();
            g_count.clear();
            g_recent.clear();
        }
        if (auto* host = Hosts::Get()) {
            host->Call("cbClear", "");
        }
    }

    void Trim()
    {
        std::lock_guard lk(g_mutex);
        std::vector<std::string> all;
        for (const auto& [c, n] : g_count) all.push_back(c);
        for (const auto& c : all) TrimLocked(c);
    }

    Batch::Batch()
    {
        std::lock_guard lk(g_mutex);
        ++g_batch;
    }
    Batch::~Batch()
    {
        std::vector<json> held;
        {
            std::lock_guard lk(g_mutex);
            if (--g_batch > 0) return;
            held.swap(g_held);
            // 2.6.4: by when they were said. Each kind of chat puts its own back, one after the other, and the last one's
            // (the whispers) stood below everything else, as if just written.
            std::stable_sort(g_lines.begin(), g_lines.end(), [](const Line& a, const Line& b) { return a.time < b.time; });
        }
        std::stable_sort(held.begin(), held.end(), [](const json& a, const json& b) { return a["time"].get<std::int64_t>() < b["time"].get<std::int64_t>(); });
        auto* host = Hosts::Get();
        for (std::size_t i = 0; host && i < held.size(); i += 100) {
            json some = json::array();
            for (std::size_t k = i; k < std::min(held.size(), i + 100); ++k) some.push_back(std::move(held[k]));
            host->Call("cbMany", Util::Dump(json{ { "messages", some } }));
        }
    }

    json Save()
    {
        std::lock_guard lk(g_mutex);
        json out = json::array();
        for (auto it = g_lines.rbegin(); it != g_lines.rend() && out.size() < kBoxKept; ++it) {
            if (ChannelOf(*it) == "game") out.push_back({ it->category, it->speaker, it->target, it->text, it->time });
        }
        std::reverse(out.begin(), out.end());
        return out;
    }
    void Load(const json& a_lines)
    {
        std::lock_guard lk(g_mutex);
        g_boxed = a_lines.is_array() ? a_lines : json::array();
    }
    void Restore()
    {
        json lines = json::array();
        {
            std::lock_guard lk(g_mutex);
            lines.swap(g_boxed);
        }
        for (const auto& l : lines) {
            if (!l.is_array() || l.size() != 5 || !l[0].is_string() || !l[1].is_string() || !l[2].is_string() || !l[3].is_string() || !l[4].is_number_integer()) continue;
            Add(l[0].get<std::string>(), l[1].get<std::string>(), l[3].get<std::string>(), l[2].get<std::string>(), true, std::max<std::int64_t>(1, l[4].get<std::int64_t>()));
        }
    }

    json Backlog()
    {
        std::lock_guard lk(g_mutex);
        json arr = json::array();
        for (const auto& l : g_lines) arr.push_back(ToJson(l));
        return arr;
    }
}
