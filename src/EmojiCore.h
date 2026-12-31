#pragma once

// Emojis of your own (2.7.1): the parts of Emojis.cpp with no Windows and no game in them, tested by tests/live/emojis.cpp.
// An emoji is a small picture with a name (":code:", letters and digits), what it means in a few words, a kind (which tab
// of the panel it is in, and whether people take it for a feeling or for a thing) and what it counts as when somebody
// reacts with it.

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace EmojiCore
{
    using json = nlohmann::json;

    inline constexpr int kSide = 128;               // the longer side of the picture that is kept
    inline constexpr std::size_t kMost = 1000, kNameMin = 3, kNameMax = 20, kMeaningMax = 90;
    inline constexpr int kNoReact = 2;              // not offered as a reaction
    inline constexpr const char* kKinds[] = { "faces", "hands", "things", "skyrim", "memes" };

    struct Own
    {
        std::string code, file, meaning, kind = "faces";
        int react = 0;                              // as a reaction: 1 a like, -1 a dislike, 0 neither, kNoReact
        std::uint32_t n = 0;                        // its picture's number: another one, another number
        std::vector<std::string> was;               // names it had: posts from then still show it
        std::uint32_t sign = 0;                     // on the device's screen, this session (not kept)
    };

    // A name as it is kept: "Pepe Sad (2).png"'s stem gives pepesad2. Empty: nothing usable in it.
    inline std::string Code(std::string_view a_text)
    {
        std::string out;
        for (const char ch : a_text) {
            const auto c = static_cast<unsigned char>(ch);
            if (c >= 128 || !std::isalnum(c) || (out.empty() && std::isdigit(c))) continue;
            if (out.size() < kNameMax) out += static_cast<char>(std::tolower(c));
        }
        return out.size() < kNameMin ? std::string{} : out;
    }
    inline std::string Kind(const std::string& a_kind)
    {
        return std::any_of(std::begin(kKinds), std::end(kKinds), [&](std::string_view k) { return k == a_kind; }) ? a_kind : std::string("faces");
    }
    // One line of plain words: no colons round a word (they would read as another emoji), nothing that marks text.
    inline std::string Meaning(std::string_view a_text)
    {
        std::string out;
        for (const char ch : a_text) {
            const auto c = static_cast<unsigned char>(ch);
            if (c < 0x20 || ch == ' ') {
                if (!out.empty() && out.back() != ' ') out += ' ';
                continue;
            }
            if (std::string_view("{}[]<>|*_`~\\\"").find(ch) != std::string_view::npos) continue;
            out += ch == ':' ? ',' : ch;
        }
        if (out.size() > kMeaningMax) {   // whole characters
            std::size_t n = kMeaningMax;
            while (n > 0 && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;
            out.resize(n);
        }
        while (!out.empty() && (out.back() == ' ' || out.back() == '.' || out.back() == ',')) out.pop_back();
        return out;
    }
    inline bool IsFile(std::string_view a_name)
    {
        return a_name.size() > 4 && a_name.size() < 80 && a_name.ends_with(".png") &&
               std::all_of(a_name.begin(), a_name.end() - 4, [](unsigned char c) { return std::islower(c) || std::isdigit(c) || c == '_'; });
    }

    // ---- the picture ----------------------------------------------------------------------------------------------------
    struct Pix
    {
        std::vector<std::uint8_t> px;   // RGBA8
        int w = 0, h = 0;
    };
    // A picture with its colours multiplied by their alpha, as Windows hands it over, made an emoji: the see-through
    // margins cut off, no larger than a_side, what is see-through kept, the colours their own again. A smaller one stays as
    // it is. Empty: there is nothing to be seen in it.
    inline Pix Fit(const std::vector<std::uint8_t>& a_px, int a_w, int a_h, int a_side = kSide)
    {
        Pix out;
        if (a_w < 1 || a_h < 1 || a_px.size() < static_cast<std::size_t>(a_w) * a_h * 4) return out;
        int x0 = a_w, y0 = a_h, x1 = -1, y1 = -1;
        for (int y = 0; y < a_h; ++y) {
            for (int x = 0; x < a_w; ++x) {
                if (a_px[(static_cast<std::size_t>(y) * a_w + x) * 4 + 3] < 12) continue;
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
        }
        if (x1 < x0) return out;
        const int w = x1 - x0 + 1, h = y1 - y0 + 1;
        const double f = std::min(1.0, static_cast<double>(a_side) / std::max(w, h));
        out.w = std::max(1, static_cast<int>(std::lround(w * f))), out.h = std::max(1, static_cast<int>(std::lround(h * f)));
        // each new pixel is the average of all it covers: across first, then down
        const auto spans = [](int a_from, int a_to) {
            std::vector<std::vector<std::pair<int, float>>> all(static_cast<std::size_t>(a_to));
            const double step = static_cast<double>(a_from) / a_to;
            for (int i = 0; i < a_to; ++i) {
                const double lo = i * step, hi = (i + 1) * step;
                for (int k = static_cast<int>(lo); k < a_from && k < hi - 1e-9; ++k) {
                    const double part = std::min<double>(k + 1, hi) - std::max<double>(k, lo);
                    if (part > 1e-9) all[static_cast<std::size_t>(i)].emplace_back(k, static_cast<float>(part / step));
                }
            }
            return all;
        };
        const auto across = spans(w, out.w), down = spans(h, out.h);
        std::vector<float> mid(static_cast<std::size_t>(out.w) * h * 4, 0.0f);
        for (int y = 0; y < h; ++y) {
            const auto* row = &a_px[(static_cast<std::size_t>(y0 + y) * a_w + x0) * 4];
            for (int x = 0; x < out.w; ++x) {
                auto* to = &mid[(static_cast<std::size_t>(y) * out.w + x) * 4];
                for (const auto& [k, part] : across[static_cast<std::size_t>(x)]) {
                    for (int c = 0; c < 4; ++c) to[c] += row[k * 4 + c] * part;
                }
            }
        }
        out.px.assign(static_cast<std::size_t>(out.w) * out.h * 4, 0);
        for (int y = 0; y < out.h; ++y) {
            for (int x = 0; x < out.w; ++x) {
                float sum[4]{};
                for (const auto& [k, part] : down[static_cast<std::size_t>(y)]) {
                    const auto* from = &mid[(static_cast<std::size_t>(k) * out.w + x) * 4];
                    for (int c = 0; c < 4; ++c) sum[c] += from[c] * part;
                }
                auto* to = &out.px[(static_cast<std::size_t>(y) * out.w + x) * 4];
                if (sum[3] < 0.5f) continue;
                for (int c = 0; c < 3; ++c) to[c] = static_cast<std::uint8_t>(std::clamp(std::lround(sum[c] * 255.0f / sum[3]), 0l, 255l));
                to[3] = static_cast<std::uint8_t>(std::clamp(std::lround(sum[3]), 0l, 255l));
            }
        }
        return out;
    }

    // ---- many at once (2.8.0) ------------------------------------------------------------------------------------------------
    // A name nobody has: the one it brings, with a number behind it when that one is taken; "emoji" when it brings none.
    inline std::string FreeName(std::string a_code, const std::function<bool(const std::string&)>& a_taken)
    {
        if (a_code.empty()) a_code = "emoji";
        if (!a_taken(a_code)) return a_code;
        while (a_code.size() > kNameMin && std::isdigit(static_cast<unsigned char>(a_code.back()))) a_code.pop_back();
        for (int i = 2;; ++i) {
            const auto end = std::to_string(i);
            const auto out = a_code.substr(0, kNameMax - end.size()) + end;
            if (!a_taken(out)) return out;
        }
    }
    // What a picture looks like, in 16 by 16: two of the same drawing are known for it, whatever file each came out of.
    struct Print
    {
        std::array<std::uint8_t, 16 * 16 * 4> px{};
        float shape = 0.0f;   // width by height
    };
    inline Print PrintOf(const Pix& a_pic)
    {
        Print out;
        if (a_pic.w < 1 || a_pic.h < 1 || a_pic.px.size() < static_cast<std::size_t>(a_pic.w) * a_pic.h * 4) return out;
        out.shape = static_cast<float>(a_pic.w) / static_cast<float>(a_pic.h);
        for (int y = 0; y < 16; ++y) {
            const int y0 = y * a_pic.h / 16, y1 = std::max(y0 + 1, (y + 1) * a_pic.h / 16);
            for (int x = 0; x < 16; ++x) {
                const int x0 = x * a_pic.w / 16, x1 = std::max(x0 + 1, (x + 1) * a_pic.w / 16);
                std::uint32_t sum[4]{}, n = 0;
                for (int v = y0; v < y1; ++v) {
                    for (int u = x0; u < x1; ++u, ++n) {
                        const auto* p = &a_pic.px[(static_cast<std::size_t>(v) * a_pic.w + u) * 4];
                        for (int c = 0; c < 3; ++c) sum[c] += p[c] * p[3] / 255u;
                        sum[3] += p[3];
                    }
                }
                for (int c = 0; c < 4; ++c) out.px[static_cast<std::size_t>((y * 16 + x) * 4 + c)] = static_cast<std::uint8_t>(sum[c] / std::max(1u, n));
            }
        }
        return out;
    }
    inline bool Same(const Print& a_a, const Print& a_b)
    {
        if (a_a.shape <= 0.0f || a_b.shape <= 0.0f || std::abs(a_a.shape / a_b.shape - 1.0f) > 0.03f) return false;
        std::uint32_t sum = 0;
        for (std::size_t i = 0; i < a_a.px.size(); ++i) {
            const auto d = static_cast<std::uint32_t>(std::abs(static_cast<int>(a_a.px[i]) - static_cast<int>(a_b.px[i])));
            if (d > 14) return false;
            sum += d;
        }
        return sum <= a_a.px.size() * 2;
    }
    // Up to kOnSheet of them on one picture, three in a row, each under its number: the vision model says what all of them
    // mean in one request. Colours times alpha, see-through ones each on the ground they need (a_ground).
    inline constexpr int kOnSheet = 6;
    inline Pix Sheet(const std::vector<Pix>& a_pics, const std::function<void(std::vector<std::uint8_t>&)>& a_ground)
    {
        static constexpr std::uint8_t kDigits[9][7] = {   // 1 to 9, five dots wide
            { 4, 12, 4, 4, 4, 4, 14 }, { 14, 17, 1, 2, 4, 8, 31 }, { 31, 2, 4, 2, 1, 17, 14 }, { 2, 6, 10, 18, 31, 2, 2 }, { 31, 16, 30, 1, 1, 17, 14 },
            { 6, 8, 16, 30, 17, 17, 14 }, { 31, 1, 2, 4, 8, 8, 8 }, { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 15, 1, 2, 12 } };
        constexpr int tile = 256, gap = 12, head = 44, dot = 5;
        const int n = std::min<int>(kOnSheet, static_cast<int>(a_pics.size())), cols = std::min(3, n), rows = (n + 2) / 3;
        Pix out;
        if (n < 1) return out;
        out.w = cols * (tile + gap) + gap, out.h = rows * (tile + head + gap) + gap;
        out.px.assign(static_cast<std::size_t>(out.w) * out.h * 4, 255);
        const auto dotAt = [&](int x, int y, const std::uint8_t* a_rgb) { std::memcpy(&out.px[(static_cast<std::size_t>(y) * out.w + x) * 4], a_rgb, 3); };
        for (int i = 0; i < n; ++i) {
            const int x0 = gap + (i % 3) * (tile + gap), y0 = gap + (i / 3) * (tile + head + gap);
            static constexpr std::uint8_t black[3]{};
            for (int y = 0; y < 7 * dot; ++y) for (int x = 0; x < 5 * dot; ++x) if (kDigits[i][y / dot] >> (4 - x / dot) & 1) dotAt(x0 + tile / 2 - 12 + x, y0 + y, black);
            const auto& p = a_pics[static_cast<std::size_t>(i)];
            if (p.w < 1 || p.h < 1) continue;
            auto px = p.px;
            for (std::size_t k = 0; k + 3 < px.size(); k += 4) for (std::size_t c = 0; c < 3; ++c) px[k + c] = static_cast<std::uint8_t>((px[k + c] * px[k + 3] + 127) / 255);
            a_ground(px);
            const double f = static_cast<double>(tile) / std::max(p.w, p.h);
            const int w = std::clamp(static_cast<int>(p.w * f), 1, tile), h = std::clamp(static_cast<int>(p.h * f), 1, tile), dx = (tile - w) / 2, dy = (tile - h) / 2;
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) dotAt(x0 + dx + x, y0 + head + dy + y, &px[(static_cast<std::size_t>(std::min(p.h - 1, static_cast<int>(y / f))) * p.w + std::min(p.w - 1, static_cast<int>(x / f))) * 4]);
        }
        return out;
    }

    // ---- the list, as it is kept ------------------------------------------------------------------------------------------
    inline json Write(const std::vector<Own>& a_all)
    {
        json list = json::array();
        for (const auto& e : a_all) {
            json j = { { "code", e.code }, { "file", e.file }, { "meaning", e.meaning }, { "kind", e.kind }, { "react", e.react }, { "n", e.n } };
            if (!e.was.empty()) j["was"] = e.was;
            list.push_back(std::move(j));
        }
        return { { "emojis", list } };
    }
    inline std::vector<Own> Read(const json& a_json)
    {
        std::vector<Own> out;
        std::set<std::string> names;
        const auto list = a_json.is_object() ? a_json.find("emojis") : a_json.end();
        if (!a_json.is_object() || list == a_json.end() || !list->is_array()) return out;
        const auto text = [](const json& a_j, const char* a_key) { const auto it = a_j.find(a_key); return it != a_j.end() && it->is_string() ? it->get<std::string>() : std::string{}; };
        const auto number = [](const json& a_j, const char* a_key, int a_else) { const auto it = a_j.find(a_key); return it != a_j.end() && it->is_number() ? it->get<int>() : a_else; };
        for (const auto& j : *list) {
            if (!j.is_object() || out.size() >= kMost) continue;
            Own e;
            e.code = Code(text(j, "code"));
            e.file = text(j, "file");
            if (e.code.empty() || !IsFile(e.file) || !names.insert(e.code).second) continue;
            e.meaning = Meaning(text(j, "meaning"));
            e.kind = Kind(text(j, "kind"));
            e.react = number(j, "react", 0);
            if (e.react < -1 || e.react > 1) e.react = kNoReact;
            e.n = static_cast<std::uint32_t>(std::max(0, number(j, "n", 0)));
            if (const auto was = j.find("was"); was != j.end() && was->is_array()) {
                for (const auto& w : *was) {
                    if (w.is_string() && !Code(w.get<std::string>()).empty()) e.was.push_back(Code(w.get<std::string>()));
                }
            }
            e.sign = static_cast<std::uint32_t>(out.size());
            out.push_back(std::move(e));
        }
        return out;
    }
    // The one a name stands for (one it had before too, unless another has it now); -1 none.
    inline int IndexOf(const std::vector<Own>& a_all, const std::string& a_code)
    {
        for (std::size_t i = 0; i < a_all.size(); ++i) if (a_all[i].code == a_code) return static_cast<int>(i);
        for (std::size_t i = 0; i < a_all.size(); ++i) if (std::find(a_all[i].was.begin(), a_all[i].was.end(), a_code) != a_all[i].was.end()) return static_cast<int>(i);
        return -1;
    }

    // ---- in a text ----------------------------------------------------------------------------------------------------------
    // Every ":code:" in a text (any case, _ and - left out) to a_fn, which gives what stands in its place, or nothing to
    // leave it.
    inline std::string Each(const std::string& a_text, const std::function<const std::string*(const std::string&)>& a_fn)
    {
        std::string out;
        for (std::size_t i = 0; i < a_text.size();) {
            if (a_text[i] == ':') {
                std::size_t j = i + 1;
                while (j < a_text.size() && j - i <= 26 && (std::isalnum(static_cast<unsigned char>(a_text[j])) || a_text[j] == '_' || a_text[j] == '-') && static_cast<unsigned char>(a_text[j]) < 128) ++j;
                if (j < a_text.size() && a_text[j] == ':' && j - i > kNameMin) {
                    if (const auto code = Code(a_text.substr(i + 1, j - i - 1)); !code.empty()) {
                        if (const auto* to = a_fn(code)) {
                            out += *to;
                            i = j + 1;
                            continue;
                        }
                    }
                }
            }
            out += a_text[i++];
        }
        return out;
    }
    // For whoever does not see the drawings (a memory, a talk): "[emoji: a frog in tears]" in place of ":pepesad:".
    inline std::string InWords(const std::string& a_text, const std::vector<Own>& a_all)
    {
        if (a_all.empty() || a_text.find(':') == std::string::npos) return a_text;
        std::string said;
        return Each(a_text, [&](const std::string& a_code) -> const std::string* {
            const int i = IndexOf(a_all, a_code);
            if (i < 0) return nullptr;
            const auto& e = a_all[static_cast<std::size_t>(i)];
            said = "[emoji: " + (e.meaning.empty() ? e.code : e.meaning) + "]";
            return &said;
        });
    }
    // For the device's screen: a sign of its own for each picture (U+F0000 on).
    inline constexpr std::uint32_t kSign = 0xF0000;
    inline std::uint32_t SignOf(const Own& a_own) { return kSign + a_own.sign % 0xFFFD; }
    inline std::string Signs(const std::string& a_text, const std::vector<Own>& a_all)
    {
        if (a_all.empty() || a_text.find(':') == std::string::npos) return a_text;
        std::string sign;
        return Each(a_text, [&](const std::string& a_code) -> const std::string* {
            const int i = IndexOf(a_all, a_code);
            if (i < 0) return nullptr;
            const auto c = SignOf(a_all[static_cast<std::size_t>(i)]);
            sign = { static_cast<char>(0xF0 | (c >> 18)), static_cast<char>(0x80 | ((c >> 12) & 0x3F)), static_cast<char>(0x80 | ((c >> 6) & 0x3F)), static_cast<char>(0x80 | (c & 0x3F)) };
            return &sign;
        });
    }

    // The words an emoji of a thing goes beside: those of its meaning and its name, the small ones left out.
    inline std::vector<std::string> Names(const Own& a_own)
    {
        static const std::set<std::string> kSmall = { "with", "that", "this", "from", "into", "onto", "over", "under", "very", "when", "what", "some", "someone", "something",
            "being", "about", "like", "looking", "holding", "picture", "emoji", "face", "small", "little", "large", "their", "them", "they", "your", "after", "before", "and", "the", "for", "its", "has" };
        std::vector<std::string> out{ a_own.code };
        std::string cur;
        for (const char ch : a_own.meaning + " ") {
            const auto c = static_cast<unsigned char>(ch);
            if (c >= 128 || std::isalpha(c)) {
                cur += c < 128 ? static_cast<char>(std::tolower(c)) : ch;
                continue;
            }
            if (cur.size() >= 3 && !kSmall.contains(cur) && std::find(out.begin(), out.end(), cur) == out.end()) out.push_back(cur);
            cur.clear();
        }
        return out;
    }

    // Those a prompt tells the writers of: the ones just used in what they read, then others, a_most in all, chosen anew with
    // each seed so that all of them get their turn. In the order they were made.
    inline std::vector<Own> Choose(const std::vector<Own>& a_all, const std::string& a_read, std::size_t a_most, std::uint32_t a_seed)
    {
        if (a_all.size() <= a_most) return a_all;
        std::vector<bool> in(a_all.size(), false);
        std::size_t n = 0;
        Each(a_read, [&](const std::string& a_code) -> const std::string* {
            if (const int i = IndexOf(a_all, a_code); i >= 0 && !in[static_cast<std::size_t>(i)] && n < a_most) in[static_cast<std::size_t>(i)] = true, ++n;
            return nullptr;
        });
        std::vector<std::size_t> rest;
        for (std::size_t i = 0; i < a_all.size(); ++i) if (!in[i]) rest.push_back(i);
        std::mt19937 rng{ a_seed };
        std::shuffle(rest.begin(), rest.end(), rng);
        for (std::size_t k = 0; k < rest.size() && n < a_most; ++k, ++n) in[rest[k]] = true;
        std::vector<Own> out;
        for (std::size_t i = 0; i < a_all.size(); ++i) if (in[i]) out.push_back(a_all[i]);
        return out;
    }

    // ---- what SkyrimNet's vision says of a picture ("name: ...", "meaning: ...", "kind: ...", each on its line) ----------------
    struct Look
    {
        std::string name, meaning, kind;
    };
    inline Look Answer(const std::string& a_text)
    {
        Look out;
        std::size_t at = 0;
        std::string plain;
        while (at <= a_text.size()) {
            const auto end = std::min(a_text.find('\n', at), a_text.size());
            auto line = a_text.substr(at, end - at);
            at = end + 1;
            while (!line.empty() && std::string_view(" \t\r-*#>").find(line.front()) != std::string_view::npos) line.erase(line.begin());
            if (line.empty()) continue;
            const auto colon = line.find(':');
            auto key = line.substr(0, colon == std::string::npos ? 0 : colon);
            std::erase_if(key, [](char c) { return c == '*' || c == ' '; });
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const auto value = colon == std::string::npos ? std::string{} : line.substr(colon + 1);
            if (key == "name" && out.name.empty()) out.name = Code(value);
            else if (key == "meaning" && out.meaning.empty()) out.meaning = Meaning(value);
            else if ((key == "kind" || key == "category") && out.kind.empty()) {
                std::string k;
                for (const char c : value) if (std::isalpha(static_cast<unsigned char>(c))) k += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                for (const char* known : kKinds) if (k.find(known) != std::string::npos || std::string_view(known).substr(0, std::string_view(known).size() - 1) == k) out.kind = known;
            } else if (plain.empty() && colon == std::string::npos) plain = line;
        }
        if (out.meaning.empty() && !plain.empty()) out.meaning = Meaning(plain);   // it only said what it shows
        return out;
    }
    // Of several on one sheet (2.8.0): each begins with its number ("3.", "number: 3", "Emoji 3:"). a_n of them, empty ones
    // for those it left out.
    inline std::vector<Look> Answers(const std::string& a_text, int a_n)
    {
        std::vector<std::string> part(static_cast<std::size_t>(std::max(0, a_n)));
        if (a_n == 1) return { Answer(a_text) };
        int now = 0;
        for (std::size_t at = 0; at < a_text.size();) {
            const auto end = std::min(a_text.find('\n', at), a_text.size());
            auto line = a_text.substr(at, end - at);
            at = end + 1;
            std::size_t i = 0;
            const auto skip = [&](std::string_view a_of) { while (i < line.size() && a_of.find(line[i]) != std::string_view::npos) ++i; };
            skip(" \t\r-*#>[(");
            const auto from = i;
            bool said = false;
            for (const std::string_view word : { "number", "emoji", "picture", "no." }) {
                if (line.size() < i + word.size() || !std::equal(word.begin(), word.end(), line.begin() + static_cast<std::ptrdiff_t>(i), [](char a, char b) { return a == std::tolower(static_cast<unsigned char>(b)); })) continue;
                i += word.size(), said = true;
                skip(" \t:*#");
                break;
            }
            if (i < line.size() && line[i] >= '1' && line[i] <= '9' && (i + 1 >= line.size() || !std::isalnum(static_cast<unsigned char>(line[i + 1])))) {
                const int k = line[i] - '0';
                ++i;
                if ((said || i >= line.size() || std::string_view(".):]*-\r").find(line[i]) != std::string_view::npos) && k <= a_n) {
                    now = k;
                    skip(" \t.):]*-\r");
                    line = line.substr(i);
                } else line = line.substr(from);
            }
            if (now) part[static_cast<std::size_t>(now - 1)] += line + "\n";
        }
        std::vector<Look> out;
        for (const auto& p : part) out.push_back(Answer(p));
        return out;
    }
}
