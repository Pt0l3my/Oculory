#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <set>
#include <string>
#include <utility>

// What waits for you, kept and counted (2.7.1). Something goes off the number only when you have seen it (its list opened),
// answered it, or marked it as read; nothing else changes the number. Game-free: tests/live/notices.cpp runs it.
namespace NoticesCore
{
    struct Item
    {
        std::uint32_t id = 0;
        std::string kind;          // whisper, post, wall, friend, invite (one that ran out), achievement
        std::string who, text;
        std::int64_t ms = 0;
        bool fresh = true;
        std::uint32_t post = 0;    // the post's number, to show it
    };
    class Box
    {
    public:
        static constexpr std::size_t kMost = 60;
        std::uint32_t Add(std::string a_kind, std::string a_who, std::string a_text, std::int64_t a_ms, std::uint32_t a_post)
        {
            m_items.push_back({ m_next++, std::move(a_kind), std::move(a_who), std::move(a_text), a_ms, true, a_post });
            while (m_items.size() > kMost) {   // the oldest read one goes first: an unread one is not lost to a busy evening
                const auto it = std::find_if(m_items.begin(), m_items.end(), [](const Item& i) { return !i.fresh; });
                m_items.erase(it == m_items.end() ? m_items.begin() : it);
            }
            return m_items.back().id;
        }
        bool Seen(const std::set<std::uint32_t>& a_ids) { return Mark([&](const Item& i) { return a_ids.contains(i.id); }); }
        bool SeenAll() { return Mark([](const Item&) { return true; }); }
        // You wrote to them: a_post answers that post; 0, a whisper: what they whispered.
        bool Answered(const std::string& a_who, std::uint32_t a_post)
        {
            return Mark([&](const Item& i) { return a_post ? i.post == a_post : i.kind == "whisper" && Low(i.who) == Low(a_who); });
        }
        int Fresh(std::initializer_list<const char*> a_kinds) const
        {
            return static_cast<int>(std::count_if(m_items.begin(), m_items.end(), [&](const Item& i) { return i.fresh && std::any_of(a_kinds.begin(), a_kinds.end(), [&](const char* k) { return i.kind == k; }); }));
        }
        const std::deque<Item>& Items() const { return m_items; }
        void Put(Item a_i)   // from a save
        {
            a_i.id = m_next++;
            m_items.push_back(std::move(a_i));
        }
        void Clear() { m_items.clear(); }   // the numbers go on: a page may still speak of an old one

    private:
        template <class F>
        bool Mark(F a_which)
        {
            bool changed = false;
            for (auto& i : m_items) {
                if (i.fresh && a_which(i)) i.fresh = false, changed = true;
            }
            return changed;
        }
        static std::string Low(std::string a_s)
        {
            for (auto& c : a_s) {
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
            }
            return a_s;
        }
        std::deque<Item> m_items;   // oldest first
        std::uint32_t m_next = 1;
    };
}
