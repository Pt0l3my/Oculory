// NoticesCore.h on its own: what waits for you is counted until you have seen it, and nothing else moves the number.
// g++ -std=c++20 -Isrc tests/live/notices.cpp -o notices && ./notices
#include "NoticesCore.h"

#include <iostream>

int main()
{
    int bad = 0;
    const auto is = [&](bool a_ok, const char* a_what) {
        if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n";
    };
    using NoticesCore::Box;
    Box b;
    const auto all = [&](const Box& a_b) { return a_b.Fresh({ "whisper", "post", "wall", "friend", "invite", "achievement" }); };
    const auto w1 = b.Add("whisper", "Ysolda", "Do you still have that tusk?", 1, 0);
    const auto p1 = b.Add("post", "Belethor", "@Dragonborn everything is for sale", 2, 7);
    b.Add("post", "Hulda", "@Dragonborn your room is ready", 3, 9);
    b.Add("friend", "Lydia", "accepted your friend request.", 4, 0);
    is(all(b) == 4 && b.Fresh({ "post", "wall" }) == 2, "four, two of them posts");
    is(b.Seen({ p1 }) && all(b) == 3 && !b.Seen({ p1 }), "one seen: it alone goes off, once");
    is(!b.Seen({ 999 }) && all(b) == 3, "a number that is none of them changes nothing");
    b.Add("whisper", "ysolda", "Hello?", 5, 0);
    is(b.Answered("Ysolda", 0) && b.Fresh({ "whisper" }) == 0 && all(b) == 2, "an answer to Ysolda: her whispers are read");
    is(b.Answered("", 9) && all(b) == 1, "an answer to a post: that one is read");
    is(!b.Answered("Lydia", 0) && all(b) == 1, "a whisper to somebody reads no friend request");
    is(b.SeenAll() && all(b) == 0 && b.Items().size() == 5, "all marked as read, none lost");
    is(w1 == b.Items().front().id, "the oldest first");
    // a busy evening: read ones make room before unread ones
    Box c;
    const auto keep = c.Add("whisper", "Hod", "You left the door open.", 1, 0);
    for (int i = 0; i < 30; ++i) c.Seen({ c.Add("post", "Nazeem", "@Dragonborn hm.", 2 + i, 100u + i) });
    for (int i = 0; i < 50; ++i) c.Add("post", "Mikael", "@Dragonborn a song?", 50 + i, 200u + i);
    is(c.Items().size() == Box::kMost && c.Items().front().id == keep && all(c) == 51, "the unread ones stay");
    // from a save: new numbers, the same count
    Box d;
    for (auto i : c.Items()) d.Put(i);
    is(all(d) == 51 && d.Items().front().id == 1 && d.Add("friend", "Lydia", "", 1, 0) == 61, "as it was, after a load");
    std::cout << (bad ? "notices: " + std::to_string(bad) + " wrong\n" : "notices: all right\n");
    return bad ? 1 : 0;
}
