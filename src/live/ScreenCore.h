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
        Glyph MakeEmoji(const Face& a_face, int a_glyph, float a_px, Rgba a_fg);
        std::unique_ptr<Face> m_reg, m_bold, m_emoji, m_own;   // m_own: Oculory's own emojis (OwnEmoji.h), before the system's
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

    class Program;     // the apps (2.1.5), below
    struct Keyboard;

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
        // 2.1.5: the frame at a_t seconds into a program
        const Image& Render(Fonts& a_fonts, const Program& a_program, float a_t);
        Rect View() const { return m_view; }
        float Scale() const { return m_s; }
        const Theme& Colors() const { return m_theme; }
        std::string date;          // the lock screen's date ("Morndas, 17th of Last Seed")
        std::string owner;         // whose device it is (their own SkyBook page, the lock screen)

    private:
        void DrawStatusBar(Fonts& a_fonts);
        void DrawPage(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy);
        void DrawFeedPage(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy);
        void DrawCompose(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy);
        void DrawKeyboard(Fonts& a_fonts, const Keyboard& a_kb, int a_lit, float a_ox, float a_oy);
        void DrawShop(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy);
        void DrawItem(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy);
        void DrawProfile(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy);
        void DrawPicture(Fonts& a_fonts, const Program& a_p, int a_span, float a_t, float a_ox, float a_oy);
        void DrawCamera(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy);
        void DrawReview(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy);
        void DrawEditor(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy);
        void DrawHome(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy);
        void DrawLock(Fonts& a_fonts, const Program& a_p, float a_t, float a_ox, float a_oy);
        void DrawOverlays(Fonts& a_fonts, const Program& a_p, float a_t);

        Canvas m_canvas;
        StatusBar m_status;
        Theme m_theme;
        Rect m_view;
        float m_s = 1.0f;
    };

    // ---- the apps (2.1.5: phases 2 to 4) -----------------------------------------------------------------------------
    // What the NPC does on the device becomes a Program: one timeline of pages (the feed, the composer, SkyBook, the
    // Flare shop, the camera, the SkyTube editor, home and lock), the fingertip's taps, swipes and key presses, and what
    // each touch changes (a key lit and its letter in the field, a reaction bar, a count going up, a toast). The finger
    // and the picture read the same Program, as they read the Script in phase 1.
    enum class Page : std::uint8_t { Lock, Home, Feed, Compose, Shop, Item, Profile, Picture, Camera, Review, Editor };

    struct Person   // a SkyBook page
    {
        std::string name, role, badge, tier;
        std::uint32_t color = 0xD8E6EE;
        std::shared_ptr<const Image> avatar;
        std::vector<std::shared_ptr<const Image>> pictures;   // newest first
        std::vector<Post> posts;                              // their own, newest first
        int friends = 0, renown = 0;
    };

    struct ShopItem
    {
        std::string name, kind, desc;
        int price = 0;
        std::uint32_t color = 0x5AD8FF;
    };

    struct Activity
    {
        enum class Kind : std::uint8_t { Scroll, Write, React, Shop, Profile, Camera, Review, Edit };
        Kind kind = Kind::Scroll;
        float seconds = 30.0f;    // how long: Write until the post is out, React until it lands, Camera until the shutter
        float pace = 1.0f;        // 2.6.6: Write, Edit: how fast the finger may go from key to key (0.5 to 2)
        bool intro = false;       // the device just came out: the lock screen, home, then the app
        std::string where = "World", text;   // Write: the channel and the post; Edit: the short's title
        std::shared_ptr<const Image> picture;   // Write: attached; Review: the photo just taken
        std::uint32_t post = 0;   // React: the post
        std::string emoji;        // React: the reaction ("" for a boost)
        std::string boost;        // React: the boost's name ("" none)
        Post target;              // React: the post itself (put on top when the feed does not have it)
        std::vector<ShopItem> items;   // Shop: the catalogue
        int bought = -1;          // Shop: what they buy (an index into items), -1 nothing
        int points = 0;           // Shop: their points before
        Person person;            // Profile
        bool selfie = true;       // Camera, Review
        std::string filter;       // Edit: the short's filter
        std::vector<std::string> tags;   // Edit
    };

    struct Notice   // a whisper or party line coming in: a banner sliding down
    {
        float at = 0;
        std::string from, text, kind;
        std::shared_ptr<const Image> avatar;
    };

    class Program
    {
    public:
        enum class Mark : std::uint8_t { Press, Key, Bar, BarEnd, Pop, Bump, Toast, Flash, Sent, Pick, Owned, Upload, Uploaded, Shutter };
        struct Beat
        {
            enum class Kind : std::uint8_t { Hover, Tap, Swipe } kind = Kind::Hover;
            float t0 = 0, t1 = 0, hx = 0, hy = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0, touch0 = 0, touch1 = 0;
            int span = -1;                 // a swipe: the page it scrolls
            float scroll0 = 0, scrollLift = 0, scrollEnd = 0;
        };
        struct Span
        {
            float t0 = 0;
            Page page = Page::Feed;
            int arg = 0;                   // Item: the item; Picture: the picture
            Rect view;                     // where it scrolls
            float scroll0 = 0, max = 0;
            float enter = 0.28f;           // the slide in (0: a cut)
            int dir = 1;                   // 1 from the right, -1 from the left, 2 up from below
        };
        struct Event
        {
            float t = 0;
            Mark mark = Mark::Press;
            Rect r;
            std::string s;
            int n = 0;
        };

        // Builds the program for a_act over a_feed (laid out for a_dev), the fingertip starting to hover at (a_hx, a_hy)
        // when given, the feed scrolled to a_scroll0.
        static Program Build(Fonts& a_fonts, const class Device& a_dev, std::shared_ptr<Feed> a_feed, const Activity& a_act, std::uint32_t a_seed,
            float a_hx = -1, float a_hy = -1, float a_scroll0 = 0);

        Finger FingerAt(float a_t) const;
        float Length() const { return m_length; }
        float ScrollEnd() const;           // the feed's scroll at the end (the next program carries on from it)
        int SpanAt(float a_t) const;
        float ScrollAt(int a_span, float a_t) const;
        int CharsAt(float a_t) const;      // how much of the text being typed shows
        int KeyAt(float a_t) const;        // the key lit (-1 none)
        const std::vector<Span>& Spans() const { return m_spans; }
        const std::vector<Event>& Events() const { return m_events; }
        const Activity& Act() const { return m_act; }
        std::vector<Notice>& Notices() { return m_notices; }
        const std::vector<Notice>& Notices() const { return m_notices; }
        Feed* FeedOf(float a_t) const;     // the feed to draw at a_t (with the sent post or the new reaction from their time)
        std::uint32_t PressedAt(float a_t) const;

        std::shared_ptr<Feed> feed, feedSent, feedBumped;
        Post sent;                         // the post they wrote, on top once it is out
        std::string typing;                // the text being typed (the post, a title)

        // building (Build's helpers)
        float t = 0, hx = 0, hy = 0;
        std::uint32_t seed = 1;
        float Rnd();
        float Range(float a, float b) { return a + (b - a) * Rnd(); }
        int Show(Page a_page, int a_arg, const Rect& a_view, float a_content, float a_enter, int a_dir, float a_scroll0 = 0);
        void Hover(float a_secs, const Rect& a_area);
        void HoverTo(float a_x, float a_y, float a_secs);
        float Tap(float a_x, float a_y, float a_hold = 0.11f);
        void Swipe(int a_span, bool a_down, float a_travel);
        void ScrollTo(int a_span, float a_target);
        void Type(const std::string& a_text, const Rect& a_keys, float a_s, float a_seconds);
        void Add(Mark a_mark, float a_at, const Rect& a_r = {}, std::string a_s = {}, int a_n = 0);

    private:
        float SpanScroll(const Span& a_sp, int a_index, float a_t) const;
        std::vector<Beat> m_beats;
        std::vector<Span> m_spans;
        std::vector<Event> m_events;
        std::vector<std::pair<float, int>> m_typed, m_keys;
        std::vector<Notice> m_notices;
        Activity m_act;
        float m_length = 0, m_s = 1.0f;
        static constexpr float kTau = 0.33f;
        friend class Device;
    };

    // The keyboard of the composer and the editor's title: its keys for a 472-wide screen at scale s.
    struct Keyboard
    {
        struct Key
        {
            std::string label;
            Rect r;
            std::string chars;   // the characters it types (lower case for letters)
        };
        std::vector<Key> keys;
        Rect area;
        static Keyboard Make(const Rect& a_area, float a_s);
        int For(std::uint32_t a_cp) const;   // the key for a character (letters, space, punctuation; others: a letter key)
    };

    // Screen pixels <-> the slate's glass, in its model (tools/slate/make_slate.cpp: 7.28 x 15.88 units, centred)
    constexpr float kGlassW = 7.28f, kGlassH = 15.88f, kGlassZ = 0.47f;
    // the front camera's island in the top of the screen, in pixels of a 472 x 1024 screen
    constexpr float kIslandCx = 236.0f, kIslandCy = 40.0f, kIslandHalfW = 68.0f, kIslandHalfH = 20.0f;
}
