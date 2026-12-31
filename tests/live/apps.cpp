// Films the live screens' apps with no game (2.1.5): each Activity Oculory hands a screen (writing a post, reacting,
// hyping, the Flare shop, a SkyBook page, the camera, the look at a photo, the SkyTube editor, the lock and home
// screens), the fingertip the program drives over it, as raw RGBA frames (pipe them into ffmpeg) or as PNG stills.
// Sample data uses vanilla names only.
//
// Build (from the repository):
//   g++ -std=c++20 -O2 -Iinclude -Isrc tests/live/apps.cpp src/live/ScreenCore.cpp src/live/ScreenApps.cpp -o live_apps
// Run:
//   ./live_apps REGULAR BOLD EMOJI raw  > frames.rgba     (560 x 1120, 30 frames a second, every activity in turn)
//   ./live_apps REGULAR BOLD EMOJI stills OUTDIR           (a few PNGs of each)
//   ./live_apps REGULAR BOLD EMOJI check                   (the programs' timing; exits 1 on a fault)
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#include "live/ScreenCore.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace Live;

static std::shared_ptr<const Image> LoadPng(const std::string& a_path)
{
    int w, h, n;
    auto* d = stbi_load(a_path.c_str(), &w, &h, &n, 4);
    if (!d) return nullptr;
    auto img = std::make_shared<Image>();
    img->w = w, img->h = h;
    img->px.assign(d, d + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(d);
    return img;
}

// a stand-in photo: a sky, a hill and a sun (the camera's picture in the game)
static std::shared_ptr<const Image> Photo(int a_w, int a_h)
{
    auto img = std::make_shared<Image>();
    img->w = a_w, img->h = a_h;
    img->px.resize(static_cast<std::size_t>(a_w) * a_h * 4);
    for (int y = 0; y < a_h; ++y) {
        for (int x = 0; x < a_w; ++x) {
            auto* p = &img->px[(static_cast<std::size_t>(y) * a_w + x) * 4];
            const float k = y / static_cast<float>(a_h);
            const bool hill = y > a_h * (0.62f + 0.08f * std::sin(x * 0.02f));
            const float dx = x - a_w * 0.7f, dy = y - a_h * 0.3f;
            const bool sun = dx * dx + dy * dy < (a_w * 0.08f) * (a_w * 0.08f);
            p[0] = static_cast<std::uint8_t>(hill ? 40 + 30 * k : sun ? 255 : 90 + 120 * k);
            p[1] = static_cast<std::uint8_t>(hill ? 80 + 40 * k : sun ? 220 : 130 + 70 * k);
            p[2] = static_cast<std::uint8_t>(hill ? 50 : sun ? 140 : 200 - 40 * k);
            p[3] = 255;
        }
    }
    return img;
}

struct Clip
{
    std::string name;
    Program program;
};

int main(int argc, char** argv)
{
    if (argc < 5) {
        std::fprintf(stderr, "usage: live_apps REGULAR BOLD EMOJI raw|stills OUTDIR [READING]|check\n");
        return 2;
    }
    Fonts fonts;
    if (!fonts.Load(argv[1], argv[2], argv[3])) {
        std::fprintf(stderr, "fonts did not load\n");
        return 1;
    }
    const std::string mode = argv[4];
    const std::string av = "dist/Magelight/Oculory/avatars/";
    const auto mara = LoadPng(av + "divine_mara.png"), talos = LoadPng(av + "divine_talos.png"), azura = LoadPng(av + "divine_azura.png");
    const auto news = LoadPng(av + "emblem_news.png"), hound = LoadPng(av + "emblem_hound.png"), dragon = LoadPng(av + "emblem_dragon.png");
    const auto julianos = LoadPng(av + "divine_julianos.png"), zenithar = LoadPng(av + "divine_zenithar.png"), dibella = LoadPng(av + "divine_dibella.png");
    std::vector<Post> posts;
    auto add = [&](std::uint32_t id, std::string who, std::string type, std::string text, std::string time, std::uint32_t color,
                   std::shared_ptr<const Image> avatar, std::shared_ptr<const Image> pic = nullptr, int likes = 0, int dislikes = 0,
                   std::vector<std::pair<std::string, int>> reacts = {}) {
        Post p;
        p.id = id, p.who = std::move(who), p.type = std::move(type), p.text = std::move(text), p.time = std::move(time), p.nameColor = color;
        p.avatar = avatar, p.picture = pic, p.likes = likes, p.dislikes = dislikes, p.reactions = std::move(reacts);
        posts.push_back(std::move(p));
    };
    const auto answers = [&](std::string who, std::string text, std::uint32_t color, std::shared_ptr<const Image> avatar) {   // the last one added answers this
        auto& p = posts.back();
        p.reWho = std::move(who), p.reText = std::move(text), p.reColor = color, p.reAvatar = std::move(avatar);
    };
    add(41, "Ysolda", "chat", "anyone else hear the bards practising all night? i swear they only know three songs \U0001F602", "10:02", 0xF2A6C8, mara, nullptr, 4, 0, { { "\U0001F602", 3 } });
    add(40, "", "news", "A dragon was sighted over the Western Watchtower at dawn. The Jarl has doubled the guard on the walls.", "10:01", 0xF5D76E, news, dragon, 9, 1, { { "\U0001F62E", 5 }, { "\U0001F525", 2 } });
    add(39, "Belethor", "trade", "Everything's for sale, my friend! Everything! If I had a sister, I'd sell her in a second. :cog: DM me", "09:58", 0xF0A848, zenithar, nullptr, 1, 3, { { "\U0001F921", 4 } });
    add(38, "Adrianne Avenicci", "trade", "Fresh steel at Warmaiden's. Swords, axes, the lot. Come by before the Companions buy it all.", "09:55", 0xFF8A65, talos, nullptr, 6, 0);
    add(37, "Lydia", "chat", "I am sworn to carry your burdens. All of them. Every single cabbage. \U0001F612", "09:52", 0x9FD3FF, hound, nullptr, 12, 0, { { "\U0001F602", 7 } });
    answers("Farengar Secret-Fire", "Has anyone seen my notes on dragonstones? I left them on the table.", 0xB39DFF, julianos);
    add(36, "Farengar Secret-Fire", "chat", "Has anyone seen my notes on dragonstones? I left them on the table. They are not on the table.", "09:50", 0xB39DFF, julianos, nullptr, 2, 0);
    add(35, "Nazeem", "chat", "Do you get to the Cloud District very often? Oh, what am I saying, of course you don't.", "09:47", 0xFFD54F, azura, nullptr, 0, 14, { { "\U0001F621", 9 } });
    add(34, "Aela the Huntress", "lfg", "Looking for two to hunt something bigger than a wolf tonight. Bring a bow and keep up.", "09:45", 0x7BE07B, hound, nullptr, 5, 0);
    add(33, "Brenuin", "chat", "the Bannered Mare threw me out again. i only asked for one more mead. or six", "09:41", 0xC0C0C0, talos, nullptr, 3, 1);
    add(32, "", "news", "The Companions report a pack of wolves on the road to Riverwood. Travellers are asked to go in groups.", "09:38", 0xF5D76E, news, nullptr, 4, 0);

    Device dev;
    dev.Size(472, 1024);
    dev.Status().time = "10:02";
    dev.Status().unread = 3;
    dev.date = "Morndas, 17th of Last Seed";
    dev.owner = "Ysolda";
    const auto dozen = posts;   // what a dozen posts look like...
    for (std::uint32_t i = 0; i < 26; ++i) {   // ...and a morning's worth, as the screens in the game show them
        auto p = dozen[1 + i % (dozen.size() - 1)];
        p.id = 31 - i, p.picture = nullptr, p.time = "09:" + std::to_string(37 - i);
        posts.push_back(std::move(p));
    }
    if (argc > 6) fonts.Reading(argv[6]);
    auto feed = std::make_shared<Feed>();
    feed->AsChat();
    feed->Set(posts);

    std::vector<Clip> clips;
    std::uint32_t seed = 20261229u;
    auto build = [&](const std::string& a_name, const Activity& a_act) {
        clips.push_back({ a_name, Program::Build(fonts, dev, feed, a_act, ++seed) });
    };
    {
        Activity a;
        a.kind = Activity::Kind::Write;
        a.where = "World";
        a.text = "Anyone selling fire salts in Whiterun? Farengar wants a crate and I'm not walking to Dawnstar again \U0001F629";
        a.seconds = 11.0f;
        a.intro = true;
        build("writes a post (from the lock screen)", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Write;
        a.where = "Party";
        a.text = "wait up, my boots are full of snow";
        a.seconds = 5.0f;
        build("writes in party chat", a);
    }
    for (const float pace : { 0.5f, 2.0f }) {   // 2.6.6: the typing speed: the same post in twice the time, and in half of it
        Activity a;
        a.kind = Activity::Kind::Write;
        a.where = "World";
        a.text = "Anyone selling fire salts in Whiterun? Farengar wants a crate";
        a.pace = pace;
        a.seconds = 11.0f / pace;
        build(pace < 1 ? "writes a post slowly" : "writes a post fast", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::React;
        a.post = 37;
        a.emoji = "\U0001F602";
        a.seconds = 7.0f;
        build("reacts to a post", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::React;
        a.post = 40;
        a.boost = "Ember";
        a.seconds = 6.0f;
        build("hypes a post", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Shop;
        a.seconds = 15.0f;
        a.points = 1400;
        a.bought = 3;
        a.intro = true;
        a.items = { { "Emberglow", "name", "Your name smoulders like a hearth at dusk.", 600, 0xFF8A3C }, { "Frostbite", "name", "A breath of the Sea of Ghosts on every letter.", 600, 0x8AD8FF },
            { "Verdant", "name", "Green as the Reach after rain.", 500, 0x7BE07B }, { "Gilded Frame", "frame", "A thin gold ring around your face in the channel.", 450, 0xF0C060 },
            { "Iron Frame", "frame", "Plain, honest, hammered.", 200, 0xB0B8C0 }, { "Dwemer Cog", "adorn", "A small brass cog turning beside your name.", 800, 0xD8A050 },
            { "Sweetroll Lover", "badge", "For the ones who know.", 250, 0xF2A6C8 }, { "Old Portrait", "filter", "Your pictures in sepia and grain.", 400, 0xC0A080 },
            { "Thumbs Up", "emoji", "A reaction of your own.", 300, 0xF5D76E }, { "Imperial Legion Frame", "frame", "The red and gold of the Legion.", 900, 0xE0483C } };
        build("the Flare shop, buying (from the lock screen)", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Profile;
        a.seconds = 14.0f;
        auto& p = a.person;
        p.name = "Aela the Huntress";
        p.role = "of the Companions' Circle, huntress of Jorrvaskr";
        p.badge = "Companions";
        p.tier = "Resonant";
        p.color = 0x7BE07B;
        p.avatar = hound;
        p.friends = 6;
        p.pictures = { Photo(400, 500), dragon, Photo(500, 400), mara, talos, Photo(300, 300), azura };
        for (const auto& q : posts) {
            if (q.who == "Aela the Huntress") p.posts.push_back(q);
        }
        build("looks through a SkyBook page", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Camera;
        a.selfie = true;
        a.seconds = 3.0f;
        build("lines up a selfie", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Review;
        a.selfie = true;
        a.picture = Photo(640, 800);
        a.seconds = 9.0f;
        build("looks at the selfie", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Edit;
        a.text = "Dragon over the Western Watchtower!!";
        a.filter = "dusk";
        a.tags = { "dragon", "whiterun", "dawn" };
        a.seconds = 10.0f;
        build("edits a SkyTube short", a);
    }
    {
        Activity a;
        a.kind = Activity::Kind::Scroll;
        a.seconds = 8.0f;
        build("scrolls World chat, a whisper comes in", a);
        clips.back().program.Notices().push_back({ 2.5f, "Lydia", "Where did you put the cabbages? All of them are gone.", "whisper", hound });
    }

    if (mode == "check") {
        int bad = 0;
        {   // 2.7.1: an emoji of the player's own stands in a line as a picture, no wider than half as much again; a sign without one is nothing
            Image red;
            red.w = 128, red.h = 32, red.px.assign(128 * 32 * 4, 255);
            for (std::size_t i = 0; i < red.px.size(); i += 4) red.px[i + 1] = red.px[i + 2] = 0;
            fonts.Picture(0xF0000, red);
            Canvas c(200, 60);
            const float w = fonts.Draw(c, 10, 40, "\xF3\xB0\x80\x80", 30, Hex(0xFFFFFF), false);
            int seen = 0;
            for (std::size_t i = 0; i < c.Img().px.size(); i += 4) if (c.Img().px[i + 3] > 200 && c.Img().px[i] > 200 && c.Img().px[i + 1] < 40) ++seen;
            if (w < 40 || w > 60 || seen < 300 || fonts.Width("\xF3\xB0\x80\x85", 30, false) != 0) std::printf("FAIL an emoji of the player's own (%.1f wide, %d)\n", w, seen), ++bad;
        }
        {   // 2.7.1: World is read as the chatbox is: from the newest up and down again, never pushed where it cannot go
            Activity a;
            a.kind = Activity::Kind::Scroll;
            a.seconds = 30.0f;
            const Rect view = dev.View();
            int swipes = 0, back = 0;
            for (int round = 0; round < 60; ++round) {
                auto f = std::make_shared<Feed>();
                f->AsChat();
                f->From(*feed);
                f->Set(posts);
                const auto p = Program::Build(fonts, dev, f, a, ++seed);
                bool down = false;
                float from = 0, y0 = 0;
                const float most = f->Height() - view.h;
                for (float t = 0; t <= p.Length(); t += 1.0f / 60) {
                    const auto g = p.FingerAt(t);
                    const float at = p.ChatScroll(0, t);
                    if (at < -1.0f || at > most + 1.0f) std::printf("FAIL reading: past the end at %.1f (%.0f of %.0f)\n", t, at, most), ++bad, t = 1e6f;
                    if (g.touching && !down) from = at, y0 = g.y;
                    if (!g.touching && down && std::fabs(g.y - y0) > 20) {
                        const float went = p.ChatScroll(0, t + 0.35f) - from;
                        ++swipes, back += went < 0;
                        if (std::fabs(went) < 25) std::printf("FAIL reading: a swipe that moves nothing at %.1f (%.1f)\n", t, went), ++bad;
                        if ((g.y - y0 > 0) != (went > 0)) std::printf("FAIL reading: the posts go against the finger at %.1f\n", t), ++bad;
                    }
                    down = g.touching;
                }
            }
            if (swipes < 200 || back < swipes / 5) std::printf("FAIL reading: %d swipes, %d back to the newest\n", swipes, back), ++bad;
            // 2.8.0: every other page as well: a swipe always moves it, whatever its length; nobody may look up while the
            // finger works; and talked to, the finger rests
            int moved = 0, quiet = 0;
            for (int round = 0; round < 400; ++round) {
                Activity b;
                b.seconds = 24.0f;
                const int k = round % 5;
                b.kind = k == 0 ? Activity::Kind::Shop : k == 1 ? Activity::Kind::Profile : k == 2 ? Activity::Kind::Write : k == 3 ? Activity::Kind::React : Activity::Kind::Rest;
                b.items.resize(static_cast<std::size_t>(round / 5 % 14), { "Sweetroll Lover", "badge", "For the ones who know.", 250, 0xF2A6C8 });
                b.person.name = "Lydia";
                b.person.pictures.resize(static_cast<std::size_t>(round / 5 % 13), hound);
                if (round % 2) b.person.posts = { posts[0], posts[1] };
                b.text = "who took the sweetrolls", b.post = posts[3].id, b.emoji = "\U0001F44D", b.target = posts[3];
                auto f = std::make_shared<Feed>();
                f->AsChat();
                f->Set({ posts.begin(), posts.begin() + (round % 3 ? static_cast<std::ptrdiff_t>(posts.size()) : 4) });
                const auto p = Program::Build(fonts, dev, f, b, ++seed);
                bool down = false;
                float from = 0, y0 = 0;
                int span = 0;
                for (float t = 0; t <= p.Length(); t += 1.0f / 60) {
                    const auto g = p.FingerAt(t);
                    if (k == 4 && g.touching) { std::printf("FAIL resting: a touch at %.1f\n", t), ++bad; break; }
                    if (p.Quiet(t, 1.4f)) {
                        ++quiet;
                        for (float u = t; u < t + 1.4f; u += 1.0f / 30) if (p.FingerAt(u).touching) { std::printf("FAIL quiet at %.1f, a touch at %.1f\n", t, u), ++bad, t = 1e6f; break; }
                    }
                    if (g.touching && !down) span = p.SpanAt(t), from = p.ScrollAt(span, t), y0 = g.y;
                    if (!g.touching && down && std::fabs(g.y - y0) > 20 && p.SpanAt(t) == span) {
                        const float went = p.ScrollAt(span, t + 0.35f) - from;
                        ++moved;
                        if (std::fabs(went) < 20) std::printf("FAIL page %d: a swipe that moves nothing at %.1f (%.1f)\n", static_cast<int>(p.Spans()[static_cast<std::size_t>(span)].page), t, went), ++bad;
                    }
                    down = g.touching;
                }
            }
            if (moved < 300 || quiet < 20000) std::printf("FAIL the other pages: %d swipes, quiet %d times\n", moved, quiet), ++bad;
            for (int round = 0; round < 30; ++round) {   // two posts: nowhere to go, so nothing is swiped
                auto f = std::make_shared<Feed>();
                f->AsChat();
                f->Set({ posts[0], posts[2] });
                const auto p = Program::Build(fonts, dev, f, a, ++seed);
                float y0 = 0;
                bool down = false;
                for (float t = 0; t <= p.Length(); t += 1.0f / 60) {
                    const auto g = p.FingerAt(t);
                    if (g.touching && !down) y0 = g.y;
                    if (g.touching && std::fabs(g.y - y0) > 20) {
                        std::printf("FAIL reading: a swipe over two posts at %.1f\n", t), ++bad;
                        break;
                    }
                    down = g.touching;
                }
            }
            // the newest post stands right over the line one types in, the one before over it
            Rect first, second;
            feed->CardOf(41, first), feed->CardOf(40, second);
            const float y1 = feed->YAt(first.y, 0, view.h), y2 = feed->YAt(second.y, 0, view.h);
            if (std::fabs(y1 + first.h - view.h) > 12 || y2 + second.h > y1) std::printf("FAIL the newest at the bottom (%.0f + %.0f of %.0f)\n", y1, first.h, view.h), ++bad;
        }
        for (const auto& c : clips) {
            const auto& p = c.program;
            const float len = p.Length();
            int touches = 0;
            for (float t = 0; t < len; t += 1.0f / 30) {
                const auto f = p.FingerAt(t);
                if (f.touching) ++touches;
                if (f.x < -1 || f.x > 473 || f.y < -1 || f.y > 1025) {
                    std::printf("FAIL %s: the fingertip leaves the screen at %.2f (%.0f, %.0f)\n", c.name.c_str(), t, f.x, f.y);
                    ++bad;
                    break;
                }
            }
            std::printf("%-48s %5.1f s, %2zu pages, %3zu events, %4d touching frames\n", c.name.c_str(), len, p.Spans().size(), p.Events().size(), touches);
        }
        // the post goes out at the time asked (the send's touch), within a quarter of a second
        for (const auto& c : clips) {
            if (c.program.Act().kind != Activity::Kind::Write) continue;
            for (const auto& e : c.program.Events()) {
                if (e.mark == Program::Mark::Press && e.s == "send" && std::fabs(e.t - c.program.Act().seconds) > 0.4f) {
                    std::printf("FAIL %s: sent at %.2f, asked for %.2f\n", c.name.c_str(), e.t, c.program.Act().seconds);
                    ++bad;
                }
            }
            int landings = 0;   // 2.6.6: a finger lands about 3.7 times a second at 100%, half as often at 50, twice at 200
            bool down = false;
            for (float t = 0; t < c.program.Act().seconds; t += 1.0f / 120) {
                const bool touch = c.program.FingerAt(t).touching;
                landings += touch && !down, down = touch;
            }
            const float a_second = static_cast<float>(landings) / c.program.Act().seconds;
            std::printf("%-48s %4.1f landings a second\n", c.name.c_str(), a_second);
            if (a_second > 4.0f * c.program.Act().pace) std::printf("FAIL %s: the finger is faster than the setting\n", c.name.c_str()), ++bad;
            if (c.program.CharsAt(c.program.Act().seconds) <= 0) {
                std::printf("FAIL %s: nothing typed by the send\n", c.name.c_str());
                ++bad;
            }
        }
        // the reaction lands when it is due
        for (const auto& c : clips) {
            if (c.program.Act().kind != Activity::Kind::React) continue;
            for (const auto& e : c.program.Events()) {
                if (e.mark == Program::Mark::Pop && e.s != "\u2728" && std::fabs(e.t - c.program.Act().seconds) > 0.5f) {
                    std::printf("FAIL %s: the reaction at %.2f, due %.2f\n", c.name.c_str(), e.t, c.program.Act().seconds);
                    ++bad;
                }
            }
        }
        std::printf(bad ? "%d fault(s)\n" : "all right\n", bad);
        return bad ? 1 : 0;
    }

    const int W = 560, H = 1120, ox = (W - 472) / 2, oy = (H - 1024) / 2;
    Canvas frame(W, H);
    auto compose = [&](const Program& a_p, float a_t) {
        const auto& screen = dev.Render(fonts, a_p, a_t);
        frame.NoClip();
        frame.Clear(Hex(0x16181C));
        frame.Fill({ ox - 22.0f, oy - 22.0f, 472 + 44.0f, 1024 + 44.0f }, Hex(0x6B4A26), 84);   // the slate's bronze border
        frame.Frame({ ox - 22.0f, oy - 22.0f, 472 + 44.0f, 1024 + 44.0f }, Hex(0xC08A4A), 84, 3);
        frame.Draw(screen, { static_cast<float>(ox), static_cast<float>(oy), 472, 1024 }, 1.0f, 60);
        frame.Fill({ ox + kIslandCx - kIslandHalfW, oy + kIslandCy - kIslandHalfH, kIslandHalfW * 2, kIslandHalfH * 2 }, Hex(0x050608), kIslandHalfH);
        const auto f = a_p.FingerAt(a_t);
        const float fx = ox + f.x, fy = oy + f.y;
        if (f.touching) {
            frame.Disc(fx, fy, 26, Hex(0xE8C9B0, 150));
            frame.Ring(fx, fy, 26, 2.5f, Hex(0xFFFFFF, 200));
        } else {
            frame.Disc(fx + 10 * f.lift, fy + 16 * f.lift, 24 + 6 * f.lift, Hex(0x000000, static_cast<std::uint8_t>(70 * (1 - 0.5f * f.lift))));
            frame.Disc(fx, fy, 22 + 4 * f.lift, Hex(0xE8C9B0, static_cast<std::uint8_t>(120 - 50 * f.lift)));
        }
        return &frame.Img();
    };
    if (mode == "raw") {
        for (const auto& c : clips) {
            for (int i = 0; i < static_cast<int>(c.program.Length() * 30); ++i) {
                const auto* img = compose(c.program, i / 30.0f);
                std::fwrite(img->px.data(), 1, img->px.size(), stdout);
            }
        }
        return 0;
    }
    if (mode == "stills" && argc >= 6) {
        const std::string out = argv[5];
        int n = 0;
        for (const auto& c : clips) {
            const float len = c.program.Length();
            for (float f : { 0.12f, 0.3f, 0.5f, 0.68f, 0.86f }) {
                const auto* img = compose(c.program, len * f);
                const auto path = out + "/" + std::to_string(n) + "_" + std::to_string(static_cast<int>(f * 100)) + ".png";
                stbi_write_png(path.c_str(), img->w, img->h, 4, img->px.data(), img->w * 4);
            }
            std::printf("%d %s\n", n, c.name.c_str());
            ++n;
        }
        return 0;
    }
    return 2;
}
