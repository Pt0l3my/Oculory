// Words marked in a post, without the game (src/MarkCore.h), and pictures from the PC (src/ShareCore.h).
//   g++ -std=c++20 -Isrc tests/live/marks.cpp -o marks && ./marks
#include "MarkCore.h"
#include "ShareCore.h"

#include <cstdio>

static int bad = 0;
static void same(const std::string& a_got, const std::string& a_want) { if (a_got != a_want) ++bad, std::printf("got  \"%s\"\nwant \"%s\"\n", a_got.c_str(), a_want.c_str()); }
static void want(bool a_ok, const char* a_what) { if (!a_ok) ++bad, std::printf("%s\n", a_what); }

int main()
{
    using namespace MarkCore;
    same(Strip("a **big** one, *slightly* used"), "a big one, slightly used");
    same(Strip("__this__ ~~never~~ `Jarl` ||he dies||"), "this never Jarl he dies");
    same(Strip("**all *of* it**"), "all of it");
    same(Strip("> as he said"), "as he said");
    same(Strip("5 * 3 * 2 and a_b_c, :arrow_knee: *"), "5 * 3 * 2 and a_b_c, :arrow_knee: *");
    same(Strip("¯\\_(ツ)_/¯ **sure**"), "¯\\_(ツ)_/¯ sure");
    same(Strip("no **end"), "no **end");
    const auto lead = [](std::string t) { Unlead(t); return t; };
    same(lead("** well met"), "well met");
    same(lead("**big** news"), "**big** news");
    same(lead("*sigh* fine"), "*sigh* fine");
    same(lead("* no"), "no");
    same(lead("***"), "");
    const auto f = Forwarded("lol Forwarded from Belethor: \"WTS tusk, \"barely\" stolen\"");
    want(f && f->before == "lol" && f->who == "Belethor" && f->text == "WTS tusk, \"barely\" stolen", "a post passed on");
    want(!Forwarded("Forwarded from nobody") && !Forwarded("") && !Forwarded("he said \"hi\""), "not passed on");

    using namespace ShareCore;
    want(IsPicture("x.JPG") && IsPicture("a.webp") && !IsPicture(".png") && !IsPicture("a.exe") && !IsPicture("jpg"), "kinds of file");
    // 2 x 1 of A B, turned as a phone held upright notes it (6: a quarter to the right): A over B; 8: B over A
    const std::vector<std::uint8_t> ab{ 1, 1, 1, 255, 2, 2, 2, 255 };
    for (const auto& [turn, first, tall] : { std::tuple{ 1, 1, false }, { 2, 2, false }, { 3, 2, false }, { 4, 1, false }, { 5, 1, true }, { 6, 1, true }, { 7, 2, true }, { 8, 2, true } }) {
        auto px = ab;
        int w = 2, h = 1;
        Upright(px, w, h, turn);
        if (px[0] != first || (h == 2) != tall) ++bad, std::printf("turn %d: %d, %dx%d\n", turn, px[0], w, h);
    }
    // 1 x 2 (A over B): 6 lays A at the right
    { auto px = ab; int w = 1, h = 2; Upright(px, w, h, 6); want(w == 2 && h == 1 && px[0] == 2, "a quarter turn"); }
    { std::vector<std::uint8_t> px{ 0, 0, 0, 255, 0, 0, 0, 0 }; Ground(px); want(px[4] == 255 && px[7] == 255 && px[0] == 0, "black words on nothing: white under them"); }
    { std::vector<std::uint8_t> px{ 255, 255, 255, 255, 0, 0, 0, 0 }; Ground(px); want(px[4] == 28 && px[0] == 255, "white words on nothing: dark under them"); }
    { std::vector<std::uint8_t> px{ 9, 9, 9, 255 }; Ground(px); want(px[0] == 9, "nothing see-through"); }
    std::vector<std::uint8_t> dib(40 + 12 + 16);
    dib[0] = 40, dib[4] = 2, dib[8] = 2, dib[12] = 1, dib[14] = 32, dib[16] = 3;
    const auto bmp = BmpOf(dib.data(), dib.size());
    want(bmp.size() == dib.size() + 14 && bmp[0] == 'B' && bmp[1] == 'M' && bmp[10] == 14 + 40 + 12, "a bitmap of the clipboard");
    dib[14] = 24, dib[16] = 0;
    want(BmpOf(dib.data(), dib.size())[10] == 54, "one without masks");
    want(BmpOf(dib.data(), 20).empty() && BmpOf(nullptr, 100).empty(), "not a bitmap");
    std::puts(bad ? "marks: something is off" : "marks and pictures from the PC: all well");
    return bad != 0;
}
