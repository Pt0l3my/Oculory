#include "Oculory.h"
#include "NoticesCore.h"

// Notices (2.1.6): what waits for you on Oculory, counted in red on your avatar beside the chatbox, on Oculory's SkyBook
// tab and on the small avatar there: whispers to you, answers to your posts and posts that call you (@your name), what
// people write on your page, friend requests, friend requests answered, invitations to a group, achievements of yours.
//  - 2.7.1: the number stands until you have seen what it counts: its list beside your avatar or SkyBook's Notifications
//    opened, a post or whisper answered, "Mark as read". Opening the chatbox changes nothing. A friend request or an
//    invitation counts until it is answered; an invitation that runs out leaves a line that says so.
//  - 2.2.0: a click on the number beside the chatbox lists them there, with their answers.
//  - The last sixty, kept with the save (2.7.1).

namespace
{
    std::mutex g_mx;
    NoticesCore::Box g_box;   // g_mx
    std::atomic<bool> g_dirty{ true };

    bool On()
    {
        const auto v = Config::Get("noticeBadges");
        return !v.is_boolean() || v.get<bool>();
    }
}

namespace Notices
{
    void Add(const std::string& a_kind, const std::string& a_who, const std::string& a_text, std::uint32_t a_post)
    {
        if (a_who.empty()) return;
        {
            std::scoped_lock lock(g_mx);
            g_box.Add(a_kind, a_who, Util::Utf8Prefix(a_text, 200), std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(), a_post);
        }
        Touch();
    }

    void Ping(const std::string& a_kind, const std::string& a_who, const std::string& a_text, const std::string& a_where)
    {
        const auto flag = [](const char* a_key) { const auto v = Config::Get(a_key); return !v.is_boolean() || v.get<bool>(); };
        if (a_who.empty() || !flag("wcPing") || (a_kind == "whisper" && !flag("wcPingWhispers"))) return;
        Util::RunOnGameThread([who = a_who, text = Util::Utf8Prefix(a_text, 260), where = a_where, card = flag("wcPingCard")] {
            const bool looking = UIState::IsOpen() || Browser::IsOpen();
            static std::chrono::steady_clock::time_point s_last{};
            const auto now = std::chrono::steady_clock::now();
            const auto v = Config::Get("wcPingVolume");
            const int volume = std::clamp(v.is_number() ? v.get<int>() : 60, 0, 100);
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (volume > 0 && player && now - s_last > std::chrono::milliseconds(2500)) {   // several at once ring once
                s_last = now;
                static RE::BSSoundHandle s_handle;
                if (Util::SoundFromFile(s_handle, "Sound\\FX\\Oculory\\ping.wav")) {
                    if (auto* root = player->Get3D(false)) s_handle.SetObjectToFollow(root);
                    s_handle.SetVolume(static_cast<float>(volume) / 100.0f * (looking ? 0.6f : 1.0f));
                    s_handle.Play();
                }
            }
            if (card && !looking) {
                if (auto* host = Hosts::Get()) host->Call("cbPinged", Util::Dump(json{ { "who", who }, { "text", text }, { "where", where } }));
            }
        });
    }

    // From a page: "" everything ("Mark as read"), or the numbers of those whose list has been looked at: [3, 5].
    void Seen(const std::string& a_which)
    {
        bool changed = false;
        if (a_which.empty()) {
            std::scoped_lock lock(g_mx);
            changed = g_box.SeenAll();
        } else {
            std::set<std::uint32_t> ids;
            try {
                for (const auto& i : json::parse(a_which)) {
                    if (i.is_number_unsigned()) ids.insert(i.get<std::uint32_t>());
                }
            } catch (...) {}
            std::scoped_lock lock(g_mx);
            changed = g_box.Seen(ids);
        }
        if (changed) Touch();
    }
    void Answered(const std::string& a_who, std::uint32_t a_post)
    {
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            changed = g_box.Answered(a_who, a_post);
        }
        if (changed) Touch();
    }

    json State()
    {
        int whispers = 0, posts = 0, friends = 0, honours = 0, over = 0;   // 2.3.0: honours: achievements of yours
        json list = json::array();
        {
            std::scoped_lock lock(g_mx);
            whispers = g_box.Fresh({ "whisper" }), posts = g_box.Fresh({ "post", "wall" }), friends = g_box.Fresh({ "friend" }), honours = g_box.Fresh({ "achievement" }), over = g_box.Fresh({ "invite" });
            for (auto it = g_box.Items().rbegin(); it != g_box.Items().rend(); ++it) {
                list.push_back({ { "n", it->id }, { "kind", it->kind }, { "who", it->who }, { "text", it->text }, { "ms", it->ms }, { "fresh", it->fresh }, { "id", it->post } });
            }
        }
        const int requests = Friends::On() ? static_cast<int>(Friends::State().value("incoming", json::array()).size()) : 0;
        const int invites = (Party::State().contains("invite") ? 1 : 0) + over;
        const int total = On() ? whispers + posts + friends + honours + requests + invites : 0;
        return { { "n", total }, { "whispers", whispers }, { "posts", posts }, { "friends", friends }, { "honours", honours }, { "requests", requests }, { "invites", invites }, { "list", list } };
    }

    void Touch() { g_dirty = true; }

    // Game thread, once a second and when a page has loaded (a_force).
    void Push(bool a_force)
    {
        if (!g_dirty.exchange(false) && !a_force) return;
        if (auto* host = Hosts::Get()) host->Call("cbNotices", Util::Dump(State()));
    }

    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_box.Clear();
        g_dirty = true;
    }

    // 2.7.1: with the save: the unread ones, and a few of those before them.
    json Save()
    {
        json out = json::array();
        std::scoped_lock lock(g_mx);
        const auto& items = g_box.Items();
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& it = items[i];
            if (it.fresh || i + 10 >= items.size()) out.push_back({ { "kind", it.kind }, { "who", it.who }, { "text", it.text }, { "ms", it.ms }, { "fresh", it.fresh }, { "post", it.post } });
        }
        return out;
    }
    void Load(const json& a_j)
    {
        std::scoped_lock lock(g_mx);
        g_box.Clear();
        for (const auto& i : a_j.is_array() ? a_j : json::array()) {
            NoticesCore::Item it;
            it.kind = Util::JStr(i, "kind"), it.who = Util::JStr(i, "who"), it.text = Util::JStr(i, "text");
            it.ms = i.value("ms", std::int64_t{ 0 }), it.fresh = i.value("fresh", false), it.post = i.value("post", 0u);
            if (!it.kind.empty() && !it.who.empty()) g_box.Put(std::move(it));
        }
        g_dirty = true;
    }
}
