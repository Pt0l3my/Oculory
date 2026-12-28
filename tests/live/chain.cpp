// Checks that one screen script carries on from the last (2.1.4), as LiveScreens.cpp chains them: the fingertip and the
// feed where the last one left them, and with new posts on top the posts in view stay where they were.
//
// Build (from the repository):
//   g++ -std=c++20 -O2 -Iinclude -Isrc tests/live/chain.cpp src/live/ScreenCore.cpp -o live_chain
// Run:
//   ./live_chain FONT_REGULAR FONT_BOLD FONT_EMOJI
#include "live/ScreenCore.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace Live;

static Post Make(std::uint32_t a_id, const std::string& a_text)
{
    Post p;
    p.id = a_id, p.who = "Ysolda", p.type = "chat", p.text = a_text, p.time = "now";
    return p;
}

int main(int argc, char** argv)
{
    if (argc < 4) {
        std::fprintf(stderr, "usage: live_chain REGULAR BOLD EMOJI\n");
        return 2;
    }
    Fonts fonts;
    if (!fonts.Load(argv[1], argv[2], argv[3])) return 1;
    Device dev;
    dev.Size(472, 1024);
    const Rect view = dev.View();
    int failures = 0;
    std::vector<Post> older;
    for (std::uint32_t i = 0; i < 14; ++i) older.push_back(Make(100 - i, "post number " + std::to_string(i) + ", long enough to wrap onto a second line of the card"));
    std::uint32_t seed = 12345;
    for (int round = 0; round < 40; ++round) {
        Feed a;
        a.Set(older);
        const auto first = dev.MakeScrolling(fonts, a, seed++, 30.0f);
        // the next feed: two new posts on top
        auto newer = older;
        newer.insert(newer.begin(), Make(200 + round * 2, "a new post on top"));
        newer.insert(newer.begin(), Make(201 + round * 2, "another new post on top, with a few more words in it"));
        Feed b;
        b.Set(newer);
        dev.Lay(fonts, b);
        const auto f = first.FingerAt(first.Length());
        float scroll0 = first.ScrollEnd();
        Rect was, now;
        const auto id = a.Posts().front().id;
        if (a.CardOf(id, was) && b.CardOf(id, now)) scroll0 += now.y - was.y;
        const auto second = dev.MakeScrolling(fonts, b, seed++, 30.0f, f.x, f.y, scroll0);
        // the fingertip carries on
        const auto g = second.FingerAt(0.0f);
        if (std::fabs(g.x - f.x) > 0.5f || std::fabs(g.y - f.y) > 0.5f || f.lift < 0.99f || g.lift < 0.99f) {
            std::printf("round %d: the fingertip jumped (%.1f, %.1f lift %.2f) -> (%.1f, %.1f lift %.2f)\n", round, f.x, f.y, f.lift, g.x, g.y, g.lift);
            ++failures;
        }
        // the posts in view stay put: a card that was on screen is at the same place on screen
        const float endA = first.StateAt(first.Length(), &a, view).scroll, startB = second.StateAt(0.0f, &b, view).scroll;
        Rect ca, cb;
        const auto anchor = a.At(view.w / 2, view.h / 2, endA, &ca);
        if (anchor && b.CardOf(anchor, cb) && a.CardOf(anchor, was)) {
            const float yA = was.y - endA, yB = cb.y - startB;
            // a feed scrolled past its end is held at the end (a few pixels of give)
            if (std::fabs(yA - yB) > 3.0f) {
                std::printf("round %d: post %u moved on screen by %.1f px (scroll %.1f -> %.1f)\n", round, anchor, yB - yA, endA, startB);
                ++failures;
            }
        }
        // the first script ends at rest: no glide cut short
        const float before = first.StateAt(first.Length() - 0.2f, &a, view).scroll;
        if (std::fabs(before - endA) > 3.0f) {
            std::printf("round %d: the feed was still moving at the end (%.1f px in the last 0.2 s)\n", round, endA - before);
            ++failures;
        }
        older = newer;
        if (older.size() > 24) older.resize(24);
    }
    std::printf(failures ? "%d failures\n" : "chained scripts carry on cleanly (40 rounds)\n", failures);
    return failures ? 1 : 0;
}
