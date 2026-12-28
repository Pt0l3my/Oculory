#pragma once
// Live device screens (2.1.4, phase 1): what an NPC's slate shows, drawn by Oculory and in step with their finger.
// This part knows nothing of the game: a canvas, text and colour emoji from font files, the World chat feed laid out in
// cached cards, and the screen script, one timeline that says both where the fingertip is and what the screen shows.
// The game side (LiveScreens.cpp) feeds it posts, asks it for frames and for the fingertip, and puts the frames on the
// device. tests/live renders it to a video with no game at all.

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Live
{
    // ---- pixels ---------------------------------------------------------------------------------------------------------
    struct Image   // RGBA, straight alpha
    {
        int w = 0, h = 0;
        std::vector<std::uint8_t> px;
        bool Empty() const { return w <= 0 || h <= 0 || px.empty(); }
    };

    struct Rgba
    {
        std::uint8_t r = 0, g = 0, b = 0, a = 255;
    };
    Rgba Hex(std::uint32_t rgb, std::uint8_t a = 255);   // 0xRRGGBB

    struct Rect
    {
        float x = 0, y = 0, w = 0, h = 0;
        bool Contains(float a_x, float a_y) const { return a_x >= x && a_x < x + w && a_y >= y && a_y < y + h; }
    };

    class Canvas
    {
    public:
        Canvas() = default;
        Canvas(int a_w, int a_h) { Resize(a_w, a_h); }
        void Resize(int a_w, int a_h);
        int W() const { return m_img.w; }
        int H() const { return m_img.h; }
        Image& Img() { return m_img; }
        const Image& Img() const { return m_img; }

        // Everything below clips to the clip rectangle (the whole canvas by default).
        void Clip(const Rect& a_r);
        void NoClip();
        void Clear(Rgba a_c);
        void Fill(const Rect& a_r, Rgba a_c, float a_radius = 0.0f);   // rounded with a_radius, antialiased edges
        void Frame(const Rect& a_r, Rgba a_c, float a_radius, float a_width);
        void Disc(float a_cx, float a_cy, float a_r, Rgba a_c);
        void Ring(float a_cx, float a_cy, float a_r, float a_width, Rgba a_c);
        // a_src (or the part a_from of it) scaled into a_dst (bilinear), corners rounded with a_radius (0: square;
        // >= half the side: a circle)
        void Draw(const Image& a_src, const Rect& a_dst, float a_alpha = 1.0f, float a_radius = 0.0f, const Rect* a_from = nullptr);
        // another canvas's pixels at (x, y), 1:1, its rows clipped (the cached cards)
        void Paste(const Image& a_src, int a_x, int a_y);
        // an alpha mask (8 bits) in one colour at (x, y)
        void Mask(const std::uint8_t* a_alpha, int a_w, int a_h, int a_x, int a_y, Rgba a_c);
        void Blend(int a_x, int a_y, Rgba a_c, float a_cover);   // one pixel, a_cover 0..1

    private:
        Image m_img;
        int m_cx0 = 0, m_cy0 = 0, m_cx1 = 0, m_cy1 = 0;
    };

    // ---- text -----------------------------------------------------------------------------------------------------------
    // A text face, a bold one, and a colour emoji face (COLR/CPAL layers, as Segoe UI Emoji and Twemoji have them).
    class Fonts
    {
    public:
        Fonts();
        Fonts(const Fonts&) = delete;
        Fonts& operator=(const Fonts&) = delete;
        bool Load(const std::string& a_regular, const std::string& a_bold, const std::string& a_emoji);
        bool Ready() const;
        float Width(const std::string& a_utf8, float a_px, bool a_bold);
        float LineHeight(float a_px) const { return a_px * 1.28f; }
        // draws a line at (x, baseline y); returns the width drawn
        float Draw(Canvas& a_c, float a_x, float a_baseline, const std::string& a_utf8, float a_px, Rgba a_color, bool a_bold);
        // splits a_utf8 into lines no wider than a_width (words kept whole where they fit), at most a_maxLines (the last
        // one ending in an ellipsis when cut)
        std::vector<std::string> Wrap(const std::string& a_utf8, float a_px, bool a_bold, float a_width, int a_maxLines = 64);
        ~Fonts();

    private:
        struct Face;
        struct Glyph
        {
            int w = 0, h = 0, x0 = 0, y0 = 0;   // the bitmap and its offset from the pen at the baseline
            float advance = 0;
            std::vector<std::uint8_t> alpha;   // text glyphs: coverage
            Image color;                       // emoji: colour
        };
        const Glyph* Get(std::uint32_t a_cp, float a_px, bool a_bold);
        Glyph MakeEmoji(int a_glyph, float a_px, Rgba a_fg);
        std::unique_ptr<Face> m_reg, m_bold, m_emoji;
        std::map<std::uint64_t, Glyph> m_cache;
    };

    // ---- the World chat feed --------------------------------------------------------------------------------------------
    struct Post
    {
        std::uint32_t id = 0;
        std::string who, type, text, time;   // type: chat, trade, news, lfg...; time "23:07"
        std::uint32_t nameColor = 0xD8E6EE;  // the name's Flare colour (0xRRGGBB)
        std::shared_ptr<const Image> avatar, picture;
        int likes = 0, dislikes = 0;
        std::vector<std::pair<std::string, int>> reactions;   // emoji, count
        bool whisper = false;
    };

    struct Theme
    {
        Rgba bg = Hex(0x0A1117), card = Hex(0x111B23), cardEdge = Hex(0x1C3442), text = Hex(0xD8E6EE), quiet = Hex(0x8199A6),
             accent = Hex(0x5AD8FF), press = Hex(0x1E3A4C), bar = Hex(0x081016);
    };

    // The feed at a given width (the screen's), each post drawn once into its card and kept.
    class Feed
    {
    public:
        void Set(std::vector<Post> a_posts);   // newest first
        const std::vector<Post>& Posts() const { return m_posts; }
        // lays the cards out for a_width at scale a_s (1 at 472 px), drawing any that are new or changed
        void Layout(Fonts& a_fonts, int a_width, float a_s, const Theme& a_theme);
        float Height() const { return m_height; }
        // the cards from scroll offset a_scroll into a_view (a part of a_c); a_pressed: a post id drawn pressed
        void Draw(Canvas& a_c, const Rect& a_view, float a_scroll, std::uint32_t a_pressed) const;
        // the post under (x, y) of the view at a_scroll, 0 if none; its card's rectangle in view coordinates
        std::uint32_t At(float a_x, float a_y, float a_scroll, Rect* a_card = nullptr) const;
        // the card of a post, in feed coordinates
        bool CardOf(std::uint32_t a_id, Rect& a_out) const;

    private:
        struct Card
        {
            std::uint32_t id = 0;
            float top = 0;
            Image img, pressed;
            std::string key;   // what it was drawn from (redrawn when it changes)
        };
        Image DrawCard(Fonts& a_fonts, const Post& a_p, int a_width, float a_s, const Theme& a_theme, bool a_pressed);
        std::vector<Post> m_posts;
        std::vector<Card> m_cards;
        int m_width = 0;
        float m_s = 1.0f, m_height = 0, m_gap = 10;
    };

    // ---- the screen script ----------------------------------------------------------------------------------------------
    // One timeline for the finger and the screen: what the fingertip does (screen pixels, touching or how high above the
    // glass) and where the feed is scrolled, at any time since the script began. Pure: the same time gives the same answer.
    struct Finger
    {
        float x = 0, y = 0;   // screen pixels
        bool touching = false;
        float lift = 1.0f;     // 0 on the glass .. 1 hovering clear of it
    };

    struct ScreenState
    {
        float scroll = 0;
        std::uint32_t pressed = 0;   // the post the finger is pressing
    };

    class Script
    {
    public:
        // a scrolling session over a feed a_content high shown in a_view (screen pixels), a_seconds long (or a little
        // more: it ends with the finger hovering and the feed at rest), at scale a_s. A new script carries on from the
        // last: the fingertip starts hovering at (a_hx, a_hy) when given (>= 0), the feed scrolled to a_scroll0.
        void Scrolling(std::uint32_t a_seed, float a_seconds, const Rect& a_view, float a_content, float a_s, float a_hx = -1, float a_hy = -1,
            float a_scroll0 = 0);
        Finger FingerAt(float a_t) const;
        ScreenState StateAt(float a_t, const Feed* a_feed, const Rect& a_view) const;
        float Length() const { return m_length; }
        float ScrollEnd() const { return ScrollAt(m_length); }   // where the feed rests at the end

    private:
        enum class Kind { Read, Swipe, Tap };
        struct Step
        {
            Kind kind = Kind::Read;
            float t0 = 0, t1 = 0;          // start and end
            float hx = 0, hy = 0;          // where the fingertip was when it began (hovering)
            float x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // the fingertip's path (a swipe: down at 0, up at 1; a tap: at 1)
            float touch0 = 0, touch1 = 0;  // when it is on the glass (absolute times)
            float scroll0 = 0;             // a swipe: the feed's scroll when the finger touched
            float scrollLift = 0;          // a swipe: where it was when the finger lifted
            float scrollEnd = 0;           // a swipe: where the feed comes to rest after it
        };
        float ScrollAt(float a_t) const;
        std::vector<Step> m_steps;
        float m_length = 0, m_max = 0, m_s = 1.0f, m_scroll0 = 0;
        static constexpr float kTau = 0.33f;   // how fast a flung feed slows (seconds)
    };

    // ---- a device's screen ----------------------------------------------------------------------------------------------
    struct StatusBar
    {
        std::string time = "12:00";
        int unread = 0;
    };

    class Device
    {
    public:
        // a_width x a_height pixels (472 x 1024 near, 236 x 512 further off)
        void Size(int a_width, int a_height);
        int W() const { return m_canvas.W(); }
        int H() const { return m_canvas.H(); }
        StatusBar& Status() { return m_status; }
        // a_feed laid out for this screen (cards drawn as needed)
        void Lay(Fonts& a_fonts, Feed& a_feed) const;
        // a scrolling script for this screen over a_feed as it is now (see Script::Scrolling)
        Script MakeScrolling(Fonts& a_fonts, Feed& a_feed, std::uint32_t a_seed, float a_seconds, float a_hx = -1, float a_hy = -1, float a_scroll0 = 0) const;
        // the frame at a_t seconds into a_script, showing a_feed (null script: the feed at rest at its top)
        const Image& Render(Fonts& a_fonts, Feed& a_feed, const Script* a_script, float a_t);
        Rect View() const { return m_view; }
        float Scale() const { return m_s; }

    private:
        Canvas m_canvas;
        StatusBar m_status;
        Theme m_theme;
        Rect m_view;
        float m_s = 1.0f;
    };

    // Screen pixels <-> the slate's glass, in its model (tools/slate/make_slate.cpp: 7.28 x 15.88 units, centred)
    constexpr float kGlassW = 7.28f, kGlassH = 15.88f, kGlassZ = 0.47f;
    // the front camera's island in the top of the screen, in pixels of a 472 x 1024 screen
    constexpr float kIslandCx = 236.0f, kIslandCy = 40.0f, kIslandHalfW = 68.0f, kIslandHalfH = 20.0f;
}
