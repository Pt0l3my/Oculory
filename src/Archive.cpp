// The 7z part of ArchiveCore.h (2.8.0). No game and no Windows in it; not in the precompiled header, so that
// tests/live/archive.cpp can build it as it is.
#include "ArchiveCore.h"

#include <cstdlib>
#include <memory>

extern "C" {
#include "7z.h"
#include "7zAlloc.h"
#include "7zCrc.h"
}

namespace
{
    // The archive in memory, as the decoder wants to read it.
    struct Look
    {
        ILookInStream vt;
        const std::uint8_t* p;
        std::size_t n, at;
    };
    Look* Of(ILookInStreamPtr a_s) { return reinterpret_cast<Look*>(const_cast<ILookInStream*>(a_s)); }
    SRes Peek(ILookInStreamPtr a_s, const void** a_buf, size_t* a_size)
    {
        auto* l = Of(a_s);
        *a_size = std::min<std::size_t>(*a_size, l->n - l->at), *a_buf = l->p + l->at;
        return SZ_OK;
    }
    SRes Skip(ILookInStreamPtr a_s, size_t a_n)
    {
        auto* l = Of(a_s);
        if (a_n > l->n - l->at) return SZ_ERROR_INPUT_EOF;
        l->at += a_n;
        return SZ_OK;
    }
    SRes ReadIt(ILookInStreamPtr a_s, void* a_buf, size_t* a_size)
    {
        auto* l = Of(a_s);
        *a_size = std::min<std::size_t>(*a_size, l->n - l->at);
        std::memcpy(a_buf, l->p + l->at, *a_size);
        l->at += *a_size;
        return SZ_OK;
    }
    SRes Seek(ILookInStreamPtr a_s, Int64* a_pos, ESzSeek a_from)
    {
        auto* l = Of(a_s);
        const Int64 base = a_from == SZ_SEEK_SET ? 0 : a_from == SZ_SEEK_CUR ? static_cast<Int64>(l->at) : static_cast<Int64>(l->n), to = base + *a_pos;
        if (to < 0 || to > static_cast<Int64>(l->n)) return SZ_ERROR_READ;
        l->at = static_cast<std::size_t>(to), *a_pos = to;
        return SZ_OK;
    }
    // Memory for it, and never more than an honest archive of pictures needs: a damaged one may ask for anything.
    struct Pool
    {
        ISzAlloc vt;
        std::size_t left;
    };
    void* Take(ISzAllocPtr a_a, size_t a_n)
    {
        auto* p = reinterpret_cast<Pool*>(const_cast<ISzAlloc*>(a_a));
        if (!a_n || a_n > p->left) return nullptr;
        auto* m = static_cast<std::size_t*>(std::malloc(a_n + 16));
        if (!m) return nullptr;
        p->left -= a_n, m[0] = a_n;
        return reinterpret_cast<std::uint8_t*>(m) + 16;
    }
    void Give(ISzAllocPtr a_a, void* a_m)
    {
        if (!a_m) return;
        auto* p = reinterpret_cast<Pool*>(const_cast<ISzAlloc*>(a_a));
        auto* m = reinterpret_cast<std::size_t*>(static_cast<std::uint8_t*>(a_m) - 16);
        p->left += m[0];
        std::free(m);
    }
    std::string Utf8(const UInt16* a_w, std::size_t a_n)
    {
        std::string out;
        for (std::size_t i = 0; i < a_n && a_w[i]; ++i) {
            std::uint32_t c = a_w[i];
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < a_n && a_w[i + 1] >= 0xDC00 && a_w[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (a_w[++i] - 0xDC00u);
            if (c < 0x80) out += static_cast<char>(c);
            else if (c < 0x800) out += static_cast<char>(0xC0 | c >> 6), out += static_cast<char>(0x80 | (c & 63));
            else if (c < 0x10000) out += static_cast<char>(0xE0 | c >> 12), out += static_cast<char>(0x80 | (c >> 6 & 63)), out += static_cast<char>(0x80 | (c & 63));
            else out += static_cast<char>(0xF0 | c >> 18), out += static_cast<char>(0x80 | (c >> 12 & 63)), out += static_cast<char>(0x80 | (c >> 6 & 63)), out += static_cast<char>(0x80 | (c & 63));
        }
        return out;
    }
}

namespace ArchiveCore
{
    Result Seven(const std::uint8_t* a_p, std::size_t a_n, const Want& a_want, const Limits& a_l)
    {
        Result r;
        static const bool s_ready = [] { CrcGenerateTable(); return true; }();
        (void)s_ready;
        Look look{ { Peek, Skip, ReadIt, Seek }, a_p, a_n, 0 };
        Pool pool{ { Take, Give }, static_cast<std::size_t>(a_l.block) + (64u << 20) };
        CSzArEx db;
        SzArEx_Init(&db);
        const auto open = SzArEx_Open(&db, &look.vt, &pool.vt, &pool.vt);
        if (open != SZ_OK) {
            r.why = open == SZ_ERROR_UNSUPPORTED ? "it is packed in a way Oculory can't read, or locked with a password" : open == SZ_ERROR_MEM ? "it is too large" : "it is damaged, or not all of it is there";
            SzArEx_Free(&db, &pool.vt);
            return r;
        }
        UInt32 block = 0xFFFFFFFF, bad = 0xFFFFFFFE;
        bool unknown = false;
        Byte* out = nullptr;
        size_t outSize = 0;
        std::uint64_t all = 0;
        std::vector<UInt16> name;
        for (UInt32 i = 0; i < db.NumFiles && i < a_l.entries; ++i) {
            if (SzArEx_IsDir(&db, i)) continue;
            const auto n = SzArEx_GetFileNameUtf16(&db, i, nullptr);
            if (n < 2 || n > 4096) continue;
            name.assign(n, 0);
            SzArEx_GetFileNameUtf16(&db, i, name.data());
            const auto path = Utf8(name.data(), n);
            if (Junk(path) || !a_want(Leaf(path))) continue;
            const std::uint64_t whole = SzArEx_GetFileSize(&db, i);
            const UInt32 folder = db.FileToFolder[i];
            if (folder == 0xFFFFFFFF || !whole) { ++r.broken; continue; }
            if (whole > a_l.each) { ++r.large; continue; }
            if (r.files.size() >= a_l.files || all + whole > a_l.all) { ++r.more; continue; }
            if (folder == bad) { ++(unknown ? r.other : r.broken); continue; }
            if (SzAr_GetFolderUnpackSize(&db.db, folder) > a_l.block) { ++r.large; continue; }
            size_t offset = 0, got = 0;
            const auto res = SzArEx_Extract(&db, &look.vt, i, &block, &out, &outSize, &offset, &got, &pool.vt, &pool.vt);
            if (res != SZ_OK || got != whole || !out || offset > outSize || got > outSize - offset) {
                unknown = res == SZ_ERROR_UNSUPPORTED;
                ++(unknown ? r.other : r.broken);
                if (res != SZ_ERROR_CRC) bad = folder;   // the rest of that block is no better, and unpacking it takes as long each time
                continue;
            }
            all += whole;
            r.files.push_back({ Leaf(path), Bytes(out + offset, out + offset + got) });
        }
        if (out) ISzAlloc_Free(&pool.vt, out);
        SzArEx_Free(&db, &pool.vt);
        return r;
    }
}
