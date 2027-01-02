// Live device screens (2.1.5, phases 2 to 4): the apps. A Program is one timeline of pages and touches built from what
// the NPC does (Activity): the composer with the real post typed key by key and sent, a reaction tapped on the post as
// it lands in World chat, SkyBook pages, the Flare shop with what they buy, the camera and the look at the photo, the
// SkyTube editor, and the lock and home screens when the device comes out. Game-free, like ScreenCore.cpp; the game's
// side is LiveScreens.cpp, and tests/live films it with no game at all.
#include "ScreenCore.h"

#include <algorithm>
#include <cmath>

namespace Live
{
    namespace
    {
        float Clamp01(float a_v) { return a_v < 0.0f ? 0.0f : a_v > 1.0f ? 1.0f : a_v; }
        float Smooth(float a_u)
        {
            a_u = Clamp01(a_u);
            return a_u * a_u * (3.0f - 2.0f * a_u);
        }
        float Lerp(float a, float b, float t) { return a + (b - a) * t; }
        Rgba Mix(Rgba a, Rgba b, float t)
        {
            t = Clamp01(t);
            return { static_cast<std::uint8_t>(Lerp(a.r, b.r, t)), static_cast<std::uint8_t>(Lerp(a.g, b.g, t)), static_cast<std::uint8_t>(Lerp(a.b, b.b, t)),
                static_cast<std::uint8_t>(Lerp(a.a, b.a, t)) };
        }
        Rgba Alpha(Rgba a_c, float a_k) { return { a_c.r, a_c.g, a_c.b, static_cast<std::uint8_t>(std::clamp(a_c.a * a_k, 0.0f, 255.0f)) }; }

        // the layout of a 472 x 1024 screen, at scale s
        constexpr float kBar = 72, kHeader = 134, kBottom = 26, kKeysH = 318;

        // the reaction bar: the reactions as the page's picker has them, and the boost
        const std::vector<std::string>& BarEmojis()
        {
            static const std::vector<std::string> v = { "\U0001F44D", "\u2764\uFE0F", "\U0001F602", "\U0001F525", "\U0001FAE1", "\U0001F44F", "\U0001F62E", "\U0001F622",
                "\U0001F44E", "\U0001F621", "\U0001F9C2", "\u2728" };
            return v;
        }

        const char* const* Boosts()
        {
            static const char* const v[6] = { "Spark", "Ember", "Soul Gem", "Tonal Bolt", "Aetherium Star", "Thu'um" };
            return v;
        }

        const char* KindGlyph(const std::string& a_kind)
        {
            if (a_kind == "name") return "Aa";
            if (a_kind == "frame") return "\u25CB";
            if (a_kind == "adorn") return "\u2728";
            if (a_kind == "badge") return "\U0001F6E1";
            if (a_kind == "chat") return "\U0001F4AC";
            if (a_kind == "filter") return "\U0001F3A8";
            if (a_kind == "bg") return "\U0001F5BC";
            if (a_kind == "emoji") return "\U0001F600";
            return "\u2728";
        }
        const char* KindName(const std::string& a_kind)
        {
            if (a_kind == "name") return "Name colour";
            if (a_kind == "frame") return "Avatar frame";
            if (a_kind == "adorn") return "Adornment";
            if (a_kind == "badge") return "Badge";
            if (a_kind == "chat") return "Chat style";
            if (a_kind == "filter") return "Picture filter";
            if (a_kind == "bg") return "Background";
            if (a_kind == "emoji") return "Emote";
            return "Flare";
        }

        // the short's filters as the editor lists them (the chosen one is put in if missing)
        std::vector<std::string> EditorFilters(const std::string& a_chosen)
        {
            std::vector<std::string> v = { "plain", "warm", "cool", "dusk", "mono", "vivid", "dream" };
            if (!a_chosen.empty() && std::find(v.begin(), v.end(), a_chosen) == v.end()) v.insert(v.begin() + 1, a_chosen);
            return v;
        }
        Rgba FilterTint(const std::string& a_f)
        {
            if (a_f == "warm") return Hex(0xFF9A3C, 46);
            if (a_f == "cool") return Hex(0x3CA0FF, 46);
            if (a_f == "dusk") return Hex(0x8A3CFF, 52);
            if (a_f == "mono") return Hex(0x808080, 120);
            if (a_f == "vivid") return Hex(0xFF3C8A, 30);
            if (a_f == "dream") return Hex(0xFFD8F0, 60);
            if (a_f == "plain" || a_f.empty()) return Hex(0x000000, 0);
            return Hex(0x5AD8FF, 40);
        }

        std::string Upper1(std::string a_s)
        {
            if (!a_s.empty() && a_s[0] >= 'a' && a_s[0] <= 'z') a_s[0] = static_cast<char>(a_s[0] - 32);
            return a_s;
        }

        std::uint32_t FirstCp(const std::string& a_s, std::size_t a_i)
        {
            const auto c = static_cast<unsigned char>(a_s[a_i]);
            if (c < 0x80) return c;
            const int n = (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : 0;
            std::uint32_t cp = n == 1 ? (c & 0x1F) : n == 2 ? (c & 0x0F) : (c & 0x07);
            for (int k = 1; k <= n && a_i + k < a_s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(a_s[a_i + k]) & 0x3F);
            return cp;
        }
        std::size_t CpLen(const std::string& a_s, std::size_t a_i)
        {
            const auto c = static_cast<unsigned char>(a_s[a_i]);
            const std::size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
            return std::min(n, a_s.size() - a_i);
        }
        // byte lengths of the text's characters
        std::vector<std::size_t> CpEnds(const std::string& a_s)
        {
            std::vector<std::size_t> ends;
            for (std::size_t i = 0; i < a_s.size();) {
                i += CpLen(a_s, i);
                ends.push_back(i);
            }
            return ends;
        }
    }

    // ---- the keyboard ---------------------------------------------------------------------------------------------------
    Keyboard Keyboard::Make(const Rect& a_area, float a_s)
    {
        Keyboard kb;
        kb.area = a_area;
        const float gap = 6 * a_s, top = a_area.y + 12 * a_s;
        const float kw = (a_area.w - 11 * gap) / 10.0f, kh = 62 * a_s;
        const char* rows[3] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" };
        for (int r = 0; r < 3; ++r) {
            const std::string row = rows[r];
            const float y = top + r * (kh + 12 * a_s);
            float x = a_area.x + gap + (r == 1 ? kw * 0.5f : r == 2 ? kw * 1.5f + gap : 0.0f);
            if (r == 2) kb.keys.push_back({ "\u2191", { a_area.x + gap, y, kw * 1.4f, kh }, "" });
            for (char c : row) {
                kb.keys.push_back({ std::string(1, static_cast<char>(c - 32)), { x, y, kw, kh }, std::string(1, c) });
                x += kw + gap;
            }
            if (r == 2) kb.keys.push_back({ "\u2190", { a_area.x + a_area.w - gap - kw * 1.4f, y, kw * 1.4f, kh }, "\b" });
        }
        const float y = top + 3 * (kh + 12 * a_s);
        float x = a_area.x + gap;
        kb.keys.push_back({ "123", { x, y, kw * 1.4f, kh }, "0123456789" });
        x += kw * 1.4f + gap;
        kb.keys.push_back({ "\U0001F642", { x, y, kw, kh }, "\x01" });   // the emoji key: any emoji
        x += kw + gap;
        kb.keys.push_back({ ",", { x, y, kw, kh }, ",;:" });
        x += kw + gap;
        const float spaceW = a_area.w - (x - a_area.x) - gap * 3 - kw - kw * 1.6f;
        kb.keys.push_back({ "", { x, y, spaceW, kh }, " " });
        x += spaceW + gap;
        kb.keys.push_back({ ".", { x, y, kw, kh }, ".!?'\"-()#@/&%+*=" });
        x += kw + gap;
        kb.keys.push_back({ "\u21B5", { x, y, kw * 1.6f, kh }, "\n" });
        return kb;
    }

