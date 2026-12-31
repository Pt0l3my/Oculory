// EmojiCore.h: emojis of your own: names, meanings, the picture made small, the list as it is kept, and in texts.
//   g++ -std=c++20 -Isrc -I<nlohmann include> tests/live/emojis.cpp -o /tmp/live_emojis && /tmp/live_emojis
#include "EmojiCore.h"
#include "ShareCore.h"

#include <cstdio>
#include <map>
using namespace EmojiCore;
static int g_bad = 0;
static void Check(bool a_ok, const char* a_what) { if (!a_ok) ++g_bad, std::printf("FAIL %s\n", a_what); }
static Own Make(const char* a_code, const char* a_meaning, const char* a_kind, int a_react, std::uint32_t a_n)
{
    Own e;
    e.code = a_code, e.meaning = a_meaning, e.kind = a_kind, e.react = a_react, e.n = a_n, e.sign = a_n, e.file = e.code + "_" + std::to_string(a_n) + ".png";
    return e;
}
int main()
{
    // names and meanings
    Check(Code("Sad Frog (2)") == "sadfrog2" && Code(":Sad_Frog:") == "sadfrog" && Code("99 Problems") == "problems", "a name out of a file's");
    Check(Code("ab").empty() && Code("123").empty() && Code("\xC3\xA4\xC3\xB6").empty() && Code(std::string(60, 'a')).size() == kNameMax, "names that will not do, and long ones");
    Check(Meaning(" a frog:  in\ntears. ") == "a frog, in tears" && Meaning("{{ x }} [y] <b>*c*</b>") == "x y bc/b", "a meaning is plain words");
    Check(Meaning(std::string(89, 'a') + "\xC3\xA4").size() == 89 && Meaning(" . ").empty(), "cut at a whole letter");
    Check(IsFile("sadfrog_5.png") && !IsFile("../a.png") && !IsFile("a.jpg") && !IsFile("A.png") && !IsFile(".png") && !IsFile("a\\b.png"), "files of its own folder only");

    // the picture: margins off, no larger than asked, see-through kept, colours their own again
    {
        const int w = 400, h = 300;
        std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4, 0);
        for (int y = 40; y < 240; ++y) for (int x = 100; x < 300; ++x) {
            auto* p = &px[(static_cast<std::size_t>(y) * w + x) * 4];
            const bool half = x >= 200;   // the right half is half see-through red, times its alpha
            p[0] = half ? 100 : 200, p[1] = half ? 10 : 20, p[2] = 0, p[3] = half ? 128 : 255;
        }
        const auto out = Fit(px, w, h);
        Check(out.w == 128 && out.h == 128 && out.px.size() == 128u * 128 * 4, "a square cut out and made small");
        const auto* a = &out.px[(64 * 128 + 20) * 4];
        const auto* b = &out.px[(64 * 128 + 100) * 4];
        Check(a[0] == 200 && a[1] == 20 && a[3] == 255, "solid stays as it was");
        Check(std::abs(b[0] - 199) <= 1 && std::abs(b[1] - 20) <= 1 && b[3] == 128, "half see-through: its own colour again");
        const auto wide = Fit(px, w, 41);   // one row of it: 200 by 1
        Check(wide.w == 128 && wide.h == 1, "a thin one keeps at least a pixel");
        const auto whole = Fit(px, w, h, 512);
        Check(whole.w == 200 && whole.h == 200, "never made larger");
        Check(Fit(std::vector<std::uint8_t>(64, 0), 4, 4).px.empty() && Fit({}, 4, 4).px.empty(), "nothing to be seen, nothing there");
        std::vector<std::uint8_t> board(64 * 64 * 4, 255);   // black and white by turns: grey when made half as large
        for (int i = 0; i < 64 * 64; ++i) if ((i / 64 + i) % 2) board[i * 4] = board[i * 4 + 1] = board[i * 4 + 2] = 0;
        const auto grey = Fit(board, 64, 64, 32);
        Check(std::abs(grey.px[4 * 40] - 128) <= 1, "each pixel is the average of what it covers");
    }

    // many at once (2.8.0)
    {
        std::set<std::string> have = { "frog", "frog2", "emoji", "abcdefghijklmnopqrst" };
        const auto taken = [&](const std::string& c) { return have.contains(c); };
        Check(FreeName("cat", taken) == "cat" && FreeName("frog", taken) == "frog3" && FreeName("", taken) == "emoji2" && FreeName("abcdefghijklmnopqrst", taken) == "abcdefghijklmnopqrs2", "a name nobody has");
        for (int i = 0; i < 300; ++i) { const auto c = FreeName("frog", taken); Check(Code(c) == c && have.insert(c).second, "three hundred frogs"); }
        const auto face = [](int side, int mouth, int tint) {
            std::vector<std::uint8_t> px(static_cast<std::size_t>(side) * side * 4, 0);
            for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
                const double u = (x + 0.5) / side * 2 - 1, v = (y + 0.5) / side * 2 - 1;
                if (u * u + v * v > 1) continue;
                auto* p = &px[(static_cast<std::size_t>(y) * side + x) * 4];
                p[0] = static_cast<std::uint8_t>(200 + tint), p[1] = 180, p[2] = 40, p[3] = 255;
                if (std::abs(u) < 0.5 && std::abs(v - 0.4 - 0.1 * mouth) < 0.09) p[0] = p[1] = p[2] = 20;
            }
            return Fit(px, side, side);
        };
        const auto a = PrintOf(face(512, 0, 0)), b = PrintOf(face(900, 0, 0)), c = PrintOf(face(512, 2, 0)), d = PrintOf(face(512, 0, 40));
        Check(Same(a, a) && Same(a, b), "the same drawing out of two files");
        Check(!Same(a, c) && !Same(a, d) && !Same(a, Print{}) && !Same(Print{}, Print{}), "another mouth, another colour: others");
        const auto sheet = Sheet({ face(128, 0, 0), face(128, 1, 0), face(64, 2, 0), face(128, 0, 20) }, [](std::vector<std::uint8_t>& p) { ShareCore::Ground(p); });
        Check(sheet.w == 3 * 268 + 12 && sheet.h == 2 * 312 + 12 && sheet.px.size() == static_cast<std::size_t>(sheet.w) * sheet.h * 4, "four on one sheet");
        Check(Sheet({}, [](std::vector<std::uint8_t>&) {}).px.empty(), "none, no sheet");
        if (FILE* f = std::getenv("SHEET") ? std::fopen(std::getenv("SHEET"), "wb") : nullptr) {
            std::fprintf(f, "P6 %d %d 255\n", sheet.w, sheet.h);
            for (std::size_t i = 0; i < sheet.px.size(); i += 4) std::fwrite(&sheet.px[i], 1, 3, f);
            std::fclose(f);
        }
        const auto said = Answers("Here they are:\n\n1.\nname: grumpy\nmeaning: a face in a bad mood\nkind: faces\n**2.** meaning: a sweetroll, somebody stole it\nkind: things\n\nEmoji 4:\n- meaning: 3 bears dancing\n- kind: memes\n9. meaning: not there", 5);
        Check(said.size() == 5 && said[0].meaning == "a face in a bad mood" && said[0].name == "grumpy" && said[1].meaning == "a sweetroll, somebody stole it" && said[1].kind == "things" && said[2].meaning.empty() && said[3].meaning == "3 bears dancing" && said[4].meaning.empty(), "one answer for several");
        Check(Answers("meaning: a frog", 1)[0].meaning == "a frog" && Answers("", 3).size() == 3, "for one, and none");
        Check(Answers("1) a frog in tears\n2) a bow", 2)[1].meaning == "a bow", "in plain lines");
    }

    // the list
    std::vector<Own> all = { Make("sadfrog", "a frog in tears", "faces", -1, 5), Make("cart2", "a carriage with two horses", "things", kNoReact, 6), Make("thumbs", "", "hands", 1, 7) };
    all[0].was = { "cryfrog" };
    const auto back = Read(json::parse(Write(all).dump()));
    Check(back.size() == 3 && back[0].code == "sadfrog" && back[0].was == all[0].was && back[0].react == -1 && back[1].react == kNoReact && back[1].kind == "things" && back[2].meaning.empty() && back[2].n == 7, "kept and read");
    Check(back[0].sign != back[1].sign, "a sign each");
    Check(Read(json::parse(R"({"emojis":[1,{"code":"x"},{"code":"evil","file":"../../a.png"},{"code":"good","file":"good_1.png","kind":"none","react":9,"meaning":3},{"code":"good","file":"b_1.png"}]})")).size() == 1, "what is not one is left out, and a second of a name");
    Check(Read(json::array()).empty() && Read(json{ { "emojis", 5 } }).empty(), "no list at all");
    Check(IndexOf(all, "cryfrog") == 0 && IndexOf(all, "thumbs") == 2 && IndexOf(all, "nosuch") == -1, "by a name it had");

    // in texts
    Check(InWords("oh no :Sad_Frog: and :sweetroll: at 12:30:45", all) == "oh no [emoji: a frog in tears] and :sweetroll: at 12:30:45", "in words");
    Check(InWords(":thumbs::cryfrog:", all) == "[emoji: thumbs][emoji: a frog in tears]", "side by side, without a meaning, by an old name");
    Check(InWords("a : b :sadfrog", all) == "a : b :sadfrog" && InWords(":", all) == ":" && InWords("::::", all) == "::::", "not one");
    all[0].sign = 0, all[1].sign = 1, all[2].sign = 2;
    Check(Signs("x :cart2:", all) == "x \xF3\xB0\x80\x81", "a sign for the screen");
    Check(Names(all[1]) == std::vector<std::string>({ "cart2", "carriage", "two", "horses" }), "the words it goes beside");

    // those a prompt has
    std::vector<Own> many;
    for (int i = 0; i < 40; ++i) many.push_back(Make(("emoji" + std::string(1, static_cast<char>('a' + i % 26)) + std::string(1, static_cast<char>('a' + i / 26))).c_str(), "x", "faces", 0, i));
    const auto some = Choose(many, "lol :emojiza: :emojiab:", 10, 3), same = Choose(many, "lol :emojiza: :emojiab:", 10, 3), other = Choose(many, "", 10, 4);
    const auto has = [](const std::vector<Own>& a_l, const char* a_c) { return IndexOf(a_l, a_c) >= 0; };
    Check(some.size() == 10 && has(some, "emojiza") && has(some, "emojiab"), "those just used are among them");
    Check(std::equal(some.begin(), some.end(), same.begin(), [](const Own& a, const Own& b) { return a.code == b.code; }) && other.size() == 10, "the same for the same quarter of an hour");
    std::map<std::string, int> seen;
    for (std::uint32_t s = 0; s < 60; ++s) for (const auto& e : Choose(many, "", 10, s)) ++seen[e.code];
    Check(seen.size() == 40, "all of them get their turn");
    Check(Choose(all, "", 10, 1).size() == 3, "few enough: all of them");

    // the vision model's answer
    auto l = Answer("name: Sad Frog\nmeaning: a frog in tears, sorry for itself.\nkind: faces");
    Check(l.name == "sadfrog" && l.meaning == "a frog in tears, sorry for itself" && l.kind == "faces", "its three lines");
    l = Answer("**Name:** toadking\n- **Meaning:** a proud toad\n- **Kind:** meme\n");
    Check(l.name == "toadking" && l.meaning == "a proud toad" && l.kind == "memes", "dressed up");
    l = Answer("A frog sitting on a stone.");
    Check(l.name.empty() && l.meaning == "A frog sitting on a stone" && l.kind.empty(), "a sentence alone");
    Check(Answer("").meaning.empty(), "nothing");
    std::puts(g_bad ? "emojis: failed" : "emojis: all well");
    return g_bad != 0;
}
