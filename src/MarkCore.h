#pragma once

// Words marked in a post, as on Discord (2.6.6): **bold**, *italic*, __underlined__, ~~struck out~~, `code`, ||hidden||, "> "
// a quote, and a post passed on (Forwarded from Name: "its words"). The page draws them; whoever is told of a post in a
// talk, a diary or on a small screen gets the words alone. No game in here: tests/live/marks.cpp.

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>

namespace MarkCore
{
    inline bool Wordy(char a_c) { return std::isalnum(static_cast<unsigned char>(a_c)) || a_c == '_'; }

    // Where the mark that opens at a_at closes: the text between is not empty and does not begin or end with a space.
    inline std::size_t Closes(const std::string& a_t, std::size_t a_at, std::string_view a_mark)
    {
        const auto from = a_at + a_mark.size();
        if (from >= a_t.size() || a_t[from] == ' ' || (a_at && Wordy(a_t[a_at - 1]) && a_mark != "`")) return std::string::npos;
        for (auto end = a_t.find(a_mark, from + 1); end != std::string::npos; end = a_t.find(a_mark, end + 1)) {
            if (a_t[end - 1] == ' ') continue;
            if (a_mark == "*" && ((end + 1 < a_t.size() && a_t[end + 1] == '*') || a_t[end - 1] == '*')) continue;   // half of a **
            return end;
        }
        return std::string::npos;
    }

    // The words without their marks. What is not closed stays as it is written ("5 * 3", "_").
    inline std::string Strip(std::string a_t)
    {
        if (a_t.starts_with("> ")) a_t.erase(0, 2);
        if (a_t.find_first_of("*_~`|") == std::string::npos) return a_t;
        for (std::size_t i = 0; i < a_t.size();) {
            bool gone = false;
            for (const std::string_view mark : { "**", "__", "~~", "||", "`", "*" }) {
                if (a_t.compare(i, mark.size(), mark) != 0) continue;
                const auto end = Closes(a_t, i, mark);
                if (end == std::string::npos) continue;
                a_t.erase(end, mark.size());
                a_t.erase(i, mark.size());
                gone = true;
                break;
            }
            if (!gone) ++i;
        }
        return a_t;
    }

    // Asterisks a model left in front of a message ("** well met"): off, unless they open a mark that closes.
    inline void Unlead(std::string& a_t)
    {
        while (!a_t.empty() && a_t.front() == '*') {
            const auto n = a_t.find_first_not_of('*');
            if (n == std::string::npos) return a_t.clear();
            if (n <= 2 && Closes(a_t, 0, n == 2 ? "**" : "*") != std::string::npos) return;
            a_t.erase(0, n);
            a_t.erase(0, std::min(a_t.find_first_not_of(' '), a_t.size()));
        }
    }

    struct Passed
    {
        std::string before, who, text;   // the words of whoever passed it on, whose it is, and what it says
    };
    inline std::optional<Passed> Forwarded(const std::string& a_t)
    {
        constexpr std::string_view kLead = "Forwarded from ";
        const auto at = a_t.find(kLead);
        if (at == std::string::npos || a_t.back() != '"') return std::nullopt;
        const auto from = at + kLead.size(), colon = a_t.find(": \"", from);
        if (colon == std::string::npos || colon == from || colon - from > 60 || colon + 4 > a_t.size() - 1) return std::nullopt;
        Passed out{ a_t.substr(0, at), a_t.substr(from, colon - from), a_t.substr(colon + 3, a_t.size() - colon - 4) };
        while (!out.before.empty() && out.before.back() == ' ') out.before.pop_back();
        return out;
    }
}
