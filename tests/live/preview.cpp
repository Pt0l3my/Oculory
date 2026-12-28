// Films a live device screen with no game (2.1.4): the World chat feed on the slate's screen, the fingertip the
// screen script drives over it, raw RGBA frames to stdout (pipe them into ffmpeg). Sample posts use vanilla names.
//
// Build (from the repository):
//   g++ -std=c++20 -O2 -Iinclude -Isrc tests/live/preview.cpp src/live/ScreenCore.cpp -o live_preview
// Run:
//   ./live_preview FONT_REGULAR FONT_BOLD FONT_EMOJI SECONDS > frames.rgba   (560 x 1120, 30 frames a second)
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#include "live/ScreenCore.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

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

int main(int argc, char** argv)
{
    if (argc < 5) {
        std::fprintf(stderr, "usage: live_preview REGULAR BOLD EMOJI SECONDS [TIME_OFFSET]\n");
        return 2;
    }
    Fonts fonts;
    if (!fonts.Load(argv[1], argv[2], argv[3])) {
        std::fprintf(stderr, "fonts did not load\n");
        return 1;
    }
    const float seconds = std::stof(argv[4]);
    const std::string av = "dist/Magelight/Oculory/avatars/";
    const auto mara = LoadPng(av + "divine_mara.png"), talos = LoadPng(av + "divine_talos.png"), azura = LoadPng(av + "divine_azura.png");
    const auto news = LoadPng(av + "emblem_news.png"), hound = LoadPng(av + "emblem_hound.png"), dragon = LoadPng(av + "emblem_dragon.png");
    const auto julianos = LoadPng(av + "divine_julianos.png"), zenithar = LoadPng(av + "divine_zenithar.png");
    std::vector<Post> posts;
    auto add = [&](std::uint32_t id, std::string who, std::string type, std::string text, std::string time, std::uint32_t color,
                   std::shared_ptr<const Image> avatar, std::shared_ptr<const Image> pic = nullptr, int likes = 0, int dislikes = 0,
                   std::vector<std::pair<std::string, int>> reacts = {}) {
        Post p;
        p.id = id, p.who = std::move(who), p.type = std::move(type), p.text = std::move(text), p.time = std::move(time), p.nameColor = color;
        p.avatar = avatar, p.picture = pic, p.likes = likes, p.dislikes = dislikes, p.reactions = std::move(reacts);
        posts.push_back(std::move(p));
    };
    add(41, "Ysolda", "chat", "anyone else hear the bards practising all night? i swear they only know three songs \U0001F602", "10:02", 0xF2A6C8, mara, nullptr, 4, 0, { { "\U0001F602", 3 } });
    add(40, "", "news", "A dragon was sighted over the Western Watchtower at dawn. The Jarl has doubled the guard on the walls.", "10:01", 0xF5D76E, news, dragon, 9, 1, { { "\U0001F631", 5 }, { "\U0001F525", 2 } });
    add(39, "Belethor", "trade", "Everything's for sale, my friend! Everything! If I had a sister, I'd sell her in a second. :cog: DM me", "09:58", 0xF0A848, zenithar, nullptr, 1, 3, { { "\U0001F644", 4 } });
    add(38, "Adrianne Avenicci", "trade", "Fresh steel at Warmaiden's. Swords, axes, the lot. Come by before the Companions buy it all.", "09:55", 0xFF8A65, talos, nullptr, 6, 0);
    add(37, "Lydia", "chat", "I am sworn to carry your burdens. All of them. Every single cabbage. \U0001F612", "09:52", 0x9FD3FF, hound, nullptr, 12, 0, { { "\U0001F480", 7 } });
    add(36, "Farengar Secret-Fire", "chat", "Has anyone seen my notes on dragonstones? I left them on the table. They are not on the table.", "09:50", 0xB39DFF, julianos, nullptr, 2, 0);
    add(35, "Nazeem", "chat", "Do you get to the Cloud District very often? Oh, what am I saying, of course you don't.", "09:47", 0xFFD54F, azura, nullptr, 0, 14, { { "\U0001F621", 9 }, { "\U0001F923", 6 } });
    add(34, "Aela the Huntress", "lfg", "Looking for two to hunt something bigger than a wolf tonight. Bring a bow and keep up.", "09:45", 0x7BE07B, hound, nullptr, 5, 0);
    add(33, "Brenuin", "chat", "the Bannered Mare threw me out again. i only asked for one more mead. or six", "09:41", 0xC0C0C0, talos, nullptr, 3, 1, { { "\U0001F37A", 4 } });
    add(32, "", "news", "The Companions report a pack of wolves on the road to Riverwood. Travellers are asked to go in groups.", "09:38", 0xF5D76E, news, nullptr, 4, 0);

    Device dev;
    dev.Size(472, 1024);
    Live::Feed feed;
    feed.Set(posts);
    dev.Status().time = "10:02";
    dev.Status().unread = 3;
    const auto script = dev.MakeScrolling(fonts, feed, 20261228u, seconds);

    const int W = 560, H = 1120, ox = (W - 472) / 2, oy = (H - 1024) / 2;
    Canvas frame(W, H);
    const int fps = 30;
    for (int i = 0; i < static_cast<int>(seconds * fps); ++i) {
        const float t = i / static_cast<float>(fps);
        const auto& screen = dev.Render(fonts, feed, &script, t);
        frame.NoClip();
        frame.Clear(Hex(0x16181C));
        frame.Fill({ ox - 22.0f, oy - 22.0f, 472 + 44.0f, 1024 + 44.0f }, Hex(0x6B4A26), 84);   // the slate's bronze border
        frame.Frame({ ox - 22.0f, oy - 22.0f, 472 + 44.0f, 1024 + 44.0f }, Hex(0xC08A4A), 84, 3);
        frame.Draw(screen, { static_cast<float>(ox), static_cast<float>(oy), 472, 1024 }, 1.0f, 60);   // the glass's round corners
        frame.Fill({ ox + kIslandCx - kIslandHalfW, oy + kIslandCy - kIslandHalfH, kIslandHalfW * 2, kIslandHalfH * 2 }, Hex(0x050608), kIslandHalfH);
        frame.Disc(ox + kIslandCx - 27, oy + kIslandCy, 9, Hex(0x1A2030));
        frame.Disc(ox + kIslandCx + 29, oy + kIslandCy, 5, Hex(0x8A8070));
        // the fingertip: its shadow while it hovers, a pressed pad while it touches
        const auto f = script.FingerAt(t);
        const float fx = ox + f.x, fy = oy + f.y;
        if (f.touching) {
            frame.Disc(fx, fy, 26, Hex(0xE8C9B0, 150));
            frame.Ring(fx, fy, 26, 2.5f, Hex(0xFFFFFF, 200));
        } else {
            frame.Disc(fx + 10 * f.lift, fy + 16 * f.lift, 24 + 6 * f.lift, Hex(0x000000, static_cast<std::uint8_t>(70 * (1 - 0.5f * f.lift))));
            frame.Disc(fx, fy, 22 + 4 * f.lift, Hex(0xE8C9B0, static_cast<std::uint8_t>(120 - 50 * f.lift)));
        }
        std::fwrite(frame.Img().px.data(), 1, frame.Img().px.size(), stdout);
    }
    return 0;
}
