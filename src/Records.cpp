// Records (2.0.3): the Papyrus scripts attached to NPC base records, read from the plugin files themselves.
//
// The studio may copy an NPC only if their BASE carries no scripts: a copy made with PlaceAtMe runs its base's
// scripts and nothing else. 2.0.1 and 2.0.2 read the scripts bound to a real NPC's reference instead, which also
// counts the reference's own scripts (WIDeadBodyCleanupScript, quest scripts put on one placed NPC) and bare
// "Actor" or "ObjectReference" bindings (some Papyrus code holds that reference; no script at all). A copy runs
// none of those, and three people in four were refused for them.
//
// So the winning record of each base is read here: its VMAD subrecord's script names. Plain C++ and zlib, no game
// calls, so it runs on a worker thread. The files are opened as Data/<plugin> (Mod Organizer's virtual folder
// works for this). A record that cannot be read (a missing file, damaged data, an unknown property type) is
// "unknown", and an unknown base is never copied.

#include "Records.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <string.h>
#include <fstream>
#include <map>
#include <set>

namespace Records
{
    namespace
    {
        constexpr std::uint32_t kCompressed = 0x00040000;
        constexpr std::uint32_t kDeleted = 0x00000020;

        std::uint32_t Tag(const char* a_s) { return std::uint32_t(std::uint8_t(a_s[0])) | std::uint32_t(std::uint8_t(a_s[1])) << 8 | std::uint32_t(std::uint8_t(a_s[2])) << 16 | std::uint32_t(std::uint8_t(a_s[3])) << 24; }

        struct Header   // a record's or a group's 24 bytes
        {
            std::uint32_t type = 0, size = 0, flags = 0, id = 0;   // a group: size is the whole group's, flags its label
        };

        bool ReadHeader(std::istream& a_in, Header& a_h)
        {
            std::array<std::uint8_t, 24> b{};
            if (!a_in.read(reinterpret_cast<char*>(b.data()), b.size())) return false;
            auto u32 = [&](std::size_t o) { std::uint32_t v; std::memcpy(&v, b.data() + o, 4); return v; };
            a_h.type = u32(0);
            a_h.size = u32(4);
            a_h.flags = u32(8);
            a_h.id = u32(12);
            return true;
        }

        std::string Lower(std::string a_s)
        {
            for (auto& c : a_s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return a_s;
        }

        // A record's data, inflated when it is compressed. false: it could not be read.
        bool RecordData(std::istream& a_in, const Header& a_h, std::vector<std::uint8_t>& a_out, std::string& a_why)
        {
            std::vector<std::uint8_t> raw(a_h.size);
            if (a_h.size && !a_in.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
                a_why = "the record is cut short";
                return false;
            }
            if (!(a_h.flags & kCompressed)) {
                a_out = std::move(raw);
                return true;
            }
            if (raw.size() < 4) {
                a_why = "a compressed record without data";
                return false;
            }
            std::uint32_t full = 0;
            std::memcpy(&full, raw.data(), 4);
            if (full > 64u * 1024u * 1024u) {
                a_why = "a compressed record of an impossible size";
                return false;
            }
            a_out.resize(full);
            uLongf outLen = full;
            if (uncompress(a_out.data(), &outLen, raw.data() + 4, static_cast<uLong>(raw.size() - 4)) != Z_OK || outLen != full) {
                a_why = "a compressed record that does not inflate";
                return false;
            }
            return true;
        }

        // Walks a record's subrecords: a_fn(type, data, size). The XXXX subrecord carries the next one's size.
        template <class Fn>
        bool Subrecords(const std::vector<std::uint8_t>& a_data, Fn a_fn)
        {
            std::size_t o = 0;
            std::uint32_t bigNext = 0;
            while (o + 6 <= a_data.size()) {
                std::uint32_t type;
                std::uint16_t size16;
                std::memcpy(&type, a_data.data() + o, 4);
                std::memcpy(&size16, a_data.data() + o + 4, 2);
                o += 6;
                std::uint32_t size = bigNext ? bigNext : size16;
                bigNext = 0;
                if (o + size > a_data.size()) return false;
                if (type == Tag("XXXX") && size == 4) {
                    std::memcpy(&bigNext, a_data.data() + o, 4);
                } else if (!a_fn(type, a_data.data() + o, size)) {
                    return true;   // the caller has what it needs
                }
                o += size;
            }
            return o == a_data.size();
        }

        // The script names in a VMAD subrecord. false: a layout this reader does not know.
        bool VmadScripts(const std::uint8_t* a_p, std::size_t a_n, std::vector<std::string>& a_out)
        {
            std::size_t o = 0;
            auto need = [&](std::size_t k) { return o + k <= a_n; };
            auto u8 = [&](std::uint8_t& v) { if (!need(1)) return false; v = a_p[o++]; return true; };
            auto u16 = [&](std::uint16_t& v) { if (!need(2)) return false; std::memcpy(&v, a_p + o, 2); o += 2; return true; };
            auto u32 = [&](std::uint32_t& v) { if (!need(4)) return false; std::memcpy(&v, a_p + o, 4); o += 4; return true; };
            auto skip = [&](std::size_t k) { if (!need(k)) return false; o += k; return true; };
            auto wstr = [&](std::string* s) {
                std::uint16_t len;
                if (!u16(len) || !need(len)) return false;
                if (s) s->assign(reinterpret_cast<const char*>(a_p + o), len);
                o += len;
                return true;
            };
            std::uint16_t version, objFormat, scripts;
            if (!u16(version) || !u16(objFormat) || !u16(scripts)) return false;
            if (version < 2 || version > 6) return false;
            for (std::uint16_t i = 0; i < scripts; ++i) {
                std::string name;
                if (!wstr(&name)) return false;
                std::uint8_t status = 0;
                if (version >= 4 && !u8(status)) return false;
                std::uint16_t props;
                if (!u16(props)) return false;
                for (std::uint16_t k = 0; k < props; ++k) {
                    std::uint8_t type, pstatus;
                    if (!wstr(nullptr) || !u8(type)) return false;
                    if (version >= 4 && !u8(pstatus)) return false;
                    std::uint32_t count = 1;
                    const bool array = type >= 11 && type <= 15;
                    if (array && !u32(count)) return false;
                    const std::uint8_t base = array ? static_cast<std::uint8_t>(type - 10) : type;
                    for (std::uint32_t c = 0; c < count; ++c) {
                        bool ok = false;
                        switch (base) {
                        case 1: ok = skip(8); break;           // object: form id and alias
                        case 2: ok = wstr(nullptr); break;     // string
                        case 3: ok = skip(4); break;           // int
                        case 4: ok = skip(4); break;           // float
                        case 5: ok = skip(1); break;           // bool
                        default: return false;                 // a type Skyrim does not use
                        }
                        if (!ok) return false;
                    }
                }
                if (!name.empty()) a_out.push_back(std::move(name));
            }
            return true;
        }
    }

