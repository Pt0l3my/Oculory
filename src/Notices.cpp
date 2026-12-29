#include "Oculory.h"

// Notices (2.1.6): what waits for you on Oculory, counted in red on your avatar beside the chatbox, on Oculory's SkyBook
// tab and on your own page there: whispers to you, answers to your posts and posts that call you (@your name), friend
// requests, friend requests answered, and invitations to a group.
//  - Whispers and posts count until you have the chatbox open; everything until you open your page on SkyBook (or its
//    Notifications). A friend request or an invitation counts until it is answered or runs out.
//  - 2.2.0: a click on the number beside the chatbox lists them there, with their answers.
//  - Kept for this game session, the last forty.

namespace
{
    struct Item
    {
        std::string kind;   // whisper, post, friend
        std::string who, text;
        std::int64_t ms = 0;
        bool fresh = true;
        std::uint32_t post = 0;   // 2.2.0: the post's number, to show it
    };
    std::mutex g_mx;
    std::deque<Item> g_items;   // g_mx; oldest first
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
            Item i{ a_kind, a_who, Util::Utf8Prefix(a_text, 200), std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(), true, a_post };
            // read as it comes: the box is open
            if (a_kind != "friend" && UIState::IsOpen()) i.fresh = false;
            g_items.push_back(std::move(i));
            while (g_items.size() > 40) g_items.pop_front();
        }
        Touch();
    }

    void Seen(bool a_all)
    {
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            for (auto& i : g_items) {
                if (!i.fresh || (!a_all && i.kind == "friend")) continue;
                i.fresh = false;
                changed = true;
            }
        }
        if (changed) Touch();
    }

    json State()
    {
        int whispers = 0, posts = 0, friends = 0, honours = 0;   // 2.3.0: honours: achievements of yours
        json list = json::array();
        {
            std::scoped_lock lock(g_mx);
            for (auto it = g_items.rbegin(); it != g_items.rend(); ++it) {
                if (it->fresh) ++(it->kind == "whisper" ? whispers : it->kind == "post" || it->kind == "wall" ? posts : it->kind == "achievement" ? honours : friends);
                list.push_back({ { "kind", it->kind }, { "who", it->who }, { "text", it->text }, { "ms", it->ms }, { "fresh", it->fresh }, { "id", it->post } });
            }
        }
        const int requests = Friends::On() ? static_cast<int>(Friends::State().value("incoming", json::array()).size()) : 0;
        const int invites = Party::State().contains("invite") ? 1 : 0;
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
        g_items.clear();
        g_dirty = true;
    }
}
