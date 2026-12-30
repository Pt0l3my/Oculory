// Checks that one screen program carries on from the last (2.1.4), as LiveScreens.cpp chains them: the fingertip where the
// last one left it, and with new posts in World the ones being read stay where they were (2.7.1: World is the chatbox, the
// newest at the bottom; who is at the bottom sees the new one glide in).
//
// Build (from the repository):
//   g++ -std=c++20 -O2 -Iinclude -Isrc tests/live/chain.cpp src/live/ScreenCore.cpp src/live/ScreenApps.cpp -o live_chain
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
    int failures = 0, stayed = 0, glided = 0;
    std::vector<Post> posts;
    for (std::uint32_t i = 0; i < 40; ++i) posts.push_back(Make(100 - i, "post number " + std::to_string(i) + ", long enough to wrap onto a second line of the chat, as most of them are"));
    Activity read;
    read.seconds = 14.0f;
    std::uint32_t seed = 12345;
    auto feed = std::make_shared<Feed>();
    feed->AsChat();
    feed->Set(posts);
    auto last = Program::Build(fonts, dev, feed, read, seed++);
    for (int round = 0; round < 60; ++round) {
        const float at = last.Length();
        const auto f = last.FingerAt(at);
        const float before = last.ChatScroll(last.SpanAt(at), at);
        // two new posts
        posts.insert(posts.begin(), Make(200 + round * 2, "a new post"));
        posts.insert(posts.begin(), Make(201 + round * 2, "another new post, with a few more words in it than the one before had"));
        if (posts.size() > 60) posts.resize(60);
        auto next = std::make_shared<Feed>();
        next->AsChat();
        next->From(*feed);
        next->Set(posts);
        dev.Lay(fonts, *next);
        const auto [scroll, arrive] = next->Follow(*feed, before, view.h);
        auto now = Program::Build(fonts, dev, next, read, seed++, f.x, f.y, scroll, arrive);
        const auto g = now.FingerAt(0.0f);
        if (std::fabs(g.x - f.x) > 0.5f || std::fabs(g.y - f.y) > 0.5f || f.lift < 0.99f || g.lift < 0.99f) {
            std::printf("round %d: the fingertip jumped (%.1f, %.1f lift %.2f) -> (%.1f, %.1f lift %.2f)\n", round, f.x, f.y, f.lift, g.x, g.y, g.lift);
            ++failures;
        }
        // every post on the glass is where it was as the new program begins
        Rect a, b;
        const auto id = feed->At(view.w / 2, view.h / 2, before, view.h);
        if (id && feed->CardOf(id, a) && next->CardOf(id, b)) {
            const float y0 = feed->YAt(a.y, before, view.h), y1 = next->YAt(b.y, now.ChatScroll(0, 0.0f), view.h);
            const bool oldest = before + 700 > next->Height() - view.h;   // up there the oldest ones are gone meanwhile
            if (std::fabs(y0 - y1) > 2.0f && !oldest) std::printf("round %d: post %u moved on screen by %.1f px\n", round, id, y1 - y0), ++failures;
        }
        const float settled = now.ChatScroll(0, 0.5f);
        if (before < 40.0f) {   // they were at the newest: they see the new ones
            ++glided;
            if (settled > 1.0f) std::printf("round %d: the new posts stay out of sight (%.1f)\n", round, settled), ++failures;
        } else {
            ++stayed;
        }
        if (std::fabs(last.ChatScroll(last.SpanAt(at), at - 0.2f) - before) > 3.0f) std::printf("round %d: still moving at the end\n", round), ++failures;
        feed = next;
        last = std::move(now);
    }
    if (!stayed || !glided) std::printf("both ways were not seen (%d, %d)\n", stayed, glided), ++failures;
    if (failures) std::printf("%d failures\n", failures);
    else std::printf("programs carry on cleanly (60 rounds: %d read on above, %d saw the new ones come in)\n", stayed, glided);
    return failures ? 1 : 0;
}