    int Keyboard::For(std::uint32_t a_cp) const
    {
        std::uint32_t c = a_cp;
        if (c >= 'A' && c <= 'Z') c += 32;
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (c < 0x80 && keys[i].chars.find(static_cast<char>(c)) != std::string::npos) return static_cast<int>(i);
        }
        if (c >= 0x2000) {   // emoji, dashes, quotes
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (keys[i].chars == "\x01") return static_cast<int>(i);
            }
        }
        // accented and other letters: a letter key near the middle
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (keys[i].chars == "g") return static_cast<int>(i);
        }
        return 0;
    }

    // ---- the program: building --------------------------------------------------------------------------------------------
    float Program::Rnd()
    {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        return (seed & 0xFFFFFF) / 16777216.0f;
    }

    int Program::Show(Page a_page, int a_arg, const Rect& a_view, float a_content, float a_enter, int a_dir, float a_scroll0)
    {
        Span sp;
        sp.t0 = t;
        sp.page = a_page;
        sp.arg = a_arg;
        sp.view = a_view;
        sp.max = std::max(0.0f, a_content - a_view.h);
        sp.scroll0 = std::clamp(a_scroll0, 0.0f, sp.max);
        sp.enter = m_spans.empty() ? 0.0f : a_enter;
        sp.dir = a_dir;
        m_spans.push_back(sp);
        return static_cast<int>(m_spans.size()) - 1;
    }

    void Program::Hover(float a_secs, const Rect& a_area)
    {
        if (a_secs <= 0.0f) return;
        Beat b;
        b.kind = Beat::Kind::Hover;
        b.t0 = t, b.t1 = t + a_secs;
        b.x0 = b.hx = hx, b.y0 = b.hy = hy;
        b.x1 = std::clamp(hx + Range(-18, 18) * m_s, a_area.x + a_area.w * 0.2f, a_area.x + a_area.w * 0.85f);
        b.y1 = std::clamp(hy + Range(-24, 24) * m_s, a_area.y + a_area.h * 0.2f, a_area.y + a_area.h * 0.9f);
        m_beats.push_back(b);
        t = b.t1, hx = b.x1, hy = b.y1;
    }

    void Program::HoverTo(float a_x, float a_y, float a_secs)
    {
        Beat b;
        b.kind = Beat::Kind::Hover;
        b.t0 = t, b.t1 = t + std::max(0.05f, a_secs);
        b.x0 = b.hx = hx, b.y0 = b.hy = hy;
        b.x1 = a_x, b.y1 = a_y;
        m_beats.push_back(b);
        t = b.t1, hx = a_x, hy = a_y;
    }

    float Program::Tap(float a_x, float a_y, float a_hold)
    {
        Beat b;
        b.kind = Beat::Kind::Tap;
        b.t0 = t, b.hx = hx, b.hy = hy;
        b.x0 = b.x1 = a_x, b.y0 = b.y1 = a_y;
        const float dist = std::hypot(a_x - hx, a_y - hy) / std::max(m_s, 0.1f);
        b.touch0 = t + std::clamp(0.14f + dist / 1400.0f, 0.12f, 0.34f);
        b.touch1 = b.touch0 + a_hold;
        b.t1 = b.touch1 + 0.12f;
        m_beats.push_back(b);
        t = b.t1, hx = a_x, hy = a_y - 8 * m_s;
        return b.touch0;
    }

    void Program::Swipe(int a_span, bool a_back, float a_travel)   // a_back: toward the page's start (the feed's top, the chat's newest)
    {
        if (a_span < 0 || a_span >= static_cast<int>(m_spans.size())) return;
        const auto& sp = m_spans[static_cast<std::size_t>(a_span)];
        const auto& v = sp.view;
        // 2.8.0: every page, not only the chat (2.7.1): at an end of it, or where all of it shows, nobody goes on pushing.
        // The lock screen has nothing to scroll: a swipe opens it.
        if (sp.page != Page::Lock) {
            const float now = SpanScroll(sp, a_span, t + 0.24f), room = a_back ? now : sp.max - now;
            if (room < 40 * m_s) return Hover(Range(0.6f, 1.3f), v);
            a_travel = std::min(a_travel, room / 1.7f);   // with its glide
        }
        Beat g;
        g.kind = Beat::Kind::Swipe;
        g.span = a_span;
        g.t0 = t, g.hx = hx, g.hy = hy;
        const bool down = a_back != sp.up;
        const float dy = down ? a_travel : -a_travel;   // the finger's own move on the glass
        g.x0 = std::clamp(hx + Range(-30, 30) * m_s, v.x + v.w * 0.3f, v.x + v.w * 0.8f);
        g.y0 = down ? v.y + v.h * Range(0.22f, 0.32f) : v.y + v.h * Range(0.68f, 0.82f);
        g.x1 = g.x0 + Range(-20, 20) * m_s + (down ? -12 : 12) * m_s;
        g.y1 = g.y0 + dy;
        g.touch0 = t + Range(0.20f, 0.28f);
        g.touch1 = g.touch0 + (m_act.crispScroll ? Range(0.16f, 0.24f) : Range(0.26f, 0.38f));
        g.t1 = g.touch1 + 0.16f;
        g.scroll0 = SpanScroll(sp, a_span, g.touch0);
        const float way = sp.up ? -1.0f : 1.0f;
        const float raw = g.scroll0 - dy * way;   // the page follows the fingertip
        g.scrollLift = std::clamp(raw, -40.0f * m_s, sp.max + 40.0f * m_s);
        const float tau = m_act.crispScroll ? 0.07f : kTau;
        const float vel = -dy * way / (g.touch1 - g.touch0) * (m_act.crispScroll ? 0.32f : 0.85f);
        g.scrollEnd = std::clamp(g.scrollLift + vel * tau, 0.0f, sp.max);
        m_beats.push_back(g);
        t = g.t1, hx = g.x1, hy = g.y1 + (down ? 1 : -1) * 20 * m_s;
    }

    void Program::Browse(int a_span, float a_until)
    {
        if (a_span < 0 || a_span >= static_cast<int>(m_spans.size())) return;
        const auto sp = m_spans[static_cast<std::size_t>(a_span)];
        bool back = false;
        while (t < a_until - 1.5f) {
            Hover(std::min(m_act.crispScroll ? Range(1.7f, 3.1f) : Range(0.9f, 2.2f), a_until - t), sp.view);
            if (t >= a_until - 1.5f) break;
            const float now = SpanScroll(sp, a_span, t + 0.24f), ahead = sp.max - now, enough = 90 * m_s;
            if (back ? now < enough : ahead < enough) back = !back;       // that end: the other way, after a look
            else if (now > enough && Rnd() < 0.2f) back = !back;
            if ((back ? now : ahead) >= enough) Swipe(a_span, back, (m_act.crispScroll ? Range(135, 210) : Range(220, 340)) * m_s);
        }
        if (t < a_until) Hover(a_until - t, sp.view);
    }

    void Program::ScrollTo(int a_span, float a_target)
    {
        if (a_span < 0) return;
        const auto& sp = m_spans[static_cast<std::size_t>(a_span)];
        a_target = std::clamp(a_target, 0.0f, sp.max);
        for (int i = 0; i < 12; ++i) {
            const float now = SpanScroll(sp, a_span, t + 0.5f);
            const float d = a_target - now;
            if (std::fabs(d) < 50 * m_s) break;
            // a swipe moves the page its own length plus the glide (about 1.65 times): the last one is shorter
            const float travel = std::clamp(std::fabs(d) / 1.65f, 60 * m_s, 360 * m_s);
            Swipe(a_span, d < 0, travel);
            Hover(Range(0.25f, 0.6f), sp.view);
        }
    }

    void Program::Type(const std::string& a_text, const Rect& a_keys, float a_s, float a_seconds)
    {
        const auto kb = Keyboard::Make(a_keys, a_s);
        const auto ends = CpEnds(a_text);
        if (ends.empty()) return;
        const int n = static_cast<int>(ends.size());
        // A key tap is quick (the keys are close together): about 0.27 s from one to the next at the fastest (2.1.8, was 0.16: one finger at six keys a second). One key a
        // character when there is time; when there is not, each tap types a few (the post is due when it is due).
        const float kFastest = 0.27f / std::clamp(m_act.pace, 0.5f, 2.0f);   // 2.6.6: by the typing speed
        const float per = a_seconds / static_cast<float>(n);
        const int perTap = std::max(1, static_cast<int>(std::ceil(kFastest / std::max(per, 1e-3f))));
        const int taps = (n + perTap - 1) / perTap;
        const float gap = std::max(kFastest, a_seconds / static_cast<float>(std::max(1, taps)));
        const float begin = t;
        int bs = 0;
        for (std::size_t i = 0; i < kb.keys.size(); ++i) {
            if (kb.keys[i].chars == "\b") bs = static_cast<int>(i);
        }
        // one tap on a key, its touch at a_at or as soon as the finger gets there
        const auto keyTap = [&](int a_key, float a_at) {
            const auto& r = kb.keys[static_cast<std::size_t>(a_key)].r;
            Beat b;
            b.kind = Beat::Kind::Tap;
            b.t0 = t, b.hx = hx, b.hy = hy;
            b.x0 = b.x1 = r.x + r.w * Range(0.3f, 0.7f);
            b.y0 = b.y1 = r.y + r.h * Range(0.35f, 0.7f);
            const float dist = std::hypot(b.x0 - hx, b.y0 - hy) / std::max(m_s, 0.1f);
            const float hurry = std::max(1.0f, m_act.pace);   // 2.6.6: a fast typist's finger is quicker over the glass too
            const float approach = std::clamp(0.05f + dist / 2600.0f, 0.05f, 0.16f) / hurry;
            b.touch0 = std::max(t + approach, a_at);
            b.touch1 = b.touch0 + 0.05f / hurry;
            b.t1 = b.touch1 + 0.05f / hurry;
            m_beats.push_back(b);
            t = b.t1, hx = b.x1, hy = b.y1 - 6 * m_s;
            m_keys.emplace_back(b.touch0, a_key);
            return b.touch0;
        };
        int shown = 0;
        std::size_t at = 0;
        for (int k = 0; k < taps; ++k) {
            const int next = std::min(n, shown + perTap);
            const int key = kb.For(FirstCp(a_text, at));
            const float due = begin + k * gap + 0.08f;
            // now and then a slip: a wrong key and the backspace (when there is time, not near the end)
            if (perTap == 1 && gap > 0.3f && shown > 3 && shown < n - 4 && Rnd() < 0.05f) {
                const int wrong = std::clamp(key + (Rnd() < 0.5f ? -1 : 1), 0, static_cast<int>(kb.keys.size()) - 1);
                const float tw = keyTap(wrong, due - gap * 0.6f);
                m_typed.emplace_back(tw, -(shown + 1));   // a wrong letter on the end (negative: one too many)
                const float tb = keyTap(bs, tw + gap * 0.3f);
                m_typed.emplace_back(tb, shown);
            }
            const float tt = keyTap(key, due);
            m_typed.emplace_back(tt, next);
            at = ends[static_cast<std::size_t>(next - 1)];
            shown = next;
        }
    }

    void Program::Add(Mark a_mark, float a_at, const Rect& a_r, std::string a_s, int a_n)
    {
        Event e;
        e.t = a_at, e.mark = a_mark, e.r = a_r, e.s = std::move(a_s), e.n = a_n;
        m_events.push_back(std::move(e));
    }

    // ---- the program: reading --------------------------------------------------------------------------------------------
    float Program::SpanScroll(const Span& a_sp, int a_index, float a_t) const
    {
        const Beat* sw = nullptr;
        for (const auto& b : m_beats) {
            if (b.kind == Beat::Kind::Swipe && b.span == a_index && b.touch0 <= a_t) sw = &b;
        }
        if (!sw) return a_sp.scroll0;
        if (a_t <= sw->touch1) {   // on the glass: with the fingertip, a soft stop past the ends
            const float u = (a_t - sw->touch0) / std::max(sw->touch1 - sw->touch0, 1e-3f);
            const float fy = Lerp(sw->y0, sw->y1, Smooth(u));
            float raw = sw->scroll0 - (fy - sw->y0) * (a_sp.up ? -1.0f : 1.0f);
            if (raw < 0) raw *= 0.35f;
            if (raw > a_sp.max) raw = a_sp.max + (raw - a_sp.max) * 0.35f;
            return raw;
        }
        const float tau = m_act.crispScroll ? 0.07f : kTau;
        const float k = 1.0f - std::exp(-(a_t - sw->touch1) / tau);   // flung: glides on and slows
        const float val = Lerp(sw->scrollLift, sw->scrollEnd, k);
        // In crisp mode, snap cleanly once within 1.5px of target so static-frame GPU upload skip locks immediately!
        return (m_act.crispScroll && std::abs(val - sw->scrollEnd) < 1.5f * m_s) ? sw->scrollEnd : val;
    }

    bool Program::Quiet(float a_from, float a_seconds) const
    {
        const float to = a_from + a_seconds;
        for (std::size_t i = 0; i < m_spans.size(); ++i) {
            const auto& sp = m_spans[i];
            if (sp.t0 >= to || (i + 1 < m_spans.size() && m_spans[i + 1].t0 <= a_from)) continue;
            if (sp.page == Page::Compose || sp.page == Page::Camera || sp.page == Page::Editor) return false;
        }
        return std::none_of(m_beats.begin(), m_beats.end(), [&](const Beat& b) { return b.kind != Beat::Kind::Hover && b.t0 < to && b.touch1 + 0.35f > a_from; });
    }

    float Program::ScrollAt(int a_span, float a_t) const
    {
        if (a_span < 0 || a_span >= static_cast<int>(m_spans.size())) return 0.0f;
        return SpanScroll(m_spans[static_cast<std::size_t>(a_span)], a_span, a_t);
    }

    float Program::ChatScroll(int a_span, float a_t) const
    {
        const bool typing_ = m_spans[static_cast<std::size_t>(a_span)].page == Page::Compose;
        float now = typing_ ? typedOver : ScrollAt(a_span, a_t);
        for (const auto& e : m_events) {
            if (e.mark != Mark::Sent || e.t > a_t || !feedSent) continue;
            if (typing_) now = 0.0f;   // their own post: down to the newest, as it comes in
            if (feed) now = Lerp(typedOver + std::max(0.0f, feedSent->Height() - feed->Height()), now, Smooth((a_t - e.t) / 0.3f));
        }
        if (a_span == 0 && arrive > 0.0f && a_t < 0.4f) now += arrive * (1.0f - Smooth(a_t / 0.4f));
        return now;
    }

    int Program::SpanAt(float a_t) const
    {
        int i = 0;
        for (std::size_t k = 0; k < m_spans.size(); ++k) {
            if (m_spans[k].t0 <= a_t) i = static_cast<int>(k);
        }
        return i;
    }

    float Program::ScrollEnd() const
    {
        for (int i = static_cast<int>(m_spans.size()) - 1; i >= 0; --i) {
            if (m_spans[static_cast<std::size_t>(i)].page == Page::Feed) return ScrollAt(i, m_length);
        }
        return 0.0f;
    }

    int Program::CharsAt(float a_t) const
    {
        int n = 0;
        for (const auto& [tt, c] : m_typed) {
            if (tt <= a_t) n = c;
        }
        return n;
    }

    int Program::KeyAt(float a_t) const
    {
        int k = -1;
        for (const auto& [tt, key] : m_keys) {
            if (tt <= a_t && a_t <= tt + 0.12f) k = key;
        }
        return k;
    }

    Feed* Program::FeedOf(float a_t) const
    {
        Feed* f = feed.get();
        for (const auto& e : m_events) {
            if (e.t > a_t) continue;
            if (e.mark == Mark::Sent && feedSent) f = feedSent.get();
            if (e.mark == Mark::Bump && feedBumped) f = feedBumped.get();
        }
        return f;
    }

    std::uint32_t Program::PressedAt(float a_t) const
    {
        std::uint32_t id = 0;
        for (const auto& e : m_events) {
            if (e.mark == Mark::Press && e.n > 0 && (e.s.empty() || e.s == "long") && e.t <= a_t && a_t <= e.t + (e.s == "long" ? 0.55f : 0.2f))
                id = static_cast<std::uint32_t>(e.n);
        }
        return id;
    }

    Finger Program::FingerAt(float a_t) const
    {
        Finger f;
        f.x = hx, f.y = hy, f.lift = 1.0f;
        const float midX = 236.0f * m_s;
        const float defLX = 128.0f * m_s, defLY = 790.0f * m_s;
        const float defRX = 344.0f * m_s, defRY = 790.0f * m_s;
        f.lx = defLX, f.ly = defLY, f.lLift = 1.0f, f.lTouch = false;
        f.rx = defRX, f.ry = defRY, f.rLift = 1.0f, f.rTouch = false;
        // 2.8.8: Dual-grip two-thumb mode for active keyboard/typing/editing (Compose/Editor), and optionally long Scroll
        const int curSpan = SpanAt(a_t);
        const Page curPage = (!m_spans.empty() && curSpan >= 0 && curSpan < static_cast<int>(m_spans.size()))
                                 ? m_spans[static_cast<std::size_t>(curSpan)].page
                                 : Page::Feed;
        const bool isKeyboardPage = curPage == Page::Compose || curPage == Page::Editor;
        f.dual = isKeyboardPage || m_act.kind == Activity::Kind::Write || m_act.kind == Activity::Kind::Edit;
        if (m_beats.empty()) return f;
        std::size_t curIdx = m_beats.size() - 1;
        for (std::size_t i = 0; i < m_beats.size(); ++i) {
            if (a_t < m_beats[i].t1) {
                curIdx = i;
                break;
            }
        }
        const Beat* s = &m_beats[curIdx];
        if (s->kind == Beat::Kind::Hover) {
            const float u = Smooth((a_t - s->t0) / std::max(s->t1 - s->t0, 1e-3f));
            f.x = Lerp(s->x0, s->x1, u), f.y = Lerp(s->y0, s->y1, u), f.lift = 1.0f;
        } else if (a_t < s->touch0) {   // coming down onto the glass
            const float u = Smooth((a_t - s->t0) / std::max(s->touch0 - s->t0, 1e-3f));
            f.x = Lerp(s->hx, s->x0, u), f.y = Lerp(s->hy, s->y0, u), f.lift = 1.0f - u;
        } else if (a_t <= s->touch1) {   // on it
            const float u = Smooth((a_t - s->touch0) / std::max(s->touch1 - s->touch0, 1e-3f));
            f.x = Lerp(s->x0, s->x1, u), f.y = Lerp(s->y0, s->y1, u), f.lift = 0.0f, f.touching = true;
        } else {
            const float u = Smooth((a_t - s->touch1) / std::max(s->t1 - s->touch1, 1e-3f));   // lifting off
            const float dx = (s->x1 - s->x0) * 0.12f, dy = s->kind == Beat::Kind::Swipe ? (s->y1 - s->y0) * 0.12f : -8.0f * m_s;
            f.x = s->x1 + dx * u, f.y = s->y1 + dy * u, f.lift = u;
        }
        if (f.dual) {
            // Split each tap/keystroke strictly by screen half (x < 236*s -> left thumb, x >= 236*s -> right thumb)
            // and pre-position the resting thumb smoothly toward the next upcoming key on its own half.
            auto findSide = [&](bool wantLeft) -> std::pair<const Beat*, const Beat*> {
                const Beat* prev = nullptr;
                const Beat* next = nullptr;
                for (std::size_t i = 0; i < m_beats.size(); ++i) {
                    const auto& b = m_beats[i];
                    if (b.kind == Beat::Kind::Hover) continue;
                    const bool bLeft = b.x0 < midX;
                    if (bLeft != wantLeft) continue;
                    if (b.t1 <= a_t) prev = &b;
                    else if (!next) next = &b;
                }
                return { prev, next };
            };
            auto evalThumb = [&](bool wantLeft, float& ox, float& oy, float& olift, bool& otouch) {
                const float homeX = wantLeft ? defLX : defRX;
                const float homeY = wantLeft ? defLY : defRY;
                const auto [prev, next] = findSide(wantLeft);
                if (next && a_t >= next->t0 && a_t <= next->t1) {
                    // This thumb owns the active beat!
                    const float prevX = prev ? prev->x1 : homeX;
                    const float prevY = prev ? prev->y1 : homeY;
                    if (a_t < next->touch0) {
                        const float u = Smooth((a_t - next->t0) / std::max(next->touch0 - next->t0, 1e-3f));
                        ox = Lerp(prevX, next->x0, u), oy = Lerp(prevY, next->y0, u), olift = 1.0f - u, otouch = false;
                    } else if (a_t <= next->touch1) {
                        const float u = Smooth((a_t - next->touch0) / std::max(next->touch1 - next->touch0, 1e-3f));
                        ox = Lerp(next->x0, next->x1, u), oy = Lerp(next->y0, next->y1, u), olift = 0.0f, otouch = true;
                    } else {
                        const float u = Smooth((a_t - next->touch1) / std::max(next->t1 - next->touch1, 1e-3f));
                        ox = next->x1, oy = next->y1 - 6.0f * m_s * u, olift = u, otouch = false;
                    }
                    return;
                }
                // Resting thumb: smoothly glide from previous key on this half toward next upcoming key (lookahead)
                const float fromX = prev ? prev->x1 : homeX;
                const float fromY = prev ? prev->y1 : homeY;
                if (next && (next->t0 - a_t) < 1.25f) {
                    const float span = std::max(0.18f, next->t0 - (prev ? prev->t1 : std::max(0.0f, next->t0 - 0.6f)));
                    const float u = Smooth(1.0f - (next->t0 - a_t) / span);
                    ox = Lerp(fromX, next->x0, u), oy = Lerp(fromY, next->y0, u);
                    olift = 0.72f + 0.28f * (1.0f - u);
                } else {
                    ox = Lerp(fromX, homeX, 0.35f), oy = Lerp(fromY, homeY, 0.35f);
                    olift = 1.0f;
                }
                otouch = false;
            };
            evalThumb(true, f.lx, f.ly, f.lLift, f.lTouch);
            evalThumb(false, f.rx, f.ry, f.rLift, f.rTouch);
        }
        return f;
    }

    // ---- building the programs ------------------------------------------------------------------------------------------
    namespace
    {
        // where things are, for a screen a_w x a_h at scale s
        struct Layout
        {
            float W, H, s;
            Rect Content() const { return { 0, kHeader * s, W, H - kHeader * s - kBottom * s }; }
            Rect Full() const { return { 0, kBar * s, W, H - kBar * s - kBottom * s }; }
            Rect Keys() const { return { 0, H - kBottom * s - kKeysH * s, W, kKeysH * s }; }
            // 2.7.1: the line one types in, as in the chatbox: under the posts, or on the keyboard with a_words lines in it
            Rect Field() const { return { 12 * s, H - 88 * s, W - 24 * s, 54 * s }; }
            Rect Field(int a_words, bool a_picture) const
            {
                const float h = (24 + 30 * std::max(1, a_words) + (a_picture ? 112 : 0)) * s;
                return { 12 * s, Keys().y - 10 * s - h, W - 24 * s, h };
            }
            Rect Back() const { return { 10 * s, kBar * s + 8 * s, 70 * s, 54 * s }; }
            Rect Send() const { return { W - 62 * s, Keys().y - 59 * s, 44 * s, 44 * s }; }
            Rect Shutter() const { return { W / 2 - 52 * s, H - 200 * s, 104 * s, 104 * s }; }
            float ShopRowH() const { return 104 * s; }
            float ShopTop() const { return kHeader * s + 70 * s; }
            Rect ShopRow(int i, float scroll) const { return { 18 * s, ShopTop() + i * ShopRowH() - scroll, W - 36 * s, ShopRowH() - 10 * s }; }
            Rect Buy() const { return { 40 * s, H - 230 * s, W - 80 * s, 86 * s }; }
            float ProfileHead() const { return 470 * s; }
            float Cell() const { return (W - 4 * 6 * s) / 3.0f; }
            Rect Grid(int i, float scroll) const
            {
                const float c = Cell(), gap = 6 * s;
                return { gap + (i % 3) * (c + gap), kBar * s + ProfileHead() + (i / 3) * (c + gap) - scroll, c, c };
            }
            Rect Chip(int i, float y) const { return { 18 * s + i * 108 * s, y, 98 * s, 52 * s }; }
            Rect App(int i) const
            {
                const float size = 112 * s, gapX = (W - 3 * size) / 4.0f;
                return { gapX + (i % 3) * (size + gapX), 470 * s + (i / 3) * (size + 70 * s), size, size };
            }
        };

        // The feed read for a while: a few swipes one way, a few the other, a tap on a post now and then. 2.7.1: only as far
        // as there is something to see: at an end the finger goes the other way, and a feed that fits is read, not pushed.
        void ReadFeed(Program& a_p, Feed& a_feed, int a_span, float a_until, float a_s)
        {
            const auto sp = a_p.Spans()[static_cast<std::size_t>(a_span)];
            const Rect v = sp.view;
            const float little = 60 * a_s;
            const float home = Lerp(a_p.t, a_until, a_p.Range(0.45f, 0.75f));   // by then they are on their way back to the start, and stay there
            bool back = false;
            int more = 0;   // swipes to come this way
            while (a_p.t < a_until - 0.8f) {
                const bool returning = a_p.t > home && a_p.ScrollAt(a_span, a_p.t + 0.3f) >= little;
                a_p.Hover(std::min(returning ? a_p.Range(0.35f, 0.9f) : a_p.Range(0.9f, 2.4f), std::max(0.2f, a_until - a_p.t - 0.6f)), v);
                if (a_p.t >= a_until - 2.4f) break;   // the last swipe's glide comes to rest
                const float now = a_p.ScrollAt(a_span, a_p.t + 0.3f), ahead = sp.max - now;
                if (a_p.t > home) {
                    back = true, more = 1;
                } else if (more <= 0) {
                    back = now > little && a_p.Rnd() < 0.5f;
                    more = 1 + static_cast<int>(a_p.Rnd() * 3.0f);
                }
                if ((back ? now : ahead) < little && a_p.t <= home) back = !back;
                const float room = back ? now : ahead;
                const float pick = a_p.Rnd();
                if (room < little ? pick < 0.25f : pick < 0.12f) {   // a tap on a post
                    const float x = v.x + v.w * a_p.Range(0.25f, 0.75f), y = v.y + v.h * a_p.Range(0.3f, 0.7f);
                    const float at = a_p.Tap(x, y);
                    const auto id = a_feed.At(x - v.x, y - v.y, a_p.ScrollAt(a_span, at), v.h);
                    if (id) a_p.Add(Program::Mark::Press, at, {}, {}, static_cast<int>(id));
                    continue;
                }
                if (room < little) continue;
                --more;
                a_p.Swipe(a_span, back, std::min(a_p.Range(250, 380) * a_s, room / 1.7f));   // with its glide, no further than the end
            }
            if (a_p.t < a_until) a_p.Hover(a_until - a_p.t, v);
        }

        void Intro(Program& a_p, const Layout& a_l, int a_app)
        {
            const int lock = a_p.Show(Page::Lock, 0, a_l.Full(), 0, 0.0f, 1);
            a_p.Hover(a_p.Range(0.5f, 0.9f), a_l.Full());
            a_p.Swipe(lock, false, a_p.Range(320, 420) * a_l.s);   // up from the bottom: it scrolls nothing, it opens
            a_p.t -= 0.16f;   // home comes up as the finger lifts
            a_p.Show(Page::Home, 0, a_l.Full(), 0, 0.30f, 2);
            a_p.t += 0.16f;
            a_p.Hover(a_p.Range(0.5f, 0.8f), a_l.Full());
            const auto app = a_l.App(a_app);
            const float at = a_p.Tap(app.x + app.w / 2, app.y + app.h / 2);
            a_p.Add(Program::Mark::Press, at, app, "app", a_app + 1);
            a_p.t = at + 0.12f;
        }

        std::shared_ptr<Feed> CopyFeed(const Feed& a_from, std::vector<Post> a_posts)
        {
            auto f = std::make_shared<Feed>();
            if (a_from.IsChat()) f->AsChat();
            f->From(a_from);
            f->Set(std::move(a_posts));
            return f;
        }
    }

    Program Program::Build(Fonts& a_fonts, const Device& a_dev, std::shared_ptr<Feed> a_feed, const Activity& a_act, std::uint32_t a_seed, float a_hx,
        float a_hy, float a_scroll0, float a_arrive)
    {
        Program p;
        p.arrive = a_arrive;
        p.m_act = a_act;
        p.seed = a_seed ? a_seed : 0x9E3779B9u;
        const float s = a_dev.Scale();
        p.m_s = s;
        const Layout l{ static_cast<float>(a_dev.W()), static_cast<float>(a_dev.H()), s };
        const Rect view = a_dev.View();
        p.hx = a_hx >= 0 ? a_hx : l.W * 0.62f;
        p.hy = a_hy >= 0 ? a_hy : l.H * 0.62f;
        p.feed = a_feed ? a_feed : std::make_shared<Feed>();
        a_dev.Lay(a_fonts, *p.feed);
        const float end = std::max(2.0f, a_act.seconds);
        const auto feedSpan = [&](float a_enter, int a_dir, float a_scroll, Feed& a_f) {
            a_dev.Lay(a_fonts, a_f);
            const int span = p.Show(Page::Feed, 0, view, a_f.Height(), a_enter, a_dir, a_scroll);
            p.m_spans.back().up = a_f.IsChat();
            return span;
        };
        const int app = a_act.kind == Activity::Kind::Profile ? 1 : a_act.kind == Activity::Kind::Shop ? 2 : a_act.kind == Activity::Kind::Edit ? 3 :
                        (a_act.kind == Activity::Kind::Camera || a_act.kind == Activity::Kind::Review) ? 4 : 0;
        // the lock and home screens take two or three seconds: not when the post or the reaction is due sooner than that
        const bool timed = a_act.kind == Activity::Kind::Write || a_act.kind == Activity::Kind::React || a_act.kind == Activity::Kind::Camera ||
                           a_act.kind == Activity::Kind::Review || a_act.kind == Activity::Kind::Show;
        if (a_act.intro && a_act.kind != Activity::Kind::Show && !(timed && end < 6.0f)) Intro(p, l, app);
        else p.m_act.intro = false;

        switch (a_act.kind) {
        case Activity::Kind::Scroll:
        default:
            {
                const int f = feedSpan(0.25f, 1, a_scroll0, *p.feed);
                ReadFeed(p, *p.feed, f, std::max(end, p.t + 6.0f), s);
                break;
            }
        case Activity::Kind::Rest:   // 2.8.0: talked to: the chat stays as it was, the finger off it
            {
                feedSpan(0.25f, 1, a_scroll0, *p.feed);
                const Rect about{ p.hx - 20 * s, p.hy - 20 * s, 40 * s, 40 * s };
                while (p.t < end) p.Hover(std::min(p.Range(1.5f, 3.0f), std::max(0.2f, end - p.t)), about);
                break;
            }
        case Activity::Kind::Write:
            {
                // the post appears in World chat at 'end': a tap on the line under the posts, the keyboard comes up, the
                // text is typed over the chat, send just before it
                const int f = feedSpan(0.25f, 1, p.m_act.intro ? 0.0f : a_scroll0, *p.feed);
                if (p.m_act.intro || end > 4.0f) {
                    if (!p.m_act.intro) p.Hover(p.Range(0.3f, 0.7f), view);
                    const auto line = l.Field();
                    const float at = p.Tap(line.x + line.w * p.Range(0.4f, 0.6f), line.y + line.h / 2);
                    p.Add(Mark::Press, at, line, "pen");
                    p.t = at + 0.1f;
                }
                p.typedOver = p.ScrollAt(f, p.t);
                p.typing = a_act.text;
                p.Show(Page::Compose, 0, l.Full(), 0, 0.26f, 3);
                p.Hover(0.35f, l.Keys());
                const float sendAt = std::max(p.t + 0.8f, end - 0.15f);
                const float typeFor = std::max(0.6f, sendAt - p.t - 0.55f);
                p.Type(a_act.text, l.Keys(), s, typeFor);
                if (p.t < sendAt - 0.45f) p.Hover(sendAt - 0.45f - p.t, l.Keys());
                const auto send = l.Send();
                const float st = p.Tap(send.x + send.w / 2, send.y + send.h / 2);
                p.Add(Mark::Press, st, send, "send");
                p.Add(Mark::Sent, st + 0.15f);
                const bool world = a_act.where == "World" || a_act.where.empty();
                if (world) {
                    p.sent.id = 0xFFFFFFF0u;
                    p.sent.who = a_dev.owner;
                    p.sent.type = "chat";
                    p.sent.text = a_act.text;
                    p.sent.time = "now";
                    p.sent.picture = a_act.picture;
                    p.sent.nameColor = 0x5AD8FF;
                    auto posts = p.feed->Posts();
                    posts.insert(posts.begin(), p.sent);
                    p.feedSent = CopyFeed(*p.feed, std::move(posts));
                    a_dev.Lay(a_fonts, *p.feedSent);
                } else {
                    p.Add(Mark::Toast, st + 0.2f, {}, a_act.where.starts_with("Whisper") ? "Whisper sent" : "Sent to " + a_act.where);
                }
                p.t = st + 0.18f;
                const int back = feedSpan(0.26f, -3, world ? 0.0f : p.typedOver, world ? *p.feedSent : *p.feed);
                ReadFeed(p, world ? *p.feedSent : *p.feed, back, p.t + p.Range(3.0f, 5.0f), s);
                break;
            }
        case Activity::Kind::React:
            {
                // the post in the feed (on top when the feed has no card of it); the reaction lands at 'end'
                std::shared_ptr<Feed> use = p.feed;
                Rect card;
                if (!a_act.post || !p.feed->CardOf(a_act.post, card)) {
                    auto posts = p.feed->Posts();
                    Post tp = a_act.target;
                    if (!tp.id) tp.id = a_act.post ? a_act.post : 0xFFFFFFF1u;
                    posts.insert(posts.begin(), tp);
                    use = CopyFeed(*p.feed, std::move(posts));
                    p.feed = use;
                    a_dev.Lay(a_fonts, *p.feed);
                    p.feed->CardOf(tp.id, card);
                    a_scroll0 = 0;
                }
                const std::uint32_t id = a_act.post ? a_act.post : 0xFFFFFFF1u;
                // the same feed with the reaction counted, from the moment it lands
                {
                    auto posts = p.feed->Posts();
                    for (auto& q : posts) {
                        if (q.id != id) continue;
                        if (!a_act.boost.empty()) {
                            bool found = false;
                            for (auto& [e, n] : q.reactions) {
                                if (e == "\u2728") ++n, found = true;
                            }
                            if (!found) q.reactions.emplace_back("\u2728", 1);
                        } else if (a_act.emoji == "\U0001F44D") {
                            ++q.likes;
                        } else if (a_act.emoji == "\U0001F44E") {
                            ++q.dislikes;
                        } else {
                            bool found = false;
                            for (auto& [e, n] : q.reactions) {
                                if (e == a_act.emoji) ++n, found = true;
                            }
                            if (!found) q.reactions.emplace_back(a_act.emoji, 1);
                        }
                    }
                    p.feedBumped = CopyFeed(*p.feed, std::move(posts));
                    a_dev.Lay(a_fonts, *p.feedBumped);
                }
                const int f = feedSpan(0.25f, 1, a_scroll0, *p.feed);
                const float target = p.feed->ScrollFor(card.y, view.h * 0.28f, view.h);
                p.Hover(p.Range(0.4f, 0.9f), view);
                p.ScrollTo(f, target);
                const float pressAt = std::max(p.t + 0.3f, end - 1.3f);
                if (p.t < pressAt - 0.3f) p.Hover(pressAt - 0.3f - p.t, view);
                // a long press on the post opens the reaction bar above it
                const float scroll = p.ScrollAt(f, pressAt);
                const float cy = view.y + p.feed->YAt(card.y, scroll, view.h);
                const float px = view.x + view.w * p.Range(0.35f, 0.6f), py = std::clamp(cy + card.h * 0.45f, view.y + 20 * s, view.y + view.h - 30 * s);
                const float lp = p.Tap(px, py, 0.5f);
                p.Add(Mark::Press, lp, {}, "long", static_cast<int>(id));
                const float barW = l.W - 40 * s, barH = 70 * s;
                Rect bar{ 20 * s, py - 120 * s >= view.y + 6 * s ? py - 120 * s : py + 50 * s, barW, barH };   // over the finger, under it at the top
                p.Add(Mark::Bar, lp + 0.35f, bar);
                const auto& emojis = BarEmojis();
                int k = static_cast<int>(emojis.size()) - 1;   // the boost
                if (a_act.boost.empty()) {
                    k = 0;
                    for (std::size_t i = 0; i < emojis.size(); ++i) {
                        if (emojis[i] == a_act.emoji || (a_act.emoji == "\u2764" && i == 1)) k = static_cast<int>(i);
                    }
                }
                const float cell = barW / static_cast<float>(emojis.size());
                const float ex = bar.x + cell * (k + 0.5f), ey = bar.y + barH / 2;
                if (p.t < end - 0.45f) p.Hover(end - 0.45f - p.t, { bar.x, bar.y, bar.w, bar.h + 80 * s });
                const float hit = p.Tap(ex, ey);
                if (a_act.boost.empty()) {
                    p.Add(Mark::Pop, hit, { ex - cell / 2, ey - barH / 2, cell, barH }, a_act.emoji);
                    p.Add(Mark::BarEnd, hit + 0.18f);
                    p.Add(Mark::Bump, hit + 0.1f);
                } else {   // the boosts: a sheet from below, the one they send
                    const float sheetH = 90 * s + 6 * 60 * s + 30 * s;
                    p.Add(Mark::Pick, hit + 0.1f, { 0, l.H - sheetH, l.W, sheetH }, a_act.boost);
                    p.Hover(p.Range(0.5f, 0.9f), { 0, l.H - sheetH, l.W, sheetH });
                    int row = 0;
                    for (int i = 0; i < 6; ++i) {
                        if (a_act.boost == Boosts()[i]) row = i;
                    }
                    const float rowY = l.H - sheetH + 90 * s + 60 * s * row + 26 * s;
                    const float b2 = p.Tap(l.W * 0.5f, rowY);
                    p.Add(Mark::Pop, b2, { l.W / 2 - 40 * s, rowY - 40 * s, 80 * s, 80 * s }, "\u2728");
                    p.Add(Mark::Toast, b2 + 0.1f, {}, a_act.boost + " sent");
                    p.Add(Mark::BarEnd, b2 + 0.2f);
                    p.Add(Mark::Bump, b2 + 0.1f);
                }
                p.t = std::max(p.t, hit + 0.3f);
                ReadFeed(p, *p.feedBumped, f, p.t + p.Range(2.0f, 3.5f), s);
                break;
            }
        case Activity::Kind::Shop:
            {
                const auto& items = a_act.items;
                const float content = l.ShopTop() - kHeader * s + items.size() * l.ShopRowH() + 40 * s;
                int sh = p.Show(Page::Shop, 0, l.Content(), content, 0.26f, 1);
                p.Hover(p.Range(0.6f, 1.2f), l.Content());
                p.Swipe(sh, false, p.Range(240, 360) * s);
                p.Hover(p.Range(0.5f, 1.0f), l.Content());
                const int pick = a_act.bought >= 0 ? a_act.bought : items.empty() ? -1 : static_cast<int>(p.Rnd() * items.size()) % static_cast<int>(items.size());
                if (pick >= 0) {
                    p.ScrollTo(sh, pick * l.ShopRowH() - l.Content().h * 0.35f);
                    const float sc = p.ScrollAt(sh, p.t + 0.3f);
                    auto row = l.ShopRow(pick, sc);
                    row.y = std::clamp(row.y, l.Content().y + 10 * s, l.Content().y + l.Content().h - row.h);
                    const float at = p.Tap(row.x + row.w * 0.5f, row.y + row.h * 0.5f);
                    p.Add(Mark::Press, at, row, "row", pick + 1);
                    p.t = at + 0.12f;
                    const float kept = p.ScrollAt(sh, p.t);
                    p.Show(Page::Item, pick, l.Full(), 0, 0.26f, 1);
                    p.Hover(p.Range(1.0f, 1.8f), l.Full());
                    if (a_act.bought >= 0) {
                        const auto buy = l.Buy();
                        const float bt = p.Tap(buy.x + buy.w / 2, buy.y + buy.h / 2);
                        p.Add(Mark::Press, bt, buy, "buy");
                        p.Add(Mark::Owned, bt + 0.15f);
                        const int left = std::max(0, a_act.points - items[static_cast<std::size_t>(pick)].price);
                        p.Add(Mark::Toast, bt + 0.2f, {}, "Bought \u00B7 " + std::to_string(left) + " points left");
                        p.Hover(p.Range(1.4f, 2.0f), l.Full());
                    }
                    const auto back = l.Back();
                    const float bk = p.Tap(back.x + back.w / 2, back.y + back.h / 2);
                    p.t = bk + 0.12f;
                    sh = p.Show(Page::Shop, 0, l.Content(), content, 0.26f, -1, kept);
                }
                p.Browse(sh, end);
                p.Hover(std::max(0.5f, end - p.t), l.Content());
                break;
            }
        case Activity::Kind::Profile:
            {
                const auto& per = a_act.person;
                const int pics = static_cast<int>(per.pictures.size());
                const float rows = std::ceil(pics / 3.0f);
                auto pf = std::make_shared<Feed>();   // SkyBook's own cards, the newest on top
                pf->Set(per.posts);
                a_dev.Lay(a_fonts, *pf);
                p.feedSent = pf;   // the profile's own posts (drawn under the pictures)
                const float content = l.ProfileHead() + rows * (l.Cell() + 6 * s) + 20 * s + pf->Height();
                int pr = p.Show(Page::Profile, 0, l.Full(), content, 0.26f, 1);
                p.Hover(p.Range(1.0f, 1.6f), l.Full());
                p.Swipe(pr, false, p.Range(260, 360) * s);
                p.Hover(p.Range(0.6f, 1.2f), l.Full());
                if (pics > 0) {
                    const int pick = std::min(pics - 1, static_cast<int>(p.Rnd() * std::min(pics, 6)));
                    p.ScrollTo(pr, l.ProfileHead() + (pick / 3) * (l.Cell() + 6 * s) - l.Full().h * 0.3f);
                    const float sc = p.ScrollAt(pr, p.t + 0.3f);
                    const auto cell = l.Grid(pick, sc);
                    const float at = p.Tap(cell.x + cell.w / 2, std::clamp(cell.y + cell.h / 2, l.Full().y + 20 * s, l.Full().y + l.Full().h - 20 * s));
                    p.Add(Mark::Press, at, cell, "cell", pick + 1);
                    p.t = at + 0.12f;
                    const float kept = p.ScrollAt(pr, p.t);
                    p.Show(Page::Picture, pick, l.Full(), 0, 0.22f, 2);
                    p.Hover(p.Range(1.8f, 3.0f), l.Full());
                    const auto back = l.Back();
                    const float bk = p.Tap(back.x + back.w / 2, back.y + back.h / 2);
                    p.t = bk + 0.12f;
                    pr = p.Show(Page::Profile, 0, l.Full(), content, 0.22f, -1, kept);
                }
                p.Browse(pr, end);
                p.Hover(std::max(0.5f, end - p.t), l.Full());
                break;
            }
        case Activity::Kind::Camera:
            {
                // the camera open, the finger over the shutter until the shot comes (the look at it is a program of its own,
                // which begins with the shutter)
                p.Show(Page::Camera, 0, l.Full(), 0, 0.22f, 1);
                const auto sh = l.Shutter();
                const Rect zone{ sh.x - 60 * s, sh.y - 140 * s, sh.w + 120 * s, sh.h + 140 * s };
                p.Hover(std::max(1.0f, end - 0.4f), zone);
                p.HoverTo(sh.x + sh.w / 2 + 6 * s, sh.y + sh.h / 2 - 30 * s, 0.4f);
                p.Hover(8.0f, zone);
                break;
            }
        case Activity::Kind::Review:
            {
                // the shutter (the picture was taken as this began), then the photo
                p.Show(Page::Camera, 0, l.Full(), 0, 0.0f, 1);
                const auto sh = l.Shutter();
                const float tap = p.Tap(sh.x + sh.w / 2, sh.y + sh.h / 2, 0.08f);
                p.Add(Mark::Press, tap, sh, "shutter");
                p.Add(Mark::Shutter, tap);
                p.t = tap + 0.2f;
                p.Show(Page::Review, 0, l.Full(), 0, 0.22f, 2);
                p.Hover(p.Range(0.8f, 1.4f), l.Full());
                const float chipsY = l.H - 230 * s;
                const int first = 1 + static_cast<int>(p.Rnd() * 3);
                auto chip = l.Chip(first, chipsY);
                float at = p.Tap(chip.x + chip.w / 2, chip.y + chip.h / 2);
                p.Add(Mark::Pick, at, chip, {}, first);
                p.Hover(p.Range(0.8f, 1.4f), l.Full());
                if (end > 6.0f && p.Rnd() < 0.6f) {   // another look, back to the original
                    chip = l.Chip(0, chipsY);
                    at = p.Tap(chip.x + chip.w / 2, chip.y + chip.h / 2);
                    p.Add(Mark::Pick, at, chip, {}, 0);
                    p.Hover(p.Range(0.6f, 1.2f), l.Full());
                }
                const Rect keep{ l.W - 170 * s, l.H - 140 * s, 150 * s, 70 * s };
                if (p.t < end - 1.2f) p.Hover(end - 1.2f - p.t, l.Full());
                const float kt = p.Tap(keep.x + keep.w / 2, keep.y + keep.h / 2);
                p.Add(Mark::Press, kt, keep, "keep");
                p.Add(Mark::Toast, kt + 0.15f, {}, a_act.selfie ? "Selfie kept" : "Photo kept");
                p.Hover(std::max(0.6f, end - p.t), l.Full());
                break;
            }
        case Activity::Kind::Watch:
            {
                // 2.8.8: Watching a SkyTube Short on the phone (Single-Grip: mostly watching, occasional like tap)
                p.Show(Page::Show, 0, l.Full(), 0, 0.24f, 2);
                const Rect watchArea{ l.W * 0.2f, l.H * 0.35f, l.W * 0.6f, l.H * 0.45f };
                p.Hover(std::max(1.5f, end * 0.55f), watchArea);
                if (end > 4.5f && p.Rnd() < 0.65f) {
                    const float ht = p.Tap(l.W - 56 * s, l.H * 0.64f, 0.10f);
                    p.Add(Mark::Pop, ht, { l.W - 96 * s, l.H * 0.60f, 80 * s, 80 * s }, "\u2764\uFE0F");
                    p.Add(Mark::Toast, ht + 0.15f, {}, "Liked short");
                }
                p.Hover(std::max(0.8f, end - p.t), watchArea);
                break;
            }
        case Activity::Kind::Show:
            {
                // Dedicated static/crisp showcase screen when holding the phone out for someone else to see.
                // No finger touching the glass while held out.
                if (a_act.showKind == "profile") {
                    const auto& per = a_act.person;
                    auto pf = std::make_shared<Feed>();
                    pf->Set(per.posts);
                    a_dev.Lay(a_fonts, *pf);
                    p.feedSent = pf;
                    const float content = l.ProfileHead() + std::ceil(per.pictures.size() / 3.0f) * (l.Cell() + 6 * s) + 20 * s + pf->Height();
                    p.Show(Page::Profile, 0, l.Full(), content, 0.22f, 1, 0.0f);
                } else {
                    p.Show(Page::Show, 0, l.Full(), 0, 0.22f, 2);
                }
                const Rect rest{ l.W * 0.88f, l.H * 0.88f, 10 * s, 10 * s };
                p.Hover(std::max(4.0f, end), rest);
                break;
            }
        case Activity::Kind::Edit:
            {
                p.typing = a_act.text;
                p.Show(Page::Editor, 0, l.Full(), 0, 0.26f, 1);
                p.Hover(p.Range(0.7f, 1.2f), l.Full());
                const auto filters = EditorFilters(a_act.filter);
                int fi = 0;
                for (std::size_t i = 0; i < filters.size(); ++i) {
                    if (filters[i] == a_act.filter) fi = static_cast<int>(i);
                }
                const float chipsY = 640 * s;
                auto chip = l.Chip(std::min(fi, 3), chipsY);
                float at = p.Tap(chip.x + chip.w / 2, chip.y + chip.h / 2);
                p.Add(Mark::Pick, at, chip, a_act.filter, fi);
                p.Hover(p.Range(0.5f, 0.9f), l.Full());
                const Rect field{ 20 * s, 720 * s, l.W - 40 * s, 60 * s };
                at = p.Tap(field.x + field.w * 0.4f, field.y + field.h / 2);
                p.Add(Mark::Key, at + 0.1f);   // the keyboard comes up
                p.t = at + 0.25f;
                const float typeFor = std::clamp(std::max(1.0f, end * 0.45f), 1.0f, 0.2f * static_cast<float>(CpEnds(a_act.text).size()) + 1.0f);
                p.Type(a_act.text, l.Keys(), s, typeFor);
                const Rect up{ l.W - 180 * s, kBar * s + 10 * s, 160 * s, 50 * s };
                p.Hover(p.Range(0.4f, 0.8f), l.Full());
                const float ut = p.Tap(up.x + up.w / 2, up.y + up.h / 2);
                p.Add(Mark::Press, ut, up, "upload");
                p.Add(Mark::Upload, ut + 0.1f);
                p.Add(Mark::Uploaded, ut + 2.6f);
                p.Add(Mark::Toast, ut + 2.7f, {}, "Up on SkyTube");
                p.Hover(std::max(3.2f, end - p.t), l.Full());
                break;
            }
        }
        p.m_length = p.t;
        std::stable_sort(p.m_events.begin(), p.m_events.end(), [](const Event& a, const Event& b) { return a.t < b.t; });
        return p;
    }

    // ---- drawing ----------------------------------------------------------------------------------------------------------
    void Device::DrawStatusBar(Fonts& a_fonts)
    {
        const float s = m_s;
        m_canvas.Fill({ 0, 0, static_cast<float>(W()), kBar * s }, m_theme.bar);
        a_fonts.Draw(m_canvas, 34 * s, 50 * s, m_status.time, 24 * s, m_theme.text, true);
        for (int i = 0; i < 4; ++i) {
            const float bh = (8 + i * 5) * s;
            m_canvas.Fill({ (360 + i * 9) * s, 52 * s - bh, 6 * s, bh }, i < 3 ? m_theme.accent : Hex(0x355060), 1.5f * s);
        }
        if (m_status.unread > 0) {
            const auto n = std::to_string(std::min(m_status.unread, 99));
            const float w = std::max(26 * s, a_fonts.Width(n, 16 * s, true) + 12 * s);
            m_canvas.Fill({ 404 * s, 33 * s, w, 22 * s }, m_theme.accent, 11 * s);
            a_fonts.Draw(m_canvas, 404 * s + (w - a_fonts.Width(n, 16 * s, true)) / 2, 50 * s, n, 16 * s, m_theme.bg, true);
        }
    }

    namespace
    {
        void Header(Canvas& a_c, Fonts& a_f, const Theme& a_th, float a_s, float a_ox, float a_oy, float a_w, const std::string& a_title, const std::string& a_sub,
            bool a_back)
        {
            a_c.Fill({ a_ox, a_oy + kBar * a_s, a_w, (kHeader - kBar) * a_s }, a_th.bg);
            float x = a_ox + 24 * a_s;
            if (a_back) {
                a_f.Draw(a_c, a_ox + 22 * a_s, a_oy + 118 * a_s, "\u2039", 44 * a_s, a_th.accent, true);
                x = a_ox + 64 * a_s;
            }
            a_f.Draw(a_c, x, a_oy + 118 * a_s, a_title, 32 * a_s, a_th.text, true);
            if (!a_sub.empty()) a_f.Draw(a_c, x + a_f.Width(a_title, 32 * a_s, true) + 12 * a_s, a_oy + 118 * a_s, a_sub, 20 * a_s, a_th.quiet, false);
            a_c.Fill({ a_ox, a_oy + (kHeader - 1.5f) * a_s, a_w, 1.5f * a_s }, a_th.cardEdge);
        }

        // Flare points: a small gold coin and the number (no font has a glyph for it everywhere)
        float Points(Canvas& a_c, Fonts& a_f, float a_x, float a_base, int a_n, float a_px, Rgba a_color)
        {
            const float r = a_px * 0.36f;
            a_c.Disc(a_x + r, a_base - a_px * 0.34f, r, a_color);
            a_c.Disc(a_x + r, a_base - a_px * 0.34f, r * 0.55f, Hex(0x2A2210, 160));
            const auto n = std::to_string(a_n);
            a_f.Draw(a_c, a_x + r * 2 + a_px * 0.25f, a_base, n, a_px, a_color, true);
            return r * 2 + a_px * 0.25f + a_f.Width(n, a_px, true);
        }
        float PointsWidth(Fonts& a_f, int a_n, float a_px) { return a_px * 0.72f + a_px * 0.25f + a_f.Width(std::to_string(a_n), a_px, true); }

        void Button(Canvas& a_c, Fonts& a_f, const Rect& a_r, const std::string& a_label, Rgba a_bg, Rgba a_fg, float a_px, bool a_pressed)
        {
            const Rgba bg = a_pressed ? Mix(a_bg, Hex(0xFFFFFF), 0.25f) : a_bg;
            a_c.Fill(a_r, bg, a_r.h / 2);
            const float w = a_f.Width(a_label, a_px, true);
            a_f.Draw(a_c, a_r.x + (a_r.w - w) / 2, a_r.y + a_r.h * 0.5f + a_px * 0.36f, a_label, a_px, a_fg, true);
        }

        bool kbCaret(const Program& a_p, float a_t)
        {
            bool up = false, done = false;
            for (const auto& e : a_p.Events()) {
                if (e.t > a_t) continue;
                if (e.mark == Program::Mark::Key) up = true;
                if (e.mark == Program::Mark::Upload) done = true;
            }
            return up && !done;
        }
        // a press on the a_n-th thing of a kind (n is index + 1)
        bool PressedNth(const Program& a_p, float a_t, const char* a_what, int a_n)
        {
            for (const auto& e : a_p.Events()) {
                if (e.mark == Program::Mark::Press && e.s == a_what && e.n == a_n && e.t <= a_t && a_t <= e.t + 0.22f) return true;
            }
            return false;
        }
        bool PressedNow(const Program& a_p, float a_t, const char* a_what)
        {
            for (const auto& e : a_p.Events()) {
                if (e.mark == Program::Mark::Press && e.s == a_what && e.t <= a_t && a_t <= e.t + 0.22f) return true;
            }
            return false;
        }
        const Program::Event* Last(const Program& a_p, float a_t, Program::Mark a_m)
        {
            const Program::Event* found = nullptr;
            for (const auto& e : a_p.Events()) {
                if (e.mark == a_m && e.t <= a_t) found = &e;
            }
            return found;
        }

        // a picture drawn to fill a_r, cut from its middle (never stretched)
        void Cover(Canvas& a_c, const Image& a_img, const Rect& a_r, float a_radius)
        {
            if (a_img.Empty()) return;
            const float ra = a_r.w / std::max(a_r.h, 1.0f), ia = a_img.w / static_cast<float>(a_img.h);
            Rect from{ 0, 0, static_cast<float>(a_img.w), static_cast<float>(a_img.h) };
            if (ia > ra) {
                from.w = a_img.h * ra;
                from.x = (a_img.w - from.w) / 2;
            } else {
                from.h = a_img.w / ra;
                from.y = (a_img.h - from.h) / 2;
            }
            a_c.Draw(a_img, a_r, 1.0f, a_radius, &from);
        }
        // a picture fitted inside a_r (all of it shows)
        Rect Fit(const Image& a_img, const Rect& a_r)
        {
            if (a_img.Empty()) return a_r;
            const float k = std::min(a_r.w / a_img.w, a_r.h / a_img.h);
            const float w = a_img.w * k, h = a_img.h * k;
            return { a_r.x + (a_r.w - w) / 2, a_r.y + (a_r.h - h) / 2, w, h };
        }
    }

    // 2.7.1: World is the chatbox itself: its tabs, its posts with the newest at the bottom, its line to type in.
    void Device::DrawChat(Fonts& a_fonts, const Feed& a_feed, float a_scroll, std::uint32_t a_pressed, float a_bottom, float a_ox, float a_oy)
    {
        const float s = m_s, w = static_cast<float>(W());
        const auto& look = Chat();
        m_canvas.Fill({ a_ox, a_oy + kBar * s, w, H() - kBar * s }, look.bg);
        const Rect v{ a_ox, a_oy + m_view.y, w, a_bottom - m_view.y };
        a_feed.Draw(m_canvas, v, std::clamp(a_scroll, -60.0f * s, std::max(0.0f, a_feed.Height() - v.h) + 60.0f * s), a_pressed);
        m_canvas.Fill({ a_ox, a_oy + kBar * s, w, m_view.y - kBar * s }, look.head);
        static const char* const tabs[] = { "GENERAL", "WORLD", "TRADE", "FACTION", "PARTY" };
        const float px = 16.5f * s, y = a_oy + kBar * s + 29 * s;
        float all = 0;
        for (const auto* t : tabs) all += a_fonts.Width(t, px, Fonts::kBold);
        const float gap = (w - 24 * s - all) / 5.0f;
        float x = a_ox + 12 * s;
        for (const auto* t : tabs) {
            const float tw = a_fonts.Width(t, px, Fonts::kBold);
            const bool on = t == tabs[1];
            if (on) {
                m_canvas.Fill({ x, a_oy + kBar * s + 6 * s, tw + gap, 34 * s }, { look.accent.r, look.accent.g, look.accent.b, 36 }, 5 * s);
                m_canvas.Fill({ x, a_oy + kBar * s + 38.5f * s, tw + gap, 1.5f * s }, look.accent);
            }
            a_fonts.Draw(m_canvas, x + gap / 2, y, t, px, on ? look.accent : look.quiet, Fonts::kBold);
            x += tw + gap;
        }
        m_canvas.Fill({ a_ox, a_oy + m_view.y - 1.5f * s, w, 1.5f * s }, { look.accent.r, look.accent.g, look.accent.b, 60 });
    }

    void Device::DrawLine(Fonts& a_fonts, const Program& a_p, float a_t, const std::vector<std::string>& a_words, bool a_typing, const Rect& a_field, float a_ox, float a_oy)
    {
        const float s = m_s, px = 22 * s;
        const auto& look = Chat();
        const auto& act = a_p.Act();
        const Rect f{ a_field.x + a_ox, a_field.y + a_oy, a_field.w, a_field.h };
        m_canvas.Fill(f, look.line, 11 * s);
        if (PressedNow(a_p, a_t, "pen") || a_typing) m_canvas.Frame(f, { look.accent.r, look.accent.g, look.accent.b, 90 }, 11 * s, 1.5f * s);
        float y = f.y + 27 * s;   // the middle of its first row
        if (a_typing && act.picture && !act.picture->Empty()) {
            Cover(m_canvas, *act.picture, { f.x + 14 * s, f.y + 12 * s, 100 * s, 100 * s }, 8 * s);
            y += 112 * s;
        }
        // the plus, and where it goes
        m_canvas.Disc(f.x + 28 * s, y, 13 * s, look.icon);
        m_canvas.Fill({ f.x + 21 * s, y - 1.5f * s, 14 * s, 3 * s }, look.line);
        m_canvas.Fill({ f.x + 26.5f * s, y - 7 * s, 3 * s, 14 * s }, look.line);
        const auto& to = act.where;
        const bool typed = act.kind == Activity::Kind::Write;
        const std::string where = !typed || to.empty() ? std::string("World") : to;
        const bool whisper = where.starts_with("Whisper"), world = where == "World";
        const auto name = a_fonts.Wrap(where, 16.5f * s, Fonts::kBold, 170 * s, 1);
        const float cw = a_fonts.Width(name.empty() ? where : name[0], 16.5f * s, Fonts::kBold) + 18 * s, cx = f.x + 52 * s;
        m_canvas.Fill({ cx, y - 14 * s, cw, 28 * s }, Hex(0xFFEBC8, 18), 6 * s);
        a_fonts.Draw(m_canvas, cx + 9 * s, y + 6 * s, name.empty() ? where : name[0], 16.5f * s, whisper ? Hex(0xFF80FF) : world ? Hex(0xFFC0C0) : Hex(0x9FB8FF), Fonts::kBold);
        // the words: the first row beside where it goes, the next ones under it
        const float x = cx + cw + 12 * s;
        float end = x;
        if (a_words.empty()) {
            a_fonts.Draw(m_canvas, x, y + 7.5f * s, world ? "Say something..." : whisper ? "Whisper..." : "Message them...", px, Hex(0x918876), Fonts::kText);
        }
        for (std::size_t i = 0; i < a_words.size(); ++i) end = x + a_fonts.Draw(m_canvas, x, y + 7.5f * s + i * 30 * s, a_words[i], px, Hex(0xDAD2C0), Fonts::kText);
        if (a_typing && std::fmod(a_t, 1.0f) < 0.6f) m_canvas.Fill({ end + 2 * s, y - 13 * s + std::max(0, static_cast<int>(a_words.size()) - 1) * 30 * s, 2.5f * s, 27 * s }, look.accent);
        if (a_typing) return;
        // an emoji's face at its end
        const float ex = f.x + f.w - 30 * s;
        m_canvas.Ring(ex, y, 13 * s, 2.5f * s, look.icon);
        m_canvas.Disc(ex - 4.5f * s, y - 3 * s, 2 * s, look.icon);
        m_canvas.Disc(ex + 4.5f * s, y - 3 * s, 2 * s, look.icon);
        for (int i = -4; i <= 4; ++i) m_canvas.Disc(ex + i * 1.5f * s, y + (6.5f - 0.16f * i * i) * s, 1.2f * s, look.icon);
    }

    void Device::DrawFeedPage(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy)
    {
        const Feed* f = a_p.FeedOf(a_t);
        if (!f) return;
        const Layout l{ static_cast<float>(W()), static_cast<float>(H()), m_s };
        DrawChat(a_fonts, *f, a_p.ChatScroll(a_span, a_t), a_p.PressedAt(a_t), m_view.y + m_view.h, a_ox, a_oy);
        DrawLine(a_fonts, a_p, a_t, {}, false, l.Field(), a_ox, a_oy);
    }

    void Device::DrawKeyboard(Fonts& a_fonts, const Keyboard& a_kb, int a_lit, float a_ox, float a_oy)
    {
        const float s = m_s;
        m_canvas.Fill({ a_kb.area.x + a_ox, a_kb.area.y + a_oy, a_kb.area.w, a_kb.area.h + kBottom * s }, Hex(0x0E1820));
        for (std::size_t i = 0; i < a_kb.keys.size(); ++i) {
            const auto& k = a_kb.keys[i];
            Rect r = k.r;
            r.x += a_ox, r.y += a_oy;
            const bool lit = static_cast<int>(i) == a_lit;
            const bool fn = k.chars.size() != 1 || k.chars == "\b" || k.chars == "\n";
            m_canvas.Fill(r, lit ? m_theme.accent : fn ? Hex(0x1C2C38) : Hex(0x26394A), 9 * s);
            if (!k.label.empty()) {
                const float px = k.label.size() > 1 && k.label[0] != '\xE2' && k.label[0] != '\xF0' ? 20 * s : 27 * s;
                const float w = a_fonts.Width(k.label, px, false);
                a_fonts.Draw(m_canvas, r.x + (r.w - w) / 2, r.y + r.h * 0.5f + px * 0.36f, k.label, px, lit ? m_theme.bg : m_theme.text, false);
            }
            if (lit && k.chars.size() == 1 && k.chars[0] >= 'a' && k.chars[0] <= 'z') {   // the key pops up above the finger
                const Rect pop{ r.x - 8 * s, r.y - r.h - 16 * s, r.w + 16 * s, r.h + 10 * s };
                m_canvas.Fill(pop, Hex(0x3A5468), 12 * s);
                const float w = a_fonts.Width(k.label, 40 * s, true);
                a_fonts.Draw(m_canvas, pop.x + (pop.w - w) / 2, pop.y + pop.h * 0.68f, k.label, 40 * s, m_theme.text, true);
            }
        }
    }

    // Typing over the chat: the posts, the line with the words so far on the keyboard, both moving with it.
    void Device::DrawTyping(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_rise)
    {
        const Feed* f = a_p.FeedOf(a_t);
        if (!f) return;
        const float s = m_s;
        const Layout l{ static_cast<float>(W()), static_cast<float>(H()), s };
        // the words so far (a negative count: one wrong letter on the end, about to go); none once it is sent
        const auto* sent = Last(a_p, a_t, Program::Mark::Sent);
        const int shown = sent ? 0 : a_p.CharsAt(a_t);
        const auto ends = CpEnds(a_p.typing);
        std::string text;
        if (shown > 0 && !ends.empty()) text = a_p.typing.substr(0, ends[static_cast<std::size_t>(std::min<int>(shown, static_cast<int>(ends.size())) - 1)]);
        else if (shown < 0 && !ends.empty()) {
            const int keep = std::min<int>(-shown - 1, static_cast<int>(ends.size()));
            text = keep > 0 ? a_p.typing.substr(0, ends[static_cast<std::size_t>(keep - 1)]) : std::string{};
            text += "x";
        }
        const auto& to = a_p.Act().where;
        const float chip = std::min(170 * s, a_fonts.Width(to.empty() ? std::string("World") : to, 16.5f * s, Fonts::kBold)) + 18 * s;
        auto words = text.empty() ? std::vector<std::string>{} : a_fonts.Wrap(text, 22 * s, Fonts::kText, W() - 24 * s - 64 * s - chip - 58 * s);
        if (words.size() > 4) words.erase(words.begin(), words.end() - 4);
        const bool picture = !sent && a_p.Act().picture && !a_p.Act().picture->Empty();
        const auto rest = l.Field(), up = l.Field(static_cast<int>(words.size()), picture);
        const Rect field{ rest.x, Lerp(rest.y, up.y, a_rise), rest.w, Lerp(rest.h, up.h, a_rise) };
        DrawChat(a_fonts, *f, a_p.ChatScroll(a_span, a_t), 0, field.y - 8 * s, 0, 0);
        DrawLine(a_fonts, a_p, a_t, words, a_rise > 0.5f, field, 0, 0);
        if (a_rise > 0.5f) {   // the button that sends it
            auto b = l.Send();
            b.y = field.y + field.h - 49 * s;
            const bool ready = !text.empty(), down = PressedNow(a_p, a_t, "send");
            const float cx = b.x + b.w / 2, cy = b.y + b.h / 2;
            m_canvas.Disc(cx, cy, b.w / 2, down ? Hex(0xF0D88A) : ready ? Chat().accent : Hex(0x3A2F20));
            const Rgba ink = ready || down ? Hex(0x17120C) : Hex(0x8A7F6A);
            m_canvas.Fill({ cx - 1.75f * s, cy - 8 * s, 3.5f * s, 18 * s }, ink, 1.5f * s);
            for (int i = 0; i <= 14; ++i) {
                m_canvas.Disc(cx - i * 0.55f * s, cy - 9 * s + i * 0.55f * s, 1.7f * s, ink);
                m_canvas.Disc(cx + i * 0.55f * s, cy - 9 * s + i * 0.55f * s, 1.7f * s, ink);
            }
        }
        DrawKeyboard(a_fonts, Keyboard::Make(l.Keys(), s), a_p.KeyAt(a_t), 0, (1.0f - a_rise) * (kKeysH + kBottom) * s);
    }

    void Device::DrawShop(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const Layout l{ static_cast<float>(W()), static_cast<float>(H()), s };
        const auto& act = a_p.Act();
        m_canvas.Fill({ a_ox, a_oy + kBar * s, static_cast<float>(W()), H() - kBar * s }, m_theme.bg);
        const float scroll = a_p.ScrollAt(a_span, a_t);
        Rect content = l.Content();
        content.x += a_ox, content.y += a_oy;
        m_canvas.Clip(content);
        // the kinds as chips (they scroll with the list)
        const char* chips[] = { "All", "Names", "Frames", "Badges" };
        for (int i = 0; i < 4; ++i) {
            auto r = l.Chip(i, kHeader * s + 12 * s - scroll);
            r.x += a_ox, r.y += a_oy;
            m_canvas.Fill(r, i == 0 ? Hex(0x14303E) : Hex(0x111B23), r.h / 2);
            const float w = a_fonts.Width(chips[i], 18 * s, true);
            a_fonts.Draw(m_canvas, r.x + (r.w - w) / 2, r.y + r.h * 0.64f, chips[i], 18 * s, i == 0 ? m_theme.accent : m_theme.quiet, true);
        }
        const bool owned = Last(a_p, a_t, Program::Mark::Owned) != nullptr;
        for (std::size_t i = 0; i < act.items.size(); ++i) {
            auto r = l.ShopRow(static_cast<int>(i), scroll);
            r.x += a_ox, r.y += a_oy;
            if (r.y + r.h < content.y || r.y > content.y + content.h) continue;
            const auto& it = act.items[i];
            const bool pressed = PressedNth(a_p, a_t, "row", static_cast<int>(i) + 1);
            m_canvas.Fill(r, pressed ? m_theme.press : m_theme.card, 16 * s);
            m_canvas.Disc(r.x + 48 * s, r.y + r.h / 2, 32 * s, Hex(it.color, 60));
            m_canvas.Ring(r.x + 48 * s, r.y + r.h / 2, 32 * s, 2 * s, Hex(it.color, 200));
            const char* g = KindGlyph(it.kind);
            const float gw = a_fonts.Width(g, 26 * s, true);
            a_fonts.Draw(m_canvas, r.x + 48 * s - gw / 2, r.y + r.h / 2 + 9 * s, g, 26 * s, Hex(it.color), true);
            a_fonts.Draw(m_canvas, r.x + 96 * s, r.y + 38 * s, it.name, 23 * s, m_theme.text, true);
            auto sub = std::string(KindName(it.kind));
            a_fonts.Draw(m_canvas, r.x + 96 * s, r.y + 68 * s, sub, 17 * s, m_theme.quiet, false);
            const bool mine = owned && act.bought == static_cast<int>(i);
            if (mine) {
                const float pw = a_fonts.Width("Owned", 19 * s, true);
                a_fonts.Draw(m_canvas, r.x + r.w - 18 * s - pw, r.y + r.h / 2 + 7 * s, "Owned", 19 * s, Hex(0x7BE07B), true);
            } else {
                Points(m_canvas, a_fonts, r.x + r.w - 18 * s - PointsWidth(a_fonts, it.price, 19 * s), r.y + r.h / 2 + 7 * s, it.price, 19 * s, Hex(0xF0C060));
            }
        }
        m_canvas.NoClip();
        int points = act.points;
        if (owned && act.bought >= 0 && act.bought < static_cast<int>(act.items.size())) points = std::max(0, points - act.items[static_cast<std::size_t>(act.bought)].price);
        Header(m_canvas, a_fonts, m_theme, s, a_ox, a_oy, static_cast<float>(W()), "Flare", "", false);
        const float pw = PointsWidth(a_fonts, points, 21 * s) + 28 * s;
        m_canvas.Fill({ a_ox + W() - 24 * s - pw, a_oy + 90 * s, pw, 38 * s }, Hex(0x2A2210), 19 * s);
        Points(m_canvas, a_fonts, a_ox + W() - 24 * s - pw + 14 * s, a_oy + 116 * s, points, 21 * s, Hex(0xF0C060));
    }

    void Device::DrawItem(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const Layout l{ static_cast<float>(W()), static_cast<float>(H()), s };
        const auto& act = a_p.Act();
        const int i = a_p.Spans()[static_cast<std::size_t>(a_span)].arg;
        m_canvas.Fill({ a_ox, a_oy + kBar * s, static_cast<float>(W()), H() - kBar * s }, m_theme.bg);
        Header(m_canvas, a_fonts, m_theme, s, a_ox, a_oy, static_cast<float>(W()), "Flare", "", true);
        if (i < 0 || i >= static_cast<int>(act.items.size())) return;
        const auto& it = act.items[static_cast<std::size_t>(i)];
        const float cx = a_ox + W() / 2.0f, cy = a_oy + 320 * s;
        m_canvas.Disc(cx, cy, 120 * s, Hex(it.color, 40));
        m_canvas.Disc(cx, cy, 92 * s, Hex(it.color, 70));
        m_canvas.Ring(cx, cy, 92 * s, 4 * s, Hex(it.color, 230));
        const char* g = KindGlyph(it.kind);
        const float gw = a_fonts.Width(g, 76 * s, true);
        a_fonts.Draw(m_canvas, cx - gw / 2, cy + 27 * s, g, 76 * s, Hex(it.color), true);
        const float nw = a_fonts.Width(it.name, 34 * s, true);
        a_fonts.Draw(m_canvas, cx - nw / 2, a_oy + 510 * s, it.name, 34 * s, m_theme.text, true);
        const std::string kind = KindName(it.kind);
        const float kw = a_fonts.Width(kind, 19 * s, false);
        a_fonts.Draw(m_canvas, cx - kw / 2, a_oy + 548 * s, kind, 19 * s, m_theme.quiet, false);
        float y = a_oy + 600 * s;
        for (const auto& line : a_fonts.Wrap(it.desc, 22 * s, false, W() - 90 * s, 4)) {
            const float w = a_fonts.Width(line, 22 * s, false);
            a_fonts.Draw(m_canvas, cx - w / 2, y, line, 22 * s, m_theme.text, false);
            y += a_fonts.LineHeight(22 * s);
        }
        const bool owned = Last(a_p, a_t, Program::Mark::Owned) != nullptr && act.bought == i;
        auto buy = l.Buy();
        buy.x += a_ox, buy.y += a_oy;
        Button(m_canvas, a_fonts, buy, owned ? std::string("Owned \u2714") : "Buy \u00B7 " + std::to_string(it.price) + " points", owned ? Hex(0x1E3A2A) : Hex(0xC9963A),
            owned ? Hex(0x7BE07B) : Hex(0x1A1206), 26 * s, PressedNow(a_p, a_t, "buy"));
    }

    void Device::DrawProfile(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const Layout l{ static_cast<float>(W()), static_cast<float>(H()), s };
        const auto& per = a_p.Act().person;
        const float scroll = a_p.ScrollAt(a_span, a_t);
        Rect area = l.Full();
        area.x += a_ox, area.y += a_oy;
        m_canvas.Fill({ a_ox, a_oy + kBar * s, static_cast<float>(W()), H() - kBar * s }, m_theme.bg);
        m_canvas.Clip(area);
        const float top = area.y - scroll;
        // the cover, the avatar, the name in its colour
        m_canvas.Fill({ area.x, top, area.w, 170 * s }, Mix(Hex(per.color), m_theme.bg, 0.72f));
        m_canvas.Fill({ area.x, top + 110 * s, area.w, 60 * s }, Hex(0x0A1117, 90));
        const float ax = area.x + 40 * s, ay = top + 104 * s, ar = 70 * s;
        m_canvas.Disc(ax + ar, ay + ar, ar + 5 * s, m_theme.bg);
        if (per.avatar && !per.avatar->Empty()) m_canvas.Draw(*per.avatar, { ax, ay, ar * 2, ar * 2 }, 1.0f, ar);
        else m_canvas.Disc(ax + ar, ay + ar, ar, m_theme.cardEdge);
        m_canvas.Ring(ax + ar, ay + ar, ar + 2 * s, 3 * s, Hex(per.color, 200));
        a_fonts.Draw(m_canvas, area.x + 30 * s, top + 290 * s, per.name, 32 * s, Hex(per.color), true);
        float y = top + 322 * s;
        if (!per.role.empty()) {
            for (const auto& ln : a_fonts.Wrap(per.role, 19 * s, false, area.w - 60 * s, 2)) {
                a_fonts.Draw(m_canvas, area.x + 30 * s, y, ln, 19 * s, m_theme.quiet, false);
                y += a_fonts.LineHeight(19 * s);
            }
        }
        float cx = area.x + 30 * s;
        for (const auto* chip : { &per.badge, &per.tier }) {
            if (chip->empty()) continue;
            const float w = a_fonts.Width(*chip, 17 * s, true) + 24 * s;
            m_canvas.Fill({ cx, y + 4 * s, w, 32 * s }, Hex(0x14303E), 16 * s);
            a_fonts.Draw(m_canvas, cx + 12 * s, y + 26 * s, *chip, 17 * s, m_theme.accent, true);
            cx += w + 10 * s;
        }
        // the numbers
        const float ny = top + 420 * s;
        const std::pair<std::string, std::string> stats[] = { { std::to_string(per.posts.size()), "posts" }, { std::to_string(per.pictures.size()), "pictures" },
            { std::to_string(per.friends), "friends" } };
        for (int i = 0; i < 3; ++i) {
            const float x = area.x + 30 * s + i * 140 * s;
            a_fonts.Draw(m_canvas, x, ny, stats[i].first, 26 * s, m_theme.text, true);
            a_fonts.Draw(m_canvas, x + a_fonts.Width(stats[i].first, 26 * s, true) + 8 * s, ny, stats[i].second, 18 * s, m_theme.quiet, false);
        }
        m_canvas.Fill({ area.x, top + l.ProfileHead() - 10 * s, area.w, 1.5f * s }, m_theme.cardEdge);
        // the pictures
        for (std::size_t i = 0; i < per.pictures.size(); ++i) {
            auto r = l.Grid(static_cast<int>(i), scroll);
            r.x += a_ox, r.y += a_oy;
            if (r.y + r.h < area.y || r.y > area.y + area.h) continue;
            if (per.pictures[i] && !per.pictures[i]->Empty()) Cover(m_canvas, *per.pictures[i], r, 6 * s);
            else m_canvas.Fill(r, m_theme.card, 6 * s);
            if (PressedNth(a_p, a_t, "cell", static_cast<int>(i) + 1)) m_canvas.Fill(r, Hex(0xFFFFFF, 50), 6 * s);
        }
        // their posts under the pictures
        if (a_p.feedSent) {
            const float rows = std::ceil(per.pictures.size() / 3.0f);
            const float py = top + l.ProfileHead() + rows * (l.Cell() + 6 * s) + 20 * s;
            Rect v{ area.x, area.y, area.w, area.h };
            a_p.feedSent->Draw(m_canvas, { v.x, py, v.w, area.y + area.h - py + 2000 * s }, 0.0f, 0);
            m_canvas.Clip(area);
        }
        m_canvas.NoClip();
        // the bar on top: back and their name
        m_canvas.Fill({ a_ox, a_oy + kBar * s, static_cast<float>(W()), 62 * s }, Alpha(m_theme.bg, 0.85f));
        a_fonts.Draw(m_canvas, a_ox + 22 * s, a_oy + kBar * s + 46 * s, "\u2039", 44 * s, m_theme.accent, true);
        a_fonts.Draw(m_canvas, a_ox + 64 * s, a_oy + kBar * s + 42 * s, "SkyBook", 24 * s, m_theme.text, true);
    }

    void Device::DrawPicture(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        (void)a_t;
        const auto& per = a_p.Act().person;
        const int i = a_p.Spans()[static_cast<std::size_t>(a_span)].arg;
        m_canvas.Fill({ a_ox, a_oy + kBar * s, static_cast<float>(W()), H() - kBar * s }, Hex(0x000000));
        if (i >= 0 && i < static_cast<int>(per.pictures.size()) && per.pictures[static_cast<std::size_t>(i)]) {
            const auto& img = *per.pictures[static_cast<std::size_t>(i)];
            const auto r = Fit(img, { a_ox, a_oy + kBar * s + 70 * s, static_cast<float>(W()), H() - kBar * s - 170 * s });
            m_canvas.Draw(img, r, 1.0f, 0.0f);
        }
        a_fonts.Draw(m_canvas, a_ox + 22 * s, a_oy + kBar * s + 46 * s, "\u2039", 44 * s, Hex(0xFFFFFF), true);
        a_fonts.Draw(m_canvas, a_ox + 64 * s, a_oy + kBar * s + 42 * s, per.name, 22 * s, Hex(per.color), true);
        const std::string row = "\U0001F44D  \U0001F4AC  \u2728";
        a_fonts.Draw(m_canvas, a_ox + 30 * s, a_oy + H() - 60 * s, row, 28 * s, m_theme.text, false);
    }

    void Device::DrawCamera(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const Layout l{ static_cast<float>(W()), static_cast<float>(H()), s };
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        // the viewfinder: dark, lit from the middle (what the lens sees is the game's own picture, drawn only once taken)
        for (int band = 0; band < 12; ++band) {
            const float k = band / 11.0f;
            m_canvas.Fill({ a_ox, a_oy + kBar * s + k * (h - kBar * s) * 0.92f, w, (h - kBar * s) / 11.0f + 2 }, Mix(Hex(0x1B2A30), Hex(0x050809), std::fabs(k - 0.45f) * 1.6f));
        }
        for (int i = 1; i < 3; ++i) {   // the thirds
            m_canvas.Fill({ a_ox + w * i / 3.0f, a_oy + kBar * s, 1.5f * s, h - kBar * s - 240 * s }, Hex(0xFFFFFF, 40));
            m_canvas.Fill({ a_ox, a_oy + kBar * s + (h - kBar * s - 240 * s) * i / 3.0f, w, 1.5f * s }, Hex(0xFFFFFF, 40));
        }
        const bool selfie = a_p.Act().selfie;
        const float pulse = 0.5f + 0.5f * std::sin(a_t * 4.0f);
        const Rect focus{ a_ox + w * 0.3f, a_oy + h * 0.28f, w * 0.4f, w * 0.46f };
        m_canvas.Frame(focus, Hex(0xF5D76E, static_cast<std::uint8_t>(150 + 90 * pulse)), 10 * s, 3 * s);
        if (selfie) a_fonts.Draw(m_canvas, focus.x, focus.y - 12 * s, "face", 17 * s, Hex(0xF5D76E), true);
        // the modes and the shutter
        const char* modes[] = { "PHOTO", "SELFIE", "SHORT" };
        for (int i = 0; i < 3; ++i) {
            const bool on = (i == 1) == selfie && i != 2;
            const float tw = a_fonts.Width(modes[i], 18 * s, true);
            a_fonts.Draw(m_canvas, a_ox + w / 2 + (i - 1) * 120 * s - tw / 2, a_oy + h - 236 * s, modes[i], 18 * s, on ? Hex(0xF5D76E) : Hex(0xB0B8C0), true);
        }
        auto sh = l.Shutter();
        sh.x += a_ox, sh.y += a_oy;
        const bool down = PressedNow(a_p, a_t, "shutter");
        m_canvas.Ring(sh.x + sh.w / 2, sh.y + sh.h / 2, sh.w / 2, 6 * s, Hex(0xFFFFFF));
        m_canvas.Disc(sh.x + sh.w / 2, sh.y + sh.h / 2, sh.w / 2 - (down ? 16 : 11) * s, down ? Hex(0xD0D0D0) : Hex(0xFFFFFF));
        m_canvas.Disc(a_ox + 80 * s, sh.y + sh.h / 2, 32 * s, Hex(0x2A3A44));   // the last picture's thumb
        m_canvas.Ring(a_ox + w - 80 * s, sh.y + sh.h / 2, 24 * s, 4 * s, Hex(0xFFFFFF));   // flip
        m_canvas.Disc(a_ox + w - 80 * s + 24 * s, sh.y + sh.h / 2 - 4 * s, 7 * s, Hex(0xFFFFFF));
    }

    void Device::DrawReview(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        const auto& act = a_p.Act();
        m_canvas.Fill({ a_ox, a_oy + kBar * s, w, h - kBar * s }, Hex(0x050809));
        const Rect area{ a_ox + 16 * s, a_oy + kBar * s + 70 * s, w - 32 * s, h - kBar * s - 330 * s };
        const char* names[] = { "Original", "Warm", "Cool", "Dusk", "Mono" };
        const char* keys[] = { "plain", "warm", "cool", "dusk", "mono" };
        int pick = 0;
        if (const auto* e = Last(a_p, a_t, Program::Mark::Pick)) pick = std::clamp(e->n, 0, 4);
        if (act.picture && !act.picture->Empty()) {
            const auto r = Fit(*act.picture, area);
            m_canvas.Draw(*act.picture, r, 1.0f, 12 * s);
            const auto tint = FilterTint(keys[pick]);
            if (tint.a) m_canvas.Fill(r, tint, 12 * s);
        } else {   // being saved: a spinner
            const float a = a_t * 6.0f;
            for (int i = 0; i < 8; ++i) {
                const float k = (i + 1) / 8.0f;
                m_canvas.Disc(area.x + area.w / 2 + std::cos(a + i * 0.785f) * 36 * s, area.y + area.h / 2 + std::sin(a + i * 0.785f) * 36 * s, 6 * s,
                    Hex(0xD8E6EE, static_cast<std::uint8_t>(60 + 180 * k)));
            }
        }
        a_fonts.Draw(m_canvas, a_ox + 22 * s, a_oy + kBar * s + 46 * s, "\u2039", 44 * s, Hex(0xFFFFFF), true);
        a_fonts.Draw(m_canvas, a_ox + 64 * s, a_oy + kBar * s + 42 * s, act.selfie ? "Selfie" : "Photo", 24 * s, Hex(0xFFFFFF), true);
        const Layout l{ w, h, s };
        const float chipsY = h - 230 * s;
        for (int i = 0; i < 4; ++i) {
            auto r = l.Chip(i, chipsY);
            r.x += a_ox, r.y += a_oy;
            m_canvas.Fill(r, i == pick ? Hex(0x14303E) : Hex(0x111B23), r.h / 2);
            const float tw = a_fonts.Width(names[i], 17 * s, true);
            a_fonts.Draw(m_canvas, r.x + (r.w - tw) / 2, r.y + r.h * 0.64f, names[i], 17 * s, i == pick ? m_theme.accent : m_theme.quiet, true);
        }
        Rect keep{ a_ox + w - 170 * s, a_oy + h - 140 * s, 150 * s, 70 * s };
        Button(m_canvas, a_fonts, keep, "Keep", m_theme.accent, m_theme.bg, 24 * s, PressedNow(a_p, a_t, "keep"));
        a_fonts.Draw(m_canvas, a_ox + 30 * s, a_oy + h - 94 * s, "\u2702  \u2600  \u2728", 30 * s, m_theme.quiet, false);
    }

    void Device::DrawEditor(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        const Layout l{ w, h, s };
        const auto& act = a_p.Act();
        m_canvas.Fill({ a_ox, a_oy + kBar * s, w, h - kBar * s }, m_theme.bg);
        // the bar: back, SkyTube, upload
        a_fonts.Draw(m_canvas, a_ox + 22 * s, a_oy + kBar * s + 46 * s, "\u2039", 44 * s, m_theme.accent, true);
        a_fonts.Draw(m_canvas, a_ox + 64 * s, a_oy + kBar * s + 42 * s, "New short", 24 * s, m_theme.text, true);
        const Rect up{ a_ox + w - 180 * s, a_oy + kBar * s + 10 * s, 160 * s, 50 * s };
        const auto* upAt = Last(a_p, a_t, Program::Mark::Upload);
        const auto* doneAt = Last(a_p, a_t, Program::Mark::Uploaded);
        Button(m_canvas, a_fonts, up, doneAt ? std::string("Posted") : upAt ? std::string("Uploading") : std::string("Upload"),
            doneAt ? Hex(0x1E3A2A) : Hex(0xE0483C), doneAt ? Hex(0x7BE07B) : Hex(0xFFFFFF), 21 * s, PressedNow(a_p, a_t, "upload"));
        // the preview, with the filter picked and the title over it
        std::string filter = "plain";
        if (const auto* e = Last(a_p, a_t, Program::Mark::Pick)) filter = e->s;
        const Rect pv{ a_ox + 70 * s, a_oy + kBar * s + 80 * s, w - 140 * s, 400 * s };
        for (int band = 0; band < 10; ++band) {
            const float k = band / 9.0f;
            m_canvas.Fill({ pv.x, pv.y + k * pv.h * 0.9f, pv.w, pv.h / 9.0f + 2 }, Mix(Hex(0x24404C), Hex(0x0C161C), k));
        }
        const auto tint = FilterTint(filter);
        if (tint.a) m_canvas.Fill(pv, tint, 0);
        m_canvas.Frame(pv, m_theme.cardEdge, 12 * s, 2 * s);
        const bool playing = !a_p.Events().empty();
        const float play = std::fmod(a_t, 6.0f) / 6.0f;
        if (playing) {
            const float tri = 40 * s;
            const float cx = pv.x + pv.w / 2, cy = pv.y + pv.h / 2;
            for (int i = 0; i < static_cast<int>(tri); ++i)
                m_canvas.Fill({ cx - tri / 2 + i, cy - (tri - i) * 0.6f, 1.2f, (tri - i) * 1.2f }, Hex(0xFFFFFF, 180));
        }
        const int shown = a_p.CharsAt(a_t);
        const auto ends = CpEnds(a_p.typing);
        std::string title;
        if (shown > 0 && !ends.empty()) title = a_p.typing.substr(0, ends[static_cast<std::size_t>(std::min<int>(shown, static_cast<int>(ends.size())) - 1)]);
        if (!title.empty()) {
            auto lines = a_fonts.Wrap(title, 24 * s, true, pv.w - 30 * s, 2);
            float y = pv.y + pv.h - 24 * s - (lines.size() - 1) * a_fonts.LineHeight(24 * s);
            for (const auto& ln : lines) {
                const float tw = a_fonts.Width(ln, 24 * s, true);
                a_fonts.Draw(m_canvas, pv.x + (pv.w - tw) / 2 + 2 * s, y + 2 * s, ln, 24 * s, Hex(0x000000, 200), true);
                a_fonts.Draw(m_canvas, pv.x + (pv.w - tw) / 2, y, ln, 24 * s, Hex(0xFFFFFF), true);
                y += a_fonts.LineHeight(24 * s);
            }
        }
        // the timeline: the clip's frames in a strip, the play head
        const float ty = a_oy + 570 * s;
        for (int i = 0; i < 8; ++i) {
            const Rect fr{ a_ox + 20 * s + i * (w - 40 * s) / 8.0f, ty, (w - 40 * s) / 8.0f - 3 * s, 56 * s };
            m_canvas.Fill(fr, Mix(Hex(0x24404C), Hex(0x0C161C), (i % 3) / 3.0f), 4 * s);
            if (tint.a) m_canvas.Fill(fr, tint, 4 * s);
        }
        m_canvas.Fill({ a_ox + 20 * s + play * (w - 40 * s), ty - 6 * s, 3 * s, 68 * s }, Hex(0xFFFFFF));
        // the filters
        const auto filters = EditorFilters(act.filter);
        for (int i = 0; i < 4 && i < static_cast<int>(filters.size()); ++i) {
            auto r = l.Chip(i, 640 * s);
            r.x += a_ox, r.y += a_oy;
            const bool on = filters[static_cast<std::size_t>(i)] == filter;
            m_canvas.Fill(r, on ? Hex(0x14303E) : Hex(0x111B23), r.h / 2);
            const auto label = Upper1(filters[static_cast<std::size_t>(i)]);
            const float tw = a_fonts.Width(label, 17 * s, true);
            a_fonts.Draw(m_canvas, r.x + (r.w - tw) / 2, r.y + r.h * 0.64f, label, 17 * s, on ? m_theme.accent : m_theme.quiet, true);
        }
        // the title's field
        const Rect field{ a_ox + 20 * s, a_oy + 720 * s, w - 40 * s, 60 * s };
        m_canvas.Fill(field, Hex(0x111B23), 12 * s);
        {
            std::string shownTitle = title;
            while (!shownTitle.empty() && a_fonts.Width(shownTitle, 21 * s, false) > field.w - 40 * s) shownTitle.erase(0, CpLen(shownTitle, 0));
            a_fonts.Draw(m_canvas, field.x + 16 * s, field.y + 40 * s, title.empty() ? std::string("Title") : shownTitle, 21 * s, title.empty() ? Hex(0x4E6878) : m_theme.text, false);
            if (kbCaret(a_p, a_t) && std::fmod(a_t, 1.0f) < 0.6f) {
                const float cx = field.x + 16 * s + (title.empty() ? 0.0f : a_fonts.Width(shownTitle, 21 * s, false)) + 2 * s;
                m_canvas.Fill({ cx, field.y + 14 * s, 3 * s, 32 * s }, m_theme.accent);
            }
        }
        // the keyboard while the title is typed; the progress while it uploads
        const auto* kbUp = Last(a_p, a_t, Program::Mark::Key);
        if (kbUp && !upAt) DrawKeyboard(a_fonts, Keyboard::Make(l.Keys(), s), a_p.KeyAt(a_t), a_ox, a_oy);
        if (upAt) {
            const float k = doneAt ? 1.0f : Clamp01((a_t - upAt->t) / 2.5f);
            const Rect bar{ a_ox + 20 * s, a_oy + 820 * s, w - 40 * s, 14 * s };
            m_canvas.Fill(bar, Hex(0x1C2C38), 7 * s);
            m_canvas.Fill({ bar.x, bar.y, bar.w * Smooth(k), bar.h }, doneAt ? Hex(0x7BE07B) : Hex(0xE0483C), 7 * s);
            const auto pct = doneAt ? std::string("On SkyTube") : std::to_string(static_cast<int>(k * 100)) + "%";
            a_fonts.Draw(m_canvas, bar.x, bar.y + 50 * s, pct, 20 * s, m_theme.quiet, false);
            if (!act.tags.empty()) {
                std::string tags;
                for (const auto& tg : act.tags) tags += (tags.empty() ? "#" : "  #") + tg;
                a_fonts.Draw(m_canvas, bar.x, bar.y + 90 * s, tags, 19 * s, m_theme.accent, false);
            }
        }
    }

    void Device::DrawShow(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        const auto& act = a_p.Act();
        const float topY = a_oy + kBar * s;
        const float bodyH = h - kBar * s;
        m_canvas.Fill({ a_ox, topY, w, bodyH }, Hex(0x0B0F14));

        // Top app bar
        const bool isShort = act.showKind == "short";
        const bool isPost = act.showKind == "post";
        const bool isShop = act.showKind == "shop";
        const Rgba barCol = isShort ? Hex(0x281012) : isPost ? Hex(0x16110C) : isShop ? Hex(0x1F180A) : Hex(0x101820);
        const Rgba accentCol = isShort ? Hex(0xFF554A) : isPost ? Hex(0xC9A84C) : isShop ? Hex(0xF0C060) : m_theme.accent;
        const std::string hdr = !act.showTitle.empty() ? act.showTitle
                                                       : isShort ? std::string("SkyTube Short")
                                                       : isPost  ? std::string("World Chat")
                                                       : isShop  ? std::string("Flare Shop")
                                                                 : std::string("Photo");
        m_canvas.Fill({ a_ox, topY, w, 66 * s }, barCol);
        m_canvas.Fill({ a_ox, topY + 64 * s, w, 2 * s }, Alpha(accentCol, 0.45f));
        a_fonts.Draw(m_canvas, a_ox + 22 * s, topY + 44 * s, hdr, 25 * s, accentCol, Fonts::kBold);

        if (isPost) {
            // High-contrast, large-print single World Chat post card so it is easy to read from arm's length
            const auto& tp = act.target;
            const Rect card{ a_ox + 18 * s, topY + 86 * s, w - 36 * s, bodyH - 120 * s };
            m_canvas.Fill(card, Hex(0x1A150F), 20 * s);
            m_canvas.Frame(card, Hex(0x4A3A24), 20 * s, 2.5f * s);
            float y = card.y + 24 * s;
            const float av = 74 * s;
            if (tp.avatar && !tp.avatar->Empty()) {
                m_canvas.Draw(*tp.avatar, { card.x + 20 * s, y, av, av }, 1.0f, av * 0.5f);
            } else {
                m_canvas.Disc(card.x + 20 * s + av * 0.5f, y + av * 0.5f, av * 0.5f, Hex(0x2E2418));
            }
            m_canvas.Ring(card.x + 20 * s + av * 0.5f, y + av * 0.5f, av * 0.5f + 2 * s, 2.5f * s, Hex(tp.nameColor ? tp.nameColor : 0xECE3CF));
            const std::string who = !tp.who.empty() ? tp.who : (!act.showSub.empty() ? act.showSub : std::string("Skyrim.net"));
            a_fonts.Draw(m_canvas, card.x + 110 * s, y + 36 * s, who, 28 * s, Hex(tp.nameColor ? tp.nameColor : 0xECE3CF), Fonts::kBold);
            if (!tp.type.empty() || !tp.time.empty()) {
                std::string meta = tp.type.empty() ? tp.time : (tp.time.empty() ? tp.type : tp.type + " · " + tp.time);
                a_fonts.Draw(m_canvas, card.x + 110 * s, y + 66 * s, meta, 19 * s, Hex(0x9A8F78), Fonts::kText);
            }
            y += av + 28 * s;
            const std::string body = !tp.text.empty() ? tp.text : act.text;
            const auto img = act.picture ? act.picture : tp.picture;
            const int maxLines = img && !img->Empty() ? 6 : 12;
            const float txtPx = img && !img->Empty() ? 25 * s : 28 * s;
            for (const auto& ln : a_fonts.Wrap(body, txtPx, Fonts::kRead, card.w - 44 * s, maxLines)) {
                a_fonts.Draw(m_canvas, card.x + 22 * s, y, ln, txtPx, Hex(0xF5EFE0), Fonts::kRead);
                y += a_fonts.LineHeight(txtPx);
            }
            if (img && !img->Empty()) {
                y += 12 * s;
                const float availH = std::max(140 * s, (card.y + card.h - 24 * s) - y);
                const auto r = Fit(*img, { card.x + 18 * s, y, card.w - 36 * s, availH });
                m_canvas.Draw(*img, r, 1.0f, 12 * s);
            }
            return;
        }

        if (isShop && !act.items.empty()) {
            const auto& it = act.items.front();
            const float cx = a_ox + w * 0.5f, cy = topY + 260 * s;
            m_canvas.Disc(cx, cy, 125 * s, Hex(it.color, 45));
            m_canvas.Disc(cx, cy, 95 * s, Hex(it.color, 80));
            m_canvas.Ring(cx, cy, 95 * s, 4 * s, Hex(it.color, 235));
            const char* g = KindGlyph(it.kind);
            const float gw = a_fonts.Width(g, 76 * s, Fonts::kBold);
            a_fonts.Draw(m_canvas, cx - gw * 0.5f, cy + 27 * s, g, 76 * s, Hex(it.color), Fonts::kBold);
            const float nw = a_fonts.Width(it.name, 34 * s, Fonts::kBold);
            a_fonts.Draw(m_canvas, cx - nw * 0.5f, topY + 450 * s, it.name, 34 * s, m_theme.text, Fonts::kBold);
            const std::string sub = std::string(KindName(it.kind)) + " · " + std::to_string(it.price) + " pts";
            const float kw = a_fonts.Width(sub, 22 * s, Fonts::kText);
            a_fonts.Draw(m_canvas, cx - kw * 0.5f, topY + 492 * s, sub, 22 * s, Hex(0xF0C060), Fonts::kText);
            float y = topY + 550 * s;
            for (const auto& ln : a_fonts.Wrap(it.desc, 23 * s, Fonts::kText, w - 76 * s, 6)) {
                const float lw = a_fonts.Width(ln, 23 * s, Fonts::kText);
                a_fonts.Draw(m_canvas, cx - lw * 0.5f, y, ln, 23 * s, m_theme.text, Fonts::kText);
                y += a_fonts.LineHeight(23 * s);
            }
            return;
        }

        // Photo, Selfie, Meme, or SkyTube Short: full-frame crisp image + clean caption footer
        const float imgTop = topY + 76 * s;
        const float footerH = act.text.empty() && act.showSub.empty() ? 24 * s : 168 * s;
        const Rect imgBox{ a_ox + 8 * s, imgTop, w - 16 * s, std::max(240 * s, h - imgTop - footerH) };
        if (act.picture && !act.picture->Empty()) {
            const auto r = Fit(*act.picture, imgBox);
            m_canvas.Draw(*act.picture, r, 1.0f, 10 * s);
            if (isShort) {
                // Subtle SkyTube progress bar & play badge
                const float pct = std::fmod(a_t, 12.0f) / 12.0f;
                m_canvas.Fill({ r.x, r.y + r.h - 8 * s, r.w, 6 * s }, Hex(0x000000, 150));
                m_canvas.Fill({ r.x, r.y + r.h - 8 * s, r.w * pct, 6 * s }, Hex(0xFF443A));
            }
        } else {
            m_canvas.Fill(imgBox, Hex(0x14202A), 14 * s);
            const std::string fallback = !act.text.empty() ? act.text : hdr;
            float y = imgBox.y + imgBox.h * 0.38f;
            for (const auto& ln : a_fonts.Wrap(fallback, 26 * s, Fonts::kBold, imgBox.w - 48 * s, 6)) {
                const float lw = a_fonts.Width(ln, 26 * s, Fonts::kBold);
                a_fonts.Draw(m_canvas, imgBox.x + (imgBox.w - lw) * 0.5f, y, ln, 26 * s, m_theme.text, Fonts::kBold);
                y += a_fonts.LineHeight(26 * s);
            }
        }

        if (!act.showSub.empty() || !act.text.empty()) {
            const float fy = h - footerH + 8 * s;
            m_canvas.Fill({ a_ox, fy - 10 * s, w, footerH }, Hex(0x0D1218, 235));
            float y = fy + 26 * s;
            if (!act.showSub.empty()) {
                a_fonts.Draw(m_canvas, a_ox + 22 * s, y, act.showSub, 21 * s, accentCol, Fonts::kBold);
                y += a_fonts.LineHeight(21 * s) + 2 * s;
            }
            if (!act.text.empty()) {
                for (const auto& ln : a_fonts.Wrap(act.text, 21 * s, Fonts::kText, w - 44 * s, 3)) {
                    a_fonts.Draw(m_canvas, a_ox + 22 * s, y, ln, 21 * s, Hex(0xECE6D8), Fonts::kText);
                    y += a_fonts.LineHeight(21 * s);
                }
            }
        }
    }

    void Device::DrawHome(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        const Layout l{ w, h, s };
        for (int band = 0; band < 16; ++band) {
            const float k = band / 15.0f;
            m_canvas.Fill({ a_ox, a_oy + kBar * s + k * (h - kBar * s), w, (h - kBar * s) / 15.0f + 2 }, Mix(Hex(0x123A44), Hex(0x070C10), k));
        }
        const float tw = a_fonts.Width(m_status.time, 96 * s, true);
        a_fonts.Draw(m_canvas, a_ox + (w - tw) / 2, a_oy + 270 * s, m_status.time, 96 * s, m_theme.text, true);
        if (!date.empty()) {
            const float dw = a_fonts.Width(date, 22 * s, false);
            a_fonts.Draw(m_canvas, a_ox + (w - dw) / 2, a_oy + 320 * s, date, 22 * s, m_theme.quiet, false);
        }
        const char* names[] = { "World", "SkyBook", "Flare", "SkyTube", "Camera", "Party" };
        const char* glyphs[] = { "\U0001F310", "B", "\u2728", "\u25BA", "\U0001F4F7", "\U0001F6E1" };
        const std::uint32_t colors[] = { 0x5AD8FF, 0x6A8CFF, 0xF0C060, 0xE0483C, 0xB0B8C0, 0x7BE07B };
        for (int i = 0; i < 6; ++i) {
            auto r = l.App(i);
            r.x += a_ox, r.y += a_oy;
            const bool down = PressedNth(a_p, a_t, "app", i + 1);
            m_canvas.Fill(r, down ? Mix(Hex(colors[i], 255), Hex(0xFFFFFF), 0.3f) : Mix(Hex(colors[i]), Hex(0x0A1117), 0.55f), 26 * s);
            m_canvas.Frame(r, Hex(colors[i], 160), 26 * s, 2 * s);
            const float gw = a_fonts.Width(glyphs[i], 50 * s, true);
            a_fonts.Draw(m_canvas, r.x + (r.w - gw) / 2, r.y + r.h * 0.5f + 18 * s, glyphs[i], 50 * s, Hex(colors[i]), true);
            const float nw = a_fonts.Width(names[i], 18 * s, false);
            a_fonts.Draw(m_canvas, r.x + (r.w - nw) / 2, r.y + r.h + 30 * s, names[i], 18 * s, m_theme.text, false);
            if (i == 0 && m_status.unread > 0) {
                const auto n = std::to_string(std::min(m_status.unread, 99));
                m_canvas.Disc(r.x + r.w - 6 * s, r.y + 6 * s, 18 * s, Hex(0xE0483C));
                const float bw = a_fonts.Width(n, 17 * s, true);
                a_fonts.Draw(m_canvas, r.x + r.w - 6 * s - bw / 2, r.y + 12 * s, n, 17 * s, Hex(0xFFFFFF), true);
            }
        }
    }

    void Device::DrawLock(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy)
    {
        const float s = m_s;
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        for (int band = 0; band < 16; ++band) {
            const float k = band / 15.0f;
            m_canvas.Fill({ a_ox, a_oy + kBar * s + k * (h - kBar * s), w, (h - kBar * s) / 15.0f + 2 }, Mix(Hex(0x0C2028), Hex(0x030507), k));
        }
        a_fonts.Draw(m_canvas, a_ox + w / 2 - 12 * s, a_oy + 150 * s, "\U0001F512", 26 * s, m_theme.quiet, false);
        const float tw = a_fonts.Width(m_status.time, 120 * s, true);
        a_fonts.Draw(m_canvas, a_ox + (w - tw) / 2, a_oy + 330 * s, m_status.time, 120 * s, m_theme.text, true);
        if (!date.empty()) {
            const float dw = a_fonts.Width(date, 24 * s, false);
            a_fonts.Draw(m_canvas, a_ox + (w - dw) / 2, a_oy + 380 * s, date, 24 * s, m_theme.quiet, false);
        }
        // what came in while it was away
        float y = a_oy + 450 * s;
        int shown = 0;
        for (const auto& n : a_p.Notices()) {
            if (n.at > a_t || shown >= 3) continue;
            const Rect r{ a_ox + 24 * s, y, w - 48 * s, 92 * s };
            m_canvas.Fill(r, Hex(0x1A2A35, 220), 20 * s);
            a_fonts.Draw(m_canvas, r.x + 20 * s, r.y + 36 * s, n.from, 20 * s, m_theme.text, true);
            auto line = a_fonts.Wrap(n.text, 19 * s, false, r.w - 40 * s, 1);
            if (!line.empty()) a_fonts.Draw(m_canvas, r.x + 20 * s, r.y + 70 * s, line[0], 19 * s, m_theme.quiet, false);
            y += 104 * s;
            ++shown;
        }
        const char* hint = "swipe up to open";
        const float hw = a_fonts.Width(hint, 19 * s, false);
        a_fonts.Draw(m_canvas, a_ox + (w - hw) / 2, a_oy + h - 70 * s, hint, 19 * s, Hex(0x8199A6, static_cast<std::uint8_t>(150 + 100 * std::sin(a_t * 3.0f))), false);
    }

    void Device::DrawPage(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy)
    {
        switch (a_p.Spans()[static_cast<std::size_t>(a_span)].page) {
        case Page::Lock: DrawLock(a_fonts, a_p, a_t, a_ox, a_oy); break;
        case Page::Home: DrawHome(a_fonts, a_p, a_t, a_ox, a_oy); break;
        case Page::Feed: DrawFeedPage(a_fonts, a_p, a_span, a_t, a_ox, a_oy); break;
        case Page::Compose: DrawTyping(a_fonts, a_p, a_span, a_t, 1.0f); break;
        case Page::Shop: DrawShop(a_fonts, a_p, a_span, a_t, a_ox, a_oy); break;
        case Page::Item: DrawItem(a_fonts, a_p, a_span, a_t, a_ox, a_oy); break;
        case Page::Profile: DrawProfile(a_fonts, a_p, a_span, a_t, a_ox, a_oy); break;
        case Page::Picture: DrawPicture(a_fonts, a_p, a_span, a_t, a_ox, a_oy); break;
        case Page::Camera: DrawCamera(a_fonts, a_p, a_t, a_ox, a_oy); break;
        case Page::Review: DrawReview(a_fonts, a_p, a_t, a_ox, a_oy); break;
        case Page::Editor: DrawEditor(a_fonts, a_p, a_t, a_ox, a_oy); break;
        case Page::Show: DrawShow(a_fonts, a_p, a_t, a_ox, a_oy); break;
        }
    }

    void Device::DrawOverlays(Fonts& a_fonts, const Program& a_p, float a_t)
    {
        const float s = m_s;
        const float w = static_cast<float>(W()), h = static_cast<float>(H());
        // the reaction bar, the emoji that pops, the boosts
        const Program::Event *bar = nullptr, *barEnd = nullptr, *pick = nullptr;
        for (const auto& e : a_p.Events()) {
            if (e.t > a_t) continue;
            if (e.mark == Program::Mark::Bar) bar = &e;
            if (e.mark == Program::Mark::BarEnd) barEnd = &e;
            if (e.mark == Program::Mark::Pick && a_p.Act().kind == Activity::Kind::React) pick = &e;
        }
        if (bar && (!barEnd || barEnd->t < bar->t || a_t < barEnd->t + 0.15f)) {
            const float in = Smooth((a_t - bar->t) / 0.16f);
            const float out = barEnd && barEnd->t >= bar->t ? 1.0f - Smooth((a_t - barEnd->t) / 0.15f) : 1.0f;
            const float k = in * out;
            const auto& r = bar->r;
            m_canvas.Fill({ r.x + 4 * s, r.y + 6 * s, r.w, r.h }, Hex(0x000000, static_cast<std::uint8_t>(90 * k)), r.h / 2);
            m_canvas.Fill(r, Alpha(Hex(0x1E2E3A), k), r.h / 2);
            const auto& emojis = BarEmojis();
            const float cell = r.w / static_cast<float>(emojis.size());
            for (std::size_t i = 0; i < emojis.size(); ++i) {
                const float px = std::min(34 * s, cell * 0.8f) * (0.6f + 0.4f * k);
                const float ew = a_fonts.Width(emojis[i], px, false);
                a_fonts.Draw(m_canvas, r.x + cell * (i + 0.5f) - ew / 2, r.y + r.h / 2 + px * 0.36f, emojis[i], px, Alpha(m_theme.text, k), false);
            }
        }
        if (pick && (!barEnd || barEnd->t < pick->t || a_t < barEnd->t + 0.2f)) {
            const float k = Smooth((a_t - pick->t) / 0.22f) * (barEnd && barEnd->t >= pick->t ? 1.0f - Smooth((a_t - barEnd->t) / 0.2f) : 1.0f);
            const Rect sheet{ 0, h - pick->r.h * k, w, pick->r.h };
            m_canvas.Fill(sheet, Hex(0x14202A), 28 * s);
            a_fonts.Draw(m_canvas, 30 * s, sheet.y + 56 * s, "Hype this post", 24 * s, m_theme.text, true);
            for (int i = 0; i < 6; ++i) {
                const float y = sheet.y + 90 * s + i * 60 * s;
                const bool chosen = pick->s == Boosts()[i];
                m_canvas.Fill({ 24 * s, y, w - 48 * s, 52 * s }, chosen ? Hex(0x2A2210) : Hex(0x1A2A35), 14 * s);
                a_fonts.Draw(m_canvas, 44 * s, y + 35 * s, std::string("\u2728 ") + Boosts()[i], 21 * s, chosen ? Hex(0xF0C060) : m_theme.text, true);
            }
        }
        for (const auto& e : a_p.Events()) {
            if (e.mark != Program::Mark::Pop || e.t > a_t || a_t > e.t + 0.9f) continue;
            const float u = (a_t - e.t) / 0.9f;
            const float px = (34 + 60 * Smooth(u * 2.0f)) * s;
            const float ew = a_fonts.Width(e.s, px, false);
            a_fonts.Draw(m_canvas, e.r.x + e.r.w / 2 - ew / 2, e.r.y + e.r.h / 2 - 60 * s * u + px * 0.36f, e.s, px, Alpha(Hex(0xFFFFFF), 1.0f - Smooth((u - 0.6f) / 0.4f)), false);
        }
        // the banner of a whisper or party line
        for (const auto& n : a_p.Notices()) {
            if (a_t < n.at || a_t > n.at + 3.4f) continue;
            const float u = a_t - n.at;
            const float k = Smooth(u / 0.3f) * (1.0f - Smooth((u - 3.0f) / 0.4f));
            const Rect r{ 16 * s, kBar * s - 110 * s + 120 * s * k, w - 32 * s, 104 * s };
            m_canvas.Fill({ r.x + 3 * s, r.y + 6 * s, r.w, r.h }, Hex(0x000000, 100), 22 * s);
            m_canvas.Fill(r, Hex(0x1E2E3A), 22 * s);
            if (n.avatar && !n.avatar->Empty()) m_canvas.Draw(*n.avatar, { r.x + 16 * s, r.y + 18 * s, 66 * s, 66 * s }, 1.0f, 33 * s);
            else m_canvas.Disc(r.x + 49 * s, r.y + 51 * s, 33 * s, m_theme.cardEdge);
            a_fonts.Draw(m_canvas, r.x + 98 * s, r.y + 38 * s, n.from, 21 * s, m_theme.text, true);
            a_fonts.Draw(m_canvas, r.x + r.w - 20 * s - a_fonts.Width(n.kind, 16 * s, false), r.y + 38 * s, n.kind, 16 * s, m_theme.quiet, false);
            const auto line = a_fonts.Wrap(n.text, 19 * s, false, r.w - 118 * s, 2);
            for (std::size_t i = 0; i < line.size(); ++i) a_fonts.Draw(m_canvas, r.x + 98 * s, r.y + 66 * s + i * 25 * s, line[i], 19 * s, m_theme.quiet, false);
        }
        // a toast
        for (const auto& e : a_p.Events()) {
            if (e.mark != Program::Mark::Toast || e.t > a_t || a_t > e.t + 2.0f) continue;
            const float u = a_t - e.t;
            const float k = Smooth(u / 0.2f) * (1.0f - Smooth((u - 1.7f) / 0.3f));
            const float tw = a_fonts.Width(e.s, 21 * s, true) + 44 * s;
            const Rect r{ (w - tw) / 2, h - 330 * s + 20 * s * (1.0f - k), tw, 54 * s };   // between the words and the buttons
            m_canvas.Fill(r, Alpha(Hex(0xE8F4FA), k), r.h / 2);
            a_fonts.Draw(m_canvas, r.x + 22 * s, r.y + 35 * s, e.s, 21 * s, Alpha(Hex(0x0A1117), k), true);
        }
        // the camera's flash
        for (const auto& e : a_p.Events()) {
            if ((e.mark != Program::Mark::Flash && e.mark != Program::Mark::Shutter) || e.t > a_t || a_t > e.t + 0.3f) continue;
            m_canvas.Fill({ 0, 0, w, h }, Hex(0xFFFFFF, static_cast<std::uint8_t>(230 * (1.0f - (a_t - e.t) / 0.3f))));
        }
    }

    const Image& Device::Render(Fonts& a_fonts, const Program& a_p, float a_t)
    {
        m_canvas.NoClip();
        m_canvas.Clear(m_theme.bg);
        const auto& spans = a_p.Spans();
        if (!spans.empty()) {
            const int i = a_p.SpanAt(a_t);
            const auto& sp = spans[static_cast<std::size_t>(i)];
            const float u = sp.enter > 0.0f && i > 0 ? Clamp01((a_t - sp.t0) / sp.enter) : 1.0f;
            const float w = static_cast<float>(W()), h = static_cast<float>(H());
            if (u < 1.0f) {   // the page before slides away as this one comes in
                const float e = Smooth(u);
                if (sp.dir == 3 || sp.dir == -3) {   // 2.7.1: the same page, the keyboard coming or going
                    DrawTyping(a_fonts, a_p, i, a_t, sp.dir > 0 ? e : 1.0f - e);
                } else if (sp.dir == 2) {
                    DrawPage(a_fonts, a_p, i - 1, a_t, 0.0f, 0.0f);
                    m_canvas.Fill({ 0, 0, w, h }, Hex(0x000000, static_cast<std::uint8_t>(120 * e)));
                    DrawPage(a_fonts, a_p, i, a_t, 0.0f, h * (1.0f - e));
                } else {
                    DrawPage(a_fonts, a_p, i - 1, a_t, -sp.dir * w * e * 0.35f, 0.0f);
                    m_canvas.Fill({ 0, 0, w, h }, Hex(0x000000, static_cast<std::uint8_t>(90 * e)));
                    DrawPage(a_fonts, a_p, i, a_t, sp.dir * w * (1.0f - e), 0.0f);
                }
            } else {
                DrawPage(a_fonts, a_p, i, a_t, 0.0f, 0.0f);
            }
        }
        DrawOverlays(a_fonts, a_p, a_t);
        DrawStatusBar(a_fonts);
        m_canvas.Fill({ W() / 2.0f - 60 * m_s, H() - 14 * m_s, 120 * m_s, 5 * m_s }, Hex(0x5A6E7A), 2.5f * m_s);   // the home bar
        return m_canvas.Img();
    }
}
