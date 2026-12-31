// Pictures out of archives (src/ArchiveCore.h, src/Archive.cpp): zips and 7z files as people make them, and broken ones.
// Make the files first: python3 tests/live/archives.py /tmp/archives 7ZA
// gcc -O1 -c -DZ7_PPMD_SUPPORT vendor/lzma/*.c && g++ -std=c++20 -Isrc -Iinclude -Ivendor/lzma tests/live/archive.cpp src/Archive.cpp *.o -o archive && ./archive /tmp/archives
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb/stb_image.h"
#include "ArchiveCore.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <random>

using namespace ArchiveCore;
int main(int c, char** v)
{
    int bad = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    const Want png = [](const std::string& n) { return n.size() > 4 && (n.ends_with(".png") || n.ends_with(".PNG")); };
    const Inflate inflate = [](const std::uint8_t* a_in, std::size_t a_size, std::uint8_t* a_out, std::size_t a_want) {
        return stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(a_out), static_cast<int>(a_want), reinterpret_cast<const char*>(a_in), static_cast<int>(a_size)) == static_cast<int>(a_want);
    };
    const auto open = [&](const Bytes& b, const Limits& l = {}) {
        return IsZip(b.data(), b.size()) ? Zip(b.data(), b.size(), png, inflate, l) : Is7z(b.data(), b.size()) ? Seven(b.data(), b.size(), png, l) : Result{ {}, 0, 0, 0, 0, 0, "neither" };
    };
    std::map<std::string, Bytes> all;
    for (const auto& e : std::filesystem::directory_iterator(c > 1 ? v[1] : "/tmp/archives")) {
        std::ifstream in(e.path(), std::ios::binary);
        const std::vector<char> raw{ std::istreambuf_iterator<char>(in), {} };
        all[e.path().filename().string()] = Bytes(raw.begin(), raw.end());
    }
    check(all.size() >= 8, "make the files first");
    for (const auto& [name, b] : all) {
        const auto r = open(b);
        if (name.starts_with("good")) {   // six pictures in folders, a note, what a Mac puts beside them
            check(r.why.empty() && r.files.size() == 6, name + ": " + std::to_string(r.files.size()) + " pictures; " + r.why + Left(r));
            for (const auto& f : r.files) {
                check(f.name.find('/') == std::string::npos && f.name.find('\\') == std::string::npos && !f.name.starts_with("."), name + ": the name " + f.name);
                int w = 0, h = 0, n = 0;
                auto* px = stbi_load_from_memory(f.bytes.data(), static_cast<int>(f.bytes.size()), &w, &h, &n, 4);
                check(px && w == 48, name + ": " + f.name + " is not the picture it was");
                if (px) stbi_image_free(px);
            }
            Limits few;
            few.files = 2;
            const auto some = open(b, few);
            check(some.files.size() == 2 && some.more == 4, name + ": no more than it may");
        } else if (name.starts_with("locked")) check(r.files.empty() && (r.locked == 6 || r.other == 6 || !r.why.empty()), name + ": locked, and " + r.why + Left(r));
        else if (name.starts_with("other")) check(r.other + static_cast<int>(r.files.size()) == 6 && r.other, name + ": " + r.why + Left(r));
        else if (name.starts_with("bomb")) {   // one entry of nothing, a gigabyte of it
            check(r.files.empty() && (r.large || r.more || !r.why.empty()), name + ": taken: " + std::to_string(r.files.empty() ? 0 : r.files[0].bytes.size()));
        } else if (name.starts_with("paths")) {
            check(r.files.size() == 3, name + ": " + std::to_string(r.files.size()));
            for (const auto& f : r.files) check(f.name.find("..") == std::string::npos && f.name.find(':') == std::string::npos, name + ": a way out: " + f.name);
        }
    }
    std::mt19937 rng(7);
    long kept = 0;
    for (const auto& [name, b] : all) {
        for (int i = 0; i < 1500; ++i) {   // damaged: no crash, nothing larger than it may be
            auto x = b;
            for (int k = 1 + static_cast<int>(rng() % 6); k > 0; --k) x[rng() % x.size()] = static_cast<std::uint8_t>(rng());
            if (i % 4 == 0) x.resize(rng() % x.size());
            if (i % 7 == 0 && x.size() > 40) for (int k = 0; k < 8; ++k) x[x.size() - 1 - rng() % 40] = 0xFF;
            Limits l;
            l.all = 4 << 20, l.each = 1 << 20, l.block = 8 << 20;
            const auto r = open(x, l);
            std::uint64_t sum = 0;
            for (const auto& f : r.files) sum += f.bytes.size(), check(f.bytes.size() <= l.each, name + ", damaged: too large");
            check(sum <= l.all, name + ", damaged: too much");
            kept += static_cast<long>(r.files.size());
        }
    }
    check(!open({}).why.empty() || open({}).files.empty(), "nothing");
    std::cout << all.size() << " archives, " << kept << " pictures out of broken ones; " << (bad ? std::to_string(bad) + " wrong\n" : "all right\n");
    return bad != 0;
}
