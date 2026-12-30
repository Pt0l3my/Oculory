// The model files read by themselves (src/NifCore.h), on the ones Oculory ships, and on damaged ones.
// g++ -std=c++20 -Isrc tests/live/nif.cpp -o /tmp/nif && /tmp/nif dist/meshes/Oculory
#include "NifCore.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

int main(int c, char** v)
{
    int bad = 0, files = 0;
    const auto check = [&](bool a_ok, const std::string& a_what) { if (!a_ok) ++bad, std::cout << "WRONG: " << a_what << "\n"; };
    std::mt19937 rng(3);
    for (const auto& e : std::filesystem::recursive_directory_iterator(c > 1 ? v[1] : "dist/meshes/Oculory")) {
        if (e.path().extension() != ".nif") continue;
        const auto name = e.path().filename().string();
        std::ifstream in(e.path(), std::ios::binary);
        const std::vector<char> raw{ std::istreambuf_iterator<char>(in), {} };
        const std::vector<std::uint8_t> b(raw.begin(), raw.end());
        const auto m = NifCore::Read(b.data(), b.size());
        ++files;
        check(m.why.empty(), name + ": " + m.why);
        check(!m.shapes.empty(), name + ": no shapes");
        for (const auto& s : m.shapes) {
            check(s.v.size() > 3 && s.f.size() > 1, name + "/" + s.name + ": points and faces");
            bool in_ = true, unit = true;
            for (const auto& f : s.f) for (const auto x : f) in_ = in_ && x < s.v.size();
            for (const auto& p : s.v) { const float l = std::sqrt(NifCore::Dot(p.n, p.n)); unit = unit && l > 0.9f && l < 1.1f && std::abs(p.p.x) < 500 && std::abs(p.p.y) < 500 && std::abs(p.p.z) < 500; }
            check(in_, name + "/" + s.name + ": a face of a point that is not there");
            check(unit, name + "/" + s.name + ": normals and places");
            for (const auto& p : s.pictures) check(p.empty() || p.starts_with("textures\\"), name + ": a picture's path: " + p);
        }
        for (int i = 0; i < 400; ++i) {   // damaged: whatever it says, no crash, and no face of a point that is not there
            auto x = b;
            for (int k = 1 + static_cast<int>(rng() % 10); k > 0; --k) x[rng() % (i % 2 ? std::min<std::size_t>(x.size(), 3000) : x.size())] = static_cast<std::uint8_t>(rng());
            if (i % 5 == 0) x.resize(rng() % x.size());
            const auto y = NifCore::Read(x.data(), x.size());
            for (const auto& s : y.shapes) for (const auto& f : s.f) for (const auto q : f) if (q >= s.v.size()) { check(false, name + ": damaged, a face of a point that is not there"); goto next; }
        next:;
        }
    }
    check(files >= 3, "the shipped models");
    check(!NifCore::Read(nullptr, 0).why.empty(), "nothing at all");
    using NifCore::PicturePath;
    check(PicturePath("Data\\Textures\\Actors\\Dragon\\Dragon.dds") == "textures\\actors\\dragon\\dragon.dds", "a path from the game's folder on");
    check(PicturePath("actors/dragon/dragon.dds") == "textures\\actors\\dragon\\dragon.dds", "a path without its first folder");
    check(PicturePath("").empty(), "no path");
    std::cout << files << " files, " << (bad ? std::to_string(bad) + " wrong\n" : "all right\n");
    return bad != 0;
}