    std::vector<Scripts> NpcScripts(const std::filesystem::path& a_file, const std::vector<Want>& a_wants)
    {
        std::vector<Scripts> out(a_wants.size());
        auto fail = [&](const std::string& a_why) {
            for (auto& r : out) {
                if (!r.known && r.why.empty()) r.why = a_why;
            }
            return out;
        };
        std::ifstream in(a_file, std::ios::binary);
        if (!in) return fail("its plugin could not be opened");

        // the header: the masters, so a base's id can be written the way this file writes it
        Header h;
        if (!ReadHeader(in, h) || h.type != Tag("TES4")) return fail("its plugin has no TES4 header");
        std::vector<std::uint8_t> data;
        std::string why;
        if (!RecordData(in, h, data, why)) return fail("its plugin header could not be read (" + why + ")");
        std::vector<std::string> masters;
        Subrecords(data, [&](std::uint32_t a_type, const std::uint8_t* a_p, std::uint32_t a_n) {
            if (a_type == Tag("MAST")) masters.emplace_back(Lower(std::string(reinterpret_cast<const char*>(a_p), strnlen(reinterpret_cast<const char*>(a_p), a_n))));
            return true;
        });
        const auto self = Lower(a_file.filename().string());
        std::map<std::uint32_t, std::vector<std::size_t>> wanted;   // the id in this file -> the wants
        for (std::size_t i = 0; i < a_wants.size(); ++i) {
            const auto origin = Lower(a_wants[i].origin);
            std::size_t index = masters.size();
            if (origin != self) {
                const auto it = std::find(masters.begin(), masters.end(), origin);
                if (it == masters.end()) {
                    out[i].why = "its plugin does not list " + a_wants[i].origin + " as a master";
                    continue;
                }
                index = static_cast<std::size_t>(it - masters.begin());
            }
            if (index > 0xFF) {
                out[i].why = "too many masters";
                continue;
            }
            wanted[static_cast<std::uint32_t>(index) << 24 | (a_wants[i].local & 0xFFFFFF)].push_back(i);
        }
        if (wanted.empty()) return out;

        // the top groups: only NPC_ is read, record by record
        std::set<std::uint32_t> found;
        while (found.size() < wanted.size() && ReadHeader(in, h)) {
            if (h.type != Tag("GRUP") || h.size < 24) return fail("its plugin is damaged (a top group expected)");
            if (h.flags != Tag("NPC_")) {
                in.seekg(h.size - 24, std::ios::cur);
                continue;
            }
            const auto end = static_cast<std::streamoff>(in.tellg()) + (h.size - 24);
            while (static_cast<std::streamoff>(in.tellg()) < end && found.size() < wanted.size()) {
                Header r;
                if (!ReadHeader(in, r)) return fail("its plugin is cut short");
                if (r.type == Tag("GRUP")) {   // NPC_ has none; skip one if a tool wrote it
                    in.seekg(r.size - 24, std::ios::cur);
                    continue;
                }
                const auto it = wanted.find(r.id);
                if (r.type != Tag("NPC_") || it == wanted.end()) {
                    in.seekg(r.size, std::ios::cur);
                    continue;
                }
                found.insert(r.id);
                Scripts s;
                if (r.flags & kDeleted) {
                    s.why = "its record is marked deleted";
                } else if (!RecordData(in, r, data, why)) {
                    s.why = "its record could not be read (" + why + ")";
                } else {
                    bool bad = false;
                    const bool whole = Subrecords(data, [&](std::uint32_t a_type, const std::uint8_t* a_p, std::uint32_t a_n) {
                        if (a_type != Tag("VMAD")) return true;
                        if (!VmadScripts(a_p, a_n, s.names)) bad = true;
                        return false;   // one VMAD per record
                    });
                    if (bad) s.why = "its script data has a layout this reader does not know";
                    else if (!whole) s.why = "its record is damaged";
                    else s.known = true;
                }
                if (r.flags & kDeleted) in.seekg(r.size, std::ios::cur);
                for (const auto i : it->second) out[i] = s;
            }
            if (static_cast<std::streamoff>(in.tellg()) < end) in.seekg(end, std::ios::beg);
        }
        for (const auto& [id, list] : wanted) {
            if (found.contains(id)) continue;
            for (const auto i : list) {
                if (out[i].why.empty()) out[i].why = "its record is not in " + a_file.filename().string();
            }
        }
        return out;
    }
}
