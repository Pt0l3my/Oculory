#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

// How two people's bargaining in a whisper ends (2.3.0): the model closes it with a line of its own, "DEAL: 120" or
// "NO DEAL". Plain text only (tests/live/requests.cpp runs it).
namespace DealsCore
{
    struct Outcome
    {
        bool said = false, agreed = false;
        int gold = 0;        // 0: none named
        std::string rest;    // the text without that line
    };
    inline Outcome Read(const std::string& a_text)
    {
        Outcome out;
        std::size_t at = 0;
        while (at < a_text.size()) {
            const auto end = std::min(a_text.find('\n', at), a_text.size());
            const auto line = a_text.substr(at, end - at);
            at = end + 1;
            std::string word;   // its letters and digits, small
            for (const char c : line) {
                const auto u = static_cast<unsigned char>(c);
                if (std::isalnum(u)) word += static_cast<char>(std::tolower(u));
                else if (c == '.' || c == ':') word += word.empty() || word.back() == ' ' ? "" : " ";
            }
            const bool no = word.starts_with("nodeal"), yes = word.starts_with("deal") && line.find(':') != std::string::npos;
            if (!no && !yes) {
                out.rest += line + "\n";
                continue;
            }
            out.said = true, out.agreed = yes, out.gold = 0;
            if (yes) {
                std::string digits;
                for (const char c : line.substr(line.find(':'))) {
                    if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
                    else if (!digits.empty() && c != ',') break;   // "1,200"
                }
                if (!digits.empty() && digits.size() < 7) out.gold = std::atoi(digits.c_str());
                if (line.find("no deal") != std::string::npos || line.find("No deal") != std::string::npos) out.agreed = false;
            }
        }
        return out;
    }
    // What was agreed, kept near what was on the table: half the lowest to twice the highest; the price as asked when the
    // model named none.
    inline int Price(int a_said, int a_low, int a_high)
    {
        if (a_high < a_low) std::swap(a_low, a_high);
        if (a_said <= 0) return std::max(1, (a_low + a_high) / 2);
        return std::clamp(a_said, std::max(1, a_low / 2), std::max(1, a_high * 2));
    }
}
