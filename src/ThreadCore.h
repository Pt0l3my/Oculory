#pragma once
// World chat's merged turns (2.7.0): one answer of the model with a stretch of talk in it, whose messages answer each other,
// and lines of other business that rode along (news, an ad, a god's word). The part without the game: tested on its own
// (tests/live/threads.cpp). WorldChat.cpp feeds it.
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace ThreadCore
{
    inline std::string Trim(const std::string& a)
    {
        const auto i = a.find_first_not_of(" \t\r\n"), j = a.find_last_not_of(" \t\r\n");
        return i == std::string::npos ? std::string{} : a.substr(i, j - i + 1);
    }
    inline std::string Low(std::string a)
    {
        for (char& c : a) c = static_cast<unsigned char>(c) < 0x80 ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : c;
        return a;
    }

    // One piece of business that rides along: news (nobody's name in front), or somebody's one message.
    struct Want
    {
        bool news = false;
        std::string to;
    };
    struct Parts
    {
        std::string talk;                  // what is left: the talk itself
        std::vector<std::string> extra;    // for each want its line without the letter, "" when there was none
    };
    // The answer taken apart: "A| [News] ..." is the first want's line, "B| [Trade] Belethor: ..." the second's. A letter
    // the model left out is forgiven where the line can only be that one: news, or a message by whom only the want names
    // (a_writers: who writes the talk).
    inline Parts Take(const std::string& a_text, const std::vector<Want>& a_wants, const std::vector<std::string>& a_writers)
    {
        Parts out;
        out.extra.resize(a_wants.size());
        std::vector<std::string> talk;
        for (std::size_t at = 0; at < a_text.size();) {
            const auto nl = a_text.find('\n', at);
            auto line = Trim(a_text.substr(at, nl == std::string::npos ? std::string::npos : nl - at));
            at = nl == std::string::npos ? a_text.size() : nl + 1;
            if (line.empty()) continue;
            std::size_t i = 0;
            while (i < line.size() && (line[i] == '-' || line[i] == '*' || line[i] == '(' || line[i] == ' ')) ++i;
            if (i + 1 < line.size() && line[i] >= 'A' && line[i] <= 'Z') {
                std::size_t k = i + 1;
                while (k < line.size() && (line[k] == ' ' || line[k] == '*')) ++k;
                const auto which = static_cast<std::size_t>(line[i] - 'A');
                if (k < line.size() && (line[k] == '|' || line[k] == ')' || line[k] == ':' || line[k] == '.') && which < a_wants.size()) {
                    const auto rest = Trim(line.substr(k + 1).substr(std::min(line.size() - k - 1, line.substr(k + 1).find_first_not_of(" *|"))));
                    if (!rest.empty() && out.extra[which].empty()) out.extra[which] = rest;
                    continue;   // a second one of the same letter is nobody's
                }
            }
            talk.push_back(line);
        }
        for (std::size_t w = 0; w < a_wants.size(); ++w) {
            if (!out.extra[w].empty()) continue;
            const auto to = Low(a_wants[w].to);
            const bool writes = std::any_of(a_writers.begin(), a_writers.end(), [&](const std::string& n) { return Low(n) == to; });
            for (auto it = talk.begin(); it != talk.end(); ++it) {
                const auto low = Low(*it);
                const auto close = low.find(']');
                const bool his = a_wants[w].news ? low.starts_with("[news]") : !to.empty() && !writes && (low.starts_with(to + ":") || (close != std::string::npos && Trim(low.substr(close + 1)).starts_with(to + ":")));
                if (!his) continue;
                out.extra[w] = *it;
                talk.erase(it);
                break;
            }
        }
        for (const auto& l : talk) out.talk += l + "\n";
        return out;
    }

    // "re #N" in a message of the talk: N up to a_shown is a line of the channel, beyond it a message of this very answer
    // (the first is a_shown + 1). a_order: which message of the answer this one is, from 1.
    struct Ref
    {
        int line = 0;   // a line shown, from 1
        int own = 0;    // a message of the answer before this one, from 1
    };
    inline Ref Means(int a_n, int a_shown, int a_order)
    {
        if (a_n < 1) return {};
        if (a_n <= a_shown) return { a_n, 0 };
        const int own = a_n - a_shown;
        return own < a_order ? Ref{ 0, own } : Ref{};
    }

    // Which messages still make sense once some were left out (repeats, a second one too many): one that answers a message
    // that is gone goes as well, and what answers that. a_order and a_own: of the messages that are left, in their order.
    inline std::vector<bool> Stand(const std::vector<int>& a_order, const std::vector<int>& a_own)
    {
        std::vector<bool> keep(a_order.size(), true);
        for (std::size_t i = 0; i < a_order.size(); ++i) {
            if (!a_own[i]) continue;
            bool found = false;
            for (std::size_t k = 0; k < i; ++k) found = found || (a_order[k] == a_own[i] && keep[k]);
            keep[i] = found;
        }
        return keep;
    }

    // How many people write a stretch of a_lines messages: fewer than messages, so that they answer each other.
    inline int Writers(int a_lines) { return a_lines <= 3 ? std::max(1, a_lines) : a_lines <= 5 ? a_lines - 1 : a_lines - 2; }
}
