#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Pictures out of a .zip or a .7z, in memory (2.8.0: many emojis at once). Nothing is written to disk and no name in an archive
// is ever used as a path: only its last part, to name the emoji. An archive is somebody else's file, so everything in it is
// checked: how many entries, how large each says it is and is, how much all of it comes to; what is damaged, locked with a
// password or packed in another way is left out and counted. tests/live/archive.cpp runs it, on broken ones too.
// The 7z part is vendor/lzma (Igor Pavlov's decoder, public domain), in Archive.cpp.
namespace ArchiveCore
{
    using Bytes = std::vector<std::uint8_t>;
    struct Limits
    {
        std::size_t entries = 20000;           // looked at
        std::size_t files = 1000;              // taken out
        std::uint64_t each = 80ull << 20;
        std::uint64_t all = 400ull << 20;
        std::uint64_t block = 600ull << 20;    // a 7z packs many files as one: what that comes to
    };
    struct File
    {
        std::string name;                      // without its folders
        Bytes bytes;
    };
    struct Result
    {
        std::vector<File> files;
        int locked = 0, other = 0, broken = 0, large = 0, more = 0;   // left out: a password, packed in a way not known, damaged, too large, over the limits
        std::string why;                       // nothing can be read of it
    };
    using Want = std::function<bool(const std::string&)>;               // by its name: is it a picture?
    using Inflate = std::function<bool(const std::uint8_t* a_in, std::size_t a_size, std::uint8_t* a_out, std::size_t a_want)>;   // raw deflate, exactly a_want bytes

    inline bool IsZip(const std::uint8_t* a_p, std::size_t a_n) { return a_n > 22 && a_p[0] == 'P' && a_p[1] == 'K' && ((a_p[2] == 3 && a_p[3] == 4) || (a_p[2] == 5 && a_p[3] == 6)); }
    inline bool Is7z(const std::uint8_t* a_p, std::size_t a_n)
    {
        static constexpr std::uint8_t k[6]{ '7', 'z', 0xBC, 0xAF, 0x27, 0x1C };
        return a_n > 32 && std::memcmp(a_p, k, 6) == 0;
    }
    inline std::string Leaf(std::string_view a_path)
    {
        const auto at = a_path.find_last_of("/\\:");
        std::string out(at == std::string_view::npos ? a_path : a_path.substr(at + 1));
        std::erase_if(out, [](char c) { return static_cast<unsigned char>(c) < 0x20; });
        return out.substr(0, 200);
    }
    // What the systems people pack on put beside the pictures.
    inline bool Junk(std::string_view a_path) { return a_path.find("__MACOSX") != std::string_view::npos || Leaf(a_path).starts_with("._") || Leaf(a_path).starts_with("."); }

    inline Result Zip(const std::uint8_t* a_p, std::size_t a_n, const Want& a_want, const Inflate& a_inflate, const Limits& a_l = {})
    {
        Result r;
        const auto u16 = [&](std::size_t i) { return static_cast<std::uint32_t>(a_p[i] | a_p[i + 1] << 8); };
        const auto u32 = [&](std::size_t i) { return u16(i) | u16(i + 2) << 16; };
        // the list at the end; a note may stand behind it
        std::size_t end = std::string::npos;
        for (std::size_t i = a_n < 22 ? 0 : a_n - 22, k = 0; a_n >= 22 && k < 65558; --i, ++k) {
            if (u32(i) == 0x06054b50) { end = i; break; }
            if (!i) break;
        }
        if (end == std::string::npos) { r.why = "its list of files is missing: it is damaged, or not all of it is there"; return r; }
        const std::size_t count = u16(end + 10), size = u32(end + 12), at = u32(end + 16);
        if (count == 0xFFFF || at == 0xFFFFFFFF) { r.why = "it is one of the very large ones (zip64)"; return r; }
        if (at > end || size > end - at) { r.why = "its list of files is damaged"; return r; }
        std::uint64_t all = 0;
        std::size_t i = at;
        for (std::size_t k = 0; k < count && k < a_l.entries; ++k) {
            if (i + 46 > end || u32(i) != 0x02014b50) { ++r.broken; break; }
            const auto flags = u16(i + 8), way = u16(i + 10);
            const std::uint64_t packed = u32(i + 20), whole = u32(i + 24);
            const std::size_t nameN = u16(i + 28), extra = u16(i + 30), note = u16(i + 32), local = u32(i + 42);
            if (i + 46 + nameN > end) { ++r.broken; break; }
            const std::string path(reinterpret_cast<const char*>(a_p + i + 46), nameN);
            i += 46 + nameN + extra + note;
            if (path.empty() || path.back() == '/' || path.back() == '\\' || Junk(path) || !a_want(Leaf(path))) continue;
            if (flags & 1) { ++r.locked; continue; }
            if (way != 0 && way != 8) { ++r.other; continue; }
            if (whole > a_l.each) { ++r.large; continue; }
            if (r.files.size() >= a_l.files || all + whole > a_l.all) { ++r.more; continue; }
            if (local + 30 > a_n || u32(local) != 0x04034b50) { ++r.broken; continue; }
            const std::size_t from = local + 30 + u16(local + 26) + u16(local + 28);
            if (from > a_n || packed > a_n - from || !whole || (way == 0 && packed != whole)) { ++r.broken; continue; }
            File f{ Leaf(path), Bytes(static_cast<std::size_t>(whole)) };
            if (way == 0) std::memcpy(f.bytes.data(), a_p + from, f.bytes.size());
            else if (!a_inflate(a_p + from, static_cast<std::size_t>(packed), f.bytes.data(), f.bytes.size())) { ++r.broken; continue; }
            all += whole;
            r.files.push_back(std::move(f));
        }
        return r;
    }
    Result Seven(const std::uint8_t* a_p, std::size_t a_n, const Want& a_want, const Limits& a_l = {});   // Archive.cpp

    // Why some were left out, in words: "2 locked with a password, 1 damaged". "" none.
    inline std::string Left(const Result& a_r)
    {
        std::string out;
        const auto add = [&](int a_k, const char* a_what) { if (a_k) out += (out.empty() ? "" : ", ") + std::to_string(a_k) + " " + a_what; };
        add(a_r.locked, "locked with a password"), add(a_r.other, "packed in a way Oculory can't read (or locked with a password)"), add(a_r.broken, "damaged"), add(a_r.large, "too large"), add(a_r.more, "beyond what is taken at once");
        return out;
    }
}
