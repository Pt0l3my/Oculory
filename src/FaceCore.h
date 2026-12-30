#pragma once

// Portraits (2.7.2), the parts without Windows and without the game, tested by tests/live/faces.cpp: whether there is a head
// on somebody's portrait (Phantasm drew a few without one, you among them), and a picture of your own made into one.
#include "EmojiCore.h"

namespace FaceCore
{
    using EmojiCore::Pix;

    // Whose drawn avatar somebody has because they are that god, in whatever body (2.7.2): the name itself, a title before or
    // after it, "Avatar of Azura", "Boethiah's Vessel", or a name they went by. "" for everyone else: a priest, a champion, a
    // Vigilant of Stendarr are people. a_low: the name in small letters; a_gods: the gods' names, small.
    template <class Gods>
    inline std::string GodOf(std::string a_low, const Gods& a_gods)
    {
        for (std::size_t i; (i = a_low.find("\xE2\x80\x99")) != std::string::npos;) a_low.replace(i, 3, "'");
        static constexpr std::pair<const char*, const char*> kForms[] = { { "sam guevenne", "sanguine" }, { "sam guevanne", "sanguine" }, { "the mad god", "sheogorath" }, { "wulf the old soldier", "talos" }, { "tiber septim", "talos" }, { "hermaeus-mora", "hermaeus mora" },
            { "the huntsman", "hircine" }, { "the woodland man", "hermaeus mora" }, { "herma-mora", "hermaeus mora" }, { "mehrunes", "mehrunes dagon" }, { "clavicus", "clavicus vile" } };
        const auto is = [&](const std::string& g) { return std::any_of(a_gods.begin(), a_gods.end(), [&](const auto& x) { return std::string(x) == g; }); };
        if (is(a_low)) return a_low;
        for (const auto& [form, god] : kForms) if (a_low == form && is(god)) return god;
        static constexpr const char* kWhat[] = { "avatar", "aspect", "vessel", "incarnation", "manifestation", "embodiment", "projection", "apparition", "conduit", "image", "visage", "guise", "disguise", "human form", "mortal form", "mortal guise", "form", "presence", "spirit", "essence", "voice" };
        for (const auto& x : a_gods) {
            const std::string g(x);
            const auto at = a_low.find(g);
            if (at == std::string::npos) continue;
            const auto before = a_low.substr(0, at), after = a_low.substr(at + g.size());
            for (const char* w : kWhat) {
                const std::string word(w);
                for (const auto* the : { "", "the ", "an ", "a " }) if (before == the + word + " of " && after.empty()) return g;
                if (before.empty() && (after == "'s " + word || after == "' " + word || after == " (" + word + ")")) return g;
            }
            for (const auto* t : { "lord ", "lady ", "prince ", "princess ", "daedric prince ", "daedric lord ", "divine ", "saint ", "god ", "goddess ", "the divine ", "the god ", "the goddess ", "the daedric prince ", "old " }) if (before == t && after.empty()) return g;
            if (before.empty() && (after.starts_with(", ") || after.starts_with(" the ") || after.starts_with(" in ") || after.starts_with(" as ") || after.starts_with(" (possess") || after.starts_with(" (disguise") || after.starts_with(" (human"))) return g;
        }
        return {};
    }
    inline constexpr int kSide = 320;

    // Portraits are aimed at the face: head and shoulders, the face a little above the middle. Without a head the first thing
    // in the middle columns is the collar, well below where a forehead or a hat would be. a_px: RGBA.
    inline bool Head(const std::uint8_t* a_px, int a_w, int a_h)
    {
        if (!a_px || a_w < 16 || a_h < 16) return false;
        std::vector<int> tops;
        for (int x = a_w * 42 / 100; x <= a_w * 58 / 100; ++x) {
            int y = 0;
            while (y + 1 < a_h && (a_px[(static_cast<std::size_t>(y) * a_w + x) * 4 + 3] < 128 || a_px[(static_cast<std::size_t>(y + 1) * a_w + x) * 4 + 3] < 128)) ++y;   // (a stray pixel is no head)
            tops.push_back(y);
        }
        std::nth_element(tops.begin(), tops.begin() + static_cast<std::ptrdiff_t>(tops.size() / 2), tops.end());
        return tops[tops.size() / 2] * 100 <= a_h * 36;
    }

    // A picture of any shape as a portrait: the middle square of a wide one, the upper one of a tall one (that is where faces
    // are), no larger than kSide. What is see-through stays so. a_px: RGBA, colours times alpha. Out: straight alpha.
    inline Pix Square(const std::vector<std::uint8_t>& a_px, int a_w, int a_h)
    {
        Pix out;
        if (a_w < 1 || a_h < 1 || a_px.size() < static_cast<std::size_t>(a_w) * a_h * 4) return out;
        const int side = std::min(a_w, a_h), x0 = (a_w - side) / 2, y0 = (a_h - side) / 6;
        std::vector<std::uint8_t> cut(static_cast<std::size_t>(side) * side * 4);
        for (int y = 0; y < side; ++y) std::copy_n(&a_px[(static_cast<std::size_t>(y0 + y) * a_w + x0) * 4], static_cast<std::size_t>(side) * 4, &cut[static_cast<std::size_t>(y) * side * 4]);
        const auto fit = EmojiCore::Fit(cut, side, side, kSide);
        if (fit.px.empty() || fit.w == fit.h) return fit;
        out.w = out.h = std::max(fit.w, fit.h);   // see-through about it: it stands in the middle, on the lower edge
        out.px.assign(static_cast<std::size_t>(out.w) * out.h * 4, 0);
        const int dx = (out.w - fit.w) / 2, dy = out.h - fit.h;
        for (int y = 0; y < fit.h; ++y) std::copy_n(&fit.px[static_cast<std::size_t>(y) * fit.w * 4], static_cast<std::size_t>(fit.w) * 4, &out.px[(static_cast<std::size_t>(y + dy) * out.w + dx) * 4]);
        return out;
    }
}
